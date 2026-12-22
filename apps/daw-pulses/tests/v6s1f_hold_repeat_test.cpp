// V6s1f (10/12) : comme le pilote,
//   - HOLD vaut aussi pour le REPEAT : un pad relache continue de se repeter ; une frappe quand
//     aucun pad n'est tenu remplace les pads gardes ; HOLD eteint, NOTE REPEAT arrete, Shift + MUTE :
//     arret ; sans HOLD : arret au relachement (comme avant) ;
//   - page STEPS : Shift + pad 1 / 2 annule / refait (avant : Shift ignore, le pas s'inversait).
#include "harness.h"

FT_TEST_MAIN ("v6s1f_hold_repeat_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);                       // 1/16 = 125 ms
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto after = [&] (int pad, int ms)               // notes du pad pendant ms
    {
        fake.clear();
        ft::wait (ms);
        return (int) fake.hits (pad).size();
    };

    ft::section ("REPEAT sans HOLD : arret au relachement (comme avant)");
    w->noteRepeatButton();                           // Repeat en marche
    ft::wait (60);
    ft::pad (*w, 5, true, 100, 300);
    ft::pad (*w, 5, false, 100, 60);
    ft::check (after (5, 400) == 0, "pad 5 relache : plus de note");

    ft::section ("REPEAT + HOLD : le pad relache continue");
    w->setArpHold (true);
    ft::pad (*w, 5, true, 100, 200);
    ft::pad (*w, 5, false, 100, 60);
    const int kept = after (5, 500);
    ft::check (kept >= 3, QString ("pad 5 relache : %1 notes en 0,5 s (3 ou plus)").arg (kept));
    ft::pad (*w, 6, true, 100, 100);                 // aucun pad tenu : le 6 remplace le 5
    ft::pad (*w, 6, false, 100, 60);
    fake.clear();
    ft::wait (500);
    ft::check (fake.hits (5).empty() && fake.hits (6).size() >= 3,
               QString ("pad 6 remplace le 5 (5 : %1, 6 : %2)").arg (fake.hits (5).size()).arg (fake.hits (6).size()));
    ft::pad (*w, 7, true, 100, 30);                  // 7 et 8 tenus ensemble : gardes ensemble
    ft::pad (*w, 8, true, 100, 100);
    ft::pad (*w, 7, false, 100, 10);
    ft::pad (*w, 8, false, 100, 60);
    fake.clear();
    ft::wait (500);
    ft::check (fake.hits (7).size() >= 3 && fake.hits (8).size() >= 3 && fake.hits (6).empty(), "7 et 8 gardes ensemble");

    ft::section ("Arret : HOLD eteint, Shift + MUTE, NOTE REPEAT");
    w->setArpHold (false);
    ft::wait (60);
    ft::check (after (7, 400) == 0 && after (8, 300) == 0, "HOLD eteint : arret");
    w->setArpHold (true);
    ft::pad (*w, 9, true, 100, 100);
    ft::pad (*w, 9, false, 100, 60);
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::wait (60);
    ft::check (after (9, 400) == 0, "Shift + MUTE : arret");
    ft::check (w->noteRepeat->hold, "HOLD reste allume");
    ft::pad (*w, 10, true, 100, 100);
    ft::pad (*w, 10, false, 100, 60);
    ft::check (after (10, 300) >= 2, "pad 10 garde");
    w->setNoteRepeat (false);
    ft::wait (60);
    ft::check (after (10, 400) == 0, "NOTE REPEAT arrete : arret");
    w->setArpHold (false);

    ft::section ("Page STEPS : Shift + pad 1 annule, Shift + pad 2 refait");
    const int si3 = session::State::index (0, 3);
    w->setSoundArp (si3, true);
    w->selectSound (3);
    w->arpMenuButton();
    w->nrScreenButton ("screen_4");
    ft::wait (300);                                  // l'annulation de l'Arp regroupe les gestes rapproches
    ft::check (w->nrPage == 2, "page STEPS");
    w->onMaschineButton ("screen_1", true);          // C1 : bouton 1 (STEPS) tenu : les pads sont les pas
    ft::pad (*w, 4, true, 100, 30);                  // pad 4 : le pas 4 s'eteint
    ft::pad (*w, 4, false, 100, 900);
    w->onMaschineButton ("screen_1", false);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[3].on, "pas 4 eteint");
    ft::shift (*w, true);
    ft::pad (*w, 1, true, 100, 30);                  // Shift + pad 1 : annuler
    ft::pad (*w, 1, false, 100, 60);
    ft::shift (*w, false);
    ft::wait (60);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[3].on, "Shift + pad 1 : le pas 4 revient");
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[0].on, "le pas 1 n'a pas ete inverse");
    ft::shift (*w, true);
    ft::pad (*w, 2, true, 100, 30);                  // Shift + pad 2 : refaire
    ft::pad (*w, 2, false, 100, 60);
    ft::shift (*w, false);
    ft::wait (60);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[3].on, "Shift + pad 2 : le pas 4 s'eteint de nouveau");
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[1].on, "le pas 2 n'a pas ete inverse");
})
