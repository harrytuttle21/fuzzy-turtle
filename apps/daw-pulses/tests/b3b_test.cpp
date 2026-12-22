// 3b (22/12) : apres un plantage du moteur en jeu (coupable inconnu), l'appli lit le rapport de macOS (.ips) et
// nomme le plugin (ici Lofi Keys 2, comme le rapport du 22/12, 10 h 40). Choix 1b : au 2e plantage du meme plugin
// dans la seance, lui seul est mis de cote (les autres plugins rejouent) ; choix 2 : ⚠ du Manager avec nombre et
// date. Sans rapport (ou sans plugin dedans) : la regle d'avant (2 plantages en une minute = tous coupes).
#include "harness.h"
#include "plugins.h"
#include "crash_report.h"

namespace
{
using S = session::State;

QString make (const QString& path, const QString& name)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"AudioUnit\" file=\"AudioUnit:Synths/aumu,lofi,Clrk\"/><STATE>s</STATE></FUZZYPLUGIN>")
                 .arg (name).toUtf8());
    return path;
}

// Rapport .ips raccourci (meme forme que celui du Mac Intel) : fil 2 plante, dans le plugin (image 1)
QByteArray ips (const QString& crashedImage)
{
    QJsonArray images {
        QJsonObject { { "path", "/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3/Contents/MacOS/Kontakt 8" }, { "name", "Kontakt 8" } },
        QJsonObject { { "path", crashedImage }, { "name", QFileInfo (crashedImage).fileName() } },
        QJsonObject { { "path", "/Users/USER/*/Fuzzy DAW Pulses.app/Contents/Helpers/fuzzy_pad_sound" }, { "name", "fuzzy_pad_sound" } },
        QJsonObject { { "path", "/usr/lib/system/libsystem_kernel.dylib" }, { "name", "libsystem_kernel.dylib" } } };
    auto frames = [] (std::initializer_list<int> idx)
    {
        QJsonArray a;
        for (int i : idx)
            a.append (QJsonObject { { "imageIndex", i } });
        return a;
    };
    QJsonArray threads {
        QJsonObject { { "frames", frames ({ 3, 2 }) } },                                  // fil principal
        QJsonObject { { "name", "SC3 TaskScheduler Worker" }, { "frames", frames ({ 3, 0 }) } },
        QJsonObject { { "name", "Javascript Thread" }, { "triggered", true }, { "frames", frames ({ 1, 1, 1, 3 }) } } };
    QJsonObject body { { "procName", "fuzzy_pad_sound" }, { "faultingThread", 2 }, { "threads", threads }, { "usedImages", images } };
    return QByteArray ("{\"app_name\":\"fuzzy_pad_sound\",\"bug_type\":\"309\"}\n") + QJsonDocument (body).toJson();
}

void clearReports (const QString& dir)            // un rapport d'avant ne doit pas etre pris pour le suivant
{
    for (const QString& f : QDir (dir).entryList (QDir::Files))
        QFile::remove (dir + "/" + f);
}

void writeReport (const QString& dir, const QString& name, const QByteArray& text)
{
    QFile f (dir + "/" + name);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}

struct CloseBoxes
{
    CloseBoxes()
    {
        QObject::connect (&t, &QTimer::timeout, [this]
        {
            if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { texts << b->text(); b->accept(); }
        });
        t.start (30);
    }
    QTimer t;
    QStringList texts;
};

QString sentFor (ft::FakeEngine& fake, int g, int pad)
{
    QString out = "(rien)";
    for (const auto& m : fake.only ("/fuzzy/proto/sample"))
        if (m.arg (0) == g && m.arg (1) == pad)
            out = m.args.value (2).toString();
    return out;
}

const QString kLofi = "/Library/Audio/Plug-Ins/Components/Lofi Keys 2.component/Contents/MacOS/Lofi Keys 2";

void parse()
{
    ft::section ("1. Lecture d'un rapport .ips");
    auto r = crashreport::parse (ips (kLofi));
    ft::check (r.parsed && r.plugin == "Lofi Keys 2" && r.thread == "Javascript Thread", "plugin : " + r.plugin + " / fil : " + r.thread);
    r = crashreport::parse (ips ("/Users/USER/*/Fuzzy DAW Pulses.app/Contents/Helpers/fuzzy_pad_sound"));
    ft::check (r.parsed && r.plugin.isEmpty() && r.inEngine, "plante dans le moteur lui-meme");
    r = crashreport::parse (ips ("/usr/lib/system/libdispatch.dylib"));
    ft::check (r.plugin.isEmpty() && ! r.inEngine && r.library == "libdispatch.dylib", "plante dans une bibliotheque : " + r.library);
    ft::check (! crashreport::parse ("{\"app_name\":\"x\"}\n{\"procNa").parsed, "rapport pas fini d'ecrire : pas lu");
    ft::check (crashreport::pluginName ("/Library/Audio/Plug-Ins/VST3/Surge XT.vst3/Contents/MacOS/Surge XT") == "Surge XT", "nom d'un VST3");
}

void playCrash (const QString& dir)
{
    ft::section ("2. Plantage en jeu : le rapport nomme Lofi Keys 2 ; au 2e, lui seul est mis de cote");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    plugins::forgetLoadCrash ("Lofi Keys 2");
    QFile::remove (plugins::loadingNoteFile());      // pas de chargement en cours : coupable inconnu sans le rapport
    const QString lofi = make (tmp.path() + "/P.fuzzy/plugins/A-03.fzplugin", "Lofi Keys 2");
    const QString other = make (tmp.path() + "/P.fuzzy/plugins/A-04.fzplugin", "Surge XT");
    w->state.samples[S::index (0, 3)] = lofi;
    w->state.samples[S::index (0, 4)] = other;
    w->syncSamples();
    ft::wait (50);

    clearReports (dir);
    w->restartAfterCrash();
    ft::check (w->crashWatch && w->crashWatch->isActive(), "l'appli attend le rapport de macOS");
    ft::wait (1500);
    ft::check (w->crashWatch->isActive(), "pas encore de rapport : elle attend toujours");
    writeReport (dir, "fuzzy_pad_sound-2026-12-22-104013.ips", ips (kLofi));
    ft::wait (1300);
    ft::check (! w->crashWatch->isActive(), "rapport trouve");
    QString msg = w->statusBar()->currentMessage();
    ft::check (msg.contains ("Lofi Keys 2 (A 03) crashed the audio engine"), "barre d'etat : " + msg);
    ft::check (w->toastText == "ENGINE CRASHED: LOFI KEYS 2", "Maschine : " + w->toastText);
    ft::check (plugins::playCrashCount ("Lofi Keys 2") == 1 && ! plugins::playCrashDate ("Lofi Keys 2").isEmpty(),
               "⚠ du Manager : 1 fois, " + plugins::playCrashDate ("Lofi Keys 2"));
    ft::check (w->setAsidePlugins.isEmpty() && ! w->pluginsSuspended, "1er plantage : rien de coupe (choix 1b)");

    w->restartAfterCrash();                          // 2e plantage, dans la minute
    ft::check (! w->pluginsSuspended, "2e plantage : on attend le rapport au lieu de tout couper (avant : tous coupes)");
    writeReport (dir, "fuzzy_pad_sound-2026-12-22-104513.ips", ips (kLofi));
    ft::wait (1300);
    ft::check (w->setAsidePlugins.contains (lofi) && ! w->pluginsSuspended, "Lofi Keys 2 seul mis de cote");
    ft::check (w->toastText == "LOFI KEYS 2 SET ASIDE", "Maschine : " + w->toastText);
    ft::check (boxes.texts.isEmpty(), "aucune fenetre a fermer (jeu en live)");
    ft::check (plugins::playCrashCount ("Lofi Keys 2") == 2, "⚠ : 2 fois");
    fake.clear();
    w->syncSamples (true);
    ft::wait (50);
    ft::check (sentFor (fake, 0, 3).isEmpty() && sentFor (fake, 0, 4) == other, "A 03 muet, A 04 rejoue");
    ft::check (w->state.samples[S::index (0, 3)] == lofi, "le pad garde son son dans le projet");
}

void noReport (const QString& dir)
{
    ft::section ("3. Rapport sans plugin, ou pas de rapport : la regle d'avant");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    QFile::remove (plugins::loadingNoteFile());
    w->state.samples[S::index (0, 5)] = make (tmp.path() + "/A.fzplugin", "Some");
    clearReports (dir);
    w->restartAfterCrash();
    writeReport (dir, "fuzzy_pad_sound-2026-12-22-110000.ips", ips ("/usr/lib/system/libdispatch.dylib"));
    ft::wait (1300);
    ft::check (w->statusBar()->currentMessage().contains ("libdispatch.dylib"), "barre d'etat : " + w->statusBar()->currentMessage());
    ft::check (! w->pluginsSuspended, "un seul plantage : rien de coupe");
    w->restartAfterCrash();
    writeReport (dir, "fuzzy_pad_sound-2026-12-22-110030.ips", ips ("/usr/lib/system/libdispatch.dylib"));
    ft::wait (1300);
    ft::check (w->pluginsSuspended && boxes.texts.size() == 1, "2 plantages sans plugin nomme : tous coupes, comme avant");
    // Le moteur lui-meme : couper les plugins ne servirait a rien
    auto w2 = ft::makeWindow();
    w2->state.samples[S::index (0, 5)] = w->state.samples[S::index (0, 5)];
    clearReports (dir);
    for (int i = 0; i < 2; ++i)
    {
        w2->restartAfterCrash();
        writeReport (dir, QString ("fuzzy_pad_sound-2026-12-22-11010%1.ips").arg (i), ips ("/x/fuzzy_pad_sound"));
        ft::wait (1300);
    }
    ft::check (! w2->pluginsSuspended && w2->statusBar()->currentMessage().contains ("by itself"), "moteur lui-meme : " + w2->statusBar()->currentMessage());
}

void manager()
{
    ft::section ("4. Manager : ⚠ avec le nombre et la date ; Clear Warning efface tout");
    const QString list = plugins::listFile();
    const QString backup = list + ".b3b-test";
    QFile::remove (backup);
    const bool had = QFile::rename (list, backup);
    QDir().mkpath (QFileInfo (list).absolutePath());
    QFile f (list);
    f.open (QIODevice::WriteOnly);
    f.write ("<?xml version=\"1.0\"?>\n<KNOWNPLUGINS><PLUGIN name=\"Lofi Keys 2\" format=\"AudioUnit\" manufacturer=\"Clark Audio\" "
             "file=\"AudioUnit:Synths/aumu,lofi,Clrk\" isInstrument=\"1\"/></KNOWNPLUGINS>\n");
    f.close();
    auto w = ft::makeWindow();
    plugins::markPlayCrash ("Lofi Keys 2");
    plugins::markPlayCrash ("Lofi Keys 2");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    page->resize (900, 520);
    page->show();
    auto* tree = page->findChild<QTreeWidget*>();
    auto* button = page->findChild<QPushButton*> ("clearLoadWarning");
    QTreeWidgetItem* item = tree->topLevelItemCount() > 0 ? tree->topLevelItem (0) : nullptr;
    ft::check (item && item->text (4).contains ("Crashed the audio engine 2 time(s), last"), "Status : " + (item ? item->text (4) : "?"));
    tree->setCurrentItem (item);
    ft::check (button->isEnabled(), "Clear Warning actif");
    page->grab().save ("b3b_manager.png");
    button->click();
    ft::wait (50);
    ft::check (plugins::playCrashCount ("Lofi Keys 2") == 0, "Clear Warning : efface");
    QFile::remove (list);
    if (had)
        QFile::rename (backup, list);
}
}

FT_TEST_MAIN ("b3b_test", {
    QTemporaryDir reports;
    qputenv ("FUZZY_CRASH_DIR", reports.path().toUtf8());
    parse();
    playCrash (reports.path());
    noReport (reports.path());
    manager();
    qunsetenv ("FUZZY_CRASH_DIR");
    return ft::finish ("b3b_test");
})
