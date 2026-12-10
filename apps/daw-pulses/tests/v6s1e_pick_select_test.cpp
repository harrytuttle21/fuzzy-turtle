// V6s1e (10/12) : comme le pilote,
//   - page STEPS : bouton 1 (PICK) tenu + pad = choisir le pas sans l'allumer / l'eteindre
//     (l'arpege tenu par HOLD garde tous ses pas) ; pad seul : allume / eteint, comme avant ;
//   - SELECT + pad choisit le son dans tous les modes : page STEPS, Pad mode (sans jouer) ;
//     exception gardee : vue Song en Pad mode = ajouter la scene (select_keyboard_test).
#include "harness.h"

namespace {
uint8_t buttonLight (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? 255 : l.buttonFrame()[1 + (size_t) c->second.slot];
}

void maschinePad (MainWindow& w, int pad, bool down)
{
    w.playPad (pad, 100, down);
    emit w.maschine->pad (pad, 100, down);
    ft::wait (60);
}
} // namespace

FT_TEST_MAIN ("v6s1e_pick_select_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);                       // 1/16 = 125 ms
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int si3 = session::State::index (0, 3);

    ft::section ("Page STEPS, HOLD : PICK + pad choisit le pas sans trou dans l'arpege");
    {
        session::SoundArp a = w->state.soundArp[(size_t) si3];
        a.on = true;
        a.pattern.count = 4;
        w->state.soundArp[(size_t) si3] = a;
        w->arpChanged (si3);
    }
    w->selectSound (3);
    w->setArpHold (true);
    ft::pad (*w, 3, true, 100, 100);                 // l'arpege du son 3, garde par HOLD
    ft::pad (*w, 3, false, 100, 60);
    w->arpMenuButton();                              // page ARP
    w->nrScreenButton ("screen_4");                  // page STEPS
    ft::wait (60);
    ft::check (w->nrPage == 2, "page STEPS");
    w->onMaschineButton ("screen_1", true);          // PICK tenu
    ft::wait (60);
    ft::check (w->nrPickHeld, "PICK tenu");
    maschinePad (*w, 2, true);
    maschinePad (*w, 2, false);
    w->onMaschineButton ("screen_1", false);
    ft::wait (60);
    ft::check (w->nrStep == 1, QString ("pas 2 choisi (pas %1)").arg (w->nrStep + 1));
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[1].on, "le pas 2 reste allume");
    ft::check (! w->nrPickHeld, "PICK relache");
    fake.clear();
    ft::wait (1000);
    const int n = (int) fake.hits (3).size();
    ft::check (n >= 7 && n <= 9, QString ("arpege tenu : %1 notes en 1 s (7 a 9 : aucun trou)").arg (n));
    maschinePad (*w, 2, true);                       // pad seul : eteint, comme avant
    maschinePad (*w, 2, false);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[1].on, "pad seul : le pas 2 s'eteint");

    ft::section ("Page STEPS : SELECT + pad choisit le son, sans toucher aux pas");
    const session::ArpPattern before = w->state.soundArp[(size_t) si3].pattern;
    w->onMaschineButton ("select", true);
    maschinePad (*w, 6, true);
    maschinePad (*w, 6, false);
    w->onMaschineButton ("select", false);
    ft::check (w->state.sound == 6, QString ("son 6 choisi (son %1)").arg (w->state.sound.load()));
    ft::check (w->state.soundArp[(size_t) si3].pattern == before, "les pas du son 3 n'ont pas change");
    ft::check (w->nrPage == 2, "la page STEPS reste ouverte (son 6)");
    w->setArpHold (false);
    w->arpMenuButton();                              // fermer le menu
    ft::wait (60);

    ft::section ("Pad mode : SELECT + pad choisit le son sans jouer ; SELECT allume");
    ft::check (! w->noteRepeat->menu && ! w->padKeyboard, "Pad mode, menu ferme");
    ft::check (buttonLight (*w, "select") != 0, "SELECT allume (doux)");
    fake.clear();
    w->onMaschineButton ("select", true);
    maschinePad (*w, 9, true);
    maschinePad (*w, 9, false);
    w->onMaschineButton ("select", false);
    ft::check (w->state.sound == 9, "son 9 choisi");
    ft::check (fake.hits (9).empty(), QString ("rien ne joue (recu %1)").arg (fake.hits (9).size()));
    maschinePad (*w, 10, true);                      // sans SELECT : joue et choisit, comme avant
    maschinePad (*w, 10, false);
    ft::check (fake.hits (10).size() == 1 && w->state.sound == 10, "pad 10 seul : joue et choisit le son 10");

    ft::section ("Page STEPS : un pas avec ratchet garde une barre pleine (« x2 » ecrit dessous)");
    {
        session::SoundArp a = w->state.soundArp[(size_t) si3];
        a.pattern.steps[1].ratchet = 2;
        a.pattern.steps[2].ratchet = 3;
        for (int k : { 1, 2 })
        {
            a.pattern.steps[(size_t) k].on = true;
            a.pattern.steps[(size_t) k].velocity = 100;
        }
        w->state.soundArp[(size_t) si3] = a;
        w->arpChanged (si3);
    }
    w->selectSound (3);
    w->arpMenuButton();
    w->nrScreenButton ("screen_4");
    w->nrStep = 15;
    ft::wait (100);
    const QImage img = ft::screens (*w);
    img.save ("v6s1e_ratchet_app.png");
    const QColor acc = session::groupColor (0);
    for (int k : { 1, 2 })
    {
        const int x = k * 30 + 2 + 4, top = 62, h = 78, bh = h * 100 / 200;
        bool solid = true;
        for (int y = top + h - bh; y < top + h; ++y)
            solid = solid && img.pixelColor (x, y).rgb() == acc.rgb();
        ft::check (solid, QString ("pas %1 (ratchet %2) : barre pleine").arg (k + 1).arg (k + 1));
    }
    w->arpMenuButton();
})
