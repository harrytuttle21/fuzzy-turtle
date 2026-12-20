// Largeur minimale de la fenetre (a verifier apres toute retouche d'une barre).
// Mesures au 05/12 (V6q2 ... V6s4) : 1 332 px sous Linux, 1 392 px sur le Mac (police plus large).
// Drums 1b (20/12) : + 72 px pour le bouton FOLLOW de la barre du haut (voulu) : 1 404 / 1 464 px.
// Le test echoue si elle grandit. Apres une retouche voulue d'une barre : mettre a jour ces valeurs.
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
#ifdef Q_OS_MACOS
    const int limit = 1464;
#else
    const int limit = 1404;
#endif
    std::printf ("  bouton FOLLOW : %d px\n", w->followButton ? w->followButton->width() : -1);
    ft::check (minW <= limit, QString ("largeur minimale %1 px <= %2 px").arg (minW).arg (limit));
    ft::check (minW >= 900, "la fenetre ne devient pas minuscule (mesure valable)");
})
