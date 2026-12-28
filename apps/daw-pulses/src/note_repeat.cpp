// Fuzzy John DAW Pulses — Note Repeat et arpegiateur (V6o, V6s : un arpege par son). Licence : GPLv3.
#include "note_repeat.h"
#include "engine_link.h"
#include "sound_links.h"
#include "transport.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <set>
#include <tuple>

namespace
{
// Comme le pilote (NR_RATES) : nom, et notes par noire (V6s3 : 1/2 en tete)
struct Rate { const char* name; double perBeat; };
constexpr Rate kRateList[NoteRepeat::kRates] {
    { "1/2", 0.5 }, { "1/4", 1 }, { "1/4T", 1.5 }, { "1/8", 2 }, { "1/8T", 3 }, { "1/16", 4 }, { "1/16T", 6 }, { "1/32", 8 }, { "1/32T", 12 } };
constexpr const char* kDirList[NoteRepeat::kDirs] { "Up", "Down", "Up&Down", "Down&Up", "Random" };
}

const char* NoteRepeat::rateName (int r) { return kRateList[std::clamp (r, 0, kRates - 1)].name; }

// V6s3 : les vitesses sont enregistrees par leur nom (« 1/16 ») ; un ancien numero (avant 1/2,
// 0 = 1/4 ... 7 = 1/32T) est decale d'un cran
int NoteRepeat::rateFromName (const QString& name, int fallback)
{
    for (int r = 0; r < kRates; ++r)
        if (name == kRateList[r].name)
            return r;
    return fallback;
}

int NoteRepeat::rateFromOldIndex (int oldIndex)
{
    return std::clamp (oldIndex + 1, 1, kRates - 1);
}
double NoteRepeat::rateRows (int r) { return 4.0 / kRateList[std::clamp (r, 0, kRates - 1)].perBeat; }   // 4 lignes par noire
const char* NoteRepeat::dirName (int d) { return kDirList[std::clamp (d, 0, kDirs - 1)]; }

NoteRepeat::NoteRepeat (Transport& t, session::State& s, EngineLink& e)
    : transport (t), state (s), engine (e)
{
    arpCfg.resize ((size_t) session::kGroups * 16);
    thread = std::thread ([this] { run(); });
}

NoteRepeat::~NoteRepeat()
{
    {
        std::lock_guard<std::mutex> g (lockHeld);
        quit = true;
    }
    wake.notify_all();
    if (thread.joinable())
        thread.join();
}

void NoteRepeat::setArp (int i, const session::SoundArp& a)
{
    if (i < 0 || i >= (int) arpCfg.size())
        return;
    std::lock_guard<std::mutex> g (lockHeld);
    arpCfg[(size_t) i] = a;
    if (! a.on)                                      // Arp eteint : son arpege s'arrete
        arps.erase (i);
}

bool NoteRepeat::arpOn (int i) const
{
    std::lock_guard<std::mutex> g (lockHeld);
    return i >= 0 && i < (int) arpCfg.size() && arpCfg[(size_t) i].on;
}

int NoteRepeat::shownStep (int i) const
{
    std::lock_guard<std::mutex> g (lockHeld);
    const auto it = arps.find (i);
    return it == arps.end() ? -1 : it->second.shown;
}

void NoteRepeat::setHold (bool onNow)
{
    std::lock_guard<std::mutex> g (lockHeld);
    hold = onNow;
    if (onNow)
        return;
    for (auto it = repeat.held.begin(); it != repeat.held.end();)   // V6s1f : le REPEAT aussi
        it = it->second.down ? std::next (it) : repeat.held.erase (it);
    if (repeat.held.empty())
    {
        repeat.anchorSet = false;
        repeat.pending.clear();
    }
    for (auto r = arps.begin(); r != arps.end();)    // HOLD eteint : les notes lachees s'arretent
    {
        for (auto it = r->second.held.begin(); it != r->second.held.end();)
            it = it->second.down ? std::next (it) : r->second.held.erase (it);
        r = r->second.held.empty() ? arps.erase (r) : std::next (r);
    }
}

bool NoteRepeat::holding() const
{
    std::lock_guard<std::mutex> g (lockHeld);
    return ! repeat.held.empty() || ! arps.empty();
}

// Premiere note d'un coureur : a l'arret, la grille part d'ici. Sous lockHeld.
void NoteRepeat::startRunner (Runner& r, bool repeatFirstHit)
{
    r.arpIndex = r.stepIndex = 0;
    r.pending.clear();
    if (! transport.playing())
    {
        r.anchor = Clock::now();
        r.anchorSet = true;
        r.anchorPlaying = false;
        r.lastTick = repeatFirstHit ? 0 : -1;        // REPEAT : ce pad est la 1re note ; ARP : tout de suite
    }
}

void NoteRepeat::press (int key, const std::vector<Source>& notes)
{
    if (notes.empty())
        return;
    const double rowSec = transport.rowSeconds();
    const double interval = rateRows (rate);
    std::unique_lock<std::mutex> g (lockHeld);
    // V6s1f : HOLD : une frappe quand plus aucune touche n'est tenue remplace les pads gardes (comme l'Arp)
    if (hold && ! repeat.held.empty() && std::none_of (repeat.held.begin(), repeat.held.end(), [] (const auto& h) { return h.second.down; }))
        repeat.held.clear();
    const bool first = repeat.held.empty();
    repeat.held[key] = Held { notes, Clock::now() };
    if (first)
        startRunner (repeat, true);
    const int gateMs = std::max (10, (int) std::lround (interval * rowSec * 800.0));
    for (size_t i = 0; i < notes.size(); ++i)        // le pad sonne tout de suite
        playNow (notes[i], gateMs, rowSec, i > 0);
    g.unlock();
    wake.notify_all();
}

void NoteRepeat::pressArp (int key, const std::vector<Source>& notes)
{
    if (notes.empty())
        return;
    const int i = state.index (notes.front().group, notes.front().sound);
    std::unique_lock<std::mutex> g (lockHeld);
    Runner& r = arps[i];
    r.soundIndex = i;
    // HOLD : un nouvel accord, quand plus aucune touche de ce son n'est tenue, remplace les notes gardees
    if (hold && ! r.held.empty() && std::none_of (r.held.begin(), r.held.end(), [] (const auto& h) { return h.second.down; }))
        r.held.clear();
    const bool first = r.held.empty();
    r.held[key] = Held { notes, Clock::now() };
    if (first)
        startRunner (r, false);
    g.unlock();
    wake.notify_all();
}

bool NoteRepeat::release (int key)
{
    std::lock_guard<std::mutex> g (lockHeld);
    bool was = false;
    if (const auto it = repeat.held.find (key); it != repeat.held.end())
    {
        was = true;
        if (hold)                                    // V6s1f : HOLD : le pad continue de se repeter
            it->second.down = false;
        else
            repeat.held.erase (it);
        if (repeat.held.empty())
        {
            repeat.anchorSet = false;
            repeat.pending.clear();
        }
    }
    for (auto r = arps.begin(); r != arps.end();)
    {
        const auto it = r->second.held.find (key);
        if (it != r->second.held.end())
        {
            was = true;
            if (hold)                                // HOLD : la note reste (lachee)
                it->second.down = false;
            else
                r->second.held.erase (it);
        }
        r = r->second.held.empty() ? arps.erase (r) : std::next (r);
    }
    return was;
}

void NoteRepeat::releaseAll()
{
    std::lock_guard<std::mutex> g (lockHeld);
    repeat.held.clear();
    repeat.pending.clear();
    repeat.anchorSet = false;
    arps.clear();
}

void NoteRepeat::releaseRepeat()
{
    std::lock_guard<std::mutex> g (lockHeld);
    repeat.held.clear();
    repeat.pending.clear();
    repeat.anchorSet = false;
}

double NoteRepeat::intervalOf (const Runner& r) const
{
    return r.soundIndex < 0 ? rateRows (rate) : rateRows (arpCfg[(size_t) r.soundIndex].rate);
}

// Tout de suite, ou plus tard (swing) par la file des notes rapides. Sous lockHeld.
void NoteRepeat::playOrLater (Runner& r, const Source& s, int gateMs, double rowSec, double delayMs, Clock::time_point now)
{
    if (delayMs < 0.5)
        playNow (s, gateMs, rowSec, false);
    else
        r.pending.push_back ({ now + std::chrono::microseconds ((long long) (delayMs * 1000.0)), s, gateMs });
}

// Une note : comme une note du pattern (volume, mute / solo, sons lies), avec sa duree.
// Appelee sous lockHeld.
void NoteRepeat::playNow (const Source& s, int gateMs, double rowSec, bool merge)
{
    const int v = state.outVelocity (s.group, s.sound, s.velocity);
    if (v > 0 && state.playAudible (s.group, s.sound) && state.hasInstrument[(size_t) state.index (s.group, s.sound)])
    {
        links::applyCuts (engine, state, s.group, s.sound);
        engine.hit (s.sound, v, state.pitched (s.group, s.sound, s.note), s.group, state.held (s.group, s.sound),
                    state.releaseMs[(size_t) state.index (s.group, s.sound)], gateMs,
                    state.effSynth (s.group, s.sound), state.pan (s.group, s.sound), state.poly (s.group, s.sound));
        links::playLinks (engine, state, s.group, s.sound, s.velocity, s.note, gateMs);
    }
    if (played)
        played (s, gateMs / 1000.0 / std::max (1e-6, rowSec), merge);
}

void NoteRepeat::tickRepeat (Runner& r, double rowSec, double interval)
{
    const auto now = Clock::now();
    const double stepMs = interval * rowSec * 1000.0;
    const int gateMs = std::max (10, (int) std::lround (stepMs * 0.8));
    for (const auto& [key, h] : r.held)
    {
        if (std::chrono::duration<double, std::milli> (now - h.pressed).count() < stepMs * 0.5)
            continue;                                // frappe a l'instant : il vient de sonner
        for (size_t i = 0; i < h.notes.size(); ++i)
            playNow (h.notes[i], gateMs, rowSec, i > 0);
    }
}

void NoteRepeat::tickArp (Runner& r, double rowSec, double interval)
{
    const auto now = Clock::now();
    const double stepMs = interval * rowSec * 1000.0;
    const session::SoundArp& cfg = arpCfg[(size_t) r.soundIndex];
    // les notes tenues, une par une, triees, avec les octaves ajoutees et le sens choisi
    std::set<std::tuple<int, int, int, int>> base;   // note, son, groupe, force
    for (const auto& [key, h] : r.held)
        for (const Source& s : h.notes)
            base.insert ({ s.note, s.sound, s.group, s.velocity });
    if (base.empty())
        return;
    const int oct = std::clamp (cfg.octaves, -3, 3), sign = oct >= 0 ? 1 : -1;
    std::vector<Source> seq;
    for (int o = 0; o <= std::abs (oct); ++o)
        for (const auto& [n, snd, g, v] : base)
            if (const int note = n + sign * 12 * o; note >= 0 && note <= 127)
                seq.push_back ({ g, snd, note, v });
    std::sort (seq.begin(), seq.end(), [] (const Source& a, const Source& b) { return std::tie (a.note, a.sound) < std::tie (b.note, b.sound); });
    seq.erase (std::unique (seq.begin(), seq.end(), [] (const Source& a, const Source& b) { return a.note == b.note && a.sound == b.sound && a.group == b.group; }), seq.end());
    if (seq.empty())
        return;
    const int d = std::clamp (cfg.dir, 0, kDirs - 1);
    if (d == 1)
        std::reverse (seq.begin(), seq.end());
    else if (d == 2 && seq.size() > 2)               // Up&Down : sans repeter les bouts
        for (int i = (int) seq.size() - 2; i >= 1; --i) seq.push_back (seq[(size_t) i]);
    else if (d == 3 && seq.size() > 2)
    {
        std::reverse (seq.begin(), seq.end());
        for (int i = (int) seq.size() - 2; i >= 1; --i) seq.push_back (seq[(size_t) i]);
    }
    const ArpPattern& pat = cfg.pattern;
    const int count = std::clamp (pat.count, 1, 16);
    const int index = r.stepIndex % count;
    const ArpStep st = pat.steps[(size_t) index];
    ++r.stepIndex;
    r.shown = index;
    if (! st.on)                                     // pas eteint : un silence (la note suivante attend)
        return;
    if (st.chance < 100 && (int) (random() % 100) >= st.chance)
    {
        ++r.arpIndex;
        return;
    }
    Source s = d == 4 ? seq[(size_t) (random() % seq.size())] : seq[(size_t) (r.arpIndex % (int) seq.size())];
    ++r.arpIndex;
    s.arp = true;
    s.note = std::clamp (s.note + st.transpose, 0, 127);
    s.velocity = std::clamp (s.velocity * st.velocity / 100, 1, 127);
    // ratchet : jamais plus serre que kMinRatchetMs (sinon le son devient une bouillie)
    const int rr = std::clamp (std::min (st.ratchet, std::max (1, (int) (stepMs / kMinRatchetMs))), 1, 4);
    const double sub = stepMs / rr;
    double gate = st.length == 0 ? sub * 0.3 : sub * 0.8;
    if (st.length == 2)                              // liee : jusqu'au prochain pas allume (un peu plus)
    {
        int gap = 1;
        if (rr == 1)
            while (gap < count && ! pat.steps[(size_t) ((index + gap) % count)].on)
                ++gap;
        gate = sub * gap * 1.02;
    }
    const int gateMs = std::max (10, (int) std::lround (gate));
    // swing : les pas pairs (2e, 4e...) en retard, jusqu'a 1/2 pas a 100 %
    const double delay = (index % 2 == 1) ? stepMs * 0.5 * std::clamp (pat.swing, 0, 100) / 100.0 : 0.0;
    playOrLater (r, s, gateMs, rowSec, delay, now);
    for (int k = 1; k < rr; ++k)                     // ratchet : les autres notes du pas, plus tard
        r.pending.push_back ({ now + std::chrono::microseconds ((long long) ((delay + sub * k) * 1000.0)), s, gateMs });
}

// Un coureur : ses notes rapides a l'heure, puis sa grille (en lecture : celle de la mesure ;
// a l'arret : depuis sa premiere note). Sous lockHeld.
void NoteRepeat::serve (Runner& r, double rowSec, Clock::time_point now, double& waitSec)
{
    const double interval = intervalOf (r);
    for (size_t i = 0; i < r.pending.size();)
        if (r.pending[i].when <= now)
        {
            playNow (r.pending[i].source, r.pending[i].gateMs, rowSec, false);
            r.pending.erase (r.pending.begin() + (long) i);
        }
        else
            ++i;
    double w = 0.005;
    auto tick = [&] { r.soundIndex < 0 ? tickRepeat (r, rowSec, interval) : tickArp (r, rowSec, interval); };
    if (transport.playing())                         // en lecture : sur la grille de la mesure
    {
        if (! r.anchorPlaying)
        {
            r.anchorPlaying = true;
            r.lastTick = LLONG_MIN;
        }
        const double pos = transport.position();
        const long long t = (long long) std::floor (pos / interval + 1e-6);
        // la ligne de cette note doit etre passee par l'horloge : sinon, enregistree en REC,
        // la note serait jouee une 2e fois par le pattern
        const bool rowReady = transport.rowDone() >= (int) std::floor (t * interval + 1e-6);
        if (t != r.lastTick && pos - t * interval < interval * 0.5 && ! rowReady)
            w = 0.0005;
        else if (t != r.lastTick && pos - t * interval < interval * 0.5)
        {
            r.lastTick = t;
            tick();
        }
        if (w > 0.001)
            w = ((t + 1) * interval - pos) * rowSec;
    }
    else
    {
        if (! r.anchorSet || r.anchorPlaying)        // la lecture vient de s'arreter : la grille repart d'ici
        {
            r.anchor = now;
            r.anchorSet = true;
            r.anchorPlaying = false;
            r.lastTick = -1;
        }
        const double since = std::chrono::duration<double> (now - r.anchor).count();
        const long long k = (long long) std::floor (since / (interval * rowSec) + 1e-9);
        if (k != r.lastTick)
        {
            r.lastTick = k;
            tick();
        }
        w = (k + 1) * interval * rowSec - since;
    }
    for (const Pending& p : r.pending)
        w = std::min (w, std::chrono::duration<double> (p.when - now).count());
    waitSec = std::min (waitSec, w);
}

void NoteRepeat::run()
{
    std::unique_lock<std::mutex> g (lockHeld);
    while (! quit)
    {
        const bool repeating = on && ! repeat.held.empty();
        if (! repeating)
            repeat.pending.clear();
        if (! repeating && arps.empty())
        {
            wake.wait_for (g, std::chrono::milliseconds (20));
            continue;
        }
        const double rowSec = transport.rowSeconds();
        const auto now = Clock::now();
        double waitSec = 0.01;
        if (repeating)
            serve (repeat, rowSec, now, waitSec);
        for (auto& [i, r] : arps)
            serve (r, rowSec, now, waitSec);
        waitSec = std::clamp (waitSec, 0.0005, 0.01);
        wake.wait_for (g, std::chrono::microseconds ((long long) (waitSec * 1e6)));
    }
}
