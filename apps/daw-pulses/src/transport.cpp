// Fuzzy John DAW Pulses — transport : horloge, sequenceur, metronome. Licence : GPLv3.
#include "transport.h"
#include "sound_links.h"
#include "engine_link.h"
#include "sequencer.h"

#include <QMetaObject>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <vector>

using Clock = std::chrono::steady_clock;

Transport::Transport (const EngineLink& e, seq::Sequencer& s, session::State& st, QObject* parent)
    : QObject (parent), engine (e), sequencer (s), state (st) {}

Transport::~Transport()
{
    // Fermeture : seulement arreter l'horloge, sans prevenir personne (la fenetre et le
    // sequenceur sont peut-etre deja detruits)
    quit = true;
    if (clock.joinable())
        clock.join();
}

void Transport::setBpm (double bpm, double within)
{
    bpm = std::clamp (bpm, 30.0, 300.0);
    if (bpm == tempo)
        return;
    if (! isPlaying)                             // T2 : a l'arret, la tete du Multi reste a sa mesure
    {
        std::lock_guard<std::mutex> g (loopLock);
        const double before = rowSeconds();
        tempo = bpm;
        multiBase.store (multiBase.load() * rowSeconds() / before);
        lineSec = rowSeconds();
        return;
    }
    engine.holdClips();                          // avant : les places des blocs, envoyees ensuite, attendent la mesure
    tempoWithin = within;
    tempoNs = std::chrono::duration_cast<std::chrono::nanoseconds> (Clock::now().time_since_epoch()).count();
    tempo = bpm;
    ++tempoTurns;                                // en dernier : l'horloge qui le voit lit deja le nouveau tempo
}

void Transport::realignMulti()
{
    if (! isPlaying)
        return;
    engine.holdClips();
    tempoNs = 0;                                 // rien a attendre
    ++tempoTurns;
}

double Transport::multiSeconds() const
{
    if (! isPlaying)
        return multiBase.load();
    return lineAt (std::chrono::duration_cast<std::chrono::nanoseconds> (Clock::now().time_since_epoch()).count());
}

double Transport::lineAt (long long ns) const
{
    const double base = multiBase.load();
    double at = base + double (ns - multiStartNs.load()) * 1e-9;
    const double lf = loopFrom.load(), lt = loopTo.load();
    if (lt > lf && lf >= 0 && base < lt && at >= lt)      // lot 3 : boucle du Multi seul
        at = lf + std::fmod (at - lt, lt - lf);
    return at;
}

void Transport::resendMultiLoop() const { engine.setClipLoop (loopFrom.load(), loopTo.load()); }

void Transport::updateMultiLoop()
{
    std::lock_guard<std::mutex> g (loopLock);
    double lf = -1, lt = -1;
    if (sequencer.songLoop())
    {
        const std::vector<seq::SongEntry> song = sequencer.song();
        const bool alone = audioAlone();
        if (const double af = audioLoopFrom, at = audioLoopTo; alone && at > af && af >= 0)   // MA2
        {
            lf = af;
            lt = at;
        }
        else if (alone && ! song.empty())
        {
            int a = -1, b = -1, tail = 0;
            sequencer.songLoopRange (a, b);
            if (a < 0 || b < a || b >= (int) song.size())    // pas de zone : toute la Song
            {
                a = 0;
                b = (int) song.size() - 1;
            }
            if (b + 1 == (int) song.size())              // MA2a : jusqu'a END, que la zone soit choisie ou non
                tail = sequencer.songTail();
            int rows = 0, ra = 0, rb = 0;
            for (int i = 0; i < (int) song.size(); ++i)
            {
                if (i == a)
                    ra = rows;
                rows += std::max (1, sequencer.entryRows (song[(size_t) i]));
                if (i == b)
                    rb = rows;
            }
            const double rowSec = isPlaying ? lineSec.load() : rowSeconds();   // T2
            lf = ra * rowSec;
            lt = tail > 0 ? std::max ((double) rb, sequencer.songEnd().row) * rowSec : rb * rowSec;
        }
    }
    if (std::abs (lf - loopFrom.load()) < 1e-9 && std::abs (lt - loopTo.load()) < 1e-9)
        return;
    if (isPlaying)                                   // la tete reste ou elle est
    {
        const double where = multiSeconds();
        multiStartNs.store (std::chrono::duration_cast<std::chrono::nanoseconds> (
                                Clock::now().time_since_epoch()).count());
        multiBase.store (where);
    }
    loopFrom.store (lf);
    loopTo.store (lt);
    engine.setClipLoop (lf, lt);
}

bool Transport::audioAlone() const { return ! (multiFollow && sequencer.songMode() && ! sequencer.song().empty()); }

void Transport::setAudioLoop (double from, double to)
{
    if (from == audioLoopFrom && to == audioLoopTo)
        return;
    audioLoopFrom = from;
    audioLoopTo = to;
    updateMultiLoop();
}

void Transport::setMultiSeconds (double seconds)
{
    std::lock_guard<std::mutex> g (loopLock);    // T2 : l'horloge change aussi la timeline (tempo)
    multiBase.store (std::max (0.0, seconds));
    multiStartNs.store (std::chrono::duration_cast<std::chrono::nanoseconds> (
                            Clock::now().time_since_epoch()).count());
    if (isPlaying)
        engine.playClips (multiBase.load());     // le moteur repart de la nouvelle position
}

double Transport::position() const
{
    if (! isPlaying)
        return rowIndex;
    const long long now = std::chrono::duration_cast<std::chrono::nanoseconds> (
                              Clock::now().time_since_epoch()).count();
    const double into = double (now - currentRowStartNs.load()) * 1e-9 / rowSeconds();
    return currentRow + std::clamp (into, 0.0, 1.0);
}

void Transport::play()
{
    if (isPlaying)
        return;
    reachedEnd = false;                          // V6j
    doneRow = -1;                                // V6o
    if (clock.joinable())
        clock.join();
    quit = false;
    // Song : curseur pose (vue Song) ou retour au curseur apres Stop -> l'horloge part de cette ligne
    // (les mesures et le metronome restent justes). Apres une pause : on reprend la ou on etait.
    if (const int seek = sequencer.takeSeekRow(); seek >= 0)
    {
        rowIndex = seek;
        currentRow = seek;
        // V6h : le curseur du morceau vaut aussi pour la timeline Multi (une seule tete de lecture)
        if (multiFollow && sequencer.songMode() && ! sequencer.song().empty())
            multiBase.store (seek * rowSeconds());
    }
    lineSec = rowSeconds();                      // T2
    updateMultiLoop();                           // lot 3 : avant le depart
    if (const double af = audioLoopFrom, at = audioLoopTo; at > af && af >= 0 && loopFrom == af && loopTo == at && audioUntil < 0
        && (multiBase < af - 1e-6 || multiBase >= at - 1e-6))   // MA2 : Play part du debut de la boucle audio
        multiBase.store (af);
    isPlaying = true;
    multiStartNs.store (std::chrono::duration_cast<std::chrono::nanoseconds> (
                            Clock::now().time_since_epoch()).count());
    engine.playClips (multiBase.load());         // V6b : les blocs de l'onglet Multi
    clock = std::thread ([this] { run(); });
    emit playingChanged (true);
}

void Transport::pause()
{
    if (! isPlaying && ! clock.joinable())
        return;
    quit = true;
    if (clock.joinable())
        clock.join();
    const double where = multiSeconds();         // V6b : avant de couper la lecture
    const bool was = isPlaying.exchange (false);
    if (was)
    {
        multiBase.store (where);
        engine.stopClips();
        emit playingChanged (false);
    }
}

void Transport::stop()
{
    pause();
    rowIndex = 0;
    currentRow = 0;
    multiBase.store (0);                         // V6b : la timeline Multi revient au debut
    engine.stopClips();
    sequencer.resetPlayback();                       // patterns en attente : maintenant ; tout repart du debut
    QMetaObject::invokeMethod (this, [this] { emit row (0); }, Qt::QueuedConnection);
}

void Transport::jumpTo (int target)
{
    target = std::max (0, target);
    if (isPlaying)
    {
        jumpRow = target;                        // pris par l'horloge a la prochaine ligne
        return;
    }
    rowIndex = target;
    currentRow = target;
    QMetaObject::invokeMethod (this, [this, target] { emit row (target); }, Qt::QueuedConnection);
}

void Transport::restart()
{
    stop();
    play();
}

void Transport::run()
{
    struct Pending { Clock::time_point when; seq::Hit hit; };
    std::vector<Pending> pending;                // notes decalees (timing fin)

    const auto playHit = [this] (const seq::Hit& h)
    {
        const int sound = h.track + 1;
        const int v = state.outVelocity (h.group, sound, h.velocity);   // volume du son, du groupe, master
        if (v > 0 && state.playAudible (h.group, sound)   // mute / solo / ecoute d'un groupe ; son vide : rien
            && state.hasInstrument[(size_t) state.index (h.group, sound)])
        {
            links::applyCuts (engine, state, h.group, sound);   // ce son coupe ses « Cuts »
            engine.hit (sound, v, state.pitched (h.group, sound, h.note), h.group, state.held (h.group, sound),
                        state.releaseMs[(size_t) state.index (h.group, sound)], std::max (10, h.gateMs),
                        state.effSynth (h.group, sound), state.pan (h.group, sound), state.poly (h.group, sound));
            links::playLinks (engine, state, h.group, sound, h.velocity, h.note, std::max (10, h.gateMs));   // sons lies
            emit played (h.group, sound, h.note, h.gateMs);
        }
    };
    const auto playDue = [&] (Clock::time_point now)
    {
        for (auto it = pending.begin(); it != pending.end();)
            if (it->when <= now) { playHit (it->hit); it = pending.erase (it); }
            else ++it;
    };

    auto at = Clock::now();                      // heure de la prochaine ligne
    int prevSongRow = -2;                        // V6h : ligne du morceau a la ligne precedente
    int turnsDone = tempoTurns;                  // T2 : changements de tempo deja pris par le moteur
    int barsWaited = 0;
    while (! quit)
    {
        // Attendre la ligne, en jouant les notes decalees qui tombent avant
        while (! quit)
        {
            auto wake = at;
            for (const auto& p : pending)
                wake = std::min (wake, p.when);
            // par petits morceaux : STOP repond vite, meme a tempo lent
            wake = std::min (wake, Clock::now() + std::chrono::milliseconds (20));
            std::this_thread::sleep_until (wake);
            playDue (Clock::now());
            if (Clock::now() >= at)
                break;
        }
        if (quit)
            break;

        if (const int j = jumpRow.exchange (-1); j >= 0)
            rowIndex = j;                        // Piano Roll / Tracker : saut tout de suite
        const int r = rowIndex;
        const int turns = tempoTurns;                // T2 : avant de lire le tempo
        const double rowSec = rowSeconds();
        currentRow = r;
        currentRowStartNs = std::chrono::duration_cast<std::chrono::nanoseconds> (at.time_since_epoch()).count();
        std::vector<seq::Hit> hits = sequencer.hitsForRow (r, rowSec * 1000.0);
        const double part = sequencer.rowPart();     // MA2a : 1, sauf la derniere ligne avant un retour a END
        // Song 3 : avant le metronome (un bloc commence ici)
        const double until = audioUntil;
        if (until >= 0)                              // EX1 : les pistes audio seules
            hits.clear();
        // Un coup par temps, accent sur la mesure. Drums 2d (1a) : la signature du pattern du groupe choisi ; Song 3 : en PLAY SONG,
        // celle du bloc ; tout en 4/4 : comme avant
        const auto [meter, inBar] = sequencer.pulse (r, state.group);
        bool onBeat = false;
        const int beatNow = seq::beatOf (meter, inBar, &onBeat);
        if (metro && onBeat)
            engine.click (inBar == 0, metroVolume);
        doneRow = r;                                 // V6o : les notes de cette ligne sont prises
        const long long atNs = std::chrono::duration_cast<std::chrono::nanoseconds> (at.time_since_epoch()).count();
        if (const double line = lineSec; line != rowSec)   // T2 : le tempo a change : la timeline garde sa place dans les mesures
        {
            std::lock_guard<std::mutex> g (loopLock);
            multiBase.store (lineAt (atNs) * rowSec / line);
            multiStartNs.store (atNs);
            lineSec = rowSec;
            if (loopTo > loopFrom)
            {
                loopFrom = loopFrom * rowSec / line;
                loopTo = loopTo * rowSec / line;
                engine.setClipLoop (loopFrom, loopTo);   // le moteur la prend avec les places
            }
        }
        updateMultiLoop();                           // lot 3 : zone ou Loop changes
        bool started = false;                        // T2 : le moteur vient de repartir d'ici
        // V6h : le morceau a saute (retour de boucle, bloc choisi, depart) : la timeline Multi
        // repart au meme endroit, a l'heure de cette ligne. Sans saut, on la laisse avancer seule.
        if (const int sr = sequencer.lastSongRow(); sr >= 0 && multiFollow)
        {
            const double multiAt = multiBase.load() + double (atNs - multiStartNs.load()) * 1e-9;
            const double wanted = sr * rowSec;
            if (sr != prevSongRow + 1 && std::abs (multiAt - wanted) > rowSec * 0.25)
            {
                multiBase.store (wanted);
                multiStartNs.store (atNs);
                engine.playClips (wanted);
                started = true;
            }
            prevSongRow = sr;
        }
        else
            prevSongRow = -2;
        if (turns != turnsDone && ! started && inBar == 0)
        {
            // T2 (1a) : au debut d'une mesure, si le tempo n'a plus bouge depuis 1/4 s ; il bouge encore : une mesure de plus, pas davantage
            if (atNs - tempoNs >= 250'000'000LL || ++barsWaited >= 2)
            {
                engine.playClips (lineAt (atNs), tempoWithin);
                started = true;
            }
        }
        if (started)
        {
            turnsDone = turns;
            barsWaited = 0;
        }
        const int stopAt = stopSongRow.load();       // V6j : export : fin demandee a cette ligne
        const bool stopHere = (stopAt >= 0 && sequencer.lastSongRow() >= stopAt)
                              || (until >= 0 && (untilTurns ? multiBase.load() + double (atNs - multiStartNs.load()) * 1e-9 : lineAt (atNs)) >= until - 1e-6);   // EX1, MA2
        if (sequencer.takeSongEnd() || stopHere)     // fin du morceau (sans boucle) : STOP
        {
            reachedEnd = true;                       // V6j
            engine.stopClips();                      // V6j : le Multi s'arrete avec le morceau
            isPlaying = false;
            quit = true;
            rowIndex = 0;
            currentRow = 0;
            QMetaObject::invokeMethod (this, [this]
            {
                sequencer.resetPlayback();
                emit playingChanged (false);
                emit row (0);
            }, Qt::QueuedConnection);
            break;
        }
        // P2 : tempo et position pour les plugins, avant les notes de cette ligne. Ligne du morceau en PLAY SONG, sinon
        // depuis Play (choix 1a) ; signature du pattern de chaque groupe (choix 2a)
        std::array<EngineLink::GroupBar, 16> bars;
        for (int g = 0; g < (int) bars.size(); ++g)
        {
            const int m = sequencer.patternMeter (g);
            const auto [num, den] = seq::meterFraction (m);
            bars[(size_t) g] = { num, den, sequencer.localRow (g, r) % seq::kMeters[(size_t) m].steps };
        }
        engine.playRow (15.0 / rowSec, sequencer.lastSongRow() >= 0 ? sequencer.lastSongRow() : r, bars);
        const double swingRows = state.swing.load() / 100.0 * 0.5;   // SWING : lignes impaires plus tard
        for (auto h : hits)
        {
            // une note en avance (> 0,5) appartient a la ligne suivante
            const bool odd = h.delayRows >= 0.5 ? (r + 1) % 2 == 1 : r % 2 == 1;
            if (odd)
                h.delayRows += swingRows;
            if (h.delayRows <= 0.0005)
                playHit (h);
            else
                pending.push_back ({ at + std::chrono::duration_cast<Clock::duration> (
                                         std::chrono::duration<double> (h.delayRows * rowSec)), h });
        }
        if (onBeat)
            QMetaObject::invokeMethod (this, [this, beatNow] { emit beat (beatNow); }, Qt::QueuedConnection);
        QMetaObject::invokeMethod (this, [this, r] { emit row (r); }, Qt::QueuedConnection);
        rowIndex = r + 1;
        at += std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (rowSec * part));
    }
}
