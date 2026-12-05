// Largeur minimale de la fenetre (a verifier apres toute retouche d'une barre).
// Mesure au 05/12 (V6q2 ... V6s4) : 1 332 px. Le test echoue si elle grandit.
// Il enregistre aussi une image de la fenetre (build/minw_test.png) a la largeur du Mac (~1 625 px).
#include "harness.h"

FT_TEST_MAIN ("minw_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->grab().save ("minw_test.png");
    w->resize (400, 900);
    ft::wait (300);
    const int minW = w->width();
    std::printf ("  largeur minimale mesuree : %d px (minimumSizeHint %d px)\n", minW, w->minimumSizeHint().width());
    ft::check (minW <= 1332, QString ("largeur minimale %1 px <= 1 332 px").arg (minW));
    ft::check (minW >= 900, "la fenetre ne devient pas minuscule (mesure valable)");
})
