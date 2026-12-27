// Fuzzy DAW Pulses — BUS1 (26/12) : les 4 bus d'effets du Mixer : envois des groupes, volume, pan, M, S, nom, Cmd+Z, moteur.
// Leurs effets passent par les memes fonctions que ceux des groupes (mixer_fx.cpp), leur sortie par mw_outputs.cpp. Licence : GPLv3.
#include "main_window_local.h"
#include "engine_link.h"
#include "mixer_view.h"
#include "multi_view.h"
#include "audio_main.h"
#include "song_view.h"
#include "send_panel.h"

#include <QInputDialog>
#include <QKeyEvent>

using session::State;

void MainWindow::connectBuses()
{
    connect (engine, &EngineLink::busMeters, mixer, &MixerView::setBusLevels);
    connect (engine, &EngineLink::multiMainMeter, mixer, &MixerView::setAudioLevel);   // AV1
    connect (audioMainBar, &audio::MainVolumeBar::moved, this, &MainWindow::setAudioMain);
    connect (audioMainBar, &audio::MainVolumeBar::muteSolo, this, &MainWindow::setAudioMuteSolo);
    connect (songView, &SongView::audioMain, this, &MainWindow::setAudioMain);
    connect (songView, &SongView::audioMainMuteSolo, this, &MainWindow::setAudioMuteSolo);
    connect (engine, &EngineLink::stopped, this, [this]   // un moteur relance ne connait plus rien
    {
        for (auto& g : sentSends) g.fill (0);
        for (auto& s : sentSoundSends) s.fill (0);   // BUS2
        for (auto& t : sentTrackSends) t.fill (0);
        sentBuses.fill ({ 0, 0, 100, 64 });
    });
    for (auto* view : { mixer, soundMixer })         // BUS2 : les envois des sons aussi
    {
        connect (view, &MixerView::busStarting, this, [this] { busBegin(); });
        connect (view, &MixerView::busChanged, this, [this, view] (const QString& what)   // vide : le geste continue
        {
            syncBuses();
            if (view == mixer)                       // AV1 : la voie AUDIO
                setAudioMain (state.audioVolume, false);
            if (! what.isEmpty())
                busEnd (what);
        });
    }
    connect (mixer, &MixerView::busNameClicked, this, &MainWindow::renameBus);
    const auto show = [this] (bool on)               // BUS2 : le meme bouton pour les sons et les pistes audio
    {
        state.showBuses = on;
        soundMixer->setShowBuses (on);
        soundBusesButton->setChecked (on);           // BUS2a
        if (busesAction)
            busesAction->setChecked (on);
        multiChanged();
    };
    connect (mixer, &MixerView::showBusesChanged, this, [show] (bool on) { QSettings().setValue ("mixer/buses", on); show (on); });
    const bool on = QSettings().value ("mixer/buses", true).toBool();
    mixer->setShowBuses (on);
    show (on);
}

// AV1 : depuis Songs ou Multi Audio (le Mixer change lui-meme l'etat). Le meme Cmd+Z que les bus
void MainWindow::setAudioMain (int volume, bool done)
{
    if (volume != state.audioVolume)
    {
        busBegin();
        state.audioVolume = std::clamp (volume, 0, 127);
    }
    if (audioMainSent != state.audioVolume)
        syncMultiTimeline();
    multiChanged();
    mixer->update();
    if (done)
        busEnd (tr ("Volume of the audio tracks"));
}

void MainWindow::setAudioMuteSolo (bool solo)
{
    auto& flag = solo ? state.audioSolo : state.audioMute;
    flag = ! flag;
    refreshMuteSolo();
}

void MainWindow::syncBuses (bool all)
{
    if (! engine->running())
        return;
    std::array<bool, State::kBuses> closed {};       // BUS3a : ses effets sont coupes : plus rien n'y entre
    for (int b = 0; b < State::kBuses; ++b)
        closed[(size_t) b] = state.busClosed (b);
    for (int b = 0; b < State::kBuses; ++b)
    {
        const size_t i = (size_t) b;
        const std::array<int, 4> now { state.busMute[i] ? 1 : 0, state.busSolo[i] ? 1 : 0, state.busVolume[i].load(), state.busPan[i].load() };
        if (all || sentBuses[i] != now)
        {
            engine->setBus (b, now[0] != 0, now[1] != 0, now[2], now[3]);
            sentBuses[i] = now;
        }
        for (int g = 0; g < session::kGroups; ++g)
            if (const int v = closed[i] ? 0 : state.groupSend[(size_t) g][i]; all || sentSends[(size_t) g][i] != v)
            {
                engine->setSend (1, g, b, v);
                sentSends[(size_t) g][i] = v;
            }
    }
    const auto send = [&] (int kind, int index, session::BusSends now, session::BusSends& sent)   // BUS2
    {
        for (size_t b = 0; b < now.size(); ++b)
            if (closed[b])
                now[b] = 0;
        for (int b = 0; b < State::kBuses && (all || now != sent); ++b)
            if (const size_t i = (size_t) b; all ? now[i] > 0 || sent[i] > 0 : now[i] != sent[i])
                engine->setSend (kind, index, b, now[i]);
        sent = now;
    };
    for (int s = 0; s < session::kGroups * 16; ++s)
        send (0, s, state.soundSend[(size_t) s], sentSoundSends[(size_t) s]);
    for (int t = 0; t < State::kMultiFxTracks; ++t)
        send (2, t, t < state.multi.size() ? state.multi[t].sends : session::BusSends {}, sentTrackSends[(size_t) t]);
}

// BUS2 (choix 1a) : les 4 envois d'une piste audio, en grand. Le meme Cmd+Z que son volume et son pan (F2)
void MainWindow::openTrackSends (int track, const QPoint& at)
{
    if (track < 0 || track >= state.multi.size() || track >= State::kMultiFxTracks)
        return;
    if (sendPanel)
        sendPanel->close();
    sendPanel = new SendPanel (tr ("%1: sends").arg (state.multi[track].name), this);
    for (int b = 0; b < State::kBuses; ++b)
        sendPanel->setRow (b, state.busTitle (b), session::busColor (b), state.multi[track].sends[(size_t) b]);
    connect (sendPanel, &SendPanel::starting, this, [this, track] { mixBegin (track); });
    connect (sendPanel, &SendPanel::changed, this, [this, track] (int bus, int level, bool done)
    {
        if (track >= state.multi.size())
            return;
        state.multi[track].sends[(size_t) bus] = level;
        syncBuses();
        multiChanged();
        if (done)
        {
            mixEnd (tr ("Send to %1").arg (state.busTitle (bus)));
            emit multiView->changed();
        }
    });
    connect (sendPanel, &SendPanel::playPressed, this, [this]
    {
        QKeyEvent space (QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
        handleKey (&space, true);
    });
    sendPanel->openAt (at);
}

void MainWindow::renameBus (int bus)
{
    if (bus < 0 || bus >= State::kBuses)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText (this, tr ("Effect bus %1").arg (bus + 1), tr ("Name (empty: Bus %1)").arg (bus + 1),
                                                QLineEdit::Normal, state.busName[(size_t) bus], &ok);
    if (! ok)
        return;
    busBegin();
    state.busName[(size_t) bus] = name.simplified().left (State::kBusNameMax);
    busEnd (tr ("Name of the bus"));
    updateMixers();
}

MainWindow::UndoStep::BusMix MainWindow::busMixNow() const
{
    UndoStep::BusMix m;
    m.has = true;
    for (size_t b = 0; b < m.name.size(); ++b)
    {
        m.name[b] = state.busName[b];
        m.volume[b] = state.busVolume[b];
        m.pan[b] = state.busPan[b];
    }
    m.audio = state.audioVolume;                     // AV1
    m.sends = state.groupSend;
    m.soundSends = state.soundSend;                  // BUS2
    return m;
}

void MainWindow::busBegin()
{
    if (! busBefore.has)
        busBefore = busMixNow();
}

// Comme mixEnd (F2) : une etape par geste, rien si rien n'a change ; deux gestes de moins d'une seconde sur le meme reglage : une seule
void MainWindow::busEnd (const QString& what)
{
    const auto was = std::exchange (busBefore, {});
    if (! was.has || was == busMixNow())
        return;
    const QString key = "bus " + what;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool same = key == mixLast && now - mixLastMs < 1000;
    mixLast = key;
    mixLastMs = now;
    std::lock_guard<std::mutex> lk (undoLock);
    if (same && ! undoStack.empty() && undoStack.back().bus.has)
        return;
    UndoStep step;
    step.bus = was;
    step.label = what;
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}
