// L1 (25/12) : Pattern select et Pads en liste (5a), tous les patterns du groupe (1a), FOLLOW ; et la case allumee de Pattern select
// qui suit la lecture dans la meme page (avant : seulement quand la page changeait).
#include "harness.h"
#include "pad_grid.h"
#include "pattern_bar.h"
#include "pattern_list.h"

#include <QMimeData>

namespace
{
void mouse (QWidget* v, QEvent::Type type, const QPointF& p, Qt::MouseButton b = Qt::LeftButton, Qt::KeyboardModifiers m = {})
{
    QMouseEvent e (type, p, v->mapToGlobal (p), b, type == QEvent::MouseButtonRelease ? Qt::NoButton : b, m);
    QApplication::sendEvent (v, &e);
}
}

FT_TEST_MAIN ("l1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto& st = w->state;
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
    const QList<int> made { 0, 3, 5, 18, 40, 63 };
    for (int i : made)
        sq.setPatternAt (0, i, p);
    for (int i = 20; i < 38; ++i)
        sq.setPatternAt (0, i, p);
    p.length = 24;
    p.meter = seq::meterNamed ("6/8");
    sq.setPatternAt (0, 18, p);
    sq.setPatternName (0, 3, "REFRAIN LONG 123");
    w->bpmBox->setValue (300);
    w->metroButton->setChecked (false);
    w->setViewFollow (true);
    w->resize (1470, 900);
    w->patternSelDock->show();
    w->padsDock->show();
    sq.selectPattern (0, 0, false);
    ft::wait (200);

    ft::section ("1. Les cases suivent la lecture dans la meme page");
    QList<QPushButton*> cells;
    for (auto* b : w->patternSelPanel->findChildren<QPushButton*>())
        if (b->property ("patternSlot").isValid())
            cells << b;
    const auto lit = [&]
    {
        QStringList s;
        for (auto* b : cells)
            if (b->styleSheet().contains ("2px solid #ffffff"))
                s << QString::number (w->patternBar->patternBank * 16 + b->property ("patternSlot").toInt());
        return s.join (" ");
    };
    w->transport->play();
    ft::wait (300);
    ft::check (lit() == "0", "depart : " + lit());
    sq.selectPattern (0, 3, true);
    ft::wait (1200);
    ft::check (sq.currentPattern (0) == 3 && lit() == "3", "pattern 4 : sa case s'allume : " + lit());
    w->transport->stop();

    ft::section ("2. Pattern select en liste");
    auto* list = w->patternList;
    ft::check (! list->isVisible() && ! w->patternListToggle->isChecked(), "au depart : les cases, comme avant");
    ft::check (w->patternListToggle->isVisible() && w->padsListToggle->isVisible(), "un bouton dans chaque barre de titre");
    for (auto* t : { w->patternListToggle, w->padsListToggle })
        for (auto* b : t->parentWidget()->findChildren<QAbstractButton*>())
            if (b != t && b->parentWidget() == t->parentWidget() && b->isVisible())
                ft::check (! b->geometry().intersects (t->geometry()), "le bouton ne cache pas " + b->objectName());
    const int minBefore = w->minimumSizeHint().width();
    w->patternListToggle->click();
    ft::wait (100);
    ft::check (list->isVisible() && ! cells[0]->isVisible(), "clic : la liste");
    int shown = 0;
    for (int i = 0; i < 64; ++i)
        shown += ! list->row (i)->isHidden();
    ft::check (shown == made.size() + 18 && list->newRow()->isVisibleTo (list) && list->newIndex() == 1, QString ("tous les patterns du groupe (%1), et « + New pattern » (numero %2)").arg (shown).arg (list->newIndex() + 1));
    ft::check (list->row (3)->shown().name == "REFRAIN LONG 123" && list->row (3)->shown().number == "04" && list->row (3)->shown().info == "16", "nom entier, numero, longueur");
    ft::check (list->row (18)->shown().info == "6/8  24", "signature si ce n'est pas du 4/4 : " + list->row (18)->shown().info);
    ft::check (list->row (3)->shown().current && ! list->row (0)->shown().current, "celui qui est choisi");
    ft::check (w->minimumSizeHint().width() <= minBefore, "la fenetre peut rester aussi etroite");
    list->row (5)->click();
    ft::wait (50);
    ft::check (sq.currentPattern (0) == 5 && list->row (5)->shown().current, "clic : ce pattern");
    list->newRow()->click();
    ft::wait (50);
    ft::check (sq.hasPattern (0, 1) && sq.currentPattern (0) == 1 && ! list->row (1)->isHidden() && list->newIndex() == 2, "« + New pattern » : pattern 2 cree et choisi");
    PatternBar::namesOnly = true;
    w->groupColRefresh();
    ft::check (list->row (3)->shown().number.isEmpty() && list->row (5)->shown().number == "06", "Names Only : le nom seul, sauf sans nom");
    PatternBar::namesOnly = false;
    w->groupColRefresh();

    ft::section ("3. FOLLOW : la liste va au pattern qui joue");
    const auto inView = [&] (int i) { const QRect r (list->row (i)->mapTo (list->viewport(), QPoint()), list->row (i)->size()); return list->viewport()->rect().contains (r); };
    sq.selectPattern (0, 0, false);
    w->transport->play();
    ft::wait (300);
    ft::check (inView (0) && ! inView (63), "depart : en haut");
    sq.selectPattern (0, 63, true);
    ft::wait (100);
    ft::check (list->row (63)->shown().queued, "en attente : cadre orange");
    ft::wait (1100);
    ft::check (sq.currentPattern (0) == 63 && inView (63) && list->row (63)->shown().current, "pattern 64 : la liste a defile");
    list->verticalScrollBar()->setValue (0);
    ft::wait (500);
    ft::check (! inView (63), "molette : elle reste ou on la met");
    sq.selectPattern (0, 40, true);
    ft::wait (1200);
    ft::check (inView (40), "jusqu'au prochain changement");
    w->setViewFollow (false);
    list->verticalScrollBar()->setValue (0);
    sq.selectPattern (0, 63, true);
    ft::wait (1200);
    ft::check (sq.currentPattern (0) == 63 && ! inView (63) && list->row (63)->shown().current, "FOLLOW eteint : elle ne defile pas, la ligne allumee est juste");
    w->setViewFollow (true);
    w->transport->stop();
    ft::wait (60);

    ft::section ("4. Gestes : glisser, raccourcis, menu");
    const auto drop = [&] (int from, PatternRow* to)
    {
        QMimeData m;
        m.setData ("application/x-fuzzy-pattern-move", QByteArray::number (0) + "," + QByteArray::number (from));
        QDragEnterEvent in (QPoint (5, 5), Qt::MoveAction, &m, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (to, &in);
        const bool frame = to->property ("dropHere").toBool();
        QDropEvent d (QPointF (5, 5), Qt::MoveAction, &m, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (to, &d);
        ft::wait (60);
        return frame && ! to->property ("dropHere").toBool();
    };
    ft::check (drop (3, list->row (40)) && sq.patternName (0, 40) == "REFRAIN LONG 123" && sq.hasPattern (0, 3), "glisse sur un autre : echange, quelle que soit la page");
    const int fresh = list->newIndex();
    ft::check (drop (40, list->newRow()) && sq.patternName (0, fresh) == "REFRAIN LONG 123" && ! sq.hasPattern (0, 40), "glisse sur « + New pattern » : deplace au premier numero libre");
    ft::check (w->patternBar->patternBank == w->patternBar->patternBank && list->row (40)->isHidden(), "sa ligne d'avant part");
    mouse (list->row (18), QEvent::MouseButtonPress, QPointF (4, 4), Qt::RightButton);
    ft::check (w->lastArea == MainWindow::Area::PatternSelect && w->patternSelTarget == 18, "Cmd+C / V et Suppr visent la ligne cliquee");
    w->patternBar->erasePattern (0, 18, true, false);
    ft::wait (60);
    ft::check (list->row (18)->isHidden(), "efface : la ligne part");
    w->undo (false);
    ft::wait (60);
    ft::check (! list->row (18)->isHidden(), "Undo : elle revient");
    w->selectGroup (1);
    ft::wait (100);
    shown = 0;
    for (int i = 0; i < 64; ++i)
        shown += ! list->row (i)->isHidden();
    ft::check (shown == (int) [&] { int n = 0; for (int i = 0; i < 64; ++i) n += sq.hasPattern (1, i); return n; }(), QString ("autre groupe : ses patterns (%1)").arg (shown));
    w->selectGroup (0);
    ft::wait (100);

    ft::section ("5. Pads en liste");
    auto* pads = w->pads;
    st.soundLabel[4] = "BASSE FM TRES LONGUE";
    st.soundMute[1] = true;
    w->refreshAll();
    w->refreshMuteSolo();
    w->padsListToggle->click();
    ft::wait (100);
    ft::check (pads->listMode() && pads->padAt (pads->padRect (1).center()) == 1 && pads->padAt (pads->padRect (16).center()) == 16, "16 lignes, chacune sa zone");
    ft::check (pads->padRect (1).top() < pads->padRect (2).top() && pads->padRect (16).bottom() <= pads->height() && pads->padRect (16).right() <= pads->width(), QString ("1 en haut ; tout tient (%1 colonne(s), lignes de %2 px)").arg (pads->listColumns()).arg (pads->padRect (1).height()));
    int hitPad = 0;
    int hitVel = 0;
    QObject::connect (pads, &PadGrid::pressed, pads, [&] (int a, int v) { hitPad = a; hitVel = v; });
    st.velocity = 87;
    mouse (pads, QEvent::MouseButtonPress, pads->padRect (5).center());
    mouse (pads, QEvent::MouseButtonRelease, pads->padRect (5).center());
    ft::wait (60);
    ft::check (hitPad == 5 && hitVel == 87 && st.sound == 5, QString ("clic : le son joue et est choisi, a la velocite de l'onglet Keyboard (%1)").arg (hitVel));
    mouse (pads, QEvent::MouseButtonPress, pads->padRect (8).center(), Qt::LeftButton, Qt::ShiftModifier);
    ft::check (pads->selection() == QList<int> ({ 5, 6, 7, 8 }), "Shift + clic : les lignes entre les deux");
    pads->clearSelection();
    pads->setKeyCursor (3);
    pads->moveKeyCursor (0, -1);
    ft::check (pads->keyCursor() == 4, "fleche bas : la ligne du dessous");
    pads->setKeyCursor (0);
    w->grab().save ("l1_m2.png");
    w->padsDock->widget()->grab().save ("l1_pads.png");
    w->patternSelDock->widget()->grab().save ("l1_patterns.png");
    pads->resize (300, 400);
    ft::check (pads->listColumns() == 1, "panneau haut : une seule colonne");
    w->setPadKeyboard (true);
    ft::wait (60);
    w->setPadKeyboard (false);
    w->padsListToggle->click();
    ft::check (! pads->listMode() && pads->padRect (1).top() > pads->padRect (16).top(), "clic : les pads, 1 en bas a gauche");

    ft::section ("6. Le choix est garde ; vue detachee");
    ft::check (QSettings().value ("patternSelect/list").toBool() && ! QSettings().value ("pads/list").toBool(), "enregistre");
    w->patternSelDock->setFloating (true);
    ft::wait (500);
    ft::check (w->patternListToggle->isVisible() && list->isVisible(), "detache : le bouton est toujours la");
    w->patternSelDock->setFloating (false);
    ft::wait (400);
    w.reset();
    w = ft::makeWindow (false);
    ft::wait (200);
    ft::check (w->patternListToggle->isChecked() && w->patternList->isVisible() && ! w->pads->listMode(), "relance : Pattern select en liste, Pads en cases");
})
