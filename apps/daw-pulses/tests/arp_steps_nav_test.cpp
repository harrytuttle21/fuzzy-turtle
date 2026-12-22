// 22/12 : page STEPS de l'Arp sur la Maschine : la molette 4D (un pas par cran) et < > choisissent le pas, en
// boucle (apres 16 : 1, choix 1) ; le clic de la 4D allume / eteint le pas choisi (choix 2). Avant : la 4D
// changeait le son choisi, < > ne faisaient rien. Pages REPEAT et ARP : la 4D choisit toujours le son.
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

FT_TEST_MAIN ("arp_steps_nav_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->selectSound (3);
    const int si3 = session::State::index (0, 3);
    w->arpMenuButton();                              // page ARP
    ft::wait (60);
    ft::section ("1. Page ARP : la 4D choisit toujours le son");
    emit w->maschine->jog (1);
    ft::wait (60);
    ft::check (w->state.sound == 4, QString ("son 4 (son %1)").arg (w->state.sound.load()));
    emit w->maschine->jog (-1);
    ft::wait (60);
    w->nrScreenButton ("screen_4");                  // page STEPS
    ft::wait (60);
    ft::check (w->nrPage == 2 && w->state.sound == 3, "page STEPS, son 3");

    ft::section ("2. Page STEPS : 4D et < > choisissent le pas, en boucle");
    w->nrStep = 0;
    emit w->maschine->jog (1);
    ft::wait (60);
    ft::check (w->nrStep == 1 && w->state.sound == 3, QString ("4D + 1 : pas 2, le son ne change pas (pas %1, son %2)")
                                                          .arg (w->nrStep + 1).arg (w->state.sound.load()));
    emit w->maschine->jog (3);
    ft::wait (60);
    ft::check (w->nrStep == 4, "4D + 3 : pas 5");
    w->onMaschineButton ("nav_next", true);
    w->onMaschineButton ("nav_next", false);
    ft::wait (60);
    ft::check (w->nrStep == 5, "> : pas 6");
    w->onMaschineButton ("nav_prev", true);
    w->onMaschineButton ("nav_prev", false);
    w->onMaschineButton ("nav_prev", true);
    w->onMaschineButton ("nav_prev", false);
    ft::wait (60);
    ft::check (w->nrStep == 3, "< < : pas 4");
    w->nrStep = 15;
    w->onMaschineButton ("nav_next", true);
    w->onMaschineButton ("nav_next", false);
    ft::wait (60);
    ft::check (w->nrStep == 0, "> apres 16 : pas 1 (boucle)");
    emit w->maschine->jog (-1);
    ft::wait (60);
    ft::check (w->nrStep == 15, "4D - 1 avant 1 : pas 16");
    ft::check (buttonLight (*w, "nav_prev") > 0 && buttonLight (*w, "nav_next") > 0, "< > allumes");
    ft::screens (*w).save ("arp_steps_nav.png");

    ft::section ("3. Clic de la 4D : le pas choisi allume / eteint ; les encodeurs reglent ce pas");
    w->nrStep = 2;
    const bool was = w->state.soundArp[(size_t) si3].pattern.steps[2].on;
    w->onMaschineButton ("nav_click", true);
    w->onMaschineButton ("nav_click", false);
    ft::wait (60);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[2].on != was, "clic : le pas 3 change");
    w->undo (false);
    ft::wait (60);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[2].on == was, "Annuler : comme avant");
    const int vel = w->state.soundArp[(size_t) si3].pattern.steps[2].velocity;
    w->soundKnob (1, 16);                            // encodeur 1 : Veloc du pas choisi (+ 2 x 5)
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[2].velocity != vel, "encodeur 1 : la force du pas 3");

    ft::section ("4. Menu ferme : < > et 4D comme avant");
    w->arpMenuButton();
    ft::wait (60);
    ft::check (! w->noteRepeat->menu, "menu ferme");
    emit w->maschine->jog (1);
    ft::wait (60);
    ft::check (w->state.sound == 4, "4D : le son suivant");
    return ft::finish ("arp_steps_nav_test");
})
