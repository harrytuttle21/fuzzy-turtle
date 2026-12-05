// Arp sur la Maschine (cote appli) : Shift + NOTE REPEAT = page ARP du son choisi, bouton 1 = ARP ON,
// bouton 4 = page STEPS, puis RANDOM (V6s2), bouton 3 = HOLD. Images des ecrans dans build/.
#include "harness.h"

FT_TEST_MAIN ("maschine_arp_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->selectSound (6);
    ft::wait (50);
    const int si = w->currentSoundIndex();
    ft::check (si == session::State::index (0, 6), "son choisi : A 06");

    ft::section ("Shift + NOTE REPEAT : page ARP");
    ft::shift (*w, true);
    ft::press (*w, "note_repeat", 60);
    ft::shift (*w, false);
    ft::check (w->noteRepeat->menu && w->nrPage == 1, QString ("menu ouvert, page %1 (1 = ARP)").arg (w->nrPage));
    ft::check (! w->noteRepeat->on, "le REPEAT ne s'allume pas");

    ft::section ("Bouton 1 : ARP ON du son choisi");
    ft::press (*w, "screen_1", 60);
    ft::check (w->state.soundArp[(size_t) si].on, "Arp du son 6 allume");
    ft::screens (*w).save ("maschine_arp_page.png");

    ft::section ("Bouton 4 : page STEPS, puis RANDOM");
    ft::press (*w, "screen_4", 60);
    ft::check (w->nrPage == 2, "page STEPS");
    const auto before = w->state.soundArp[(size_t) si].pattern;
    ft::press (*w, "screen_4", 60);
    ft::check (w->state.soundArp[(size_t) si].pattern != before, "RANDOM : le motif change");
    ft::screens (*w).save ("maschine_arp_steps.png");

    ft::section ("Bouton 3 : HOLD (global)");
    const bool hold = w->noteRepeat->hold;
    ft::press (*w, "screen_3", 60);
    ft::check (w->noteRepeat->hold != hold, "HOLD bascule");
    ft::press (*w, "screen_3", 60);

    ft::section ("Bouton 2 : retour a la page ARP ; 2e Shift + NOTE REPEAT : menu ferme");
    ft::press (*w, "screen_2", 60);
    ft::check (w->nrPage == 1, "page ARP");
    ft::shift (*w, true);
    ft::press (*w, "note_repeat", 60);
    ft::shift (*w, false);
    ft::check (! w->noteRepeat->menu, "menu ferme");
})
