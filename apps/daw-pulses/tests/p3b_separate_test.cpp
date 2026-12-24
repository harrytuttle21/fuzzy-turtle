// P3b (23/12) : un processus par instrument, cote appli : l'option et ses exceptions (au prochain lancement), le plantage
// d'un instrument (pad muet, message, Restart Plugin, enregistrement), la fenetre d'essai ouverte depuis Settings.
#include "harness.h"
#include "plugins.h"

#include <QTreeWidget>

namespace
{
QByteArray plug (const char* name, bool synth = true)
{
    return QString ("<PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\" version=\"1.2\" uid=\"1\" isInstrument=\"%2\"/>").arg (name).arg (synth).toUtf8();
}
QString put (const QString& path, const QByteArray& text)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    return path;
}
int sent (ft::FakeEngine& fake, const QString& file)
{
    int n = 0;
    for (const auto& m : fake.only ("/fuzzy/proto/sample"))
        n += m.args.contains (file) ? 1 : 0;
    return n;
}
}

FT_TEST_MAIN ("p3b_separate_test", {
    ft::FakeEngine fake;
    QTemporaryDir dir;
    auto w = ft::makeWindow();
    put (plugins::listFile(), "<KNOWNPLUGINS>" + plug ("Kontakt 8") + plug ("Massive X") + plug ("Reverb", false) + "</KNOWNPLUGINS>");

    ft::section ("1. L'option : eteinte au depart, au prochain lancement");
    ft::check (! w->engine->separatePlugins && ! w->engine->startArguments ("Carte").contains ("--separate-plugins"), "au depart : tout dans le moteur");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    auto* mode = page->findChild<QComboBox*> ("instrumentProcesses");
    auto* keep = page->findChild<QPushButton*> ("keepInside");
    auto* later = page->findChild<QLabel*> ("processLater");
    auto* list = page->findChild<QTreeWidget*>();
    ft::check (mode->currentIndex() == 0 && later->isHidden(), "In the audio engine, rien a relancer");
    mode->setCurrentIndex (1);
    emit mode->activated (1);
    ft::check (plugins::separate() && ! later->isHidden() && ! w->engine->separatePlugins, "choisie : dit de relancer l'appli, rien ne change avant");
    ft::check (! w->engine->startArguments ({}).contains ("--separate-plugins"), "meme si le moteur est relance entre-temps");
    const auto choose = [&] (const char* name) { list->clearSelection(); const auto f = list->findItems (name, Qt::MatchExactly); f.first()->setSelected (true); return f.first(); };
    choose ("Reverb");
    ft::check (keep->isEnabled() && ! keep->isChecked(), "un effet aussi peut rester dans le moteur (P3c)");
    choose ("Massive X");
    ft::check (keep->isEnabled() && ! keep->isChecked(), "un instrument : possible");
    keep->click();
    ft::check (plugins::keptInside() == QStringList ("VST3|Massive X") && keep->isChecked()
                   && list->findItems ("Massive X", Qt::MatchExactly).first()->text (4).contains ("Kept in the audio engine"), "Massive X reste dans le moteur, c'est ecrit");
    page->resize (1000, 620);
    page->grab().save ("p3b_manager.png");
    page.reset();
    w.reset();
    w = ft::makeWindow (false);
    ft::check (w->engine->startArguments ("Carte").join (" ").endsWith ("--output Carte --separate-plugins --inside VST3|Massive X"), "appli relancee : " + w->engine->startArguments ("Carte").mid (4).join (" "));
    page.reset (w->prefPlugins());
    ft::check (page->findChild<QComboBox*> ("instrumentProcesses")->currentIndex() == 1 && page->findChild<QLabel*> ("processLater")->isHidden(), "l'option est appliquee");
    page.reset();

    // Plante alors qu'il vient de revenir (P3d) : il reste coupe. Le retour automatique est dans p3d_restart_test
    const auto cut = [&] (int kind, int a, int b, const char* name)
    {
        const int key = kind == 0 ? a * 16 + b - 1 : 256 + a * 4 + b;
        w->revivals.insert (key, { w->pluginPathAt (key), false, false, QDateTime::currentMSecsSinceEpoch() });
        emit w->engine->pluginCrashed (kind, a, b, name);
    };
    ft::section ("2. Un instrument plante : son pad seulement");
    const QString kontakt = put (dir.path() + "/k.fzplugin", "<FUZZYPLUGIN name=\"Kontakt 8\">" + plug ("Kontakt 8") + "<STATE>abc</STATE></FUZZYPLUGIN>");
    w->state.samples[4] = kontakt;
    w->selectGroup (0);
    w->refreshAll();
    w->syncSamples();
    ft::wait (100);
    fake.clear();
    cut (0, 0, 5, "Kontakt 8");
    ft::check (w->crashedPlugins.contains (4) && w->toastText.contains ("KONTAKT 8 CRASHED") && w->toastText.contains ("A 05"), "Maschine : " + w->toastText);
    ft::check (w->statusBar()->currentMessage().contains ("Restart Plugin") && w->engineCrashes.isEmpty(), "ordinateur : " + w->statusBar()->currentMessage());
    const auto uses = w->projectPlugins();
    ft::check (uses.size() == 1 && uses[0].places[0].bad && w->pluginUseStatus (uses[0]).contains ("crashed"), "Project Plugins : " + w->pluginUseStatus (uses.value (0)));
    w->syncSamples();
    ft::wait (60);
    ft::check (sent (fake, kontakt) == 0, "coupe : pas relance tout seul");
    w->restartPlugin (4);
    ft::wait (60);
    ft::check (sent (fake, kontakt) == 1 && ! w->crashedPlugins.contains (4) && ! w->pluginErrors.contains (4), "Restart Plugin : rouvert avec son fichier");
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    cut (0, 0, 5, "Kontakt 8");
    fake.clear();
    w->openPluginWindow (0, 5);
    ft::wait (60);
    ft::check (sent (fake, kontakt) == 1 && w->pendingPluginWindow == 4, "bouton Plugin sur un pad plante : relance, puis sa fenetre");
    QString said;
    QTimer::singleShot (100, w.get(), [&said] { if (auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { said = box->text() + box->informativeText(); box->accept(); } });
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "crashed while opening");
    ft::check (said.contains ("Kontakt 8"), "une fenetre le dit");
    ft::check (! plugins::loadCrashDate ("Kontakt 8").isEmpty(), "plante en s'ouvrant : signale dans le Manager");
    cut (1, 3, 0, "Reverb");
    ft::check (w->crashedPlugins.isEmpty() && w->crashedFx.isEmpty(), "effet deja retire : rien");
    cut (0, 0, 5, "Kontakt 8");
    emit w->engine->stopped ("test");
    ft::check (w->crashedPlugins.isEmpty() && ! w->pluginErrors.contains (4), "moteur relance : tout repart");

    ft::section ("2b. Un effet plante (P3c) : le son continue sans lui");
    const QString verb = put (dir.path() + "/v.fzplugin", "<FUZZYPLUGIN name=\"Reverb\">" + plug ("Reverb", false) + "<STATE>abc</STATE></FUZZYPLUGIN>");
    const QString other = put (dir.path() + "/o.fzplugin", "<FUZZYPLUGIN name=\"Reverb\">" + plug ("Reverb", false) + "<STATE>def</STATE></FUZZYPLUGIN>");
    const auto sentFxFile = [&] (const QString& file) { int n = 0; for (const auto& m : fake.only ("/fuzzy/proto/fx/set")) n += m.args.contains (file) ? 1 : 0; return n; };
    w->state.fxPath[16][0] = verb;
    w->state.fxPath[16][1] = other;
    w->syncFx();
    ft::wait (60);
    fake.clear();
    cut (1, 16, 0, "Reverb");
    ft::check (w->crashedFx.contains (64) && w->toastText == "REVERB CRASHED AGAIN: EFFECT SKIPPED", "Maschine : " + w->toastText);
    ft::check (w->statusBar()->currentMessage().contains ("Restart Effect"), "ordinateur : " + w->statusBar()->currentMessage());
    bool told = false;
    for (const auto& u : w->projectPlugins())
        told |= u.info.name == "Reverb" && u.places.size() == 2 && u.places[0].status.contains ("Restart Effect") && ! u.places[1].bad;
    ft::check (told, "Project Plugins : l'effet plante, pas l'autre");
    w->syncFx();
    ft::wait (40);
    ft::check (sentFxFile (verb) == 0, "coupe : pas relance tout seul");
    w->moveFx (16, 0, 1);
    ft::check (w->crashedFx == QSet<int> ({ 65 }) && w->fxErrors.contains (65) && ! w->fxErrors.contains (64), "deplace : le plantage suit l'effet");
    w->restartFx (16, 1);
    ft::wait (60);
    ft::check (sentFxFile (verb) == 1 && w->crashedFx.isEmpty() && ! w->fxErrors.contains (65), "Restart Effect : rouvert avec son fichier");
    cut (1, 16, 1, "Reverb");
    fake.clear();
    w->openFxWindow (16, 1);
    ft::wait (60);
    ft::check (sentFxFile (verb) == 1 && w->pendingFxWindow == 65, "Open Window sur un effet plante : relance, puis sa fenetre");
    w->pendingFxWindow = -1;
    cut (1, 16, 1, "Reverb");
    emit w->engine->stopped ("test");
    ft::check (w->crashedFx.isEmpty() && ! w->fxErrors.contains (65), "moteur relance : tout repart");

    ft::section ("3. La fenetre d'essai, ouverte depuis Settings");
    bool inside = false;
    QTimer::singleShot (200, w.get(), [&]
    {
        QWidget* settings = QApplication::activeModalWidget();
        w->showProcessTest();
        auto* d = w->findChild<QDialog*> ("processTest");
        inside = settings && d && d->parentWidget() == settings;
        if (settings)
            settings->close();
    });
    w->openSettings (5);
    ft::wait (100);
    ft::check (inside, "elle appartient a Settings : utilisable, et devant");
    ft::check (! w->findChild<QDialog*> ("processTest") && ! w->processTest, "Settings ferme : elle aussi");
    w->showProcessTest();
    ft::check (w->findChild<QDialog*> ("processTest")->parentWidget() == w.get(), "sinon : a la fenetre principale");
})
