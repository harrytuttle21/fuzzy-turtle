// Lot 7 (09/12) : « je choisis le pad 3 (Closed HH) en Pad mode, je passe en Keyboard :
// les pads jouent le son 5 ». Cause : la regle « batterie de synthese -> son 5 » (retiree, appli
// et pilote). Et SELECT eclaire quand SELECT + pad a une fonction (Keyboard, Chords, STEP, Song).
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

FT_TEST_MAIN ("lot7_keyboard_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::wait (50);
    ft::section ("Groupe par defaut : pads 1-4 = batterie de synthese (sans sample)");
    for (int p = 1; p <= 4; ++p)
        ft::check (w->state.samples[(size_t) w->state.index (0, p)].isEmpty(), QString ("pad %1 : %2, sans sample").arg (p).arg (w->padLabel (p)));

    ft::section ("Pad mode : son 3 choisi, puis KEYBOARD");
    w->setPadKeyboard (false);
    w->selectSound (3);
    ft::check (w->state.sound == 3, "son 3 choisi");
    ft::press (*w, "keyboard");
    ft::check (w->padKeyboard, "mode Keyboard");
    ft::check (w->state.sound == 3, QString ("le clavier joue le son choisi (son %1)").arg (w->state.sound.load()));
    fake.clear();
    ft::pad (*w, 9, true, 100, 60);
    ft::pad (*w, 9, false, 100, 60);
    bool hit3 = false;
    for (const auto& msg : fake.only ("/fuzzy/proto/hit"))
        hit3 |= msg.arg (0) == 3;
    ft::check (hit3, "pad 9 en Keyboard : le son 3 joue");

    ft::section ("CHORDS : le son choisi reste aussi");
    ft::press (*w, "pad_mode");
    w->selectSound (1);
    ft::press (*w, "chords");
    ft::check (w->padChords && w->state.sound == 1, QString ("Chords : son %1").arg (w->state.sound.load()));
    ft::press (*w, "pad_mode");

    ft::section ("SELECT eclaire en Keyboard (vif quand tenu) ; V6s1e : aussi en Pad mode (SELECT + pad = son)");
    ft::check (buttonLight (*w, "select") != 0, "Pad mode : SELECT allume (V6s1e : avant, eteint)");
    ft::press (*w, "keyboard");
    const uint8_t dim = buttonLight (*w, "select");
    ft::check (dim != 0, QString ("Keyboard : SELECT allume (%1)").arg (dim));
    ft::button (*w, "select", true);
    ft::check (buttonLight (*w, "select") > dim, "SELECT tenu : plus vif");
    ft::button (*w, "select", false);
    ft::press (*w, "pad_mode");
    ft::press (*w, "step");
    ft::check (buttonLight (*w, "select") != 0, "STEP : SELECT allume");
    ft::press (*w, "step");
})
