// POLY1 (28/12) : polyphonie de depart 16 ; un ancien projet (sans cle) garde 4 ; pads vides, enregistrer et relire, Reset, copie d'un son.
#include "harness.h"
#include "project.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

FT_TEST_MAIN ("poly1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto at = [&] (int g, int s) { return (size_t) st.index (g, s); };
    const auto json = [] (const QString& p) { QFile f (p); f.open (QIODevice::ReadOnly); return QJsonDocument::fromJson (f.readAll()).object(); };
    const auto sound = [&] (const QString& p, const char* g, int s) { return json (p)["groups"].toObject()[g].toObject()["sounds"].toObject()[QString::number (s)].toObject(); };
    const auto put = [] (const QString& p, const QByteArray& t) { QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (t); };

    ft::section ("1. Nouveau projet");
    w->newProject();
    ft::wait (50);
    bool all = true;
    for (int g = 0; g < session::kGroups; ++g) for (int s = 1; s <= 16; ++s) all &= st.poly (g, s) == 16;
    ft::check (all, "les 256 sons a 16");
    w->selectSound (3);
    w->refreshAll();
    ft::check (w->polyBox->value() == 16, "la case de l'onglet Sound aussi");

    ft::section ("2. Enregistrer et relire");
    const QString wav = tmp.path() + "/a.wav";
    put (wav, "RIFF");
    QString one = tmp.path() + "/One.fuzzy/project.json";
    put (one, "{}");
    st.samples[at (0, 5)] = wav;
    st.samples[at (1, 1)] = wav;
    st.samples[at (1, 2)] = wav;
    st.soundPoly[at (1, 1)] = 4;
    st.soundPoly[at (1, 3)] = 2;                     // un pad vide, regle a la main
    w->project.file = one;
    w->project.name = "One";
    ft::check (w->saveProject(), "enregistre");
    one = w->project.file;
    ft::check (sound (one, "A", 5)["polyphony"].toInt() == 16 && ! sound (one, "B", 1).contains ("polyphony") && sound (one, "B", 2)["polyphony"].toInt() == 16, "16 est ecrit, 4 non : une ancienne appli et le pilote lisent la meme chose");
    ft::check (! sound (one, "C", 1).contains ("polyphony") && ! sound (one, "J", 1).contains ("polyphony") && sound (one, "B", 3)["polyphony"].toInt() == 2, "un pad vide n'ajoute rien au projet, sauf s'il a ete regle");
    w->newProject();
    w->openProjectFile (one);
    ft::wait (100);
    ft::check (st.poly (0, 5) == 16 && st.poly (1, 1) == 4 && st.poly (1, 2) == 16 && st.poly (1, 3) == 2 && st.poly (2, 1) == 16 && st.poly (0, 1) == 16 && st.poly (9, 4) == 16, "relu : chacun sa valeur");

    ft::section ("3. Un projet d'avant");
    QString old = tmp.path() + "/Old.fuzzy/project.json";
    QJsonObject d = json (one);
    QJsonObject groups = d["groups"].toObject();
    for (const QString& g : groups.keys())
    {
        QJsonObject go = groups[g].toObject(), so = go["sounds"].toObject();
        for (const QString& s : so.keys()) { QJsonObject x = so[s].toObject(); x.remove ("polyphony"); so[s] = x; }
        go["sounds"] = so;
        groups[g] = go;
    }
    d["groups"] = groups;
    put (old, QJsonDocument (d).toJson());
    w->openProjectFile (old);
    w->project.name = "Old";
    ft::wait (100);
    ft::check (st.poly (0, 5) == 4 && st.poly (0, 1) == 4 && st.poly (1, 1) == 4 && st.poly (1, 2) == 4, "ses sons restent a 4 : le morceau sonne pareil");
    ft::check (st.poly (1, 4) == 16 && st.poly (3, 7) == 16, "ses pads vides : 16 pour un nouveau son");
    const bool kept = w->saveProject();
    old = w->project.file;
    ft::check (kept && ! sound (old, "A", 5).contains ("polyphony") && ! sound (old, "B", 4).contains ("polyphony"), "enregistre : rien n'a change");

    ft::section ("4. Reset, copie, moteur");
    w->selectGroup (0);
    w->resetSound (0, 5);
    ft::check (st.poly (0, 5) == 16, "Reset Sound Settings : 16");
    st.soundPoly[at (0, 5)] = 3;
    const auto copy = w->takeSound (0, 5);
    ft::check (copy.poly == 3 && MainWindow::SoundCopy {}.poly == 16, "un son copie garde la sienne");
    st.soundPoly[at (0, 1)] = 16;
    st.hasInstrument[at (0, 1)] = true;
    fake.clear();
    w->selectSound (1);
    w->playPad (1, 100, true);
    ft::wait (50);
    int sent = 0;
    for (const auto& m : fake.only ("/fuzzy/proto/hit")) sent = std::max (sent, m.arg (9));
    ft::check (sent == 16, QString ("le moteur recoit 16 (%1)").arg (sent));
    w->playPad (1, 0, false);
})
