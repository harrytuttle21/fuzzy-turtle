// Lot 4 (08/12) : cadenas du Piano Roll (Roll, Steps, Track) et mode STEP de la Maschine dans l'appli.
// - Cadenas ferme : on choisit, on copie, on ecoute ; rien n'est ajoute, efface ni deplace.
// - L'onglet Tracker garde son bouton, renomme « KB Edit ».
// - STEP : pads 13-16 = pas 1-4 ; cadenas ouvert : un pad pose / enleve le pas ; ferme : on ecoute.
#include "harness.h"

namespace {

int notesOf (MainWindow& w, int track)
{
    int n = 0;
    const seq::Pattern p = w.sequencer.pattern (w.state.group);
    for (int r = 0; r < p.length; ++r)
        n += p.rows[(size_t) r][(size_t) track].empty() ? 0 : 1;
    return n;
}

bool cellAt (MainWindow& w, int row) { return ! w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) (w.state.sound - 1)].empty(); }

void mouse (QWidget* v, QEvent::Type type, const QPointF& p, Qt::MouseButton b, Qt::MouseButtons bs)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), b, bs, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}

uint8_t padLight (MainWindow& w, int pad)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    return l.padFrame()[1 + (size_t) fuzzy::control::padLightSlot (pad)];
}

} // namespace

FT_TEST_MAIN ("lot4_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->selectSound (3);
    w->rollDock->show();
    w->rollDock->raise();
    ft::wait (150);
    const int t = w->state.sound - 1;

    // ------------------------------------------------------------ boutons
    ft::section ("Un seul cadenas (Edit) pour Roll, Steps, Track ; l'onglet Tracker : KB Edit");
    ft::check (w->trackerEditButton->text() == "KB Edit", "onglet Tracker : « " + w->trackerEditButton->text() + " »");
    QPushButton* lock = w->rollEditButton;
    for (int mode = 0; mode < 3; ++mode)
    {
        for (auto* b : w->findChildren<QAbstractButton*>())
            if (b->text() == (mode == 0 ? "Roll" : mode == 1 ? "Steps" : "Track") && b->isCheckable() && b->width() <= 80)
                b->click();
        ft::wait (60);
        ft::check (lock->isVisible(), QString ("cadenas visible en mode %1").arg (mode));
        int edits = 0;
        for (auto* b : w->rollDock->findChildren<QPushButton*>())
            if (b->isVisible() && b->text() == "Edit")
                ++edits;
        ft::check (edits == 1, QString ("un seul bouton Edit dans le Piano Roll (mode %1 : %2)").arg (mode).arg (edits));
    }
    const bool kb = w->trackerEditButton->isChecked();
    lock->setChecked (false);
    ft::wait (40);
    ft::check (w->pianoRoll->isLocked() && w->stepView->isLocked() && ! w->rollTracker->editMode(), "ferme : les 3 affichages verrouilles");
    ft::check (w->trackerEditButton->isChecked() == kb && w->tracker->editMode() == kb, "KB Edit de l'onglet Tracker inchange");
    w->grab (lock->geometry().adjusted (-2, -2, 2, 2).translated (lock->parentWidget()->mapTo (w.get(), QPoint (0, 0)))).save ("lot4_lock_closed.png");
    lock->setChecked (true);
    ft::wait (40);
    ft::check (! w->pianoRoll->isLocked() && ! w->stepView->isLocked() && w->rollTracker->editMode(), "ouvert : les 3 affichages modifiables");
    w->grab (lock->geometry().adjusted (-2, -2, 2, 2).translated (lock->parentWidget()->mapTo (w.get(), QPoint (0, 0)))).save ("lot4_lock_open.png");

    // ------------------------------------------------------------ Roll ferme
    ft::section ("Roll, cadenas ferme : ni ajout, ni deplacement, ni effacement");
    for (auto* b : w->findChildren<QAbstractButton*>())
        if (b->text() == "Roll" && b->isCheckable() && b->width() <= 80)
            b->click();
    ft::wait (80);
    PianoRollView* roll = w->pianoRoll;
    w->sequencer.setCell (w->state.group, 0, t, { 60, 100, 1, 0 });
    roll->centerOn (60);
    roll->setScrollX (0);
    ft::wait (40);
    lock->setChecked (false);
    const QPointF onNote = roll->noteBox (0, w->sequencer.pattern (w->state.group).rows[0][(size_t) t], 60).center();
    const QPointF empty = onNote + QPointF (roll->colWidth() * 4, 0);
    mouse (roll, QEvent::MouseButtonPress, empty, Qt::LeftButton, Qt::LeftButton);
    mouse (roll, QEvent::MouseButtonRelease, empty, Qt::LeftButton, Qt::NoButton);
    ft::check (notesOf (*w, t) == 1, QString ("clic dans le vide : pas de note (%1)").arg (notesOf (*w, t)));
    mouse (roll, QEvent::MouseButtonPress, onNote, Qt::LeftButton, Qt::LeftButton);
    mouse (roll, QEvent::MouseMove, onNote + QPointF (roll->colWidth() * 3, 0), Qt::NoButton, Qt::LeftButton);
    mouse (roll, QEvent::MouseButtonRelease, onNote + QPointF (roll->colWidth() * 3, 0), Qt::LeftButton, Qt::NoButton);
    ft::check (cellAt (*w, 0) && notesOf (*w, t) == 1, "glisser la note : elle ne bouge pas");
    ft::check (roll->selection().size() == 1, "mais elle est choisie");
    QMouseEvent dbl (QEvent::MouseButtonDblClick, onNote, roll->mapToGlobal (onNote), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (roll, &dbl);
    ft::check (cellAt (*w, 0), "double-clic : elle reste");
    w->lastArea = MainWindow::Area::Pattern;
    w->lastNoteViewRoll = true;
    w->copySelection (true);
    ft::check (cellAt (*w, 0), "Cut refuse");
    w->copySelection (false);
    ft::check (! w->rollClipboard.empty(), "Copy marche");
    w->transposeRoll (1);
    ft::check (w->sequencer.pattern (w->state.group).rows[0][(size_t) t].note == 60, "SEMI + refuse");
    w->quantize (1.0);
    w->pasteRollNotes();
    ft::check (notesOf (*w, t) == 1, "Paste refuse");
    if (QPushButton* clear = ft::findButton (*w->rollDock, "Clear"))
        clear->click();
    ft::check (cellAt (*w, 0), "Clear refuse");

    ft::section ("Roll, cadenas ouvert : clic = note (comme avant)");
    lock->setChecked (true);
    mouse (roll, QEvent::MouseButtonPress, empty, Qt::LeftButton, Qt::LeftButton);
    mouse (roll, QEvent::MouseButtonRelease, empty, Qt::LeftButton, Qt::NoButton);
    ft::wait (200);
    ft::check (notesOf (*w, t) == 2, QString ("clic dans le vide : une note (%1)").arg (notesOf (*w, t)));
    w->undo (false);
    ft::wait (40);

    // ------------------------------------------------------------ Track ferme
    ft::section ("Track, cadenas ferme : les touches ne tapent rien");
    for (auto* b : w->findChildren<QAbstractButton*>())
        if (b->text() == "Track" && b->isCheckable() && b->width() <= 80)
            b->click();
    ft::wait (80);
    lock->setChecked (false);
    w->trackerEditButton->setChecked (true);          // KB Edit allume ne change rien au Piano Roll
    w->rollDock->raise();
    ft::wait (60);
    ft::check (w->activeTracker() == w->rollTracker, "le Track du Piano Roll recoit les touches");
    w->patternView->setCurrentCell (8, t);
    QKeyEvent q (QEvent::KeyPress, Qt::Key_Q, Qt::NoModifier, "q");
    w->trackerKey (&q);
    ft::check (! cellAt (*w, 8), "touche Q : pas de note en ligne 9");
    QKeyEvent del (QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    w->patternView->setCurrentCell (0, t);
    w->trackerKey (&del);
    ft::check (cellAt (*w, 0), "Suppr refuse");
    lock->setChecked (true);
    w->patternView->setCurrentCell (8, t);
    w->trackerKey (&q);
    ft::check (cellAt (*w, 8), "cadenas ouvert : la touche Q ecrit");
    w->sequencer.setCell (w->state.group, 8, t, {});

    // ------------------------------------------------------------ STEP
    ft::section ("Maschine : STEP, cadenas ouvert : pad 13 = pas 1, pad 1 = pas 13");
    w->sequencer.setCell (w->state.group, 0, t, {});
    w->lengthBox->setValue (32);
    ft::wait (40);
    ft::press (*w, "step");
    ft::check (w->stepMode, "STEP allume");
    fake.clear();
    ft::pad (*w, 13, true, 90, 60);
    ft::pad (*w, 13, false);
    ft::check (cellAt (*w, 0), "pad 13 : pas 1 pose");
    ft::check (w->sequencer.pattern (w->state.group).rows[0][(size_t) t].velocity == 90, "velocite du pad (90)");
    ft::check (w->sequencer.pattern (w->state.group).rows[0][(size_t) t].note == session::defaultNote (w->state.sound), "note du son (Pad mode)");
    ft::check (fake.count ("/fuzzy/proto/hit") > 0 || fake.count ("/fuzzy/proto/note") > 0 || ! fake.messages.empty(), "on l'entend");
    ft::pad (*w, 1, true, 100, 60);
    ft::pad (*w, 1, false);
    ft::check (cellAt (*w, 12), "pad 1 : pas 13 pose");
    ft::check (padLight (*w, 13) != 0 && padLight (*w, 1) != 0 && padLight (*w, 14) == 0, "lumieres : pads 13 et 1 allumes, 14 eteint");
    ft::screens (*w).save ("lot4_step_page1.png");
    ft::pad (*w, 13, true, 90, 60);
    ft::pad (*w, 13, false);
    ft::check (! cellAt (*w, 0), "pad 13 encore : pas 1 enleve");
    w->undo (false);
    ft::wait (40);
    ft::check (cellAt (*w, 0), "Undo : le pas revient");

    ft::section ("STEP : > = page 2 ; pad 13 = pas 17");
    ft::press (*w, "nav_next");
    ft::check (w->stepPage() == 1, "page 2");
    ft::pad (*w, 13, true, 100, 60);
    ft::pad (*w, 13, false);
    ft::check (cellAt (*w, 16), "pas 17 pose");
    ft::screens (*w).save ("lot4_step_page2.png");
    ft::press (*w, "nav_prev");
    ft::check (w->stepPage() == 0, "< : page 1");

    ft::section ("STEP, cadenas ferme : un pad s'ecoute, rien ne change");
    lock->setChecked (false);
    ft::wait (40);
    const int before = notesOf (*w, t);
    fake.clear();
    ft::pad (*w, 2, true, 100, 60);
    ft::pad (*w, 2, false, 100, 200);
    ft::check (notesOf (*w, t) == before && ! cellAt (*w, 13), "pad 2 : pas de pas 14");
    ft::check (! fake.messages.empty(), "le son est joue (ecoute)");
    ft::screens (*w).save ("lot4_step_locked.png");
    lock->setChecked (true);

    ft::section ("STEP : SELECT + pad, Shift + pad 5-16 = choisir le son ; Shift + pad 1 = Undo");
    ft::button (*w, "select", true);
    ft::pad (*w, 5, true, 100, 60);
    ft::pad (*w, 5, false);
    ft::button (*w, "select", false);
    ft::check (w->state.sound == 5, QString ("SELECT + pad 5 : son 5 (%1)").arg (w->state.sound.load()));
    ft::shift (*w, true);
    ft::pad (*w, 7, true, 100, 60);
    ft::pad (*w, 7, false);
    ft::shift (*w, false);
    ft::check (w->state.sound == 7, "Shift + pad 7 : son 7");
    ft::check (notesOf (*w, 4) == 0 && notesOf (*w, 6) == 0, "aucun pas pose en choisissant");
    w->selectSound (3);

    ft::section ("STEP : KEYBOARD quitte STEP ; STEP 2e appui aussi");
    ft::press (*w, "step");
    ft::check (! w->stepMode, "2e appui : STEP eteint");
    ft::press (*w, "step");
    ft::press (*w, "keyboard");
    ft::check (! w->stepMode, "KEYBOARD : STEP eteint");
    if (w->padKeyboard)
        ft::press (*w, "pad_mode");

    ft::section ("Reglage garde");
    lock->setChecked (false);
    ft::check (! QSettings().value ("roll/edit", true).toBool(), "roll/edit = faux");
    lock->setChecked (true);
    w->grab().save ("lot4_window.png");
})
