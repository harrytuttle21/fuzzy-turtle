// Drums 1a (19/12) : ecrans DRUMS de la Maschine sur 32 pas (8 sons, 2 mesures, choix A1a A2a A3a), bouton Roles
// par groupe dans le projet (B1a), voyant MACRO (C, dans drums1_test), groupes vides en gris (E1c).
#include "harness.h"
#include "drums_view.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace
{
using S = session::State;

seq::Cell cellAt (MainWindow& w, int step, int pad) { return w.sequencer.pattern (w.state.group).rows[(size_t) step][(size_t) (pad - 1)]; }

void pressPad (MainWindow& w, int pad)
{
    w.maschinePad (pad, 100, true);
    w.maschinePad (pad, 0, false);
    ft::wait (30);
}

int groupLight (MainWindow& w, int i)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    return l.buttonFrame()[1 + (size_t) (l.calibration().groupSlot + i)];   // index de couleur de la palette
}
}

FT_TEST_MAIN ("drums1a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->lengthBox->setValue (64);

    ft::section ("A. MACRO : 32 STEPS par defaut ; 8 sons ; encodeur 1 et 4D : sons 1-8 / 9-16 (A1a)");
    ft::press (*w, "macro");
    ft::check (w->maschineMode == MainWindow::ModeDrums && w->drumsWide, "32 STEPS au depart");
    w->drumsView->selectedPad = 1;
    w->soundKnob (1, 12);
    ft::check (w->drumsView->selectedPad == 9, "encodeur 1 a droite : sons 9-16 (ligne 9)");
    w->soundKnob (1, -12);
    ft::check (w->drumsView->selectedPad == 1, "encodeur 1 a gauche : sons 1-8");
    w->drumsView->selectedPad = 8;
    w->onMaschineButton ("nav_down", true);
    ft::check (w->drumsView->selectedPad == 9, "4D de 8 a 9 : la page suit");
    w->drumsView->selectedPad = 1;

    ft::section ("A2a. Pads = la mesure du curseur ; < > d'une mesure ; la paire de mesures suit");
    w->drumsSetBar (0);
    w->sequencer.setCell (0, 16, 0, { w->state.padNote (0, 1), 127, 1, 0 });   // Kick, 1er pas de la mesure 2 (accent)
    ft::press (*w, "nav_next");
    ft::check (w->drumsView->currentBar() == 1, "> : mesure 2");
    pressPad (*w, 14);                               // pas 2 de la mesure 2
    ft::check (! cellAt (*w, 17, 1).empty(), "pad 14 : pas 18 (mesure 2)");
    fuzzy::control::Canvas left, right;
    w->mainScreenPainter (left, right);
    const auto cellRgb = [] (const fuzzy::control::Canvas& c, int k, int row, int x0)
    {
        const auto p = c.at (x0 + k * 22 + (k / 4) * 2 + 9, 33 + row * 29 + 12);
        return QColor (p.r, p.g, p.b);
    };
    const QColor accentCell = cellRgb (right, 0, 0, 4), emptyCell = cellRgb (right, 4, 0, 4);
    ft::check (accentCell.lightness() > emptyCell.lightness() + 40, QString ("ecran droit : pas 17 du Kick allume (%1 / %2)").arg (accentCell.name(), emptyCell.name()));
    ft::check (cellRgb (left, 0, 0, 116).lightness() < accentCell.lightness(), "ecran gauche : la mesure 1 (pas 1 vide)");
    ft::screens (*w).save ("drums1a_32steps.png");
    ft::press (*w, "nav_next");
    ft::press (*w, "nav_next");
    ft::check (w->drumsView->currentBar() == 3, "mesure 4 : paire 3-4");
    pressPad (*w, 13);
    ft::check (! cellAt (*w, 48, 1).empty(), "pad 13 en mesure 4 : pas 49");

    ft::section ("A3a. Bouton 1 : 32 STEPS <-> 16 SOUNDS, retenu");
    ft::press (*w, "screen_1");
    ft::check (! w->drumsWide && ! QSettings().value ("drums/wide", true).toBool(), "16 SOUNDS, retenu");
    ft::screens (*w).save ("drums1a_16sounds.png");
    ft::press (*w, "macro");
    ft::press (*w, "macro");
    ft::check (! w->drumsWide, "MACRO plus tard : 16 SOUNDS (le dernier choix)");
    ft::press (*w, "screen_1");
    ft::check (w->drumsWide, "de nouveau 32 STEPS");
    ft::press (*w, "macro");

    ft::section ("B1a. Bouton Roles : par groupe, dans le projet ; le pilote garde la cle");
    ft::check (w->drumsRolesButton && ! w->drumsRolesButton->isChecked(), "roles caches au depart (Song 2a, 25/12 ; avant : montres)");
    w->drumsRolesButton->setChecked (true);
    ft::check (w->state.groupPads[0].roles && w->drumsRowName (1, false) == "Kick", "allume : les roles");
    w->state.groupPads[1].roles = true;
    w->state.soundLabel[(size_t) S::index (0, 1)] = "Bell Loop";
    w->drumsRolesButton->setChecked (false);
    ft::check (! w->state.groupPads[0].roles && w->drumsRowName (1, false) == "Bell Loop", "roles caches : le nom du son");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    const QJsonObject groups = QJsonDocument::fromJson (w->project.text()).object()["groups"].toObject();
    const QJsonObject ga = groups["A"].toObject();
    ft::check (ga.contains ("drum_roles") && ! ga["drum_roles"].toBool (true), "projet : groupe A drum_roles = false");
    ft::check (! groups["B"].toObject().contains ("drum_roles"), "groupe B : pas de cle (roles montres)");
    {
        S st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (! st.groupPads[0].roles && st.groupPads[1].roles, "relu : A cache, B montre");
    }
    w->state.group = 1;
    w->refreshAll();
    ft::check (w->drumsRolesButton->isChecked(), "groupe B : le bouton suit le groupe");
    w->state.group = 0;
    w->refreshAll();
    ft::check (! w->drumsRolesButton->isChecked(), "groupe A : bouton eteint");
    w->drumsView->grab().save ("drums1a_no_roles.png");
    w->drumsRolesButton->setChecked (true);

    ft::section ("E1c. Groupes vides : gris transparent (colonne, bloc), blanc sur la Maschine");
    ft::wait (700);                                  // le releve des 500 ms
    ft::check (! w->groupEmpty (0) && w->groupEmpty (1), "A a des sons ; B est vide");
    ft::check (w->groupButtons[1]->styleSheet().contains ("transparent") && ! w->groupButtons[0]->styleSheet().contains ("transparent"),
               "bloc Groups : B en gris transparent, A en couleur");
    const int lightB = groupLight (*w, 1);
    w->sequencer.setCell (1, 0, 0, { 36, 100, 1, 0 });   // une note dans B
    ft::wait (700);
    ft::check (! w->groupEmpty (1) && ! w->groupButtons[1]->styleSheet().contains ("transparent"), "une note dans B : en couleur");
    ft::check (groupLight (*w, 1) != lightB, "Maschine : le voyant de B change (blanc -> couleur)");
    w->sequencer.setCell (1, 0, 0, {});
    w->state.hasInstrument[(size_t) S::index (1, 3)] = true;
    ft::wait (700);
    ft::check (! w->groupEmpty (1), "un son dans B : pas vide");
    w->grab().save ("drums1a_groups.png");
})
