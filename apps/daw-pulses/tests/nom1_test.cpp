// NOM1 (31/12, 0.9.40) : noms de titres jusqu'a 24 caracteres (avant : 8) ; File > Rename Project... et double-clic dans Setlist > Edit :
// dossier, setlists, recents et projets voisins suivent ; un dossier renomme dans le Finder s'enregistre a sa place.
#include "harness.h"
#include "plugins.h"

#include <QJsonDocument>

namespace
{
QByteArray bytes (const QString& f)
{
    QFile in (f);
    return in.open (QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}
QJsonObject json (const QString& f) { return QJsonDocument::fromJson (bytes (f)).object(); }
QStringList folders (const QString& dir) { return QDir (dir).entryList ({ "*.fuzzy" }, QDir::Dirs, QDir::Name); }
}

FT_TEST_MAIN ("nom1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString dir = QFileInfo (tmp.path()).canonicalFilePath() + "/Projects";
    QDir().mkpath (dir);
    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", dir);

    ft::section ("Les noms");
    for (const auto& [in, out] : std::vector<std::pair<QString, QString>> { { "12-LESEAUXDU", "12-LESEAUXDU" }, { "12-les-eaux-du-nil", "12-LES-EAUX-DU-NIL" }, { "les eaux", "LES_EAUX" },
                                                                            { QString::fromUtf8 ("Été à Gaza"), "ETE_A_GAZA" }, { QString ("X").repeated (40), QString ("X").repeated (24) }, { "", "UNTITLED" } })
        ft::check (Project::cleanName (in) == out, in + " -> " + Project::cleanName (in));

    const auto make = [&] (const QString& name, const QString& sample)
    {
        w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
        w->project.markSaved();
        w->newProject();
        if (! sample.isEmpty())
            w->state.samples[0] = sample;
        w->project.name = Project::cleanName (name);
        w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
        QString error;
        ft::check (w->project.save (dir, error), w->project.file + " " + error);
        w->rememberRecent (w->project.file);
    };
    const auto wav = [] (const QString& path)
    {
        QDir().mkpath (QFileInfo (path).absolutePath());
        QFile f (path);
        if (f.open (QIODevice::WriteOnly))
            f.write ("RIFF");
    };
    wav (dir + "/12-LESEA.fuzzy/samples/kick.wav");
    make ("12-LESEA", dir + "/12-LESEA.fuzzy/samples/kick.wav");
    make ("VOISIN", dir + "/12-LESEA.fuzzy/samples/kick.wav");   // il se sert du son de l'autre
    make ("SEUL", {});
    ft::check (json (dir + "/12-LESEA.fuzzy/project.json")["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject()["sample"].toString() == "samples/kick.wav", "chemin relatif dans son projet");

    ft::section ("Renomme dans le Finder : il s'enregistre a sa place");
    QDir().rename (dir + "/SEUL.fuzzy", dir + "/SEUL-AU-MONDE.fuzzy");
    ft::check (w->openProjectFile (dir + "/SEUL-AU-MONDE.fuzzy/project.json", true) && w->project.name == "SEUL-AU-MONDE", "le nom du dossier compte : " + w->project.name);
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "ouvrir ne le modifie pas");
    w->state.groupVolume[0] = 55;
    ft::check (w->saveProject() && ! QFileInfo::exists (dir + "/SEUL.fuzzy") && json (dir + "/SEUL-AU-MONDE.fuzzy/project.json")["name"].toString() == "SEUL-AU-MONDE", "Save : dans ce dossier, pas a cote");
    QDir().rename (dir + "/SEUL-AU-MONDE.fuzzy", dir + "/Seul au monde.fuzzy");
    w->openProjectFile (dir + "/Seul au monde.fuzzy/project.json", true);
    w->state.groupVolume[0] = 56;
    ft::check (w->saveProject() && folders (dir).size() == 3 && json (dir + "/Seul au monde.fuzzy/project.json")["groups"].toObject()["A"].toObject()["volume"].toInt() == 56, "meme avec des espaces et des minuscules");

    ft::section ("Rename : le projet ouvert");
    w->setlistCreate ("Concert");
    for (const QString& n : { QString ("VOISIN"), QString ("12-LESEA") })
        w->setlist.add (dir + "/" + n + ".fuzzy");
    w->setlistChanged();
    QFile::copy (dir + "/Setlists/Concert.fzsetlist", dir + "/Setlists/Autre.fzsetlist");
    w->openProjectFile (dir + "/12-LESEA.fuzzy/project.json", true);
    w->state.groupVolume[2] = 44;                    // pas encore enregistre
    QStringList asked;
    QTimer yes;
    QObject::connect (&yes, &QTimer::timeout, [&]
    {
        if (auto* m = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
        {
            asked << m->text();
            (m->button (QMessageBox::Yes) ? m->button (QMessageBox::Yes) : m->button (QMessageBox::Ok))->click();
        }
    });
    yes.start (30);
    ft::check (w->renameTitle (dir + "/12-LESEA.fuzzy", "12-les-eaux-du-nil"), "renomme");
    const QString now = dir + "/12-LES-EAUX-DU-NIL.fuzzy";
    ft::check (asked.size() == 1 && asked[0].contains ("VOISIN"), "une question : VOISIN se sert de ses sons");
    ft::check (w->project.name == "12-LES-EAUX-DU-NIL" && w->project.file == now + "/project.json" && ! QFileInfo::exists (dir + "/12-LESEA.fuzzy"), "le dossier et le projet ouvert : " + w->project.name);
    ft::check (json (now + "/project.json")["groups"].toObject()["C"].toObject()["volume"].toInt() == 44 && w->state.groupVolume[2] == 44, "enregistre avant");
    ft::check (w->state.samples[0] == now + "/samples/kick.wav" && w->missingFiles().isEmpty(), "ses sons sont la");
    ft::check (json (dir + "/VOISIN.fuzzy/project.json")["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject()["sample"].toString() == now + "/samples/kick.wav", "VOISIN les retrouve");
    ft::check (w->setlist.titles[1].name == "12-LES-EAUX-DU-NIL" && w->setlist.titles[1].found() && w->setlist.at == 1, "la setlist ouverte suit");
    for (const char* n : { "Concert", "Autre" })
        ft::check (json (dir + "/Setlists/" + n + ".fzsetlist")["titles"].toArray()[1].toObject()["path"].toString() == "12-LES-EAUX-DU-NIL.fuzzy"
                   && json (dir + "/Setlists/" + n + ".fzsetlist")["titles"].toArray()[0].toObject()["path"].toString() == "VOISIN.fuzzy", QString ("la setlist %1 aussi").arg (n));
    const QStringList recents = QSettings().value ("recentProjects").toStringList();
    ft::check (recents.contains (now + "/project.json") && ! recents.contains (dir + "/12-LESEA.fuzzy/project.json") && QSettings().value ("lastProject").toString() == now + "/project.json", "Open Recent aussi");

    ft::section ("Rename : un titre pas ouvert, depuis la Setlist ; refus");
    asked.clear();
    w->showSetlist();
    w->setlistDock->setFloating (true);
    w->setlistDock->resize (1280, 800);
    w->setlistView->setEditing (true);
    ft::wait (300);
    auto* list = w->setlistView->list;
    QTimer::singleShot (300, [] { if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget())) { d->setTextValue ("le voisin du dessus"); d->accept(); } });
    const QPointF at (150, list->rowRect (0).center().y());
    QMouseEvent twice (QEvent::MouseButtonDblClick, at, list->mapToGlobal (at), Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent (list, &twice);
    ft::wait (900);
    ft::check (w->setlist.titles[0].name == "LE_VOISIN_DU_DESSUS" && w->setlist.titles[0].found() && w->project.name == "12-LES-EAUX-DU-NIL", "double-clic : renomme, sans l'ouvrir");
    ft::wait (100);
    ft::check (list->rows[0].name == "LE_VOISIN_DU_DESSUS", "la ligne le montre");
    w->setlistView->grab().save ("nom1_edit.png");
    asked.clear();
    ft::check (! w->renameTitle (now, "LE_VOISIN_DU_DESSUS") && asked.value (0).contains ("already exists") && QFileInfo::exists (now), "nom deja pris : refuse, rien ne bouge");
    asked.clear();
    w->openProjectFile (dir + "/LE_VOISIN_DU_DESSUS.fuzzy/project.json", true);
    ft::check (! w->renameTitle (now, "NIL") && asked.value (0).contains ("Open another project first") && QFileInfo::exists (now), "le projet ouvert se sert de ses sons : refuse");
    asked.clear();
    w->sequencer.setPatternAt (0, 0, [] { seq::Pattern p; p.rows[0][0] = seq::Cell { 60, 100, 1, 0 }; return p; }());
    w->transport->play();
    ft::wait (200);
    ft::check (! w->renameTitle (dir + "/LE_VOISIN_DU_DESSUS.fuzzy", "X") && asked.value (0).contains ("Press Stop"), "en lecture : refuse");
    w->transport->stop();

    ft::section ("Affichage d'un nom de 24 lettres");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    const int before = w->minimumSizeHint().width();
    asked.clear();
    w->renameTitle (dir + "/LE_VOISIN_DU_DESSUS.fuzzy", "WWWW-LES-EAUX-DU-NIL-WWW");
    ft::wait (300);
    ft::check (w->project.name.size() == 24 && w->minimumSizeHint().width() == before, QString ("la fenetre ne s'elargit pas (%1)").arg (before));
    w->setlistView->setEditing (false);
    ft::wait (300);
    w->setlistView->grab().save ("nom1_setlist.png");
    w->grab().save ("nom1_fenetre.png");
    w->filePressed();
    ft::wait (200);
    {
        fuzzy::control::Canvas c;
        w->paintFileRight (c, QColor (255, 102, 0));
        ft::check (12 + fuzzy::control::Canvas::textWidth (w->project.name.toStdString(), 2) <= 480, "l'ecran de la Maschine : il tient");
    }
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
})
