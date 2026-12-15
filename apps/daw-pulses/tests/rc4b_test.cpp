// RC4b : fichiers introuvables d'un projet : liste, recherche dans un dossier, fichier montre, enregistrement
#include "harness.h"
#include <QTemporaryDir>
#include <QTreeWidget>

namespace
{
void put (const QString& f)
{
    QDir().mkpath (QFileInfo (f).absolutePath());
    QFile x (f);
    x.open (QIODevice::WriteOnly);
    x.write ("x");
}
QPushButton* button (QDialog* d, const QString& text)
{
    for (auto* b : d->findChildren<QPushButton*>())
        if (b->text() == text)
            return b;
    return nullptr;
}

void run()
{
    QTemporaryDir tmp;
    const QString old = tmp.path() + "/ancien", now = tmp.path() + "/nouveau";
    ft::FakeEngine fake;
    auto win = ft::makeWindow();
    MainWindow& w = *win;

    ft::section ("1. La liste");
    put (old + "/Drums/Kick.wav");
    ft::check (w.missingFiles().isEmpty(), "projet vide : rien ne manque");
    w.state.samples[0] = old + "/Drums/Kick.wav";        // present
    w.state.samples[1] = old + "/Drums/Snare.wav";
    w.state.samples[2] = old + "/Drums/Snare.wav";
    w.state.samples[3] = old + "/Inst/Kit.sfz#key=38";
    w.state.samples[16] = old + "/Drums/Été.wav";
    w.state.samples[17] = old + "/X.fuzzy/plugins/B-01.fzplugin";
    w.state.samples[18] = old + "/Perdu.wav";
    session::MultiTrack track;
    track.name = "Voice";
    session::Clip clip;
    clip.file = old + "/Voix/Prise 1.wav";
    track.clips.push_back (clip);
    w.state.multi.push_back (track);
    auto list = w.missingFiles();
    ft::check (list.size() == 6 && list[0].where == QStringList { "A 02", "A 03" }, "6 fichiers ; un fichier, deux pads : une ligne");
    ft::check (list[1].path.endsWith ("Kit.sfz") && list[5].where == QStringList { "Multi Audio: Voice" }, "instrument sans « #key », piste de Multi Audio");

    ft::section ("2. Chercher dans un dossier");
    put (now + "/Autre/Snare.wav");
    put (now + "/Sons/Drums/snare.WAV");                 // majuscules differentes, meme dossier « Drums »
    put (now + "/Sons/Inst/Kit.sfz");
    put (now + "/Sons/Drums/" + QString ("Été.wav").normalized (QString::NormalizationForm_D));   // comme sur Mac
    put (now + "/Projets/Y.fuzzy/plugins/B-01.fzplugin");
    put (now + "/A/Prise 1.wav");
    put (now + "/B/Prise 1.wav");
    int n = MainWindow::searchMissing (list, now);
    ft::check (n == 4, qPrintable (QString ("4 trouves (%1)").arg (n)));
    ft::check (list[0].found == now + "/Sons/Drums/snare.WAV" && ! list[0].several, "deux Snare : celui du dossier Drums");
    ft::check (! list[2].found.isEmpty(), "accents : meme nom, ecrit autrement");
    ft::check (list[3].found.isEmpty(), "plugin d'un autre projet : pas pris");
    ft::check (list[5].several && ! list[5].found.isEmpty(), "deux « Prise 1 » a egalite : a verifier");
    put (now + "/Projets/X.fuzzy/plugins/B-01.fzplugin");
    MainWindow::searchMissing (list, now);
    ft::check (list[3].found == now + "/Projets/X.fuzzy/plugins/B-01.fzplugin", "plugin du meme projet : pris");
    auto stopped = w.missingFiles();
    for (int i = 0; i < 600; ++i)
        put (QString ("%1/Plein/%2.txt").arg (tmp.path()).arg (i));
    int calls = 0;
    MainWindow::searchMissing (stopped, tmp.path() + "/Plein", [&calls] (int) { ++calls; return false; });
    ft::check (calls == 1, "Stop arrete la recherche");

    ft::section ("3. Montrer un fichier");
    auto shown = w.missingFiles();
    put (now + "/Sons/Drums/Snare.wav");
    put (now + "/Sons/Voix/Prise 1.wav");
    MainWindow::locateMissing (shown, 0, now + "/Sons/Drums/Snare.wav");
    ft::check (shown[1].found == now + "/Sons/Inst/Kit.sfz" && shown[5].found == now + "/Sons/Voix/Prise 1.wav" && shown[4].found.isEmpty(),
               "les autres sont retrouves au meme endroit");

    ft::section ("4. La fenetre, et enregistrer");
    QTemporaryDir proj;
    Project p;
    p.name = "PERDU";
    p.fromApp (w.sequencer, w.state, 120);
    QString error;
    ft::check (p.save (proj.path(), error), "projet enregistre");
    ft::check (w.openProjectFile (p.file), "rouvert");
    ft::wait (300);
    ft::check (w.missingDialog && w.missingDialog->isVisible(), "la fenetre s'ouvre");
    auto* tree = w.missingDialog->findChild<QTreeWidget*>();
    ft::check (tree && tree->topLevelItemCount() == 6 && ! button (w.missingDialog, "Use Found Files")->isEnabled(), "6 lignes");
    w.missingDialog->grab().save ("rc4b_missing.png");
    put (old + "/Perdu.wav");                            // comme un disque rebranche
    button (w.missingDialog, "Check Again")->click();
    ft::check (button (w.missingDialog, "Use Found Files")->isEnabled(), "Check Again : un fichier est revenu");
    fake.clear();
    button (w.missingDialog, "Use Found Files")->click();
    ft::wait (200);
    bool sent = false;
    for (const auto& m : fake.messages)
        for (const auto& a : m.args)
            sent |= a.toString() == old + "/Perdu.wav";
    ft::check (sent && ! w.missingDialog, "meme chemin : renvoye au moteur ; fenetre fermee");
    ft::check (w.missingFiles().size() == 5, "il en reste 5");
    auto rest = w.missingFiles();
    MainWindow::searchMissing (rest, now);
    ft::check (w.applyFound (rest) == 5 && w.missingFiles().isEmpty(), "les 5 autres");
    ft::check (w.state.samples[3] == now + "/Sons/Inst/Kit.sfz#key=38" && w.state.samples[1] == w.state.samples[2]
                   && w.state.multi[0].clips[0].file.startsWith (now), "pads, instrument (avec sa note) et Multi Audio");
    ft::check (w.project.modified (w.sequencer, w.state, w.bpmBox->value()), "projet a enregistrer (« * »)");
    w.state.samples[17].clear();                         // (le faux moteur n'enregistre pas les plugins)
    ft::check (w.saveProject() && w.openProjectFile (w.project.file) && w.missingFiles().isEmpty(), "enregistre, rouvert : rien ne manque");
    ft::wait (200);
    ft::check (! w.missingDialog, "et pas de fenetre");
}
}

FT_TEST_MAIN ("rc4b_test", { run(); })
