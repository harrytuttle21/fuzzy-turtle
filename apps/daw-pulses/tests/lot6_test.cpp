// Lot 6 (09/12) : decaler les notes des pads du groupe (Pad mode). Par groupe, garde dans le projet ;
// plugins, instruments et synthe melodique suivent ; samples simples et batterie de synthese non.
// Bouton « Notes +0 » en haut des Pads ; Maschine Pad mode : < > = demi-ton, Shift + < > = octave.
#include <QJsonDocument>
#include <QJsonObject>
#include "harness.h"

FT_TEST_MAIN ("lot6_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    ft::wait (100);

    ft::section ("Bouton « Notes » en haut des Pads");
    ft::check (w->padNotesButton && w->padNotesButton->isVisible(), "bouton visible");
    ft::check (w->padNotesButton->text() == "Notes 0", "au depart : « " + w->padNotesButton->text() + " »");

    ft::section ("Maschine, Pad mode : < > et Shift + < >");
    ft::press (*w, "nav_next");
    ft::press (*w, "nav_next");
    ft::check (w->state.padShift[0] == 2, QString ("> deux fois : +2 (%1)").arg (w->state.padShift[0].load()));
    ft::shift (*w, true);
    ft::press (*w, "nav_prev");
    ft::shift (*w, false);
    ft::check (w->state.padShift[0] == -10, QString ("Shift + < : -10 (%1)").arg (w->state.padShift[0].load()));
    ft::check (w->padNotesButton->text() == "Notes -10", "bouton : « " + w->padNotesButton->text() + " »");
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

    ft::section ("Menu du bouton : Reset");
    { static QStringList t; ft::readMenuAndPick (&t, "Reset (0)"); }
    w->padNotesButton->click();
    ft::wait (60);
    ft::check (w->state.padShift[0] == 0 && w->padNotesButton->text() == "Notes 0", "Reset : 0");
    { static QStringList t; ft::readMenuAndPick (&t, "Octave +1"); }
    w->padNotesButton->click();
    ft::wait (60);
    ft::check (w->state.padShift[0] == 12, "Octave +1 : +12");
    w->grab (w->padsDock->geometry()).save ("lot6_pads.png");
    w->selectGroup (1);
    ft::wait (40);
    ft::check (w->padNotesButton->text() == "Notes 0", "groupe B choisi : le bouton suit (0)");
    w->selectGroup (0);
    ft::wait (40);
    ft::check (w->padNotesButton->text() == "Notes +12", "retour A : +12");

    ft::section ("Keyboard : < > ne decale pas les pads");
    w->setPadKeyboard (true);
    ft::press (*w, "nav_next");
    ft::check (w->state.padShift[0] == 12, "toujours +12");
    w->setPadKeyboard (false);
})
