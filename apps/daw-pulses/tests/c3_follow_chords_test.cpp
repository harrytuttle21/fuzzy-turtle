// C3 (23/12) : FOLLOW : les pages de Pattern Select et des scenes suivent ce qui joue (choix 1a) ; accords de l'ordinateur
// a part de ceux des pads (Separate : 2a un type chacun, 3a le clavier MIDI suit l'ordinateur), par groupe, dans le projet.
#include "harness.h"
#include "pattern_bar.h"

namespace
{
using S = session::State;
QString notes (ft::FakeEngine& fake)
{
    QStringList out;
    for (const auto& m : fake.hits())
        out << QString::number (m.arg (2));
    fake.clear();
    return out.join (" ");
}
}

FT_TEST_MAIN ("c3_follow_chords_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto& st = w->state;
    auto* bar = w->patternBar;
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
    for (int i : { 0, 3, 20, 40 })
        sq.setPatternAt (0, i, p);
    sq.setPatternAt (1, 50, p);
    w->bpmBox->setValue (300);
    w->metroButton->setChecked (false);
    const auto play = [&] (int slot) { sq.selectPattern (0, slot, true); ft::wait (1100); };

    ft::section ("1. FOLLOW allume : la page suit le pattern qui joue");
    w->setViewFollow (true);
    sq.selectPattern (0, 0, false);
    bar->patternBank = 2;
    w->transport->play();
    ft::wait (200);
    ft::check (bar->patternBank == 0, "Play : la page de ce qui joue");
    play (20);
    ft::check (sq.currentPattern (0) == 20 && bar->patternBank == 1, "pattern 21 : page 2");
    bar->patternBank = 3;
    ft::wait (500);
    ft::check (bar->patternBank == 3, "page choisie a la main : elle reste");
    play (3);
    ft::check (bar->patternBank == 0, "jusqu'au prochain changement : page 1");
    sq.selectPattern (1, 50, false);
    sq.setGroupOff (1, false);
    w->selectGroup (1);
    ft::wait (300);
    ft::check (bar->patternBank == 3, "groupe B choisi : la page de son pattern");
    w->selectGroup (0);
    ft::wait (300);
    ft::check (bar->patternBank == 0, "retour au groupe A");

    ft::section ("2. Maschine : page choisie a la main en mode PATTERN : elle reste (live)");
    w->setMaschineMode (MainWindow::ModePattern);
    ft::wait (60);
    ft::press (*w, "nav_next");
    ft::press (*w, "nav_next");
    ft::check (bar->patternBank == 2, "> > : page 3");
    play (20);
    ft::check (sq.currentPattern (0) == 20 && bar->patternBank == 2, "le pattern change : les pads ne bougent pas");
    w->setMaschineMode (MainWindow::ModeNone, true);
    ft::wait (300);
    ft::check (bar->patternBank == 1, "mode ferme : la page de ce qui joue");
    w->setMaschineMode (MainWindow::ModePattern);
    play (40);
    ft::check (bar->patternBank == 2, "mode ouvert, page pas touchee : elle suit");
    w->setMaschineMode (MainWindow::ModeNone, true);

    ft::section ("3. FOLLOW eteint : la page ne bouge jamais seule");
    w->setViewFollow (false);
    play (0);
    ft::check (sq.currentPattern (0) == 0 && bar->patternBank == 2, "elle reste");
    w->setViewFollow (true);
    ft::check (bar->patternBank == 0, "FOLLOW rallume : tout de suite la bonne page");

    ft::section ("4. Scenes");
    seq::Scene sc;
    sc.used = true;
    sc.pattern[0] = 0;
    sq.setScene (18, sc);
    sq.launchScene (18, true);
    ft::wait (1100);
    ft::check (sq.currentScene() == 18 && bar->sceneBank == 1, "scene 19 : page 2 des scenes");
    w->transport->stop();
    ft::wait (60);

    ft::section ("5. Accords, Linked (par defaut) : comme avant");
    ft::check (! w->pcChordsSeparate, "par defaut : Linked");
    st.samples[0].clear();
    w->selectSound (1);
    w->keySettings.root = 0;
    w->keySettings.scale = 0;
    w->setPadChords (true);
    w->keySettings.chordMode = 1;
    w->keySettings.harmony = 2;
    w->saveKeySettings();
    ft::wait (60);
    fake.clear();
    w->playKey (60, 100, true);
    ft::wait (60);
    w->playKey (60, 0, false);
    const QString chord = notes (fake);
    ft::check (chord.split (' ').size() >= 3, "CHORDS sur la Maschine : accord au clavier aussi : " + chord);
    const auto midi = [&] (int n) { w->onMidiNote (1, n, 100, "X"); ft::wait (50); w->onMidiNote (1, n, 0, "X"); ft::wait (30); };

    ft::section ("6. Separate : un type d'accords pour chacun (2a)");
    w->setPcChordsSeparate (true);
    fake.clear();
    w->playKey (60, 100, true);
    ft::wait (50);
    w->playKey (60, 0, false);
    ft::check (notes (fake) == chord, "au depart : rien ne change");
    w->pcChordKeys.chordMode = 0;
    w->saveKeySettings();
    w->playKey (60, 100, true);
    ft::wait (50);
    w->playKey (60, 0, false);
    ft::check (notes (fake) == "60", "menu Chords de l'ordinateur sur Off : une note");
    ft::pad (*w, 1, true, 100, 60);
    ft::pad (*w, 1, false);
    const QString pad = notes (fake);
    ft::check (w->padChords && pad.split (' ').size() >= 3, "les pads gardent leur accord : " + pad);
    w->setPadChords (false);
    w->pcChordKeys.chordMode = 2;
    w->saveKeySettings();
    ft::wait (30);
    fake.clear();
    ft::check (w->keySettings.chordMode == 0 && w->pcChordKeys.chordMode == 2, "PAD MODE sur la Maschine : le Chord Set de l'ordinateur reste");
    w->playKey (60, 100, true);
    ft::wait (50);
    w->playKey (60, 0, false);
    const QString set = notes (fake);
    ft::check (set.split (' ').size() >= 3, "Chord Set au clavier : " + set);
    w->keySettings.root = 2;
    w->saveKeySettings();
    ft::check (w->pcChordKeys.root == 2, "la tonique reste commune");
    w->keySettings.root = 0;
    w->saveKeySettings();

    ft::section ("7. Par groupe, dans le projet");
    w->selectGroup (1);
    ft::check (w->pcChordKeys.chordMode == 0, "groupe B : jamais regle : des notes");
    w->selectGroup (0);
    ft::check (w->pcChordKeys.chordMode == 2, "groupe A : son Chord Set revient");
    w->project.name = "P";
    w->project.fromApp (sq, st, 120);
    QString error;
    w->project.save (tmp.path(), error);
    ft::check (! w->project.modified (sq, st, 120), "projet enregistre " + error);
    st.groupPads[0].pc = {};
    ft::check (w->project.modified (sq, st, 120), "un autre accord : projet a enregistrer");
    int bpm = 0;
    w->project.toApp (sq, st, bpm);
    ft::check (st.groupPads[0].pc.mode == 2 && st.groupPads[1].pc.mode == -1, "relu : A garde le sien, B n'a rien");
    w->loadGroupKey();
    ft::check (w->pcChordKeys.chordMode == 2, "et il joue");

    ft::section ("8. Clavier MIDI : il suit l'ordinateur (3a)");
    w->midiPadsMode = false;
    fake.clear();
    midi (60);
    ft::check (notes (fake) == set, "Separate : le Chord Set");
    ft::check (w->keyChords.isEmpty(), "toutes ses notes sont relachees");
    w->setPcChordsSeparate (false);
    fake.clear();
    midi (60);
    ft::check (notes (fake) == "60" && w->pcChordKeys.chordMode == w->keySettings.chordMode, "Linked : une note, comme avant");
    w->setPcChordsSeparate (true);
    ft::check (w->pcChordKeys.chordMode == 2, "Separate a nouveau : son choix est garde");
    return ft::finish ("c3_follow_chords_test");
})
