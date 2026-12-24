// P3d (24/12) : un plugin qui plante (ou se bloque) revient tout seul ; coupe au 2e plantage en une minute ; relance ratee sans
// fenetre ; compteur du Manager ; bouton Crash Test.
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
}

FT_TEST_MAIN ("p3d_restart_test", {
    ft::FakeEngine fake;
    QTemporaryDir dir;
    auto w = ft::makeWindow();
    plugins::setSeparate (true);                     // l'option, appliquee au lancement suivant
    w.reset();
    w = ft::makeWindow (false);
    put (plugins::listFile(), "<KNOWNPLUGINS>" + plug ("Kontakt 8") + plug ("Massive X") + plug ("Reverb", false) + "</KNOWNPLUGINS>");
    const QString kontakt = put (dir.path() + "/k.fzplugin", "<FUZZYPLUGIN name=\"Kontakt 8\">" + plug ("Kontakt 8") + "<STATE>abc</STATE></FUZZYPLUGIN>");
    const QString verb = put (dir.path() + "/v.fzplugin", "<FUZZYPLUGIN name=\"Reverb\">" + plug ("Reverb", false) + "<STATE>abc</STATE></FUZZYPLUGIN>");
    const auto sent = [&] (const char* address, const QString& file) { ft::wait (60); int n = 0; for (const auto& m : fake.only (address)) n += m.args.contains (file) ? 1 : 0; return n; };
    const int fxKey = 16 * 16 + 16 * 4 + 1;          // master, 2e effet
    w->state.samples[4] = kontakt;
    w->state.fxPath[16][1] = verb;
    w->selectGroup (0);
    w->refreshAll();
    w->syncSamples();
    w->syncFx();
    ft::wait (80);
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    emit w->engine->fxLoaded (16, 1, "Reverb", "");
    ft::check (! w->toastText.contains ("IS BACK"), "ouverture normale : pas de message de retour");

    ft::section ("1. Un instrument plante : il revient tout seul");
    fake.clear();
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (w->toastText == "KONTAKT 8 CRASHED, RESTARTING", "Maschine : " + w->toastText);
    ft::check (w->statusBar()->currentMessage().contains ("restarts by itself"), "ordinateur : " + w->statusBar()->currentMessage());
    ft::check (sent ("/fuzzy/proto/sample", kontakt) == 1 && w->restarting (4) && ! w->crashedPlugins.contains (4), "son fichier est redemande au moteur, tout de suite");
    ft::check (w->pluginUseStatus (w->projectPlugins().value (0)).contains ("restarting"), "Project Plugins : restarting...");
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    ft::check (w->toastText == "KONTAKT 8 IS BACK" && ! w->restarting (4) && w->pluginErrors.isEmpty(), "Maschine : " + w->toastText);
    ft::check (plugins::ownCrashCount ("Kontakt 8") == 1 && ! plugins::ownCrashDate ("Kontakt 8").isEmpty() && plugins::playCrashCount ("Kontakt 8") == 0, "compte pour le Manager");

    ft::section ("2. Une 2e fois dans la minute : il reste coupe");
    fake.clear();
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (w->toastText.contains ("KONTAKT 8 CRASHED AGAIN") && w->toastText.contains ("IS SILENT") && w->crashedPlugins.contains (4), "Maschine : " + w->toastText);
    ft::check (sent ("/fuzzy/proto/sample", kontakt) == 0 && w->statusBar()->currentMessage().contains ("Restart Plugin"), "pas de 3e essai ; " + w->statusBar()->currentMessage());
    w->restartPlugin (4);
    ft::check (sent ("/fuzzy/proto/sample", kontakt) == 1, "Restart Plugin : a la main");
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    ft::check (w->toastText == "KONTAKT 8 IS BACK", "il est revenu");
    w->revivals[4].backAt -= 61000;
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (w->toastText == "KONTAKT 8 CRASHED, RESTARTING", "plus d'une minute apres : relance de nouveau");

    ft::section ("3. La relance rate : pas de fenetre");
    bool box = false;
    QTimer::singleShot (50, w.get(), [&box] { if (auto* m = QApplication::activeModalWidget()) { box = true; m->close(); } });
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "crashed while opening");
    ft::wait (100);
    ft::check (! box && w->toastText == "KONTAKT 8 DID NOT COME BACK" && w->crashedPlugins.contains (4) && w->pluginErrors.contains (4), "Maschine : " + w->toastText + ", rien ne bloque");
    ft::check (w->state.samples[4] == kontakt && w->revivals.isEmpty(), "son fichier reste, Restart Plugin possible");

    ft::section ("4. Effet bloque, puis effet deplace");
    fake.clear();
    emit w->engine->pluginCrashed (1, 16, 1, "Reverb", true);
    ft::check (w->toastText == "REVERB FROZE, RESTARTING" && w->restarting (fxKey) && sent ("/fuzzy/proto/fx/set", verb) == 1, "Maschine : " + w->toastText);
    w->moveFx (16, 1, 0);
    ft::check (w->restarting (fxKey - 1) && ! w->restarting (fxKey), "deplace pendant sa relance : elle le suit");
    emit w->engine->fxLoaded (16, 0, "Reverb", "");
    ft::check (w->toastText == "REVERB IS BACK", "Maschine : " + w->toastText);
    emit w->engine->pluginCrashed (1, 16, 0, "Reverb");
    ft::check (w->toastText == "REVERB CRASHED AGAIN: EFFECT SKIPPED" && w->crashedFx.contains (64), "Maschine : " + w->toastText);
    w->restartFx (16, 0);
    emit w->engine->fxLoaded (16, 0, "Reverb", "");
    w->state.fxPath[16][0] = "";
    emit w->engine->pluginCrashed (1, 16, 0, "Reverb");
    ft::check (w->crashedFx.isEmpty(), "retire entre-temps : rien");
    w->state.fxPath[16][0] = verb;

    ft::section ("5. Crash Test, dans View > Project Plugins");
    w->restartPlugin (4);
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    w->revivals.clear();
    ft::check (w->canCrashPlugin (4) && w->canCrashPlugin (fxKey - 1) && ! w->canCrashPlugin (5), "possible pour un plugin ouvert, pas pour un pad vide");
    w->engine->keptInside = QStringList ("VST3|Kontakt 8");
    ft::check (! w->canCrashPlugin (4), "garde dans le moteur : non (il couperait tout)");
    w->engine->keptInside.clear();
    w->showProjectPlugins();
    auto* d = w->findChild<QDialog*> ("projectPlugins");
    auto* button = d->findChild<QPushButton*> ("crashTest");
    auto* tree = d->findChild<QTreeWidget*>();
    ft::check (! button->isEnabled(), "aucun plugin choisi : gris");
    tree->findItems ("Kontakt 8", Qt::MatchExactly).first()->setSelected (true);
    ft::check (button->isEnabled(), "Kontakt choisi : actif");
    d->grab().save ("p3d_project_plugins.png");
    const int counted = plugins::ownCrashCount ("Kontakt 8");
    fake.clear();
    const auto answer = [&] (QMessageBox::StandardButton b) { QTimer::singleShot (50, w.get(), [b] { if (auto* m = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) m->button (b)->click(); }); };
    answer (QMessageBox::Cancel);
    button->click();
    ft::wait (40);
    ft::check (fake.only ("/fuzzy/proto/plugin/crash").empty(), "Cancel : rien");
    answer (QMessageBox::Ok);
    button->click();
    ft::wait (40);
    const auto asked = fake.only ("/fuzzy/proto/plugin/crash");
    ft::check (asked.size() == 1 && asked[0].args == QVariantList ({ 0, 0, 5 }), "OK : demande au moteur, A 05");
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (w->toastText == "KONTAKT 8 CRASHED, RESTARTING" && plugins::ownCrashCount ("Kontakt 8") == counted, "comme un vrai plantage, mais il ne compte pas dans le Manager");
    d->close();

    ft::section ("6. Settings > Plugins > Manager");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    auto* list = page->findChild<QTreeWidget*>();
    auto* line = list->findItems ("Kontakt 8", Qt::MatchExactly).first();
    ft::check (line->text (4).contains (QString::fromUtf8 ("⚠ Crashed or froze %1 time(s)").arg (counted)), line->text (4));
    line->setSelected (true);
    page->findChild<QPushButton*> ("clearLoadWarning")->click();
    ft::check (plugins::ownCrashCount ("Kontakt 8") == 0, "Clear Warning : efface");
    emit w->engine->stopped ("test");
    ft::check (w->revivals.isEmpty(), "moteur relance : le compte repart");
})
