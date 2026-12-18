// RC5c (18/12) : page SCENE FX sur l'ecran droit de la Maschine (mode SCENE, bouton 6), comme le pilote :
// memes reglages que la fenetre « Edit FX... » de la scene.
#include "harness.h"

FT_TEST_MAIN ("rc5c_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    using S = session::State;
    const size_t master = (size_t) S::kMasterFx;
    w->state.fxPath[0][0] = "/fake/reverb.fzplugin";   // groupe A : 2 effets ; groupe C : 1 ; master : 1
    w->state.fxPath[0][1] = "/fake/delay.fzplugin";
    w->state.fxPath[2][2] = "/fake/chorus.fzplugin";
    w->state.fxPath[master][0] = "/fake/limiter.fzplugin";
    seq::Scene s;
    s.used = true;
    s.name = "INTRO";
    w->sequencer.setScene (0, s);
    w->sequencer.setScene (1, s);
    w->sequencer.setCurrentScene (0);
    const auto scene = [&] { return w->sequencer.scene (0); };
    const auto jog = [&] (int d) { emit w->maschine->jog (d); };

    ft::section ("1. 6 FX en mode SCENE");
    ft::press (*w, "scene");
    ft::check (! w->sfxActive(), "SCENE : la page des scenes");
    ft::screens (*w).save ("rc5c_scene.png");
    ft::press (*w, "screen_6");
    ft::check (w->sfxActive() && w->sfxVoices() == QList<int> { 0, 2, (int) master }, "6 : page SCENE FX, voies A, C, MASTER");
    ft::check (scene().fx[0] == seq::kFxKeep, "au depart : - partout");

    ft::section ("2. 4D : choisir et regler");
    jog (1);
    ft::check (scene().fx[0] == seq::kFxOn, "tourner : bouton FX de A = ON");
    jog (1);
    jog (1);
    ft::check (scene().fx[0] == seq::kFxOff, "encore : OFF (s'arrete a OFF)");
    ft::press (*w, "nav_right");
    jog (1);
    jog (1);
    ft::check (w->sfxCol == 1 && scene().fxSlot[0][0] == seq::kFxOff, "4D droite : effet 1 de A = OFF");
    jog (-1);
    ft::check (scene().fxSlot[0][0] == seq::kFxOn, "tourner a gauche : ON");
    ft::press (*w, "nav_down");
    jog (1);
    ft::check (w->sfxRow == 1 && scene().fxSlot[2][0] == seq::kFxKeep, "voie C, effet 1 vide : rien");
    ft::press (*w, "nav_right");
    ft::press (*w, "nav_right");
    jog (2);
    ft::check (scene().fxSlot[2][2] == seq::kFxOn, "voie C, effet 3 (chorus) = ON");
    ft::screens (*w).save ("rc5c_fx.png");

    ft::section ("3. Annuler : un Cmd+Z par suite de crans");
    w->undo (false);
    ft::wait (50);
    ft::check (scene().fxSlot[2][2] == seq::kFxKeep && scene().fxSlot[0][0] == seq::kFxOn, "Cmd+Z : le chorus revient a -");

    ft::section ("4. 5 TAKE, Shift + 5 ALL -");
    w->state.fxChainOff[master] = true;
    w->state.fxBypass[0][1] = true;
    ft::press (*w, "screen_5");
    ft::check (scene().fx[master] == seq::kFxOff && scene().fxSlot[0][1] == seq::kFxOff && scene().fxSlot[0][0] == seq::kFxOn
                   && scene().fx[2] == seq::kFxOn && scene().fxSlot[2][0] == seq::kFxKeep,
               "TAKE : l'etat du Mixer (les cases sans effet restent -)");
    w->maschineShift = true;
    ft::screens (*w).save ("rc5c_shift.png");
    ft::press (*w, "screen_5");
    w->maschineShift = false;
    ft::check (! scene().hasFx(), "Shift + 5 : ALL -");
    w->undo (false);
    ft::wait (50);
    ft::check (scene().fx[master] == seq::kFxOff, "Cmd+Z : TAKE revient");

    ft::section ("5. La scene joue ses effets (meme fonction que la fenetre Edit FX)");
    w->state.fxChainOff[master] = false;
    w->state.fxBypass[0][1] = false;
    w->applySceneFx (0);
    ft::check (w->state.fxChainOff[master] && w->state.fxBypass[0][1], "applySceneFx : master coupe, delay en bypass");

    ft::section ("6. Scene verrouillee, autre scene, sortir");
    seq::Scene locked = w->sequencer.scene (0);
    locked.locked = true;
    w->sequencer.setScene (0, locked);
    const auto before = scene().fx;
    jog (-1);
    ft::check (scene().fx == before && w->toastText.contains ("locked"), "scene verrouillee : rien ne change");
    w->sequencer.setCurrentScene (1);
    w->refreshMaschine();
    jog (1);
    ft::check (w->sequencer.scene (1).hasFx(), "la page suit la scene choisie (S02)");
    ft::press (*w, "screen_7");
    ft::check (w->gridActive() && ! w->sfxActive() && ! w->sfxOn, "7 GRID remplace la page");
    ft::press (*w, "screen_6");
    ft::check (w->sfxActive() && ! w->gridOn, "6 depuis la grille : la page revient");
    if (w->sceneLockBtn && w->sceneLockBtn->isChecked())
        w->sceneLockBtn->toggle();                    // Lock des scenes coupe : NAME peut s'ouvrir
    ft::press (*w, "screen_8");
    ft::check (w->nameEdit == MainWindow::NameScene && ! w->sfxActive(), "8 NAME : le nom a la place de la page");
    ft::press (*w, "screen_8");
    ft::check (w->sfxActive(), "8 encore : la page revient");
    ft::press (*w, "screen_6");
    ft::check (! w->sfxActive(), "6 encore : page fermee");
    ft::press (*w, "screen_6");
    ft::press (*w, "scene");
    ft::press (*w, "scene");
    ft::check (w->maschineMode == MainWindow::ModeScene && ! w->sfxActive(), "SCENE rouvert : la page des scenes");
    w->sequencer.setCurrentScene (-1);
    ft::press (*w, "screen_6");
    ft::check (! w->sfxActive() && w->toastText.contains ("scene first"), "sans scene : la page ne s'ouvre pas");
})
