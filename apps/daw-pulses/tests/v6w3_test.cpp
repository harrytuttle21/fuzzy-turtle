// V6w3 (12/12) : Select All, Copy, Paste dans Tracker, Steps et Track (avant : seulement Patterns et
// le Roll) ; bouton « Select All » apres Clear (Patterns, Tracker, Piano Roll) ; Ctrl / Cmd + Z dans
// une case Length ; les changements de Length qui se suivent = une seule annulation.
#include "harness.h"
#include <QSpinBox>

namespace {

QAction* act (QWidget& w, const QString& text)
{
    for (QAction* a : w.findChildren<QAction*>())
        if (a->text() == text)
            return a;
    return nullptr;
}

} // namespace

FT_TEST_MAIN ("v6w3_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    auto* tabs = ft::topTabs (*w);
    const auto tab = [&] (const QString& name)       // TP1 : Patterns et Tracker : le meme onglet, deux vues
    {
        if (name == "Patterns" || name == "Tracker")
            w->showLeftTab (name == "Tracker" ? 5 : 1);
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText (i) == name)
                tabs->setCurrentIndex (i);
        ft::wait (200);
    };
    QWidget* rollPanel = w->rollTitle->parentWidget();
    const auto mode = [&] (const QString& name) { ft::findButton (*rollPanel, name)->click(); ft::wait (150); };
    const auto notes = [&]
    {
        for (int r = 0; r < 16; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                sq.setCell (0, r, t, {});
        seq::Cell c;
        c.note = 60;
        for (int r : { 0, 4, 8 })
            sq.setCell (0, r, 4, c);                 // son 5 : 3 notes
        for (int r : { 2, 6 })
            sq.setCell (0, r, 0, c);                 // son 1 : 2 notes
        w->patternView->clearSelection();
        w->pianoRoll->clearSelection();
    };
    const auto count = [&]
    {
        int n = 0;
        const seq::Pattern p = sq.pattern (0);
        for (int r = 0; r < p.length; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                n += ! p.rows[(size_t) r][(size_t) t].empty();
        return n;
    };
    w->selectSound (5);
    w->rollEditButton->setChecked (true);            // cadenas ouvert
    QAction* selAll = act (*w, "Select All");
    QAction* copy = act (*w, "Copy");
    QAction* paste = act (*w, "Paste");
    ft::check (selAll && copy && paste && w->undoAction && w->redoAction, "actions du menu Edit");

    ft::section ("1. Ctrl / Cmd + A dans chaque vue");
    struct V { const char* tab; const char* mode; int expected; bool roll; } views[] {
        { "Patterns", nullptr, 5, false }, { "Tracker", nullptr, 5, false }, { "Piano Roll", "Roll", 3, true },
        { "Piano Roll", "Steps", 3, false }, { "Piano Roll", "Track", 3, false } };
    for (const V& v : views)
    {
        tab (v.tab);
        if (v.mode)
            mode (v.mode);
        notes();
        selAll->trigger();
        const int n = v.roll ? (int) w->pianoRoll->selection().size() : (int) w->patternView->selection().size();
        ft::check (n == v.expected, QString ("%1 %2 : %3 note(s) choisie(s) (attendu %4)")
                                        .arg (v.tab).arg (v.mode ? v.mode : "").arg (n).arg (v.expected));
    }

    ft::section ("2. Copy / Paste dans Tracker, Steps, Track");
    for (const char* view : { "Tracker", "Steps", "Track" })
    {
        if (QString (view) == "Tracker")
            tab ("Tracker");
        else
        {
            tab ("Piano Roll");
            mode (view);
        }
        notes();
        w->patternView->setSelection ({ QPoint (4, 0) });
        w->lastArea = MainWindow::Area::Pattern;
        w->lastNoteViewRoll = false;
        w->clipboard.clear();
        copy->trigger();
        ft::check (! w->clipboard.empty(), QString ("%1 : Copy").arg (view));
        w->patternView->setCurrentCell (12, 4);
        paste->trigger();
        ft::check (! sq.pattern (0).rows[12][4].empty() && count() == 6, QString ("%1 : Paste (ligne 13)").arg (view));
    }
    w->rollEditButton->setChecked (false);           // cadenas ferme : Steps / Track ne changent rien
    notes();
    w->patternView->setSelection ({ QPoint (4, 0) });
    copy->trigger();
    w->patternView->setCurrentCell (12, 4);
    paste->trigger();
    ft::check (count() == 5, "Track, cadenas ferme : Paste refuse");
    w->rollEditButton->setChecked (true);

    ft::section ("3. Bouton Select All apres Clear (Patterns, Tracker, Piano Roll)");
    w->resize (1332, 980);
    ft::wait (300);
    for (const char* name : { "Patterns", "Tracker", "Piano Roll" })
    {
        tab (name);
        if (QString (name) == "Piano Roll")
            mode ("Roll");
        QPushButton* b = nullptr;
        for (auto* p : w->findChildren<QPushButton*>())
            if (p->isVisible() && p->text() == "Select All")
                b = p;
        QPushButton* clear = b ? ft::findButton (*b->parentWidget(), "Clear") : nullptr;
        ft::check (b != nullptr, QString ("%1 : bouton Select All").arg (name));
        if (! b)
            continue;
        const QPoint at = b->mapTo (w.get(), QPoint (0, 0));
        ft::check (at.x() + b->width() <= w->width() && b->width() >= b->minimumSizeHint().width(),
                   QString ("%1 : bouton entier a 1 332 px").arg (name));
        ft::check (clear && std::abs (clear->mapTo (w.get(), QPoint (0, 0)).y() - at.y()) < 4
                       && clear->mapTo (w.get(), QPoint (0, 0)).x() < at.x(),
                   QString ("%1 : apres Clear, sur la meme ligne").arg (name));
        ft::check (b->toolTip().contains ("+A"), QString ("%1 : bulle d'aide avec le raccourci").arg (name));
        notes();
        b->click();
        const int n = QString (name) == "Piano Roll" ? (int) w->pianoRoll->selection().size() : (int) w->patternView->selection().size();
        ft::check (n == (QString (name) == "Piano Roll" ? 3 : 5), QString ("%1 : le bouton choisit les notes (%2)").arg (name).arg (n));
        w->grab().save (QString ("v6w3_%1.png").arg (QString (name).replace (' ', '_')));
    }
    tab ("Piano Roll");
    mode ("Steps");
    notes();
    ft::findButton (*rollPanel, "Select All")->click();
    ft::check (w->patternView->selection().size() == 3, "Piano Roll en Steps : le bouton choisit les notes du son");
    mode ("Roll");

    ft::section ("4. Length : une seule annulation, Ctrl + Z dans la case");
    for (QSpinBox* box : { w->lengthBox, w->rollLength, w->trackerLength })
    {
        tab (box == w->lengthBox ? "Patterns" : box == w->rollLength ? "Piano Roll" : "Tracker");
        sq.setPatternLength (0, 16);
        {
            const QSignalBlocker b1 (w->lengthBox), b2 (w->rollLength), b3 (w->trackerLength);
            for (QSpinBox* s : { w->lengthBox, w->rollLength, w->trackerLength })
                s->setValue (16);
        }
        w->undoStack.clear();
        w->lengthUndoGroup = -1;
        box->setFocus();
        ft::wait (50);
        for (int v = 17; v <= 20; ++v)               // 4 crans de fleche
            box->setValue (v);
        box->setValue (3);                           // puis « 32 » tape : 3, puis 32
        box->setValue (32);
        ft::check (sq.patternLength (0) == 32 && w->undoStack.size() == 1,
                   QString ("16 -> 32 en 6 crans : 1 annulation (%1)").arg (w->undoStack.size()));
        QKeyEvent key (QEvent::ShortcutOverride, Qt::Key_Z, Qt::ControlModifier);
        key.setAccepted (false);
        QApplication::sendEvent (QApplication::focusWidget(), &key);
        ft::check (! key.isAccepted() && ! w->lengthBoxFocused(), "Ctrl + Z dans la case : laisse a l'appli, la case n'est plus active");
        w->undoAction->trigger();                    // le raccourci, maintenant libre
        ft::wait (100);
        ft::check (sq.patternLength (0) == 16 && box->value() == 16, QString ("un Ctrl + Z : retour a 16 (case %1)").arg (box->value()));
        w->redoAction->trigger();
        ft::wait (100);
        ft::check (sq.patternLength (0) == 32, "Shift + Ctrl + Z : de nouveau 32");
    }
    w->undoStack.clear();
    w->lengthUndoGroup = -1;
    w->lengthUndoMs = 100;                           // pour le test : 0,1 s au lieu de 1,5 s
    w->lengthBox->setValue (40);
    ft::wait (250);
    w->lengthBox->setValue (48);                     // un peu plus tard, case pas active : nouvelle annulation
    ft::check (w->undoStack.size() == 2, "changements espaces (case pas active) : 2 annulations");
    return ft::finish ("v6w3_test");
})
