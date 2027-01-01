// Fuzzy DAW Pulses — fenetre principale : vue Setlist (SL1, 31/12, plan et maquette valides : 3a, 4a, 5a, 6a). Le titre suivant se
// charge au moment de NEXT ; en lecture, NEXT demande 1 seconde d'appui ; aucune question ni fenetre pendant l'enchainement : les
// changements faits sur scene sont gardes a part (NOM.fuzzy/stage), a choisir apres le concert : Keep ou Discard. Licence : GPLv3.
#include "main_window_local.h"
#include "live_notes.h"
#include "setlist_view.h"

#include <QEventLoop>
#include <QInputDialog>
#include <QListWidget>
#include <QScopeGuard>

namespace
{
QString mmss (double seconds)
{
    const int s = (int) std::lround (seconds);
    return QString ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QChar ('0'));
}

QByteArray bytesOf (const QString& path)
{
    QFile f (path);
    return f.open (QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

constexpr int kSaveWaitMs = 1500, kOpenWaitMs = 20000, kSamplesMs = 500;
}

// ------------------------------------------------------------------------------ la vue

void MainWindow::buildSetlist()
{
    setlistView = new SetlistView;
    setlistDock = makeDock (tr ("Setlist"), "setlistDock", setlistView);
    auto* v = setlistView;
    v->next = [this] { setlistNext(); };
    v->prev = [this] { setlistPrevious(); };
    v->tooShort = [this] { setlistSay (tr ("Still playing: hold NEXT for 1 second")); };
    v->playStop = [this]
    {
        if (! transport->playing())
            playButton->click();                     // comme le bouton du haut (decompte, rien a jouer...)
        else if (! cancelCountIn())
            stopPressed();
    };
    v->menu = [this] { setlistMenu(); };
    v->newSet = [this] { setlistAskName (true); };
    v->add = [this] { setlistAddDialog(); };
    v->check = [this] { setlistCheck(); };
    v->setAutoPlay = [this] (bool on) { QSettings().setValue ("setlist/autoPlay", on); refreshSetlist(); };
    v->setKeepLoops = [this] (bool on) { QSettings().setValue ("audio/keepLoops", on); refreshSetlist(); };   // le meme que Settings > Audio
    v->list->pick = [this] (int i)
    {
        if (transport->playing())
            setlistSay (tr ("Press STOP first to open another title"));
        else
            setlistOpen (i);
    };
    v->list->moved = [this] (int from, int to)
    {
        setlist.move (from, to);
        setlistChanged();
    };
    v->list->rename = [this] (int i)                 // NOM1
    {
        if (i >= 0 && i < (int) setlist.titles.size())
            renameTitleDialog (setlist.titles[(size_t) i].folder);
    };
    v->list->press = [this] (int i, TitleList::Button b) { setlistRowButton (i, b); };
    // (liaisons vers `this` : le destructeur de la fenetre les coupe avant ses membres)
    // Avancement de l'ouverture : chaque plugin attendu repond, ouvert ou non
    connect (engine, &EngineLink::pluginLoaded, this, [this] (int g, int s, const QString& name, const QString& error) { setlistPluginDone (g * 16 + s - 1, name, error); });
    connect (engine, &EngineLink::fxLoaded, this, [this] (int c, int k, const QString& name, const QString& error)
    {
        setlistPluginDone (kGroups * 16 + c * session::State::kFxSlots + k, name, error);
    });
    connect (engine, &EngineLink::stopped, this, [this] { setlistRun.waiting.clear(); setlistReady(); });
    setlistTimer.setSingleShot (true);
    connect (&setlistTimer, &QTimer::timeout, this, [this]   // un plugin ne repond pas : le concert continue
    {
        if (! setlistRun.waiting.isEmpty())
            setlistRun.trouble << (setlistRun.waiting.size() == 1 ? tr ("1 plugin did not answer") : tr ("%1 plugins did not answer").arg (setlistRun.waiting.size()));
        setlistRun.waiting.clear();
        setlistReady();
    });
    connect (transport, &Transport::playingChanged, this, [this] (bool on)
    {
        if (on && setlist.at >= 0 && setlist.at < (int) setlist.titles.size())
        {
            setlist.titles[(size_t) setlist.at].played = true;
            setlistRun.fresh = false;
        }
        refreshSetlist();
    });
    connect (setlistDock, &QDockWidget::visibilityChanged, this, [this] { if (setlistView) setlistRun.dirty = true; refreshSetlist(); });
    if (const QString last = QSettings().value ("setlist/current").toString(); ! last.isEmpty() && QFile::exists (last))
    {
        QString error;
        setlist.load (last, projectsDir(), error);
    }
}

void MainWindow::showSetlist()
{
    showLowDock (setlistDock);
    setlistRun.dirty = true;
    refreshSetlist();
}

void MainWindow::setlistSay (const QString& text, int ms)
{
    setlistRun.message = text;
    setlistRun.messageUntil = QDateTime::currentMSecsSinceEpoch() + ms;
    statusBar()->showMessage (text, ms);
    refreshSetlist();
    if (titlesPage())                                   // SL2 : et il s'efface de l'ecran de la Maschine
        QTimer::singleShot (ms + 50, this, [this] { if (titlesPage()) refreshMaschine(); });
}

const Project::Summary& MainWindow::setlistSummary (const QString& file)
{
    const QDateTime at = QFileInfo (file).lastModified();
    auto& s = setlistRun.summaries[file];
    if (! s.second.ok || s.first != at)
        s = { at, Project::summary (file) };
    return s.second;
}

void MainWindow::refreshSetlist (const LiveNotes::Now* live)
{
    if (! setlistView || ! bpmBox)
        return;
    auto& run = setlistRun;
    // Un projet ouvert autrement (Open, Hub...) : sa place dans la liste
    if (run.file != project.file)
    {
        run.file = project.file;
        run.fresh = true;
        run.dirty = true;
        setlist.at = setlist.indexOf (project.file);
        titlesSel = -1;                                 // SL2
    }
    const bool seen = ! setlistView->visibleRegion().isEmpty(), onMaschine = titlesPage();
    if (! seen && ! onMaschine)
        return;
    const qint64 ms = QDateTime::currentMSecsSinceEpoch();
    const bool playing = transport->playing();
    // Le disque : seulement quand quelque chose a change, et toutes les 3 s a l'arret (jamais pendant la lecture)
    if (run.dirty || (! playing && ms - run.scannedMs > 3000))
    {
        run.dirty = false;
        run.scannedMs = ms;
        run.next = setlist.next();
        run.previous = setlist.previous();
        run.total = 0;
        run.untimed = 0;
        run.rows.clear();
        for (const auto& t : setlist.titles)
        {
            TitleList::Row r;
            r.name = t.name;
            r.tip = QDir::toNativeSeparators (t.folder) + "\n" + tr ("Edit: double-click = rename");
            if (! t.found())
            {
                r.trouble = TitleList::Trouble::NotFound;
                r.right = tr ("Not found");
                run.rows.push_back (r);
                continue;
            }
            const auto& s = setlistSummary (t.file());
            if (s.seconds > 0)
            {
                r.right = mmss (s.seconds);
                run.total += s.seconds;
            }
            else
                ++run.untimed;
            if (const QDateTime stage = Setlist::stageDate (t.folder); stage.isValid())
            {
                r.changed = true;
                r.right = tr ("Changed on stage");
                r.tip += "\n" + tr ("Changed on stage, %1. Edit > Keep or Discard").arg (QLocale().toString (stage, QLocale::ShortFormat));
            }
            if (const auto c = run.checked.value (t.folder); ! c.isEmpty())
            {
                r.trouble = TitleList::Trouble::Missing;
                r.right = c.shortText();
            }
            run.rows.push_back (r);
        }
    }
    if (onMaschine && ! live)                        // SL2 : ses ecrans (pendant la lecture, chaque ligne les redessine deja)
        refreshMaschine();
    if (! seen)
        return;
    LiveNotes::Now own;
    if (! live)
    {
        own = liveNotesNow();
        live = &own;
    }
    setlistView->setRows (setlistRows (setlistView->editing()));

    SetlistView::Now n;
    n.any = ! setlist.file.isEmpty();
    n.set = setlist.name;
    n.playing = playing;
    n.title = project.name;
    const QColor green (126, 224, 138), orange (255, 170, 96), grey (180, 180, 192);
    if (playing)
    {
        n.state = tr ("Playing");
        if (! live->title.isEmpty() && live->title != project.name)
            n.state += QString::fromUtf8 (" · ") + live->title;   // la scene
        n.stateColor = green;
    }
    else if (run.opening)
    {
        n.state = run.plugins > 0 ? tr ("Opening... plugins %1 of %2").arg (run.plugins - run.waiting.size()).arg (run.plugins) : tr ("Opening...");
        n.stateColor = orange;
    }
    else
    {
        n.state = run.fresh ? tr ("Ready: press PLAY") : tr ("Stopped");
        n.stateColor = run.fresh ? orange : grey;
    }
    n.info = tr ("%1 BPM").arg (bpmBox->value()) + "    " + notesKeyText();
    n.clock = live->time;
    n.part = live->total;
    n.count = setlist.at >= 0 ? tr ("Title %1 of %2").arg (setlist.at + 1).arg (setlist.titles.size()) : tr ("Not in the setlist");
    n.canPrev = run.previous >= 0;
    n.canNext = run.next >= 0;
    if (run.next >= 0 && run.next < (int) setlist.titles.size())
    {
        const auto& t = setlist.titles[(size_t) run.next];
        const auto& s = run.summaries[t.file()].second;
        n.next = t.name;
        n.nextInfo = tr ("%1 BPM").arg (s.bpm) + (s.keys[(size_t) state.group].isEmpty() ? QString() : "    " + s.keys[(size_t) state.group]);
        n.hint = setlistView->compact() ? (playing ? tr ("%1, hold 1 s") : QString ("%1")).arg (t.name) : playing ? tr ("hold 1 second: the music stops") : tr ("opens %1").arg (t.name);
    }
    else
        n.next = n.hint = setlist.titles.empty() ? tr ("no title yet") : tr ("last title");
    n.total = setlist.titles.empty() ? QString()
              : tr ("%1 titles").arg (setlist.titles.size()) + (run.total > 0 ? ", " + mmss (run.total) : QString()) + (run.total > 0 && run.untimed ? " +" : "");
    n.message = ms < run.messageUntil ? run.message : QString();
    n.autoPlay = QSettings().value ("setlist/autoPlay", false).toBool();
    n.keepLoops = keepLoopsOnOpen();
    setlistView->setNow (n);
    if (setlistView->notesShown())
        setlistView->notes->setNow (*live);
}

std::vector<TitleList::Row> MainWindow::setlistRows (bool editing) const
{
    const auto& run = setlistRun;
    std::vector<TitleList::Row> rows = run.rows;
    for (int i = 0; i < (int) rows.size() && i < (int) setlist.titles.size(); ++i)
    {
        auto& r = rows[(size_t) i];
        const bool plain = r.trouble == TitleList::Trouble::None && ! r.changed;
        if (i == setlist.at)
        {
            r.kind = TitleList::Kind::Current;
            if (! editing)
                r.right = transport->playing() ? tr ("Playing") : run.opening ? tr ("Opening...") : run.fresh ? tr ("Ready") : tr ("Stopped");
        }
        else if (i == run.next)
            r.kind = TitleList::Kind::Next;
        else if (setlist.titles[(size_t) i].played)
        {
            r.kind = TitleList::Kind::Played;
            if (plain)
                r.right = tr ("Played");
        }
    }
    return rows;
}

// ------------------------------------------------------------------------------ enchainer

void MainWindow::setlistNext()
{
    setlist.at = setlist.indexOf (project.file);
    const int i = setlist.next();
    if (i < 0)
        setlistSay (setlist.titles.empty() ? tr ("The setlist is empty") : tr ("Last title"));
    else
        setlistOpen (i);
}

void MainWindow::setlistPrevious()
{
    if (transport->playing())
    {
        setlistSay (tr ("Press STOP first to go back"));
        return;
    }
    setlist.at = setlist.indexOf (project.file);
    if (const int i = setlist.previous(); i >= 0)
        setlistOpen (i);
}

bool MainWindow::setlistOpen (int i, bool asked)
{
    if (setlistRun.busy || i < 0 || i >= (int) setlist.titles.size())
        return false;
    followFolder();                                  // NOM1a : le titre qu'on quitte, renomme dans le Finder
    const Setlist::Title title = setlist.titles[(size_t) i];
    if (! title.found())
    {
        setlistRun.dirty = true;
        setlistSay (tr ("%1: not found").arg (title.name));
        return false;
    }
    setlist.at = setlist.indexOf (project.file);
    if (i == setlist.at)
    {
        setlistSay (tr ("%1 is already open").arg (title.name));
        return false;
    }
    setlistRun.messageUntil = 0;                     // un message du titre d'avant ne reste pas sur celui-ci
    setlistRun.busy = true;
    const auto free = qScopeGuard ([this] { setlistRun.busy = false; });
    cancelCountIn();
    if (transport->playing())                        // la musique d'abord : ce qui suit peut prendre un instant
    {
        transport->stop();
        engine->panic();
    }
    // Le titre qu'on quitte : ses changements a part, sans question (5a). Un projet hors de la liste : la question, comme partout
    QString kept;
    if (setlist.at < 0)
    {
        if (! asked && ! maybeSave())
            return false;
    }
    else
        switch (setlistKeepChanges())
        {
        case Kept::Nothing: break;
        case Kept::Yes: kept = tr ("Changes to %1 kept aside").arg (project.name); break;
        case Kept::Failed:                           // disque plein, cle retiree : on ne perd rien en silence
            if (titlesPage())                           // SL2 : la question s'ouvre la-bas
                setlistSay (tr ("Answer on the computer: save %1?").arg (project.name), 12000);
            if (! maybeSave())
                return false;
            break;
        }
    // Ce que le moteur va devoir ouvrir : les plugins qu'on lui envoie
    const auto sentNow = [this]
    {
        QHash<int, QString> out;
        for (int key : pluginKeys())
        {
            const int fx = key - kGroups * 16;
            out.insert (key, fx < 0 ? sentSamples[(size_t) key] : sentFx[(size_t) (fx / session::State::kFxSlots)][(size_t) (fx % session::State::kFxSlots)]);
        }
        return out;
    };
    const auto before = sentNow();
    auto& run = setlistRun;
    run.opening = run.onStage = true;
    run.trouble.clear();
    run.waiting.clear();
    if (! openProjectFile (title.file(), true))
    {
        run.opening = run.onStage = false;
        run.dirty = true;
        setlistSay (tr ("%1 cannot be read").arg (title.name));
        return false;
    }
    if (i == 0)                                      // le concert (re)commence
        for (auto& t : setlist.titles)
            t.played = false;
    setlist.at = i;
    setlist.place = i;
    titlesSel = -1;                                     // SL2
    run.file = project.file;
    run.fresh = true;
    run.dirty = true;
    if (sequencer.songMode() && ! sequencer.song().empty())
        sequencer.songStartFrom (0);                 // toujours du debut, meme si le titre d'avant s'etait arrete plus loin
    const auto after = sentNow();
    if (engine->running())
        for (auto it = after.cbegin(); it != after.cend(); ++it)
            if (! it.value().isEmpty() && it.value() != before.value (it.key()) && ! pluginOff (pluginPathAt (it.key())))
                run.waiting.insert (it.key());
    run.plugins = (int) run.waiting.size();
    if (const int missing = (int) missingFiles().size(); missing > 0)
        run.trouble << (missing == 1 ? tr ("1 file missing") : tr ("%1 files missing").arg (missing));
    if (! kept.isEmpty())
        setlistSay (kept);
    setlistTimer.start (run.waiting.isEmpty() ? kSamplesMs : kOpenWaitMs);
    refreshSetlist();
    refreshMaschine();
    return true;
}

void MainWindow::setlistPluginDone (int key, const QString& name, const QString& error)
{
    auto& run = setlistRun;
    if (! run.opening || ! run.waiting.remove (key))
        return;
    if (! error.isEmpty())
        run.trouble << tr ("%1 did not open").arg (name.isEmpty() ? tr ("A plugin") : name);
    if (run.waiting.isEmpty())
        setlistTimer.start (0);                      // apres les autres : pas de fenetre pour le dernier plugin non plus
    else
        refreshSetlist();
}

// Un titre ouvert par la setlist : un plugin ou un sample absent se dit dans la vue, jamais dans une fenetre qui bloque
bool MainWindow::setlistQuiet (const QString& text)
{
    if (! setlistRun.onStage)
        return false;
    if (! setlistRun.opening)
        setlistSay (text, 12000);
    else if (! setlistRun.trouble.contains (text))
        setlistRun.trouble << text;
    return true;
}

void MainWindow::setlistReady()
{
    auto& run = setlistRun;
    setlistTimer.stop();
    if (! std::exchange (run.opening, false))
        return;
    if (! run.trouble.isEmpty())
        setlistSay (project.name + ": " + run.trouble.join (", "), 12000);
    if (QSettings().value ("setlist/autoPlay", false).toBool() && ! transport->playing())   // 6b, un reglage
        QTimer::singleShot (0, this, [this] { if (! transport->playing()) playButton->click(); });
    refreshSetlist();
}

// 5a : ce qui a change dans le titre ouvert va dans NOM.fuzzy/stage. Le projet et ses plugins ne sont pas touches
MainWindow::Kept MainWindow::setlistKeepChanges()
{
    using session::State;
    if (! QFileInfo::exists (QFileInfo (project.file).absolutePath()))   // NOM1a : dossier parti : la question, si quelque chose a change
        return project.changedOnStage (sequencer, state, bpmBox->value()) ? Kept::Failed : Kept::Nothing;
    browserUndoTrial();                              // comme un enregistrement : un essai du BROWSER n'est pas garde
    const QString folder = QFileInfo (project.file).absolutePath(), fresh = folder + "/stage-new", stage = Setlist::stageDir (folder);
    QHash<QString, QString> files;                   // fichier du plugin -> « plugins/A-05.fzplugin »
    QHash<QString, QString> waiting;                 // fichier attendu du moteur -> fichier du plugin
    for (const QString& path : std::as_const (stagePlugins))
    {
        const QList<int> keys = pluginKeys (path);
        if (keys.isEmpty() || ! engine->running() || pluginOff (path) || restarting (keys.first()))
            continue;
        const int key = keys.first(), fx = key - kGroups * 16, c = fx / State::kFxSlots, k = fx % State::kFxSlots;
        if (fx < 0 ? pluginErrors.contains (key) : fxErrors.contains (fx))
            continue;
        const QString name = fx < 0 ? QString ("plugins/%1-%2.fzplugin").arg (groupName (key / 16)).arg (key % 16 + 1, 2, 10, QChar ('0'))
                                    : QString ("plugins/FX-%1-%2.fzplugin").arg (fxFileName (c)).arg (k + 1);
        QDir().mkpath (fresh + "/plugins");
        files.insert (path, name);
        waiting.insert (fresh + "/" + name, path);
        fx < 0 ? engine->savePlugin (key / 16, key % 16 + 1, fresh + "/" + name) : engine->saveFx (c, k, fresh + "/" + name);
    }
    if (! waiting.isEmpty())                         // 1,5 s au plus : un plugin bloque n'arrete pas le concert
    {
        QEventLoop loop;
        const auto done = [&] (int, int, const QString& file, bool ok)
        {
            const QString path = waiting.take (file);
            if (! path.isEmpty() && ! ok)
                files.remove (path);
            if (waiting.isEmpty())
                loop.quit();
        };
        const auto a = connect (engine, &EngineLink::pluginSaved, &loop, done);
        const auto b = connect (engine, &EngineLink::fxSaved, &loop, done);
        QTimer::singleShot (kSaveWaitMs, &loop, &QEventLoop::quit);
        loop.exec (QEventLoop::ExcludeUserInputEvents);
        disconnect (a);
        disconnect (b);
    }
    for (auto it = waiting.cbegin(); it != waiting.cend(); ++it)   // pas de reponse : sa derniere copie automatique, s'il y en a une
    {
        QFile::remove (it.key());
        if (const QString copy = openFileOf (it.value()); copy == it.value() || ! QFile::copy (copy, it.key()))
            files.remove (it.value());
    }
    for (auto it = files.begin(); it != files.end();)   // fenetre ouverte sans rien changer : les memes reglages
        if (bytesOf (fresh + "/" + *it) == bytesOf (it.key()))
            it = files.erase (it);
        else
            ++it;
    if (files.isEmpty() && ! project.changedOnStage (sequencer, state, bpmBox->value()))
    {
        QDir (fresh).removeRecursively();
        return Kept::Nothing;
    }
    // Des changements deja gardes (titre joue deux fois) : la version d'avant reste une fois de plus, a cote
    const QString older = folder + "/stage-before";
    QDir().mkpath (fresh);
    if (QFileInfo::exists (stage))
    {
        QDir (older).removeRecursively();
        QDir().rename (stage, older);
    }
    QString error;
    const bool ok = QDir().rename (fresh, stage) && project.saveStage (sequencer, state, bpmBox->value(), files, error);
    if (! ok)
    {
        QDir (fresh).removeRecursively();
        QDir (stage).removeRecursively();
        QDir().rename (older, stage);
        return Kept::Failed;
    }
    setlistRun.dirty = true;
    return Kept::Yes;
}

// ------------------------------------------------------------------------------ preparer

void MainWindow::setlistChanged()
{
    QString error;
    if (! setlist.file.isEmpty() && ! setlist.save (projectsDir(), error))
        QMessageBox::warning (this, tr ("Setlist"), error);
    QSettings().setValue ("setlist/current", setlist.file);
    setlist.at = setlist.indexOf (project.file);
    setlistRun.dirty = true;
    refreshSetlist();
}

bool MainWindow::setlistLoad (const QString& file)
{
    QString error;
    if (! setlist.load (file, projectsDir(), error))
    {
        QMessageBox::warning (this, tr ("Setlist"), error);
        return false;
    }
    setlistRun.checked.clear();
    setlist.at = setlist.indexOf (project.file);
    QSettings().setValue ("setlist/current", file);
    setlistRun.dirty = true;
    refreshSetlist();
    return true;
}

bool MainWindow::setlistCreate (const QString& wanted)
{
    const QString name = Setlist::cleanName (wanted), file = Setlist::fileFor (projectsDir(), name);
    if (name.isEmpty())
        return false;
    if (QFile::exists (file))
    {
        QMessageBox::warning (this, tr ("Setlist"), tr ("A setlist named %1 already exists.").arg (name));
        return false;
    }
    setlist = {};
    setlist.name = name;
    setlist.file = file;
    setlistRun.checked.clear();
    setlistChanged();
    setlistView->setEditing (true);                  // vide : on y met des titres
    return true;
}

bool MainWindow::setlistRename (const QString& wanted, bool copy)
{
    const QString name = Setlist::cleanName (wanted), file = Setlist::fileFor (projectsDir(), name), old = setlist.file;
    if (name.isEmpty() || old.isEmpty())
        return false;
    const bool same = QDir::cleanPath (file).compare (QDir::cleanPath (old), Qt::CaseInsensitive) == 0;   // majuscules seulement
    if (QFile::exists (file) && (copy || ! same))
    {
        QMessageBox::warning (this, tr ("Setlist"), tr ("A setlist named %1 already exists.").arg (name));
        return false;
    }
    if (! copy && ! QFile::rename (old, file) && ! same)
    {
        QMessageBox::warning (this, tr ("Setlist"), tr ("Cannot rename %1").arg (old));
        return false;
    }
    setlist.name = name;
    setlist.file = file;
    setlistChanged();
    return true;
}

void MainWindow::setlistAskName (bool create, bool copy)
{
    bool ok = false;
    const QString title = create ? tr ("New Setlist") : copy ? tr ("Duplicate Setlist") : tr ("Rename Setlist");
    const QString name = QInputDialog::getText (this, title, tr ("Name (for example: Concert 12 January)"), QLineEdit::Normal,
                                                create ? QString() : copy ? tr ("%1 copy").arg (setlist.name) : setlist.name, &ok);
    if (ok)
        create ? setlistCreate (name) : setlistRename (name, copy);
}

void MainWindow::setlistMenu()
{
    QMenu menu (this);
    for (const QString& name : Setlist::names (projectsDir()))
    {
        const QString file = Setlist::fileFor (projectsDir(), name);
        auto* a = menu.addAction (name, this, [this, file] { setlistLoad (file); });
        a->setCheckable (true);
        a->setChecked (QDir::cleanPath (file) == QDir::cleanPath (setlist.file));
    }
    menu.addSeparator();
    menu.addAction (tr ("New Setlist..."), this, [this] { setlistAskName (true); });
    if (! setlist.file.isEmpty())
    {
        menu.addAction (tr ("Rename..."), this, [this] { setlistAskName (false); });
        menu.addAction (tr ("Duplicate..."), this, [this] { setlistAskName (false, true); });
        menu.addAction (tr ("Delete..."), this, [this]
        {
            if (QMessageBox::question (this, tr ("Delete Setlist"), tr ("Move the setlist %1 to the trash? The projects are not touched.").arg (setlist.name)) != QMessageBox::Yes)
                return;
            if (! QFile::moveToTrash (setlist.file))
            {
                QMessageBox::warning (this, tr ("Setlist"), tr ("Cannot delete %1").arg (setlist.file));
                return;
            }
            setlist = {};
            setlistView->setEditing (false);
            setlistChanged();
        });
    }
    menu.exec (setlistView->setButton->mapToGlobal (QPoint (0, setlistView->setButton->height())));
}

void MainWindow::setlistAddDialog()
{
    QDialog d (this);
    d.setObjectName ("setlistAddTitles");
    d.setWindowTitle (tr ("Add Titles"));
    d.resize (420, 520);
    auto* col = new QVBoxLayout (&d);
    auto* text = new QLabel (tr ("The projects of %1. Cmd+click: several titles.").arg (QDir::toNativeSeparators (projectsDir())));
    text->setWordWrap (true);
    col->addWidget (text);
    auto* list = new QListWidget;
    list->setSelectionMode (QAbstractItemView::ExtendedSelection);
    for (const QFileInfo& f : QDir (projectsDir()).entryInfoList ({ "*.fuzzy" }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        if (QFile::exists (f.filePath() + "/project.json"))
        {
            const bool in = std::any_of (setlist.titles.begin(), setlist.titles.end(), [&f] (const Setlist::Title& t) { return t.folder == QDir::cleanPath (f.filePath()); });
            auto* item = new QListWidgetItem (f.completeBaseName() + (in ? "   " + tr ("(already in the list)") : QString()), list);
            item->setData (Qt::UserRole, f.filePath());
        }
    col->addWidget (list, 1);
    auto* row = new QHBoxLayout;
    auto* other = new QPushButton (tr ("Other folder..."));
    other->setAutoDefault (false);
    row->addWidget (other);
    row->addStretch (1);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button (QDialogButtonBox::Ok)->setText (tr ("Add"));
    row->addWidget (buttons);
    col->addLayout (row);
    QStringList chosen;
    connect (buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &d, &QDialog::accept);
    connect (other, &QPushButton::clicked, &d, [&]
    {
        const QString file = QFileDialog::getOpenFileName (&d, tr ("Add a Title (choose project.json in a .fuzzy folder)"), projectsDir(), tr ("Fuzzy project (project.json)"));
        if (file.isEmpty())
            return;
        chosen << QFileInfo (file).absolutePath();
        d.accept();
    });
    if (d.exec() != QDialog::Accepted)
        return;
    if (chosen.isEmpty())
        for (int i = 0; i < list->count(); ++i)      // dans l'ordre de la liste
            if (list->item (i)->isSelected())
                chosen << list->item (i)->data (Qt::UserRole).toString();
    for (const QString& f : std::as_const (chosen))
        setlist.add (f);
    if (! chosen.isEmpty())
        setlistChanged();
}

QString MainWindow::SetlistCheck::shortText() const
{
    QStringList out;
    if (! samples.isEmpty())
        out << (samples.size() == 1 ? tr ("1 sample missing") : tr ("%1 samples missing").arg (samples.size()));
    if (! plugins.isEmpty())
        out << (plugins.size() == 1 ? tr ("1 plugin missing") : tr ("%1 plugins missing").arg (plugins.size()));
    return out.join (", ");
}

void MainWindow::setlistCheck()
{
    auto& run = setlistRun;
    run.checked.clear();
    const QList<plugins::Info> known = plugins::load();
    int bad = 0;
    for (const auto& t : setlist.titles)
    {
        SetlistCheck c;
        if (t.found())
        {
            const auto s = Project::summary (t.file());
            for (const QString& path : s.files)
            {
                const QString file = path.section ('#', 0, 0);   // « kit.sfz#key=38 » -> le fichier
                if (! QFileInfo::exists (file))
                    (plugins::isPluginSound (file) ? c.plugins : c.samples) << file;
                else if (plugins::isPluginSound (file))
                    if (const auto info = plugins::infoOf (file); ! info.name.isEmpty() && pluginAbsent (info, known)
                                                                  && ! c.plugins.contains (info.name + " (" + plugins::shortFormat (info.format) + ")"))
                        c.plugins << info.name + " (" + plugins::shortFormat (info.format) + ")";
            }
        }
        bad += ! t.found() || ! c.isEmpty();
        if (! c.isEmpty())
            run.checked.insert (t.folder, c);
    }
    run.dirty = true;
    const int n = (int) setlist.titles.size();
    setlistSay (n == 0 ? tr ("The setlist is empty") : bad == 0 ? tr ("%1 titles checked: everything is there").arg (n) : tr ("%1 of %2 titles need your attention").arg (bad).arg (n), 8000);
}

void MainWindow::setlistRowButton (int i, int button)
{
    if (i < 0 || i >= (int) setlist.titles.size())
        return;
    const Setlist::Title t = setlist.titles[(size_t) i];
    const bool open = QDir::cleanPath (t.file()) == QDir::cleanPath (project.file);
    switch (button)
    {
    case TitleList::Remove:                          // de la liste seulement
        setlist.remove (i);
        setlistChanged();
        break;
    case TitleList::Fix:
        if (! t.found())
        {
            const QString file = QFileDialog::getOpenFileName (this, tr ("Where is %1? (choose project.json in its .fuzzy folder)").arg (t.name), projectsDir(), tr ("Fuzzy project (project.json)"));
            if (file.isEmpty())
                return;
            setlist.titles[(size_t) i].folder = QFileInfo (file).absolutePath();
            setlist.titles[(size_t) i].name = QFileInfo (QFileInfo (file).absolutePath()).completeBaseName();
            setlistChanged();
        }
        else
        {
            const SetlistCheck c = setlistRun.checked.value (t.folder);
            QMessageBox box (QMessageBox::Information, tr ("Missing in %1").arg (t.name),
                             (c.samples.isEmpty() ? QString() : tr ("Samples:") + "\n" + c.samples.mid (0, 12).join ("\n") + (c.samples.size() > 12 ? "\n..." : "") + "\n\n")
                                 + (c.plugins.isEmpty() ? QString() : tr ("Plugins:") + "\n" + c.plugins.mid (0, 12).join ("\n")), QMessageBox::Close, this);
            QAbstractButton* go = c.samples.isEmpty() || transport->playing() ? nullptr : box.addButton (tr ("Open and Search..."), QMessageBox::AcceptRole);
            box.exec();
            if (go && box.clickedButton() == go && (open || setlistOpen (i)))
                offerMissingFiles (true);
        }
        break;
    case TitleList::Discard:
        if (QMessageBox::question (this, tr ("Discard Changes"), tr ("Discard the changes made on stage to %1? The project stays as it was.").arg (t.name)) != QMessageBox::Yes)
            return;
        Setlist::dropStage (t.folder);
        setlistRun.dirty = true;
        refreshSetlist();
        break;
    case TitleList::Keep:
    {
        if (open && transport->playing())
        {
            setlistSay (tr ("%1 is playing: press STOP first").arg (t.name));
            return;
        }
        if (open && project.modified (sequencer, state, bpmBox->value()) && project.changedOnStage (sequencer, state, bpmBox->value()))
        {
            setlistSay (tr ("%1 is open with other changes: save it or open another title first").arg (t.name), 8000);
            return;
        }
        QString error;
        if (! Setlist::keepStage (t.folder, error))
        {
            QMessageBox::warning (this, tr ("Setlist"), error);
            return;
        }
        for (const QString& f : QDir (t.folder + "/plugins").entryList (QDir::Files))
            plugins::forgetName (t.folder + "/plugins/" + f);
        setlistRun.checked.remove (t.folder);
        setlistRun.dirty = true;
        if (open)                                    // ouvert : il se rouvre, plugins compris
        {
            for (int key : pluginKeys())
                if (const int fx = key - kGroups * 16; fx < 0)
                    sentSamples[(size_t) key] = "?";
                else
                    sentFx[(size_t) (fx / session::State::kFxSlots)][(size_t) (fx % session::State::kFxSlots)] = "?";
            openProjectFile (t.file(), true);
        }
        setlistSay (tr ("%1: the changes are now in the project").arg (t.name));
        break;
    }
    default: break;
    }
}
