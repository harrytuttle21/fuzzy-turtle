// Drums 2c2 (22/12) : un groupe exporte en kit (sons numerotes, roles.txt, reglages), relu a l'identique.
#include "harness.h"
#include "drums_view.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>

namespace
{
using S = session::State;
void put (const QString& path, const QByteArray& text = "x")
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}
}

FT_TEST_MAIN ("drums2c2_test", {
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());          // ~/Music/Fuzzy Kits du test
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const QString src = home.path() + "/sons/";
    const QString kits = home.path() + "/Music/Fuzzy Kits";
    const auto at = [] (int g, int p) { return (size_t) S::index (g, p); };

    ft::section ("1. Groupe : un sample par ci par la, un plugin, un synthe, un fichier absent");
    for (int p = 1; p <= 16; ++p)
    {
        st.samples[at (0, p)].clear();
        st.synth[at (0, p)] = 0;
    }
    for (const char* f : { "grosse.wav", "07 Caisse.aif", "ouvert.flac" })
        put (src + f, QByteArray ("son ") + f);
    put (src + "piano.sfz");
    put (src + "Synth.fzplugin");
    st.samples[at (0, 1)] = src + "grosse.wav";
    st.samples[at (0, 4)] = src + "07 Caisse.aif";
    st.samples[at (0, 6)] = src + "ouvert.flac";
    st.samples[at (0, 7)] = src + "Synth.fzplugin";
    st.samples[at (0, 8)] = src + "piano.sfz";
    st.samples[at (0, 9)] = src + "absent.wav";
    st.synth[at (0, 10)] = 2;
    st.soundVolume[at (0, 1)] = 77;
    st.soundPan[at (0, 4)] = 20;
    st.soundPitch[at (0, 4)] = 59;
    st.soundCutoff[at (0, 6)] = 45;
    st.releaseMs[at (0, 6)] = 900;
    st.playMode[at (0, 6)] = S::Gate;
    st.soundReverse[at (0, 1)] = true;
    st.loopStart[at (0, 1)] = 0.25f;
    st.soundLabel[at (0, 1)] = "Boum / fort";
    st.soundColor[at (0, 4)] = QColor (10, 200, 30);
    st.cutMask[at (0, 4)][0] = 1ull << at (0, 6);    // le pad 4 coupe le pad 6
    st.groupPads[0].roleNames = QStringList (16);
    st.groupPads[0].roleNames[0] = "Kick";
    st.groupPads[0].roleNames[3] = "Snare";

    ft::section ("2. Export");
    QStringList skipped;
    QString error;
    const QString folder = w->exportKitTo (kits, "Essai", skipped, error);
    ft::check (folder == kits + "/Essai" && error.isEmpty(), "dossier : " + folder + error);
    const QStringList files = QDir (folder).entryList (QDir::Files | QDir::Hidden, QDir::Name);
    ft::check (files == QStringList ({ "01 Boum fort.wav", "04 Caisse.aif", "06 ouvert.flac", "kit.json", "roles.txt" }), files.join (", "));
    ft::check (skipped.size() == 4 && skipped.join ("|").contains ("(plugin)") && skipped.join ("|").contains ("(instrument)")
               && skipped.join ("|").contains ("(synth)") && skipped.join ("|").contains ("(file not found)"), skipped.join (" | "));
    ft::check (QDir (kits).entryList (QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot) == QStringList ({ "Essai" }), "pas de dossier provisoire");
    const QStringList roles = MainWindow::drumsReadRoles (folder);
    ft::check (roles.value (0) == "Kick" && roles.value (3) == "Snare" && roles.value (5) == w->padName (0, 6), "roles.txt : roles, ou nom du son : " + roles.value (5));
    ft::check (MainWindow::listKits().contains (folder), "il est dans la liste des kits");
    ft::check (w->exportKitTo (kits, "Essai", skipped, error).isEmpty() && error.contains ("already"), "meme nom : refuse, rien de remplace");

    ft::section ("3. Charge dans un autre groupe : il sonne pareil");
    w->state.group = 1;
    st.soundVolume[at (1, 2)] = 55;                  // pad vide du kit : son volume reste
    w->loadKit (folder);
    const auto same = [&] (int p)
    {
        const size_t a = at (0, p);
        const size_t b = at (1, p);
        return st.soundVolume[a] == st.soundVolume[b] && st.soundPan[a] == st.soundPan[b] && st.soundPitch[a] == st.soundPitch[b]
            && st.soundCutoff[a] == st.soundCutoff[b] && st.releaseMs[a] == st.releaseMs[b] && st.playMode[a] == st.playMode[b]
            && st.soundReverse[a] == st.soundReverse[b] && st.loopStart[a] == st.loopStart[b] && st.soundColor[a] == st.soundColor[b]
            && st.soundPoly[a] == st.soundPoly[b];
    };
    ft::check (same (1) && same (4) && same (6), "pads 1, 4, 6 : memes reglages");
    ft::check (st.soundLabel[at (1, 1)] == "Boum / fort" && st.samples[at (1, 7)].isEmpty() && st.soundVolume[at (1, 2)] == 55, "nom ; pads sans son vides");
    ft::check (st.cutMask[at (1, 4)][0] == 1ull << at (1, 6), "la coupure suit, dans le groupe B");
    ft::check (w->drumsPadOf (2) == 4, "roles : Snare pad 4");

    ft::section ("4. Kit sans reglages ensuite : ceux du kit d'avant partent, les tiens restent");
    st.soundPan[at (1, 4)] = 100;                    // change a la main
    put (kits + "/Simple/01 a.wav");
    put (kits + "/Simple/04 b.wav");
    w->loadKit (kits + "/Simple");
    ft::check (st.soundVolume[at (1, 1)] == 100 && st.soundPitch[at (1, 4)] == 64 && st.cutMask[at (1, 4)][0] == 0 && ! st.soundColor[at (1, 4)].isValid(), "volume, pitch, coupure, couleur du kit d'avant retires");
    ft::check (st.soundPan[at (1, 4)] == 100, "le pan regle a la main reste (comme avant)");
    w->undo (false);
    ft::check (st.soundVolume[at (1, 1)] == 77 && st.soundPitch[at (1, 4)] == 59 && st.cutMask[at (1, 4)][0] != 0, "Undo : tout revient");

    ft::section ("4b. Les 6 kits Fuzzy : Closed HH coupe Open HH, le reste ne bouge pas");
    {
        w->state.group = 2;
        ft::giveInstruments (*w, 2);
        st.soundVolume[at (2, 3)] = 66;
        int good = 0;
        for (const QString& k : MainWindow::listKits())
            if (const QString n = QFileInfo (k).fileName(); n.startsWith ("Fuzzy ") && n != "Fuzzy Test Kit")
            {
                w->loadKit (k);
                good += st.cutMask[at (2, 3)][0] == 1ull << at (2, 4) && ! S::anyBit (st.cutMask[at (2, 4)]) && st.soundVolume[at (2, 3)] == 66
                     && st.playMode[at (2, 3)] == S::OneShot;
            }
        ft::check (good == 6, QString ("%1 kits ; le volume du pad est garde").arg (good));
        seq::Pattern p;                              // pas 1 : ouverte ; pas 3 : fermee ; pas 5 : les deux
        for (const auto& [r, t] : { std::pair { 0, 3 }, { 2, 2 }, { 4, 2 }, { 4, 3 } })
            p.rows[(size_t) r][(size_t) t] = { 40, 100, 1, 0 };
        w->sequencer.setPatternAt (2, 0, p);
        w->sequencer.selectPattern (2, 0, false);
        ft::giveInstruments (*w, 2);
        fake.clear();
        w->transport->play();
        ft::wait (850);
        w->transport->stop();
        ft::wait (50);
        QStringList order;
        fake.read();
        for (const auto& m : fake.messages)
            if (m.address == "/fuzzy/proto/cut" && m.arg (0) == 4)
                order << "coupe";
            else if (m.address == "/fuzzy/proto/hit" && (m.arg (0) == 3 || m.arg (0) == 4))
                order << (m.arg (0) == 3 ? "fermee" : "ouverte");
        ft::check (order.mid (0, 6) == QStringList ({ "ouverte", "coupe", "fermee", "coupe", "fermee", "ouverte" }), "ordre : " + order.join (" "));
        w->loadKit (MainWindow::listKits().filter ("Fuzzy Test Kit").value (0));
        ft::check (! S::anyBit (st.cutMask[at (2, 3)]), "Fuzzy Test Kit ensuite : la coupure du kit d'avant part");
    }

    ft::section ("5. Menu et fenetre : nom propose, nom deja pris, groupe vide");
    w->state.group = 0;
    st.groupLabel[0] = "Essai";
    QString proposed;
    QString listed;
    QTimer poll;
    QObject::connect (&poll, &QTimer::timeout, w.get(), [&]
    {
        if (auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
        {
            listed = box->text();
            box->accept();
        }
        else if (auto* dlg = qobject_cast<QInputDialog*> (QApplication::activeModalWidget()))
        {
            proposed = dlg->textValue();
            dlg->setTextValue ("Mon: Kit?");
            dlg->accept();
        }
    });
    poll.start (20);
    w->exportKit();
    poll.stop();
    ft::check (proposed == "Essai 2", "nom propose, libre : " + proposed);
    ft::check (QDir (kits + "/Mon Kit").exists(), "caracteres interdits retires : « Mon Kit »");
    ft::check (listed.contains ("(plugin)"), "la boite donne les pads laisses de cote");
    w->state.group = 5;
    for (int p = 1; p <= 16; ++p)
        st.samples[at (5, p)].clear();
    skipped.clear();
    ft::check (w->exportKitTo (kits, "Vide", skipped, error).isEmpty() && ! QDir (kits + "/Vide").exists(), "aucun fichier : " + error);
    ft::check (MainWindow::kitName ("../a\\b") == "a b" && MainWindow::kitName ("..").isEmpty(), "noms de dossier surs : " + MainWindow::kitName ("../a\\b"));
})
