// Fuzzy John DAW Pulses — Note Repeat et arpegiateur (V6o). Licence : GPLv3.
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
// Comme le pilote (NR_RATES) : nom, et notes par noire
struct Rate { const char* name; double perBeat; };
constexpr Rate kRateList[NoteRepeat::kRates] {
    { "1/4", 1 }, { "1/4T", 1.5 }, { "1/8", 2 }, { "1/8T", 3 }, { "1/16", 4 }, { "1/16T", 6 }, { "1/32", 8 }, { "1/32T", 12 } };
constexpr const char* kDirList[NoteRepeat::kDirs] { "Up", "Down", "Up&Down", "Down&Up", "Random" };
}

const char* NoteRepeat::rateName (int r) { return kRateList[std::clamp (r, 0, kRates - 1)].name; }
double NoteRepeat::rateRows (int r) { return 4.0 / kRateList[std::clamp (r, 0, kRates - 1)].perBeat; }   // 4 lignes par noire
const char* NoteRepeat::dirName (int d) { return kDirList[std::clamp (d, 0, kDirs - 1)]; }

NoteRepeat::NoteRepeat (Transport& t, session::State& s, EngineLink& e)
    : transport (t), state (s), engine (e)
{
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

void NoteRepeat::setPattern (int group, const ArpPattern& p)
{
    if (group < 0 || group >= session::kGroups)
        return;
    std::lock_guard<std::mutex> g (lockHeld);
    patterns[(size_t) group] = p;
}

void NoteRepeat::setHold (bool onNow)
{
    std::lock_guard<std::mutex> g (lockHeld);
    hold = onNow;
    if (onNow)
        return;
    for (auto it = held.begin(); it != held.end();)  // HOLD eteint : les notes lachees s'arretent
        it = it->second.down ? std::next (it) : held.erase (it);
    if (held.empty())
    {
        pending.clear();
        anchorSet = false;
        arpIndex = stepIndex = 0;
        shownStep = -1;
    }
}

bool NoteRepeat::holding() const
{
    std::lock_guard<std::mutex> g (lockHeld);
    return ! held.empty();
}

void NoteRepeat::press (int key, const std::vector<Source>& notes)
{
    if (notes.empty())
        return;
    const double rowSec = transport.rowSeconds();
    const double interval = rateRows (rate);
    std::unique_lock<std::mutex> g (lockHeld);
    // V6p : HOLD (ARP) : un nouvel accord, quand plus aucun pad n'est tenu, remplace les notes gardees
    if (hold && mode == 1 && ! held.empty()
        && std::none_of (held.begin(), held.end(), [] (const auto& h) { return h.second.down; }))
    {
        held.clear();
        pending.clear();
    }
    const bool first = held.empty();
    held[key] = Held { notes, Clock::now() };
    arpGroup = std::clamp (notes.front().group, 0, session::kGroups - 1);   // son motif
    const bool playing = transport.playing();
    if (first)
    {
        arpIndex = stepIndex = 0;
        if (! playing)                               // a l'arret : la grille part de ce pad
        {
            anchor = Clock::now();
            anchorSet = true;
            anchorPlaying = false;
            lastTick = mode == 0 ? 0 : -1;           // REPEAT : ce pad est la 1re note ; ARP : tout de suite
        }
    }
    if (mode == 0)                                   // REPEAT : le pad sonne tout de suite
    {
        const int gateMs = std::max (10, (int) std::lround (interval * rowSec * 800.0));
        for (size_t i = 0; i < notes.size(); ++i)
            playNow (notes[i], gateMs, rowSec, i > 0);
    }
    g.unlock();
    wake.notify_all();
}

bool NoteRepeat::release (int key)
{
    std::lock_guard<std::mutex> g (lockHeld);
    if (hold && mode == 1)                           // V6p : HOLD : la note reste (lachee)
    {
        const auto it = held.find (key);
        if (it == held.end())
            return false;
        it->second.down = false;
        return true;
    }
    const bool was = held.erase (key) > 0;
    if (held.empty())
    {
        anchorSet = false;
        arpIndex = stepIndex = 0;
        shownStep = -1;
    }
    return was;
}

void NoteRepeat::releaseAll()
{
    std::lock_guard<std::mutex> g (lockHeld);
    held.clear();
    pending.clear();
    anchorSet = false;
    arpIndex = stepIndex = 0;
    shownStep = -1;
}

// V6p : tout de suite, ou plus tard (swing) par la file des notes rapides. Sous lockHeld.
void NoteRepeat::playOrLater (const Source& s, int gateMs, double rowSec, double delayMs, Clock::time_point now)
{
    if (delayMs < 0.5)
        playNow (s, gateMs, rowSec, false);
    else
        pending.push_back ({ now + std::chrono::microseconds ((long long) (delayMs * 1000.0)), s, gateMs });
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

void NoteRepeat::tick (double rowSec, double interval)
{
    const auto now = Clock::now();
    const double stepMs = interval * rowSec * 1000.0;
    if (mode == 0)                                   // REPEAT : chaque pad tenu se rejoue
    {
        for (auto it = held.begin(); it != held.end();)   // V6p : notes gardees par HOLD (ARP) : pas en REPEAT
            it = it->second.down ? std::next (it) : held.erase (it);
        const int gateMs = std::max (10, (int) std::lround (stepMs * 0.8));
        for (const auto& [key, h] : held)
        {
            if (std::chrono::duration<double, std::milli> (now - h.pressed).count() < stepMs * 0.5)
                continue;                            // frappe a l'instant : il vient de sonner
            for (size_t i = 0; i < h.notes.size(); ++i)
                playNow (h.notes[i], gateMs, rowSec, i > 0);
        }
        return;
    }
    // ARP : les notes tenues, une par une, triees, avec les octaves ajoutees et le sens choisi
    std::set<std::tuple<int, int, int, int>> base;   // note, son, groupe, force
    for (const auto& [key, h] : held)
        for (const Source& s : h.notes)
            base.insert ({ s.note, s.sound, s.group, s.velocity });
    if (base.empty())
        return;
    const int oct = octaves, sign = oct >= 0 ? 1 : -1;
    std::vector<Source> seq;
    for (int o = 0; o <= std::abs (oct); ++o)
        for (const auto& [n, snd, g, v] : base)
            if (const int note = n + sign * 12 * o; note >= 0 && note <= 127)
                seq.push_back ({ g, snd, note, v });
    std::sort (seq.begin(), seq.end(), [] (const Source& a, const Source& b) { return std::tie (a.note, a.sound) < std::tie (b.note, b.sound); });
    seq.erase (std::unique (seq.begin(), seq.end(), [] (const Source& a, const Source& b) { return a.note == b.note && a.sound == b.sound && a.group == b.group; }), seq.end());
    const int d = dir;
    if (d == 1)
        std::reverse (seq.begin(), seq.end());
    else if (d == 2 && seq.size() > 2)               // Up&Down : sans repeter les bouts
        for (int i = (int) seq.size() - 2; i >= 1; --i) seq.push_back (seq[(size_t) i]);
    else if (d == 3 && seq.size() > 2)
    {
        std::reverse (seq.begin(), seq.end());
        for (int i = (int) seq.size() - 2; i >= 1; --i) seq.push_back (seq[(size_t) i]);
    }
    // V6p : le motif du groupe des pads tenus
    const ArpPattern& pat = patterns[(size_t) arpGroup];
    const int count = std::clamp (pat.count, 1, 16);
    const int index = stepIndex % count;
    const ArpStep st = pat.steps[(size_t) index];
    ++stepIndex;
    shownStep = index;
    shownGroup = arpGroup;
    if (! st.on)                                     // pas eteint : un silence (la note suivante attend)
        return;
    if (st.chance < 100 && (int) (random() % 100) >= st.chance)
    {
        ++arpIndex;
        return;
    }
    Source s = d == 4 ? seq[(size_t) (random() % seq.size())] : seq[(size_t) (arpIndex % (int) seq.size())];
    ++arpIndex;
    s.note = std::clamp (s.note + st.transpose, 0, 127);
    s.velocity = std::clamp (s.velocity * st.velocity / 100, 1, 127);
    // ratchet : jamais plus serre que kMinRatchetMs (sinon le son devient une bouillie)
    const int r = std::clamp (std::min (st.ratchet, std::max (1, (int) (stepMs / kMinRatchetMs))), 1, 4);
    const double sub = stepMs / r;
    double gate = st.length == 0 ? sub * 0.3 : sub * 0.8;
    if (st.length == 2)                              // liee : jusqu'au prochain pas allume (un peu plus)
    {
        int gap = 1;
        if (r == 1)
            while (gap < count && ! pat.steps[(size_t) ((index + gap) % count)].on)
                ++gap;
        gate = sub * gap * 1.02;
    }
    const int gateMs = std::max (10, (int) std::lround (gate));
    // swing : les pas pairs (2e, 4e...) en retard, jusqu'a 1/2 pas a 100 %
    const double delay = (index % 2 == 1) ? stepMs * 0.5 * std::clamp (pat.swing, 0, 100) / 100.0 : 0.0;
    playOrLater (s, gateMs, rowSec, delay, now);
    for (int k = 1; k < r; ++k)                      // ratchet : les autres notes du pas, plus tard
        pending.push_back ({ now + std::chrono::microseconds ((long long) ((delay + sub * k) * 1000.0)), s, gateMs });
}

void NoteRepeat::run()
{
    std::unique_lock<std::mutex> g (lockHeld);
    while (! quit)
    {
        if (! on || held.empty())
        {
            pending.clear();
            wake.wait_for (g, std::chrono::milliseconds (20));
            continue;
        }
        const double rowSec = transport.rowSeconds();
        const double interval = rateRows (rate);
        const auto now = Clock::now();
        for (size_t i = 0; i < pending.size();)      // notes rapides (ratchet) arrivees a l'heure
            if (pending[i].when <= now)
            {
                playNow (pending[i].source, pending[i].gateMs, rowSec, false);
                pending.erase (pending.begin() + (long) i);
            }
            else
                ++i;
        double waitSec = 0.005;
        if (transport.playing())                     // en lecture : sur la grille de la mesure
        {
            if (! anchorPlaying)
            {
                anchorPlaying = true;
                lastTick = LLONG_MIN;
            }
            const double pos = transport.position();
            const long long t = (long long) std::floor (pos / interval + 1e-6);
            // la ligne de cette note doit etre passee par l'horloge : sinon, enregistree en REC,
            // la note serait jouee une 2e fois par le pattern
            const bool rowReady = transport.rowDone() >= (int) std::floor (t * interval + 1e-6);
            if (t != lastTick && pos - t * interval < interval * 0.5 && ! rowReady)
                waitSec = 0.0005;
            else if (t != lastTick && pos - t * interval < interval * 0.5)
            {
                lastTick = t;
                tick (rowSec, interval);
            }
            if (waitSec > 0.001)
                waitSec = ((t + 1) * interval - pos) * rowSec;
        }
        else
        {
            if (! anchorSet || anchorPlaying)        // la lecture vient de s'arreter : la grille repart d'ici
            {
                anchor = now;
                anchorSet = true;
                anchorPlaying = false;
                lastTick = -1;
            }
            const double since = std::chrono::duration<double> (now - anchor).count();
            const long long k = (long long) std::floor (since / (interval * rowSec) + 1e-9);
            if (k != lastTick)
            {
                lastTick = k;
                tick (rowSec, interval);
            }
            waitSec = (k + 1) * interval * rowSec - since;
        }
        for (const Pending& p : pending)
            waitSec = std::min (waitSec, std::chrono::duration<double> (p.when - now).count());
        waitSec = std::clamp (waitSec, 0.0005, 0.01);
        wake.wait_for (g, std::chrono::microseconds ((long long) (waitSec * 1e6)));
    }
}
