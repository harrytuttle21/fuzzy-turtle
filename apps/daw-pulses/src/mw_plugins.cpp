// Fuzzy John DAW Pulses — fenetre principale : plugins qui ne s'ouvrent pas (RC4b3).
// Le meme plugin est cherche ailleurs sur l'ordinateur ; ses reglages ne se perdent pas a l'enregistrement.
// Licence : GPLv3.
#include "main_window_local.h"
#include "plugin_tester.h"

#include <QSaveFile>

QString MainWindow::afterPluginError (const QString& file, const QString& error, const QString& place, const QString& title)
{
    QString path = file;
    const bool second = triedPlugins.contains (file);   // celui essaye a la place ne s'ouvre pas non plus
    if (second)
    {
        path = triedPlugins.take (file);
        otherFormat.remove (file);
    }
    const plugins::Info wanted = plugins::infoOf (path);
    if (! second)
        if (const auto same = plugins::findElsewhere (wanted, true); ! same.name.isEmpty())
            if (const QString made = plugins::withSettingsOf (same, path); ! made.isEmpty())
            {   // meme format, range ailleurs : tout de suite, avec ses reglages
                triedPlugins.insert (made, path);
                return made;
            }
    const QString name = plugins::nameOf (path);
    QMessageBox box (QMessageBox::Warning, title,
                     tr ("%1 (%2) could not be opened:\n%3").arg (name.isEmpty() ? tr ("The plugin") : name, place, plugins::whyNotOpened (path, error)),
                     QMessageBox::NoButton, this);
    const auto other = second ? plugins::Info() : plugins::findElsewhere (wanted, false);
    if (other.name.isEmpty())
    {
        box.addButton (QMessageBox::Ok);
        box.exec();
        return path;
    }
    // Choix 1a : un autre format n'a pas les memes reglages : on demande
    const QString format = plugins::shortFormat (other.format);
    box.setInformativeText (tr ("Its %1 version is installed. Use it instead? It starts with its default settings: "
                                "the %2 settings cannot be used by another format. They are kept in the project (plugins/old).")
                                .arg (format, plugins::shortFormat (wanted.format)));
    auto* use = box.addButton (tr ("Use the %1 Version").arg (format), QMessageBox::AcceptRole);
    auto* no = box.addButton (tr ("Keep As Is"), QMessageBox::RejectRole);
    box.setDefaultButton (no);
    box.setEscapeButton (no);
    box.exec();
    const QString made = box.clickedButton() == use ? plugins::newSound (other) : QString();
    if (made.isEmpty())
        return path;
    plugins::setSyncOn (made, plugins::syncOn (path));   // P2
    triedPlugins.insert (made, path);
    otherFormat.insert (made, path);
    return made;
}

// --- P3b (23/12) : le processus d'un instrument a plante : son pad se tait, tout le reste joue --------------
// --- P3d (24/12) : un plugin qui plante revient tout seul (choix 2a : meme pendant la lecture) ----------------
QString MainWindow::pluginPathAt (int key) const
{
    using session::State;
    if (key < 0 || key >= kGroups * 16 + State::kFxChains * State::kFxSlots)
        return {};
    const int fx = key - kGroups * 16;
    return fx < 0 ? state.samples[(size_t) key] : state.fxPath[(size_t) (fx / State::kFxSlots)][(size_t) (fx % State::kFxSlots)];
}

bool MainWindow::restarting (int key) const
{
    const Revival r = revivals.value (key);
    return r.waiting && r.path == pluginPathAt (key);
}

void MainWindow::onPluginCrashed (int kind, int a, int b, const QString& name, bool frozen)
{
    using session::State;
    const bool fx = kind == 1;
    if (fx ? a < 0 || a >= State::kFxChains || b < 0 || b >= State::kFxSlots : kind != 0 || a < 0 || a > 15 || b < 1 || b > 16)
        return;
    const int slot = fx ? a * State::kFxSlots + b : a * 16 + b - 1, key = fx ? kGroups * 16 + slot : slot;
    const bool test = crashTests.remove (key);
    const QString path = pluginPathAt (key);
    if (! plugins::isPluginSound (path))
        return;                                      // retire entre-temps
    if (! test)
        plugins::markOwnCrash (name);                // ⚠ dans Settings > Plugins > Manager (nombre, date)
    (fx ? crashedFx : crashedPlugins).insert (slot);
    (fx ? fxErrors : pluginErrors).insert (slot, frozen ? tr ("it stopped answering") : tr ("it crashed"));   // enregistrer : son dernier fichier est garde, et c'est dit
    if (int& pending = fx ? pendingFxWindow : pendingPluginWindow; pending == slot)
        pending = -1;
    const QString where = fx ? fxPlace (a, b) : enginePlace (slot), shown = name.toUpper().left (18);
    const QString did = frozen ? "FROZE" : "CRASHED";
    const Revival before = revivals.take (key);
    const bool again = before.path == path && before.backAt > 0 && QDateTime::currentMSecsSinceEpoch() - before.backAt < kRevivalMs;
    if (! again)
    {
        revivals.insert (key, { path, true, true, 0 });
        if (fx)
            restartFx (a, b);
        else
            restartPlugin (slot);
        toast (QString ("%1 %2, RESTARTING").arg (shown, did));
        statusBar()->showMessage ((frozen ? tr ("%1 (%2) stopped answering: it restarts by itself, everything else plays.")
                                          : tr ("%1 (%2) crashed: it restarts by itself, everything else plays.")).arg (name, where), 20000);
        return;
    }
    if (fx)
    {
        toast (QString ("%1 %2 AGAIN: EFFECT SKIPPED").arg (shown, did));
        statusBar()->showMessage (tr ("%1 (%2) crashed twice within a minute: the sound goes on without this effect. Right-click it in the Mixer > Restart Effect.").arg (name, where), 20000);
        updateMixers();
        return;
    }
    toast (QString ("%1 %2 AGAIN: %3 IS SILENT").arg (shown, did, where));
    statusBar()->showMessage (tr ("%1 (%2) crashed twice within a minute: this pad is silent, everything else plays. Right-click the pad > Restart Plugin.").arg (name, where), 20000);
    refreshAll();
}

// La reponse du moteur a une ouverture. Relance automatique ratee : il reste coupe, sans fenetre qui bloque en plein concert
bool MainWindow::pluginCameBack (int key, const QString& name, const QString& error)
{
    if (! restarting (key))
        return false;
    Revival& r = revivals[key];
    r.waiting = false;
    const bool fx = key >= kGroups * 16;
    const int slot = fx ? key - kGroups * 16 : key;
    const QString where = fx ? fxPlace (slot / session::State::kFxSlots, slot % session::State::kFxSlots) : enginePlace (slot), shown = name.toUpper().left (18);
    if (error.isEmpty())
    {
        r.backAt = QDateTime::currentMSecsSinceEpoch();
        toast (QString ("%1 IS BACK").arg (shown));
        if (maschineMode == ModeParams && prmKind == (fx ? 1 : 0) && (fx ? prmA * session::State::kFxSlots + prmB : prmA * 16 + prmB - 1) == slot)
        {
            prmTotal = -2;                           // ses parametres, relus
            paramsRequest();
        }
        statusBar()->showMessage (tr ("%1 (%2) is back, with the settings of its last save.").arg (name, where), 8000);
        return false;
    }
    const bool automatic = r.automatic;
    revivals.remove (key);
    if (! automatic)
        return false;                                // demande a la main : la fenetre habituelle
    (fx ? crashedFx : crashedPlugins).insert (slot);
    (fx ? fxErrors : pluginErrors).insert (slot, error);
    toast (QString ("%1 DID NOT COME BACK").arg (shown));
    statusBar()->showMessage ((fx ? tr ("%1 (%2) could not restart (%3): the sound goes on without it. Right-click it in the Mixer > Restart Effect.")
                                  : tr ("%1 (%2) could not restart (%3): this pad is silent. Right-click the pad > Restart Plugin.")).arg (name, where, error), 20000);
    return true;
}

bool MainWindow::canCrashPlugin (int key) const
{
    const QString path = pluginPathAt (key);
    if (! engine->running() || ! engine->separatePlugins || ! plugins::isPluginSound (path) || pluginOff (path) || restarting (key))
        return false;
    const int fx = key - kGroups * 16;
    if (fx < 0 ? pluginErrors.contains (key) : fxErrors.contains (fx))
        return false;
    const auto info = plugins::infoOf (path);
    return ! engine->keptInside.contains (info.format + "|" + info.name);
}

void MainWindow::crashPlugin (int key)
{
    using session::State;
    if (! canCrashPlugin (key))
        return;
    crashTests.insert (key);
    const int fx = key - kGroups * 16;
    if (fx < 0)
        engine->crashTest (0, key / 16, key % 16 + 1);
    else
        engine->crashTest (1, fx / State::kFxSlots, fx % State::kFxSlots);
}

void MainWindow::restartPlugin (int slot)
{
    if (slot < 0 || slot >= (int) state.samples.size() || ! plugins::isPluginSound (state.samples[(size_t) slot]))
        return;
    crashedPlugins.remove (slot);
    pluginErrors.remove (slot);
    if (! restarting (slot))                         // P3d : a la main
        revivals.insert (slot, { state.samples[(size_t) slot], true, false, 0 });
    sentSamples[(size_t) slot] = "?";                // rouvert avec les reglages de son fichier
    statusBar()->showMessage (tr ("Restarting %1 (%2)...").arg (plugins::nameOf (state.samples[(size_t) slot]), enginePlace (slot)), 5000);
    syncSamples();
    refreshAll();
}

void MainWindow::restartFx (int chain, int slot)
{
    using session::State;
    const QString path = state.fxPath[(size_t) chain][(size_t) slot];
    if (path.isEmpty())
        return;
    crashedFx.remove (chain * State::kFxSlots + slot);
    fxErrors.remove (chain * State::kFxSlots + slot);
    if (const int key = kGroups * 16 + chain * State::kFxSlots + slot; ! restarting (key))
        revivals.insert (key, { path, true, false, 0 });
    sentFx[(size_t) chain][(size_t) slot] = "?";     // rouvert avec les reglages de son fichier
    statusBar()->showMessage (tr ("Restarting %1 (%2)...").arg (plugins::nameOf (path), fxPlace (chain, slot)), 5000);
    syncFx();
    updateMixers();
}

void MainWindow::retryClosedPlugins()
{
    crashedPlugins.clear();                          // P3b
    crashedFx.clear();
    revivals.clear();                                // P3d
    for (auto it = pluginErrors.cbegin(); it != pluginErrors.cend(); ++it)
        sentSamples[(size_t) it.key()] = "?";
    for (auto it = fxErrors.cbegin(); it != fxErrors.cend(); ++it)
        sentFx[(size_t) (it.key() / session::State::kFxSlots)][(size_t) (it.key() % session::State::kFxSlots)] = "?";
    pluginErrors.clear();
    fxErrors.clear();
    triedPlugins.clear();
    otherFormat.clear();
}

// --- Enregistrer : les fichiers sont lus avant que le moteur n'en ecrive un seul ---------------------------
MainWindow::PluginFile MainWindow::readPluginFile (const QString& file, const QString& target) const
{
    PluginFile out;
    out.from = file;
    out.sync = plugins::syncOn (file);               // P2 : lu avant tout (un fichier peut etre la cible d'un autre)
    const auto read = [] (const QString& path)
    {
        QFile f (path);
        return f.open (QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    if (QDir::cleanPath (file) != QDir::cleanPath (target))   // deja a sa place : rien a copier
        out.data = read (file);
    if (const QString old = otherFormat.value (file); ! old.isEmpty())
    {
        out.keep = old;
        out.keepData = read (old);
        out.keepFormat = plugins::shortFormat (plugins::infoOf (old).format);   // maintenant : ce fichier peut etre la cible
    }
    return out;
}

QString MainWindow::writePluginFile (const PluginFile& file, const QString& target)
{
    keepOldFormat (file, target);
    if (QDir::cleanPath (file.from) == QDir::cleanPath (target))   // P2 : (un autre a pu ecrire sous ce nom entre-temps)
        plugins::setSyncOn (file.from, file.sync);
    if (file.data.isEmpty())
        return file.from;                            // deja a sa place, ou illisible : le chemin ne change pas
    QDir().mkpath (QFileInfo (target).absolutePath());
    QSaveFile f (target);
    if (! f.open (QIODevice::WriteOnly) || f.write (file.data) != file.data.size() || ! f.commit())
        return file.from;
    plugins::forgetName (target);
    plugins::setSyncOn (target, file.sync);
    return target;
}

void MainWindow::keepOldFormat (const PluginFile& file, const QString& target)
{
    // Plugin remplace par un autre format : l'ancien fichier va dans plugins/old (« A-05 VST3.fzplugin »)
    if (file.keepData.isEmpty())
        return;
    const QString dir = QFileInfo (target).absolutePath() + "/old", base = QFileInfo (target).completeBaseName();
    QDir().mkpath (dir);
    QString path = dir + "/" + base + " " + file.keepFormat + ".fzplugin";
    for (int n = 2; QFile::exists (path); ++n)
    {
        QFile same (path);
        if (same.open (QIODevice::ReadOnly) && same.readAll() == file.keepData)
            break;
        path = dir + "/" + base + " " + file.keepFormat + QString (" %1.fzplugin").arg (n);
    }
    QSaveFile f (path);
    if (! f.open (QIODevice::WriteOnly) || f.write (file.keepData) != file.keepData.size() || ! f.commit())
        return;
    otherFormat.remove (file.from);
    otherFormat.insert (target, path);               // Save As ensuite : il est copie aussi
}

// --- P1a (22/12) : essai des plugins (Settings > Plugins > Manager ; plugin_tester.h) ------------------
bool MainWindow::canTestPlugins()
{
    if (! transport->playing())
        return true;
    QMessageBox::information (this, tr ("Test Plugins"), tr ("Stop the playback first: the test uses the processor."));
    return false;
}

void MainWindow::testPlugin (const QString& key)
{
    if (! canTestPlugins())
        return;
    for (const auto& p : plugins::load())
        if (p.key() == key)
        {
            const QString file = plugins::newSound (p);
            if (! file.isEmpty())
                pluginTester->start ({ { key, p.name, p.version, file, true } });
            return;
        }
}

void MainWindow::testProjectPlugins()
{
    if (! canTestPlugins())
        return;
    // Un essai par plugin, meme s'il sert sur plusieurs pads : avec son plus gros fichier (le plus de reglages)
    QMap<QString, PluginTester::Item> found;
    const auto add = [&found] (const QString& path)
    {
        if (! plugins::isPluginSound (path))
            return;
        const plugins::Info info = plugins::infoOf (path);
        if (info.name.isEmpty())
            return;
        auto& item = found[info.key()];
        if (item.soundFile.isEmpty() || QFileInfo (path).size() > QFileInfo (item.soundFile).size())
            item = { info.key(), info.name, info.version, path, false };
    };
    for (const QString& s : state.samples)
        add (s);
    for (const auto& chain : state.fxPath)
        for (const QString& f : chain)
            add (f);
    if (found.isEmpty())
    {
        QMessageBox::information (this, tr ("Test Plugins"), tr ("The open project has no plugin."));
        return;
    }
    if (! pluginTester)
        pluginTester = new PluginTester (this);
    pluginTester->start (found.values());
}
