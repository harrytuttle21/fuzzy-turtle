// Fuzzy DAW Pulses — S2a (26/12) : les gestes de la ligne AUDIO de Songs. Ils passent par ceux de Multi Audio (memes signaux, memes
// menus, meme Cmd+Z) : une seule facon de changer les blocs. Licence : GPLv3.
#include "main_window.h"
#include "audio_blocks.h"
#include "engine_link.h"
#include "multi_view.h"
#include "audio_main.h"
#include "song_view.h"
#include "transport.h"
#include "wave_loader.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDockWidget>
#include <QMenu>
#include <QPushButton>
#include <QSettings>

// AH1 (27/12, choix 1a) : toutes les pistes au plus court ou au plus haut ; le meme bouton une 2e fois : les hauteurs d'avant
void MainWindow::fitTrackHeights (int height)
{
    const auto all = [this] (int h) { return ! state.multi.isEmpty() && std::all_of (state.multi.begin(), state.multi.end(), [h] (const session::MultiTrack& t) { return t.height == h; }); };
    constexpr int kLow = audio::TrackHeader::kMinHeight, kHigh = audio::TrackHeader::kMaxHeight, kNormal = audio::TrackHeader::kNormal;
    if (heightsProject != project.file)              // un autre projet a ete ouvert : ce ne sont pas les siennes
        heightsBefore.clear();
    heightsProject = project.file;
    if (all (height))
    {
        for (int t = 0; t < state.multi.size(); ++t)
            state.multi[t].height = t < heightsBefore.size() ? heightsBefore[t] : kNormal;
        if (all (height))                            // rien a rendre : la hauteur normale
            multiView->setAllTrackHeights (kNormal);
        emit multiView->zoomChanged();
        emit multiView->changed();
    }
    else
    {
        for (int t = 0; t < state.multi.size(); ++t)   // d'un bouton a l'autre, ou une piste ajoutee : les vraies hauteurs restent
        {
            const int h = state.multi[t].height;
            if (t >= heightsBefore.size())
                heightsBefore << h;
            else if (h != kLow && h != kHigh)
                heightsBefore[t] = h;
        }
        multiView->setAllTrackHeights (height);
    }
    multiView->updateScrollBar();
    multiChanged();
}

void MainWindow::multiChanged()
{
    syncSongEnd();                                   // MA2
    for (auto* b : { multiShortest, multiTallest })   // AH1 : allume quand toutes les pistes y sont
        if (b)
            b->setChecked (! state.multi.isEmpty() && std::all_of (state.multi.begin(), state.multi.end(),
                                                                  [h = b->property ("trackHeight").toInt()] (const session::MultiTrack& t) { return t.height == h; }));
    if (multiView)
        multiView->update();
    if (songView)
        songView->update();
    if (audioMainBar)                                // AV1
        audioMainBar->update();
}

void MainWindow::setAudioSnap (int mode)
{
    mode = audio::validSnap (mode);
    QSettings().setValue ("audio/snap", mode);
    if (multiView)
        multiView->snap = mode;
    if (songView)
        songView->setAudioSnap (mode);
    if (multiSnap)
    {
        const QSignalBlocker block (multiSnap);
        multiSnap->setCurrentIndex (multiSnap->findData (mode));
    }
}

void MainWindow::mixBegin (int track)
{
    if (mixBefore.track < 0 && track >= 0 && track < state.multi.size())
        mixBefore = { track, state.multi[track].volume, state.multi[track].pan, state.multi[track].sends };
}

void MainWindow::mixEnd (const QString& what)
{
    const auto was = std::exchange (mixBefore, {});
    if (was.track < 0 || was.track >= state.multi.size())
        return;
    const auto& t = state.multi[was.track];
    if (t.volume == was.volume && t.pan == was.pan && t.sends == was.sends)
        return;
    const QString key = QString ("%1 %2").arg (what).arg (was.track);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool same = key == mixLast && now - mixLastMs < 1000;
    mixLast = key;
    mixLastMs = now;
    std::lock_guard<std::mutex> lk (undoLock);
    if (same && ! undoStack.empty() && undoStack.back().mix.track == was.track)
        return;
    UndoStep step;
    step.mix = was;
    step.label = tr ("%1 of %2").arg (what, t.name);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

// S2b : appele quand un bloc est charge, et avec syncClips (apres un Undo, par exemple). Le meme fichier n'est lu qu'une fois
void MainWindow::fillWaves()
{
    QHash<QString, const session::Clip*> have;
    for (const auto& t : state.multi)
        for (const auto& c : t.clips)
            if (! c.wave.isEmpty())
                have.insert (c.file, &c);
    bool changed = false;
    for (auto& t : state.multi)
        for (auto& c : t.clips)
        {
            if (! c.wave.isEmpty() || c.peaks.isEmpty() || ! c.error.isEmpty())
                continue;
            if (const auto* same = have.value (c.file); same != nullptr && same->peaks == c.peaks)
            {
                c.wave = same->wave;                 // partagee : pas de memoire en plus
                changed = true;
            }
            else
                waves->want (c.slot, c.file);
        }
    if (changed)
        multiChanged();
}

void MainWindow::connectSongAudio()
{
    waves = new WaveLoader (this);
    waves->request = [this] (int slot, int first) { engine->requestClipWave (slot, first); };
    connect (engine, &EngineLink::clipWave, waves, &WaveLoader::received);
    connect (waves, &WaveLoader::ready, this, [this] (const QString& file, const QByteArray& wave)
    {
        for (auto& t : state.multi)
            for (auto& c : t.clips)
                if (c.file == file && c.wave.isEmpty() && std::abs (c.length * 1000 - wave.size()) < 10)
                    c.wave = wave;
        multiChanged();
    });
    songView->audioFollows = [this] { return transport->multiFollowsSong(); };
    songView->setAudioOpen (QSettings().value ("song/audioOpen", false).toBool());
    songView->setAudioSnap (audio::validSnap (QSettings().value ("audio/snap", (int) audio::SnapBar).toInt()));
    connect (songView, &SongView::audioOpened, this, [] (bool on) { QSettings().setValue ("song/audioOpen", on); });
    connect (songView, &SongView::audioSnapMenu, this, [this] (const QPoint& at)
    {
        QMenu menu (this);
        auto* title = menu.addAction (tr ("Audio blocks stick to:"));
        title->setEnabled (false);
        auto* one = new QActionGroup (&menu);
        const int now = audio::validSnap (QSettings().value ("audio/snap", (int) audio::SnapBar).toInt());
        for (const int mode : { audio::SnapBar, audio::SnapBeat, audio::SnapStep, audio::SnapOff })
        {
            auto* a = menu.addAction (audio::snapNames()[mode], this, [this, mode] { setAudioSnap (mode); });
            a->setCheckable (true);
            a->setChecked (mode == now);
            one->addAction (a);
        }
        menu.exec (at);
    });
    connect (songView, &SongView::audioMuteSolo, this, [this] (int track, bool solo)
    {
        if (track < 0 || track >= state.multi.size())
            return;
        (solo ? state.multi[track].solo : state.multi[track].mute) ^= true;
        emit multiView->trackMuteSoloChanged();
        emit multiView->changed();
        multiChanged();
    });
    // F1 : l'en-tete des pistes : volume, pan, hauteur, ordre, effets ; la bande d'options
    songView->trackFxName = [this] (int track, int slot) { return multiView->trackFxName (track, slot); };
    songView->trackFxState = [this] (int track) { return multiView->trackFxState (track); };
    connect (engine, &EngineLink::multiMeters, songView, &SongView::setMeters);
    songView->audioSeconds = [this] { return multiView->playheadSeconds(); };   // F2
    connect (multiView, &MultiView::mixStarting, this, [this] (int track) { mixBegin (track); });
    connect (songView, &SongView::audioFades, this, [this] (int track, int index, double in, double out)
    {
        emit multiView->clipFadesChanged (track, index, in, out);
        emit multiView->changed();
    });
    connect (songView, &SongView::audioCursorAt, this, [this] (double seconds)   // a l'arret seulement : pas de saut en plein concert
    {
        if (transport->playing())
        {
            toast ("AUDIO CURSOR: STOP FIRST");
            return;
        }
        transport->setMultiSeconds (seconds);
        toast ("AUDIO CURSOR " + songView->placeText (seconds).toUpper());
        multiChanged();
    });
    connect (songView, &SongView::audioVolume, this, [this] (int track, int volume, bool done)
    {
        if (track < 0 || track >= state.multi.size() || (! done && state.multi[track].volume == volume))
            return;
        mixBegin (track);                            // F2
        state.multi[track].volume = std::clamp (volume, 0, 127);
        emit multiView->trackVolumeChanged (track, done);
        if (done)
            emit multiView->changed();
        multiChanged();
    });
    connect (songView, &SongView::audioPan, this, [this] (int track, int pan, bool done)
    {
        if (track < 0 || track >= state.multi.size() || (! done && state.multi[track].pan == pan))
            return;
        mixBegin (track);
        state.multi[track].pan = std::clamp (pan, 0, 127);
        emit multiView->trackPanChanged (track, done);
        if (done)
            emit multiView->changed();
        multiChanged();
    });
    connect (songView, &SongView::audioHeight, this, [this] (int track, int height, bool done)
    {
        if (track < 0 || track >= state.multi.size())
            return;
        state.multi[track].height = height;
        if (done)
            emit multiView->changed();
        multiChanged();
    });
    connect (songView, &SongView::audioOrder, this, [this] (int from, int to)
    {
        emit multiView->trackMoved (from, to);
        emit multiView->changed();
    });
    connect (songView, &SongView::audioFx, this, [this] (int track, const QPoint& at) { emit multiView->trackFxRequested (track, at); });
    connect (songView, &SongView::audioSends, this, [this] (int track, const QPoint& at) { openTrackSends (track, at); });   // BUS2
    connect (multiView, &MultiView::trackSendsRequested, this, [this] (int track, const QPoint& at) { openTrackSends (track, at); });
    connect (songView, &SongView::audioOption, this, [this] (int which)
    {
        switch (which)
        {
            case SongView::AddTrack: addMultiTrack(); break;
            case SongView::Shortest: fitTrackHeights (audio::TrackHeader::kMinHeight); break;   // AH1
            case SongView::Tallest: fitTrackHeights (audio::TrackHeader::kMaxHeight); break;
            case SongView::FreeRun: multiFreeRun->toggle(); break;
            case SongView::SoloAll: soloAllBox->toggle(); break;
            case SongView::UnMute: clearMultiMuteSolo (false); break;
            case SongView::UnSolo: clearMultiMuteSolo (true); break;
            default: break;
        }
        multiChanged();
    });
    connect (songView, &SongView::audioMoved, this, [this] (int track, int index, int to, double start)
    {
        emit multiView->clipMoved (track, index, to, start);
        emit multiView->changed();
    });
    connect (songView, &SongView::audioTrimmed, this, [this] (int track, int index, double start, double fileIn, double keep)
    {
        emit multiView->clipTrimmed (track, index, start, fileIn, keep);
        emit multiView->changed();
    });
    connect (songView, &SongView::audioFilesDropped, this, [this] (int track, const QStringList& files, double start)
    {
        emit multiView->filesDropped (track, files, start);
        emit multiView->changed();
    });
    connect (songView, &SongView::audioTrackMenu, this, [this] (int track, const QPoint& at) { emit multiView->trackMenuRequested (track, at); });
    connect (songView, &SongView::audioClipMenu, this, [this] (int track, int index, const QPoint& at, double seconds) { emit multiView->clipMenuRequested (track, index, at, seconds); });
    connect (songView, &SongView::audioTrackPicked, this, &MainWindow::pickTrack);   // MA1
    connect (songView, &SongView::songEndMoved, this, [this] (double seconds, bool audio) { emit multiView->songEndMoved (seconds, audio); });   // MA2
    songView->songEnd = [this] { return songEndSeconds(); };
    songView->lastSound = [this] { return lastSound(); };
    songView->audioLoop = [this] (double& from, double& to) { return transport->audioAlone() && audioLoop (from, to); };
    connect (multiView, &MultiView::trackPicked, this, &MainWindow::pickTrack);
    connect (songView, &SongView::audioShow, this, [this] (int track, int index, double seconds)
    {
        multiDock->show();
        multiDock->raise();
        multiView->reveal (track, index, seconds);
        QTimer::singleShot (0, this, [this] { refreshMaschine(); });
    });
}

// Songs : un bloc audio est choisi : Suppr, Cmd+C / X, Cmd+D et les boutons agissent sur lui, pas sur la scene
void MainWindow::songAudioDelete()
{
    const int t = songView->audioTrack, i = songView->audioClip;
    songView->clearAudioPick();
    emit multiView->clipRemoved (t, i);
    emit multiView->changed();
}

void MainWindow::songAudioDuplicate()                // juste apres, sur la meme piste
{
    const int t = songView->audioTrack;
    const session::Clip like = state.multi[t].clips[songView->audioClip];
    const auto bars = sequencer.songBars();
    const double rowSec = transport->rowSeconds(), end = like.start + like.shown();
    const int snap = multiView->snap;
    double at = audio::snapped (end, snap, bars, rowSec);
    if (at < end - 0.001)
        at = audio::snapped (end + audio::snapUnit (snap, rowSec), snap, bars, rowSec);
    rememberMulti (tr ("duplicate %1").arg (QFileInfo (like.file).fileName()));
    placeCopy (t, like, at);
    songView->audioTrack = t;
    songView->audioClip = state.multi[t].clips.size() - 1;
    emit multiView->changed();
}

void MainWindow::songAudioPaste()                    // au curseur du morceau, ou a la tete de lecture
{
    const int t = songView->audioTrack >= 0 && songView->audioTrack < state.multi.size() ? songView->audioTrack : 0;
    if (multiClipboard.file.isEmpty() || state.multi.isEmpty())
        return;
    const double at = transport->playing() ? transport->multiSeconds() : sequencer.songCursorRow() * transport->rowSeconds();
    rememberMulti (tr ("paste %1").arg (QFileInfo (multiClipboard.file).fileName()));
    placeCopy (t, multiClipboard, at);
    emit multiView->changed();
}
