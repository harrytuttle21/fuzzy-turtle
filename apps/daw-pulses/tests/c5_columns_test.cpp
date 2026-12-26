// C5 : vue Columns du morceau : colonnes egales ou etirees, groupes vides caches, durees, bandeau NOW / NEXT.
#include "harness.h"

namespace
{
void mouse (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButtons held)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b)
{
    mouse (v, QEvent::MouseButtonPress, a, Qt::LeftButton);
    if (a != b)
    {
        mouse (v, QEvent::MouseMove, (a + b) / 2, Qt::LeftButton);
        mouse (v, QEvent::MouseMove, b, Qt::LeftButton);
    }
    mouse (v, QEvent::MouseButtonRelease, b, Qt::NoButton);
    ft::wait (20);
}
// Un morceau de 10 blocs, 7 groupes utilises (H : rien), comme la maquette
void buildSong (MainWindow& w)
{
    auto& sq = w.sequencer;
    const std::vector<std::pair<const char*, std::array<int, 7>>> scenes {
        { "INTRO", { 0, -1, 0, -1, 0, -1, 0 } }, { "VERSE", { 1, 1, 1, -1, -1, 1, -1 } }, { "PRE", { 2, 1, 2, -1, 2, 1, 2 } },
        { "CHORUS", { 3, 3, 3, 3, 3, 3, -1 } }, { "BREAK", { -1, 2, 2, 2, 2, -1, 2 } }, { "OUTRO", { 4, 4, -1, -1, 4, -1, 4 } } };
    const char* patterns[5] = { "Intro", "Groove", "Fill", "Chorus", "Outro" };
    const char* groups[8] = { "Drums", "Bass", "Keys", "Lead", "Pad", "Vox", "FX", "" };
    for (int g = 0; g < 7; ++g)
        for (int i = 0; i < 5; ++i)
        {
            seq::Pattern p;
            p.length = 32;
            sq.setPatternAt (g, i, p);
            sq.setPatternName (g, i, patterns[i]);
        }
    for (int i = 0; i < 6; ++i)
    {
        seq::Scene sc;
        sc.used = true;
        sc.name = scenes[(size_t) i].first;
        sc.pattern.fill (seq::kOff);
        for (int g = 0; g < 7; ++g)
            sc.pattern[(size_t) g] = scenes[(size_t) i].second[(size_t) g] < 0 ? seq::kOff : scenes[(size_t) i].second[(size_t) g];
        sq.setScene (i, sc);
    }
    for (int g = 0; g < 8; ++g)
        w.state.groupLabel[(size_t) g] = groups[g];
    std::vector<seq::SongEntry> song;
    for (auto [scene, reps] : std::vector<std::pair<int, double>> { { 0, 2 }, { 1, 4 }, { 2, 1 }, { 3, 4 }, { 1, 4 }, { 2, 1 }, { 3, 4 }, { 4, 2 }, { 3, 4 }, { 5, 2 } })
    {
        seq::SongEntry e;
        e.scene = scene;
        e.repeats = reps;
        song.push_back (e);
    }
    sq.setSong (song);
    sq.setSongLoopRange (-1, -1);
    w.songDock->raise();
    w.refreshAll();
    w.songSceneListRefresh();
    w.songView->selectOnly (1);
    ft::wait (120);
}
}

FT_TEST_MAIN ("c5_columns_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    w->selectGroup (0);
    buildSong (*w);
    SongView* v = w->songView;
    auto widths = [&] { QList<int> out; const auto e = v->edges(); for (size_t i = 0; i + 1 < e.size(); ++i) out << (int) std::lround (e[i + 1] - e[i]); return out; };

    ft::section ("1. La vue Columns, au premier lancement");
    ft::check (v->columnsOn() && w->songColumnsBtn->isChecked() && ! w->songTimelineBtn->isChecked(), "Columns la premiere fois (3a)");
    ft::check (widths() == QList<int> (10, 110), "10 colonnes de la meme largeur");
    ft::check (v->lanes() == std::vector<int> ({ 0, 1, 2, 3, 4, 5, 6 }) && v->emptyGroups() == 1, "groupe H vide : cache (2a)");
    w->selectGroup (7);
    ft::wait (30);
    ft::check (v->lanes().size() == 8 && v->emptyGroups() == 0, "groupe H choisi : montre");
    w->selectGroup (0);
    ft::wait (30);
    const QPointF more = v->emptyRow ((int) v->lanes().size()).center();
    drag (v, more, more);
    ft::check (v->lanes().size() == 8, "clic sur « + 1 empty group » : montre");
    drag (v, v->emptyRow ((int) v->lanes().size()).center(), v->emptyRow ((int) v->lanes().size()).center());
    ft::check (v->lanes().size() == 7, "encore : cache");
    ft::check (w->width() <= 1625, QString ("la fenetre n'a pas grandi : %1").arg (w->width()));
    const int fitted = v->laneHeight();
    ft::check (fitted >= 24 && fitted <= 40 && v->minimumHeight() <= std::max (v->parentWidget()->height(), SongView::kRulerH + SongView::kHeadH + 7 * 24 + 30),
               QString ("hauteur des lignes adaptee a la place : %1").arg (fitted));
    w->grab().save ("c5_colonnes.png");
    v->grab().save ("c5_vue.png");

    ft::section ("2. Etirer une colonne : l'affichage seul");
    const int rows3 = sq.entryRows (sq.song()[3]);
    const auto edge = [&] (int i) { return QPointF (v->edges()[(size_t) i + 1], SongView::kRulerH + 30); };
    mouse (v, QEvent::MouseMove, edge (3), Qt::NoButton);
    ft::check (v->cursor().shape() == Qt::SizeHorCursor && v->hoverEdge == 3, "curseur <-> et poignee sur le bord");
    drag (v, edge (3), edge (3) + QPointF (110, 0));
    ft::check (widths().value (3) == 220 && widths().value (4) == 110, QString ("etiree : %1").arg (widths().value (3)));
    ft::check (sq.entryRows (sq.song()[3]) == rows3 && sq.song()[3].repeats == 4, "sa duree ne change pas");
    w->grab().save ("c5_etiree.png");
    w->undo (false);
    ft::check (widths().value (3) == 110, "Cmd+Z : largeur d'avant");
    w->undo (true);
    ft::check (widths().value (3) == 220, "refait");
    drag (v, edge (0), edge (0));
    ft::check (widths().value (0) == 110 && sq.song()[0].width == 1, "simple clic sur le bord : rien");
    drag (v, edge (0), edge (0) - QPointF (300, 0));
    ft::check (widths().value (0) == 44, QString ("0,4 fois au moins : %1").arg (widths().value (0)));
    mouse (v, QEvent::MouseButtonDblClick, edge (0), Qt::LeftButton);
    mouse (v, QEvent::MouseButtonRelease, edge (0), Qt::NoButton);
    ft::check (widths().value (0) == 110, "double-clic : largeur normale");
    v->setColumnWidth (80);
    ft::check (widths().value (0) == 80 && widths().value (3) == 160, "Zoom H : toutes, l'etiree garde sa proportion");
    v->setColumnWidth (110);
    Project file;
    file.fromApp (sq, w->state, 120);
    ft::check (file.data["arrangement"].toArray()[3].toObject()["width"].toDouble() == 2
                   && ! file.data["arrangement"].toArray()[1].toObject().contains ("width"), "enregistree avec le projet (1a), seulement si etiree");
    sq.setSong ({});
    int bpm = 120;
    file.toApp (sq, w->state, bpm);
    ft::check (sq.song().size() == 10 && sq.song()[3].width == 2 && sq.song()[1].width == 1, "relue");

    ft::section ("3. La duree : clic sur « x4 · 8 bars »");
    QStringList items;
    QTimer poll;
    QObject::connect (&poll, &QTimer::timeout, w.get(), [&]
    {
        if (auto* menu = qobject_cast<QMenu*> (QApplication::activePopupWidget()))
        {
            for (QAction* a : menu->actions())
            {
                items << a->text();
                if (a->menu() && a->text().startsWith ("Repeats"))
                    for (QAction* r : a->menu()->actions())
                        if (r->text().endsWith ("8"))
                            r->trigger();
            }
            menu->close();
        }
    });
    poll.start (30);
    const QPointF len = v->lengthRect (v->entryRect (1)).center();
    drag (v, len, len);
    ft::wait (80);
    poll.stop();
    ft::check (items.size() == 3 && items[0].startsWith ("Repeats"), "le menu des durees : " + items.join (" | "));
    ft::check (sq.song()[1].repeats == 8 && v->selected == 1, "x8 choisi");
    ft::check (SongView::barsText (128) == "8 bars" && SongView::barsText (16) == "1 bar" && SongView::barsText (24) == "1.5 bars", "8 bars, 1 bar, 1.5 bars");
    w->undo (false);
    int cellEntry = -1; int cellGroup = -1;
    QObject::disconnect (v, &SongView::cellClicked, nullptr, nullptr);
    QObject::connect (v, &SongView::cellClicked, w.get(), [&] (int i, int g, const QPoint&) { cellEntry = i; cellGroup = g; });
    const QPointF cell (v->entryRect (3).center().x(), SongView::kRulerH + v->songH() + 1.5 * v->laneHeight());
    drag (v, cell, cell);
    ft::check (cellEntry == 3 && cellGroup == 1, "clic sur une case : son pattern (bloc 4, groupe B)");
    drag (v, v->entryRect (0).center() - QPointF (0, 20), v->entryRect (2).center() + QPointF (20, 0));
    ft::check (sq.song()[0].scene == 1 && sq.song()[2].scene == 0 && sq.song()[4 - 1].width == 2, "glisser un bloc le deplace");
    w->undo (false);
    ft::check (sq.song()[0].scene == 0, "annule");

    ft::section ("4. Timeline et Columns");
    w->songTimelineBtn->click();
    ft::wait (60);
    ft::check (! v->columnsOn() && v->barWidth() == 64 && v->laneHeight() == 24 && widths().value (1) == 512 && v->lanes().size() < 8, "Timeline comme avant (S1 : groupes vides caches aussi)");
    w->grab().save ("c5_timeline.png");
    ft::check (QSettings().value ("song/view").toString() == "timeline", "gardee pour la prochaine ouverture");
    w->songColumnsBtn->click();
    ft::wait (60);
    ft::check (v->columnsOn() && v->laneHeight() == fitted && widths().value (3) == 220, "retour : meme zoom, meme largeur");
    v->setColumnRows (50);
    ft::wait (30);
    ft::check (v->laneHeight() == 50, "Zoom V touche : sa valeur reste");
    v->setColumnRows (0);
    v->selectOnly (0);
    v->setColumnWidth (300);
    v->reveal (9);
    ft::check (v->edges()[9] >= v->labelW && v->edges()[10] <= v->width(), "bloc choisi au clavier / Maschine : dans la vue");
    v->scrollPx = 0;
    v->setColumnWidth (110);

    ft::section ("5. Bandeau NOW / NEXT");
    auto* b = dynamic_cast<SongBanner*> (v->banner);
    ft::check (b && b->isVisible(), "montre au depart");
    sq.setSongMode (true);
    sq.setSongLoop (true);
    sq.songStartFrom (1);
    auto at = b->now();
    ft::check (! at.playing && at.entry == 1 && at.next == 2 && at.rows == 128 && at.at == 64 && at.total == 56 * 16, "arrete : le bloc d'ou PLAY part");
    sq.songStartFrom (9);
    ft::check (b->now().next == 0, "dernier bloc, Loop : retour au premier");
    sq.setSongLoop (false);
    ft::check (b->now().next == -1, "dernier bloc, sans Loop : END");
    sq.setSongLoop (true);
    sq.setSongLoopRange (1, 2);
    sq.songStartFrom (2);
    ft::check (b->now().next == 1, "zone de boucle : son premier bloc");
    sq.setSongLoopRange (-1, -1);
    sq.songStartFrom (1);
    w->bpmBox->setValue (240);
    v->follow = true;
    w->transport->play();
    ft::wait (2300);
    at = b->now();
    ft::check (at.playing && at.entry == 1 && at.row > 16, QString ("en lecture : bloc %1, ligne %2").arg (at.entry).arg (at.row));
    w->grab().save ("c5_lecture.png");
    w->resize (1100, 700);
    ft::wait (60);
    w->grab().save ("c5_petit.png");
    const int narrow = w->minimumSizeHint().width();
    for (QWidget* x : { (QWidget*) w->songTimelineBtn, (QWidget*) w->songColumnsBtn })
        x->hide();
    ft::wait (30);
    ft::check (w->minimumSizeHint().width() == narrow, QString ("les nouveaux boutons n'elargissent pas la fenetre au moins (%1)").arg (narrow));
    w->transport->stop();
    w.reset();
    w = ft::makeWindow (false);
    ft::check (w->songView->columnsOn(), "appli rouverte : la derniere vue");
})
