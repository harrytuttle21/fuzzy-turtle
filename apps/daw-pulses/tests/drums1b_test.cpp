// Drums 1b (20/12) : encodeurs moins rapides (K1a, K2a), voyant MACRO en demi-lumiere, cadenas et clic droit
// de l'onglet Drums (V1a, R1a), un seul bouton FOLLOW dans la barre du haut, Drums dans le menu View.
#include "harness.h"
#include "drums_view.h"

#include <QMenuBar>

namespace
{
using S = session::State;

seq::Cell cellAt (MainWindow& w, int step, int pad) { return w.sequencer.pattern (w.state.group).rows[(size_t) step][(size_t) (pad - 1)]; }

int lightOf (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : (int) l.buttonFrame()[1 + (size_t) c->second.slot];
}
}

FT_TEST_MAIN ("drums1b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    const size_t i1 = (size_t) S::index (0, 1);

    ft::section ("K. Encodeurs : un tour (~1000 crans) = toute la plage ; Shift plus fin ; Pitch 20 crans par demi-ton");
    w->multiDock->close();                           // pas Multi Audio (ses encodeurs reglent ses pistes)
    ft::wait (30);
    w->setEncoderSpeed (0, 2);                       // A1 : Fast = la vitesse de la Drums 1b (Normal : 2 fois plus lent)
    w->state.sound = 1;
    w->state.soundVolume[i1] = 0;
    w->soundKnob (1, 7);
    ft::check (w->state.soundVolume[i1] == 0, "7 crans : rien encore (avant : +7)");
    w->soundKnob (1, 1);
    ft::check (w->state.soundVolume[i1] == 1, "8 crans : +1");
    for (int k = 0; k < 125; ++k)
        w->soundKnob (1, 8);
    ft::check (w->state.soundVolume[i1] == 126, QString ("un tour (1008 crans) : 126 (%1)").arg (w->state.soundVolume[i1].load()));
    ft::shift (*w, true);
    w->soundKnob (1, -32);
    ft::shift (*w, false);
    ft::check (w->state.soundVolume[i1] == 125, "Shift : 32 crans pour 1 (A1 : 4 fois plus fin ; avant : 24)");
    w->state.soundPitch[i1] = 64;
    w->soundKnob (3, 19);
    ft::check (w->state.soundPitch[i1] == 64, "Pitch : 19 crans, rien");
    w->soundKnob (3, 1);
    ft::check (w->state.soundPitch[i1] == 65, "Pitch : 20 crans = 1 demi-ton");
    w->soundKnob (1, 5);
    w->soundKnob (1, -8);
    ft::check (w->state.soundVolume[i1] == 124, "changement de sens : pas de retard");
    ft::press (*w, "plug_in");
    ft::check (w->maschineMode == MainWindow::ModePlugin, "PLUG-IN");
    w->state.soundCutoff[i1] = 64;
    w->soundKnob (4, 80);
    ft::check (w->state.soundCutoff[i1] == 74, "PLUG-IN, Cutoff : 80 crans = +10");
    ft::press (*w, "plug_in");
    ft::press (*w, "mixer");
    std::atomic<int>* fader = w->mixerValue (0);
    if (fader)
        *fader = 64;
    const int before = fader ? fader->load() : -1;
    w->soundKnob (1, -16);
    ft::check (fader && fader->load() == before - 2, QString ("MIXER : 16 crans = -2 (%1 -> %2)").arg (before).arg (fader ? fader->load() : -1));
    ft::press (*w, "mixer");
    w->setEncoderSpeed (0, 1);

    ft::section ("Voyant MACRO : demi-lumiere hors du mode, vif dedans");
    const int dim = lightOf (*w, "macro");
    ft::press (*w, "macro");
    const int bright = lightOf (*w, "macro");
    ft::press (*w, "macro");
    ft::check (dim > 0 && bright > dim && lightOf (*w, "macro") == dim, QString ("MACRO : %1 / %2").arg (dim).arg (bright));

    ft::section ("Cadenas (V1a) : la souris ne change rien, les pads de la Maschine si");
    w->showLeftTab (8);
    w->lengthBox->setValue (16);
    w->drumsSetBar (0);
    w->drumsEditButton->setChecked (false);
    ft::check (w->drumsLocked() && ! QSettings().value ("drums/edit").toBool(), "ferme, retenu");
    emit w->drumsView->stepClicked (1, 0, false);
    ft::check (cellAt (*w, 0, 1).empty(), "clic : rien");
    w->drumsClip = { { 0, 0, seq::Cell { 36, 100, 1, 0 } } };
    w->drumsView->anchorPad = 2;
    w->drumsView->anchorStep = 0;
    w->drumsPaste();
    ft::check (cellAt (*w, 0, 2).empty(), "coller : rien");
    ft::press (*w, "macro");
    w->drumsView->selectedPad = 1;
    w->maschinePad (13, 100, true);
    w->maschinePad (13, 0, false);
    ft::wait (30);
    ft::check (! cellAt (*w, 0, 1).empty(), "pad de la Maschine : le pas s'ecrit");
    ft::press (*w, "macro");
    w->drumsEditButton->setChecked (true);

    ft::section ("Clic droit (R1a) : Fill / Clear sur la mesure affichee, Accent");
    w->lengthBox->setValue (32);
    w->drumsSetBar (0);
    w->drumsFill (3, 2);
    int n = 0;
    for (int s = 0; s < 32; ++s)
        n += cellAt (*w, s, 3).empty() ? 0 : 1;
    ft::check (n == 8 && ! cellAt (*w, 2, 3).empty() && cellAt (*w, 1, 3).empty() && cellAt (*w, 16, 3).empty(), "Fill 1 sur 2 : 8 pas, mesure 1 seulement");
    w->drumsView->selPad0 = w->drumsView->selPad1 = 3;
    w->drumsView->selStep0 = 0;
    w->drumsView->selStep1 = 7;
    w->drumsAccent (true);
    ft::check (cellAt (*w, 0, 3).velocity == 127 && cellAt (*w, 6, 3).velocity == 127 && cellAt (*w, 8, 3).velocity == 100, "Accent sur la selection");
    w->undo (false);
    ft::check (cellAt (*w, 0, 3).velocity == 100, "Annuler");
    w->drumsFill (3, 0);
    ft::check (cellAt (*w, 0, 3).empty() && cellAt (*w, 2, 3).empty(), "Clear : la ligne de la mesure");

    ft::section ("FOLLOW : un seul bouton, dans la barre du haut ; Drums dans le menu View");
    int follows = 0;
    for (auto* b : w->findChildren<QPushButton*>())
        if (b->text().remove ('&').compare ("Follow", Qt::CaseInsensitive) == 0)
            ++follows;
    ft::check (follows == 1 && w->followButton && w->followButton->text() == "FOLLOW", QString ("un seul bouton Follow (%1)").arg (follows));
    w->followButton->click();
    ft::check (w->viewFollow == w->followButton->isChecked() && w->tracker->follow == w->viewFollow && w->songView->follow == w->viewFollow, "toutes les vues suivent le bouton");
    ft::press (*w, "follow");
    ft::check (w->followButton->isChecked() == w->viewFollow, "FOLLOW de la Maschine : le bouton suit");
    bool drumsInView = false;
    for (QAction* m : w->menuBar()->actions())
        if (m->text().remove ('&') == "View" && m->menu())
        {
            emit m->menu()->aboutToShow();
            for (QAction* a : m->menu()->actions())
                drumsInView = drumsInView || a->text().remove ('&') == "Drums";
        }
    ft::check (drumsInView, "menu View : Drums");
})
