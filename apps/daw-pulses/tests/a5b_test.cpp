// A5b (22/12) : reglages sur la Maschine, MIDI et COLOR. MIDI CHANNEL ouvre la page MIDI (2e appui : ferme).
// MIDI page 1 : 1 Inputs (curseur ; clic du 4D : branche / debranche), 2 Output, 3 Notes, 4 Listen to, 5 Clock,
// 6 Start / Stop, 7 Thru, 8 No echo. < > : page 2, les groupes joues par un instrument externe (encodeurs =
// A-H, Shift : A2-H2 ; 5 +APP, 6 DRUMS). COLOR : Default + 16 couleurs de la Maschine (< > : A2-H2) ; 7 RESET.
#include "harness.h"

using session::customGroupColors;

namespace
{
int lightOf (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : (int) l.buttonFrame()[1 + (size_t) c->second.slot];
}

QString lastMidiSet (ft::FakeEngine& fake, int arg)
{
    const auto all = fake.only ("/fuzzy/proto/midi/set");
    return all.empty() ? QString ("(rien)") : all.back().args.value (arg).toString();
}
}

FT_TEST_MAIN ("a5b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->multiDock->close();
    ft::wait (50);
    MidiState& m = w->engine->midi;                  // les ports vus par le moteur
    m.inputs = { "SP-404MKII", "MC-707" };
    m.outputs = { "MC-707", "Fuzzy (virtual)" };
    m.inCount = 12;
    m.outCount = 3;
    customGroupColors().fill (QColor());

    ft::section ("1. MIDI CHANNEL ouvre la page MIDI (2e appui : ferme)");
    ft::check (lightOf (*w, "midi_channel") > 0, "MIDI CHANNEL en demi-lumiere (il a une fonction)");
    ft::press (*w, "midi_channel");
    ft::check (w->maschineMode == MainWindow::ModeSettings && w->setPage == MainWindow::SetMidi, "SETTINGS, page MIDI");
    ft::check (lightOf (*w, "midi_channel") > lightOf (*w, "file"), "voyant MIDI CHANNEL vif");
    ft::press (*w, "midi_channel");
    ft::check (w->maschineMode == MainWindow::ModeNone, "2e appui : ferme");
    ft::press (*w, "midi_channel");

    ft::section ("2. Page 1 : les ports et les reglages, tout de suite");
    w->knobAcc.fill (0);
    fake.clear();
    w->soundKnob (1, 50);                            // curseur sur MC-707
    ft::check (w->setMidiInSel == 1 && fake.only ("/fuzzy/proto/midi/set").empty(), "encodeur 1 : le curseur seul (rien d'envoye)");
    ft::press (*w, "nav_click");
    ft::wait (50);
    ft::check (QSettings().value ("midi/in").toString() == "MC-707" && lastMidiSet (fake, 0) == "MC-707", "clic du 4D : MC-707 branche");
    ft::screens (*w).save ("a5b_midi.png");
    ft::press (*w, "nav_click");
    ft::wait (50);
    ft::check (QSettings().value ("midi/in").toString().isEmpty() && lastMidiSet (fake, 0).isEmpty(), "2e clic : debranche");
    ft::press (*w, "nav_click");
    w->soundKnob (2, -50);                           // la 1re sortie (31/12 : plus de « None » en tete de liste)
    ft::press (*w, "nav_click");                     // 31/12 : plusieurs sorties : un clic coche, comme les entrees
    ft::wait (50);
    ft::check (QSettings().value ("midi/out").toString() == "MC-707" && lastMidiSet (fake, 1) == "MC-707", "encodeur 2 et clic : Output MC-707");
    w->soundKnob (3, 50);
    ft::check (! w->midiPadsMode && QSettings().value ("midi/notes").toString() == "keys", "encodeur 3 : Notes = Selected sound");
    w->soundKnob (3, -50);
    w->soundKnob (4, 100);
    ft::check (w->midiChannel == 2, "encodeur 4 : canal 2");
    w->soundKnob (5, 50);
    ft::wait (50);
    ft::check (QSettings().value ("midi/clock").toInt() == 1 && lastMidiSet (fake, 2) == "1", "encodeur 5 : Clock Send");
    w->soundKnob (6, -50);
    ft::check (! QSettings().value ("midi/startStop", true).toBool(), "encodeur 6 : Start / Stop Off");
    w->soundKnob (7, 50);
    w->soundKnob (8, 50);
    ft::wait (50);
    ft::check (lastMidiSet (fake, 4) == "1" && lastMidiSet (fake, 5) == "1", "encodeurs 7, 8 : Thru et No echo On");

    ft::section ("3. Page 2 (>) : les groupes joues par un instrument externe");
    ft::press (*w, "nav_next");
    ft::check (w->setMidiPage == 1, "page des groupes");
    w->knobAcc.fill (0);
    w->soundKnob (1, 150);                           // groupe A : canal 3
    ft::check (w->engine->midiOutChannel (0) == 3 && QSettings().value ("midi/outCh0").toInt() == 3, "encodeur 1 : groupe A sur le canal 3");
    ft::press (*w, "screen_5");
    ft::press (*w, "screen_6");
    ft::check (w->engine->midiPlusAppOn (0) && w->engine->midiDrumsOn (0), "5 +APP et 6 DRUMS pour le groupe A");
    ft::check (w->settingsValue (0) == "ch 3 +A D", "valeur : " + w->settingsValue (0));
    ft::screens (*w).save ("a5b_groups.png");
    ft::shift (*w, true);
    w->soundKnob (2, 50);                            // Shift : groupe B2
    ft::shift (*w, false);
    ft::check (w->engine->midiOutChannel (9) == 1 && w->engine->midiOutChannel (1) == 0, "Shift + encodeur 2 : B2 sur le canal 1 (B inchange)");
    w->soundKnob (1, -150);
    ft::check (w->engine->midiOutChannel (0) == 0, "groupe A : retour aux sons de l'appli");
    ft::check (lightOf (*w, "screen_5") <= 0, "+APP eteint (groupe joue par l'appli)");

    ft::section ("4. COLOR (bouton 4) : Default + 16 couleurs ; < > A2-H2 ; 7 RESET");
    ft::press (*w, "screen_4");
    ft::check (w->setPage == MainWindow::SetColor, "onglet COLOR");
    w->knobAcc.fill (0);
    w->soundKnob (1, 100);                           // groupe A : Default -> Red -> Orange
    ft::check (customGroupColors()[0].isValid() && session::niHueOf (customGroupColors()[0]) == 1 && session::groupHue (0) == 1,
               "encodeur 1 : groupe A en Orange (teinte 1 de la Maschine)");
    ft::check (QSettings().value ("colors/group0").toString() == customGroupColors()[0].name(), "retenu (Settings > Colors pareil)");
    bool exact = true;                               // chaque couleur de la liste allume sa teinte
    for (int i = 0; i < 16; ++i)
        exact = exact && session::niHueOf (MainWindow::settingsNiColor (i)) == i;
    ft::check (exact, "les 16 couleurs donnent les 16 teintes de la Maschine");
    ft::screens (*w).save ("a5b_color.png");
    ft::press (*w, "nav_next");
    w->soundKnob (1, 50);                            // A2 : Red
    ft::check (session::niHueOf (customGroupColors()[8]) == 0 && w->setColorGroup == 8, "> : encodeur 1 = groupe A2 (Red)");
    ft::press (*w, "screen_7");
    ft::check (! customGroupColors()[8].isValid() && customGroupColors()[0].isValid(), "7 RESET : A2 seul");
    ft::shift (*w, true);
    ft::press (*w, "screen_7");
    ft::shift (*w, false);
    ft::check (! customGroupColors()[0].isValid() && ! QSettings().contains ("colors/group0"), "Shift + 7 : toutes");
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModeNone, "8 BACK : ferme");
    customGroupColors().fill (QColor());
    return ft::finish ("a5b_test");
})
