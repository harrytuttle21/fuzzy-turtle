// RC4a : modes PATTERN et SCENE de la Maschine (pads, boutons, ecrans, lumieres, noms, annulation)
#include "harness.h"

namespace
{
void mpad (MainWindow& w, int p) { w.maschinePad (p, 100, true); ft::wait (15); w.maschinePad (p, 0, false); ft::wait (15); }
void note (MainWindow& w, int g, int row, int track, int n, int offset = 0) { w.sequencer.setCell (g, row, track, { n, 100, 1, offset }); }
void knob (MainWindow& w, int k, int steps) { w.soundKnob (k, steps * 8); ft::wait (5); }

void run()
{
    ft::FakeEngine fake;
    auto win = ft::makeWindow();
    MainWindow& w = *win;
    auto& q = w.sequencer;
    ft::giveInstruments (w, 0);
    w.showLeftTab (3);
    ft::wait (60);

    const int start = w.currentView();
    ft::section ("1. Ouvrir et fermer (k1)");
    ft::press (w, "pattern");
    ft::check (w.maschineMode == MainWindow::ModePattern && w.currentView() == 1, "PATTERN : mode ouvert, vue Pattern");
    ft::press (w, "scene");
    ft::check (w.maschineMode == MainWindow::ModeScene && w.currentView() == 6, "SCENE : mode SCENE, vue Scenes");
    ft::press (w, "scene");
    ft::check (w.maschineMode == MainWindow::ModeNone && w.currentView() == start, "2e appui : ferme, retour a la vue d'avant");
    w.showLeftTab (1);
    ft::press (w, "pattern");
    ft::check (w.maschineMode == MainWindow::ModePattern && w.currentView() == 1, "deja dans la vue Pattern : le mode s'ouvre quand meme");
    for (const char* b : { "mixer", "keyboard" })
    {
        ft::press (w, b);
        // RC5a : MIXER quitte PATTERN et ouvre le mixeur de la Maschine
        ft::check (w.maschineMode == (QString (b) == "mixer" ? MainWindow::ModeMixer : MainWindow::ModeNone), qPrintable (QString (b) + " : quitte le mode"));
        ft::press (w, "pattern");
    }
    ft::check (w.padKeyboard, "KEYBOARD en est sorti, et s'est allume");
    ft::press (w, "keyboard");
    ft::check (w.maschineMode == MainWindow::ModeNone && w.padKeyboard, "KEYBOARD deja dessous : on y revient, pas eteint");
    ft::press (w, "pad_mode");

    ft::section ("2. Tenir + pad (l1) et pads de l'ordinateur");
    ft::button (w, "pattern", true);
    mpad (w, 3);
    ft::button (w, "pattern", false);
    ft::check (q.currentPattern (0) == 2 && w.maschineMode == MainWindow::ModeNone, "PATTERN tenu + pad 3 : pattern 3, pas de mode");
    ft::press (w, "pattern");
    fake.clear();
    w.state.sound = 1;
    mpad (w, 5);
    ft::check (q.currentPattern (0) == 4 && fake.hits().empty() && w.state.sound == 1, "mode : pad 5 = pattern 5, aucun son");
    ft::pad (w, 5, true);
    ft::pad (w, 5, false);
    ft::check (fake.hits (5).size() == 1 && q.currentPattern (0) == 4, "pad a la souris : joue son son");
    ft::button (w, "select", true);
    mpad (w, 7);
    ft::button (w, "select", false);
    ft::check (w.state.sound == 7 && q.currentPattern (0) == 4, "SELECT + pad : choisit le son");
    ft::button (w, "mute", true);
    mpad (w, 2);
    ft::button (w, "mute", false);
    ft::check (w.state.soundMute[1] && q.currentPattern (0) == 4, "MUTE + pad : coupe le son");
    w.state.soundMute[1] = false;

    ft::section ("3. Mode PATTERN");
    mpad (w, 5);
    ft::check (q.currentCombo()[0] == seq::kOff, "meme pad : eteint");
    mpad (w, 5);
    ft::check (q.currentCombo()[0] == 4, "encore : rallume");
    note (w, 0, 0, 0, 60, 6);
    note (w, 0, 2, 6, 60, -8);
    q.setPatternName (0, 4, "VERSE");
    ft::button (w, "duplicate", true);
    mpad (w, 6);
    ft::button (w, "duplicate", false);
    ft::check (q.currentPattern (0) == 5 && q.patternAt (0, 5).rows[2][6].note == 60 && q.patternName (0, 5) == "VERSE #2", "DUPLICATE + pad 6 : copie, choisie");
    ft::shift (w, true);
    mpad (w, 6);
    ft::check (q.patternAt (0, 5).rows[0][0].offset == 3 && q.patternAt (0, 5).rows[2][6].offset == -4, "Shift + 6 : Quantize 50 % de tout le pattern");
    mpad (w, 5);
    ft::check (q.patternAt (0, 5).rows[0][0].offset == 0, "Shift + 5 : Quantize");
    mpad (w, 16);
    ft::check (q.patternAt (0, 5).rows[2][6].note == 72 && q.patternAt (0, 5).rows[0][0].note == 60, "Shift + 16 : octave + (sons 5-16)");
    mpad (w, 1);
    ft::check (q.patternAt (0, 5).rows[2][6].note == 60, "Shift + 1 : annule");
    mpad (w, 11);
    mpad (w, 9);
    ft::check (q.patternAt (0, 5).rows[2][6].empty(), "Shift + 9 : Clear");
    mpad (w, 12);
    ft::check (q.patternAt (0, 5).rows[2][6].note == 60, "Shift + 12 : Paste");
    ft::shift (w, false);
    ft::button (w, "erase", true);
    mpad (w, 5);
    ft::button (w, "erase", false);
    ft::check (! q.hasPattern (0, 4), "ERASE + pad 5 : efface, sans question");
    ft::shift (w, true);
    mpad (w, 1);
    ft::shift (w, false);
    ft::check (q.hasPattern (0, 4) && q.patternName (0, 4) == "VERSE", "annule : il revient");
    ft::press (w, "nav_next");
    ft::check (w.patternBar->patternBank == 1, "> : banque 2");
    mpad (w, 1);
    ft::check (q.currentPattern (0) == 16, "pad 1 : pattern 17");
    ft::press (w, "nav_prev");
    mpad (w, 6);
    ft::screens (w).save ("rc4a_pattern.png");

    ft::section ("4. Noms");
    ft::press (w, "screen_8");
    knob (w, 7, 3);
    ft::check (q.patternName (0, 5) == "CHORUS", "encodeur 7 : nom tout pret");
    knob (w, 5, 7);
    knob (w, 6, 2);
    ft::check (q.patternName (0, 5) == "CHORUS B", "encodeurs 5 et 6 : 8e lettre = B");
    ft::screens (w).save ("rc4a_name.png");
    ft::press (w, "screen_8");
    ft::check (w.nameEdit == MainWindow::NameNone, "bouton 8 : fini");
    w.undo (false);
    ft::check (q.patternName (0, 5) == "VERSE #2", "un seul Undo pour tout le nom");
    ft::press (w, "screen_7");
    knob (w, 7, 12);
    ft::check (w.state.groupLabel[0] == "DRUMS", "bouton 7 : nom du groupe");
    ft::press (w, "screen_7");
    const int volume = w.state.soundVolume[(size_t) w.state.index (0, w.state.sound)];
    knob (w, 1, -4);                                 // A1b : 25 crans par unite (32 crans)
    ft::check (w.state.soundVolume[(size_t) w.state.index (0, w.state.sound)] != volume, "nom ferme : les encodeurs reglent le son");

    ft::section ("5. Mode SCENE");
    ft::press (w, "scene");
    ft::check (w.scenesLocked(), "Lock allume au depart");
    mpad (w, 1);
    ft::check (q.scene (0).used && q.scene (0).pattern[0] == 5 && q.currentScene() == 0, "pad vide : range ce qui joue");
    q.selectPattern (0, 4, false);
    q.setCurrentScene (-1);
    mpad (w, 2);
    ft::check (q.scene (1).used && q.scene (1).pattern[0] == 4, "pad 2 : 2e scene");
    mpad (w, 1);
    ft::check (q.currentPattern (0) == 5 && q.currentScene() == 0 && w.gridScene == 0, "pad 1 : lancee ; la Scene Grid suit");
    ft::button (w, "erase", true);
    mpad (w, 2);
    ft::check (q.scene (1).used, "Lock : ERASE refuse");
    ft::press (w, "screen_5");
    ft::check (! w.scenesLocked(), "bouton 5 : Lock eteint");
    mpad (w, 2);
    ft::button (w, "erase", false);
    ft::check (! q.scene (1).used, "ERASE + pad 2 : effacee");
    ft::shift (w, true);
    mpad (w, 1);
    ft::shift (w, false);
    ft::check (q.scene (1).used, "Shift + 1 : revient");
    mpad (w, 1);
    ft::button (w, "select", true);
    ft::press (w, "group_b");
    ft::check (q.scene (0).pattern[1] == seq::kFree && w.state.group == 0, "SELECT + groupe B : libre, A reste choisi");
    q.selectPattern (0, 2, false);
    mpad (w, 1);
    ft::button (w, "select", false);
    ft::check (q.scene (0).pattern[0] == 2 && q.scene (0).pattern[1] == seq::kFree, "SELECT + pad : remplacee, B reste libre");
    ft::button (w, "duplicate", true);
    mpad (w, 3);
    ft::button (w, "duplicate", false);
    ft::check (q.scene (2).used && q.scene (2).pattern[0] == 2 && q.currentScene() == 2, "DUPLICATE + pad 3");
    ft::press (w, "screen_8");
    knob (w, 7, 1);
    ft::press (w, "screen_8");
    ft::check (q.scene (2).name == "INTRO", "nom de la scene");
    ft::shift (w, true);
    mpad (w, 16);
    ft::check (q.scene (2).locked, "Shift + 16 : verrouillee");
    mpad (w, 9);
    ft::check (q.scene (2).used, "verrouillee : Clear refuse");
    ft::screens (w).save ("rc4a_scene_shift.png");
    mpad (w, 16);
    mpad (w, 11);
    mpad (w, 9);
    ft::shift (w, false);
    ft::check (! q.scene (2).used && q.currentScene() == -1, "deverrouillee : Clear");
    mpad (w, 1);
    ft::shift (w, true);
    mpad (w, 12);
    ft::shift (w, false);
    ft::check (q.scene (0).name == "INTRO", "Shift + 12 : Paste");
    ft::screens (w).save ("rc4a_scene.png");

    w.showLeftTab (7);
    ft::wait (60);
    ft::check (w.maschineMode == MainWindow::ModeScene, "onglet Song ouvert a la souris : le mode reste");
    ft::press (w, "nav_next");
    ft::check (w.patternBar->sceneBank == 1, "ses boutons aussi (pas ceux de la vue Song)");
    ft::press (w, "nav_prev");
    ft::section ("6. Lumieres");
    {
        fuzzy::control::Mk3Lights l;
        w.paintModeLights (l, true);
        const auto a = l.padFrame();
        ft::check (a[1 + (size_t) fuzzy::control::padLightSlot (1)] != 0 && a[1 + (size_t) fuzzy::control::padLightSlot (3)] == 0, "scene pleine allumee, vide eteinte");
    }

    ft::section ("7. En lecture");
    ft::press (w, "pattern");
    w.transport->play();
    ft::wait (300);
    mpad (w, 5);
    ft::check (q.queuedPattern (0) == 4, "pattern demande : a la fin de celui qui joue");
    ft::screens (w).save ("rc4a_queue.png");
    w.transport->stop();
    ft::wait (60);

    ft::section ("8. STEP et menu Note Repeat");
    ft::press (w, "pattern");
    ft::press (w, "step");
    ft::press (w, "pattern");
    mpad (w, 3);
    ft::check (w.stepMode && q.currentPattern (0) == 2, "STEP dessous : les pads choisissent les patterns");
    ft::press (w, "step");
    ft::check (w.stepMode && w.maschineMode == MainWindow::ModeNone, "STEP : on y revient");
    ft::press (w, "step");
    ft::press (w, "note_repeat");
    ft::press (w, "pattern");
    ft::check (! w.noteRepeat->menu && w.maschineMode == MainWindow::ModePattern, "le menu Note Repeat laisse la place");
    const int notes = (int) q.pattern (0).rows[0][0].note;
    ft::press (w, "nav_click");
    ft::check ((int) q.pattern (0).rows[0][0].note == notes && w.currentView() == 1, "molette : n'ecrit rien dans le mode");
}
}

FT_TEST_MAIN ("rc4a_test", { run(); })
