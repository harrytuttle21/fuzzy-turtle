// Lot 2a (08/12) : onglet Patterns « Edit: Click or Enter » (clic dans une case vide = note) ;
// grille Scenes : menu aussi sur une scene vide (Paste here) ; menu View : Multi.
#include "harness.h"

namespace {

// Centre d'une case de la vue Patterns (memes calculs que PatternView::cellAt)
QPoint cellCenter (PatternView& v, MainWindow& w, int row, int track)
{
    const double header = 18, rowLabel = 26;
    const double cw = (v.width() - rowLabel) / double (seq::kTracks);
    const double rh = (v.height() - header) / double (v.visibleRows());
    const int i = row - v.firstRow (w.sequencer.patternLength (w.state.group));
    return QPoint ((int) (rowLabel + (track + 0.5) * cw), (int) (header + (i + 0.5) * rh));
}

void click (QWidget* v, const QPoint& p, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent press (QEvent::MouseButtonPress, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, mods);
    QApplication::sendEvent (v, &press);
    QMouseEvent release (QEvent::MouseButtonRelease, p, v->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, mods);
    QApplication::sendEvent (v, &release);
    ft::wait (30);
}

bool hasCell (MainWindow& w, int row, int track)
{
    return ! w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) track].empty();
}

} // namespace

FT_TEST_MAIN ("lot2a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->showLeftTab (1);
    ft::wait (150);
    PatternView* v = w->patternView;

    ft::section ("Onglet Patterns : bouton « Edit: Click or Enter »");
    ft::check (ft::findButton (*w, "Edit: Click or Enter") != nullptr, "bouton trouve (texte exact)");
    ft::check (ft::findButton (*w, "Edit by \"Enter\"") == nullptr, "ancien texte disparu");

    ft::section ("Edit coupe : un clic dans une case vide ne pose rien");
    w->editButton->setChecked (false);
    click (v, cellCenter (*v, *w, 2, 6));
    ft::check (! hasCell (*w, 2, 6), "case vide");

    ft::section ("Edit allume : un clic dans une case vide pose la note de ce son");
    w->editButton->setChecked (true);
    w->state.velocity = 90;
    click (v, cellCenter (*v, *w, 2, 6));
    ft::check (hasCell (*w, 2, 6), "note posee ligne 3, son 07");
    {
        const seq::Cell c = w->sequencer.pattern (0).rows[2][6];
        ft::check (c.note == session::defaultNote (7) && c.velocity == 90 && c.length == 1,
                   QString ("note %1 (pad 7 = %2), velocite %3, longueur %4").arg (c.note).arg (session::defaultNote (7)).arg (c.velocity).arg (c.length));
    }
    ft::check (w->state.sound == 7, "le son 07 est choisi");
    ft::check (v->selectedRow() == 2, "le curseur reste sur la case (pas de saut de ligne)");

    ft::section ("Edit allume : un clic sur une note ne l'efface pas (selection)");
    click (v, cellCenter (*v, *w, 2, 6));
    ft::check (hasCell (*w, 2, 6), "note toujours la");

    ft::section ("Edit allume : Shift + clic dans une case vide ne pose rien");
    click (v, cellCenter (*v, *w, 5, 6), Qt::ShiftModifier);
    ft::check (! hasCell (*w, 5, 6), "case vide");

    ft::section ("Edit allume : glisser depuis une case vide (cadre) ne pose rien");
    {
        const QPoint a = cellCenter (*v, *w, 8, 3), b = cellCenter (*v, *w, 10, 5);
        QMouseEvent press (QEvent::MouseButtonPress, a, v->mapToGlobal (a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &press);
        QMouseEvent move (QEvent::MouseMove, b, v->mapToGlobal (b), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &move);
        QMouseEvent release (QEvent::MouseButtonRelease, b, v->mapToGlobal (b), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent (v, &release);
        ft::wait (30);
        ft::check (! hasCell (*w, 8, 3) && ! hasCell (*w, 10, 5), "rien de pose");
    }

    ft::section ("Undo : la note posee au clic s'annule");
    w->undo (false);
    ft::wait (30);
    ft::check (! hasCell (*w, 2, 6), "note retiree");
    w->editButton->setChecked (false);

    ft::section ("Grille Scenes : menu aussi sur une scene vide");
    {
        w->sequencer.setScene (0, seq::Scene {});
        seq::Scene sc;
        sc.used = true;
        sc.pattern.fill (0);
        w->sequencer.setScene (2, sc);
        w->patternBar->clipScene = sc;
        w->patternBar->clipSceneFull = true;
        ft::check (! w->sequencer.scene (5).used, "scene 6 vide");
        QStringList texts;
        ft::readMenuAndPick (&texts, "Paste here");
        emit w->sceneGrid->sceneMenu (5, QPoint (200, 200));
        ft::wait (100);
        ft::check (texts.contains ("Paste here"), "menu ouvert : " + texts.join (" | ").left (160));
        ft::check (w->sequencer.scene (5).used, "Paste here : la scene 6 recoit la scene copiee");
    }

    ft::section ("Menu View : Multi");
    {
        QMenu menu;
        w->buildViewMenu (&menu);
        QAction* multi = nullptr;
        for (QAction* a : menu.actions())
            if (a->text() == "Multi Audio")
                multi = a;
        ft::check (multi != nullptr, "entree « Multi Audio »");
        w->multiDock->hide();
        if (multi)
            multi->trigger();
        ft::wait (50);
        ft::check (w->multiDock->isVisible(), "le Multi s'affiche");
    }
})
