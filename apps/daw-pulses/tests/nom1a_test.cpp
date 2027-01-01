// NOM1a (1/1/2027, 0.9.41) : dossier du projet ouvert renomme dans le Finder : l'appli suit en revenant devant (choix 1a), a l'arret
// seulement ; Cmd+S ne recree plus un dossier a l'ancien nom ; dossier introuvable : Save le dit.
#include "harness.h"
#include "plugins.h"

#include <QJsonDocument>

namespace
{
QJsonObject json (const QString& f)
{
    QFile in (f);
    return in.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (in.readAll()).object() : QJsonObject();
}
QStringList folders (const QString& dir) { return QDir (dir).entryList ({ "*.fuzzy" }, QDir::Dirs, QDir::Name); }
void wav (const QString& path)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    if (f.open (QIODevice::WriteOnly))
        f.write ("RIFF");
}
}

FT_TEST_MAIN ("nom1a_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString dir = QFileInfo (tmp.path()).canonicalFilePath() + "/Projects";
    QDir().mkpath (dir);
    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", dir);
    w->metroButton->setChecked (false);
    const auto back = [&]                            // on revient dans l'appli
    {
        emit qApp->applicationStateChanged (Qt::ApplicationActive);
        ft::wait (500);
    };
    const auto move = [&] (const QString& a, const QString& b) { return QDir().rename (dir + "/" + a + ".fuzzy", dir + "/" + b + ".fuzzy"); };
    QStringList asked;
    QTimer boxes;
    QObject::connect (&boxes, &QTimer::timeout, [&]
    {
        if (auto* m = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
        {
            asked << m->text();
            if (auto* no = m->button (QMessageBox::Cancel))
                no->click();
            else
                m->close();
        }
        else if (auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget()))   // « Save the changes? »
        {
            asked << d->windowTitle();
            d->reject();
        }
    });
    boxes.start (30);
    // Le moteur enregistre les plugins : il repond
    QTimer engine;
    QObject::connect (&engine, &QTimer::timeout, [&]
    {
        fake.read();
        const auto seen = fake.messages;
        for (const auto& m : seen)
        {
            const bool effect = m.address == "/fuzzy/proto/fx/save";
            if (! effect && m.address != "/fuzzy/proto/plugin/save")
                continue;
            const QString to = m.args[2].toString();
            QFile f (to);
            if (! QFile::exists (to) && f.open (QIODevice::WriteOnly))
                f.write ("PLUGIN");
            if (effect)
                emit w->engine->fxSaved (m.arg (0), m.arg (1), to, true);
            else
                emit w->engine->pluginSaved (m.arg (0), m.arg (1), to, true);
        }
    });
    engine.start (25);

    ft::section ("Un titre avec un sample, un synthe, un effet, un bloc audio ; un voisin qui se sert du sample");
    wav (dir + "/ANCIEN.fuzzy/samples/kick.wav");
    wav (dir + "/ANCIEN.fuzzy/samples/voix.wav");
    const QString synth = plugins::newSound (plugins::instruments()[0]);
    const QString fx = plugins::newSound (plugins::builtIn()[0]);
    QDir().mkpath (dir + "/ANCIEN.fuzzy/plugins");
    QFile::copy (synth, dir + "/ANCIEN.fuzzy/plugins/A-02.fzplugin");
    QFile::copy (fx, dir + "/ANCIEN.fuzzy/plugins/FX-A-1.fzplugin");
    w->state.samples[0] = dir + "/ANCIEN.fuzzy/samples/kick.wav";
    w->project.name = "VOISIN";
    w->project.fromApp (w->sequencer, w->state, 120);
    QString error;
    w->project.save (dir, error);
    w->state.samples[1] = dir + "/ANCIEN.fuzzy/plugins/A-02.fzplugin";
    w->state.fxPath[0][0] = dir + "/ANCIEN.fuzzy/plugins/FX-A-1.fzplugin";
    session::MultiTrack track;
    session::Clip clip;
    clip.file = dir + "/ANCIEN.fuzzy/samples/voix.wav";
    clip.length = 4;
    track.clips << clip;
    w->state.multi << track;
    w->project.name = "ANCIEN";
    w->project.fromApp (w->sequencer, w->state, 120);
    w->project.save (dir, error);
    w->setlistCreate ("Concert");
    w->setlist.add (dir + "/ANCIEN.fuzzy");
    w->setlist.add (dir + "/VOISIN.fuzzy");
    w->setlistChanged();
    w->openProjectFile (dir + "/ANCIEN.fuzzy/project.json", true);
    ft::wait (200);

    ft::section ("Renomme dans le Finder, puis retour dans l'appli");
    w->state.groupVolume[0] = 50;                    // pas enregistre
    ft::check (w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "un volume change, pas enregistre");
    const QByteArray disk = QJsonDocument (json (dir + "/ANCIEN.fuzzy/project.json")).toJson();
    ft::check (move ("ANCIEN", "12-LES-EAUX-DU-NIL"), "le Finder renomme");
    fake.clear();
    back();
    const QString now = dir + "/12-LES-EAUX-DU-NIL.fuzzy";
    ft::check (w->project.name == "12-LES-EAUX-DU-NIL" && w->windowTitle().startsWith ("12-LES-EAUX-DU-NIL") && w->projectLabel->text().startsWith ("12-LES-EAUX-DU-NIL"), "le nom affiche suit : " + w->windowTitle());
    ft::check (w->project.file == now + "/project.json" && asked.isEmpty(), "sans question");
    ft::check (w->state.samples[0] == now + "/samples/kick.wav" && w->state.samples[1] == now + "/plugins/A-02.fzplugin" && w->state.fxPath[0][0] == now + "/plugins/FX-A-1.fzplugin"
               && w->state.multi[0].clips[0].file == now + "/samples/voix.wav" && w->missingFiles().isEmpty(), "sample, synthe, effet et bloc audio : a la nouvelle place");
    fake.read();
    bool again = false;
    bool sample = false;
    for (const auto& m : fake.messages)
        for (const auto& a : m.args)
        {
            again = again || a.toString().endsWith (".fzplugin");
            sample = sample || a.toString() == now + "/samples/kick.wav";
        }
    ft::check (! again && sample, "les plugins ne sont pas rouverts ; le sample est relu");
    ft::check (w->state.groupVolume[0] == 50 && w->project.modified (w->sequencer, w->state, w->bpmBox->value()) && QJsonDocument (json (now + "/project.json")).toJson() == disk, "le changement est toujours la, et toujours pas enregistre");
    w->state.groupVolume[0] = 100;
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "remis : plus rien a enregistrer (renommer n'est pas modifier)");
    ft::check (w->setlist.titles[0].name == "12-LES-EAUX-DU-NIL" && w->setlist.titles[0].found() && json (dir + "/Setlists/Concert.fzsetlist")["titles"].toArray()[0].toObject()["path"].toString() == "12-LES-EAUX-DU-NIL.fuzzy", "la setlist suit");
    ft::check (QSettings().value ("lastProject").toString() == now + "/project.json" && QSettings().value ("recentProjects").toStringList().contains (now + "/project.json"), "Open Recent aussi");
    ft::check (json (dir + "/VOISIN.fuzzy/project.json")["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject()["sample"].toString() == now + "/samples/kick.wav" && w->setlistRun.message.contains ("VOISIN"), "VOISIN aussi, et c'est dit : " + w->setlistRun.message);

    ft::section ("Cmd+S juste apres : le bon dossier, un seul");
    w->state.groupVolume[0] = 61;
    move ("12-LES-EAUX-DU-NIL", "NIL");
    ft::check (w->saveProject() && folders (dir) == QStringList { "NIL.fuzzy", "VOISIN.fuzzy" } && json (dir + "/NIL.fuzzy/project.json")["groups"].toObject()["A"].toObject()["volume"].toInt() == 61, "Save dans NIL.fuzzy : " + folders (dir).join (", "));
    ft::check (w->project.name == "NIL" && json (dir + "/NIL.fuzzy/project.json")["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject()["sample"].toString() == "samples/kick.wav", "chemins relatifs");

    ft::section ("En lecture : rien avant le Stop ; Cmd+Z suit");
    w->sequencer.setPatternAt (0, 0, [] { seq::Pattern p; p.rows[0][0] = seq::Cell { 60, 100, 1, 0 }; return p; }());
    w->transport->play();
    ft::wait (100);
    {
        MainWindow::UndoStep step;
        step.sounds.push_back ({ 0, w->takeSound (0, 1) });
        w->undoStack.push_back (step);
    }
    move ("NIL", "SCENE");
    fake.clear();
    back();
    ft::check (w->transport->playing() && w->project.name == "NIL", "ca joue : rien ne bouge");
    w->transport->stop();
    ft::wait (500);
    ft::check (w->project.name == "SCENE" && w->missingFiles().isEmpty(), "au Stop : il suit");
    ft::check (w->undoStack.back().sounds[0].second.sample == dir + "/SCENE.fuzzy/samples/kick.wav", "Cmd+Z rendra le sample a sa nouvelle place");
    w->transport->play();
    ft::wait (100);
    move ("SCENE", "SCENE2");
    fake.clear();
    ft::check (w->saveProject() && w->transport->playing() && folders (dir) == QStringList { "SCENE2.fuzzy", "VOISIN.fuzzy" }, "Cmd+S en jouant : dans le bon dossier, sans arreter");
    const auto reread = [&] { fake.read(); int n = 0; for (const auto& m : fake.messages) for (const auto& a : m.args) n += a.toString() == dir + "/SCENE2.fuzzy/samples/kick.wav"; return n; };
    ft::check (reread() == 0, "aucun sample relu pendant la lecture");
    w->transport->stop();
    ft::wait (300);
    ft::check (reread() > 0, "relu au Stop");

    ft::section ("Dossier introuvable : Save le dit, et ne recree rien");
    QDir().rename (dir + "/SCENE2.fuzzy", tmp.path() + "/ailleurs");
    back();
    ft::check (asked.isEmpty() && w->project.name == "SCENE2", "revenir dans l'appli : aucune fenetre");
    w->state.groupVolume[0] = 33;
    ft::check (! w->saveProject() && asked.size() == 1 && asked[0].contains ("not there any more") && folders (dir) == QStringList { "VOISIN.fuzzy" }, "Save : un avertissement, pas de dossier vide");
    asked.clear();
    w->setlistNext();
    ft::wait (300);
    ft::check (w->project.name == "SCENE2" && ! asked.isEmpty(), "NEXT avec des changements : la question, rien n'est perdu");
    QDir().rename (tmp.path() + "/ailleurs", dir + "/SCENE2.fuzzy");
    asked.clear();
    ft::check (w->saveProject() && asked.isEmpty(), "disque rebranche : Save marche");

    ft::section ("Un autre dossier prend l'ancien nom ; un dossier copie");
    QDir().mkpath (dir + "/COPIE.fuzzy");
    QFile::copy (dir + "/SCENE2.fuzzy/project.json", dir + "/COPIE.fuzzy/project.json");
    move ("SCENE2", "VRAI");
    move ("COPIE", "SCENE2");
    back();
    ft::check (w->project.name == "VRAI", "c'est le vrai dossier qui est suivi : " + w->project.name);
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
})
