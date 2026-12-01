// Fuzzy John DAW Pulses — effets en insert (V5b, 01/12/2026). Licence : GPLv3.
//
// 4 effets VST3 / AU par groupe (chaines 0-15) et 4 sur le master (chaine 16). Chaque effet est
// un fichier .fzplugin (comme un instrument plugin) ; le moteur les fait tourner dans l'ordre 1 -> 4,
// apres le melange du groupe. Dans le Mixer : 4 cases sous chaque voie et sous le master.
//   clic sur une case vide = choisir un effet ; clic sur un effet = sa fenetre ;
//   point a droite = bypass ; clic droit = menu (fenetre, bypass, remplacer, retirer).
// Seuls les effets coches dans Settings > Plugins > Manager sont proposes.
#include "main_window.h"

#include "engine_link.h"
#include "mixer_view.h"
#include "plugins.h"

#include <QDateTime>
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
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

using session::State;

QString MainWindow::fxChainName (int chain) const
{
    return chain == State::kMasterFx ? QStringLiteral ("MASTER") : session::groupName (chain);
}

void MainWindow::connectFx()
{
    mixer->fxName = [this] (int chain, int slot)
    {
        const QString& path = state.fxPath[(size_t) chain][(size_t) slot];
        if (path.isEmpty())
            return QString();
        const QString name = plugins::nameOf (path);
        return name.isEmpty() ? "? " + QFileInfo (path).completeBaseName() : name;
    };
    connect (mixer, &MixerView::fxClicked, this, [this] (int chain, int slot)
    {
        if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
            chooseFx (chain, slot);
        else
            openFxWindow (chain, slot);
    });
    connect (mixer, &MixerView::fxBypassClicked, this, [this] (int chain, int slot)
    {
        bool& b = state.fxBypass[(size_t) chain][(size_t) slot];
        b = ! b;
        syncFx();
        mixer->update();
    });
    connect (mixer, &MixerView::fxMenuRequested, this, &MainWindow::fxMenu);

    connect (engine, &EngineLink::stopped, this, [this]
    {
        for (auto& c : sentFx) for (auto& p : c) p.clear();   // un moteur relance n'a plus d'effet
        for (auto& c : sentFxBypass) c.fill (false);
    });
    connect (engine, &EngineLink::fxLoaded, this, [this] (int chain, int slot, const QString& name, const QString& error)
    {
        if (chain < 0 || chain >= State::kFxChains || slot < 0 || slot >= State::kFxSlots)
            return;
        mixer->update();
        if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
            return;                                  // effet retire
        if (! error.isEmpty())
        {
            QMessageBox::warning (this, tr ("Effect"), tr ("%1 (%2, effect %3) could not be opened:\n%4")
                                      .arg (name.isEmpty() ? tr ("The effect") : name, fxChainName (chain)).arg (slot + 1).arg (error));
            pendingFxWindow = -1;
            return;
        }
        statusBar()->showMessage (tr ("Effect %1 loaded on %2 (%3)").arg (name, fxChainName (chain)).arg (slot + 1), 3000);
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
    for (int c = 0; c < State::kFxChains; ++c)
        for (int k = 0; k < State::kFxSlots; ++k)
        {
            // (plugins suspendus apres des plantages : l'effet reste dans le projet, mais ne tourne pas)
            const QString& path = state.fxPath[(size_t) c][(size_t) k];
            const QString send = pluginsSuspended ? QString() : path;
            const bool bypass = state.fxBypass[(size_t) c][(size_t) k];
            QString& sent = sentFx[(size_t) c][(size_t) k];
            const bool changed = all || sent != send;
            if (changed)
            {
                engine->setFx (c, k, send);
                sent = send;
            }
            if (changed || sentFxBypass[(size_t) c][(size_t) k] != bypass)
            {
                engine->setFxBypass (c, k, bypass);
                sentFxBypass[(size_t) c][(size_t) k] = bypass;
            }
        }
}

void MainWindow::setFx (int chain, int slot, const QString& file)
{
    state.fxPath[(size_t) chain][(size_t) slot] = file;
    state.fxBypass[(size_t) chain][(size_t) slot] = false;
    syncFx();
    mixer->update();
}

void MainWindow::chooseFx (int chain, int slot)
{
    QList<plugins::Info> found;
    for (const auto& p : plugins::load())
        if (! p.instrument && plugins::usable (p))   // coche dans Settings > Plugins > Manager
            found << p;
    if (found.isEmpty())
    {
        if (QMessageBox::question (this, tr ("Add Effect"),
                                   tr ("No effect plugin known yet (or none is checked). Open Settings > Plugins now?"))
            == QMessageBox::Yes)
            openSettings (5);                         // Settings > Plugins
        return;
    }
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
        auto* item = new QListWidgetItem (QString ("%1   (%2, %3)").arg (found[k].name, found[k].maker, found[k].format));
        item->setData (Qt::UserRole, k);
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
    });
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem())
        return;
    const plugins::Info& chosen = found[list->currentItem()->data (Qt::UserRole).toInt()];
    const QString file = plugins::newSound (chosen);
    if (file.isEmpty())
        return;
    pendingFxWindow = chain * State::kFxSlots + slot;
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
        auto* bypass = menu.addAction (tr ("Bypass"));
        bypass->setCheckable (true);
        bypass->setChecked (state.fxBypass[(size_t) chain][(size_t) slot]);
        connect (bypass, &QAction::toggled, this, [this, chain, slot] (bool on)
        {
            state.fxBypass[(size_t) chain][(size_t) slot] = on;
            syncFx();
            mixer->update();
        });
        menu.addSeparator();
        menu.addAction (tr ("Replace..."), this, [this, chain, slot] { chooseFx (chain, slot); });
        menu.addAction (tr ("Remove"), this, [this, chain, slot] { setFx (chain, slot, {}); });
    }
    menu.exec (where);
}

void MainWindow::openFxWindow (int chain, int slot, bool askIfRisky)
{
    const QString path = state.fxPath[(size_t) chain][(size_t) slot];
    if (path.isEmpty())
        return;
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
        }
        else if (box.clickedButton() != open)
            return;
    }
    lastWindowPlugin = name;                         // un plantage juste apres : la fenetre est marquee
    lastWindowKey = plugins::keyOf (path);
    lastWindowMs = QDateTime::currentMSecsSinceEpoch();
    engine->editFx (chain, slot);
}

bool MainWindow::saveFxStates (const QString& projectFolder)
{
    // Chaque effet : son etat actuel dans NOM.fuzzy/plugins/FX-A-1.fzplugin (le moteur l'ecrit)
    if (! engine->running())
        return true;
    QHash<QString, QPair<int, int>> waiting;         // fichier -> chaine, effet
    for (int c = 0; c < State::kFxChains; ++c)
        for (int k = 0; k < State::kFxSlots; ++k)
        {
            if (state.fxPath[(size_t) c][(size_t) k].isEmpty() || sentFx[(size_t) c][(size_t) k].isEmpty())
                continue;                            // pas charge dans le moteur : le fichier reste tel quel
            const QString target = projectFolder + QString ("/plugins/FX-%1-%2.fzplugin").arg (fxChainName (c)).arg (k + 1);
            QDir().mkpath (projectFolder + "/plugins");
            waiting.insert (target, { c, k });
            engine->saveFx (c, k, target);
        }
    if (waiting.isEmpty())
        return true;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    int failed = 0;
    auto conn = connect (engine, &EngineLink::fxSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (! waiting.contains (file))
            return;
        const auto [c, k] = waiting.take (file);
        if (ok)
        {
            state.fxPath[(size_t) c][(size_t) k] = file;   // l'effet pointe sur le fichier du projet
            sentFx[(size_t) c][(size_t) k] = file;         // deja charge : pas de rechargement
        }
        else
            ++failed;
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (5000);
    loop.exec();
    disconnect (conn);
    if (failed || ! waiting.isEmpty())
        QMessageBox::warning (this, tr ("Save Project"), tr ("The settings of %1 effect(s) could not be saved.").arg (failed + waiting.size()));
    return failed == 0 && waiting.isEmpty();
}
