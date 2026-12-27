// TP1 (27/12) : Tracker et Pattern dans le meme onglet (bouton Tracker | Pattern), noms des sons ou roles dans les en-tetes,
// raccourcis, ancienne disposition avec un onglet Patterns.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "pattern_view.h"
#include "tracker_view.h"
#undef private
#undef protected
#include "harness.h"
#include "transport.h"

constexpr int kLayoutVersion = 12;                  // main_window.cpp

FT_TEST_MAIN ("tp1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1440, 900);
    ft::wait (400);
    auto& st = w->state;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto tabs = [] (MainWindow& win) { QStringList names; if (QTabBar* bar = ft::topTabs (win)) for (int i = 0; i < bar->count(); ++i) names << bar->tabText (i).remove ('&'); return names; };
    const auto trigger = [&] (const QString& keys) { for (auto* a : w->findChildren<QAction*>()) if (a->shortcut() == QKeySequence (keys)) { a->trigger(); ft::wait (60); return a->text(); } return QString(); };
    const auto button = [&] (int page) { for (auto* b : w->trackerSwitch) if (b->property ("page").toInt() == page && b->isVisible()) return b; return (QPushButton*) nullptr; };
    const auto lit = [&] (int page) { bool ok = true; for (auto* b : w->trackerSwitch) ok &= b->isChecked() == (b->property ("page").toInt() == page); return ok; };

    ft::section ("1. Un seul onglet");
    ft::check (tabs (*w).mid (0, 4) == QStringList { "Piano Roll", "Drums", "Tracker", "Mixer" } && ! tabs (*w).contains ("Patterns"), "plus d'onglet Patterns : " + tabs (*w).join (", "));
    w->showLeftTab (5);
    ft::wait (60);
    ft::check (w->trackerShown() && ! w->patternShown() && lit (0) && button (0) && button (1), "Tracker : sa vue, son bouton allume");
    const QPoint before = button (1)->mapTo (w.get(), QPoint());
    button (1)->click();
    ft::wait (60);
    ft::check (w->patternShown() && ! w->trackerShown() && lit (1), "bouton Pattern : la grille, au meme endroit");
    ft::check (button (1)->mapTo (w.get(), QPoint()) == before, "le bouton ne bouge pas d'une vue a l'autre");
    ft::check (tabs (*w).contains ("Tracker") && ! w->trackerDock->isFloating(), "toujours l'onglet Tracker");

    ft::section ("2. Curseur et selection en commun");
    w->patternView->setCurrentCell (6, 3);
    w->patternView->setSelection ({ QPoint (3, 6) });
    button (0)->click();
    ft::wait (60);
    ft::check (w->trackerShown() && w->patternView->selectedRow() == 6 && w->patternView->selectedTrack() == 3 && w->patternView->selection().size() == 1, "gardes en changeant de vue");

    ft::section ("3. Raccourcis et menus");
    trigger ("Ctrl+P");
    ft::check (w->patternShown() && lit (1), "Cmd+P : Pattern");
    trigger ("Ctrl+T");
    ft::check (w->trackerShown() && lit (0), "Cmd+T : Tracker");
    w->showLeftTab (2);
    ft::wait (60);
    const QString one = trigger ("Ctrl+Alt+1");
    ft::check (one == "Patterns" && w->patternShown(), "Cmd+Option+1, depuis le Piano Roll : Pattern");
    const QString three = trigger ("Ctrl+Alt+3");
    ft::check (three == "Tracker" && w->trackerShown(), "Cmd+Option+3 : Tracker");
    const QString seven = trigger ("Ctrl+Alt+7");
    ft::check (seven == "Songs" && w->songView->isVisible() && ! w->trackerShown() && ! w->patternShown(), "Cmd+Option+7 : toujours Songs");
    w->toggleView (1, "PATTERN");
    ft::wait (60);
    ft::check (w->currentView() == 1, "bouton de la Maschine : Pattern");
    w->toggleView (1, "PATTERN");
    ft::wait (60);
    ft::check (w->currentView() == 7, "2e appui : la vue d'avant");

    ft::section ("4. Noms dans les en-tetes");
    st.soundLabel[0] = "Big Kick";
    st.soundLabel[1] = "A very long name";
    w->refreshAll();
    ft::check (w->patternView->names.value (0) == "Big Kick" && w->tracker->names.value (0) == "Big Kick", "le nom du son, dans les deux vues");
    st.groupPads[0].roles = true;
    st.groupPads[0].roleNames = QStringList { "Kick", "Snare", "Clap", "Rim", "Closed Hat", "Open Hat", "Pedal", "Low Tom", "Mid Tom", "High Tom", "Crash", "Ride", "Shaker", "Tamb", "Cowbell", "Perc" };
    w->refreshAll();
    ft::check (w->patternView->names.value (1) == w->drumsRole (2) && ! w->drumsRole (2).isEmpty() && w->tracker->names == w->patternView->names, "Drums Roles : le role : " + w->patternView->names.mid (0, 4).join (", "));
    ft::check (w->patternView->tips.value (1).contains ("A very long name") && w->patternView->tips.value (1).contains (w->drumsRole (2)), "info-bulle : le role et le nom du son");
    w->showLeftTab (1);
    ft::wait (60);
    shot ("tp1-pattern.png", w->trackerDock);
    w->showLeftTab (5);
    ft::wait (60);
    shot ("tp1-tracker.png", w->trackerDock);
    w->drumsRolesButton->setChecked (true);
    w->drumsRolesButton->setChecked (false);
    ft::check (w->patternView->names.value (0) == "Big Kick", "Drums Roles eteint : les noms reviennent tout de suite");
    st.groupPads[0].roles = true;
    w->selectGroup (1);
    ft::check (w->patternView->names.value (0) != w->drumsRole (1) || w->drumsRole (1).isEmpty() || w->patternView->names.value (0) == w->padName (1, 1), "autre groupe, sans les roles : ses noms a lui");
    w->selectGroup (0);

    ft::section ("5. L'en-tete de Pattern se clique toujours");
    w->showLeftTab (1);
    ft::wait (60);
    auto* p = w->patternView;
    const auto press = [&] (QPointF at) { for (const auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) { QMouseEvent e (type, at, p->mapToGlobal (at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier); QApplication::sendEvent (p, &e); } ft::wait (20); };
    const double cw = (p->width() - 26) / 16.0;
    press ({ 26 + cw * 2.5, 26 });
    ft::check (st.soundMute[2] && ! st.soundMute[1] && ! st.soundMute[3], "clic sur le nom : Mute du son 3");
    press ({ 26 + cw * 2.5, 8 });
    ft::check (! st.soundMute[2], "clic sur le numero : pareil");
    int row = -1;
    int track = -1;
    ft::check (! p->cellAt ({ 26 + cw * 2.5, 30 }, row, track) && p->cellAt ({ 26 + cw * 2.5, 33 }, row, track) && track == 2, "la grille commence juste dessous");

    ft::section ("6. Relancer l'appli ; ancienne disposition");
    QSettings().setValue ("windowState", w->saveState (kLayoutVersion));
    w.reset();
    w = ft::makeWindow (false);
    ft::wait (400);
    w->trackerDock->raise();
    ft::wait (60);
    ft::check (w->patternShown() && lit (1), "la derniere vue (Pattern) revient");
    // Une disposition d'avant : un onglet Patterns, devant, et le Tracker derriere
    auto* old = new QDockWidget ("Patterns", w.get());
    old->setObjectName ("patternDock");
    old->setWidget (new QWidget);
    w->tabifyDockWidget (w->drumsDock, old);
    w->tabifyDockWidget (old, w->trackerDock);
    w->tabifyDockWidget (w->trackerDock, w->mixerDock);
    old->raise();
    ft::wait (60);
    const int left = w->groupColDock->width();
    QSettings().setValue ("windowState", w->saveState (kLayoutVersion));
    w.reset();
    w = ft::makeWindow (false);
    w->resize (1440, 900);
    ft::wait (500);
    const QStringList now = tabs (*w);
    ft::check (now.mid (0, 4) == QStringList { "Piano Roll", "Drums", "Tracker", "Mixer" } && now.contains ("Songs") && now.contains ("Multi Audio") && ! now.contains ("Patterns"), "ancienne disposition : les autres onglets sont tous la, dans l'ordre : " + now.join (", "));
    ft::check (std::abs (w->groupColDock->width() - left) <= 2 && w->padsDock->isVisible(), "tailles et panneaux gardes");
    w->showLeftTab (1);
    ft::wait (60);
    ft::check (w->patternShown(), "et Pattern s'ouvre");
})
