// RC5e2 (18/12) : un groupe en Keyboard ou Chords garde son mode quand on va choisir un pattern dans un autre
// groupe puis qu'on revient (signale le 18/12 a 23 h 38 : pas un defaut, le mode est garde sous PATTERN).
// 4D en mode PATTERN (choix 2a) : tourner = cadre, clic = choisir. Voyants PATTERN / SCENE / MIXER (choix 3a) :
// vifs = leur mode ouvert (ou le bouton tenu ; SCENE : aussi une scene en cours), plus la vue de l'ordinateur.
#include "harness.h"

namespace {

int light (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : l.buttonFrame()[1 + (size_t) c->second.slot];
}

QString modeOf (MainWindow& w) { return w.padChords ? "chords" : w.padKeyboard ? "keyboard" : "pads"; }

} // namespace

FT_TEST_MAIN ("rc5e2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    ft::giveInstruments (*w, 1);

    const auto back = [&] (const char* how, const std::function<void()>& visitA, const char* mode)
    {
        ft::section (QString ("%1 : %2").arg (mode, how).toUtf8().constData());
        w->selectGroup (1);                           // groupe B
        if (QString (mode) == "keyboard")
            ft::press (*w, "keyboard");
        else
            ft::press (*w, "chords");
        ft::check (modeOf (*w) == mode, "groupe B en " + QString (mode));
        visitA();
        ft::check (w->state.group == 0, "on est sur le groupe A");
        ft::press (*w, "group_b");
        ft::check (w->state.group == 1 && modeOf (*w) == mode, QString ("retour sur B : %1 (recu %2)").arg (mode, modeOf (*w)));
        ft::press (*w, "pad_mode");
    };
    for (const char* mode : { "keyboard", "chords" })
    {
        back ("bouton du groupe A seul", [&] { ft::press (*w, "group_a"); }, mode);
        back ("groupe A, puis PATTERN + pad 2", [&]
        {
            ft::press (*w, "group_a");
            ft::button (*w, "pattern", true);
            w->maschinePad (2, 100, true);
            w->maschinePad (2, 0, false);
            ft::button (*w, "pattern", false);
        }, mode);
        back ("groupe A, mode PATTERN, pad 2, PATTERN", [&]
        {
            ft::press (*w, "group_a");
            ft::press (*w, "pattern");
            w->maschinePad (2, 100, true);
            w->maschinePad (2, 0, false);
            ft::press (*w, "pattern");
        }, mode);
        back ("mode PATTERN d'abord, groupe A, pad 2", [&]
        {
            ft::press (*w, "pattern");
            ft::press (*w, "group_a");
            w->maschinePad (2, 100, true);
            w->maschinePad (2, 0, false);
            ft::press (*w, "pattern");
        }, mode);
        {
            ft::section (QString ("%1 : groupe A, PATTERN, pad 2, groupe B (PATTERN reste ouvert), puis PATTERN").arg (mode).toUtf8().constData());
            w->selectGroup (1);
            ft::press (*w, QString (mode) == "keyboard" ? "keyboard" : "chords");
            ft::press (*w, "group_a");
            ft::press (*w, "pattern");
            w->maschinePad (2, 100, true);
            w->maschinePad (2, 0, false);
            ft::press (*w, "group_b");
            ft::check (w->state.group == 1 && w->maschineMode == MainWindow::ModePattern, "groupe B, toujours en mode PATTERN");
            ft::check (modeOf (*w) == mode, QString ("le mode du groupe B est garde dessous : %1 (recu %2)").arg (mode, modeOf (*w)));
            ft::press (*w, "pattern");
            ft::check (w->maschineMode == MainWindow::ModeNone && modeOf (*w) == mode, QString ("PATTERN ferme : %1 revient (recu %2)").arg (mode, modeOf (*w)));
            ft::press (*w, "pad_mode");
        }
        back ("groupe A a la souris, pattern 2 a la souris", [&]
        {
            w->selectGroup (0);
            w->sequencer.selectPattern (0, 1, false);
            w->patternBar->refresh();
        }, mode);
    }

    ft::section ("4D en mode PATTERN : tourner = cadre, clic = choisir");
    w->selectGroup (0);
    ft::press (*w, "pattern");
    const int cur = w->sequencer.currentPattern (0);
    emit w->maschine->jog (2);
    ft::check (w->patFrame == cur, QString ("1er cran : le cadre sur le pattern en cours (%1, recu %2)").arg (cur).arg (w->patFrame));
    emit w->maschine->jog (2);
    ft::check (w->patFrame == cur + 2, "2 crans : 2 patterns plus loin");
    ft::screens (*w).save ("rc5e2_pattern_frame.png");
    ft::press (*w, "nav_click");
    ft::check (w->sequencer.currentPattern (0) == cur + 2, "clic : le pattern encadre est choisi");
    emit w->maschine->jog (16);
    ft::check (w->patFrame == cur + 18 && w->patternBar->patternBank == (cur + 18) / 16, "la banque suit le cadre");
    ft::press (*w, "pattern");
    ft::check (w->patFrame == -1, "mode ferme : plus de cadre");

    ft::section ("Voyants : vifs = leur mode, plus la vue de l'ordinateur");
    w->showLeftTab (1);                               // onglet Pattern devant
    w->refreshMaschine();
    const int patDim = light (*w, "pattern");
    ft::press (*w, "pattern");
    const int patOn = light (*w, "pattern");
    ft::check (patOn > patDim, "mode PATTERN : vif");
    ft::press (*w, "pattern");
    w->showLeftTab (1);
    w->refreshMaschine();
    ft::check (light (*w, "pattern") < patOn, "PATTERN ferme, onglet Pattern devant : doux (avant : vif)");
    w->showLeftTab (0);                               // Mixer devant
    w->refreshMaschine();
    ft::check (light (*w, "mixer") < patOn, "MIXER : onglet Mixer devant, mode ferme : doux (avant : vif)");
    ft::press (*w, "mixer");
    ft::check (light (*w, "mixer") > light (*w, "pattern"), "mode MIXER : vif");
    ft::press (*w, "mixer");
})
