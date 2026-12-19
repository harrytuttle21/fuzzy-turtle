// RC5e3 (19/12) : quel plugin a fait planter le moteur pendant son chargement.
// Le moteur (--crash-note) note « loading » avant d'ouvrir un plugin, « done » une fois ouvert et son preset charge.
// Apres un plantage, l'appli lit ce fichier : message, marque ⚠ dans le Manager ; 2 fois le meme son = lui seul
// mis de cote (choix 1b) ; la marque n'est qu'un avertissement (choix 2a).
#include "harness.h"
#include "plugins.h"

namespace
{
using S = session::State;

QString make (const QString& path, const QString& name)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\"/><STATE>s</STATE></FUZZYPLUGIN>")
                 .arg (name).toUtf8());
    return path;
}

QString line (const char* what, int slot, qint64 ms, const QString& name, const QString& file)
{
    return QString ("%1\t%2\t%3\t%4\t%5\n").arg (what).arg (slot).arg (ms).arg (name, file);
}

void writeNote (const QString& text)
{
    QFile f (plugins::loadingNoteFile());
    f.open (QIODevice::WriteOnly | QIODevice::Truncate);
    f.write (text.toUtf8());
}

struct CloseBoxes                                    // ferme les fenetres, garde leurs textes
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

void parse()
{
    ft::section ("1. Lecture du fichier du moteur");
    const qint64 t = 1'000'000;
    auto s = plugins::loadSuspect (line ("loading", 4, t, "Lofi Keys 2", "/p/A-05.fzplugin"), t + 100);
    ft::check (s.slot == 4 && s.sure && s.name == "Lofi Keys 2" && s.file == "/p/A-05.fzplugin", "en cours de chargement : c'est lui (sur)");
    s = plugins::loadSuspect (line ("loading", 4, t, "A", "/a") + line ("done", 4, t + 10, "A", "/a")
                              + line ("loading", 5, t + 20, "B", "/b") + "done\t5\t12", t + 30);
    ft::check (s.slot == 5 && s.sure, "ligne coupee a la fin : ignoree, B est en cause");
    s = plugins::loadSuspect (line ("loading", 4, t, "A", "/a") + line ("done", 4, t + 10, "A", "/a")
                              + line ("loading", 6, t + 20, "B", "/b") + line ("done", 6, t + 30, "B", "/b"), t + 3400);
    ft::check (s.slot == 6 && ! s.sure, "tout fini, B ouvert il y a 3,4 s : B, probable");
    s = plugins::loadSuspect (line ("loading", 4, t, "A", "/a") + line ("done", 4, t + 10, "A", "/a"), t + 60000);
    ft::check (s.slot == -1, "ouvert il y a une minute : personne");
    ft::check (plugins::loadSuspect ({}, t).slot == -1, "fichier vide : personne");
}

void restart()
{
    ft::section ("2. Plantage au chargement : message, marque, puis lui seul mis de cote");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    plugins::forgetLoadCrash ("Lofi Keys 2");
    const QString lofi = make (tmp.path() + "/P.fuzzy/plugins/A-05.fzplugin", "Lofi Keys 2");
    const QString other = make (tmp.path() + "/P.fuzzy/plugins/A-06.fzplugin", "Other");
    w->state.samples[S::index (0, 5)] = lofi;
    w->state.samples[S::index (0, 6)] = other;
    w->syncSamples();
    ft::wait (50);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    writeNote (line ("loading", 5, now - 900, "Other", other) + line ("done", 5, now - 800, "Other", other)
               + line ("loading", 4, now - 500, "Lofi Keys 2", lofi));
    w->restartAfterCrash();
    const QString msg = w->statusBar()->currentMessage();
    ft::check (msg.contains ("Lofi Keys 2 (A 05) crashed the audio engine while loading"), "barre d'etat : " + msg);
    ft::check (w->toastText == "ENGINE CRASHED: LOFI KEYS 2", "Maschine : " + w->toastText);
    ft::check (! plugins::loadCrashDate ("Lofi Keys 2").isEmpty(), "marque ⚠ : " + plugins::loadCrashDate ("Lofi Keys 2"));
    ft::check (w->setAsidePlugins.isEmpty() && ! w->pluginsSuspended, "1er plantage : rien de mis de cote");

    writeNote (line ("loading", 4, QDateTime::currentMSecsSinceEpoch() - 300, "Lofi Keys 2", lofi));
    w->restartAfterCrash();                          // 2e plantage du meme son, dans la minute
    ft::check (w->setAsidePlugins.contains (lofi), "2e plantage : Lofi Keys 2 mis de cote");
    ft::check (! w->pluginsSuspended, "les autres plugins ne sont pas coupes (avant : tous coupes)");
    ft::check (boxes.texts.isEmpty(), "aucune fenetre a fermer (jeu en live) : " + boxes.texts.join (" | "));
    ft::check (w->statusBar()->currentMessage().contains ("set aside"), "barre d'etat : " + w->statusBar()->currentMessage());
    ft::check (w->toastText == "LOFI KEYS 2 SET ASIDE", "Maschine : " + w->toastText);
    fake.clear();
    w->syncSamples (true);                           // ce que le moteur relance recoit
    ft::wait (50);
    ft::check (sentFor (fake, 0, 5).isEmpty(), "A 05 : rien n'est envoye (muet) : " + sentFor (fake, 0, 5));
    ft::check (sentFor (fake, 0, 6) == other, "A 06 : l'autre plugin rejoue");
    ft::check (w->state.samples[S::index (0, 5)] == lofi, "le pad garde son son dans le projet");
    w->unsavedPlugins.clear();
    w->addUnsaved (lofi, "A 05", {}, true);
    ft::check (! w->unsavedPlugins.isEmpty() && w->unsavedPlugins.first().why.contains ("Set aside"),
               "liste a l'enregistrement : " + (w->unsavedPlugins.isEmpty() ? QString() : w->unsavedPlugins.first().why));
}

void effect()
{
    ft::section ("3. Un effet (Master, effet 2)");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    const QString fx = make (tmp.path() + "/P.fuzzy/plugins/FX-MASTER-2.fzplugin", "Crushy");
    w->state.fxPath[(size_t) S::kMasterFx][1] = fx;
    const int slot = 256 + S::kMasterFx * 4 + 1;
    w->syncFx();                                     // l'effet tournait
    ft::wait (50);
    for (int i = 0; i < 2; ++i)
    {
        writeNote (line ("done", slot, QDateTime::currentMSecsSinceEpoch() - 2000, "Crushy", fx));
        w->restartAfterCrash();
        if (i == 0)
            ft::check (w->statusBar()->currentMessage().contains ("Crushy (Master, effect 2) probably crashed"), "probable : " + w->statusBar()->currentMessage());
    }
    ft::check (w->setAsidePlugins.contains (fx), "2 fois : l'effet est mis de cote");
    fake.clear();
    w->syncFx (true);
    ft::wait (50);
    QString sent = "(rien)";
    for (const auto& m : fake.only ("/fuzzy/proto/fx/set"))
        if (m.arg (0) == S::kMasterFx && m.arg (1) == 1)
            sent = m.args.value (2).toString();
    ft::check (sent.isEmpty(), "le moteur ne le recoit pas : " + sent);
}

void unknown()
{
    ft::section ("4. Coupable inconnu : l'ancienne regle reste (2 plantages = tous les plugins coupes)");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    w->state.samples[S::index (0, 5)] = make (tmp.path() + "/A.fzplugin", "Some");
    QFile::remove (plugins::loadingNoteFile());
    w->restartAfterCrash();
    ft::check (w->toastText == "AUDIO ENGINE CRASHED: RESTARTING", "message d'avant : " + w->toastText);
    w->restartAfterCrash();
    ft::wait (100);
    ft::check (w->pluginsSuspended && boxes.texts.size() == 1, "2e plantage : tous coupes, comme avant");
}

void manager()
{
    ft::section ("5. Settings > Plugins > Manager : ⚠ Crashed while loading, Clear Warning");
    const QString list = plugins::listFile();
    const QString backup = list + ".rc5e3-test";
    QFile::remove (backup);
    const bool had = QFile::rename (list, backup);
    QDir().mkpath (QFileInfo (list).absolutePath());
    QFile f (list);
    f.open (QIODevice::WriteOnly);
    f.write ("<?xml version=\"1.0\"?>\n<KNOWNPLUGINS><PLUGIN name=\"Lofi Keys 2\" format=\"VST3\" manufacturer=\"Clark Audio\" "
             "file=\"/x/Lofi Keys 2.vst3\" isInstrument=\"1\"/><PLUGIN name=\"Good\" format=\"VST3\" manufacturer=\"M\" "
             "file=\"/x/Good.vst3\" isInstrument=\"1\"/></KNOWNPLUGINS>\n");
    f.close();
    auto w = ft::makeWindow();                       // (reglages remis a zero : marquer apres)
    plugins::markLoadCrash ("Lofi Keys 2");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    page->resize (900, 520);
    page->show();
    auto* tree = page->findChild<QTreeWidget*>();
    auto* button = page->findChild<QPushButton*> ("clearLoadWarning");
    const auto item = [&] (const QString& name) -> QTreeWidgetItem*
    {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem (i)->text (0) == name) return tree->topLevelItem (i);
        return nullptr;
    };
    ft::check (item ("Lofi Keys 2") && item ("Lofi Keys 2")->text (4).contains ("Crashed while loading"), "Status : " + (item ("Lofi Keys 2") ? item ("Lofi Keys 2")->text (4) : "?"));
    ft::check (item ("Lofi Keys 2") && item ("Lofi Keys 2")->checkState (0) == Qt::Checked, "toujours coche (simple avertissement)");
    ft::check (button && ! button->isEnabled(), "rien de choisi : bouton gris");
    tree->setCurrentItem (item ("Good"));
    ft::check (! button->isEnabled(), "plugin sans marque : gris");
    tree->setCurrentItem (item ("Lofi Keys 2"));
    ft::check (button->isEnabled(), "plugin marque : actif");
    ft::wait (50);
    page->grab().save ("rc5e3_manager.png");
    button->click();
    ft::wait (50);
    ft::check (plugins::loadCrashDate ("Lofi Keys 2").isEmpty() && item ("Lofi Keys 2") && item ("Lofi Keys 2")->text (4).isEmpty(), "Clear Warning : la marque part");
    QFile::remove (list);
    if (had)
        QFile::rename (backup, list);
}
} // namespace

FT_TEST_MAIN ("rc5e3_test",
    QTemporaryDir noteDir;
    qputenv ("FUZZY_CRASH_NOTE", (noteDir.path() + "/engine-loading.txt").toUtf8());
    parse();
    restart();
    effect();
    unknown();
    manager();
)
