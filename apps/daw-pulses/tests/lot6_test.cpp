// Lot 6 (09/12) : decaler les notes des pads du groupe (Pad mode). Par groupe, garde dans le projet ;
// plugins, instruments et synthe melodique suivent ; samples simples et batterie de synthese non.
// Maschine Pad mode : < > = demi-ton, Shift + < > = octave. (Le bouton « Notes » des Pads a ete retire
// le 09/12 ; la root est sur la 1re ligne de l'onglet Keyboard, avec « Root : ».)
#include <QJsonDocument>
#include <QJsonObject>
#include "harness.h"

FT_TEST_MAIN ("lot6_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    ft::wait (100);

    ft::section ("Pas de bouton « Notes » dans les Pads");
    ft::check (ft::findButton (*w->padsDock, "Notes 0") == nullptr && w->padNotesButton == nullptr, "pas de bouton Notes");

    ft::section ("Maschine, Pad mode : < > et Shift + < >");
    ft::press (*w, "nav_next");
    ft::press (*w, "nav_next");
    ft::check (w->state.padShift[0] == 2, QString ("> deux fois : +2 (%1)").arg (w->state.padShift[0].load()));
    ft::shift (*w, true);
    ft::press (*w, "nav_prev");
    ft::shift (*w, false);
    ft::check (w->state.padShift[0] == -10, QString ("Shift + < : -10 (%1)").arg (w->state.padShift[0].load()));
    ft::check (w->state.padShift[1] == 0, "groupe B : 0");

    ft::section ("Quels sons suivent");
    ft::check (w->state.padNote (0, 5) == session::defaultNote (5) - 10, "son 5 (synthe melodique) : decale");
    ft::check (w->state.padNote (0, 1) == session::defaultNote (1), "son 1 (grosse caisse de synthese) : pas decale");
    w->state.samples[(size_t) w->state.index (0, 6)] = "/x/piano.wav";
    ft::check (w->state.padNote (0, 6) == session::defaultNote (6), "sample simple : pas decale");
    w->state.samples[(size_t) w->state.index (0, 7)] = "/x/A-07.fzplugin";
    ft::check (w->state.padNote (0, 7) == session::defaultNote (7) - 10, "plugin : decale");
    w->state.samples[(size_t) w->state.index (0, 8)] = "/x/piano.sfz";
    ft::check (w->state.padNote (0, 8) == session::defaultNote (8) - 10, "instrument SFZ : decale");
    w->state.samples[(size_t) w->state.index (0, 6)].clear();
    w->state.samples[(size_t) w->state.index (0, 7)].clear();
    w->state.samples[(size_t) w->state.index (0, 8)].clear();

    ft::section ("Un pad joue et enregistre la note decalee");
    fake.clear();
    ft::pad (*w, 5, true, 100, 60);
    ft::pad (*w, 5, false, 100, 60);
    int sent = -1;
    for (const auto& m : fake.only ("/fuzzy/proto/hit"))
        if (m.arg (0) == 5)
            sent = m.args.value (2).toInt();
    ft::check (sent == w->state.pitched (0, 5, session::defaultNote (5) - 10), QString ("note envoyee %1").arg (sent));
    fake.clear();
    ft::pad (*w, 1, true, 100, 60);
    ft::pad (*w, 1, false, 100, 60);
    for (const auto& m : fake.only ("/fuzzy/proto/hit"))
        if (m.arg (0) == 1)
            sent = m.args.value (2).toInt();
    ft::check (sent == w->state.pitched (0, 1, session::defaultNote (1)), QString ("grosse caisse : note %1 (pas decalee)").arg (sent));
    w->selectSound (5);
    ft::press (*w, "step");
    ft::pad (*w, 13, true, 100, 60);
    ft::pad (*w, 13, false);
    ft::press (*w, "step");
    ft::check (w->sequencer.pattern (0).rows[0][4].note == session::defaultNote (5) - 10, "STEP : le pas a la note decalee");

    ft::section ("Garde dans le projet ; groupe B sans cle");
    {
        Project p;
        p.fromApp (w->sequencer, w->state, 120);
        const QJsonObject groups = QJsonDocument::fromJson (p.text()).object()["groups"].toObject();
        ft::check (groups["A"].toObject()["pad_shift"].toInt (99) == -10, "A : pad_shift -10");
        ft::check (! groups["B"].toObject().contains ("pad_shift"), "B : pas de cle");
        session::State st2;
        seq::Sequencer sq2;
        int bpm = 0;
        p.toApp (sq2, st2, bpm);
        ft::check (st2.padShift[0] == -10 && st2.padShift[1] == 0, "relu : -10 et 0");
    }

    ft::section ("Chaque groupe garde le sien");
    w->setPadShift (12);
    w->selectGroup (1);
    ft::wait (40);
    ft::check (w->state.padShift[1] == 0, "groupe B : 0");
    w->selectGroup (0);
    ft::wait (40);
    ft::check (w->state.padShift[0] == 12, "groupe A : +12");

    ft::section ("Onglet Keyboard : « Root : » sur la 1re ligne, juste a gauche de l'octave");
    QLabel* rootLabel = nullptr;
    for (auto* l : w->findChildren<QLabel*>())
        if (l->text() == "Root :")
            rootLabel = l;
    ft::check (rootLabel != nullptr, "legende « Root : »");
    if (rootLabel && w->rootCombo)
    {
        const QPoint r = w->rootCombo->mapTo (w.get(), QPoint (0, 0)), o = w->octaveSpin->mapTo (w.get(), QPoint (0, 0));
        const QPoint l = rootLabel->mapTo (w.get(), QPoint (0, 0));
        ft::check (std::abs (r.y() - o.y()) < 8 && l.x() < r.x() && r.x() < o.x(), "Root : puis la case, puis Octave, sur la meme ligne");
    }
    if (QTabBar* left = [&] { for (auto* b : w->findChildren<QTabBar*>()) for (int i = 0; i < b->count(); ++i) if (b->tabText (i).remove ('&') == "Keyboard") return b; return (QTabBar*) nullptr; }())
        for (int i = 0; i < left->count(); ++i)
            if (left->tabText (i).remove ('&') == "Keyboard")
                left->setCurrentIndex (i);
    ft::wait (150);
    for (auto* d : w->findChildren<QDockWidget*>())
        if (d->objectName() == "keyboardTabDock")
            d->grab().save ("lot6_keyboard_tab.png");

    ft::section ("Keyboard : < > ne decale pas les pads");
    w->setPadKeyboard (true);
    ft::press (*w, "nav_next");
    ft::check (w->state.padShift[0] == 12, "toujours +12");
    w->setPadKeyboard (false);
})
