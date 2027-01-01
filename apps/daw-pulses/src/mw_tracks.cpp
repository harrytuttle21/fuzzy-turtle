// Fuzzy DAW Pulses — MA1 (01/01/2027) : plusieurs pistes audio choisies (Cmd / Shift + clic sur leur nom, dans Multi Audio et dans
// Songs) : le meme fondu, les memes effets ; et « Open Audio File... » au clic droit. Licence : GPLv3.
#include "main_window.h"
#include "audio_blocks.h"
#include "engine_link.h"
#include "multi_view.h"
#include "song_view.h"
#include "transport.h"

#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QSettings>
#include <QStatusBar>

using session::State;

// Le choix est garde sur la piste elle-meme : il la suit quand elle change de place
void MainWindow::pickTrack (int track, bool add, bool range)
{
    const int n = (int) state.multi.size();
    if (track >= n || (track < 0 && std::none_of (state.multi.begin(), state.multi.end(), [] (const session::MultiTrack& t) { return t.picked; })))
        return;
    if (range && track >= 0 && trackAnchor >= 0 && trackAnchor < n)
    {
        for (int t = 0; t < n; ++t)
            state.multi[t].picked = t >= std::min (track, trackAnchor) && t <= std::max (track, trackAnchor);
    }
    else
    {
        if (! add)
            for (session::MultiTrack& t : state.multi)
                t.picked = false;
        if (track >= 0)
            state.multi[track].picked ^= true;
        trackAnchor = track;
    }
    multiChanged();
}

// Les pistes sur lesquelles agit le clic droit : toutes celles du choix si elle en fait partie, sinon elle seule
QList<int> MainWindow::pickedWith (int track) const
{
    QList<int> out;
    if (track >= 0 && track < state.multi.size() && state.multi[track].picked)
        for (int t = 0; t < state.multi.size(); ++t)
            if (state.multi[t].picked)
                out << t;
    return out.isEmpty() ? QList<int> { track } : out;
}

void MainWindow::addTrackChoices (QMenu& menu, int track)
{
    const QList<int> tracks = pickedWith (track);
    const bool sound = std::any_of (tracks.begin(), tracks.end(), [this] (int t) { return ! state.multi[t].clips.isEmpty(); });
    for (const bool out : { false, true })
    {
        auto* a = menu.addAction (tracks.size() > 1 ? (out ? tr ("Fade Out of %1 Tracks...") : tr ("Fade In of %1 Tracks...")).arg (tracks.size())
                                                    : out ? tr ("Fade Out...") : tr ("Fade In..."),
                                  this, [this, track, out] { fadeTracksDialog (track, out); });
        a->setObjectName (out ? "fadeOutTracks" : "fadeInTracks");
        a->setEnabled (sound);
    }
    auto* fx = menu.addAction (tr ("Copy Effects to Selected Tracks"), this, [this, track] { copyTrackFx (track); });
    fx->setObjectName ("copyTrackFx");
    fx->setEnabled (tracks.size() > 1 && track < State::kMultiFxTracks && ! takeChain (State::multiFxChain (track)).empty());
    fx->setToolTip (tr ("The 4 effects of %1, on the other selected tracks.\nTo select several tracks: Cmd + click or Shift + click their names").arg (state.multi[track].name));
    menu.setToolTipsVisible (true);
}

void MainWindow::fadeTracksDialog (int track, bool out)
{
    const QList<int> tracks = pickedWith (track);
    const QString key = out ? "audio/fadeOut" : "audio/fadeIn";
    const QString who = tracks.size() > 1 ? tr ("%1 tracks").arg (tracks.size()) : state.multi[track].name;
    bool ok = false;
    const double v = QInputDialog::getDouble (this, out ? tr ("Fade Out") : tr ("Fade In"),
                                              (out ? tr ("%1: the sound goes down at the end of the last block.\nSeconds (0 = no fade):")
                                                   : tr ("%1: the sound comes up at the start of the first block.\nSeconds (0 = no fade):")).arg (who),
                                              QSettings().value (key, 2.0).toDouble(), 0, 600, 2, &ok);
    if (! ok)
        return;
    QSettings().setValue (key, v);
    fadeTracks (pickedWith (track), v, out);
}

void MainWindow::fadeTracks (const QList<int>& tracks, double seconds, bool out)
{
    UndoStep step;
    int shorter = 0, without = 0;
    for (const int t : tracks)
    {
        if (t < 0 || t >= state.multi.size())
            continue;
        int which = -1;                              // le dernier bloc (Fade Out) ou le premier (Fade In), parmi ceux qu'on entend
        double best = 0;
        const auto& clips = state.multi[t].clips;
        for (int i = 0; i < clips.size(); ++i)
        {
            const double at = out ? clips[i].start + clips[i].shown() : -clips[i].start;
            if (clips[i].error.isEmpty() && clips[i].shown() > 0 && (which < 0 || at > best))
            {
                which = i;
                best = at;
            }
        }
        if (which < 0)
        {
            ++without;
            continue;
        }
        const session::Clip& c = clips[which];
        const double room = std::max (0.0, c.shown() - (out ? c.fadeIn : c.fadeOut));   // l'autre fondu reste
        shorter += seconds > room + 1e-9 ? 1 : 0;
        step.clips.push_back ({ t, which, c.file, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut, c.bpm, state.multiBpm });
    }
    if (step.clips.empty())
    {
        statusBar()->showMessage (tr ("No sound to fade on this track"), 4000);
        return;
    }
    step.label = out ? tr ("Fade Out") : tr ("Fade In");
    const auto places = step.clips;
    {
        std::lock_guard<std::mutex> lk (undoLock);
        undoStack.push_back (std::move (step));
        if (undoStack.size() > 100)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    for (const auto& p : places)
    {
        session::Clip& c = state.multi[p.track].clips[p.index];
        (out ? c.fadeOut : c.fadeIn) = std::clamp (seconds, 0.0, std::max (0.0, c.shown() - (out ? c.fadeIn : c.fadeOut)));
    }
    syncMultiTimeline();
    emit multiView->changed();
    multiChanged();
    statusBar()->showMessage ((out ? tr ("Fade out: %1 s on %2 track(s)") : tr ("Fade in: %1 s on %2 track(s)")).arg (seconds, 0, 'f', 2).arg (places.size())
                              + (shorter > 0 ? tr (", %1 shorter: the block is too short").arg (shorter) : QString())
                              + (without > 0 ? tr (", %1 without sound").arg (without) : QString()), 5000);
}

// Les 4 cases d'effets d'une piste, sur les autres pistes choisies : chacune recoit ses propres copies des reglages
void MainWindow::copyTrackFx (int track)
{
    if (track < 0 || track >= std::min ((int) state.multi.size(), (int) State::kMultiFxTracks))
        return;
    std::vector<int> chains { State::multiFxChain (track) };
    int beyond = 0;
    for (const int t : pickedWith (track))
        if (t != track)
            t < State::kMultiFxTracks ? chains.push_back (State::multiFxChain (t)) : (void) ++beyond;
    if (takeChain (chains[0]).empty())
        return;
    if (chains.size() > 1)
    {
        refreshFxFiles (chains);                     // les reglages du moment : a copier, et a rendre par Cmd+Z
        const FxChainCopy from = takeChain (chains[0]);
        UndoStep step;
        step.label = tr ("Copy Effects");
        for (size_t k = 1; k < chains.size(); ++k)
            step.fxRows.push_back ({ chains[k], takeChain (chains[k]) });
        {
            std::lock_guard<std::mutex> lk (undoLock);
            undoStack.push_back (std::move (step));
            if (undoStack.size() > 100)
                undoStack.erase (undoStack.begin());
            redoStack.clear();
        }
        for (size_t k = 1; k < chains.size(); ++k)
            putChain (chains[k], from, true);
        syncFx();
        updateMixers();
        emit multiView->changed();
        multiChanged();
    }
    statusBar()->showMessage (tr ("Effects of %1 copied to %2 track(s)").arg (state.multi[track].name).arg (chains.size() - 1)
                              + (beyond > 0 ? tr (". Only the first %1 tracks can have effects").arg ((int) State::kMultiFxTracks) : QString()), 5000);
}

// seconds : ou l'on a clique (-1 : sur le nom). Piste vide : au debut du morceau ; sinon la, ou apres le dernier bloc
double MainWindow::openPlace (int track, double seconds) const
{
    if (track < 0 || track >= state.multi.size() || state.multi[track].clips.isEmpty())
        return 0;
    const int snap = multiView->snap;
    const double rowSec = transport->rowSeconds();
    const auto bars = sequencer.songBars();
    double before = 0;                               // fin de ce qui est deja pose avant cet endroit
    for (const session::Clip& c : state.multi[track].clips)
        if (seconds < 0 || c.start <= seconds)
            before = std::max (before, c.start + c.shown());
    double at = audio::snapped (std::max (seconds, before), snap, bars, rowSec);
    if (at < before - 0.001)                         // l'arrondi retomberait sur le son d'avant
        at = audio::snapped (before + audio::snapUnit (snap, rowSec), snap, bars, rowSec);
    return at;
}

void MainWindow::openAudioFiles (int track, double seconds)
{
    const double at = openPlace (track, seconds);
    const QStringList files = QFileDialog::getOpenFileNames (this, tr ("Open Audio File (several files: one track each)"), sampleStartDir ("sampleDir"),
                                                             tr ("Audio files (*.wav *.aif *.aiff *.flac *.ogg *.mp3 *.m4a *.aac *.caf)"));
    if (files.isEmpty() || track >= state.multi.size())
        return;
    sessionSampleDir = QFileInfo (files[0]).absolutePath();
    QSettings().setValue ("sampleDir", sessionSampleDir);
    emit multiView->filesDropped (track, files, at);   // comme un depot : une piste par fichier, un seul Cmd+Z
    emit multiView->changed();
}
