// V6y10 (15/12) : onglet « Multi Audio » ; pads au clavier (fleches, Entree, Shift + Entree) et
// Ctrl / Cmd + A sur les pads, seulement apres un clic sur un pad.
#include "harness.h"

namespace {
void click (QWidget* w, const QPoint& p, Qt::KeyboardModifiers m = Qt::NoModifier)
{
    const QPointF g = w->mapToGlobal (p);
    QMouseEvent down (QEvent::MouseButtonPress, p, g, Qt::LeftButton, Qt::LeftButton, m);
    QApplication::sendEvent (w, &down);
    QMouseEvent up (QEvent::MouseButtonRelease, p, g, Qt::LeftButton, Qt::NoButton, m);
    QApplication::sendEvent (w, &up);
    ft::wait (30);
}
void key (QWidget* w, int k, Qt::KeyboardModifiers m = Qt::NoModifier, bool repeat = false)
{
    QKeyEvent down (QEvent::KeyPress, k, m, {}, repeat);
    QApplication::sendEvent (w, &down);
    QKeyEvent up (QEvent::KeyRelease, k, m, {}, repeat);
    QApplication::sendEvent (w, &up);
    ft::wait (10);
}
} // namespace

FT_TEST_MAIN ("v6y10_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto* tabs = ft::topTabs (*w);
    auto* grid = w->pads;
    auto* pat = w->patternView;
    const auto tab = [&] (const QString& name)       // TP1 : Patterns et Tracker : le meme onglet, deux vues
    {
        if (name == "Patterns" || name == "Tracker")
            w->showLeftTab (name == "Tracker" ? 5 : 1);
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText (i) == name)
                tabs->setCurrentIndex (i);
        ft::wait (200);
    };
    const auto clickPad = [&] (int p, Qt::KeyboardModifiers m = Qt::NoModifier) { click (grid, grid->padRect (p).center().toPoint(), m); };
    QAction* selAll = nullptr;
    for (QAction* a : w->findChildren<QAction*>())
        if (a->text() == "Select All")
            selAll = a;

    ft::section ("1. Nom de l'onglet");
    QStringList names;
    for (int i = 0; i < tabs->count(); ++i)
        names << tabs->tabText (i);
    ft::check (names.contains ("Multi Audio") && ! names.contains ("Multi"), names.join (" | "));
    tab ("Multi Audio");
    ft::check (w->multiShown(), "l'onglet s'affiche");
    w->grab().save ("v6y10_multi.png");
    w->state.multiSolo = true;
    ft::screens (*w).save ("v6y10_multi_maschine.png");
    w->state.multiSolo = false;

    ft::section ("2. Sans clic sur un pad : rien ne change");
    tab ("Patterns");
    click (pat, QPoint (pat->width() / 2, pat->height() / 2));
    pat->setCurrentCell (4, 3);
    key (w.get(), Qt::Key_Down);
    key (w.get(), Qt::Key_Right);
    ft::check (pat->selectedRow() == 5 && pat->selectedTrack() == 4, "les fleches deplacent la case du pattern");
    ft::check (grid->keyCursor() == 0, "pas de cadre pointille");

    ft::section ("3. Fleches apres un clic sur un pad");
    clickPad (6);
    ft::check (w->state.sound == 6 && grid->keyCursor() == 0, "clic : son 6, pas encore de cadre pointille");
    const int row = pat->selectedRow();
    const int track = pat->selectedTrack();
    fake.clear();
    key (w.get(), Qt::Key_Up);
    ft::check (grid->keyCursor() == 10, QString ("haut : pad 10 (%1)").arg (grid->keyCursor()));
    key (w.get(), Qt::Key_Right);
    ft::check (grid->keyCursor() == 11, "droite : pad 11");
    ft::check (w->state.sound == 6 && fake.hits().empty(), "le son choisi reste 6, rien n'est joue");
    ft::check (pat->selectedRow() == row && pat->selectedTrack() == track, "la case du pattern ne bouge pas");
    grid->toggleChosen (2);
    grid->grab().save ("v6y10_pads.png");
    grid->toggleChosen (2);
    key (w.get(), Qt::Key_Right);
    key (w.get(), Qt::Key_Right, Qt::NoModifier, true);
    ft::check (grid->keyCursor() == 12, "bord droit : reste sur le pad 12 (touche tenue aussi)");
    for (int i = 0; i < 5; ++i)
        key (w.get(), Qt::Key_Down);
    ft::check (grid->keyCursor() == 4, "bord bas : pad 4");

    ft::section ("4. Entree et Shift + Entree");
    fake.clear();
    key (w.get(), Qt::Key_Return);
    ft::check (w->state.sound == 4 && w->lastPad == 4 && fake.hits().empty(), "Entree : son 4 choisi, sans le jouer");
    bool noNote = true;
    for (const auto& r : w->sequencer.pattern (0).rows)
        for (const auto& c : r)
            noNote &= c.empty();
    ft::check (noNote, "Entree ne pose pas de note dans le pattern");
    key (w.get(), Qt::Key_Return, Qt::ShiftModifier);
    key (w.get(), Qt::Key_Left, Qt::ShiftModifier);
    key (w.get(), Qt::Key_Enter, Qt::ShiftModifier | Qt::KeypadModifier);
    ft::check (grid->selection() == QList<int> ({ 3, 4 }), "Shift + Entree : pads 3 et 4 en orange");
    ft::check (w->state.sound == 4, "le son choisi ne change pas");
    key (w.get(), Qt::Key_Return, Qt::ShiftModifier);
    ft::check (grid->selection() == QList<int> ({ 4 }), "encore Shift + Entree : pad 3 retire");
    key (w.get(), Qt::Key_Return);
    ft::check (grid->selection().isEmpty() && w->state.sound == 3, "Entree : son 3, selection finie");

    ft::section ("5. Ctrl / Cmd + A");
    selAll->trigger();
    ft::check (grid->selection().size() == 16, "apres un clic sur un pad : les 16 pads");
    seq::Cell c;
    c.note = 60;
    w->sequencer.setCell (0, 1, 1, c);
    w->sequencer.setCell (0, 3, 2, c);
    clickPad (1);
    ft::check (grid->selection().isEmpty(), "clic simple : selection finie");
    click (pat, QPoint (pat->width() / 2, pat->height() / 2));
    selAll->trigger();
    ft::check (grid->selection().isEmpty() && pat->selection().size() == 2, "apres un clic dans Patterns : les notes");
    clickPad (1);
    click (tabs, tabs->tabRect (0).center());
    ft::check (! w->padKeysOn(), "clic sur un onglet : les fleches quittent les pads");

    ft::section ("6. KEYBOARD : les pads sont des notes");
    clickPad (2);
    w->setPadKeyboard (true);
    ft::check (! w->padKeysOn(), "pas de fleches sur les pads");
    w->setPadKeyboard (false);
    ft::check (w->padKeysOn(), "retour en Pad mode : fleches sur les pads");

    ft::section ("7. Bouton PANIC");
    ft::check (w->panicButton && w->panicButton->isVisible()
               && w->panicButton->mapTo (w.get(), QPoint (w->panicButton->width(), 0)).x() <= w->statsLabel->mapTo (w.get(), QPoint()).x(),
               "visible, a gauche du CPU");
    w->grab (QRect (0, 0, 1625, 120)).save ("v6y10_panic.png");
    w->transport->play();
    ft::wait (300);
    w->state.spLatched[3] = true;
    w->padRepeat[0] = true;
    fake.clear();
    w->panicButton->click();
    ft::wait (100);
    ft::check (fake.count ("/fuzzy/proto/panic") >= 1, "le moteur recoit panic");
    ft::check (! w->transport->playing(), "la lecture s'arrete");
    ft::check (fake.count ("/fuzzy/proto/clip/stop") >= 1, "Multi Audio s'arrete");
    ft::check (! w->state.anySpLatched() && ! w->padRepeat[0], "boucles SP et Repeat arretes");
    fake.clear();
    ft::wait (600);
    ft::check (fake.hits().empty(), "plus aucune note ensuite");
    w->transport->play();
    ft::wait (200);
    fake.clear();
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::check (fake.count ("/fuzzy/proto/panic") == 1 && w->transport->playing(), "Shift + MUTE : inchange (la lecture continue)");
    w->transport->stop();
})
