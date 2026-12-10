// V6s1b (10/12) : le MIDI IN et l'Arp par son, comme le pilote.
//   - MIDI IN en mode notes (« keys ») : un son avec Arp arpege les notes recues (avant : jouees
//     directement par playNote, sans Arp) ; relachees : l'arpege s'arrete ;
//   - MIDI IN en mode pads : deja arpege (playPad), verifie ici ;
//   - groupe envoye au MIDI OUT : l'arpege part vers le synthe externe, avec la duree des notes ;
//   - playNote (ecoute du Piano Roll...) ne passe pas par l'Arp.
#include "harness.h"

FT_TEST_MAIN ("v6s1b_midi_arp_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);                       // 1/16 = 125 ms
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int si3 = session::State::index (0, 3), si5 = session::State::index (0, 5);
    w->midiChannel = 0;

    ft::section ("MIDI IN, mode notes : le son 5 avec Arp arpege les notes recues");
    w->midiPadsMode = false;
    w->selectSound (5);
    w->setSoundArp (si5, true);
    ft::wait (60);
    fake.clear();
    w->onMidiNote (1, 60, 100);
    w->onMidiNote (1, 64, 100);
    ft::wait (620);
    auto h = fake.hits (5);
    ft::check (h.size() >= 4 && h.size() <= 7, QString ("notes en 620 ms : %1 (4 a 7 attendues)").arg (h.size()));
    bool alternate = h.size() >= 4;
    for (size_t i = 0; i + 1 < h.size() && i < 4; ++i)
        alternate = alternate && h[i].arg (2) != h[i + 1].arg (2);
    ft::check (alternate && (h[0].arg (2) == 60 || h[0].arg (2) == 64), "les deux notes, l'une apres l'autre");
    ft::check (w->arpKeys.contains (60) && w->arpKeys.contains (64), "notes tenues dans l'arpege (arpKeys)");
    w->onMidiNote (1, 60, 0);
    w->onMidiNote (1, 64, 0);
    ft::wait (60);
    fake.clear();
    ft::wait (400);
    ft::check (fake.hits (5).empty(), QString ("relachees : plus de note (recu %1)").arg (fake.hits (5).size()));
    ft::check (w->arpKeys.isEmpty() && ! w->noteRepeat->holding(), "plus rien de tenu");

    ft::section ("MIDI IN, mode notes : un son sans Arp joue une seule note (comme avant)");
    w->selectSound (6);
    fake.clear();
    w->onMidiNote (1, 62, 100);
    ft::wait (400);
    w->onMidiNote (1, 62, 0);
    ft::wait (50);
    ft::check (fake.hits (6).size() == 1, QString ("son 6 : %1 note(s)").arg (fake.hits (6).size()));

    ft::section ("Fin de note apres avoir eteint l'Arp : l'arpege s'arrete quand meme");
    w->selectSound (5);
    w->onMidiNote (1, 67, 100);
    ft::wait (150);
    w->setSoundArp (si5, false);
    w->onMidiNote (1, 67, 0);
    ft::wait (60);
    fake.clear();
    ft::wait (300);
    ft::check (fake.hits().empty() && w->arpKeys.isEmpty(), QString ("plus de note (recu %1)").arg (fake.hits().size()));
    w->setSoundArp (si5, true);

    ft::section ("playNote (ecoute du Piano Roll) : pas d'arpege");
    fake.clear();
    w->playNote (72, 100, true);
    ft::wait (400);
    w->playNote (72, 0, false);
    ft::wait (50);
    ft::check (fake.hits (5).size() == 1, QString ("une seule note (recu %1)").arg (fake.hits (5).size()));

    ft::section ("MIDI IN, mode pads : la note 38 (pad 3) arpege le son 3");
    w->midiPadsMode = true;
    w->setSoundArp (si3, true);
    ft::wait (60);
    fake.clear();
    w->onMidiNote (1, 38, 100);
    ft::wait (520);
    const int pads = (int) fake.hits (3).size();
    w->onMidiNote (1, 38, 0);
    ft::wait (60);
    ft::check (pads >= 3 && pads <= 6, QString ("notes en 520 ms : %1 (3 a 6 attendues)").arg (pads));
    fake.clear();
    ft::wait (300);
    ft::check (fake.hits (3).empty(), "relachee : l'arpege s'arrete");

    ft::section ("Groupe A envoye au MIDI OUT : l'arpege part vers le synthe externe");
    w->midiPadsMode = false;
    w->selectSound (5);
    w->engine->setMidiOutChannel (0, 3);
    fake.clear();
    w->onMidiNote (1, 60, 100);
    ft::wait (420);
    w->onMidiNote (1, 60, 0);
    ft::wait (60);
    const auto out = fake.only ("/fuzzy/proto/midi/note");
    ft::check (out.size() >= 3 && out.size() <= 5, QString ("notes MIDI OUT en 420 ms : %1 (3 a 5 attendues)").arg (out.size()));
    bool good = ! out.empty();
    for (const auto& m : out)
        good = good && m.arg (0) == 3 && m.arg (1) == 60 && m.arg (3) == 100;
    ft::check (good, "canal 3, note 60, duree 100 ms (80 % du pas)");
    ft::check (fake.hits().empty(), "rien au moteur interne");
    w->engine->setMidiOutChannel (0, 0);
})
