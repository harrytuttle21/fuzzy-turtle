// L2 (25/12) : palette des Scenes (Advanced View) en liste (choix 1a : tous les patterns du groupe et « + New pattern » ; 2a : un bouton
// a elle). Memes gestes que les cases ; le tableau des scenes ne bouge pas ; la case ou ligne allumee suit la lecture.
#include "harness.h"
#define private public
#define protected public
#include "palette_view.h"
#include "scene_view.h"
#undef private
#undef protected
#include "pattern_list.h"

#include <QScrollBar>

namespace
{
void mouse (QWidget* v, QEvent::Type type, const QPointF& p, Qt::MouseButton b = Qt::LeftButton)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), b, type == QEvent::MouseButtonRelease ? Qt::NoButton : b, {});
    QApplication::sendEvent (v, &e);
}
void click (QWidget* v, const QPointF& p)
{
    mouse (v, QEvent::MouseButtonPress, p);
    mouse (v, QEvent::MouseButtonRelease, p);
    ft::wait (60);
}
bool sameInk (const QImage& im, const QRectF& r, const QColor& c)   // la couleur du fond de la ligne
{
    const QColor p = im.pixelColor ((int) r.right() - 12, (int) r.top() + 4);
    return std::abs (p.red() - c.red()) + std::abs (p.green() - c.green()) + std::abs (p.blue() - c.blue()) < 12;
}
}

FT_TEST_MAIN ("l2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
    const QList<int> made { 0, 1, 2, 3, 4, 6, 8, 12, 17, 20, 33 };
    for (int i : made)
        sq.setPatternAt (0, i, p);
    sq.setPatternName (0, 20, "REFRAIN FINAL 16");
    seq::Scene s;
    s.used = true;
    s.pattern[0] = 0;
    sq.setScene (0, s);
    w->bpmBox->setValue (300);
    w->metroButton->setChecked (false);
    w->setViewFollow (true);
    w->resize (1470, 900);
    w->showLeftTab (6);
    sq.selectPattern (0, 0, false);
    w->patternsChanged();
    w->sceneAltBtn->setChecked (true);               // Advanced View, Palette
    for (auto* b : w->sceneDock->findChildren<QPushButton*>())
        if (b->text() == "Palette")
            b->setChecked (true);
    ft::wait (400);
    auto* pal = w->palette;
    auto* table = w->sceneView;

    ft::section ("1. Le bouton : cases ou liste");
    ft::check (pal->isVisible() && ! pal->isList(), "au depart : les cases, comme avant");
    const QRect tableAt = table->geometry();
    const QRect squares = pal->geometry();
    const int least = w->minimumSizeHint().width();
    ft::check (! pal->listButton().intersects (pal->bankLeft()) && ! pal->listButton().intersects (QRectF (pal->width() - 48, 0, 22, 28)), "le bouton ne cache pas les pages");
    pal->grab().save ("l2_squares.png");
    click (pal, pal->listButton().center());
    ft::wait (100);
    ft::check (pal->isList() && pal->patterns.size() == (size_t) made.size() && pal->freeIndex() == 5, QString ("clic : les %1 patterns du groupe, toutes pages, et « + New pattern » (numero %2)").arg (pal->patterns.size()).arg (pal->freeIndex() + 1));
    ft::check (table->geometry() == tableAt && pal->width() == squares.width() && pal->x() == squares.x(), "le tableau des scenes n'a pas bouge");
    ft::check (pal->height() >= squares.height(), QString ("la liste prend la hauteur : %1, avant %2").arg (pal->height()).arg (squares.height()));
    ft::check (w->minimumSizeHint().width() <= least, "la fenetre peut rester aussi etroite");
    ft::check (QSettings().value ("scenes/paletteList").toBool() && ! w->patternListToggle->isChecked(), "choix garde ; Pattern select garde le sien (2a)");
    const auto look = PatternRow::of (sq, 0, 20, Qt::red);
    ft::check (look.name == "REFRAIN FINAL 16" && look.number == "21" && look.info == "16", "nom entier, numero, longueur");
    pal->grab().save ("l2_list.png");
    w->sceneDock->grab().save ("l2_scenes.png");

    const auto rowOf = [&] (int pattern)             // sa ligne, montree
    {
        const int n = (int) (std::find (pal->patterns.begin(), pal->patterns.end(), pattern) - pal->patterns.begin());
        pal->bar->setValue (std::max (0, n * PaletteView::kRowH - pal->height() / 2));
        return pal->rowRect (n);
    };

    ft::section ("2. Clic : le jouer ; clic droit ; + New pattern");
    click (pal, rowOf (20).center());
    ft::check (sq.currentPattern (0) == 20 && w->transport->playing(), "clic : il joue (seul, comme avec les cases)");
    w->transport->stop();
    ft::wait (100);
    ft::check (sameInk (pal->grab().toImage(), rowOf (20), session::groupColor (0)), "sa ligne est allumee");
    int menuAt = -9;
    QObject::connect (pal, &PaletteView::squareMenu, pal, [&] (int i, const QPoint&) { menuAt = i; });
    QContextMenuEvent c (QContextMenuEvent::Mouse, rowOf (33).center().toPoint(), pal->mapToGlobal (QPoint (5, 5)));
    QApplication::sendEvent (pal, &c);
    ft::check (menuAt == 33, "clic droit : le menu de ce pattern (Lock allume : il le dit, comme avant)");
    click (pal, rowOf (-1).center());                // « + New pattern » : apres la derniere ligne
    ft::check (! sq.hasPattern (0, 5), "Lock allume : « + New pattern » ne cree rien");
    w->sceneLockBtn->setChecked (false);
    click (pal, rowOf (-1).center());
    ft::check (sq.hasPattern (0, 5) && sq.currentPattern (0) == 5 && pal->freeIndex() == 7 && pal->patterns.size() == (size_t) made.size() + 1, "Lock eteint : pattern 6 cree et choisi, sa ligne est la");
    w->undo (false);
    ft::wait (100);

    ft::section ("3. Glisser dans une scene");
    {
        QMimeData m;
        const QPointF from = rowOf (17).center();
        ft::check (pal->indexAt (from) == 17, "la ligne sous la souris");
        m.setData ("application/x-fuzzy-pattern", "0,17");
        const QPointF cell = table->sceneCell (0, 0).center();
        QDragEnterEvent in (cell.toPoint(), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (table, &in);
        QDragMoveEvent mv (cell.toPoint(), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (table, &mv);
        QDropEvent d (cell, Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (table, &d);
        ft::wait (60);
        ft::check (sq.scene (0).pattern[0] == 17, "lache dans la case : la scene le prend");
    }

    ft::section ("4. Lecture : la ligne allumee suit ; FOLLOW : la liste aussi");
    for (int i = 34; i < 60; ++i)
        sq.setPatternAt (0, i, p);
    w->patternsChanged();
    ft::wait (100);
    ft::check (pal->bar->isVisible(), "liste longue : barre de defilement");
    const auto inView = [&] (int pattern)
    {
        const int n = (int) (std::find (pal->patterns.begin(), pal->patterns.end(), pattern) - pal->patterns.begin());
        const QRectF r = pal->rowRect (n);
        return r.top() >= 30 && r.bottom() <= pal->height();
    };
    sq.selectPattern (0, 0, false);
    w->transport->play();
    ft::wait (400);
    ft::check (inView (0) && ! inView (59), "depart : en haut");
    sq.selectPattern (0, 59, true);
    ft::wait (1300);
    ft::check (sq.currentPattern (0) == 59 && inView (59), "pattern 60 : la liste a defile");
    const QPointF at (40, 100);
    const int before = pal->bar->value();
    QWheelEvent up (at, pal->mapToGlobal (at), {}, { 0, 120 }, Qt::NoButton, {}, Qt::NoScrollPhase, false);
    QApplication::sendEvent (pal, &up);
    ft::check (pal->bar->value() == before - 2 * PaletteView::kRowH, "molette : 2 lignes par cran");
    w->setViewFollow (false);
    pal->bar->setValue (0);
    sq.selectPattern (0, 58, true);
    ft::wait (1300);
    ft::check (sq.currentPattern (0) == 58 && pal->bar->value() == 0, "FOLLOW eteint : elle ne defile pas");
    w->setViewFollow (true);

    ft::section ("5. Retour aux cases ; les cases suivent aussi la lecture");
    click (pal, pal->listButton().center());
    ft::wait (100);
    ft::check (! pal->isList() && ! pal->bar->isVisible() && pal->geometry() == squares && table->geometry() == tableAt, "comme avant");
    click (pal, pal->bankRight().center());
    ft::check (pal->bank == 1, "pages : elles marchent");
    click (pal, pal->bankLeft().center());
    int painted = 0;
    struct Spy : QObject { int* n; bool eventFilter (QObject*, QEvent* e) override { *n += e->type() == QEvent::Paint; return false; } } spy;
    spy.n = &painted;
    pal->installEventFilter (&spy);
    sq.selectPattern (0, 3, true);
    ft::wait (1300);
    ft::check (sq.currentPattern (0) == 3 && painted > 0, "pattern change en lecture : redessinee");
    ft::check (sameInk (pal->grab().toImage(), pal->square (15), session::groupColor (0)), "case 4 allumee");
    pal->removeEventFilter (&spy);
    w->transport->stop();

    ft::section ("6. Autre groupe, Names Only");
    click (pal, pal->listButton().center());
    w->selectGroup (1);
    ft::wait (150);
    int own = 0;
    for (int i = 0; i < 64; ++i)
        own += sq.hasPattern (1, i);
    ft::check ((int) pal->patterns.size() == own, QString ("groupe B : ses patterns (%1)").arg (own));
    w->selectGroup (0);
    ft::wait (150);
    ft::check (pal->patterns.size() > 30, "retour au groupe A");
    PatternBar::namesOnly = true;
    ft::check (PatternRow::of (sq, 0, 20, Qt::red).number.isEmpty(), "Names Only : le nom seul");
    PatternBar::namesOnly = false;
})
