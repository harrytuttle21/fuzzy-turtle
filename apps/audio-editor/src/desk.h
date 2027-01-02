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

// Un retard, pour que tout arrive ensemble
struct Late
{
    void size (int n) { for (auto& x : d) x.assign ((size_t) n + 1, 0.0f); place = 0; }
    void clear() { for (auto& x : d) std::fill (x.begin(), x.end(), 0.0f); place = 0; }
    void run (float* l, float* r, int n)
    {
        const size_t all = d[0].size();
        if (all < 2) return;
        for (int i = 0; i < n; ++i)
        {
            d[0][place] = l[i];
            d[1][place] = r[i];
            place = (place + 1) % all;
            l[i] = d[0][place];
            r[i] = d[1][place];
        }
    }
    std::vector<float> d[2];
    size_t place = 0;
};

// Le chemin : chaque piste dans ses effets, volume et pan ; de la, un peu vers les bus (AE7b), et le reste vers le Master ou une autre
// sortie ; chaque bus dans ses effets, volume et pan, puis de meme ; le Master dans les siens. Tous les retards sont compenses
struct Outs { int have = 1, main = 0; };              // paires de sorties de la carte, et celle du Master
class Desk
{
public:
    explicit Desk (const edit::Song& s, bool offline_ = false, Outs o = {}) : rate (s.rate()), offline (offline_), outs (o), lanes (s.tracks.size())
    {
        for (size_t i = 0; i < lanes.size(); ++i) { lanes[i].id = s.tracks[i].id; fill (lanes[i].units, s.tracks[i].fx); }
        for (size_t b = 0; b < edit::kBuses; ++b) if (s.mixing && s.only < 0 && (s.onlyBus < 0 || s.onlyBus == (int) b)) fill (buses[b].units, s.buses[b].fx);
        if (s.mixing) fill (masterUnits, s.masterFx);
        for (Lane& l : lanes) most = std::max (most, sum (l.units));
        for (Lane& l : lanes) l.wait.size (most - sum (l.units));
        for (const Bus& b : buses) busMost = std::max (busMost, sum (b.units));
        for (Bus& b : buses) b.wait.size (busMost - sum (b.units));
        for (Late& d : dry) d.size (busMost);
        for (Late& d : aside) d.size (sum (masterUnits));
        set (s);
        settle();
    }
    // Volumes, envois, sorties, reglages, Bypass, tempo : pendant la lecture. Une autre liste d'effets demande une table neuve
    void set (const edit::Song& s)
    {
        const auto heard = [&] (const edit::Effect& e) { for (size_t i = 0; i < s.tracks.size(); ++i) if (s.tracks[i].id == e.key) return edit::commands (s, i); return false; };
        const auto each = [&] (Units& units, const std::vector<edit::Effect>& list) { for (auto& u : units) for (const edit::Effect& e : list) if (e.id == u->id) u->set (e, heard (e)); };
        for (size_t i = 0; i < std::min (lanes.size(), s.tracks.size()); ++i)
        {
            const edit::Sides g = edit::heardLevel (s, i);
            lanes[i].l = g.l;
            lanes[i].r = g.r;
            for (size_t b = 0; b < edit::kBuses; ++b) lanes[i].sends[b].to = s.mixing && s.only < 0 ? s.tracks[i].sends[b] : 0.0f;
            route (lanes[i].way, s.tracks[i].out, edit::direct (s, i));
            each (lanes[i].units, s.tracks[i].fx);
        }
        for (size_t b = 0; b < edit::kBuses; ++b)
        {
            const edit::Sides g = edit::busLevel (s, b);
            buses[b].l = g.l;
            buses[b].r = g.r;
            route (buses[b].way, s.buses[b].out, true);
            each (buses[b].units, s.buses[b].fx);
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
        for (const Bus& b : buses) for (const auto& u : b.units) if (auto t = u->trouble(); ! t.empty()) return t;
        for (const auto& u : masterUnits) if (auto t = u->trouble(); ! t.empty()) return t;
        return {};
    }
    void reset()                                      // un autre endroit : les echos s'arretent
    {
        for (Lane& l : lanes) { for (auto& u : l.units) u->reset(); l.wait.clear(); }
        for (Bus& b : buses) { for (auto& u : b.units) u->reset(); b.wait.clear(); }
        for (auto& u : masterUnits) u->reset();
        for (Late& d : dry) d.clear();
        for (Late& d : aside) d.clear();
        settle();
    }
    int latency() const { return most + busMost + sum (masterUnits); }
    // La crete d'une piste ou d'un bus depuis le dernier appel, apres son volume et son pan
    std::pair<float, float> peak (size_t i) { return i < lanes.size() ? taken (lanes[i].top) : std::pair { 0.0f, 0.0f }; }
    std::pair<float, float> busPeak (size_t b) { return taken (buses[b].top); }
    size_t size() const { return lanes.size(); }

    // Ce qui part ailleurs que dans le Master, apres run() : une paire de sorties, si elle sert
    struct Pair { std::array<float, kChunk> l {}, r {}; bool used = false; };
    std::array<Pair, edit::kPairs> pairs;

    // n <= kChunk. pull (piste, gauche, droite, n) donne le son brut ; `place` : celle de ce son, dans le morceau. outL, outR : le Master
    template <typename Pull> void run (float* outL, float* outR, int n, edit::Frames place, Pull&& pull)
    {
        const Moment time { { bpm, (double) place / rate * bpm / 60, true }, place, meter, until };
        for (size_t i = 0; i < lanes.size(); ++i) pull (i, lanes[i].raw[0].data(), lanes[i].raw[1].data(), n);
        std::fill (outL, outL + n, 0.0f);
        std::fill (outR, outR + n, 0.0f);
        for (Pair& p : pairs) { p.l.fill (0); p.r.fill (0); }
        for (Bus& b : buses) { b.in[0].fill (0); b.in[1].fill (0); b.fed = false; }
        std::array<float, kChunk> l, r;
        for (Lane& lane : lanes)
        {
            std::copy_n (lane.raw[0].begin(), n, l.begin());
            std::copy_n (lane.raw[1].begin(), n, r.begin());
            through (lane.units, l.data(), r.data(), n, time);
            lane.wait.run (l.data(), r.data(), n);
            level (lane, l.data(), r.data(), n);
            for (size_t b = 0; b < edit::kBuses; ++b) buses[b].fed |= add (lane.sends[b], l.data(), r.data(), buses[b].in[0].data(), buses[b].in[1].data(), n);
            spread (lane.way, l.data(), r.data(), outL, outR, n);
        }
        dry[0].run (outL, outR, n);                   // le son direct attend les bus
        for (size_t p = 0; p < pairs.size(); ++p) dry[p + 1].run (pairs[p].l.data(), pairs[p].r.data(), n);
        for (Bus& b : buses)
        {
            if (! b.fed && b.units.empty() && busMost == 0) continue;
            through (b.units, b.in[0].data(), b.in[1].data(), n, time);
            b.wait.run (b.in[0].data(), b.in[1].data(), n);
            level (b, b.in[0].data(), b.in[1].data(), n);
            spread (b.way, b.in[0].data(), b.in[1].data(), outL, outR, n);
        }
        through (masterUnits, outL, outR, n, time);
        const float to = master, by = (to - nowMaster) / (float) n;
        for (int i = 0; i < n; ++i) { const float g = by == 0.0f ? to : nowMaster + by * (float) i; outL[i] *= g; outR[i] *= g; }
        nowMaster = to;
        for (size_t p = 0; p < pairs.size(); ++p) aside[p].run (pairs[p].l.data(), pairs[p].r.data(), n);        // ... et les effets du Master
    }

private:
    using Units = std::vector<std::unique_ptr<Unit>>;
    struct Gain { std::atomic<float> to { 0 }; float now = 0; };
    using Way = std::array<Gain, 1 + edit::kPairs>;    // le Master, puis chaque paire
    struct Strip                                      // une piste ou un bus
    {
        Units units;
        std::atomic<float> l { 1 }, r { 1 };
        float nowL = 1, nowR = 1;
        Late wait;
        Way way;
        std::atomic<float> top[2] { 0.0f, 0.0f };
    };
    struct Lane : Strip
    {
        int id = 0;
        std::array<Gain, edit::kBuses> sends;
        std::array<float, kChunk> raw[2] {};
    };
    struct Bus : Strip
    {
        std::array<float, kChunk> in[2] {};
        bool fed = false;
    };
    static int sum (const Units& u) { int n = 0; for (const auto& x : u) n += x->latency(); return n; }
    static std::pair<float, float> taken (std::atomic<float>* top) { return { top[0].exchange (0), top[1].exchange (0) }; }
    void fill (Units& u, const std::vector<edit::Effect>& list) { for (const edit::Effect& e : list) if (e.isPlugin() || fzfx::find (e.kind) != nullptr) u.push_back (std::make_unique<Unit> (e, rate, offline)); }
    // Une paire absente de la carte : le Master ; la meme que lui, en plus de lui : une seule fois. Un export : tout dans le Master
    void route (Way& w, int out, bool heard)
    {
        int pair = offline ? -1 : edit::pairOf (edit::validOut (out));
        if (pair >= outs.have || (out > edit::kBoth && pair == outs.main)) pair = -1;
        for (size_t k = 0; k < w.size(); ++k) w[k].to = heard && (k == 0 ? pair < 0 || out > edit::kBoth : (int) k - 1 == pair) ? 1.0f : 0.0f;
    }
    void settle()
    {
        const auto now = [] (Strip& s) { s.nowL = s.l; s.nowR = s.r; for (Gain& g : s.way) g.now = g.to; };
        for (Lane& l : lanes) { now (l); for (Gain& g : l.sends) g.now = g.to; }
        for (Bus& b : buses) now (b);
        nowMaster = master;
    }
    static void level (Strip& s, float* l, float* r, int n)
    {
        const float toL = s.l, toR = s.r, byL = (toL - s.nowL) / (float) n, byR = (toR - s.nowR) / (float) n;
        float loud[2] { 0, 0 };
        for (int i = 0; i < n; ++i)
        {
            l[i] *= byL == 0.0f ? toL : s.nowL + byL * (float) i;
            r[i] *= byR == 0.0f ? toR : s.nowR + byR * (float) i;
            loud[0] = std::max (loud[0], std::abs (l[i]));
            loud[1] = std::max (loud[1], std::abs (r[i]));
        }
        for (int c = 0; c < 2; ++c) for (float before = s.top[c]; loud[c] > before && ! s.top[c].compare_exchange_weak (before, loud[c]);) {}
        s.nowL = toL;
        s.nowR = toR;
    }
    static bool add (Gain& g, const float* l, const float* r, float* toL, float* toR, int n)                  // vrai : il y avait quelque chose a ajouter
    {
        const float to = g.to, now = g.now, by = (to - now) / (float) n;
        if (! (to > 0) && ! (now > 0)) return false;
        for (int i = 0; i < n; ++i) { const float x = by == 0.0f ? to : now + by * (float) i; toL[i] += l[i] * x; toR[i] += r[i] * x; }
        g.now = to;
        return true;
    }
    void spread (Way& w, const float* l, const float* r, float* outL, float* outR, int n)
    {
        add (w[0], l, r, outL, outR, n);
        for (size_t p = 0; p < pairs.size(); ++p) pairs[p].used |= add (w[p + 1], l, r, pairs[p].l.data(), pairs[p].r.data(), n);
    }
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
    const Outs outs;
    std::vector<Lane> lanes;
    std::array<Bus, edit::kBuses> buses;
    Units masterUnits;
    int most = 0, busMost = 0;
    std::array<Late, 1 + edit::kPairs> dry;
    std::array<Late, edit::kPairs> aside;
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
