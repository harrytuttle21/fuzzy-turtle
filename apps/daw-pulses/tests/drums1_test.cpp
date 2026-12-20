// Drums 1 (19/12) : onglet Drums (la boite a rythmes du groupe choisi) et ecran DRUMS de la Maschine (MACRO).
#include "harness.h"
#include "drums_view.h"
#include "main_window_local.h"

#include <QMouseEvent>

namespace
{
using S = session::State;

seq::Cell cellAt (MainWindow& w, int step, int pad) { return w.sequencer.pattern (w.state.group).rows[(size_t) step][(size_t) (pad - 1)]; }

void click (DrumsView& v, int pad, int step, bool shift = false)
{
    const QPointF p = v.cellRect (pad, step).center();
    const auto mods = shift ? Qt::ShiftModifier : Qt::NoModifier;
    QMouseEvent down (QEvent::MouseButtonPress, p, v.mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, mods);
    QApplication::sendEvent (&v, &down);
    QMouseEvent up (QEvent::MouseButtonRelease, p, v.mapToGlobal (p), Qt::LeftButton, Qt::NoButton, mods);
    QApplication::sendEvent (&v, &up);
    ft::wait (10);
}

void drag (DrumsView& v, int pad0, int step0, int pad1, int step1)
{
    const QPointF a = v.cellRect (pad0, step0).center(), b = v.cellRect (pad1, step1).center();
    QMouseEvent down (QEvent::MouseButtonPress, a, v.mapToGlobal (a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (&v, &down);
    QMouseEvent move (QEvent::MouseMove, b, v.mapToGlobal (b), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (&v, &move);
    QMouseEvent up (QEvent::MouseButtonRelease, b, v.mapToGlobal (b), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (&v, &up);
    ft::wait (10);
}

void key (DrumsView& v, const QKeySequence& seq)
{
    const QKeyCombination k = seq[0];
    QKeyEvent e (QEvent::KeyPress, k.key(), k.keyboardModifiers());
    QApplication::sendEvent (&v, &e);
    ft::wait (10);
}
}

FT_TEST_MAIN ("drums1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);

    ft::section ("1. Onglet Drums juste apres le Piano Roll (D4a) ; Cmd+Option+9");
    QTabBar* tabs = ft::topTabs (*w);
    int roll = -1, drums = -1;
    for (int i = 0; tabs && i < tabs->count(); ++i)
    {
        if (tabs->tabText (i).remove ('&') == "Piano Roll") roll = i;
        if (tabs->tabText (i).remove ('&') == "Drums") drums = i;
    }
    ft::check (roll >= 0 && drums == roll + 1, QString ("onglets : Piano Roll %1, Drums %2").arg (roll).arg (drums));
    w->showLeftTab (8);
    ft::wait (50);
    ft::check (w->currentView() == 8, "showLeftTab (8) : l'onglet Drums est devant");
    ft::check (w->drumsView && w->drumsView->roleName (1) == "Kick" && w->drumsView->roleName (16) == "Perc", "roles fixes : 1 Kick ... 16 Perc (2a)");

    ft::section ("2. Panneau : Tempo, Shuffle, Length lies a ceux du projet ; Volume du groupe");
    w->drumsTempo->setValue (133);
    ft::check (w->bpmBox->value() == 133, "Tempo -> BPM du projet");
    w->bpmBox->setValue (101);
    ft::check (w->drumsTempo->value() == 101, "BPM du projet -> Tempo");
    w->drumsSwing->setValue (30);
    ft::check (w->swingBox->value() == 30, "Shuffle -> Swing");
    w->drumsVolume->setValue (77);
    ft::check (w->state.groupVolume[0] == 77, "Volume -> volume du groupe A");
    w->lengthBox->setValue (32);
    ft::check (w->drumsLength->value() == 32 && w->sequencer.patternLength (0) == 32, "Length = longueur du pattern (32)");
    ft::check (w->drumsBarButtons[0]->isVisible() && w->drumsBarButtons[1]->isVisible() && ! w->drumsBarButtons[2]->isVisible(), "2 mesures : 2 boutons");

    ft::section ("3. Clic : pas (velocite 100) ; Shift + clic : accent 127 (3a) ; Annuler");
    fake.clear();
    click (*w->drumsView, 1, 0);
    seq::Cell c = cellAt (*w, 0, 1);
    ft::check (! c.empty() && c.velocity == 100 && c.note == w->state.padNote (0, 1), "Kick pas 1 : velocite 100, note du pad");
    ft::check (! fake.hits (1).empty(), "a l'arret : on entend le pas");
    click (*w->drumsView, 2, 4, true);
    ft::check (cellAt (*w, 4, 2).velocity == 127, "Shift + clic : Snare pas 5 accentue");
    click (*w->drumsView, 1, 0, true);
    ft::check (cellAt (*w, 0, 1).velocity == 127, "Shift + clic sur un pas : il devient accentue");
    click (*w->drumsView, 1, 0);
    ft::check (cellAt (*w, 0, 1).empty(), "clic sur un pas : il s'eteint");
    w->undo (false);
    ft::check (cellAt (*w, 0, 1).velocity == 127, "Annuler : le pas revient");
    w->lengthBox->setValue (16);
    click (*w->drumsView, 3, 15);
    ft::check (! cellAt (*w, 15, 3).empty(), "dernier pas de la mesure");

    ft::section ("4. Glisser, Cmd + C / Cmd + V ; la note suit le pad d'arrivee ; Suppr");
    w->lengthBox->setValue (32);
    w->drumsSetBar (0);
    for (int s : { 0, 4, 8, 12 })
        w->drumsToggle (3, s, false);
    drag (*w->drumsView, 3, 0, 3, 7);
    ft::check (w->drumsView->selPad0 == 3 && w->drumsView->selStep1 == 7, "glisser : cadre Closed HH pas 1-8");
    key (*w->drumsView, QKeySequence::Copy);
    ft::check (w->drumsClip.size() == 8, "8 cases copiees");
    w->drumsSetBar (1);
    click (*w->drumsView, 4, 16);                    // le clic pose aussi le point de collage (et un pas : on l'enleve)
    click (*w->drumsView, 4, 16);
    key (*w->drumsView, QKeySequence::Paste);
    ft::check (! cellAt (*w, 16, 4).empty() && ! cellAt (*w, 20, 4).empty() && cellAt (*w, 18, 4).empty(), "colle sur Open HH mesure 2");
    ft::check (cellAt (*w, 20, 4).note == w->state.padNote (0, 4), "la note est celle du pad Open HH");
    drag (*w->drumsView, 4, 16, 4, 23);
    key (*w->drumsView, QKeySequence (Qt::Key_Delete));
    ft::check (cellAt (*w, 16, 4).empty() && cellAt (*w, 20, 4).empty(), "Suppr : le cadre est vide");

    ft::section ("5. 1 bar / All (D1c) : All = 4 mesures au plus ; FOLLOW suit la mesure qui joue (4a)");
    w->lengthBox->setValue (128);
    w->drumsSetBar (0);
    ft::check (w->drumsView->shownSteps() == 16, "1 bar : 16 pas");
    w->drumsAll->setChecked (true);
    ft::check (w->drumsView->shownSteps() == 64 && w->drumsView->firstStep() == 0, "All : 64 pas (4 mesures)");
    ft::check (w->drumsBarButtons[0]->isVisible() && w->drumsBarButtons[4]->isVisible() && ! w->drumsBarButtons[1]->isVisible(), "All : boutons 1-4, 5-8");
    w->drumsSetBar (5);
    ft::check (w->drumsView->firstStep() == 64, "mesures 5-8");
    w->drumsAll->setChecked (false);
    w->viewFollow = true;
    emit w->transport->row (36);
    ft::wait (20);
    ft::check (w->drumsView->currentBar() == 2, QString ("FOLLOW : la mesure 3 qui joue (%1)").arg (w->drumsView->currentBar() + 1));
    w->viewFollow = false;
    emit w->transport->row (70);
    ft::check (w->drumsView->currentBar() == 2, "FOLLOW coupe : la mesure ne bouge pas");
    w->viewFollow = true;
    w->lengthBox->setValue (32);
    w->drumsSetBar (0);
    w->grab().save ("drums1_tab.png");

    ft::section ("6. Maschine : MACRO = DRUMS (D2a) ; pads = pas de la ligne choisie ; 4D ; < >");
    w->showLeftTab (1);
    ft::press (*w, "step");
    ft::check (w->stepMode, "STEP marche");
    ft::press (*w, "macro");
    ft::check (w->maschineMode == MainWindow::ModeDrums && ! w->stepMode, "MACRO : mode DRUMS (STEP s'arrete)");
    ft::check (w->currentView() == 8, "l'ordinateur montre l'onglet Drums");
    w->drumsView->selectedPad = 1;
    w->onMaschineButton ("nav_down", true);
    ft::check (w->drumsView->selectedPad == 2, "4D bas : Snare");
    emit w->maschine->jog (1);
    ft::wait (20);
    ft::check (w->drumsView->selectedPad == 3, "4D tourne : Closed HH");
    for (int s = 0; s < 16; ++s)
        w->sequencer.setCell (0, s, 2, {});
    w->maschinePad (13, 100, true);                   // pad 13 (en haut a gauche) = pas 1
    w->maschinePad (13, 0, false);
    ft::wait (30);
    ft::check (! cellAt (*w, 0, 3).empty() && cellAt (*w, 0, 3).velocity == 100, "pad 13 : Closed HH pas 1");
    w->maschinePad (4, 100, true);                    // pad 4 (en bas a droite) = pas 16
    w->maschinePad (4, 0, false);
    ft::wait (30);
    ft::check (! cellAt (*w, 15, 3).empty(), "pad 4 : pas 16");
    ft::shift (*w, true);
    w->maschinePad (14, 100, true);
    w->maschinePad (14, 0, false);
    ft::wait (30);
    ft::shift (*w, false);
    ft::check (cellAt (*w, 1, 3).velocity == 127, "Shift + pad 14 : pas 2 accentue");
    ft::press (*w, "nav_next");
    ft::check (w->drumsView->currentBar() == 1, "> : mesure 2");
    w->maschinePad (13, 100, true);
    w->maschinePad (13, 0, false);
    ft::wait (30);
    ft::check (! cellAt (*w, 16, 3).empty(), "pad 13 en mesure 2 : pas 17");
    ft::press (*w, "nav_prev");
    ft::screens (*w).save ("drums1_maschine.png");
    fuzzy::control::Mk3Lights kept;                  // comme la Maschine : un seul jeu de voyants, garde
    const auto macroLight = [&w, &kept]
    {
        w->maschine->paintLights (kept);
        const auto c = kept.calibration().lights.find ("macro");
        return c == kept.calibration().lights.end() ? -1 : (int) kept.buttonFrame()[1 + (size_t) c->second.slot];
    };
    const int inMode = macroLight();
    ft::press (*w, "macro");
    ft::check (w->maschineMode == MainWindow::ModeNone && w->currentView() == 1, "2e MACRO : sortie, retour a la vue d'avant");
    const int outMode = macroLight();                // Drums 1a : eteint ; Drums 1b (demande du 20/12) : demi-lumiere
    ft::check (inMode > 0 && outMode > 0 && outMode < inMode, QString ("voyant MACRO : vif en DRUMS (%1), demi-lumiere en sortant (%2)").arg (inMode).arg (outMode));

    ft::section ("7. Groupe change : la grille suit");
    w->state.group = 1;
    w->refreshAll();
    ft::check (w->drumsLength->value() == w->sequencer.patternLength (1) && w->drumsVolume->value() == w->state.groupVolume[1], "groupe B : sa longueur, son volume");

    ft::section ("8. Disposition enregistree avant la Drums 1 : l'onglet vient apres le Piano Roll ; ferme : il reste ferme");
    const auto order = [] (MainWindow& win)
    {
        QStringList names;
        if (QTabBar* bar = ft::topTabs (win))
            for (int i = 0; i < bar->count(); ++i)
                names << bar->tabText (i).remove ('&');
        return names;
    };
    w->removeDockWidget (w->drumsDock);              // une disposition qui ne connait pas Drums
    QSettings().setValue ("windowState", w->saveState (kLayoutVersion));
    QSettings().remove ("layout/drumsPlaced");
    w.reset();
    auto w2 = ft::makeWindow (false);
    QStringList names = order (*w2);
    ft::check (names.value (0) == "Piano Roll" && names.value (1) == "Drums" && names.value (2) == "Patterns", "ordre : " + names.join (", "));
    w2->drumsDock->close();                          // l'utilisateur ferme l'onglet
    ft::wait (30);
    QSettings().setValue ("windowState", w2->saveState (kLayoutVersion));
    w2.reset();
    auto w3 = ft::makeWindow (false);
    ft::check (! w3->drumsDock->isVisible() && ! order (*w3).contains ("Drums"), "ferme par l'utilisateur : il ne revient pas tout seul");
})
