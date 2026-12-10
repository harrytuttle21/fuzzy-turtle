// V6s1d (10/12) : comme le pilote,
//   - NOTE REPEAT : si le son choisi a son Arp allume, le Repeat s'allume et la page ARP s'ouvre
//     (aussi a la reouverture apres LOCK) ; sans Arp : page REPEAT, comme avant ;
//   - Pad mode, page ARP / STEPS ouverte : un pad de la Maschine (ou MIDI IN, mode pads) joue son
//     son sans changer le son choisi ; SELECT + pad change le son sans jouer ; SELECT allume ;
//     page fermee : comme avant.
#include "harness.h"

namespace {
uint8_t buttonLight (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? 255 : l.buttonFrame()[1 + (size_t) c->second.slot];
}

// Un pad de la Maschine : le jeu (playPad) puis le reste (choix du son...), comme MaschineLink
void maschinePad (MainWindow& w, int pad, bool down)
{
    w.playPad (pad, 100, down);
    emit w.maschine->pad (pad, 100, down);
    ft::wait (60);
}
} // namespace

FT_TEST_MAIN ("v6s1d_arp_page_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int si3 = session::State::index (0, 3);

    ft::section ("NOTE REPEAT : page REPEAT ou page ARP selon l'Arp du son choisi");
    w->selectSound (4);
    w->noteRepeatButton();
    ft::wait (60);
    ft::check (w->noteRepeat->on && w->noteRepeat->menu && w->nrPage == 0, "son 4 sans Arp : page REPEAT");
    w->noteRepeatButton();                           // 2e appui : arret
    ft::wait (60);
    w->setSoundArp (si3, true);
    w->selectSound (3);
    w->noteRepeatButton();
    ft::wait (60);
    ft::check (w->noteRepeat->on && w->noteRepeat->menu && w->nrPage == 1, "son 3 avec Arp : Repeat allume, page ARP");
    w->nrScreenButton ("screen_2");                  // < REPEAT
    ft::check (w->nrPage == 0, "< REPEAT : page REPEAT");
    w->noteRepeatLock();                             // LOCK : menu ferme, il tourne
    ft::wait (60);
    ft::check (! w->noteRepeat->menu && w->noteRepeat->on, "LOCK : menu ferme, Repeat en marche");
    w->noteRepeatButton();                           // rouvrir
    ft::wait (60);
    ft::check (w->noteRepeat->menu && w->nrPage == 1, "reouverture : page ARP");
    w->noteRepeatLock();
    w->noteRepeatButton();                           // arret
    ft::wait (60);
    if (w->noteRepeat->on)
    {
        w->noteRepeatButton();
        ft::wait (60);
    }
    ft::check (! w->noteRepeat->on, "Repeat arrete");

    ft::section ("Pad mode, page ARP ouverte : le son choisi reste");
    w->arpMenuButton();                              // Shift + NOTE REPEAT : page ARP du son 3
    ft::wait (60);
    ft::check (w->arpPageOpen() && w->state.sound == 3, "page ARP du son 3");
    ft::check (buttonLight (*w, "select") != 0, "SELECT allume (SELECT + pad = changer de son)");
    fake.clear();
    maschinePad (*w, 5, true);
    maschinePad (*w, 5, false);
    ft::check (fake.hits (5).size() == 1, QString ("le pad 5 joue le son 5 (%1 note)").arg (fake.hits (5).size()));
    ft::check (w->state.sound == 3, QString ("le son choisi reste le 3 (son %1)").arg (w->state.sound.load()));
    w->midiPadsMode = true;                          // MIDI IN, mode pads : pareil
    w->midiChannel = 0;
    w->onMidiNote (1, 35 + 7, 100);
    w->onMidiNote (1, 35 + 7, 0);
    ft::wait (60);
    ft::check (w->state.sound == 3, "MIDI IN (pad 7) : le son choisi reste le 3");
    fake.clear();
    w->selectHeld = true;                            // SELECT + pad 6 : changer de son, sans jouer
    maschinePad (*w, 6, true);
    maschinePad (*w, 6, false);
    w->selectHeld = false;
    ft::check (w->state.sound == 6, QString ("SELECT + pad 6 : son 6 choisi (son %1)").arg (w->state.sound.load()));
    ft::check (fake.hits (6).empty(), "SELECT + pad : rien ne joue");
    w->arpMenuButton();                              // fermer la page
    ft::wait (60);
    ft::check (! w->arpPageOpen(), "page fermee");
    maschinePad (*w, 8, true);
    maschinePad (*w, 8, false);
    ft::check (w->state.sound == 8, "page fermee : le pad 8 choisit le son 8 (comme avant)");
    ft::check (buttonLight (*w, "select") != 0, "Pad mode sans page ARP : SELECT allume (V6s1e : SELECT + pad = son partout)");
})
