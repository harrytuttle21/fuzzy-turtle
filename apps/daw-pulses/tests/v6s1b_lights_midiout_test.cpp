// V6s1b, corrections du 10/12 (bugs signales apres le test de la V6s1b) :
//   1. Maschine pilotee par l'appli : les voyants NOTE REPEAT et LOCK restaient eteints
//      (la fonction des voyants ne les traitait pas). Maintenant comme le pilote.
//   2. Un son sans sample ni synthe d'un groupe envoye au MIDI OUT n'envoyait rien au synthe
//      externe (hasInstrument faux). Maintenant, comme le pilote, il joue (pads, MIDI IN, Arp).
#include "harness.h"

namespace {
uint8_t buttonLight (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? 255 : l.buttonFrame()[1 + (size_t) c->second.slot];
}
} // namespace

FT_TEST_MAIN ("v6s1b_lights_midiout_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);
    w->selectGroup (0);

    ft::section ("Voyants NOTE REPEAT et LOCK");
    const uint8_t rest = buttonLight (*w, "note_repeat");
    ft::check (rest != 0, QString ("au repos : NOTE REPEAT allume (doux) : %1").arg (rest));
    ft::check (buttonLight (*w, "lock") == 0, "au repos : LOCK eteint");
    w->noteRepeatButton();                           // marche + menu
    ft::wait (60);
    ft::check (buttonLight (*w, "note_repeat") > rest, QString ("Repeat en marche : NOTE REPEAT vif : %1").arg (buttonLight (*w, "note_repeat")));
    const uint8_t lockDim = buttonLight (*w, "lock");
    ft::check (lockDim != 0, QString ("Repeat en marche : LOCK doux : %1").arg (lockDim));
    w->noteRepeatLock();
    ft::wait (60);
    ft::check (buttonLight (*w, "lock") > lockDim, "LOCK actif : vif");
    w->noteRepeatLock();                             // deverrouille, menu ferme : arret
    ft::wait (60);
    ft::check (! w->noteRepeat->on && buttonLight (*w, "note_repeat") == rest && buttonLight (*w, "lock") == 0,
               "Repeat arrete : NOTE REPEAT doux, LOCK eteint");
    w->arpMenuButton();                              // Shift + NOTE REPEAT : page ARP
    ft::wait (60);
    ft::check (buttonLight (*w, "note_repeat") > rest, "page ARP ouverte : NOTE REPEAT vif");
    w->arpMenuButton();
    ft::wait (60);

    ft::section ("Groupe A au MIDI OUT : un son sans sample ni synthe joue vers le synthe");
    const int si5 = session::State::index (0, 5);
    w->state.synth[(size_t) si5] = 0;                // « None » : ni sample ni synthe
    w->syncSamples();
    ft::check (! w->state.hasInstrument[(size_t) si5], "sons de l'appli : le son vide ne joue pas");
    w->engine->setMidiOutChannel (0, 3);
    w->refreshInstruments();
    ft::check (w->state.hasInstrument[(size_t) si5], "groupe au MIDI OUT : le son est jouable");
    fake.clear();
    ft::pad (*w, 5, true, 100, 80);
    ft::pad (*w, 5, false, 100, 60);
    auto out = fake.only ("/fuzzy/proto/midi/note");
    ft::check (out.size() == 1 && out[0].arg (0) == 3, QString ("pad 5 -> MIDI OUT canal 3 : %1 note(s)").arg (out.size()));
    ft::check (fake.hits().empty(), "rien au moteur interne");

    fake.clear();                                    // MIDI IN (mode notes) + Arp du son 5
    w->midiPadsMode = false;
    w->midiChannel = 0;
    w->selectSound (5);
    w->setSoundArp (si5, true);
    w->onMidiNote (1, 60, 100);
    ft::wait (420);
    w->onMidiNote (1, 60, 0);
    ft::wait (60);
    out = fake.only ("/fuzzy/proto/midi/note");
    ft::check (out.size() >= 3 && out.size() <= 5, QString ("MIDI IN + Arp -> MIDI OUT : %1 notes (3 a 5)").arg (out.size()));
    w->setSoundArp (si5, false);

    w->engine->setMidiOutChannel (0, 0);             // retour aux sons de l'appli
    w->refreshInstruments();
    ft::check (! w->state.hasInstrument[(size_t) si5], "retour aux sons de l'appli : le son vide ne joue plus");
    fake.clear();
    ft::pad (*w, 5, true, 100, 80);
    ft::pad (*w, 5, false, 100, 60);
    ft::check (fake.count ("/fuzzy/proto/midi/note") == 0 && fake.hits (5).empty(), "pad 5 : rien");
})
