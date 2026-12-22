// V6s1g (10/12) : fonctions Shift affichees sur les pads (comme le pilote) :
//   - Shift de la Maschine ou touche Shift de l'ordinateur : petite etiquette en haut a droite des
//     pads de l'ecran et des cases de l'ecran gauche de la Maschine (a la place du repere ARP) ;
//     relache : plus rien ; Shift + clic garde la selection de plusieurs pads (aide seulement) ;
//   - etiquettes selon le mode (Pad mode, Keyboard, STEP, pages ARP / STEPS) ; pad 10 : aucune ;
//   - pages ARP / STEPS : Shift + pad 1 / 3 annule, 2 / 4 refait, les autres ne font rien.
#include "harness.h"

#include <QKeyEvent>

FT_TEST_MAIN ("v6s1g_shift_labels_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int si3 = session::State::index (0, 3);
    w->setSoundArp (si3, true);

    ft::section ("Sans Shift : aucune etiquette");
    ft::check (w->shiftLabel (1).isEmpty() && w->pads->shiftLabels[0].isEmpty(), "rien");
    const QImage plain = ft::screens (*w);

    ft::section ("Shift de la Maschine : Pad mode");
    ft::shift (*w, true);
    ft::wait (60);
    ft::check (w->pads->shiftLabels[0] == "UNDO" && w->pads->shiftLabels[1] == "REDO" && w->pads->shiftLabels[4] == "QUANT"
               && w->pads->shiftLabels[8] == "CLEAR" && w->pads->shiftLabels[10] == "COPY" && w->pads->shiftLabels[12] == "-1 ST"
               && w->pads->shiftLabels[15] == "+1 OCT", "pads de l'ecran : UNDO, REDO, QUANT, CLEAR, COPY, -1 ST, +1 OCT");
    ft::check (w->pads->shiftLabels[9].isEmpty(), "pad 10 : aucune etiquette");
    const QImage shifted = ft::screens (*w);
    shifted.save ("v6s1g_maschine_shift.png");
    w->pads->grab().save ("v6s1g_pads_shift.png");
    ft::check (shifted != plain, "ecran gauche de la Maschine : etiquettes affichees");
    ft::shift (*w, false);
    ft::wait (60);
    ft::check (w->pads->shiftLabels[0].isEmpty() && ft::screens (*w) == plain, "Shift relache : plus rien, le repere ARP revient");

    ft::section ("Touche Shift de l'ordinateur");
    QKeyEvent down (QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
    QApplication::sendEvent (w.get(), &down);
    ft::wait (60);
    ft::check (w->kbShiftHeld && w->pads->shiftLabels[0] == "UNDO", "Shift de l'ordinateur : etiquettes");
    QKeyEvent up (QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
    QApplication::sendEvent (w.get(), &up);
    ft::wait (60);
    ft::check (! w->kbShiftHeld && w->pads->shiftLabels[0].isEmpty(), "relachee : plus rien");

    ft::section ("Selon le mode");
    ft::press (*w, "keyboard");
    ft::shift (*w, true);
    ft::wait (60);
    ft::check (w->pads->shiftLabels[12] == "ROOT -" && w->pads->shiftLabels[15] == "OCT +", "Keyboard : ROOT - ... OCT +");
    ft::screens (*w).save ("v6s1g_maschine_shift_keyboard.png");
    ft::shift (*w, false);
    ft::press (*w, "pad_mode");
    w->setStepMode (true);
    ft::shift (*w, true);
    ft::wait (60);
    ft::check (w->pads->shiftLabels[2] == "UNDO" && w->pads->shiftLabels[6] == "TRACK", "STEP : UNDO 1-4, TRACK 5-16");
    ft::shift (*w, false);
    w->setStepMode (false);
    w->selectSound (3);
    w->arpMenuButton();                              // page ARP
    ft::shift (*w, true);
    ft::wait (60);
    ft::check (w->pads->shiftLabels[3] == "REDO" && w->pads->shiftLabels[4].isEmpty(), "page ARP : 1-4 seulement");
    ft::shift (*w, false);

    ft::section ("Pages ARP / STEPS : Shift + pad 3 / 4 annule / refait, les autres rien");
    w->nrScreenButton ("screen_4");                  // page STEPS
    ft::wait (900);
    w->onMaschineButton ("screen_1", true);          // C1 : bouton 1 (STEPS) tenu : les pads sont les pas
    ft::pad (*w, 5, true, 100, 30);                  // pas 5 eteint
    ft::pad (*w, 5, false, 100, 900);
    w->onMaschineButton ("screen_1", false);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[4].on, "pas 5 eteint");
    auto notes = [&] { int n = 0; const seq::Pattern pt = w->sequencer.pattern (0);
                       for (const auto& row : pt.rows) for (const auto& c : row) n += ! c.empty(); return n; };
    w->sequencer.setCell (0, 0, 8, { 60, 100, 1, 0 });   // une note sur la piste 9 (CLEAR l'aurait effacee)
    const int notesBefore = notes();
    ft::shift (*w, true);
    ft::pad (*w, 9, true, 100, 30);                  // Shift + pad 9 : rien (avant : CLEAR du pattern)
    ft::pad (*w, 9, false, 100, 60);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[8].on && notes() == notesBefore,
               "Shift + pad 9 : rien (pas 9 inchange, pattern inchange)");
    ft::pad (*w, 3, true, 100, 30);                  // Shift + pad 3 : annuler
    ft::pad (*w, 3, false, 100, 60);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[4].on, "Shift + pad 3 : le pas 5 revient");
    ft::pad (*w, 4, true, 100, 30);                  // Shift + pad 4 : refaire
    ft::pad (*w, 4, false, 100, 60);
    ft::shift (*w, false);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[4].on, "Shift + pad 4 : le pas 5 s'eteint de nouveau");
    ft::check (notes() == notesBefore, "le pattern n'a pas change");
})
