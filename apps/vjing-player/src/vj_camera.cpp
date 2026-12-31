// Fuzzy VJing Player — la fenetre et les webcams : les choisir, les allumer a temps, dire ce qui ne va pas. Licence : GPLv3.
// Une camera met environ une seconde a demarrer. En attendant, l'image en cours reste : jamais de noir. En mode Live, celles de la
// banque affichee restent allumees : leur touche repond tout de suite.
#include "vj_window.h"

#include <QCoreApplication>
#include <QMenu>
#include <QPointer>

void VjWindow::buildCameras()
{
    const auto look = [this]
    {
        cameras.watch (bank.hasCameras());
        if (cameras.hasLooked()) bank.setCameras ([this] (const camera::Device& d) { return ! cameras.find (d).isEmpty(); });
    };
    connect (&bank, &Bank::touched, this, look);
    connect (&bank, &Bank::banksChanged, this, look);
    connect (&cameras, &Cameras::listChanged, this, look);
    connect (&cameras, &Cameras::ready, this, [this] (const QString& key)
    {
        const int i = bank.find (pendingId);
        if (i >= 0 && bank.at (i).camera && bank.at (i).camera->id == key) { pendingId = 0; launch (i, pendingLayer); say (tr ("“%1” is on").arg (bank.at (i).name)); }
        showClip();
    });
    connect (&cameras, &Cameras::failed, this, [this] (const QString& key, const QString& why)
    {
        for (int b = 0; b < bank.count(); ++b)
            for (int i = 0; i < Bank::kSlots; ++i)
                if (const Slot& s = bank.at (b, i); s.camera && s.camera->id == key)
                {
                    if (s.id == pendingId) pendingId = 0;
                    say (tr ("%1: %2").arg (s.name, why), true);
                    return showClip();
                }
    });
    connect (&cameras, &Cameras::lost, this, [this] (const QString& key, const QString& name)
    {
        const bool seen = playingCamera[0].id == key || playingCamera[1].id == key;
        say (seen ? tr ("“%1” was unplugged: its last picture stays").arg (name) : tr ("“%1” was unplugged").arg (name), true);
    });
    connect (&cameras, &Cameras::back, this, [this] (const QString&, const QString& name) { say (tr ("“%1” is back").arg (name)); });
    look();
}
bool VjWindow::cameraAllowed (std::function<void()> then)
{
    switch (camera::system().access())
    {
        case camera::Access::Granted: return true;
        case camera::Access::Denied: say (tr ("macOS blocks the camera: System Settings, Privacy & Security, Camera, then open the app again"), true); return false;
        case camera::Access::NotAsked: break;
    }
    if (isLive()) { say (tr ("The camera is not allowed yet: leave Live mode, then press its key"), true); return false; }      // pas de question du systeme en plein concert
    camera::system().ask ([me = QPointer<VjWindow> (this), then] (bool yes)
    {
        QMetaObject::invokeMethod (QCoreApplication::instance(), [me, then, yes]
        {
            if (me == nullptr) return;
            if (yes) then(); else me->say (tr ("macOS blocks the camera: System Settings, Privacy & Security, Camera, then open the app again"), true);
        });
    });
    return false;
}
void VjWindow::fillCameras (QMenu* m, int slot)
{
    cameras.lookNow();
    for (const auto& d : cameras.list()) connect (m->addAction (d.name), &QAction::triggered, this, [this, d, slot] { newCamera (d, slot); });
    if (cameras.list().isEmpty()) m->addAction (tr ("No camera found"))->setEnabled (false);
}
void VjWindow::newCamera (const camera::Device& d, int i)
{
    if (i < 0 || ! bank.at (i).camera) i = emptyFor (i);
    if (i < 0 || locked()) return;
    bank.putCamera (i, d);
    select (i);
    showPlaying();
    if (cameraAllowed ([this] { say (tr ("The camera is allowed: press its key to show it")); })) say (tr ("Press its key to show it"));
}
void VjWindow::playCamera (int i, int l)
{
    const Slot& s = bank.at (i);
    if (cameras.isLive (s.camera->id)) return launch (i, l);
    pendingId = s.id;                                 // elle partira a sa premiere image
    pendingLayer = l;
    const auto start = [this, d = *s.camera] { say (tr ("“%1” is starting…").arg (d.name)); cameras.turnOn (d); };
    if (cameraAllowed (start)) start();
    else if (camera::system().access() == camera::Access::Denied || isLive()) pendingId = 0;
}
void VjWindow::keepCameras()                          // chaque seconde
{
    QStringList used { playingCamera[0].id, playingCamera[1].id };
    if (isLive() && camera::system().access() == camera::Access::Granted)
        for (int i = 0; i < Bank::kSlots; ++i)
            if (const Slot& s = bank.at (i); s.camera && s.state == Slot::Ready) { cameras.prepare (*s.camera); used << s.camera->id; }
    cameras.keep (used);
}
