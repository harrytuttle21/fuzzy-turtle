// Fuzzy DAW Pulses — D1 (26/12) : longs fichiers audio lus depuis le disque (Settings > Audio) : le reglage, l'endroit d'ou Play
// partirait (le moteur le prepare), et l'alerte si le disque est en retard ou debranche. Licence : GPLv3.
#include "main_window.h"
#include "engine_link.h"
#include "settings_dialog.h"
#include "transport.h"

#include <QDateTime>
#include <QStatusBar>

void MainWindow::connectDisk()
{
    diskTimer.setInterval (150);
    connect (&diskTimer, &QTimer::timeout, this, [this] { cueDisk(); });
    if (streamFromDisk())
        diskTimer.start();
    connect (transport, &Transport::playingChanged, this, [this] (bool on)
    {
        if (! on && diskWaits)
            applyDiskStream();
        if (! on && (padsToReload || ! clipsToReload.isEmpty()))       // SWS1 : les copies faites pendant la lecture
            reloadCopies();
        if (on && clipAlone >= 0)                    // ED3 : Play pendant l'ecoute d'un bloc
            playClipAlone (clipAlone, -1, {});
        if (! on && ! clipEdits.empty())             // ED3 : Edit Sound sur un bloc, OK pendant la lecture
            applyClipEdits();
    });
    connect (engine, &EngineLink::diskChanged, this, [this]
    {
        const auto& d = engine->diskState();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (d.lateMs < diskLateSeen || now - diskLateMs > 2000)   // fichiers recharges, ou un retard isole (un saut) : on repart de la
            diskLateFrom = std::min (d.lateMs, diskLateSeen);
        if (d.lateMs != diskLateSeen)
            diskLateMs = now;
        diskLateSeen = d.lateMs;
        if (d.lateMs - diskLateFrom >= 100)          // un dixieme de seconde perdu en peu de temps
        {
            diskAlertUntil = now + 10000;
            diskLateFrom = d.lateMs;
            toast ("DISK LATE");
            statusBar()->showMessage (tr ("The disk is too slow for the long audio files. Settings > Audio > Long audio files: In memory"), 8000);
        }
        if (! d.lost.isEmpty())
        {
            toast ("DISK LOST");
            statusBar()->showMessage (tr ("Audio file not found, its track or pad is silent (disk unplugged?): %1").arg (d.lost.join (", ")), 8000);
        }
        refreshStats();
    });
}

void MainWindow::applyDiskStream()
{
    diskWaits = transport->playing();                // les fichiers sont relus : pas pendant qu'ils jouent
    if (diskWaits)
    {
        statusBar()->showMessage (tr ("Long audio files: changed at the next Stop"), 4000);
        return;
    }
    const bool on = streamFromDisk();
    on ? diskTimer.start() : diskTimer.stop();
    diskCue.clear();
    engine->setDisk (on);
    if (on)
        cueDisk();
}

void MainWindow::cueDisk()
{
    if (! engine->running())
        return;
    QList<double> places { 0.0 };                    // apres Stop
    if (! transport->playing())
        places << transport->multiSeconds();
    if (sequencer.songMode() && transport->multiFollowsSong())
        places << sequencer.songCursorRow() * transport->rowSeconds();
    if (places == diskCue)
        return;
    diskCue = places;
    engine->cueClips (places);
}
