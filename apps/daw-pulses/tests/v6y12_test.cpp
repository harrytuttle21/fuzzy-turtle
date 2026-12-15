// V6y12 (15/12) : deplacer un pattern a la souris (barre des patterns et Pattern select) : les scenes
// suivent, case pleine = echange, un seul Ctrl / Cmd + Z, rien ne change dans ce qui joue.
#include "harness.h"

namespace {
QMimeData* mime (int g, int i)
{
    auto* m = new QMimeData;
    m->setData ("application/x-fuzzy-pattern-move", QByteArray::number (g) + "," + QByteArray::number (i));
    return m;
}
void enter (QWidget* w, const QMimeData* m)
{
    QDragEnterEvent e (QPoint (5, 5), Qt::MoveAction, m, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (w, &e);
}
void leave (QWidget* w)
{
    QDragLeaveEvent e;
    QApplication::sendEvent (w, &e);
}
void drop (QWidget* w, const QMimeData* m)
{
    enter (w, m);                                    // comme Qt : le depot va a la derniere case survolee
    QDropEvent e (QPointF (5, 5), Qt::MoveAction, m, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (w, &e);
    ft::wait (40);
}
} // namespace

FT_TEST_MAIN ("v6y12_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto* bar = w->patternBar;
    const auto make = [&] (int g, int i, int note, const char* name, int length = 16)
    {
        seq::Pattern p;
        p.length = length;
        p.rows[0][0].note = note;
        sq.setPatternAt (g, i, p);
        sq.setPatternName (g, i, name);
    };
    const auto note = [&] (int g, int i) { return sq.hasPattern (g, i) ? sq.patternAt (g, i).rows[0][0].note : -9; };
    make (0, 0, 40, "INTRO");
    make (0, 1, 41, "VERSE");
    make (0, 2, 42, "");
    make (1, 1, 51, "B2");
    const auto scene = [&] (int i, int a, int b, bool locked)
    {
        seq::Scene s;
        s.used = true;
        s.locked = locked;
        s.pattern[0] = a;
        s.pattern[1] = b;
        sq.setScene (i, s);
    };
    scene (0, 0, 1, false);
    scene (1, 1, 1, true);                           // verrouillee
    scene (2, seq::kOff, seq::kFree, false);
    sq.selectPattern (0, 0, false);
    const auto sc = [&] (int i) { return sq.scene (i).pattern[0]; };
    QList<QPushButton*> cells;                       // Pattern select
    for (int k = 0; k < 16; ++k)
        for (auto* b : w->findChildren<QPushButton*>())
            if (b->property ("patternSlot").isValid() && b->property ("patternSlot").toInt() == k)
                cells << b;
    ft::check (cells.size() == 16, "16 cases dans Pattern select");

    ft::section ("1. Vers une case vide");
    std::unique_ptr<QMimeData> m (mime (0, 0));
    enter (cells[6], m.get());
    cells[6]->window()->grab().save ("v6y12_drag.png");
    ft::check (cells[6]->styleSheet().contains ("dashed #ffffff"), "la case visee a un cadre pointille");
    leave (cells[6]);
    ft::check (! cells[6]->styleSheet().contains ("dashed #ffffff"), "quittee : cadre retire");
    ft::check (note (0, 0) == 40, "rien n'a bouge");
    drop (cells[6], m.get());
    ft::check (! sq.hasPattern (0, 0) && note (0, 6) == 40 && sq.patternName (0, 6) == "INTRO", "pattern 1 > 7, avec son nom");
    ft::check (sq.currentPattern (0) == 6, "il reste le pattern choisi");
    ft::check (sc (0) == 6 && sc (1) == 1 && sc (2) == seq::kOff, "la scene 1 suit, les autres ne changent pas");
    ft::check (sq.scene (0).pattern[1] == 1 && note (1, 1) == 51, "le groupe B ne change pas");
    ft::check (w->patternSelTarget == 6 && cells[6]->text() == "INTRO" && cells[0]->text() == "1", "affichage a jour");
    w->undo (false);
    ft::check (note (0, 0) == 40 && ! sq.hasPattern (0, 6) && sc (0) == 0 && sq.currentPattern (0) == 0, "un seul Ctrl / Cmd + Z remet tout");
    w->undo (true);
    ft::check (note (0, 6) == 40 && sc (0) == 6, "Redo");
    w->undo (false);

    ft::section ("2. Vers une case pleine : echange (barre du haut)");
    w->patternBar->clipScene = sq.scene (0);
    w->patternBar->clipSceneFull = true;
    drop (bar->patButtons[1], m.get());
    ft::check (note (0, 0) == 41 && note (0, 1) == 40 && sq.patternName (0, 0) == "VERSE" && sq.patternName (0, 1) == "INTRO", "patterns 1 et 2 echanges");
    ft::check (sc (0) == 1 && sc (1) == 0 && sq.scene (1).locked, "les scenes suivent, la verrouillee aussi (elle joue la meme chose)");
    ft::check (w->patternBar->clipScene.pattern[0] == 1, "une scene copiee suit");
    w->undo (false);
    ft::check (note (0, 0) == 40 && note (0, 1) == 41 && sc (0) == 0 && sc (1) == 1, "annule");

    ft::section ("3. Refus");
    std::unique_ptr<QMimeData> other (mime (1, 1));  // un pattern du groupe B, le groupe A affiche
    std::unique_ptr<QMimeData> empty (mime (0, 9));
    drop (cells[3], other.get());
    bar->movePattern (0, 9, 3);                      // meme refus sans la souris
    bar->movePattern (0, 0, 64);
    drop (cells[3], empty.get());
    drop (cells[0], m.get());
    ft::check (! sq.hasPattern (0, 3) && note (1, 1) == 51 && note (0, 0) == 40, "autre groupe, case vide, meme case : rien");

    ft::section ("4. Autre banque");
    QPushButton* next = nullptr;
    for (auto* b : w->findChildren<QPushButton*>())
        if (b->property ("moveBank").toInt() == 1 && b != bar->patBankButton)
            next = b;
    ft::check (next != nullptr, "fleche de banque");
    enter (next, m.get());
    ft::wait (750);
    leave (next);
    ft::wait (750);
    ft::check (bar->patternBank == 1, QString ("rester sur la fleche : banque 2 (%1)").arg (bar->patternBank + 1));
    drop (cells[4], m.get());
    ft::check (note (0, 20) == 40 && sc (0) == 20, "pattern 1 > 21");
    w->undo (false);
    bar->patternBank = 0;
    bar->refresh (true);

    ft::section ("5. En lecture");
    sq.setGroupOff (0, false);
    w->transport->play();
    ft::wait (200);
    sq.selectPattern (0, 1, true);                   // pattern 2 en attente
    ft::check (sq.queuedPattern (0) == 1, "pattern 2 en attente");
    bar->movePattern (0, 1, 9);
    bar->movePattern (0, 0, 8);
    ft::check (w->transport->playing() && sq.currentPattern (0) == 8 && sq.queuedPattern (0) == 9, "celui qui joue et celui en attente suivent");
    fake.clear();
    ft::wait (2600);
    bool verse = false;
    for (const auto& h : fake.hits (1))
        verse |= h.arg (2) == 41;
    ft::check (verse && sq.currentPattern (0) == 9, "le pattern en attente part a l'heure");
    w->transport->stop();

    ft::section ("6. Clic simple inchange");
    const QPoint c = cells[8]->rect().center();
    QMouseEvent down (QEvent::MouseButtonPress, c, cells[8]->mapToGlobal (c), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (cells[8], &down);
    QMouseEvent move (QEvent::MouseMove, c + QPoint (3, 0), cells[8]->mapToGlobal (c), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (cells[8], &move);
    QMouseEvent up (QEvent::MouseButtonRelease, c, cells[8]->mapToGlobal (c), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (cells[8], &up);
    ft::wait (50);
    ft::check (sq.currentPattern (0) == 8 && note (0, 8) == 40, "un clic (petit tremblement) choisit, ne deplace pas");
})
