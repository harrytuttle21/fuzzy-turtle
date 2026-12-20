// RC5a (18/12) : noms de groupes de 16 lettres ; mode MIXER de la Maschine (comme le pilote)
#include "harness.h"

FT_TEST_MAIN ("rc5a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    using S = session::State;

    ft::section ("1. Noms de groupes : 16 lettres");
    ft::typeInNextNameBox ("Polawind Lead 01xyz");
    w->renameGroup (0);
    ft::wait (100);
    ft::check (w->state.groupLabel[0] == "Polawind Lead 01", "coupe a 16 : " + w->state.groupLabel[0]);
    QPushButton* nameButton = nullptr;
    for (auto* b : w->groupColDock->findChildren<QPushButton*>())
        if (b->text().startsWith ("A Polawind"))
            nameButton = b;
    ft::check (nameButton && nameButton->text() == "A Polawind Lead 01", "colonne Groups : nom entier");
    if (nameButton)
    {
        w->resizeDocks ({ w->groupColDock }, { 360 }, Qt::Horizontal);
        ft::wait (100);
        ft::check (nameButton->width() >= nameButton->fontMetrics().horizontalAdvance (nameButton->text()), "colonne elargie : le nom tient");
        w->groupColDock->grab().save ("rc5a_column.png");
    }
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    {
        S st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (st.groupLabel[0] == "Polawind Lead 01", "enregistre et relu : " + st.groupLabel[0]);
    }
    w->nameEdit = MainWindow::NameGroup;
    ft::check (w->nameLength() == 16, "editeur de la Maschine : 16");
    w->nameEdit = MainWindow::NameNone;

    ft::section ("2. MIXER (Pad mode : les sons)");
    w->showLeftTab (2);
    ft::wait (50);
    const int view = w->currentView();
    ft::press (*w, "mixer");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeMixer && ! w->mixerGroups(), "mode MIXER, les sons");
    ft::check (! w->soundMixDock->visibleRegion().isEmpty(), "l'onglet Mix Sounds devant");
    const size_t s1 = (size_t) S::index (0, 1);
    const int v1 = w->state.soundVolume[s1];
    w->soundKnob (1, -10 * 8);
    ft::check (w->state.soundVolume[s1] == v1 - 10, "encodeur 1 : volume du son 1");
    w->soundKnob (8, 5 * 8);
    ft::check (w->state.soundVolume[(size_t) S::index (0, 8)] == 105, "encodeur 8 : son 8");
    ft::press (*w, "nav_next");
    w->soundKnob (1, 3 * 8);
    ft::check (w->state.soundVolume[(size_t) S::index (0, 9)] == 103, "page 2 : son 9");
    ft::press (*w, "screen_4");
    w->soundKnob (1, -4 * 8);
    ft::check (w->mixPan && w->state.soundPan[(size_t) S::index (0, 9)] == 60, "4 PAN : pan du son 9");
    ft::screens (*w).save ("rc5a_pan.png");
    ft::press (*w, "screen_4");
    ft::press (*w, "nav_prev");

    ft::section ("3. 7 GROUPS");
    ft::press (*w, "screen_7");
    ft::wait (50);
    ft::check (w->mixerGroups() && ! w->mixerDock->visibleRegion().isEmpty(), "les groupes, l'onglet Mixer devant");
    const int vb = w->state.groupVolume[1];
    w->soundKnob (2, -20 * 8);
    ft::check (w->state.groupVolume[1] == vb - 20, "encodeur 2 : groupe B");
    w->state.groupMute[2] = true;
    ft::screens (*w).save ("rc5a_groups.png");
    w->state.groupMute[2] = false;
    ft::pad (*w, 1, true);
    ft::pad (*w, 1, false);
    ft::check (w->maschineMode == MainWindow::ModeMixer, "les pads jouent, le mode reste");

    ft::section ("4. Sortir");
    ft::press (*w, "mixer");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeNone && w->currentView() == view, "MIXER 2e appui : retour a la vue d'avant");
    ft::press (*w, "mixer");
    ft::check (w->mixerGroups(), "le choix GROUPS est garde");
    ft::press (*w, "screen_3");
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeTracker && w->currentView() == 5, "3 TRACKER : la vue tracker (RC5t), l'onglet Tracker");
    ft::press (*w, "mixer");
    ft::press (*w, "keyboard");
    ft::check (w->maschineMode == MainWindow::ModeNone, "KEYBOARD : sort du mixeur");
    ft::check (! w->mixerKnob (0, 1), "hors du mode : les encodeurs ont leur travail");
})
