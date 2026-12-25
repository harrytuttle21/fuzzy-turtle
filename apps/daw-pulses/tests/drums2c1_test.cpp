// Drums 2c1 (22/12) : 6 kits, sons numerotes sur leur pad, roles.txt (projet, Edit Roles, styles).
#include "harness.h"
#include "drum_styles.h"
#include "drums_view.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStatusBar>

namespace
{
void put (const QString& path, const QByteArray& text = "x")
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}
}

FT_TEST_MAIN ("drums2c1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->state.groupPads[0].roles = true;              // Song 2a (25/12) : caches au depart
    QTemporaryDir dir;
    const auto file = [&] (int p) { return QFileInfo (w->state.samples[(size_t) session::State::index (w->state.group, p)]).fileName(); };

    ft::section ("1. Les 6 kits : 16 sons aux roles fixes");
    {
        int good = 0;
        for (const QString& k : MainWindow::listKits())
            if (const QString n = QFileInfo (k).fileName(); n.startsWith ("Fuzzy ") && n != "Fuzzy Base Kit")
            {
                const QStringList pads = MainWindow::kitPads (k);
                bool ok = pads.size() == 16;
                static const int order[16] { 1, 2, 3, 4, 6, 5, 7, 8, 9, 10, 11, 13, 12, 16, 14, 15 };   // Drums 3 : MC-101, Kick en pad 1
                for (int p = 1; p <= 16 && ok; ++p)
                    ok = QFileInfo (pads[p - 1]).completeBaseName() == QString ("%1 %2").arg (order[p - 1], 2, 10, QChar ('0')).arg (DrumsView::roleName (order[p - 1]));
                good += ok;
            }
        ft::check (good == 6, QString ("%1 kits complets").arg (good));
    }

    ft::section ("2. Sons numerotes : chacun sur son pad (2a) ; sinon dans l'ordre");
    const QString trous = dir.path() + "/Trous/";
    for (const char* f : { "01 Kick.wav", "02 Snare.wav", "05_Clap.wav", "16.wav" })
        put (trous + f);
    w->loadKit (trous);
    ft::check (file (1) == "01 Kick.wav" && file (2) == "02 Snare.wav" && file (3).isEmpty() && file (5) == "05_Clap.wav" && file (16) == "16.wav", "03 et 04 absents : leurs pads restent vides");
    ft::check (w->toastText.contains ("4 PADS"), w->toastText);
    ft::check (w->state.effSynth (0, 3) == 0, "pad vide : pas de son de synthese");
    put (dir.path() + "/Double/01 Kick.wav");
    put (dir.path() + "/Double/01 Kick B.wav");
    put (dir.path() + "/Double/808 Snare.wav");
    w->loadKit (dir.path() + "/Double");
    ft::check (file (1) == "01 Kick B.wav" && file (2) == "01 Kick.wav" && file (3) == "808 Snare.wav", "numero en double ou « 808 » : dans l'ordre, comme avant");

    ft::section ("3. roles.txt : lecture, ecran, Undo");
    const QString kit = dir.path() + "/Mien/";
    for (int p = 1; p <= 16; ++p)
        put (kit + QString ("%1 son.wav").arg (p, 2, 10, QChar ('0')));
    put (kit + "roles.txt", "\xEF\xBB\xBF# essai\r\n5 Kick\r\n06: closed hat\r\n7 - SD\r\n8. Un nom vraiment beaucoup trop long\r\n17 Rien\r\nblabla\r\n9 Shaker\r\n10 Tambourine\r\n");
    w->loadKit (kit);
    ft::check (w->drumsRole (5) == "Kick" && w->drumsRole (6) == "closed hat" && w->drumsRole (7) == "SD" && w->drumsRole (8).size() <= 16 && w->drumsRole (1).isEmpty(),
               "BOM, fin de ligne Windows, ponctuation, noms longs, lignes inconnues");
    ft::check (w->drumsRowName (5, true) == "Kick" && w->drumsRowName (1, true) == w->padName (0, 1), "ecran : role, sinon nom du son");
    ft::check (w->drumsPadOf (1) == 5 && w->drumsPadOf (2) == 7 && w->drumsPadOf (3) == 6 && w->drumsPadOf (13) == 10 && w->drumsPadOf (4) == 0,
               "Kick pad 5, Snare (SD) pad 7, Closed HH pad 6, Tambourine avant Shaker, pas d'Open HH");
    w->undo (false);
    ft::check (w->drumsRole (1) == "Kick" && file (1) == "01 Kick B.wav", "Undo : sons et roles d'avant");
    w->undo (true);
    ft::check (w->drumsRole (5) == "Kick" && file (5) == "05 son.wav", "Redo");

    ft::section ("4. Les styles suivent les roles");
    w->drumsLoadStyle (drumstyles::find ("Pop"));
    const auto rows = w->sequencer.pattern (0).rows;
    ft::check (! rows[0][4].empty() && rows[0][0].empty(), "Kick sur le pad 5, rien sur le pad 1");
    ft::check (! rows[4][6].empty() && ! rows[0][5].empty() && rows[4][1].empty(), "Snare pad 7, Closed HH pad 6");
    ft::check (rows[0][4].note == w->state.padNote (0, 5), "la note du pad 5");
    ft::check (w->statusBar()->currentMessage().contains ("Not in this kit") && w->statusBar()->currentMessage().contains ("Open HH"), w->statusBar()->currentMessage());
    w->showLeftTab (8);
    ft::wait (60);
    w->grab().save ("drums2c1_tab.png");
    w->state.group = 1;
    w->refreshAll();
    ft::check (w->drumsRole (1) == "Kick" && w->drumsRole (16) == "Perc", "groupe B : roles fixes");
    w->state.group = 0;
    w->refreshAll();

    ft::section ("5. Projet, groupe exporte, copie du kit de l'appli");
    {
        Project saved;
        saved.name = "ROLES";
        QString error;
        saved.fromApp (w->sequencer, w->state, 120);
        ft::check (saved.save (dir.path(), error), "projet enregistre " + error);
        const QStringList before = w->state.groupPads[0].roleNames;
        w->exportGroupTo (dir.path() + "/g.fzgroup", false);
        w->state.groupPads[0].roleNames.clear();
        ft::check (w->openProjectFile (saved.file, true) && w->state.groupPads[0].roleNames == before && w->state.groupPads[1].roleNames.isEmpty(), "projet rouvert : roles du groupe A, B fixes");
        ft::check (Project::roleNamesFromJson (QJsonArray { "", "" }).isEmpty(), "liste vide : roles fixes");
        QFile f (dir.path() + "/g.fzgroup");
        f.open (QIODevice::ReadOnly);
        ft::check (QJsonDocument::fromJson (f.readAll()).object()["drum_role_names"].toArray().at (4).toString() == "Kick", "Export Group : les roles aussi");
    }

    ft::section ("6. Edit Roles : fichier cree, puis suivi quand on l'enregistre");
    w->state.group = 0;
    w->loadKit (trous);
    ft::check (w->drumsRole (1) == "Kick", "kit sans roles.txt : roles fixes");
    w->drumsEditRoles();
    ft::check (QFile::exists (trous + "roles.txt") && MainWindow::drumsReadRoles (trous).value (0) == "Kick" && MainWindow::drumsReadRoles (trous).value (15) == "Perc", "roles.txt cree avec les roles affiches");
    w->state.group = 1;
    w->loadKit (trous);
    w->state.group = 0;
    ft::wait (200);
    {
        QSaveFile f (trous + "roles.txt");           // comme un editeur : fichier remplace
        f.open (QIODevice::WriteOnly);
        f.write ("01 Boum\n02 Snare\n");
        f.commit();
    }
    ft::wait (900);
    ft::check (w->drumsRole (1) == "Boum" && w->state.groupPads[1].roleNames.value (0) == "Boum", "enregistre : A et B (meme kit) suivent");
    put (trous + "roles.txt", "01 Encore\n");
    ft::wait (900);
    ft::check (w->drumsRole (1) == "Encore", "enregistre une 2e fois : suivi aussi");
    w->loadKit (MainWindow::listKits().filter ("Fuzzy Base Kit").value (0));
    ft::check (w->drumsRole (13) == "Shaker" && w->drumsRole (15) == "Bass C2" && w->drumsRole (5) == "Rim" && w->drumsRole (6) == "Clap" && w->drumsPadOf (14) == 14 && w->drumsPadOf (15) == 0, "Fuzzy Base Kit : ses vrais roles");
    ft::screens (*w).save ("drums2c1_maschine.png");
})
