// Fuzzy John DAW Pulses — fenetre principale : sorties separees (E3, 24/12).
// Chaque groupe, chaque son (1b), chaque piste du Multi et le metronome peuvent sortir ailleurs que sur le Main (1-2) : un
// casque, une table de mixage. Garde dans le projet (3a), sauf le metronome (reglage de l'ordinateur). Une paire de sorties
// absente de la carte son : le moteur joue sur le Main. Licence : GPLv3.
#include "main_window_local.h"
#include "mixer_view.h"
#include "multi_view.h"

int MainWindow::metronomeOut()
{
    return session::State::validOut (QSettings().value ("audio/clickOut", 0).toInt());
}

int MainWindow::outputOf (int kind, int index) const
{
    switch (kind)
    {
        case 0:  return index >= 0 && index < (int) state.soundOut.size() ? state.soundOut[(size_t) index] : -1;
        case 1:  return index >= 0 && index < kGroups ? state.groupOut[(size_t) index] : 0;
        case 2:  return index >= 0 && index < state.multi.size() ? state.multi[index].out : 0;
        case 4:  return index >= 0 && index < session::State::kBuses ? state.busOut[(size_t) index] : 0;   // BUS1
        default: return metronomeOut();
    }
}

bool MainWindow::outputExists (int pair) const
{
    pair %= session::State::kBoth;
    return pair <= 0 || engine->state().channels.size() >= 2 * pair + 2;
}

QString MainWindow::outputName (int pair) const
{
    if (pair <= 0)
        return tr ("Main (1-2)");
    if (pair > session::State::kBoth)
        return tr ("Main + %1").arg (outputName (pair - session::State::kBoth));
    QString name = QString ("%1-%2").arg (2 * pair + 1).arg (2 * pair + 2);
    const QStringList& all = engine->state().channels;
    if (! outputExists (pair))
        return all.isEmpty() ? name : tr ("%1 (not on this audio device: plays on Main)").arg (name);
    if (const QString& channel = all[2 * pair]; channel.contains ("phone", Qt::CaseInsensitive))
        name += tr (" Headphones");
    return name;
}

void MainWindow::setOutput (int kind, int index, int pair)
{
    pair = session::State::validOut (pair, kind == 0 ? -1 : 0);
    if (kind == 0 && index >= 0 && index < (int) state.soundOut.size())
        state.soundOut[(size_t) index] = pair;
    else if (kind == 1 && index >= 0 && index < kGroups)
        state.groupOut[(size_t) index] = pair;
    else if (kind == 2 && index >= 0 && index < state.multi.size())
        state.multi[index].out = pair;
    else if (kind == 4 && index >= 0 && index < session::State::kBuses)   // BUS1
        state.busOut[(size_t) index] = pair;
    else if (kind == 3)
        QSettings().setValue ("audio/clickOut", pair);
    else
        return;
    syncOutputs();
    updateMixers();
    if (multiView)
        multiChanged();
    const QString who = kind == 0 ? enginePlace (index) : kind == 1 ? tr ("Group %1").arg (groupName (index))
                      : kind == 2 ? state.multi[index].name : kind == 4 ? state.busTitle (index) : tr ("Metronome");
    statusBar()->showMessage (tr ("%1: output %2").arg (who, pair < 0 ? tr ("of its group") : outputName (pair)), 5000);
}

void MainWindow::addOutputs (QMenu* menu, int kind, int index)
{
    const int now = outputOf (kind, index);
    const auto add = [&] (const QString& text, int pair)
    {
        auto* a = menu->addAction (text, this, [this, kind, index, pair] { setOutput (kind, index, pair); });
        a->setCheckable (true);
        a->setChecked (pair == now);
    };
    if (kind == 0)
    {
        add (tr ("Same as group %1: %2").arg (groupName (index / 16), outputName (state.groupOut[(size_t) (index / 16)])), -1);
        menu->addSeparator();
    }
    const int pairs = std::clamp (std::max ({ 2, (int) engine->state().channels.size() / 2, now % session::State::kBoth + 1 }), 2, session::State::kPairs);
    add (outputName (0), 0);
    for (int p = 1; p < pairs; ++p)
    {
        add (tr ("%1 only").arg (outputName (p)), p);
        add (outputName (session::State::kBoth + p), session::State::kBoth + p);
    }
    if (kind == 0)
    {
        menu->addSeparator();
        menu->addAction (tr ("On other outputs only, a sound does not go through the effects of its group"))->setEnabled (false);
    }
    else if (kind != 3)
    {
        menu->addSeparator();
        menu->addAction (tr ("Outside Main, the effects of the master do not apply"))->setEnabled (false);
    }
}

void MainWindow::outputMenu (int kind, int index, const QPoint& at)
{
    QMenu menu (this);
    addOutputs (&menu, kind, index);
    menu.exec (at);
}

void MainWindow::syncOutputs (bool all)
{
    if (! engine->running())
        return;
    if (all)
        sentOutputs.clear();
    const auto send = [this] (int kind, int index, int pair)
    {
        const int key = kind * 1000 + index;
        if (sentOutputs.value (key, kind == 0 ? -1 : 0) == pair)   // (un moteur neuf : tout sur le Main)
            return;
        engine->setOut (kind, index, pair);
        sentOutputs.insert (key, pair);
    };
    for (int i = 0; i < (int) state.soundOut.size(); ++i)
        send (0, i, state.soundOut[(size_t) i]);
    for (int g = 0; g < kGroups; ++g)
        send (1, g, state.groupOut[(size_t) g]);
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        send (2, t, outputOf (2, t));
    send (3, 0, metronomeOut());
    for (int b = 0; b < session::State::kBuses; ++b)   // BUS1
        send (4, b, state.busOut[(size_t) b]);
    syncBuses (all);
    syncAllMute (all && state.allMute);              // Mute general : un moteur neuf joue
}

void MainWindow::connectOutputs()
{
    const auto text = [this] (int out)               // OUT 1-2 ; OUT 3-4 ; OUT + 3-4 (Main et 3-4)
    {
        const int pair = std::max (0, out) % session::State::kBoth;
        return std::pair (QString (out > session::State::kBoth ? "OUT + %1-%2" : "OUT %1-%2").arg (2 * pair + 1).arg (2 * pair + 2), out <= 0 ? 0 : outputExists (out) ? 1 : 2);
    };
    mixer->outText = [this, text] (int strip)
    {
        if (const int b = mixer->busOf (strip); b >= 0)   // BUS1
            return text (state.busOut[(size_t) b]);
        return text (state.groupOut[(size_t) std::max (0, mixer->groupAt (strip))]);
    };
    connect (mixer, &MixerView::outClicked, this, [this] (int strip, const QPoint& at)
    {
        const int b = mixer->busOf (strip);
        outputMenu (b >= 0 ? 4 : 1, b >= 0 ? b : mixer->groupAt (strip), at);
    });
    soundMixer->outText = [this, text] (int strip)
    {
        const int own = state.soundOut[(size_t) (state.group * 16 + strip)];
        return own < 0 ? std::pair (QString ("OUT GRP"), 0) : text (own);
    };
    connect (soundMixer, &MixerView::outClicked, this, [this] (int strip, const QPoint& at) { outputMenu (0, state.group * 16 + strip, at); });
    connect (mixer, &MixerView::allMuteClicked, this, [this] { setAllMute (! state.allMute); });
    connectBuses();                                  // BUS1
    connectDisk();                                   // D1
    connect (engine, &EngineLink::stopped, this, [this] { sentOutputs.clear(); sentAllMute = { false, false }; });   // un moteur relance ne connait plus rien
    connect (engine, &EngineLink::stateChanged, this, [this, known = QStringList()] () mutable
    {
        if (known != engine->state().channels)       // autre carte : 3-4 existent, ou plus
        {
            known = engine->state().channels;
            updateMixers();
            if (multiView)
                multiChanged();
        }
    });
}
