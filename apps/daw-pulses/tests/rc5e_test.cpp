// RC5e (18/12) : reglage « Computer view follows the Maschine » (Settings > General ; Shift + ARRANGER).
// No : PATTERN, SCENE, MIXER, TRACKER, ARRANGER, le 4D et Shift + pad changent les ecrans de la Maschine,
// plus l'onglet de l'ordinateur (choix 4ab) ; ARRANGER a son propre etat (choix 2a : l'onglet Song a la souris
// ne change pas la Maschine) ; MIXER : l'ordinateur ne bouge pas (choix 3). Yes : comme avant.
#include "harness.h"
#include <QComboBox>

FT_TEST_MAIN ("rc5e_test", {
    auto w = ft::makeWindow();
    const auto view = [&] { return w->currentView(); };

    ft::section ("1. Yes (par defaut) : comme avant");
    ft::check (w->viewFollowsMaschine(), "Yes par defaut");
    w->showLeftTab (0);                               // Mixer devant
    ft::press (*w, "pattern");
    ft::check (view() == 1, "PATTERN : l'onglet Pattern passe devant");
    ft::press (*w, "pattern");
    ft::check (view() == 0, "2e appui : retour au Mixer");
    ft::press (*w, "arranger");
    ft::check (view() == 7 && w->arrangerMode, "ARRANGER : onglet Song et mode ARRANGER");
    ft::press (*w, "arranger");
    ft::check (view() == 0 && ! w->arrangerMode, "2e appui : retour");

    ft::section ("2. Shift + ARRANGER : No");
    ft::shift (*w, true);
    ft::press (*w, "arranger");
    ft::shift (*w, false);
    ft::check (! w->viewFollowsMaschine() && w->toastText == "VIEW FOLLOWS OFF", "Shift + ARRANGER : No, message");
    ft::check (view() == 0, "l'ordinateur n'a pas bouge");

    ft::section ("3. No : les modes ne changent plus l'onglet");
    w->showLeftTab (0);
    ft::press (*w, "pattern");
    ft::check (w->maschineMode == MainWindow::ModePattern && view() == 0, "PATTERN : mode PATTERN, le Mixer reste devant");
    ft::press (*w, "pattern");
    ft::check (w->maschineMode == MainWindow::ModeNone && view() == 0, "PATTERN encore : mode ferme, rien ne bouge");
    ft::press (*w, "scene");
    ft::check (w->maschineMode == MainWindow::ModeScene && view() == 0, "SCENE : le Mixer reste devant");
    ft::press (*w, "scene");
    w->showLeftTab (1);                               // Pattern devant
    ft::press (*w, "mixer");
    ft::check (w->maschineMode == MainWindow::ModeMixer && view() == 1, "MIXER : mode MIXER, l'onglet Pattern reste devant");
    ft::press (*w, "screen_7");                       // SOUNDS / GROUPS
    ft::check (view() == 1, "MIXER > 7 : l'ordinateur ne bouge pas");
    ft::press (*w, "mixer");
    ft::check (w->maschineMode == MainWindow::ModeNone && view() == 1, "MIXER ferme : rien ne bouge");
    w->showLeftTab (0);
    ft::press (*w, "screen_3");
    ft::check (w->maschineMode == MainWindow::ModeTracker && view() == 0, "3 TRACKER : le Mixer reste devant");
    ft::press (*w, "screen_3");
    ft::check (view() == 0, "TRACKER ferme : rien ne bouge");
    emit w->maschine->button ("nav_right", true);
    emit w->maschine->button ("nav_right", false);
    emit w->maschine->button ("nav_click", true);
    emit w->maschine->button ("nav_click", false);
    ft::wait (30);
    ft::check (view() == 0, "4D droite / clic : le Mixer reste devant");
    ft::shift (*w, true);
    ft::pad (*w, 1, true);
    ft::pad (*w, 1, false);
    ft::shift (*w, false);
    ft::check (view() == 0, "Shift + pad : le Mixer reste devant");

    ft::section ("4. No : ARRANGER a son propre etat");
    ft::press (*w, "arranger");
    ft::check (w->arrangerMode && view() == 0 && w->toastText == "ARRANGER", "ARRANGER : mode ARRANGER, le Mixer reste devant");
    ft::screens (*w).save ("rc5e_arranger_no.png");
    ft::press (*w, "arranger");
    ft::check (! w->arrangerMode && w->toastText == "ARRANGER OFF", "2e appui : mode ARRANGER ferme");
    w->showLeftTab (7);                               // onglet Song a la souris
    w->refreshMaschine();
    ft::check (! w->arrangerMode, "onglet Song a la souris : la Maschine ne passe pas en ARRANGER (choix 2a)");

    ft::section ("5. Reglage dans Settings > General");
    std::unique_ptr<QWidget> page (w->prefGeneral());   // la page General des Settings
    auto* combo = page->findChild<QComboBox*> ("viewFollowsMaschine");
    ft::check (combo && combo == w->viewFollowsCombo && combo->currentIndex() == 1, "Settings > General : No affiche");
    ft::shift (*w, true);
    ft::press (*w, "arranger");
    ft::shift (*w, false);
    ft::check (w->viewFollowsMaschine() && combo && combo->currentIndex() == 0, "Shift + ARRANGER : Yes, la liste des Settings suit");
    ft::check (w->toastText == "VIEW FOLLOWS ON", "message VIEW FOLLOWS ON");
    if (combo)
    {
        combo->setCurrentIndex (1);
        emit combo->activated (1);
    }
    ft::check (! w->viewFollowsMaschine(), "liste des Settings : No");
    page.reset();
    ft::check (w->viewFollowsCombo == nullptr, "page fermee : plus de lien vers la liste");
    QSettings().setValue ("maschine/viewFollows", true);
})
