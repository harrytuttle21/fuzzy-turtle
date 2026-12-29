// Fuzzy John DAW Pulses — effets en insert (V5b, 01/12/2026). Licence : GPLv3.
//
// 4 effets VST3 / AU par groupe (chaines 0-15) et 4 sur le master (chaine 16). Chaque effet est
// un fichier .fzplugin (comme un instrument plugin) ; le moteur les fait tourner dans l'ordre 1 -> 4,
// apres le melange du groupe. Dans le Mixer : 4 cases sous chaque voie et sous le master.
//   clic sur une case vide = choisir un effet ; clic sur un effet = sa fenetre ;
//   point a droite = bypass ; clic droit = menu (fenetre, bypass, remplacer, retirer).
// Seuls les effets coches dans Settings > Plugins > Manager sont proposes.
#include "live_fx.h"
#include "main_window.h"

#include "engine_link.h"
#include "mixer_view.h"
#include "plugins.h"
#include "settings_dialog.h"                // V6u : fxTailsRingOut

#include <QDateTime>
#include <QTreeWidget>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QFile>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

using session::State;

QString MainWindow::fxChainName (int chain) const
{
    if (chain == State::kMasterFx)
        return QStringLiteral ("MASTER");
    if (chain < State::kMasterFx)
        return session::groupName (chain);
    if (chain >= State::kBusFxBase)                      // BUS1
        return state.busTitle (chain - State::kBusFxBase);
    if (chain >= State::kMultiFxBase)                    // RC4b2 (avant : « A2-01 », comme un son du groupe A2)
        return tr ("Multi Audio %1").arg (chain - State::kMultiFxBase + 1);
    const int i = chain - State::kSoundFxBase;           // V5g : un son, « A-05 »
    return QString ("%1-%2").arg (session::groupName (i / 16)).arg (i % 16 + 1, 2, 10, QChar ('0'));
}

// RC4b2 : nom du fichier des reglages (FX-<nom>-1.fzplugin). Avant, la piste 1 de Multi Audio et le son 01 du
// groupe A2 ecrivaient le meme fichier : l'un effacait les reglages de l'autre.
QString MainWindow::fxFileName (int chain) const
{
    if (chain >= State::kBusFxBase)                      // BUS1 : pas son nom, qui peut changer
        return QString ("BUS-%1").arg (chain - State::kBusFxBase + 1);
    return chain >= State::kMultiFxBase ? QString ("MULTI-%1").arg (chain - State::kMultiFxBase + 1, 2, 10, QChar ('0'))
                                        : fxChainName (chain);
}

void MainWindow::updateMixers()
{
    mixer->update();
    soundMixer->update();
}

void MainWindow::connectFx()
{
    connectOutputs();                                // E3
    // Les deux vues du Mixer (groupes et sons) sont branchees de la meme facon : les effets d'un
    // groupe, du master et d'un son passent tous par les memes fonctions, seule la chaine change.
    for (MixerView* view : { mixer, soundMixer })
    {
        view->fxName = [this] (int chain, int slot)
        {
            const QString& path = state.fxPath[(size_t) chain][(size_t) slot];
            if (path.isEmpty())
                return QString();
            const QString name = plugins::nameOf (path);
            return name.isEmpty() ? "? " + QFileInfo (path).completeBaseName() : name;
        };
        connect (view, &MixerView::fxClicked, this, [this] (int chain, int slot)
        {
            if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
                chooseFx (chain, slot);
            else
                openFxWindow (chain, slot);
        });
        connect (view, &MixerView::fxBypassClicked, this, &MainWindow::toggleFxBypass);
        connect (view, &MixerView::fxMenuRequested, this, &MainWindow::fxMenu);
        connect (view, &MixerView::fxChainToggled, this, &MainWindow::toggleFxChain);
        connect (view, &MixerView::fxMoved, this, [this] (int chain, int from, int to) { moveFx (chain, from, to); });
    }

    connect (engine, &EngineLink::fxBypassAsked, this, [this] (int chain, int slot)   // BYP1 : le meme reglage, depuis la fenetre
    {
        if (chain >= 0 && chain < State::kFxChains && slot >= 0 && slot < State::kFxSlots && ! state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
            toggleFxBypass (chain, slot);
    });
    connect (engine, &EngineLink::stopped, this, [this]
    {
        for (auto& c : sentFx) for (auto& p : c) p.clear();   // un moteur relance n'a plus d'effet
        for (auto& c : sentFxBypass) c.fill (false);
        for (auto& c : sentFxSyncOff) c.fill (false);
        sentFxChainOff.fill (false);
        for (int i : std::as_const (crashedFx))      // P3c : tous les effets repartent
            fxErrors.remove (i);
        crashedFx.clear();
    });
    connect (engine, &EngineLink::fxLoaded, this, [this] (int chain, int slot, const QString& name, const QString& error)
    {
        if (chain < 0 || chain >= State::kFxChains || slot < 0 || slot >= State::kFxSlots)
            return;
        updateMixers();
        fxErrors.remove (chain * State::kFxSlots + slot);
        crashedFx.remove (chain * State::kFxSlots + slot);   // P3c
        if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
            return;                                  // effet retire
        if (! error.isEmpty())
        {
            fxErrors.insert (chain * State::kFxSlots + slot, error);   // RC4b2
            if (error == "crashed while opening")    // P3c
                plugins::markLoadCrash (name);
            if (pluginCameBack (session::kGroups * 16 + chain * State::kFxSlots + slot, name, error))   // P3d
            {
                updateMixers();
                return;
            }
            pendingFxWindow = -1;
            const QString path = state.fxPath[(size_t) chain][(size_t) slot];
            const QString next = afterPluginError (path, error, tr ("%1, effect %2").arg (fxChainName (chain)).arg (slot + 1), tr ("Effect"));
            if (next != path && state.fxPath[(size_t) chain][(size_t) slot] == path)   // RC4b3 (le bypass est garde)
            {
                state.fxPath[(size_t) chain][(size_t) slot] = next;
                if (triedPlugins.contains (next))
                    syncFx();
                else
                    sentFx[(size_t) chain][(size_t) slot] = next;
                updateMixers();
            }
            return;
        }
        if (triedPlugins.remove (state.fxPath[(size_t) chain][(size_t) slot]))
            toast (tr ("%1: opened from another place. Save the project to keep it").arg (name));
        statusBar()->showMessage (tr ("Effect %1 loaded on %2 (%3)").arg (name, fxChainName (chain)).arg (slot + 1), 3000);
        pluginCameBack (session::kGroups * 16 + chain * State::kFxSlots + slot, name, {});   // P3d
        if (pendingFxWindow == chain * State::kFxSlots + slot)   // nouvel effet : sa fenetre s'ouvre
        {
            pendingFxWindow = -1;
            openFxWindow (chain, slot, false);
        }
    });
}

void MainWindow::syncFx (bool all)
{
    if (! engine->running())
        return;
    if (all)                                         // V6u : moteur (re)demarre : reglage FX tails
    {
        engine->setFxTails (fxTailsRingOut());
        diskCue.clear();
        engine->setDisk (streamFromDisk());          // D1
        sendWindowRules();                           // W1
        placesSent.fill ({});                        // SC1
        syncPlaceNames();
        if (liveFx) liveFx->sendAll();               // PF1
    }
    for (int c = 0; c < State::kFxChains; ++c)
    {
        // V5d : bouton FX de la voie (toute la chaine court-circuitee)
        const bool chainOff = ! pluginsSuspended && c < State::kBusFxBase && state.fxChainOff[(size_t) c];   // BUS3a : un bus : ses envois se ferment
        if ((chainOff || sentFxChainOff[(size_t) c]) && (all || sentFxChainOff[(size_t) c] != chainOff))
        {
            engine->setFxChainOff (c, chainOff);
            sentFxChainOff[(size_t) c] = chainOff;
        }
        for (int k = 0; k < State::kFxSlots; ++k)
        {
            // (plugins suspendus apres des plantages : l'effet reste dans le projet, mais ne tourne pas)
            const QString& path = state.fxPath[(size_t) c][(size_t) k];
            const QString send = pluginOff (path) ? QString() : path;   // RC5e3 : ou celui-ci, mis de cote
            const bool bypass = state.fxBypass[(size_t) c][(size_t) k];
            QString& sent = sentFx[(size_t) c][(size_t) k];
            const bool syncOff = ! send.isEmpty() && ! plugins::syncOn (send);   // P2 : bouton Sync
            if (send.isEmpty() && sent.isEmpty() && ! bypass && ! sentFxBypass[(size_t) c][(size_t) k])
                continue;                                // case vide des deux cotes : rien a dire
            const bool changed = all || sent != send;
            if (changed)
            {
                engine->setFx (c, k, openFileOf (send));   // P3e : la copie de ses reglages, si elle est plus recente
                sent = send;
            }
            if (changed ? syncOff : syncOff != sentFxSyncOff[(size_t) c][(size_t) k])   // (tout juste charge, il suit le tempo)
                engine->setPluginSync (1, c, k, ! syncOff);
            sentFxSyncOff[(size_t) c][(size_t) k] = syncOff;
            if (changed || sentFxBypass[(size_t) c][(size_t) k] != bypass)
            {
                engine->setFxBypass (c, k, bypass);
                sentFxBypass[(size_t) c][(size_t) k] = bypass;
            }
        }
    }
    syncBuses();                                     // BUS3a : un bus dont les effets sont coupes se ferme
}

// ------------------------------------------------------------------------------ Live FX (PF1)

void MainWindow::buildLiveFx()
{
    liveFx = new LiveFx;
    liveFx->strip = [this] (int fx, float x, bool on) { engine->liveStrip (fx, x, on); };
    liveFx->set = [this] (int fx, int knob, float v) { engine->liveSet (fx, knob, v); };
    liveFxDock = makeDock (tr ("Live FX"), "liveFxDock", liveFx);
}

void MainWindow::showLiveFx() { showLowDock (liveFxDock); }

void MainWindow::toggleFxBypass (int chain, int slot)
{
    bool& b = state.fxBypass[(size_t) chain][(size_t) slot];
    b = ! b;
    syncFx();
    updateMixers();
    refreshMaschine();
}

void MainWindow::toggleFxChain (int chain)
{
    bool& off = state.fxChainOff[(size_t) chain];
    off = ! off;
    syncFx();
    updateMixers();
    if (chain >= State::kBusFxBase)                  // BUS3a
    {
        statusBar()->showMessage (off ? tr ("%1: off, nothing goes in (what was playing rings out)").arg (fxChainName (chain)) : tr ("%1: on").arg (fxChainName (chain)), 3000);
        return;
    }
    statusBar()->showMessage (off ? tr ("%1: effects bypassed").arg (fxChainName (chain))
                                  : tr ("%1: effects on").arg (fxChainName (chain)), 2000);
}

void MainWindow::moveFx (int chain, int from, int to, bool rememberIt)
{
    // L'effet change de place dans sa voie. Le moteur deplace le plugin tel quel (ses reglages
    // sont gardes, le son ne se coupe pas) : on bouge les memes cases ici et dans ce qu'il a recu.
    if (from == to || from < 0 || to < 0 || from >= State::kFxSlots || to >= State::kFxSlots)
        return;
    if (rememberIt)                                   // V6x : Ctrl+Z remet l'effet a sa place
        rememberFx (chain, tr ("Move Effect"), from, to);
    const auto shift = [&] (auto& array)
    {
        auto held = array[(size_t) from];
        const int step = from < to ? 1 : -1;
        for (int k = from; k != to; k += step)
            array[(size_t) k] = array[(size_t) (k + step)];
        array[(size_t) to] = held;
    };
    shift (state.fxPath[(size_t) chain]);
    shift (state.fxBypass[(size_t) chain]);
    shift (state.fxParams[(size_t) chain]);           // V6z1 : les liens PARAMS suivent l'effet
    shift (sentFx[(size_t) chain]);
    shift (sentFxBypass[(size_t) chain]);
    shift (sentFxSyncOff[(size_t) chain]);
    std::array<QString, State::kFxSlots> errors;     // RC4b3 : la raison suit l'effet
    for (int k = 0; k < State::kFxSlots; ++k)
        errors[(size_t) k] = fxErrors.take (chain * State::kFxSlots + k);
    shift (errors);
    std::array<bool, State::kFxSlots> crashed {};    // P3c
    for (int k = 0; k < State::kFxSlots; ++k)
        crashed[(size_t) k] = crashedFx.remove (chain * State::kFxSlots + k);
    shift (crashed);
    for (int k = 0; k < State::kFxSlots; ++k)
        if (crashed[(size_t) k])
            crashedFx.insert (chain * State::kFxSlots + k);
    for (int k = 0; k < State::kFxSlots; ++k)
        if (! errors[(size_t) k].isEmpty())
            fxErrors.insert (chain * State::kFxSlots + k, errors[(size_t) k]);
    std::array<Revival, State::kFxSlots> back;       // P3d : la relance aussi
    for (int k = 0; k < State::kFxSlots; ++k)
        back[(size_t) k] = revivals.take (session::kGroups * 16 + chain * State::kFxSlots + k);
    shift (back);
    for (int k = 0; k < State::kFxSlots; ++k)
        if (! back[(size_t) k].path.isEmpty())
            revivals.insert (session::kGroups * 16 + chain * State::kFxSlots + k, back[(size_t) k]);
    engine->moveFx (chain, from, to);
    updateMixers();
}

void MainWindow::copyFx (int chain, int slot)
{
    // Copie = les reglages du moment : le moteur ecrit l'etat actuel dans un fichier a part.
    const QString source = state.fxPath[(size_t) chain][(size_t) slot];
    if (source.isEmpty())
        return;
    const QString dir = QDir::homePath() + "/.config/fuzzy-turtle/plugin-sounds";
    QDir().mkpath (dir);
    const QString target = dir + "/clipboard-" + QUuid::createUuid().toString (QUuid::WithoutBraces) + ".fzplugin";
    bool ok = false;
    if (engine->running() && ! sentFx[(size_t) chain][(size_t) slot].isEmpty())
    {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot (true);
        connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        auto conn = connect (engine, &EngineLink::fxSaved, &loop, [&] (int, int, const QString& file, bool saved)
        {
            if (file != target)
                return;
            ok = saved;
            loop.quit();
        });
        engine->saveFx (chain, slot, target);
        timeout.start (3000);
        loop.exec();
        disconnect (conn);
    }
    if (! ok)                                        // moteur absent ou refus : le fichier tel quel
    {
        QFile::remove (target);
        ok = QFile::copy (source, target);
    }
    if (! ok)
    {
        statusBar()->showMessage (tr ("The effect could not be copied."), 4000);
        return;
    }
    fxClipFile = target;
    plugins::setSyncOn (target, plugins::syncOn (source));   // P2
    fxClipName = plugins::nameOf (source);
    fxClipBypass = state.fxBypass[(size_t) chain][(size_t) slot];
    fxClipParams = state.fxParams[(size_t) chain][(size_t) slot];   // V6z1
    statusBar()->showMessage (tr ("%1 copied").arg (fxClipName), 3000);
}

void MainWindow::pasteFx (int chain, int slot)
{
    if (fxClipFile.isEmpty() || ! QFile::exists (fxClipFile))
    {
        statusBar()->showMessage (tr ("No effect copied yet."), 3000);
        return;
    }
    // Chaque collage est un effet a part : une copie du fichier, avec ses propres reglages ensuite
    const QString dir = QDir::homePath() + "/.config/fuzzy-turtle/plugin-sounds";
    QDir().mkpath (dir);
    const QString target = dir + "/" + QUuid::createUuid().toString (QUuid::WithoutBraces) + ".fzplugin";
    if (! QFile::copy (fxClipFile, target))
    {
        statusBar()->showMessage (tr ("The effect could not be pasted."), 4000);
        return;
    }
    plugins::setSyncOn (target, plugins::syncOn (fxClipFile));   // P2
    rememberFx (chain, tr ("Paste Effect"));          // V6x
    setFx (chain, slot, target);
    state.fxBypass[(size_t) chain][(size_t) slot] = fxClipBypass;
    state.fxParams[(size_t) chain][(size_t) slot] = fxClipParams;   // V6z1
    syncFx();
    updateMixers();
    statusBar()->showMessage (tr ("%1 pasted on %2 (%3)").arg (fxClipName, fxChainName (chain)).arg (slot + 1), 3000);
}

void MainWindow::removeFx (int chain, int slot)
{
    if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
        return;
    rememberFx (chain, tr ("Remove Effect"));         // V6x : Ctrl+Z le remet
    setFx (chain, slot, {});
}

void MainWindow::setFx (int chain, int slot, const QString& file)
{
    state.fxPath[(size_t) chain][(size_t) slot] = file;
    state.fxBypass[(size_t) chain][(size_t) slot] = false;
    state.fxParams[(size_t) chain][(size_t) slot].clear();   // V6z1 : un autre effet : pas de liens
    syncFx();
    updateMixers();
}

void MainWindow::chooseFx (int chain, int slot)
{
    const QList<plugins::Info> found = plugins::effects();   // FX1 : les effets maison d'abord, puis ceux coches dans le Manager
    const bool onlyOurs = std::all_of (found.begin(), found.end(), [] (const plugins::Info& p) { return p.builtIn(); });
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Effect %1 of %2").arg (slot + 1).arg (fxChainName (chain)));
    dialog.resize (480, 480);
    auto* col = new QVBoxLayout (&dialog);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search"));
    search->setClearButtonEnabled (true);
    auto* list = new QListWidget;
    for (int k = 0; k < found.size(); ++k)
    {
        auto* item = new QListWidgetItem (found[k].builtIn() ? tr ("%1   (built in)").arg (found[k].name)
                                                            : QString ("%1   (%2, %3)").arg (found[k].name, found[k].maker, found[k].format));
        item->setData (Qt::UserRole, k);
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
        for (int i = 0; i < list->count() && (! list->currentItem() || list->currentItem()->isHidden()); ++i)   // OK prend ce qui se voit
            if (! list->item (i)->isHidden())
                list->setCurrentRow (i);
    });
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    if (onlyOurs)                                    // aucun plugin connu, ou aucun coche
    {
        auto* more = new QPushButton (tr ("No other effect plugin known. Open Settings > Plugins..."));
        more->setObjectName ("morePlugins");
        more->setAutoDefault (false);
        connect (more, &QPushButton::clicked, &dialog, [this, &dialog] { dialog.reject(); QTimer::singleShot (0, this, [this] { openSettings (5); }); });
        col->addWidget (more);
    }
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem() || list->currentItem()->isHidden())
        return;
    const plugins::Info& chosen = found[list->currentItem()->data (Qt::UserRole).toInt()];
    const QString file = plugins::newSound (chosen);
    if (file.isEmpty())
        return;
    pendingFxWindow = chain * State::kFxSlots + slot;
    rememberFx (chain, state.fxPath[(size_t) chain][(size_t) slot].isEmpty() ? tr ("Add Effect") : tr ("Replace Effect"));   // V6x
    setFx (chain, slot, file);
    toast ("EFFECT " + chosen.name.toUpper() + " ON " + fxChainName (chain));
}

void MainWindow::fxMenu (int chain, int slot, const QPoint& where)
{
    QMenu menu (this);
    const bool loaded = ! state.fxPath[(size_t) chain][(size_t) slot].isEmpty();
    if (! loaded)
        menu.addAction (tr ("Add Effect..."), this, [this, chain, slot] { chooseFx (chain, slot); });
    else
    {
        menu.addAction (tr ("Open Window"), this, [this, chain, slot] { openFxWindow (chain, slot); });
        if (crashedFx.contains (chain * State::kFxSlots + slot))   // P3c
            menu.addAction (tr ("Restart Effect"), this, [this, chain, slot] { restartFx (chain, slot); });
        auto* bypass = menu.addAction (tr ("Bypass"));
        bypass->setCheckable (true);
        bypass->setChecked (state.fxBypass[(size_t) chain][(size_t) slot]);
        connect (bypass, &QAction::toggled, this, [this, chain, slot] (bool on)
        {
            state.fxBypass[(size_t) chain][(size_t) slot] = on;
            syncFx();
            updateMixers();
        });
        auto* sync = menu.addAction (tr ("Sync to Tempo and Play"));   // P2
        sync->setCheckable (true);
        sync->setChecked (plugins::syncOn (state.fxPath[(size_t) chain][(size_t) slot]));
        connect (sync, &QAction::toggled, this, [this, chain, slot] (bool on) { setPluginSync ({ state.fxPath[(size_t) chain][(size_t) slot] }, on); });
        menu.addSeparator();
        // Ordre des effets (V5d) : aussi en glissant une case sur une autre dans la voie
        auto* up = menu.addAction (tr ("Move Up"), this, [this, chain, slot] { moveFx (chain, slot, slot - 1); });
        up->setEnabled (slot > 0);
        auto* down = menu.addAction (tr ("Move Down"), this, [this, chain, slot] { moveFx (chain, slot, slot + 1); });
        down->setEnabled (slot + 1 < State::kFxSlots);
        menu.addSeparator();
        menu.addAction (tr ("Copy"), this, [this, chain, slot] { copyFx (chain, slot); });
    }
    auto* paste = menu.addAction (tr ("Paste"), this, [this, chain, slot] { pasteFx (chain, slot); });
    paste->setEnabled (! fxClipFile.isEmpty());
    if (loaded)
    {
        menu.addSeparator();
        menu.addAction (tr ("Replace..."), this, [this, chain, slot] { chooseFx (chain, slot); });
        menu.addAction (tr ("Remove"), this, [this, chain, slot] { removeFx (chain, slot); });
    }
    menu.exec (where);
}

void MainWindow::openFxWindow (int chain, int slot, bool askIfRisky)
{
    const QString path = state.fxPath[(size_t) chain][(size_t) slot];
    if (path.isEmpty())
        return;
    if (crashedFx.contains (chain * State::kFxSlots + slot))   // P3c : d'abord le relancer
    {
        restartFx (chain, slot);
        pendingFxWindow = chain * State::kFxSlots + slot;
        return;
    }
    const QString name = plugins::nameOf (path);
    if (QSettings().value ("plugins/badWindows").toStringList().contains (name))
    {
        if (! askIfRisky)                            // ouverture automatique (chargement) : non
        {
            statusBar()->showMessage (tr ("%1: its window crashed the engine before, it is not opened automatically.").arg (name), 6000);
            return;
        }
        QMessageBox box (QMessageBox::Warning, tr ("Plugin window"),
                         tr ("The window of %1 made the audio engine crash before (the sound stops, then comes back).\n\n"
                             "Open it anyway?").arg (name), QMessageBox::NoButton, this);
        auto* open = box.addButton (tr ("Open anyway"), QMessageBox::AcceptRole);
        auto* forget = box.addButton (tr ("Open and forget the warning"), QMessageBox::ResetRole);
        box.addButton (QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == forget)
        {
            QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
            bad.removeAll (name);
            QSettings().setValue ("plugins/badWindows", bad);
            sendWindowRules();                       // W1
        }
        else if (box.clickedButton() != open)
            return;
    }
    lastWindowPlugin = name;                         // un plantage juste apres : la fenetre est marquee
    lastWindowKey = plugins::keyOf (path);
    lastWindowMs = QDateTime::currentMSecsSinceEpoch();
    syncPlaceNames();                                // SC1
    engine->editFx (chain, slot);
}

bool MainWindow::saveFxStates (const QString& projectFolder)
{
    // Chaque effet : son etat actuel dans NOM.fuzzy/plugins/FX-A-1.fzplugin (le moteur l'ecrit)
    // RC4b3 : d'abord lire les fichiers des effets (l'un peut etre la cible d'un autre), puis questionner le moteur
    // pour ceux qui sont ouverts ; les autres : leur dernier reglage est copie dans le projet
    QHash<QString, QPair<int, int>> waiting;         // fichier -> chaine, effet
    QHash<QString, PluginFile> files;
    QList<QPair<int, int>> closed;
    const auto targetOf = [&] (int c, int k) { return projectFolder + QString ("/plugins/FX-%1-%2.fzplugin").arg (fxFileName (c)).arg (k + 1); };
    for (int c = 0; c < State::kFxChains; ++c)
        for (int k = 0; k < State::kFxSlots; ++k)
            if (const QString& path = state.fxPath[(size_t) c][(size_t) k]; ! path.isEmpty())
                files.insert (targetOf (c, k), readPluginFile (path, targetOf (c, k)));
    const auto keep = [&] (int c, int k)
    {
        const QString target = targetOf (c, k), path = writePluginFile (files.value (target), target);
        state.fxPath[(size_t) c][(size_t) k] = path;
        if (! sentFx[(size_t) c][(size_t) k].isEmpty())
            sentFx[(size_t) c][(size_t) k] = path;   // rien a recharger
    };
    for (int c = 0; c < State::kFxChains; ++c)
        for (int k = 0; k < State::kFxSlots; ++k)
        {
            if (state.fxPath[(size_t) c][(size_t) k].isEmpty())
                continue;
            if (! engine->running() || pluginOff (state.fxPath[(size_t) c][(size_t) k]) || sentFx[(size_t) c][(size_t) k].isEmpty() || fxErrors.contains (c * State::kFxSlots + k))
            {
                closed.append ({ c, k });            // pas ouvert dans le moteur
                continue;
            }
            const QString target = targetOf (c, k);
            QDir().mkpath (projectFolder + "/plugins");
            waiting.insert (target, { c, k });
            engine->saveFx (c, k, target);
        }
    int failed = 0;
    for (const auto& [c, k] : std::as_const (closed))
    {
        if (engine->running())
        {
            ++failed;
            addUnsaved (state.fxPath[(size_t) c][(size_t) k], fxPlace (c, k), fxErrors.value (c * State::kFxSlots + k), true);
        }
        keep (c, k);
    }
    if (waiting.isEmpty())
        return failed == 0;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::fxSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (! waiting.contains (file))
            return;
        const auto [c, k] = waiting.take (file);
        if (ok)
        {
            keepOldFormat (files.value (file), file);
            plugins::forgetName (file);
            plugins::setSyncOn (file, files.value (file).sync);   // P2
            savedPluginKeys.insert (session::kGroups * 16 + c * State::kFxSlots + k);   // P3e
            state.fxPath[(size_t) c][(size_t) k] = file;   // l'effet pointe sur le fichier du projet
            sentFx[(size_t) c][(size_t) k] = file;         // deja charge : pas de rechargement
        }
        else
        {
            ++failed;
            addUnsaved (state.fxPath[(size_t) c][(size_t) k], fxPlace (c, k), fxErrors.value (c * State::kFxSlots + k), true);
            keep (c, k);
        }
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (5000);
    loop.exec();
    disconnect (conn);
    for (const auto& [c, k] : std::as_const (waiting))   // pas de reponse (la fenetre : savePluginStates)
    {
        addUnsaved (state.fxPath[(size_t) c][(size_t) k], fxPlace (c, k), fxErrors.value (c * State::kFxSlots + k), false);
        keep (c, k);
    }
    return failed == 0 && waiting.isEmpty();
}

// --- RC4b2 : reglages de plugins non enregistres : la liste ------------------------------------------------
QString MainWindow::fxPlace (int chain, int slot) const
{
    QString place;
    if (chain == State::kMasterFx)
        place = tr ("Master");
    else if (chain < State::kMasterFx)
        place = tr ("Group %1").arg (session::groupName (chain));
    else if (chain >= State::kBusFxBase)                 // BUS1
        place = tr ("Effect bus %1").arg (state.busTitle (chain - State::kBusFxBase));
    else if (chain >= State::kMultiFxBase)
    {
        const int t = chain - State::kMultiFxBase;
        place = fxChainName (chain);
        if (t < state.multi.size() && ! state.multi[t].name.isEmpty())
            place += " (" + state.multi[t].name + ")";
    }
    else
    {
        const int i = chain - State::kSoundFxBase;
        place = tr ("Group %1, pad %2").arg (session::groupName (i / 16)).arg (i % 16 + 1, 2, 10, QChar ('0'));
    }
    return tr ("%1, effect %2").arg (place).arg (slot + 1);
}

void MainWindow::addUnsaved (const QString& file, const QString& where, const QString& error, bool answered)
{
    QString name = plugins::nameOf (file);
    if (name.isEmpty())
        name = QFileInfo (file).fileName();
    if (const QString format = plugins::keyOf (file).section ('|', 0, 0); ! format.isEmpty())
        name += format == "AudioUnit" ? " (AU)" : " (" + format + ")";
    const QString why = pluginsSuspended ? tr ("Plugins are off since the audio engine crashed: open the project again")
                      : setAsidePlugins.contains (file) ? tr ("Set aside: it crashed the audio engine twice while loading. Open the project again to try it")
                      : ! error.isEmpty() ? tr ("Not opened: %1").arg (plugins::whyNotOpened (file, error).replace ("\n", ". "))
                      : ! answered ? tr ("No answer after 5 seconds")
                      : tr ("Not open in the audio engine, or its file could not be written");
    unsavedPlugins.append ({ name, where, why });
}

void MainWindow::showUnsavedPlugins()
{
    if (unsavedPlugins.isEmpty())
        return;
    const auto list = std::exchange (unsavedPlugins, {});
    QDialog d (this);
    d.setObjectName ("unsavedPlugins");
    d.setWindowTitle (tr ("Plugin Settings Not Saved"));
    d.resize (820, 340);
    auto* col = new QVBoxLayout (&d);
    auto* text = new QLabel (tr ("The settings of %1 plugin(s) could not be saved. The rest of the project is saved as usual, "
                                 "and the last saved settings of these plugins are kept in it.").arg (list.size()));
    text->setWordWrap (true);
    col->addWidget (text);
    auto* tree = new QTreeWidget;
    tree->setRootIsDecorated (false);
    tree->setHeaderLabels ({ tr ("Plugin"), tr ("Where"), tr ("Why") });
    for (const auto& u : list)
    {
        auto* item = new QTreeWidgetItem (tree, { u.name, u.where, u.why });
        for (int c = 0; c < 3; ++c)
            item->setToolTip (c, item->text (c));
    }
    tree->setColumnWidth (0, 210);
    tree->setColumnWidth (1, 230);
    col->addWidget (tree, 1);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok);
    connect (buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    col->addWidget (buttons);
    d.exec();
}
