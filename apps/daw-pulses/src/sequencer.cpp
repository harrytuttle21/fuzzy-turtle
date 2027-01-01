// Fuzzy John DAW Pulses — sequenceur. Licence : GPLv3.
#include "sequencer.h"

#include <algorithm>
#include <utility>
#include <cmath>

namespace seq {

Sequencer::Sequencer()
{
    reset();
}

void Sequencer::reset()
{
    std::lock_guard<std::mutex> g (lock);
    for (auto& group : store)
    {
        for (auto& slot : group)
            slot.reset();
        group[0] = std::make_unique<Pattern>();       // chaque groupe a au moins son pattern 1
    }
    for (auto& group : names)
        group.fill ({});
    for (auto& group : memos)
        group.fill ({});
    current.fill (0);
    queue.fill (kNoQueue);
    start.fill (0);
    once.fill (Once());
    off.fill (true);                                 // aucun pattern actif au depart : on active en jouant
    scenes.fill (Scene());
    entries.clear();                                 // morceau vide
    loopA = loopB = -1;
    songEndAt = {};                                  // MA2
    tailRow = 0;
    songList = { SongSlot() };
    songIndex = 0;
    songJump = -1;
    songOn = false;
    loopOn = true;
    songEnded = false;
    songPos = songRows = songStart = 0;
    songStartOff = songSeek = songJumpSeek = 0;
    seekRow = -1;
    playedSongRow = -1;
    sceneNow = -1;
    sceneQueued = -1;
}

std::vector<Hit> Sequencer::hitsForRow (int row, double rowMs)
{
    std::vector<Hit> out;
    std::lock_guard<std::mutex> g (lock);
    playedSongRow = -1;                              // V6h
    playedPart = 1;                                  // MA2a
    // Toutes les notes de la case (accord compris)
    // early : la case est celle de la ligne suivante : seulement ses notes en avance ; sinon celles a l'heure ou en retard
    // (E2 : chaque note a sa force ; E2c : et son decalage, donc un accord peut etre a cheval sur les deux)
    auto add = [&out, rowMs] (int grp, int t, const Cell& c, bool early)
    {
        if (c.empty())
            return;
        const int gate = (int) (rowMs * (c.length - 0.1));
        const auto one = [&] (int n)
        {
            if (const int o = c.offsetOf (n); early == (o < 0))
                out.push_back ({ grp, t, n, c.velocityOf (n), gate, (early ? 1.0 : 0.0) + o / double (kTiming) });
        };
        one (c.note);
        for (int n : c.extra)
            if (n >= 0)
                one (n);
    };
    // SONG allume (ou saut demande) pendant la lecture : on attend le debut de la mesure
    const bool waiting = songOn && songJump >= 0 && waitInBar (row) != 0;   // Song 3 : une vraie mesure (avant : toujours 16 lignes)
    const bool songPlays = songOn && ! entries.empty() && ! waiting;
    if (waiting && tailRow > 0 && ! entries.empty() && songPos >= (int) entries.size())   // MA2 : apres les scenes : toujours pas de patterns
        return out;
    if (songPlays && songJump >= 0)                  // saut demande : en debut de mesure
    {
        tailRow = 0;
        songPos = std::clamp (songJump, 0, (int) entries.size() - 1);
        songRows = 0;
        songJump = -1;
        songSeek = songJumpSeek;                     // curseur libre : au milieu du bloc
        songJumpSeek = 0;
        gridShift = ((row % kRowsPerBar) + kRowsPerBar) % kRowsPerBar;   // toujours 0 si tout etait en 4/4
        seekTailLocked();                            // MA2
    }
    if (songPlays)                                   // morceau : debut d'une entree ?
    {
        if (songRows == 0 || songPos >= (int) entries.size())
        {
            if (songPos >= (int) entries.size())
            {
                if (tailRow < tailLocked())          // MA2 : les scenes sont finies, l'audio continue jusqu'a END
                {
                    const int scenesEnd = rowsBefore (songPos);
                    if (anchorRow < 0)               // depart au milieu : la mesure du dernier bloc continue
                    {
                        anchorMeter = sceneMeterLocked (entries.back().scene);
                        anchorRow = std::max (0, row - tailRow - (scenesEnd - rowsBefore (songPos - 1)));
                    }
                    playedSongRow = scenesEnd + tailRow++;
                    if (loopOn && tailRow == tailLocked())   // MA2a : le retour tombe juste a END, pas au 1/16 suivant
                        playedPart = std::clamp (songEndAt.row - playedSongRow, 0.0, 1.0);
                    return out;
                }
                tailRow = 0;
                const bool toZone = loopOn && loopA >= 0 && loopB + 1 == (int) entries.size();   // MA2a
                if (! loopOn)
                {
                    songEnded = true;                // fin : l'horloge s'arrete
                    songPos = songStart;
                    songRows = 0;
                    return out;
                }
                songPos = toZone ? loopA : 0;
            }
            tailRow = 0;
            startEntry (row);
        }
        playedSongRow = rowsBefore (songPos) + songRows;   // V6h : ou en est le morceau a cette ligne
    }
    if (sceneQueued >= 0 && std::all_of (queue.begin(), queue.end(), [] (int q) { return q == kNoQueue; }))
    {
        sceneNow = sceneQueued;                      // la scene en attente est partie
        sceneQueued = -1;
        ++sceneStarts;                               // V6t : ses effets s'appliquent maintenant
    }
    for (int grp = 0; grp < session::kGroups; ++grp)
    {
        const size_t gi = (size_t) grp;
        // Debut du pattern : le pattern demande (ou le silence) prend la place
        // (Drums 2b : pendant un FILL joue une fois, il attend la fin du FILL ; juste apres, il part tout de suite)
        Once& o = once[gi];
        const bool afterOnce = std::exchange (o.ended, false);
        if (queue[gi] != kNoQueue && o.slot < 0
            && (afterOnce || ((row - start[gi]) % cur (grp).length + cur (grp).length) % cur (grp).length == 0))
        {
            if (queue[gi] == kOff)
                off[gi] = true;
            else
            {
                current[gi] = queue[gi];
                off[gi] = false;
            }
            start[gi] = row;
            queue[gi] = kNoQueue;
        }
        if (o.slot >= 0 && ! store[gi][(size_t) o.slot])
            o = {};
        if (o.slot >= 0)                             // Drums 2b : le FILL, a la place du pattern (qui avance dessous)
        {
            const Pattern& f = *store[gi][(size_t) o.slot];
            const int pos = ((row - o.anchor) % f.length + f.length) % f.length;
            const bool last = pos == f.length - 1;
            const Pattern* after = &f;               // les notes en avance de la ligne suivante : de ce qui vient apres
            int next = (pos + 1) % f.length;
            if (last && o.more == 0)
            {
                const bool silent = queue[gi] != kNoQueue ? queue[gi] == kOff : off[gi];
                after = silent ? nullptr : queue[gi] >= 0 ? store[gi][(size_t) queue[gi]].get() : &cur (grp);
                next = queue[gi] >= 0 || ! after ? 0 : ((row + 1 - start[gi]) % after->length + after->length) % after->length;
            }
            for (int t = 0; t < kTracks; ++t)
            {
                add (grp, t, f.rows[(size_t) pos][(size_t) t], false);
                if (after)
                    add (grp, t, after->rows[(size_t) next][(size_t) t], true);
            }
            if (last && --o.more < 0)
            {
                o = {};
                o.ended = true;
            }
            continue;
        }
        if (off[gi])
            continue;
        const Pattern& p = cur (grp);
        const int local = ((row - start[gi]) % p.length + p.length) % p.length;
        const int r = local, next = (local + 1) % p.length;
        for (int t = 0; t < kTracks; ++t)
        {
            add (grp, t, p.rows[(size_t) r][(size_t) t], false);     // a l'heure ou en retard
            add (grp, t, p.rows[(size_t) next][(size_t) t], true);   // ligne suivante, en avance
        }
    }
    if (songPlays && ++songRows >= songLen)          // entree finie : la suivante
    {
        ++songPos;
        songRows = 0;
        if (loopOn && loopA >= 0 && loopB < (int) entries.size() && songPos > loopB
            && (songPos < (int) entries.size() || tailLocked() == 0))   // MA2a : la zone contient la derniere scene : d'abord jusqu'a END
            songPos = loopA;                         // Loop sur la zone choisie
    }
    return out;
}

// ------------------------------------------------------------ morceau (Song)

void Sequencer::startEntry (int row)
{
    const SongEntry& e = entries[(size_t) songPos];
    if (e.scene >= 0 && e.scene < kPatternSlots && scenes[(size_t) e.scene].used)
    {
        const Scene& s = scenes[(size_t) e.scene];
        for (int grp = 0; grp < session::kGroups; ++grp)
        {
            const size_t gi = (size_t) grp;
            const int v = s.pattern[gi];
            if (v == kFree)                          // libre : il garde son pattern
                continue;
            queue[gi] = kNoQueue;
            if (v == kOff)
                off[gi] = true;
            else
            {
                if (! store[gi][(size_t) v])
                    store[gi][(size_t) v] = std::make_unique<Pattern>();
                current[gi] = v;
                off[gi] = false;
            }
            start[gi] = row - songSeek;              // tous ensemble (curseur libre : deja avances)
            once[gi] = {};                           // Drums 2b : la scene du morceau gagne
        }
        sceneNow = e.scene;
        ++sceneStarts;                               // V6t : morceau : la scene de l'entree demarre
    }
    songLen = std::max (1, entryRowsLocked (e));
    songRows = std::clamp (songSeek, 0, songLen - 1);
    songSeek = 0;
    anchorRow = row - songRows;                      // Song 3 : le bloc commence une mesure
    anchorMeter = sceneMeterLocked (e.scene);
}

// ------------------------------------------------------------ signature des blocs (Song 3)

int Sequencer::sceneMeterLocked (int scene) const
{
    if (scene < 0 || scene >= kPatternSlots || ! scenes[(size_t) scene].used)
        return kMeter44;
    for (int grp = 0; grp < session::kGroups; ++grp)
    {
        const int v = scenes[(size_t) scene].pattern[(size_t) grp];
        if (v >= 0 && store[(size_t) grp][(size_t) v] && store[(size_t) grp][(size_t) v]->meter != kMeter44)
            return store[(size_t) grp][(size_t) v]->meter;
    }
    return kMeter44;
}

bool Sequencer::plainSong() const
{
    return std::all_of (entries.begin(), entries.end(), [this] (const SongEntry& e) { return sceneMeterLocked (e.scene) == kMeter44; });
}

static int into (int row, int from, int steps) { return ((row - from) % steps + steps) % steps; }

int Sequencer::waitInBar (int row) const
{
    if (anchorRow >= 0)                              // le morceau joue deja
        return plainSong() && anchorMeter == kMeter44 ? into (row, gridShift, kRowsPerBar) : into (row, anchorRow, kMeters[(size_t) anchorMeter].steps);
    for (int grp = 0; grp < session::kGroups; ++grp)   // des patterns jouent : le 1er qui n'est pas en 4/4 donne la mesure
        if (const Pattern& p = cur (grp); ! off[(size_t) grp] && p.meter != kMeter44)
            return into (row, start[(size_t) grp], p.length) % kMeters[(size_t) p.meter].steps;
    return into (row, gridShift, kRowsPerBar);
}

Sequencer::Pulse Sequencer::pulse (int row, int group) const
{
    std::lock_guard<std::mutex> g (lock);
    if (songOn && anchorRow >= 0 && ! (plainSong() && anchorMeter == kMeter44))
        return { anchorMeter, into (row, anchorRow, kMeters[(size_t) anchorMeter].steps) };
    const Pattern& p = cur (group);
    if (p.meter == kMeter44)
        return { kMeter44, into (row, gridShift, kRowsPerBar) };
    return { p.meter, into (row, start[(size_t) group], p.length) % kMeters[(size_t) p.meter].steps };
}

int Sequencer::meterNow (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    if (! songOn || entries.empty() || plainSong())
        return cur (group).meter;
    if (anchorRow >= 0)
        return anchorMeter;
    return sceneMeterLocked (entries[(size_t) std::clamp (songJump >= 0 ? songJump : songPos, 0, (int) entries.size() - 1)].scene);
}

SongBars Sequencer::songBars() const
{
    std::lock_guard<std::mutex> g (lock);
    SongBars b;
    for (const SongEntry& e : entries)
    {
        b.rows.push_back (b.rows.back() + std::max (1, entryRowsLocked (e)));
        b.meters.push_back (sceneMeterLocked (e.scene));
        b.plain = b.plain && b.meters.back() == kMeter44;
    }
    return b;
}

int Sequencer::sceneRowsLocked (int scene) const
{
    if (scene < 0 || scene >= kPatternSlots || ! scenes[(size_t) scene].used)
        return kRowsPerBar;
    int rows = 0;
    for (int grp = 0; grp < session::kGroups; ++grp)
    {
        const int v = scenes[(size_t) scene].pattern[(size_t) grp];
        if (v >= 0 && store[(size_t) grp][(size_t) v])
            rows = std::max (rows, store[(size_t) grp][(size_t) v]->length);
    }
    return rows > 0 ? rows : kRowsPerBar;
}

int Sequencer::entryRowsLocked (const SongEntry& e) const
{
    if (e.bars > 0)
        return (int) std::lround (e.bars * kRowsPerBar);
    return std::max (1, (int) std::lround (sceneRowsLocked (e.scene) * e.repeats));
}

int Sequencer::sceneRows (int scene) const
{
    std::lock_guard<std::mutex> g (lock);
    return sceneRowsLocked (scene);
}

int Sequencer::entryRows (const SongEntry& e) const
{
    std::lock_guard<std::mutex> g (lock);
    return entryRowsLocked (e);
}

std::vector<SongEntry> Sequencer::song() const
{
    std::lock_guard<std::mutex> g (lock);
    return entries;
}

void Sequencer::setSong (const std::vector<SongEntry>& list)
{
    std::lock_guard<std::mutex> g (lock);
    entries = list;
    if ((int) entries.size() > kSongMax)
        entries.resize ((size_t) kSongMax);
    const int oldStart = songStart;
    songStart = std::clamp (songStart, 0, std::max (0, (int) entries.size() - 1));
    // V6w : le curseur ne sort pas de son bloc. Bloc raccourci (ou disparu) : debut de son bloc,
    // comme quand on choisit un bloc (avant : le curseur restait affiche plus loin, dans le bloc
    // suivant, alors que Play partait de la fin de son bloc).
    const auto blockRows = [this] (int e)
    {
        return (e >= 0 && e < (int) entries.size() ? std::max (1, entryRowsLocked (entries[(size_t) e])) : 1)
             + (e + 1 == (int) entries.size() ? tailLocked() : 0);   // MA2 : ou apres les scenes, avant END
    };
    if (songStart != oldStart || songStartOff >= blockRows (songStart))
        songStartOff = 0;
    if (songJump >= 0 && songJumpSeek >= blockRows (std::min (songJump, (int) entries.size() - 1)))
        songJumpSeek = 0;                            // saut prevu (en lecture) : pareil
    if (loopB >= (int) entries.size())               // zone de boucle hors du morceau : effacee
        loopA = loopB = -1;
    if (songPos > (int) entries.size())
        songPos = (int) entries.size();
}

bool Sequencer::songMode() const
{
    std::lock_guard<std::mutex> g (lock);
    return songOn;
}

void Sequencer::setSongMode (bool on)
{
    std::lock_guard<std::mutex> g (lock);
    if (on && ! songOn)                              // le morceau reprend au curseur,
    {                                                // au debut de la mesure (sans couper)
        songJump = songStart;
        songJumpSeek = songStartOff;
    }
    if (! on)
    {
        songJump = -1;
        tailRow = 0;                                 // MA2
        if (anchorRow >= 0 && ! (plainSong() && anchorMeter == kMeter44))   // Song 3 : les patterns continuent sur la mesure du bloc
            gridShift = anchorRow % kRowsPerBar;
        anchorRow = -1;
    }
    songOn = on;
}

// ------------------------------------------------------------ MA2 : le repere END

int Sequencer::tailLocked() const
{
    return songEndAt.kind == SongEnd::None || entries.empty() ? 0
         : std::max (0, (int) std::ceil (std::min (songEndAt.row, 1.0e6) - 1e-3) - rowsBefore ((int) entries.size()));
}

// Le curseur est apres les scenes : pas de bloc a jouer, seulement ce qui reste avant END
void Sequencer::seekTailLocked()
{
    if (songPos < 0 || songPos + 1 != (int) entries.size())
        return;
    const int len = std::max (1, entryRowsLocked (entries[(size_t) songPos]));
    if (songSeek < len)
        return;
    tailRow = songSeek - len;
    songSeek = songRows = 0;
    ++songPos;
}

SongEnd Sequencer::songEnd() const
{
    std::lock_guard<std::mutex> g (lock);
    return songEndAt;
}

void Sequencer::setSongEnd (const SongEnd& end)
{
    std::lock_guard<std::mutex> g (lock);
    songEndAt = end;
    fixCursorLocked();
}

void Sequencer::setAudioEnd (double row, bool sure)
{
    std::lock_guard<std::mutex> g (lock);
    const auto to = [&] (double was) { return sure ? row : std::max (was, row); };   // un disque debranche ne raccourcit pas le morceau
    for (SongSlot& s : songList)
        if (s.end.kind == SongEnd::Audio)
            s.end.row = to (s.end.row);
    if (songEndAt.kind == SongEnd::Audio && songEndAt.row != to (songEndAt.row))
    {
        songEndAt.row = to (songEndAt.row);
        fixCursorLocked();
    }
}

double Sequencer::rowPart() const
{
    std::lock_guard<std::mutex> g (lock);
    return playedPart;
}

int Sequencer::songTail() const
{
    std::lock_guard<std::mutex> g (lock);
    return tailLocked();
}

void Sequencer::fixCursorLocked()                    // END a recule : le curseur ne reste pas apres lui
{
    if (entries.empty())
        return;
    const int len = std::max (1, entryRowsLocked (entries[(size_t) std::clamp (songStart, 0, (int) entries.size() - 1)]));
    if (songStart + 1 == (int) entries.size() && songStartOff >= len + tailLocked())
        songStartOff = 0;
}

bool Sequencer::songLoop() const
{
    std::lock_guard<std::mutex> g (lock);
    return loopOn;
}

void Sequencer::setSongLoop (bool on)
{
    std::lock_guard<std::mutex> g (lock);
    loopOn = on;
}

void Sequencer::songStartFrom (int entry, bool atBar)
{
    std::lock_guard<std::mutex> g (lock);
    songStart = std::clamp (entry, 0, std::max (0, (int) entries.size() - 1));
    songStartOff = 0;                                // le curseur au debut du bloc
    if (atBar)                                       // en lecture : a la fin de la mesure, sans a-coup
    {
        songJump = songStart;
        songJumpSeek = 0;
        return;
    }
    songJump = -1;
    songPos = songStart;
    songRows = 0;
    songStartOff = songSeek = 0;
    seekRow = rowsBefore (songStart);                // l'horloge repart de la (mesures justes)
    anchorRow = -1;                                  // Song 3 : jusqu'au depart du bloc
}

int Sequencer::rowsBefore (int entry) const
{
    int rows = 0;
    for (int i = 0; i < entry && i < (int) entries.size(); ++i)
        rows += std::max (1, entryRowsLocked (entries[(size_t) i]));
    return rows;
}

void Sequencer::songSeekRow (int absRow, bool atBar)
{
    std::lock_guard<std::mutex> g (lock);
    if (entries.empty())
        return;
    int e = 0, before = 0;
    absRow = std::max (0, absRow);
    for (; e < (int) entries.size(); ++e)
    {
        const int len = std::max (1, entryRowsLocked (entries[(size_t) e]));
        if (absRow < before + len)
            break;
        before += len;
    }
    if (e >= (int) entries.size())                   // apres la fin : debut du dernier bloc
    {
        const bool inTail = absRow < before + tailLocked();   // MA2 : sauf avant END
        e = (int) entries.size() - 1;
        before -= std::max (1, entryRowsLocked (entries[(size_t) e]));
        absRow = inTail ? absRow : before;
    }
    songStart = e;
    songStartOff = absRow - before;
    if (atBar)                                       // en lecture : a la fin de la mesure
    {
        songJump = e;
        songJumpSeek = songStartOff;
        return;
    }
    songJump = -1;
    songPos = e;
    songRows = 0;
    songSeek = songStartOff;
    seekRow = absRow;
    anchorRow = -1;                                  // Song 3
    gridShift = 0;
    tailRow = 0;
    seekTailLocked();                                // MA2
}

int Sequencer::songCursorRow() const
{
    std::lock_guard<std::mutex> g (lock);
    return rowsBefore (std::clamp (songStart, 0, std::max (0, (int) entries.size() - 1))) + songStartOff;
}

int Sequencer::songPlayRow() const
{
    std::lock_guard<std::mutex> g (lock);
    return rowsBefore (songPos) + (songPos >= (int) entries.size() ? tailRow : songRows);   // MA2
}

int Sequencer::alignRow (int group, int fromRow, int localRow) const
{
    std::lock_guard<std::mutex> g (lock);
    const int len = std::max (1, cur (group).length);
    const int now = ((fromRow - start[(size_t) group]) % len + len) % len;
    return fromRow + ((localRow - now) % len + len) % len;
}

int Sequencer::peekSeekRow() const
{
    std::lock_guard<std::mutex> g (lock);
    return seekRow;
}

int Sequencer::lastSongRow() const
{
    std::lock_guard<std::mutex> g (lock);
    return playedSongRow;
}

int Sequencer::takeSeekRow()
{
    std::lock_guard<std::mutex> g (lock);
    const int r = seekRow;
    seekRow = -1;
    return r;
}

void Sequencer::storeSong()
{
    SongSlot& s = songList[(size_t) songIndex];
    s.entries = entries;
    s.loop = loopOn;
    s.loopFrom = loopA;
    s.loopTo = loopB;
    s.end = songEndAt;                               // MA2
}

void Sequencer::loadSong (int index)
{
    songIndex = std::clamp (index, 0, (int) songList.size() - 1);
    const SongSlot& s = songList[(size_t) songIndex];
    entries = s.entries;
    loopOn = s.loop;
    loopA = s.loopFrom;
    loopB = s.loopTo;
    songEndAt = s.end;                               // MA2
    tailRow = 0;
    songStart = songPos = songRows = 0;
    songStartOff = songSeek = songJumpSeek = 0;
    songJump = -1;
    anchorRow = -1;                                  // Song 3
}

std::vector<SongSlot> Sequencer::allSongs() const
{
    std::lock_guard<std::mutex> g (lock);
    std::vector<SongSlot> out = songList;
    SongSlot& s = out[(size_t) songIndex];
    s.entries = entries;
    s.loop = loopOn;
    s.loopFrom = loopA;
    s.loopTo = loopB;
    s.end = songEndAt;                               // MA2
    return out;
}

void Sequencer::setAllSongs (const std::vector<SongSlot>& list, int current)
{
    std::lock_guard<std::mutex> g (lock);
    songList = list.empty() ? std::vector<SongSlot> { SongSlot() } : list;
    if ((int) songList.size() > kSongsMax)
        songList.resize ((size_t) kSongsMax);
    loadSong (current);
}

int Sequencer::currentSong() const
{
    std::lock_guard<std::mutex> g (lock);
    return songIndex;
}

void Sequencer::switchSong (int index)
{
    std::lock_guard<std::mutex> g (lock);
    if (index < 0 || index >= (int) songList.size() || index == songIndex)
        return;
    storeSong();
    loadSong (index);
}

int Sequencer::songFrom() const
{
    std::lock_guard<std::mutex> g (lock);
    return songStart;
}

void Sequencer::songPosition (int& entry, int& rowInEntry) const
{
    std::lock_guard<std::mutex> g (lock);
    entry = songPos;                                 // MA2 : apres les scenes : leur nombre, et les lignes jouees depuis
    rowInEntry = songPos >= (int) entries.size() ? tailRow : songRows;
}

void Sequencer::setSongLoopRange (int from, int to)
{
    std::lock_guard<std::mutex> g (lock);
    if (from < 0 || to < from)
        loopA = loopB = -1;
    else
    {
        loopA = from;
        loopB = to;
    }
}

void Sequencer::songLoopRange (int& from, int& to) const
{
    std::lock_guard<std::mutex> g (lock);
    from = loopA;
    to = loopB;
}

bool Sequencer::takeSongEnd()
{
    std::lock_guard<std::mutex> g (lock);
    const bool was = songEnded;
    songEnded = false;
    return was;
}

Sequencer::Written Sequencer::record (int group, int track, int note, int velocity, double rowPos, bool merge, const std::vector<Written>& held,
                                      const Written* join, bool add)
{
    std::lock_guard<std::mutex> g (lock);
    Pattern& p = cur (group);
    rowPos -= start[(size_t) group];                 // position dans le pattern du groupe
    // Ligne la plus proche : 2e moitie d'une ligne -> ligne suivante, en avance
    int row = (int) std::floor (rowPos);
    int offset = (int) std::lround ((rowPos - row) * kTiming);
    if (offset > kTiming / 2)
    {
        ++row;
        offset -= kTiming;
    }
    row = ((row % p.length) + p.length) % p.length;
    const bool oneKey = merge;                       // accord d'une seule touche (Chords, Repeat) : toutes ses notes ensemble
    bool added = false;
    if (join != nullptr && join->group == group && join->track == track && join->row >= 0 && join->row < p.length
        && ! p.rows[(size_t) join->row][(size_t) track].empty())
    {
        // C2 : meme accord, meme si ce doigt tombe apres le milieu de la ligne (12/24 au plus : la fin de sa moitie)
        const double late = std::remainder (rowPos - join->row, (double) p.length);
        row = join->row;
        offset = Cell::inRow ((int) std::lround (late * kTiming));
        merge = true;
        added = join->added;
    }
    Cell& c = p.rows[(size_t) row][(size_t) track];
    for (const Written& w : held)
        if (w.group == group && w.row == row && w.track == track)
        {
            merge = true;
            added |= w.added;
        }
    const bool alone = c.chordSize() == 1 && c.note == note;   // la meme note, seule : refaite entierement
    if (! c.empty() && (merge || (add && ! alone)))  // accord joue, ou notes d'avant gardees : dans la meme case
    {
        if (oneKey)                                  // d'un bloc : le moment de sa premiere note
            offset = c.offsetOf (join != nullptr && join->note >= 0 ? join->note : c.note);
        added |= ! merge;
        bool there = c.note == note;
        for (int e : c.extra)
            there |= e == note;
        if (! there)
        {
            const auto place = std::find (c.extra.begin(), c.extra.end(), -1);
            if (place == c.extra.end())
                return { -1, row, track, note, false, true };
            *place = note;
        }
        if (! there || add)                          // E2 (choix 3a) : la force jouee ; E2d (choix 1a) : le moment de chaque doigt
        {
            c.setVelocityOf (note, velocity);
            c.setOffsetOf (note, offset);
        }
    }
    else
        c = { note, velocity, 1, offset };
    if (off[(size_t) group] && queue[(size_t) group] == kNoQueue)
        off[(size_t) group] = false;                 // enregistrement : le pattern s'active
    return { group, row, track, note, added, false };
}

void Sequencer::setLength (const Written& w, double rows)
{
    if (w.group < 0)
        return;
    std::lock_guard<std::mutex> g (lock);
    Cell& c = cur (w.group).rows[(size_t) w.row][(size_t) w.track];
    if (c.empty())
        return;
    const int length = std::clamp ((int) std::lround (rows), 1, kMaxRows);
    c.length = w.added ? std::max (c.length, length) : length;   // C2 : une seule duree par case, la plus longue
}

void Sequencer::copyPattern (int group, Pattern& to) const
{
    std::lock_guard<std::mutex> g (lock);
    to = cur (group);
}

Pattern Sequencer::pattern (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return cur (group);
}

void Sequencer::setCell (int group, int row, int track, const Cell& c)
{
    std::lock_guard<std::mutex> g (lock);
    cur (group).rows[(size_t) row][(size_t) track] = c;
    if (! c.empty() && off[(size_t) group] && queue[(size_t) group] == kNoQueue)
        off[(size_t) group] = false;                 // une note ecrite : le pattern s'active
}

void Sequencer::setPatternLength (int group, int length)
{
    std::lock_guard<std::mutex> g (lock);
    cur (group).length = std::clamp (length, 1, kMaxRows);
}

bool Sequencer::samePattern (int group, const Pattern& p) const
{
    std::lock_guard<std::mutex> g (lock);
    const Pattern& now = cur (group);
    return now.length == p.length && now.meter == p.meter
           && std::equal (now.rows.begin(), now.rows.begin() + std::clamp (now.length, 0, kMaxRows), p.rows.begin());
}

int Sequencer::patternLength (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return cur (group).length;
}

void Sequencer::clear (int group)
{
    std::lock_guard<std::mutex> g (lock);
    for (auto& row : cur (group).rows)
        row.fill ({});
}

void Sequencer::setGroupOff (int group, bool isOff)
{
    std::lock_guard<std::mutex> g (lock);
    off[(size_t) group] = isOff;
}

bool Sequencer::groupOff (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return off[(size_t) group];
}

void Sequencer::setPattern (int group, const Pattern& p)
{
    std::lock_guard<std::mutex> g (lock);
    cur (group) = p;
}

// ------------------------------------------------------------ patterns

int Sequencer::currentPattern (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return current[(size_t) group];
}

bool Sequencer::hasPattern (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    return index >= 0 && index < kPatternSlots && store[(size_t) group][(size_t) index] != nullptr;
}

std::array<NoteUse, kTracks> Sequencer::noteUse (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    std::array<NoteUse, kTracks> out {};
    std::array<std::array<bool, 128>, kTracks> seen {};
    for (const auto& p : store[(size_t) group])
        if (p)
            for (int r = 0; r < std::min (p->length, kMaxRows); ++r)
                for (int t = 0; t < kTracks; ++t)
                {
                    const Cell& c = p->rows[(size_t) r][(size_t) t];
                    const auto one = [&] (int n)
                    {
                        if (n < 0 || n > 127)
                            return;
                        NoteUse& u = out[(size_t) t];
                        ++u.notes;
                        u.low = u.low < 0 ? n : std::min (u.low, n);
                        u.high = std::max (u.high, n);
                        u.pitches += ! std::exchange (seen[(size_t) t][(size_t) n], true);
                    };
                    one (c.note);
                    for (int n : c.extra)
                        if (! c.empty())
                            one (n);
                }
    return out;
}

ShiftCheck Sequencer::checkShift (const NoteShift& s) const
{
    std::lock_guard<std::mutex> g (lock);
    ShiftCheck out;
    for (int grp = 0; grp < session::kGroups; ++grp)
        for (const auto& p : store[(size_t) grp])
            for (int r = 0; p && r < kMaxRows; ++r)
                for (int t = 0; t < kTracks; ++t)
                {
                    const Cell& c = p->rows[(size_t) r][(size_t) t];
                    const size_t i = (size_t) (grp * kTracks + t);
                    if (c.empty() || s.from[i] >= 128)
                        continue;
                    const auto one = [&] (int n)
                    {
                        if (n < 0 || n < s.from[i])
                            return;
                        out.notes += r < p->length;
                        if (const int to = n + s.step; out.track < 0 && (to < 0 || to > 127 || to < s.floor[i]))
                        {
                            out.track = (int) i;
                            out.note = n;
                        }
                    };
                    one (c.note);
                    for (int n : c.extra)
                        one (n);
                }
    return out;
}

void Sequencer::shiftNotes (const NoteShift& s)
{
    // Sur place : velocites, durees et decalages fins ne bougent pas. L'appelant a verifie (checkShift)
    std::lock_guard<std::mutex> g (lock);
    for (int grp = 0; grp < session::kGroups; ++grp)
        for (const auto& p : store[(size_t) grp])
            for (int r = 0; p && r < kMaxRows; ++r)
                for (int t = 0; t < kTracks; ++t)
                {
                    Cell& c = p->rows[(size_t) r][(size_t) t];
                    const int from = s.from[(size_t) (grp * kTracks + t)];
                    if (c.empty() || from >= 128)
                        continue;
                    const auto one = [&] (int& n)
                    {
                        if (n >= 0 && n >= from && n + s.step >= 0 && n + s.step <= 127)
                            n += s.step;
                    };
                    one (c.note);
                    for (int& n : c.extra)
                        one (n);
                }
}

bool Sequencer::groupHasNotes (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    if (group < 0 || group >= session::kGroups)
        return false;
    for (const auto& p : store[(size_t) group])
        if (p)
            for (int r = 0; r < std::min (p->length, kMaxRows); ++r)
                for (const Cell& c : p->rows[(size_t) r])
                    if (! c.empty())
                        return true;
    return false;
}

std::pair<int, int> Sequencer::patternShape (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    if (index < 0 || index >= kPatternSlots || ! store[(size_t) group][(size_t) index])
        return { 0, kMeter44 };
    const Pattern& p = *store[(size_t) group][(size_t) index];
    return { p.length, p.meter };
}

std::vector<Tick> Sequencer::patternTicks (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    std::vector<Tick> out;
    if (index < 0 || index >= kPatternSlots || ! store[(size_t) group][(size_t) index])
        return out;
    const Pattern& p = *store[(size_t) group][(size_t) index];
    for (int r = 0; r < std::min (p.length, kMaxRows); ++r)
    {
        int best = 0, offset = 0;                    // un trait par ligne : la note la plus forte
        for (const Cell& c : p.rows[(size_t) r])
            if (c.note >= 0 && c.velocity > best)
            {
                best = c.velocity;
                offset = c.offset;
            }
        if (best > 0)
            out.push_back ({ std::max (0.0f, (float) r + (float) offset / kTiming), best });
    }
    return out;
}

Pattern Sequencer::patternAt (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    if (index < 0 || index >= kPatternSlots || ! store[(size_t) group][(size_t) index])
        return {};
    return *store[(size_t) group][(size_t) index];
}

void Sequencer::setPatternAt (int group, int index, const Pattern& p)
{
    if (index < 0 || index >= kPatternSlots)
        return;
    std::lock_guard<std::mutex> g (lock);
    auto& slot = store[(size_t) group][(size_t) index];
    if (! slot)
        slot = std::make_unique<Pattern>();
    *slot = p;
}

void Sequencer::removePattern (int group, int index)
{
    if (index < 0 || index >= kPatternSlots)
        return;
    std::lock_guard<std::mutex> g (lock);
    auto& slot = store[(size_t) group][(size_t) index];
    names[(size_t) group][(size_t) index].clear();
    memos[(size_t) group][(size_t) index] = {};
    if (index == current[(size_t) group])            // le pattern choisi reste, vide
    {
        const int length = slot->length, meter = slot->meter;
        *slot = Pattern();
        slot->length = length;
        slot->meter = meter;
        return;
    }
    slot.reset();
    if (queue[(size_t) group] == index)
        queue[(size_t) group] = kNoQueue;
}

void Sequencer::swapPatterns (int group, int a, int b)
{
    if (a < 0 || a >= kPatternSlots || b < 0 || b >= kPatternSlots || a == b)
        return;
    std::lock_guard<std::mutex> g (lock);            // d'un seul coup : l'horloge ne voit jamais l'entre-deux
    const size_t gi = (size_t) group;
    std::swap (store[gi][(size_t) a], store[gi][(size_t) b]);
    std::swap (names[gi][(size_t) a], names[gi][(size_t) b]);
    std::swap (memos[gi][(size_t) a], memos[gi][(size_t) b]);
    const auto follow = [a, b] (int& v) { if (v == a) v = b; else if (v == b) v = a; };
    follow (current[gi]);
    follow (queue[gi]);
    follow (once[gi].slot);
    for (Scene& s : scenes)                          // verrouillees aussi : elles jouent toujours la meme chose
        follow (s.pattern[gi]);
}

std::string Sequencer::patternName (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    return index >= 0 && index < kPatternSlots ? names[(size_t) group][(size_t) index] : std::string();
}

std::string Sequencer::copyName (int group, const std::string& name, int fromSlot, int toSlot) const
{
    constexpr size_t kMax = kNameMax;                       // comme le nom d'un pattern (Rename, pilote)
    const auto trim = [] (std::string s)
    {
        while (! s.empty() && s.back() == ' ')
            s.pop_back();
        while (! s.empty() && s.front() == ' ')
            s.erase (s.begin());
        return s;
    };
    std::string base = trim (name);
    {                                                // « NOM #3 » -> « NOM » (on renumerote)
        size_t k = base.size();
        while (k > 0 && base[k - 1] >= '0' && base[k - 1] <= '9')
            --k;
        if (k < base.size() && k > 0 && base[k - 1] == '#')
            base = trim (base.substr (0, k - 1));
    }
    if (base.empty())
        base = "P" + std::to_string (fromSlot + 1);
    std::vector<std::string> taken;
    {
        std::lock_guard<std::mutex> g (lock);
        for (int i = 0; i < kPatternSlots; ++i)
            if (i != toSlot)
                taken.push_back (names[(size_t) group][(size_t) i]);
    }
    for (int n = 2; n < 1000; ++n)
    {
        const std::string tag = "#" + std::to_string (n);
        std::string s = base + " " + tag;
        if (s.size() > kMax)
            s = base + tag;
        if (s.size() > kMax)
            s = trim (base.substr (0, kMax - tag.size())) + tag;
        if (std::find (taken.begin(), taken.end(), s) == taken.end())
            return s;
    }
    return base;
}

void Sequencer::setPatternName (int group, int index, const std::string& name)
{
    if (index < 0 || index >= kPatternSlots)
        return;
    std::lock_guard<std::mutex> g (lock);
    names[(size_t) group][(size_t) index] = name;
}

Memo Sequencer::patternMemo (int group, int index) const
{
    std::lock_guard<std::mutex> g (lock);
    return index >= 0 && index < kPatternSlots && group >= 0 && group < session::kGroups ? memos[(size_t) group][(size_t) index] : Memo();
}

void Sequencer::setPatternMemo (int group, int index, const Memo& memo)
{
    if (index < 0 || index >= kPatternSlots || group < 0 || group >= session::kGroups)
        return;
    std::lock_guard<std::mutex> g (lock);
    memos[(size_t) group][(size_t) index] = memo;
}

void Sequencer::choose (int group, int index, bool playing)
{
    const size_t gi = (size_t) group;
    if (index != kOff)
    {
        if (index < 0 || index >= kPatternSlots)
            return;
        if (! store[gi][(size_t) index])                 // emplacement vide : un pattern vide
        {
            store[gi][(size_t) index] = std::make_unique<Pattern>();
            store[gi][(size_t) index]->length = cur (group).length;
            store[gi][(size_t) index]->meter = cur (group).meter;
        }
    }
    once[gi].more = 0;                               // Drums 2b : le FILL finit son passage, puis ce choix
    const bool same = index == kOff ? off[gi] : (index == current[gi] && ! off[gi]);
    if (playing && ! same)
        queue[gi] = index;                           // a la fin du pattern en cours
    else
    {
        queue[gi] = kNoQueue;
        if (index == kOff)
            off[gi] = true;
        else
        {
            current[gi] = index;
            off[gi] = false;
        }
    }
}

void Sequencer::selectPattern (int group, int index, bool playing)
{
    std::lock_guard<std::mutex> g (lock);
    choose (group, index, playing);
}

void Sequencer::playOnce (int group, int index)
{
    std::lock_guard<std::mutex> g (lock);
    const size_t gi = (size_t) group;
    if (index < 0 || index >= kPatternSlots || ! store[gi][(size_t) index])
        return;
    Once& o = once[gi];
    if (o.slot == index)
        o.more = std::min (o.more + 1, 7);
    else
        o = { index, 0, start[gi], false };
}

int Sequencer::oncePattern (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return once[(size_t) group].slot;
}

int Sequencer::patternMeter (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return cur (group).meter;
}

Pattern Sequencer::withMeter (const Pattern& p, int meter)
{
    meter = std::clamp (meter, 0, (int) kMeters.size() - 1);
    const int from = kMeters[(size_t) p.meter].steps, to = kMeters[(size_t) meter].steps;
    const int bars = std::clamp ((p.length + from - 1) / from, 1, kMaxRows / to);
    Pattern out;
    out.meter = meter;
    out.length = bars * to;
    for (int b = 0; b < bars; ++b)
        for (int k = 0; k < std::min (from, to); ++k)
            if (b * from + k < p.length)
                out.rows[(size_t) (b * to + k)] = p.rows[(size_t) (b * from + k)];
    return out;
}

int Sequencer::queuedPattern (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    return queue[(size_t) group];
}

int Sequencer::localRow (int group, int row) const
{
    std::lock_guard<std::mutex> g (lock);
    const int length = cur (group).length;
    return ((row - start[(size_t) group]) % length + length) % length;
}

void Sequencer::resetPlayback()
{
    std::lock_guard<std::mutex> g (lock);
    songPos = songStart;                             // le morceau repart du curseur (bloc + lignes)
    songRows = 0;
    songJump = -1;
    songSeek = songStartOff;
    seekRow = songOn ? rowsBefore (songStart) + songStartOff : -1;
    anchorRow = -1;                                  // Song 3
    gridShift = 0;
    tailRow = 0;
    if (! entries.empty())
        seekTailLocked();                            // MA2
    for (int grp = 0; grp < session::kGroups; ++grp)
    {
        const size_t gi = (size_t) grp;
        if (queue[gi] != kNoQueue)
            choose (grp, queue[gi], false);
        start[gi] = 0;
        once[gi] = {};                               // Drums 2b : STOP pendant un FILL : A ou B
    }
}

GroupPatterns Sequencer::groupPatterns (int group) const
{
    std::lock_guard<std::mutex> g (lock);
    GroupPatterns gp;
    const size_t gi = (size_t) group;
    for (int i = 0; i < kPatternSlots; ++i)
        if (store[gi][(size_t) i])
        {
            gp.patterns.push_back ({ i, *store[gi][(size_t) i] });
            if (! names[gi][(size_t) i].empty())
                gp.names.push_back ({ i, names[gi][(size_t) i] });
            if (! memos[gi][(size_t) i].empty())
                gp.memos.push_back ({ i, memos[gi][(size_t) i] });
        }
    gp.current = current[gi];
    gp.off = off[gi];
    return gp;
}

void Sequencer::setGroupPatterns (int group, const GroupPatterns& gp)
{
    std::lock_guard<std::mutex> g (lock);
    const size_t gi = (size_t) group;
    for (auto& slot : store[gi])
        slot.reset();
    names[gi].fill ({});
    memos[gi].fill ({});
    for (const auto& [i, p] : gp.patterns)
        if (i >= 0 && i < kPatternSlots)
            store[gi][(size_t) i] = std::make_unique<Pattern> (p);
    for (const auto& [i, n] : gp.names)
        if (i >= 0 && i < kPatternSlots)
            names[gi][(size_t) i] = n;
    for (const auto& [i, m] : gp.memos)
        if (i >= 0 && i < kPatternSlots)
            memos[gi][(size_t) i] = m;
    current[gi] = std::clamp (gp.current, 0, kPatternSlots - 1);
    if (! store[gi][(size_t) current[gi]])
        store[gi][(size_t) current[gi]] = std::make_unique<Pattern>();
    off[gi] = gp.off;
    queue[gi] = kNoQueue;
    once[gi] = {};
}

void Sequencer::clearGroupPatterns (int group, int length)
{
    GroupPatterns gp;
    Pattern p;
    p.length = std::clamp (length, 1, kMaxRows);
    gp.patterns.push_back ({ 0, p });
    setGroupPatterns (group, gp);
}

// ------------------------------------------------------------ scenes

Scene Sequencer::scene (int index) const
{
    std::lock_guard<std::mutex> g (lock);
    return index >= 0 && index < kPatternSlots ? scenes[(size_t) index] : Scene();
}

void Sequencer::setScene (int index, const Scene& s)
{
    if (index < 0 || index >= kPatternSlots)
        return;
    std::lock_guard<std::mutex> g (lock);
    scenes[(size_t) index] = s;
    if (! s.used && sceneNow == index)
        sceneNow = -1;
}

std::array<int, session::kGroups> Sequencer::currentCombo() const
{
    std::lock_guard<std::mutex> g (lock);
    std::array<int, session::kGroups> out {};
    for (size_t gi = 0; gi < out.size(); ++gi)
        out[gi] = queue[gi] != kNoQueue ? queue[gi] : off[gi] ? kOff : current[gi];
    return out;
}

void Sequencer::launchScene (int index, bool playing)
{
    std::lock_guard<std::mutex> g (lock);
    if (index < 0 || index >= kPatternSlots || ! scenes[(size_t) index].used)
        return;
    const Scene& s = scenes[(size_t) index];
    for (int grp = 0; grp < session::kGroups; ++grp)
        if (s.pattern[(size_t) grp] != kFree)        // groupe libre : il garde son pattern
            choose (grp, s.pattern[(size_t) grp], playing);
    if (playing)                                     // elle devient « la scene » quand ses patterns partent
        sceneQueued = index;
    else
    {
        sceneNow = index;
        sceneQueued = -1;
        ++sceneStarts;                               // V6t : a l'arret : tout de suite
    }
}

int Sequencer::queuedScene() const
{
    std::lock_guard<std::mutex> g (lock);
    return sceneQueued;
}

int Sequencer::currentScene() const
{
    std::lock_guard<std::mutex> g (lock);
    return sceneNow;
}

void Sequencer::setCurrentScene (int index)
{
    std::lock_guard<std::mutex> g (lock);
    sceneNow = index;
}

} // namespace seq
