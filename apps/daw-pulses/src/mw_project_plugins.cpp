// Fuzzy John DAW Pulses — View > Project Plugins (C4, 23/12) : les plugins du projet, instruments et effets, et ou ils
// servent (pads, effets des sons, des groupes, du master, des pistes de Multi Audio). Une ligne par plugin, qui se deplie ;
// double-clic sur un endroit : on y va. Se met a jour toute seule tant qu'elle est ouverte. Licence : GPLv3.
#include "main_window_local.h"
#include "mixer_view.h"
#include "plugin_tester.h"

#include <QClipboard>
#include <QTreeWidget>

using session::State;

QList<MainWindow::PluginUse> MainWindow::projectPlugins() const
{
    const QList<plugins::Info> known = plugins::load();
    // "" : rien a signaler. Un plugin avec un chemin (VST3) : le fichier ; sans chemin (AU) : la liste de cet ordinateur
    const auto absent = [&known] (const plugins::Info& p)
    {
        if (p.builtIn())                             // FX1 : dans l'appli ; une version plus ancienne ne l'a peut-etre pas
        {
            const auto ours = plugins::builtIn();
            return std::none_of (ours.begin(), ours.end(), [&p] (const plugins::Info& k) { return k.file == p.file; });
        }
        if (QDir::isAbsolutePath (p.file))
            return ! QFile::exists (p.file);
        return ! known.isEmpty() && std::none_of (known.begin(), known.end(), [&p] (const plugins::Info& k)
        {
            return k.format == p.format && k.name.compare (p.name, Qt::CaseInsensitive) == 0;
        });
    };
    QList<PluginUse> all;
    QHash<QString, int> at;
    const auto add = [&] (const QString& path, int slot, const QString& where, const QString& what, const QString& error, const QString& bypass)
    {
        if (! plugins::isPluginSound (path))
            return;
        plugins::Info info = plugins::infoOf (path);
        const bool readable = ! info.name.isEmpty();
        if (! readable)                              // fichier des reglages perdu : le nom du fichier
            info.name = QFileInfo (path).completeBaseName();
        const QString key = readable ? info.key() : path;
        if (! at.contains (key))
        {
            at.insert (key, (int) all.size());
            all.append ({ info, readable && absent (info), {} });
            all.last().info.instrument = readable ? info.instrument : slot < kGroups * 16;
        }
        PluginUse& use = all[at.value (key)];
        PluginPlace place { slot, where, what, {}, true };
        if (! readable)
            place.status = tr ("settings file not found");
        else if (! error.isEmpty())
            place.status = slot < kGroups * 16 && crashedPlugins.contains (slot) ? tr ("crashed (right-click its pad > Restart Plugin)")
                           : slot >= kGroups * 16 && crashedFx.contains (slot - kGroups * 16) ? tr ("crashed (right-click it in the Mixer > Restart Effect)")
                                                                                              : tr ("did not open");
        else if (restarting (slot))                  // P3d
            place.status = tr ("restarting...");
        else if (pluginOff (path))
            place.status = tr ("turned off after a crash");
        else
        {
            place.status = bypass;
            if (! plugins::syncOn (path))            // P2
                place.status += (bypass.isEmpty() ? QString() : QString (", ")) + tr ("Sync off");
            place.bad = false;
        }
        use.places << place;
    };
    for (int i = 0; i < kGroups * 16; ++i)
        add (state.samples[(size_t) i], i, enginePlace (i), padName (i / 16, i % 16 + 1), pluginErrors.value (i), {});
    for (int c = 0; c < State::kFxChains; ++c)
        for (int k = 0; k < State::kFxSlots; ++k)
            add (state.fxPath[(size_t) c][(size_t) k], kGroups * 16 + c * State::kFxSlots + k,
                 tr ("%1 FX %2").arg (c < State::kMasterFx ? tr ("Group %1").arg (groupName (c)) : c == State::kMasterFx ? tr ("Master")
                                      : c < State::kMultiFxBase ? enginePlace (c - State::kSoundFxBase) : fxChainName (c)).arg (k + 1),
                 {}, fxErrors.value (c * State::kFxSlots + k),
                 state.fxBypass[(size_t) c][(size_t) k] || state.fxChainOff[(size_t) c] ? tr ("bypassed") : QString());
    std::stable_sort (all.begin(), all.end(), [] (const PluginUse& a, const PluginUse& b)
    {
        return a.info.instrument != b.info.instrument ? a.info.instrument : a.info.name.compare (b.info.name, Qt::CaseInsensitive) < 0;
    });
    return all;
}

// La colonne Status d'un plugin : ce qui ne va pas, sinon les bypass, puis le dernier essai (Test Plugin)
QString MainWindow::pluginUseStatus (const PluginUse& use) const
{
    QStringList out;
    if (use.absent)
        out << QString::fromUtf8 ("⚠ ") + tr ("not on this computer");
    int bypassed = 0, unsynced = 0;
    QStringList said;
    for (const auto& p : use.places)
    {
        bypassed += ! p.bad && p.status.startsWith (tr ("bypassed"));
        unsynced += ! p.bad && p.status.endsWith (tr ("Sync off"));
        if (p.bad && ! (use.absent && p.status == tr ("did not open")) && ! said.contains (p.status))
        {
            said << p.status;
            out << QString::fromUtf8 ("⚠ ") + p.status;
        }
    }
    if (bypassed > 0)
        out << (bypassed == use.places.size() ? tr ("bypassed") : tr ("bypassed on %1 of %2").arg (bypassed).arg (use.places.size()));
    if (unsynced > 0)                                // P2
        out << (unsynced == use.places.size() ? tr ("Sync off") : tr ("Sync off on %1 of %2").arg (unsynced).arg (use.places.size()));
    if (const QString test = plugins::testText (use.info); ! test.isEmpty())
        out << test;
    return out.join (QString::fromUtf8 (" · "));
}

static QString placesText (const MainWindow::PluginUse& use)
{
    QStringList out;
    for (const auto& p : use.places)
        out << p.where;
    return out.join (QString::fromUtf8 (" · "));
}

QString MainWindow::projectPluginsText() const
{
    const auto all = projectPlugins();
    QString out = tr ("%1 - plugins").arg (project.name.isEmpty() ? tr ("New project") : project.name) + "\n";
    for (const bool instrument : { true, false })
    {
        out += QString ("\n%1\n").arg (instrument ? tr ("Instruments") : tr ("Effects"));
        int n = 0;
        for (const auto& u : all)
            if (u.info.instrument == instrument)
            {
                ++n;
                QStringList about { plugins::shortFormat (u.info.format), u.info.maker, u.info.version };
                about.removeAll (QString());
                const QString status = pluginUseStatus (u);
                out += QString ("- %1%2: %3%4\n").arg (u.info.name, about.isEmpty() ? QString() : " (" + about.join (", ") + ")", placesText (u),
                                                      status.isEmpty() ? QString() : " [" + status + "]");
            }
        if (n == 0)
            out += tr ("- none") + "\n";
    }
    return out;
}

void MainWindow::goToPluginPlace (int slot)
{
    if (slot < kGroups * 16)                         // un pad (choix 2a : le choisir, sans ouvrir la fenetre du plugin)
    {
        selectGroup (slot / 16);
        selectSound (slot % 16 + 1);
    }
    else
    {
        const int chain = (slot - kGroups * 16) / State::kFxSlots;
        QDockWidget* dock = mixerDock;
        if (chain >= State::kBusFxBase)              // BUS1
            mixer->setShowBuses (true);
        else if (chain >= State::kMultiFxBase)
            dock = multiDock;
        else if (chain >= State::kSoundFxBase)
        {
            const int i = chain - State::kSoundFxBase;
            selectGroup (i / 16);
            selectSound (i % 16 + 1);
            dock = soundMixDock;
        }
        else if (chain < State::kMasterFx)
            selectGroup (chain);
        dock->show();
        dock->raise();
        QTimer::singleShot (0, this, [this] { refreshMaschine(); });
    }
}

void MainWindow::showProjectPlugins()
{
    if (auto* open = findChild<QDialog*> ("projectPlugins"))
    {
        open->raise();
        open->activateWindow();
        return;
    }
    if (! pluginTester)
        pluginTester = new PluginTester (this);
    auto* d = new QDialog (this);
    d->setObjectName ("projectPlugins");
    d->setAttribute (Qt::WA_DeleteOnClose);
    d->setWindowTitle (tr ("Project Plugins"));
    d->resize (860, 420);
    auto* col = new QVBoxLayout (d);
    auto* count = new QLabel;
    count->setObjectName ("pluginCount");
    col->addWidget (count);
    auto* tree = new QTreeWidget;
    tree->setHeaderLabels ({ tr ("Plugin"), tr ("Type"), tr ("Format"), tr ("Where"), tr ("Status") });
    tree->setColumnWidth (0, 200);
    tree->setColumnWidth (1, 80);
    tree->setColumnWidth (2, 60);
    tree->setColumnWidth (3, 240);
    col->addWidget (tree, 1);
    auto* hint = new QLabel (tr ("Double-click a place to go there. A pad: it is chosen; an effect: its mixer opens."));
    hint->setObjectName ("hint");
    col->addWidget (hint);
    auto* row = new QHBoxLayout;
    auto* test = new QPushButton (tr ("Test Project Plugins"));
    test->setToolTip (tr ("Opens, plays and closes each plugin several times, in a separate program without sound (about 1 minute each)"));
    auto* stop = new QPushButton (tr ("Stop"));
    auto* status = new QLabel (pluginTester->lastText());
    status->setObjectName ("hint");
    status->setWordWrap (true);
    auto* crash = new QPushButton (tr ("Crash Test"));   // P3d (choix 3a)
    crash->setObjectName ("crashTest");
    auto* copy = new QPushButton (tr ("Copy List"));
    copy->setToolTip (tr ("Copies the list as text, to paste in a mail or a note"));
    auto* close = new QPushButton (tr ("Close"));
    for (auto* b : { test, stop, crash, copy, close })
        b->setAutoDefault (false);
    row->addWidget (test);
    row->addWidget (stop);
    row->addWidget (status, 1);
    row->addWidget (crash);
    row->addWidget (copy);
    row->addWidget (close);
    col->addLayout (row);

    const auto fill = [this, tree, count]
    {
        QSet<QString> opened;                        // les lignes depliees le restent
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem (i)->isExpanded())
                opened << tree->topLevelItem (i)->data (0, Qt::UserRole + 1).toString();
        tree->clear();
        int uses = 0;
        const auto all = projectPlugins();
        for (const auto& u : all)
        {
            uses += (int) u.places.size();
            const QString state = pluginUseStatus (u), key = u.info.name + "|" + u.info.key();
            auto* item = new QTreeWidgetItem (tree, { u.info.name, u.info.instrument ? tr ("Instrument") : tr ("Effect"),
                                                      plugins::shortFormat (u.info.format), placesText (u), state });
            item->setData (0, Qt::UserRole, u.places.size() == 1 ? u.places.first().slot : -1);
            item->setData (0, Qt::UserRole + 1, key);
            item->setToolTip (3, placesText (u));
            item->setToolTip (4, state);
            if (state.contains (QString::fromUtf8 ("⚠")))
                item->setForeground (4, QColor (255, 170, 60));
            if (u.places.size() > 1)
                for (const auto& p : u.places)
                {
                    auto* sub = new QTreeWidgetItem (item, { p.what, {}, {}, p.where, (p.bad ? QString::fromUtf8 ("⚠ ") : QString()) + p.status });
                    sub->setData (0, Qt::UserRole, p.slot);
                }
            item->setExpanded (opened.contains (key));
        }
        count->setText (all.isEmpty() ? tr ("This project has no plugin.")
                                      : tr ("Plugins: %1. Used in %2 place(s).").arg (all.size()).arg (uses)
                                            + (engine->separatePlugins ? tr (" Each plugin runs in its own process.") : QString()));   // P3b
    };
    const auto chosen = [tree]                       // la place choisie ; -1 : aucune, ou plusieurs
    {
        const auto items = tree->selectedItems();
        return items.isEmpty() ? -1 : items.first()->data (0, Qt::UserRole).toInt();
    };
    const auto buttons = [this, test, stop, tree, crash, chosen]
    {
        crash->setEnabled (canCrashPlugin (chosen()));
        crash->setToolTip (! engine->separatePlugins ? tr ("Only when each plugin runs in its own process (Settings > Plugins > Manager)")
                                                     : tr ("Stops the chosen plugin as if it had crashed, to see it come back by itself. "
                                                           "Used in several places: open its line and choose one place"));
        test->setEnabled (! pluginTester->running() && tree->topLevelItemCount() > 0);
        stop->setEnabled (pluginTester->running());
    };
    // Ce que montre la liste : s'il change (projet, pad, effet, bypass, erreur), elle se refait
    const auto shown = [this]
    {
        QString key = project.name + (pluginsSuspended ? "off" : "") + QString::number (setAsidePlugins.size());
        const auto one = [&key] (const QString& path) { if (plugins::isPluginSound (path)) key += "\n" + path + (plugins::syncOn (path) ? "" : "|s"); else key += "."; };
        for (const auto& s : state.samples)
            one (s);
        for (size_t c = 0; c < state.fxPath.size(); ++c)
            for (size_t k = 0; k < state.fxPath[c].size(); ++k)
            {
                one (state.fxPath[c][k]);
                if (state.fxBypass[c][k] || state.fxChainOff[c])
                    key += "b";
            }
        for (const auto& l : state.soundLabel)
            key += l + ",";
        QList<int> bad = pluginErrors.keys();
        std::sort (bad.begin(), bad.end());
        for (int i : std::as_const (bad)) key += QString (crashedPlugins.contains (i) ? " c%1" : " e%1").arg (i);
        bad = fxErrors.keys();
        std::sort (bad.begin(), bad.end());
        for (int i : std::as_const (bad)) key += QString (crashedFx.contains (i) ? " g%1" : " f%1").arg (i);
        for (auto it = revivals.cbegin(); it != revivals.cend(); ++it)   // P3d
            if (it->waiting)
                key += QString (" r%1").arg (it.key());
        return key;
    };
    fill();
    buttons();
    auto* timer = new QTimer (d);
    timer->setInterval (1000);
    connect (timer, &QTimer::timeout, d, [fill, buttons, shown, last = shown()] () mutable
    {
        if (const QString now = shown(); now != last)
        {
            last = now;
            fill();
            buttons();
        }
    });
    timer->start();
    connect (tree, &QTreeWidget::itemDoubleClicked, d, [this] (QTreeWidgetItem* item, int)
    {
        if (const int slot = item->data (0, Qt::UserRole).toInt(); slot >= 0)
            goToPluginPlace (slot);
    });
    connect (test, &QPushButton::clicked, d, [this, buttons] { testProjectPlugins(); buttons(); });
    connect (tree, &QTreeWidget::itemSelectionChanged, d, buttons);
    connect (crash, &QPushButton::clicked, d, [this, d, chosen, status, buttons]
    {
        const int key = chosen();
        const QString name = plugins::nameOf (pluginPathAt (key));
        if (! canCrashPlugin (key)
            || QMessageBox::question (d, tr ("Crash Test"), tr ("Stop %1 as if it had crashed?\n\nIt comes back by itself with the settings of its last automatic copy (Stop, or its window closed), else of its last save.").arg (name),
                                      QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
            return;
        crashPlugin (key);
        status->setText (tr ("Crash Test: %1").arg (name));
        buttons();
    });
    connect (stop, &QPushButton::clicked, d, [this] { pluginTester->stop(); });
    connect (pluginTester, &PluginTester::progress, d, [status, buttons] (const QString& t) { status->setText (t); buttons(); });
    connect (pluginTester, &PluginTester::tested, d, fill);
    connect (pluginTester, &PluginTester::finished, d, [buttons] (const QString&) { buttons(); });
    connect (copy, &QPushButton::clicked, d, [this, status]
    {
        QGuiApplication::clipboard()->setText (projectPluginsText());
        status->setText (tr ("List copied."));
    });
    connect (close, &QPushButton::clicked, d, &QDialog::close);
    d->show();                                       // l'appli reste utilisable a cote
}
