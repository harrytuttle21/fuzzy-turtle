// RC4a3 : vues Default, Live et Mix d'apres les captures de l'utilisateur (15/12)
#include "harness.h"
#include <QTabBar>

namespace
{
bool front (QDockWidget* d) { return d->isVisible() && ! d->widget()->visibleRegion().isEmpty(); }
bool together (MainWindow& w, QDockWidget* a, QDockWidget* b) { return w.tabifiedDockWidgets (a).contains (b); }

void run()
{
    ft::FakeEngine fake;
    for (const QSize size : { QSize (1770, 970), QSize (1470, 870) })
    {
        auto win = ft::makeWindow (true, size.width(), size.height());
        MainWindow& w = *win;
        ft::wait (500);
        ft::section (qPrintable (QString ("Fenetre %1 x %2").arg (size.width()).arg (size.height())));
        for (const QString name : { "Mix", "Live", "Default", "Live", "Mix" })
        {
            w.applyView (name);
            ft::wait (400);
            const bool def = name == "Default";
            ft::check (front (name == "Mix" ? w.soundMixDock : name == "Live" ? w.songDock : w.rollDock), qPrintable (name + " : le bon onglet en haut"));
            ft::check (front (def ? w.keysTabDock : w.mixerDock) && together (w, def ? w.keysTabDock : w.mixerDock, w.soundDock)
                           && together (w, w.soundDock, w.arpDock), qPrintable (name + " : le bon onglet en bas"));
            ft::check (w.keysTabDock->isVisible() == (name != "Live") && w.patternsToolBar->isVisible() == ! def && together (w, w.rollDock, w.mixerDock) == def,
                       qPrintable (name + " : barre PATTERNS / SCENES, Keyboard, place du Mixer"));
            ft::check (front (w.padsDock) && front (w.groupColDock) && front (w.patternSelDock), qPrintable (name + " : Groups, Pattern select et Pads"));
            ft::check (w.width() == size.width(), qPrintable (QString ("%1 : la fenetre garde sa largeur (%2)").arg (name).arg (w.width())));
            w.grab().save (QString ("rc4a3_%1_%2.png").arg (name).arg (size.width()));
        }
    }
}
}

FT_TEST_MAIN ("rc4a3_test", { run(); })
