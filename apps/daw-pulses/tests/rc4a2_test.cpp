// RC4a2 : vues a jour apres DUPLICATE, pads des scenes allumes, clignotement ; ecran de portable ; 16 groupes
#include "harness.h"
#include <QScrollArea>
#include <QScrollBar>

namespace
{
uint8_t light (MainWindow& w, int pad)
{
    fuzzy::control::Mk3Lights l;
    w.paintModeLights (l, true);
    return l.padFrame()[1 + (size_t) fuzzy::control::padLightSlot (pad)];
}
void mpad (MainWindow& w, int p) { w.maschinePad (p, 100, true); ft::wait (20); w.maschinePad (p, 0, false); ft::wait (20); }

void run()
{
    ft::FakeEngine fake;
    auto win = ft::makeWindow();
    MainWindow& w = *win;
    auto& q = w.sequencer;
    const uint8_t white = [] { fuzzy::control::Mk3Lights l; l.setPad (1, fuzzy::control::kWhiteHue, fuzzy::control::Shade::Bright);
                               return l.padFrame()[1 + (size_t) fuzzy::control::padLightSlot (1)]; }();

    ft::section ("1. L'appli suit tout de suite");
    int column = 0;
    auto before = w.groupColRefresh;
    w.groupColRefresh = [&] { ++column; before(); };
    ft::press (w, "pattern");
    mpad (w, 1);
    mpad (w, 1);
    column = 0;
    ft::button (w, "duplicate", true);
    mpad (w, 5);
    ft::check (column > 0 && q.currentPattern (0) == 4, "DUPLICATE : la colonne des patterns est redessinee");
    ft::button (w, "duplicate", false);

    ft::section ("2. Clignotement, a l'arret");
    ft::check (light (w, 5) != white && light (w, 5) != 0, "choisi, a l'arret : sa couleur");
    ft::button (w, "duplicate", true);
    bool sawWhite = false, sawColor = false;
    for (int i = 0; i < 14; ++i)
    {
        ft::wait (50);
        (light (w, 5) == white ? sawWhite : sawColor) = true;
    }
    ft::check (sawWhite && sawColor, "DUPLICATE tenu : le pattern a copier clignote");
    ft::button (w, "duplicate", false);
    ft::wait (300);
    ft::check (light (w, 5) != white && ! w.modeBlinkTimer->isActive(), "relache : fixe");

    ft::section ("3. Scenes");
    ft::press (w, "scene");
    for (int i = 0; i < 15; ++i)
    {
        seq::Scene s;
        s.used = true;
        s.pattern.fill (seq::kOff);
        s.pattern[0] = i % 2 ? 4 : 0;
        q.setScene (i, s);
    }
    q.setCurrentScene (2);
    int on = 0;
    for (int p = 1; p <= 15; ++p)
        on += light (w, p) != 0;
    ft::check (on == 15 && light (w, 16) == 0, "15 scenes pleines : 15 pads allumes ; la vide eteinte");

    ft::section ("4. En lecture");
    q.setCell (0, 0, 0, { 60, 100, 1, 0 });
    mpad (w, 3);
    w.transport->play();
    sawWhite = sawColor = false;
    for (int i = 0; i < 24; ++i)
    {
        ft::wait (30);
        (light (w, 3) == white ? sawWhite : sawColor) = true;
    }
    ft::check (sawWhite && sawColor, "la scene qui joue clignote");
    mpad (w, 4);
    ft::check (q.queuedScene() == 3 && light (w, 4) == white, "la scene en attente : blanc");
    w.transport->stop();
    ft::wait (60);
    ft::check (light (w, 3) != 0, "arret");
    ft::press (w, "scene");

    ft::section ("5. MacBook Air 13 pouces (1470 x 870 utiles)");
    w.resize (1470, 870);
    ft::wait (500);
    w.showLeftTab (3);
    w.showLeftTab (6);
    ft::wait (100);
    auto* keys = qobject_cast<QScrollArea*> (w.keysTabDock->widget());
    std::printf ("  Pads %d px (minimum %d), Keyboard %d px (il lui faut %d)\n", w.padsDock->width(), w.padsDock->minimumSizeHint().width(),
                 keys->width(), keys->widget()->minimumSizeHint().width());
    ft::check (w.padsDock->minimumSizeHint().width() <= 350, "les Pads peuvent etre etroits");
    ft::check (keys->horizontalScrollBar()->maximum() == 0 && keys->width() >= keys->widget()->minimumSizeHint().width() + 60,
               "onglet Keyboard entier, avec de la marge pour les polices du Mac");
    for (int g = 0; g < 16; ++g)
    {
        w.state.groupLabel[(size_t) g] = g % 3 == 0 ? "POLAWIND" : g % 3 == 1 ? "BASSE" : "";
        q.setPatternName (g, q.currentPattern (g), g % 2 ? "CHORUS#2" : "");
    }
    w.gridScene = 2;
    w.sceneGrid->setScene (2);
    ft::wait (60);
    w.grab().save ("rc4a2_air.png");
    int scene, group, pattern;
    bool foot;
    w.sceneGrid->hit (QPointF (w.sceneGrid->width() - 10, w.sceneGrid->height() - 10), scene, group, pattern, foot);
    ft::check (group == 15 && foot, "Scene Grid : la derniere colonne est H2");

    ft::section ("6. Disposition enregistree avant, avec des Pads larges");
    w.resizeDocks ({ w.keysTabDock, w.padsDock }, { 640, 610 }, Qt::Horizontal);
    ft::wait (60);
    const int wide = w.padsDock->width();
    QSettings().setValue ("windowState", w.saveState (12));
    QSettings().setValue ("layout/narrowPads", false);
    auto next = ft::makeWindow (false, 1470, 870);
    ft::wait (600);
    auto* keys2 = qobject_cast<QScrollArea*> (next->keysTabDock->widget());
    std::printf ("  Pads %d -> %d px, Keyboard %d px\n", wide, next->padsDock->width(), keys2->width());
    ft::check (wide > 500 && next->padsDock->width() < 400 && keys2->horizontalScrollBar()->maximum() == 0, "resserres une fois, l'onglet Keyboard est entier");
    next->resizeDocks ({ next->keysTabDock, next->padsDock }, { 640, 610 }, Qt::Horizontal);
    ft::wait (60);
    QSettings().setValue ("windowState", next->saveState (12));
    auto third = ft::makeWindow (false, 1470, 870);
    ft::wait (600);
    ft::check (third->padsDock->width() > 500, "ensuite, la largeur choisie est gardee");
}
}

FT_TEST_MAIN ("rc4a2_test", { run(); })
