// V6y14 (15/12) : Import Group garde les 6 modes (Loop SP, Audio et Audio SP redevenaient Loop) ;
// couleur de groupe personnalisee : la bonne lumiere sur la Maschine.
#include "harness.h"

FT_TEST_MAIN ("v6y14_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    QTemporaryDir d;

    ft::section ("1. Import Group : les modes");
    for (int m = 0; m < session::State::kPlayModes; ++m)
        st.playMode[(size_t) m] = m;
    ft::check (w->exportGroupTo (d.path() + "/A.fzgroup", false), "groupe A exporte");
    QFile f (d.path() + "/A.fzgroup");
    f.open (QIODevice::ReadOnly);
    QJsonObject doc = QJsonDocument::fromJson (f.readAll()).object();
    w->selectGroup (1);
    const size_t b = (size_t) session::State::index (1, 1);
    st.playMode[b] = session::State::LoopSP;         // une boucle SP tourne dans le groupe remplace
    st.spLatched[b] = true;
    st.spNote[b] = 60;
    fake.clear();
    w->importGroupFrom (f.fileName(), doc);
    ft::wait (60);
    const QStringList names { "One-shot", "Gate", "Loop", "Loop SP", "Audio", "Audio SP" };
    for (int m = 0; m < session::State::kPlayModes; ++m)
        ft::check (st.playMode[b + (size_t) m] == m, names[m] + " garde");
    ft::check (fake.count ("/fuzzy/proto/off") == 1 && ! st.anySpLatched(), "la boucle du son remplace s'arrete");
    w->undo (false);
    ft::check (st.playMode[b] == session::State::LoopSP, "annuler");
    QJsonObject sounds = doc["sounds"].toObject();
    QJsonObject one = sounds["1"].toObject();
    one["mode"] = 42;
    sounds["1"] = one;
    doc["sounds"] = sounds;
    w->importGroupFrom (f.fileName(), doc);
    ft::check (st.playMode[b] >= 0 && st.playMode[b] < session::State::kPlayModes, "mode inconnu dans le fichier : borne");

    ft::section ("2. Lumiere des groupes personnalises");
    auto& own = session::customGroupColors();
    for (int k = 0; k < 8; ++k)
    {
        own[0] = session::kGroupColors[(size_t) k];
        ft::check (session::groupHue (0) == session::kGroupHues[(size_t) k], QString ("couleur d'usine %1 choisie a la main : meme lumiere").arg (k + 1));
    }
    own[0] = QColor::fromHsv (325, 255, 255);
    ft::check (session::groupHue (0) == 14, "fuchsia : rose (avant : blanc)");
    own[0] = QColor (0, 220, 110);
    ft::check (session::groupHue (0) == 7, "vert : vert");
    own[0] = QColor (210, 210, 210);
    ft::check (session::groupHue (0) == fuzzy::control::kWhiteHue, "gris clair : blanc");
    own[0] = QColor();
    ft::check (session::groupHue (0) == session::kGroupHues[0], "Reset : couleur d'usine");
    w->maschine->updateLights();
})
