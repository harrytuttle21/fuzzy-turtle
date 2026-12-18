// RC5t (18/12) : vue TRACKER sur les ecrans de la Maschine (bouton 3), comme le pilote
#include "harness.h"
#include "maschine_draw.h"

namespace
{
seq::Cell note (int n, int v = 100) { seq::Cell c; c.note = n; c.velocity = v; return c; }
}

FT_TEST_MAIN ("rc5t_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto cell = [&] (int r, int t) { return w->sequencer.pattern (0).rows[(size_t) r][(size_t) t]; };
    w->sequencer.setPatternLength (0, 16);
    w->sequencer.setCell (0, 0, 0, note (36));
    w->sequencer.setCell (0, 4, 1, note (38, 90));
    w->selectSound (1);
    w->patternView->setCurrentCell (0, 0);

    ft::section ("1. Bouton 3 TRACKER (Pad mode)");
    {
        fc::Canvas l, r;
        w->mainScreenPainter (l, r);
        ft::check (l.at (250, 12) != l.at (250, 1), "legende 3 TRACKER sur l'ecran des pads");
    }
    const int view = w->currentView();
    ft::press (*w, "screen_3");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeTracker && w->trackerShown(), "la vue TRACKER, l'onglet Tracker devant");
    ft::screens (*w).save ("rc5t_full.png");

    ft::section ("2. Encodeurs et 4D");
    w->soundKnob (1, 24);
    ft::check (w->patternView->selectedRow() == 2, "encodeur 1 : ligne (2 crans)");
    w->soundKnob (1, -24);
    w->soundKnob (3, 2);
    ft::check (cell (0, 0).note == 38, "encodeur 3 : note +2");
    w->soundKnob (4, -10);
    ft::check (cell (0, 0).velocity == 90, "encodeur 4 : volume -10");
    w->undo (false);
    ft::check (cell (0, 0).note == 36 && cell (0, 0).velocity == 100, "un seul Undo pour la suite de crans");
    w->soundKnob (2, 12);
    ft::check (w->state.sound == 2 && w->patternView->selectedTrack() == 1, "encodeur 2 : piste 2 (son 2)");
    ft::press (*w, "nav_left");
    ft::press (*w, "nav_down");
    ft::check (w->state.sound == 1 && w->patternView->selectedRow() == 1, "4D gauche / bas");
    ft::press (*w, "nav_up");

    ft::section ("3. Appui long + tourner : deplacer, Shift : copier");
    w->trackerClick (true);
    w->trkPress.t0 -= 500;
    w->trackerTurn (3);
    w->trackerClick (false);
    ft::check (cell (0, 0).empty() && cell (3, 0).note == 36, "la note va a la ligne 4");
    w->maschineShift = true;
    w->trackerClick (true);
    w->trkPress.t0 -= 500;
    w->trackerTurn (-3);
    w->trackerClick (false);
    w->maschineShift = false;
    ft::check (cell (0, 0).note == 36 && cell (3, 0).note == 36, "Shift : copiee a la ligne 1");

    ft::section ("4. Double appui : couper, coller");
    w->trackerClick (true);
    w->trackerClick (false);
    w->trackerClick (true);
    w->trackerClick (false);
    ft::check (cell (0, 0).empty(), "double appui sur une note : coupee");
    w->trackerMoveLine (2);
    w->trackerClick (true);
    w->trackerClick (false);
    w->trackerClick (true);
    w->trackerClick (false);
    ft::check (cell (2, 0).note == 36, "double appui sur une ligne vide : collee");

    ft::section ("5. Shift + pad dans la vue");
    w->maschineShift = true;
    w->shiftPad (9);
    w->maschineShift = false;
    ft::check (cell (2, 0).empty() && w->trackerShown(), "Shift + pad 9 : Clear, l'onglet Tracker reste devant");

    ft::section ("6. Keyboard : le clavier a gauche, le tracker a droite");
    w->setPadKeyboard (true);
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeTracker && ! w->trackerKnob (0, 12), "KEYBOARD : la vue reste ; encodeur 1 : son travail");
    ft::screens (*w).save ("rc5t_keyboard.png");
    w->setPadKeyboard (false);

    ft::section ("7. Sortir, MIXER > 3");
    ft::press (*w, "screen_3");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeNone && w->currentView() == view, "3 encore : retour a la vue d'avant");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_3");
    ft::check (w->maschineMode == MainWindow::ModeTracker, "MIXER, 3 TRACKER : la vue tracker");
    ft::press (*w, "events");
    ft::check (w->maschineMode == MainWindow::ModeNone, "EVENTS : sort de la vue");
})
