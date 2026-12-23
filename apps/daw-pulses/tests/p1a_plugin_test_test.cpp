// P1a (22/12) : Settings > Plugins > Manager : Test Plugin et Test Project Plugins (un processus a part par plugin ; ici
// un faux moteur en shell) : resultats dans la colonne Status, plantage nomme, blocage, Stop, Play qui arrete tout.
#include "harness.h"
#include "plugins.h"
#include "plugin_tester.h"

#include <QTreeWidget>

namespace
{
void put (const QString& path, const QByteArray& text, bool program = false)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    f.close();
    if (program)
        QFile::setPermissions (path, QFile::permissions (path) | QFile::ExeOwner);
}
QByteArray plug (const char* name, bool synth = true)
{
    return QString ("<PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\" version=\"1.2\" uid=\"1\" isInstrument=\"%2\"/>").arg (name).arg (synth).toUtf8();
}
QString sound (const QString& path, const char* name, int size, bool synth = true)
{
    put (path, "<FUZZYPLUGIN name=\"" + QByteArray (name) + "\">" + plug (name, synth) + "<STATE>" + QByteArray (size, 'a') + "</STATE></FUZZYPLUGIN>");
    return path;
}
bool waitEnd (PluginTester& t, int ms = 8000)
{
    for (int k = 0; k < ms / 20 && t.running(); ++k)
        ft::wait (20);
    ft::wait (60);
    return ! t.running();
}
}

FT_TEST_MAIN ("p1a_plugin_test_test", {
    ft::FakeEngine fake;
    QTemporaryDir dir;
    put (plugins::listFile(), "<KNOWNPLUGINS>" + plug ("Good") + plug ("CloseCrash") + plug ("OpenFail") + plug ("Stuck") + plug ("Early") + plug ("Later") + plug ("Reverb", false) + "</KNOWNPLUGINS>");
    const QString log = dir.path() + "/log.txt";
    const QString engine = dir.path() + "/engine.sh";
    put (engine, ("#!/bin/sh\n[ \"$1\" = --test-plugin ] || exit 0\necho \"$2\" >> '" + log + "'\necho 'STEP 0 open 2'\n"
                  "if grep -q 'name=\"Good\"\\|name=\"Reverb\"' \"$2\"; then echo 'OPENED 1240'; echo 'STEP 50 play 5'; echo 'OPENED 90'; sleep 0.2; echo PASS; exit 0; fi\n"
                  "if grep -q 'name=\"CloseCrash\"' \"$2\"; then echo 'STEP 40 close 20'; kill -SEGV $$; fi\n"
                  "if grep -q 'name=\"Early\"' \"$2\"; then case \"$4\" in '') echo 'STEP 3 close 2'; kill -SEGV $$;; 5,10,20) echo 'STEP 3 after 5'; kill -SEGV $$;; 10,20) echo PASS; exit 0;; esac; fi\n"
                  "if grep -q 'name=\"OpenFail\"' \"$2\"; then echo 'FAIL no licence'; exit 2; fi\n"
                  "if grep -q 'name=\"Later\"' \"$2\"; then echo 'STEP 9 open 5'; echo 'STEP 23 open 10'; exec sleep 30; fi\n"
                  "echo 'STEP 10 rate 10'; exec sleep 30\n").toUtf8(), true);
    auto w = ft::makeWindow();
    qputenv ("FUZZY_ENGINE", engine.toUtf8());
    std::unique_ptr<QWidget> page (w->prefPlugins());
    auto* list = page->findChild<QTreeWidget*>();
    auto* one = page->findChild<QPushButton*> ("testPlugin");
    auto* all = page->findChild<QPushButton*> ("testProjectPlugins");
    auto* stop = page->findChild<QPushButton*> ("stopPluginTest");
    PluginTester& t = *w->pluginTester;
    const auto row = [&] (const char* name) { const auto f = list->findItems (name, Qt::MatchExactly); return f.isEmpty() ? nullptr : f.first(); };
    const auto status = [&] (const char* name) { auto* r = row (name); return r ? r->text (4) : QString ("?"); };
    const auto pick = [&] (const char* name) { list->clearSelection(); row (name)->setSelected (true); };
    const auto lines = [&] { QFile f (log); f.open (QIODevice::ReadOnly); return QString::fromUtf8 (f.readAll()).split ('\n', Qt::SkipEmptyParts); };

    ft::section ("1. Test Plugin : un plugin de la liste");
    ft::check (one && all && stop && ! one->isEnabled() && all->isEnabled() && ! stop->isEnabled(), "boutons : rien de choisi");
    pick ("Good");
    ft::check (one->isEnabled(), "plugin choisi : Test Plugin");
    one->click();
    ft::check (t.running() && stop->isEnabled() && ! one->isEnabled() && ! all->isEnabled(), "essai en cours : Stop seulement");
    ft::check (waitEnd (t) && status ("Good").contains ("Test OK, opens in 1.2 s ("), "Good : " + status ("Good"));
    ft::check (one->isEnabled() && ! stop->isEnabled(), "fini, la ligne reste choisie");
    ft::check (lines().size() == 1 && ! QFile::exists (lines().first()), "le fichier provisoire est efface");
    ft::check (row ("Good")->checkState (0) == Qt::Checked, "toujours coche");

    ft::section ("2. Plantage, refus, blocage");
    pick ("CloseCrash");
    one->click();
    ft::check (waitEnd (t) && status ("CloseCrash").contains ("crashed (closing, after 20 s open)"), "CloseCrash : " + status ("CloseCrash"));
    ft::check (row ("CloseCrash")->checkState (0) == Qt::Checked, "pas desactive");
    pick ("OpenFail");
    one->click();
    ft::check (waitEnd (t) && status ("OpenFail").contains ("did not open: no licence"), "OpenFail : " + status ("OpenFail"));
    QFile::remove (log);
    pick ("Early");
    one->click();
    ft::check (waitEnd (t) && status ("Early").contains ("Test OK when open for 10 s or more") && lines().size() == 3, "Early : plante a 2 et 5 s, bon a partir de 10 s (3 essais)");
    t.silentMs = 400;
    pick ("Stuck");
    one->click();
    ft::check (waitEnd (t) && status ("Stuck").contains ("no answer for 2 min (changing the sample rate)"), "Stuck : " + status ("Stuck"));
    pick ("Later");
    one->click();
    ft::check (waitEnd (t) && status ("Later").contains ("(opening no. 3)"), "Later : bloque a la 3e ouverture");
    t.silentMs = PluginTester::kSilentMs;
    pick ("CloseCrash");
    auto* clear = page->findChild<QPushButton*> ("clearLoadWarning");
    ft::check (clear->isEnabled(), "Clear Warning possible");
    clear->click();
    ft::check (status ("CloseCrash").isEmpty() && status ("Good").contains ("Test OK"), "Clear Warning : le resultat s'efface, les autres restent");

    ft::section ("3. Test Project Plugins : un essai par plugin, avec ses reglages");
    QFile::remove (log);
    w->state.samples[3] = sound (dir.path() + "/p/small.fzplugin", "Good", 10);
    w->state.samples[20] = sound (dir.path() + "/p/big.fzplugin", "Good", 500);
    w->state.samples[40] = sound (dir.path() + "/p/crash.fzplugin", "CloseCrash", 10);
    w->state.fxPath[2][1] = sound (dir.path() + "/p/fx.fzplugin", "Reverb", 10, false);
    all->click();
    ft::wait (30);
    for (int k = 0; k < 400 && ! t.lastText().startsWith ("Test finished"); ++k)
        ft::wait (20);
    const QStringList did = lines();
    ft::check (did.size() == 3 && did.contains (dir.path() + "/p/big.fzplugin") && did.contains (dir.path() + "/p/fx.fzplugin"), QString ("3 plugins, le plus gros fichier (%1)").arg (did.size()));
    ft::check (t.lastText().contains ("2 OK") && t.lastText().contains ("CloseCrash"), t.lastText());
    ft::check (status ("Reverb").contains ("Test OK") && status ("CloseCrash").contains ("crashed"), "resultats dans la liste");
    ft::check (QFile::exists (dir.path() + "/p/big.fzplugin"), "les fichiers du projet restent");

    ft::section ("4. Stop, et Play passe avant");
    pick ("Stuck");
    one->click();
    ft::wait (100);
    stop->click();
    ft::check (! t.running() && t.lastText() == "Test stopped.", "Stop");
    one->click();
    ft::wait (100);
    ft::check (t.running(), "essai relance");
    w->transport->play();
    ft::wait (100);
    ft::check (! t.running(), "Play : l'essai s'arrete");
    w->transport->stop();
    ft::wait (50);
    page->resize (900, 500);
    page->grab().save ("p1a_manager.png");
    page.reset();                                    // la fenetre des reglages fermee : l'essai continue
    w->testPlugin ("VST3|/x/Good.vst3|Good");
    ft::check (t.running() && waitEnd (t), "reglages fermes : l'essai va au bout");
    return ft::finish ("p1a_plugin_test_test");
})
