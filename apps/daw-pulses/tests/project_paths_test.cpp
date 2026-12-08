// Lot 1 (08/12) : un projet se deplace sans casser ses fichiers ; Save As part du dossier des projets.
//   - fichiers ranges dans le dossier du projet (plugins/, samples/, effets) : chemin relatif sur le disque
//   - fichiers ailleurs : chemin complet (inchange)
//   - projet deplace : tout est retrouve ; ancien projet (chemins complets) deplace : repare a l'ouverture
//   - Save As : la boite s'ouvre dans « Projects folder », le reglage ne change pas ;
//     enregistrer DANS un autre projet est refuse
#include "harness.h"

#include <QFileDialog>
#include <QJsonDocument>

namespace {

void touchFile (const QString& path)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write ("x");
}

QJsonObject readJson (const QString& path)
{
    QFile f (path);
    f.open (QIODevice::ReadOnly);
    return QJsonDocument::fromJson (f.readAll()).object();
}

void writeJson (const QString& path, const QJsonObject& o)
{
    QFile f (path);
    f.open (QIODevice::WriteOnly | QIODevice::Truncate);
    f.write (QJsonDocument (o).toJson());
}

QString soundSample (const QJsonObject& doc, const char* group, int sound)
{
    return doc["groups"].toObject()[group].toObject()["sounds"].toObject()[QString::number (sound)].toObject()["sample"].toString();
}

// La prochaine boite « Save As » (boite Qt, sans ecran) : note son dossier, choisit « file »
void fillNextSaveDialog (const QString& file, QString* shownDir)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [file, shownDir, tries, poll]
    {
        if (auto* dlg = qobject_cast<QFileDialog*> (QApplication::activeModalWidget()))
        {
            if (shownDir)
                *shownDir = dlg->directory().absolutePath();
            // la boite doit avoir fini de se remplir : on attend un peu, puis dossier + nom tapes
            QTimer::singleShot (150, dlg, [dlg, file]
            {
                dlg->setDirectory (QFileInfo (file).absolutePath());
                if (auto* edit = dlg->findChild<QLineEdit*> ("fileNameEdit"))
                    edit->setText (QFileInfo (file).fileName());
                else
                    dlg->selectFile (file);
                QTimer::singleShot (100, dlg, [dlg] { QMetaObject::invokeMethod (dlg, "accept"); });   // accept() est protege
            });
            return;
        }
        if (++*tries < 300)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}

} // namespace

FT_TEST_MAIN ("project_paths_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString projects = tmp.filePath ("projects");
    const QString outside = tmp.filePath ("elsewhere/kick.wav");
    QDir().mkpath (projects);
    touchFile (outside);

    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", projects);

    // ------------------------------------------------------------ chemins relatifs sur le disque
    ft::section ("Enregistrer : fichiers du projet en chemin relatif, les autres en chemin complet");
    const QString folder = Project::folderFor (projects, "SONGA");
    const QString plugin = folder + "/plugins/A-05.fzplugin";
    const QString sample = folder + "/samples/snare.wav";
    const QString fx = folder + "/plugins/FX-A-1.fzplugin";
    touchFile (plugin);
    touchFile (sample);
    touchFile (fx);
    const int a5 = session::State::index (0, 5), a6 = session::State::index (0, 6), a7 = session::State::index (0, 7);
    w->state.samples[(size_t) a5] = plugin;
    w->state.samples[(size_t) a6] = sample;
    w->state.samples[(size_t) a7] = outside;
    w->state.fxPath[0][0] = fx;
    Project p;
    p.name = "SONGA";
    p.fromApp (w->sequencer, w->state, 120);
    QString err;
    ft::check (p.save (projects, err), "projet enregistre " + err);
    QJsonObject doc = readJson (folder + "/project.json");
    ft::check (soundSample (doc, "A", 5) == "plugins/A-05.fzplugin", "plugin : " + soundSample (doc, "A", 5));
    ft::check (soundSample (doc, "A", 6) == "samples/snare.wav", "sample du projet : " + soundSample (doc, "A", 6));
    ft::check (soundSample (doc, "A", 7) == QDir::cleanPath (outside), "sample ailleurs : chemin complet");
    const QString fxOnDisk = doc["groups"].toObject()["A"].toObject()["fx"].toArray()[0].toObject()["file"].toString();
    ft::check (fxOnDisk == "plugins/FX-A-1.fzplugin", "effet : " + fxOnDisk);
    ft::check (! p.modified (w->sequencer, w->state, 120), "juste apres l'enregistrement : pas « modifie »");

    // ------------------------------------------------------------ projet deplace
    ft::section ("Projet deplace (et renomme) : tout est retrouve");
    const QString moved = tmp.filePath ("usb/SONGA-COPY.fuzzy");
    QDir().mkpath (tmp.filePath ("usb"));
    ft::check (QDir().rename (folder, moved), "dossier deplace");
    {
        Project q;
        ft::check (q.load (moved + "/project.json", err), "projet ouvert " + err);
        session::State st;
        seq::Sequencer sq;
        int bpm = 0;
        q.toApp (sq, st, bpm);
        ft::check (st.samples[(size_t) a5] == moved + "/plugins/A-05.fzplugin" && QFileInfo::exists (st.samples[(size_t) a5]),
                   "plugin retrouve : " + st.samples[(size_t) a5]);
        ft::check (st.samples[(size_t) a6] == moved + "/samples/snare.wav", "sample du projet retrouve");
        ft::check (st.samples[(size_t) a7] == QDir::cleanPath (outside), "sample ailleurs : inchange");
        ft::check (st.fxPath[0][0] == moved + "/plugins/FX-A-1.fzplugin", "effet retrouve");
    }

    // ------------------------------------------------------------ ancien projet (chemins complets)
    ft::section ("Ancien projet (chemins complets) enregistre dans un autre projet, puis sorti : repare");
    {
        const QString nested = tmp.filePath ("old/TEST.fuzzy/COMPO1.fuzzy");
        touchFile (nested + "/plugins/B-01.fzplugin");
        QJsonObject old = readJson (moved + "/project.json");
        QJsonObject groups = old["groups"].toObject(), gb = groups["B"].toObject(), sounds = gb["sounds"].toObject();
        QJsonObject s1 = sounds["1"].toObject();
        s1["sample"] = nested + "/plugins/B-01.fzplugin";           // chemin complet (avant le 08/12)
        sounds["1"] = s1; gb["sounds"] = sounds; groups["B"] = gb; old["groups"] = groups;
        writeJson (nested + "/project.json", old);
        const QString out = tmp.filePath ("projects2/COMPO1.fuzzy");
        QDir().mkpath (tmp.filePath ("projects2"));
        ft::check (QDir().rename (nested, out), "COMPO1 sorti de TEST.fuzzy");
        Project q;
        q.load (out + "/project.json", err);
        session::State st;
        seq::Sequencer sq;
        int bpm = 0;
        q.toApp (sq, st, bpm);
        const QString b1 = st.samples[(size_t) session::State::index (1, 1)];
        ft::check (b1 == out + "/plugins/B-01.fzplugin", "plugin B 01 retrouve : " + b1);
    }

    // ------------------------------------------------------------ raccourci dans le chemin
    ft::section ("Dossier des projets atteint par un raccourci (Mac : /var -> /private/var)");
    {
        const QString real = tmp.filePath ("realdir");
        QDir().mkpath (real);
        const QString link = tmp.filePath ("linkdir");
        ft::check (QFile::link (real, link), "raccourci cree");
        const QString lf = Project::folderFor (link, "LINKED");
        touchFile (lf + "/plugins/A-05.fzplugin");
        for (const QString& plugin : { lf + "/plugins/A-05.fzplugin", QFileInfo (lf + "/plugins/A-05.fzplugin").canonicalFilePath() })
        {
            session::State st;
            seq::Sequencer sq;
            st.samples[(size_t) a5] = plugin;
            Project q;
            q.name = "LINKED";
            q.fromApp (sq, st, 120);
            q.save (link, err);
            ft::check (soundSample (readJson (lf + "/project.json"), "A", 5) == "plugins/A-05.fzplugin", "relatif pour " + plugin);
        }
    }

    // ------------------------------------------------------------ Save As
    ft::section ("Save As : part du dossier des projets, ne change pas le reglage");
    w->state.samples[(size_t) a5].clear();          // sans vrai moteur, un son plugin attendrait 5 s
    w->state.fxPath[0][0].clear();                   // (et ouvrirait une boite d'erreur)
    {
        QString shown;
        fillNextSaveDialog (QDir (projects).filePath ("NEWSONG.fuzzy"), &shown);
        ft::check (w->saveProjectAs (false), "Save As accepte");
        ft::check (QDir::cleanPath (shown) == QDir::cleanPath (projects), "la boite s'ouvre dans Projects folder : " + shown);
        ft::check (QFileInfo::exists (projects + "/NEWSONG.fuzzy/project.json"), "NEWSONG.fuzzy/project.json ecrit (" + w->project.file + ")");

        const QString other = tmp.filePath ("misc");
        QDir().mkpath (other);
        fillNextSaveDialog (QDir (other).filePath ("SONGB.fuzzy"), &shown);
        ft::check (w->saveProjectAs (false), "Save As dans un autre dossier");
        ft::check (QSettings().value ("projectsDir").toString() == projects, "le reglage Projects folder n'a pas change");
        fillNextSaveDialog (QDir (projects).filePath ("SONGC.fuzzy"), &shown);
        w->saveProjectAs (false);
        ft::check (QDir::cleanPath (shown) == QDir::cleanPath (projects), "Save As suivant : de nouveau Projects folder");
    }

    ft::section ("Save As : refuse dans un autre projet");
    {
        QString shown;
        fillNextSaveDialog (QDir (projects + "/NEWSONG.fuzzy").filePath ("INSIDE.fuzzy"), &shown);
        ft::answerNextBox (QMessageBox::Ok);
        ft::check (! w->saveProjectAs (false), "refuse");
        ft::check (! QFileInfo::exists (projects + "/NEWSONG.fuzzy/INSIDE.fuzzy"), "rien d'ecrit dans NEWSONG.fuzzy");
    }
    ft::resetSettings();
})
