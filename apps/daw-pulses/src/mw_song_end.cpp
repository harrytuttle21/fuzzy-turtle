// Fuzzy DAW Pulses — MA2 (01/01/2027) : la vraie fin de l'audio. Le repere END : apres les scenes, les patterns se taisent et l'audio
// continue jusqu'a lui (lecture, boucle de la Song, export). Et « Loop This Block » : PLAY SONG eteint, l'audio seul tourne sur la
// duree exacte d'un son. Sans repere ni boucle, rien ne change. Licence : GPLv3.
#include "main_window.h"
#include "engine_link.h"
#include "multi_view.h"
#include "song_view.h"
#include "track_header.h"
#include "transport.h"

#include <QMenu>
#include <QStatusBar>

#include <cmath>

double MainWindow::lastSound (bool* sure) const
{
    double end = 0;
    bool all = true;
    for (int t = 0; t < std::min ((int) state.multi.size(), 16); ++t)
        for (const session::Clip& c : state.multi[t].clips)
            if (c.known())
                end = std::max (end, c.start + c.shown());
            else
                all = false;
    if (sure != nullptr)
        *sure = all;
    return end;
}

double MainWindow::scenesSeconds() const { return sequencer.songBars().rows.back() * transport->rowSeconds(); }

double MainWindow::songEndSeconds() const
{
    const seq::SongEnd end = sequencer.songEnd();
    return end.kind == seq::SongEnd::None || sequencer.song().empty() ? -1 : std::max (scenesSeconds(), end.row * transport->rowSeconds());
}

bool MainWindow::audioLoop (double& from, double& to) const
{
    from = to = -1;
    bool sure = false;
    if (state.loopAllAudio)
    {
        to = lastSound (&sure);
        from = to > 0 ? 0 : -1;
    }
    else
        for (int t = 0; t < std::min ((int) state.multi.size(), 16); ++t)
            for (const session::Clip& c : state.multi[t].clips)
                if (c.loop && c.known())
                {
                    from = c.start;
                    to = c.start + c.shown();
                }
    return from >= 0 && to > from;
}

// Appele a chaque changement des pistes (multiChanged, syncMultiTimeline) : il ne fait rien si rien n'a bouge
void MainWindow::syncSongEnd()
{
    bool sure = false;
    const double rows = lastSound (&sure) * state.multiBpm * 4 / 60;
    sequencer.setAudioEnd (std::round (rows * 1e4) / 1e4, sure);
    double from = -1, to = -1;
    audioLoop (from, to);
    transport->setAudioLoop (from, to);
}

void MainWindow::moveSongEnd (const seq::SongEnd& end)
{
    if (sequencer.song().empty() || (end.kind == sequencer.songEnd().kind && (end.kind != seq::SongEnd::Fixed || end == sequencer.songEnd())))
        return;
    rememberPatterns (-1, tr ("END"));
    sequencer.setSongEnd (end);
    multiChanged();
    refreshCounter (counterRow);
    refreshMaschine();
    statusBar()->showMessage (end.kind == seq::SongEnd::None ? tr ("END removed: the song stops with its last scene")
                              : sequencer.songTail() == 0    ? tr ("END: the audio is not longer than the scenes")
                              : end.kind == seq::SongEnd::Audio ? tr ("END follows the end of the audio: %1").arg (audio::fineTime (songEndSeconds()))
                                                             : tr ("END: %1").arg (audio::fineTime (songEndSeconds())), 4000);
}

// Clic droit sur la regle, dans Multi Audio et dans Songs
void MainWindow::addRulerItems (QMenu& menu)
{
    const bool song = ! sequencer.song().empty(), alone = transport->audioAlone();
    const double last = lastSound();
    const auto end = sequencer.songEnd();
    auto* put = menu.addAction (tr ("END at the End of the Audio (%1)").arg (audio::fineTime (last)), this, [this] { moveSongEnd ({ seq::SongEnd::Audio, lastSound() / transport->rowSeconds() }); });
    put->setObjectName ("endAtAudio");
    put->setEnabled (song && last > scenesSeconds() + 1e-3);
    put->setToolTip (tr ("After the last scene, the patterns stop and the audio goes on to its end.\nEND follows the audio if you move or change a sound. Drag END to put it somewhere else"));
    auto* off = menu.addAction (tr ("Remove END"), this, [this] { moveSongEnd ({}); });
    off->setObjectName ("removeEnd");
    off->setEnabled (song && end.kind != seq::SongEnd::None);
    menu.addSeparator();
    auto* all = menu.addAction (alone ? tr ("Loop All the Audio (%1)").arg (audio::fineTime (last)) : tr ("Loop All the Audio (turn PLAY SONG off first)"),
                                this, [this] { loopAudio (0, -1); });
    all->setObjectName ("loopAllAudio");
    all->setEnabled (alone && last > 0);
    double from = 0, to = 0;
    auto* none = menu.addAction (tr ("Remove Audio Loop"), this, [this] { loopAudio (-1, -1); });
    none->setObjectName ("removeAudioLoop");
    none->setEnabled (audioLoop (from, to));
    menu.setToolTipsVisible (true);
}

// Clic droit sur un son
void MainWindow::addBlockLoop (QMenu& menu, int track, int index)
{
    const session::Clip& c = state.multi[track].clips[index];
    const bool alone = transport->audioAlone();
    auto* loop = menu.addAction (c.loop ? tr ("Stop Looping This Block") : alone ? tr ("Loop This Block (%1)").arg (audio::fineTime (c.shown()))
                                                                                 : tr ("Loop This Block (turn PLAY SONG off first)"),
                                 this, [this, track, index, on = c.loop] { on ? loopAudio (-1, -1) : loopAudio (track, index); });
    loop->setObjectName ("loopBlock");
    loop->setEnabled (track < 16 && c.known() && (alone || c.loop));
    const double end = c.start + c.shown();
    auto* here = menu.addAction (tr ("END Here (end of this block)"), this, [this, end] { moveSongEnd ({ seq::SongEnd::Fixed, end / transport->rowSeconds() }); });
    here->setObjectName ("endHere");
    here->setEnabled (c.known() && ! sequencer.song().empty() && end > scenesSeconds() + 1e-3);
}

void MainWindow::loopAudio (int track, int index)
{
    for (session::MultiTrack& t : state.multi)
        for (session::Clip& c : t.clips)
            c.loop = false;
    state.loopAllAudio = track >= 0 && index < 0;
    if (track >= 0 && track < state.multi.size() && index >= 0 && index < state.multi[track].clips.size())
        state.multi[track].clips[index].loop = true;
    syncSongEnd();
    double from = -1, to = -1;
    if (audioLoop (from, to))
    {
        setLoopOn (true);
        if (! transport->playing())
            transport->setMultiSeconds (from);
        const double now = transport->multiSeconds();
        statusBar()->showMessage (transport->playing() && now >= to ? tr ("Audio loop: %1. It is behind the playhead: it starts at the next Play").arg (audio::fineTime (to - from))
                                                                   : tr ("Audio loop: %1").arg (audio::fineTime (to - from)), 5000);
    }
    else
        statusBar()->showMessage (tr ("Audio loop removed"), 3000);
    emit multiView->changed();
    multiChanged();
}
