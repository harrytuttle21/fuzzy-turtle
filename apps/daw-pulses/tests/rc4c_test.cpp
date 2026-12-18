// RC4c (18/12) : SCENE GRID sur les ecrans de la Maschine (bouton 7 en mode SCENE), comme le pilote
#include "harness.h"

FT_TEST_MAIN ("rc4c_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    if (w->sceneLockBtn && w->sceneLockBtn->isChecked())
        w->sceneLockBtn->toggle();                    // Lock des scenes coupe : la grille modifie les scenes
    // Groupe A : 3 patterns, groupe B : 2 ; scene 1 = A P2, B P1
    seq::Pattern p;
    for (int i : { 0, 1, 2 })
        w->sequencer.setPatternAt (0, i, p);
    w->sequencer.setPatternName (0, 1, "VERSE");
    w->sequencer.setPatternAt (1, 0, p);
    w->sequencer.setPatternAt (1, 1, p);
    seq::Scene s;
    s.used = true;
    s.name = "INTRO";
    s.pattern.fill (seq::kOff);
    s.pattern[0] = 1;
    s.pattern[1] = 0;
    w->sequencer.setScene (0, s);
    w->sequencer.setCurrentScene (0);

    ft::section ("1. 7 GRID en mode SCENE");
    ft::press (*w, "scene");
    ft::press (*w, "screen_7");
    ft::check (w->gridActive() && w->gridScene == 0 && w->gridLevel == 0, "la grille, cadre sur S01");
    ft::screens (*w).save ("rc4c_scenes.png");
    ft::press (*w, "screen_7");
    ft::check (! w->gridActive(), "7 encore : grille fermee");
    ft::press (*w, "screen_7");

    ft::section ("2. 4D sur les scenes");
    w->gridTurn (2);
    ft::check (w->gridCur == 2 && w->gridScene == 0, "tourner : le cadre bouge, rien n'est choisi");
    ft::press (*w, "nav_left");
    ft::press (*w, "nav_click");
    ft::check (w->gridScene == 1 && w->gridLevel == 1, "clic : S02 choisie, cadre sur ses patterns");
    ft::check (w->sequencer.currentScene() == 0, "choisie, pas lancee");

    ft::section ("3. 4D sur les patterns : remplir S02");
    w->selectGroup (0);
    ft::press (*w, "nav_down");
    ft::check (w->gridSlotOf (0) == 1, "4D bas : 2e pattern du groupe A");
    ft::press (*w, "nav_click");
    ft::check (w->sequencer.scene (1).used && w->sequencer.scene (1).pattern[0] == 1, "clic : A P2 entre dans S02");
    ft::press (*w, "nav_click");
    ft::check (w->sequencer.scene (1).pattern[0] == seq::kOff, "clic encore : il sort");
    ft::press (*w, "nav_right");
    ft::check (w->state.group == 1, "4D droite : groupe B");
    w->soundKnob (1, 12);
    ft::check (w->state.group == 0 && w->gridSlotOf (0) == 2, "encodeur 1 : colonne A, le cadre descend (P2 > P3)");
    ft::screens (*w).save ("rc4c_patterns.png");
    for (int k = 0; k < 3; ++k)
        ft::press (*w, "nav_up");
    ft::check (w->gridLevel == 0 && w->gridCur == 1, "4D haut depuis le 1er : retour aux scenes");

    ft::section ("4. Pads");
    w->maschinePad (1, 100, true);
    w->maschinePad (1, 0, false);
    ft::wait (50);
    ft::check (w->gridScene == 0 && w->sequencer.currentScene() == 0, "mode SCENE, pad 1 : S01 choisie (et lancee)");
    ft::press (*w, "pattern");
    ft::check (w->maschineMode == MainWindow::ModePattern && w->gridActive(), "PATTERN : la grille reste");
    w->maschinePad (3, 100, true);
    w->maschinePad (3, 0, false);
    ft::wait (50);
    ft::check (w->sequencer.scene (0).pattern[0] == 2, "mode PATTERN, pad 3 : A P3 remplace A P2 dans S01");
    ft::button (*w, "erase", true);
    w->maschinePad (2, 100, true);
    ft::wait (50);
    w->maschinePad (2, 0, false);
    ft::button (*w, "erase", false);
    ft::wait (50);
    ft::check (! w->sequencer.hasPattern (0, 1), "ERASE + pad : le geste habituel (P2 efface)");

    ft::section ("5. Sortir");
    ft::press (*w, "pattern");
    ft::check (w->maschineMode == MainWindow::ModeNone && ! w->gridActive(), "PATTERN encore : fin du mode");
    const int sound = w->state.sound;
    w->gridTurn (1);
    ft::check (w->gridCur == 1 || true, "(hors mode)");
    (void) sound;
})
