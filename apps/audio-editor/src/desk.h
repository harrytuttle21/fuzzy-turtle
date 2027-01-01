// Fuzzy Quick Audio Editor — AE4c : la table de mixage. Chaque piste passe dans ses effets, puis volume et pan ; le tout dans ceux du
// Master. La meme pour la lecture et pour l'export : on ecrit ce qu'on entend. Un effet qui retarde (Maximizer) est compense.
// Calculs seuls, sans JUCE ni Qt. Licence : GPLv3.
#pragma once
#include "song.h"

#include <fuzzy/effects.h>

#include <array>
#include <atomic>
#include <functional>
#include <string>

// AE6a : un plugin VST3 ou AU ouvert, vu de la table (plugin_dock.cpp)
struct Moment { fzfx::SongTime time; edit::Frames place = 0; int meter = 0; double until = 0; };      // until : l'heure limite (ms) ; 0 : on attend (export)
struct Plugged
{
    virtual ~Plugged() = default;
    virtual void restart (bool offline) = 0;          // plus d'echo ; offline : pour un export
    virtual int latency() const = 0;
    // l, r : a l'entree, le son sans lui, retarde comme lui ; il reste tel quel si le plugin n'est pas ouvert, ou pas pret a temps
    virtual void run (const float* inL, const float* inR, float* l, float* r, int n, const Moment&) = 0;
    virtual std::string trouble() const = 0;          // pendant l'export : il a manque quelque chose
};
inline std::function<std::shared_ptr<Plugged> (const edit::Effect&)> findPlugged;

constexpr int kChunk = 256;                           // jamais plus d'un coup : lecture et export calculent pareil

class Unit                                            // un effet
{
public:
    Unit (const edit::Effect& e, double r, bool offline_) : id (e.id), kind (e.kind), spec (fzfx::find (e.kind)), core (spec != nullptr ? spec->make() : nullptr),
        plugged (e.isPlugin() && findPlugged ? findPlugged (e) : nullptr), rate (r), offline (offline_)
    {
        step = (float) (1 / (0.01 * rate));
        set (e, true);
        reset (false);
        amount = on ? 1.0f : 0.0f;
    }
    void reset (bool plugins = true)
    {
        if (plugged != nullptr && plugins) plugged->restart (offline);
        if (core != nullptr) core->prepare (rate);
        late = core != nullptr ? core->latency() : plugged != nullptr ? plugged->latency() : 0;
        for (auto& d : line) d.assign ((size_t) late + 1, 0.0f);
        place = 0;
        if (late == 0 || core == nullptr) return;                        // Maximizer : il passe du son direct au sien en 10 ms ; que ce soit fait avant le debut
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < v.size(); ++i) v[i] = values[i];
        for (int done = 0; (double) done < 0.05 * rate; done += kChunk) { std::array<float, kChunk> l {}, r {}; core->process (l.data(), r.data(), kChunk, v.data(), {}); }
    }
    void set (const edit::Effect& e, bool commanded)
    {
        for (size_t i = 0; i < std::min (e.values.size(), values.size()); ++i) values[i] = e.values[i];
        on = e.on;
        key = commanded ? e.key : 0;
        keyed = e.key != 0;
    }
    int latency() const { return late; }
    std::string trouble() const { return plugged != nullptr ? plugged->trouble() : std::string(); }
    // Tourne aussi quand il est coupe (Bypass) : le rallumer ne reveille pas un vieil echo
    void run (float* l, float* r, int n, const Moment& now, const float* keyL, const float* keyR)
    {
        std::array<float, kChunk> dl, dr;
        for (int i = 0; i < n; ++i)                   // le son direct, retarde comme l'effet
        {
            line[0][place] = l[i];
            line[1][place] = r[i];
            place = (place + 1) % line[0].size();
            dl[(size_t) i] = late == 0 ? l[i] : line[0][place];
            dr[(size_t) i] = late == 0 ? r[i] : line[1][place];
        }
        if (core == nullptr)
        {
            std::array<float, kChunk> x, y;
            std::copy_n (l, n, x.begin());
            std::copy_n (r, n, y.begin());
            std::copy_n (dl.begin(), n, l);
            std::copy_n (dr.begin(), n, r);
            if (plugged != nullptr) plugged->run (x.data(), y.data(), l, r, n, now);
        }
        else sound (l, r, n, now.time, keyL, keyR);
        const float to = on ? 1.0f : 0.0f;
        if (amount >= 1 && to >= 1) return;
        for (int i = 0; i < n; ++i)
        {
            amount += std::clamp (to - amount, -step, step);
            l[i] = dl[(size_t) i] + (l[i] - dl[(size_t) i]) * amount;
            r[i] = dr[(size_t) i] + (r[i] - dr[(size_t) i]) * amount;
        }
    }
    const int id;
    const std::string kind;
    std::atomic<int> key { 0 };                       // la piste qui commande (son id), 0 : aucune

private:
    void sound (float* l, float* r, int n, const fzfx::SongTime& time, const float* keyL, const float* keyR)
    {
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < v.size(); ++i) v[i] = values[i];
        if (kind == "fuzzy.compressor") v[fzfx::comp::Key] = keyed ? fzfx::comp::keyValue (1) : 0.0f;
        core->keyLeft = keyL;
        core->keyRight = keyR;
        core->process (l, r, n, v.data(), time);
    }
    const fzfx::Spec* spec;
    std::unique_ptr<fzfx::Core> core;
    std::shared_ptr<Plugged> plugged;
    double rate;
    const bool offline;
    std::array<std::atomic<float>, fzfx::kMaxParams> values {};
    std::atomic<bool> on { true }, keyed { false };
    float amount = 1, step = 0;
    int late = 0;
    std::vector<float> line[2];
    size_t place = 0;
};

class Desk
{
public:
    explicit Desk (const edit::Song& s, bool offline_ = false) : rate (s.rate()), offline (offline_), lanes (s.tracks.size())
    {
        for (size_t i = 0; i < lanes.size(); ++i) { lanes[i].id = s.tracks[i].id; fill (lanes[i].units, s.tracks[i].fx); }
        if (s.mixing) fill (masterUnits, s.masterFx);
        for (Lane& l : lanes) most = std::max (most, sum (l.units));
        for (Lane& l : lanes) for (auto& d : l.wait) d.assign ((size_t) (most - sum (l.units)) + 1, 0.0f);
        set (s);
        settle();
    }
    // Volumes, reglages, Bypass, tempo : pendant la lecture. Une autre liste d'effets demande une table neuve
    void set (const edit::Song& s)
    {
        const auto heard = [&] (const edit::Effect& e) { for (size_t i = 0; i < s.tracks.size(); ++i) if (s.tracks[i].id == e.key) return edit::commands (s, i); return false; };
        const auto each = [&] (Units& units, const std::vector<edit::Effect>& list) { for (auto& u : units) for (const edit::Effect& e : list) if (e.id == u->id) u->set (e, heard (e)); };
        for (size_t i = 0; i < std::min (lanes.size(), s.tracks.size()); ++i)
        {
            const edit::Sides g = edit::heardLevel (s, i);
            lanes[i].l = g.l;
            lanes[i].r = g.r;
            each (lanes[i].units, s.tracks[i].fx);
        }
        if (s.mixing) each (masterUnits, s.masterFx);
        master = s.mixing ? (float) edit::gainOf (s.master) : 1.0f;
        bpm = s.tempo;
        meter = s.time;
    }
    double until = 0;                                 // fil audio : l'heure limite pour les plugins (0 : on attend)
    std::string trouble() const
    {
        for (const Lane& l : lanes) for (const auto& u : l.units) if (auto t = u->trouble(); ! t.empty()) return t;
        for (const auto& u : masterUnits) if (auto t = u->trouble(); ! t.empty()) return t;
        return {};
    }
    void reset()                                      // un autre endroit : les echos s'arretent
    {
        for (Lane& l : lanes) { for (auto& u : l.units) u->reset(); for (auto& d : l.wait) std::fill (d.begin(), d.end(), 0.0f); l.place = 0; }
        for (auto& u : masterUnits) u->reset();
        settle();
    }
    int latency() const { return most + sum (masterUnits); }
    // AE7a : la crete d'une piste depuis le dernier appel, telle qu'elle entre dans le Master
    std::pair<float, float> peak (size_t i) { return i < lanes.size() ? std::pair { lanes[i].top[0].exchange (0), lanes[i].top[1].exchange (0) } : std::pair { 0.0f, 0.0f }; }
    bool plain() const { return masterUnits.empty() && std::all_of (lanes.begin(), lanes.end(), [] (const Lane& l) { return l.units.empty(); }); }
    size_t size() const { return lanes.size(); }

    // n <= kChunk. pull (piste, gauche, droite, n) donne le son brut ; `place` : celle de ce son, dans le morceau
    template <typename Pull> void run (float* outL, float* outR, int n, edit::Frames place, Pull&& pull)
    {
        const Moment time { { bpm, (double) place / rate * bpm / 60, true }, place, meter, until };
        for (size_t i = 0; i < lanes.size(); ++i) pull (i, lanes[i].raw[0].data(), lanes[i].raw[1].data(), n);
        std::fill (outL, outL + n, 0.0f);
        std::fill (outR, outR + n, 0.0f);
        for (Lane& lane : lanes)
        {
            std::array<float, kChunk> l, r;
            std::copy_n (lane.raw[0].begin(), n, l.begin());
            std::copy_n (lane.raw[1].begin(), n, r.begin());
            through (lane.units, l.data(), r.data(), n, time);
            const float toL = lane.l, toR = lane.r, byL = (toL - lane.nowL) / (float) n, byR = (toR - lane.nowR) / (float) n;
            const size_t size = lane.wait[0].size();
            float loud[2] { 0, 0 };
            for (int i = 0; i < n; ++i)
            {
                lane.wait[0][lane.place] = l[(size_t) i];
                lane.wait[1][lane.place] = r[(size_t) i];
                const size_t old = (lane.place + 1) % size;
                const float x = lane.wait[0][old], y = lane.wait[1][old];
                lane.place = old;
                const float a = x * (byL == 0.0f ? toL : lane.nowL + byL * (float) i), b = y * (byR == 0.0f ? toR : lane.nowR + byR * (float) i);
                outL[i] += a;
                outR[i] += b;
                loud[0] = std::max (loud[0], std::abs (a));
                loud[1] = std::max (loud[1], std::abs (b));
            }
            for (int c = 0; c < 2; ++c) for (float before = lane.top[c]; loud[c] > before && ! lane.top[c].compare_exchange_weak (before, loud[c]);) {}
            lane.nowL = toL;
            lane.nowR = toR;
        }
        through (masterUnits, outL, outR, n, time);
        const float to = master, by = (to - nowMaster) / (float) n;
        for (int i = 0; i < n; ++i) { const float g = by == 0.0f ? to : nowMaster + by * (float) i; outL[i] *= g; outR[i] *= g; }
        nowMaster = to;
    }

private:
    using Units = std::vector<std::unique_ptr<Unit>>;
    struct Lane
    {
        int id = 0;
        Units units;
        std::atomic<float> l { 1 }, r { 1 };
        float nowL = 1, nowR = 1;
        std::vector<float> wait[2];
        size_t place = 0;
        std::array<float, kChunk> raw[2] {};
        std::atomic<float> top[2] { 0.0f, 0.0f };
    };
    static int sum (const Units& u) { int n = 0; for (const auto& x : u) n += x->latency(); return n; }
    void fill (Units& u, const std::vector<edit::Effect>& list) { for (const edit::Effect& e : list) if (e.isPlugin() || fzfx::find (e.kind) != nullptr) u.push_back (std::make_unique<Unit> (e, rate, offline)); }
    void settle() { for (Lane& l : lanes) { l.nowL = l.l; l.nowR = l.r; } nowMaster = master; }
    // Le son qui commande un side-chain est pris avant les effets et le volume de sa piste
    void through (Units& units, float* l, float* r, int n, const Moment& time)
    {
        for (auto& u : units)
        {
            const Lane* k = nullptr;
            if (const int id = u->key; id != 0) for (const Lane& x : lanes) if (x.id == id) k = &x;
            u->run (l, r, n, time, k != nullptr ? k->raw[0].data() : nullptr, k != nullptr ? k->raw[1].data() : nullptr);
        }
    }
    double rate;
    const bool offline;
    std::vector<Lane> lanes;
    Units masterUnits;
    int most = 0;
    std::atomic<float> master { 1 };
    std::atomic<double> bpm { 120 };
    std::atomic<int> meter { 0 };
    float nowMaster = 1;
};

// Le metronome. `p` : la place dans le morceau, le premier temps est a zero (4a) ; negative pendant le decompte
namespace beats
{
struct Time { const char* name; int count; double quarters; int strong; };           // strong : un temps plus fort tous les ...
constexpr Time kTimes[] { { "4/4", 4, 1, 4 }, { "3/4", 3, 1, 3 }, { "6/8", 6, 0.5, 6 } };
inline const Time& of (int n) { return kTimes[(size_t) std::clamp (n, 0, 2)]; }
inline double beat (double bpm, int time, double rate) { return rate * 60 / std::max (1.0, bpm) * of (time).quarters; }         // echantillons
inline double bar (double bpm, int time, double rate) { return beat (bpm, time, rate) * of (time).count; }
inline float click (edit::Frames p, double bpm, int time, double rate)
{
    const double size = beat (bpm, time, rate);
    const auto n = (edit::Frames) std::floor (((double) p + 0.5) / size);
    const double t = (double) (p - std::llround ((double) n * size)) / rate;
    if (t < 0 || t > 0.05) return 0;
    const auto count = of (time).count;
    const auto in = ((n % count) + count) % count;
    const double hz = in == 0 ? 1600 : time == 2 && in == 3 ? 1300 : 1000, loud = in == 0 ? 1.0 : 0.65;
    return (float) (loud * std::min (1.0, t * 2000) * std::exp (-t * 90) * std::sin (2 * 3.14159265358979323846 * hz * t));
}
}
