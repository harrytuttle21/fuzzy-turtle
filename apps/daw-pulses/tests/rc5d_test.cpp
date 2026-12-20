// RC5d (18/12) : TRACKER aussi depuis STEP (les pas restent a gauche, STEP garde le tracker), plus de
// message « TRACKER » au milieu ; volume master a la Maschine : MIXER > 5 MASTER (encodeur 5), 4D en MIXER,
// VOLUME tenu + 4D partout (comme le pilote).
#include "harness.h"

namespace
{
int light (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : l.buttonFrame()[1 + (size_t) c->second.slot];
}
}

FT_TEST_MAIN ("rc5d_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const auto jog = [&] (int d) { emit w->maschine->jog (d); };
    const auto lit = [&] (const char* b) { return light (*w, b); };

    ft::section ("1. 3 TRACKER depuis STEP");
    ft::press (*w, "step");
    ft::check (w->stepMode, "STEP");
    ft::check (lit ("screen_3") > 0, "le bouton 3 est allume en STEP");
    w->toastText.clear();
    ft::press (*w, "screen_3");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeTracker && w->stepMode && ! w->trackerFull(), "tracker ouvert, STEP garde, tracker a droite");
    ft::check (w->toastText != "TRACKER", "plus de message TRACKER au milieu");
    ft::screens (*w).save ("rc5d_step_tracker.png");
    w->maschinePad (3, 100, true);
    w->maschinePad (3, 0, false);
    ft::wait (50);
    const seq::Pattern p = w->sequencer.pattern (w->state.group);
    ft::check (! p.rows[(size_t) w->stepOfPad (3)][(size_t) w->state.sound - 1].empty(), "pad 3 : son pas (mode STEP)");
    ft::press (*w, "step");
    ft::check (w->maschineMode == MainWindow::ModeTracker && ! w->stepMode && w->trackerFull(), "STEP dans le tracker : STEP off, le tracker reste");
    ft::press (*w, "step");
    ft::check (w->maschineMode == MainWindow::ModeTracker && w->stepMode, "STEP encore : STEP on, le tracker reste");
    ft::press (*w, "screen_3");
    ft::check (w->maschineMode == MainWindow::ModeNone && w->stepMode, "3 : tracker ferme, STEP reste");
    ft::screens (*w).save ("rc5d_step.png");
    ft::press (*w, "step");

    ft::section ("2. MIXER > 5 MASTER");
    w->state.masterVolume = 100;
    ft::press (*w, "mixer");
    const int dim = lit ("screen_5");
    ft::check (dim > 0, "5 MASTER allume (doux)");
    const size_t s5 = (size_t) w->state.index (w->state.group, 5);
    const int v5 = w->state.soundVolume[s5];
    ft::press (*w, "screen_5");
    ft::check (w->mixMaster && lit ("screen_5") > dim, "5 : l'encodeur 5 regle le master (voyant vif)");
    w->soundKnob (5, -10 * 8);
    ft::check (w->state.masterVolume == 90 && w->state.soundVolume[s5] == v5, "encodeur 5 : master 90, le son 5 ne bouge pas");
    ft::press (*w, "screen_4");
    w->soundKnob (5, 5 * 8);
    ft::check (w->state.masterVolume == 95, "en PAN aussi : encodeur 5 = master");
    ft::screens (*w).save ("rc5d_master_pan.png");
    ft::press (*w, "screen_4");
    ft::screens (*w).save ("rc5d_master.png");
    ft::press (*w, "screen_5");
    w->soundKnob (5, -3 * 8);
    ft::check (! w->mixMaster && w->state.masterVolume == 95 && w->state.soundVolume[s5] == v5 - 3, "5 encore : retour au son 5");

    ft::section ("3. 4D en MIXER, VOLUME + 4D partout");
    const int sound = w->state.sound;
    jog (2);
    ft::check (w->state.masterVolume == 99 && w->state.sound == sound, "MIXER : 4D = master (2 par cran), le son choisi ne change pas");
    ft::press (*w, "screen_2");                       // vue FX : le 4D regle aussi le master
    jog (-1);
    ft::check (w->state.masterVolume == 97, "MIXER > FX : 4D = master");
    ft::press (*w, "screen_2");
    ft::press (*w, "mixer");
    jog (1);
    ft::check (w->state.masterVolume == 97 && w->state.sound == std::min (16, sound + 1), "hors MIXER : 4D = le son, comme avant");
    const int volumeRest = lit ("volume");
    ft::button (*w, "volume", true);
    ft::check (volumeRest > 0 && lit ("volume") > volumeRest && w->toastText.startsWith ("MASTER 97"),
               QString ("VOLUME tenu : voyant vif (%1 > %2), message").arg (lit ("volume")).arg (volumeRest));
    jog (3);
    ft::check (w->state.masterVolume == 103, "VOLUME + 4D : master 103");
    ft::button (*w, "volume", false);
    jog (-1);
    ft::check (w->state.masterVolume == 103, "VOLUME relache : le 4D reprend son travail");
    w->state.masterVolume = 126;
    ft::button (*w, "volume", true);
    jog (5);
    ft::button (*w, "volume", false);
    ft::check (w->state.masterVolume == 127, "pas plus de 127");
    ft::check (QSettings().value ("volume/master").toInt() == 127, "garde (comme le Mixer de l'ordinateur)");
})
