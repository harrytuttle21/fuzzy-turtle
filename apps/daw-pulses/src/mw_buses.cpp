// Fuzzy DAW Pulses — BUS1 (26/12) : les 4 bus d'effets du Mixer : envois des groupes, volume, pan, M, S, nom, Cmd+Z, moteur.
// Leurs effets passent par les memes fonctions que ceux des groupes (mixer_fx.cpp), leur sortie par mw_outputs.cpp. Licence : GPLv3.
#include "main_window_local.h"
#include "engine_link.h"
#include "mixer_view.h"

#include <QInputDialog>

using session::State;

void MainWindow::connectBuses()
{
    connect (engine, &EngineLink::busMeters, mixer, &MixerView::setBusLevels);
    connect (engine, &EngineLink::stopped, this, [this]   // un moteur relance ne connait plus rien
    {
        for (auto& g : sentSends) g.fill (0);
        sentBuses.fill ({ 0, 0, 100, 64 });
    });
    connect (mixer, &MixerView::busStarting, this, [this] { busBegin(); });
    connect (mixer, &MixerView::busChanged, this, [this] (const QString& what)   // vide : le geste continue
    {
        syncBuses();
        if (! what.isEmpty())
            busEnd (what);
    });
    connect (mixer, &MixerView::busNameClicked, this, &MainWindow::renameBus);
    connect (mixer, &MixerView::showBusesChanged, this, [] (bool on) { QSettings().setValue ("mixer/buses", on); });
    mixer->setShowBuses (QSettings().value ("mixer/buses", true).toBool());
}

void MainWindow::syncBuses (bool all)
{
    if (! engine->running())
        return;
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
            if (const int v = state.groupSend[(size_t) g][i]; all || sentSends[(size_t) g][i] != v)
            {
                engine->setSend (1, g, b, v);
                sentSends[(size_t) g][i] = v;
            }
    }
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
    m.sends = state.groupSend;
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
