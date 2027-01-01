// Fuzzy DAW Pulses — fenetre principale : renommer un titre (NOM1, 31/12, choix 1a, 2a, 3a). File > Rename Project..., ou double-clic
// sur un titre dans Setlist > Edit. Le dossier NOM.fuzzy change de nom ; suivent : les setlists, Open Recent, et les projets qui
// utilisent des fichiers de ce dossier. Le projet ouvert est enregistre avant, puis rouvert : aucun ancien chemin ne reste. Licence : GPLv3.
#include "main_window_local.h"

#include <QInputDialog>

#ifdef Q_OS_UNIX
 #include <sys/stat.h>
#endif

void MainWindow::renameTitleDialog (const QString& folder)
{
    const QString old = QFileInfo (folder).completeBaseName();
    if (! QFile::exists (folder + "/project.json"))
    {
        QMessageBox::warning (this, tr ("Rename Project"), tr ("%1 was not found.").arg (old));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText (this, tr ("Rename Project"),
                                                tr ("New name of %1 (A-Z, 0-9, - and _ ; %2 characters at most):").arg (old).arg (Project::kNameLength),
                                                QLineEdit::Normal, old, &ok);
    if (ok && ! name.trimmed().isEmpty())
        renameTitle (folder, name);
}

QStringList MainWindow::projectsUsing (const QString& folder) const
{
    QStringList places { QFileInfo (folder).absolutePath(), projectsDir() }, folders, users;
    places.removeDuplicates();
    for (const QString& p : std::as_const (places))
        for (const QFileInfo& d : QDir (p).entryInfoList ({ "*.fuzzy" }, QDir::Dirs | QDir::NoDotAndDotDot))
            folders << QDir::cleanPath (d.filePath());
    for (const auto& t : setlist.titles)
        folders << QDir::cleanPath (t.folder);
    folders.removeDuplicates();
    for (const QString& f : std::as_const (folders))
        if (f.compare (QDir::cleanPath (folder), Qt::CaseInsensitive) != 0)
            for (const QString& json : { f + "/project.json", f + "/stage/project.json" })
                if (Project::filesFrom (json, folder) > 0)
                    users << json;
    return users;
}

QStringList MainWindow::titlesOf (const QStringList& jsons)
{
    QStringList names;
    for (const QString& u : jsons)
        if (const QString n = u.section (".fuzzy/", 0, -2).section ('/', -1); ! names.contains (n))
            names << n;
    return names;
}

QStringList MainWindow::titleMoved (const QString& from, const QString& to, const QStringList& users)
{
    QStringList failed;
    for (const QString& u : users)
        if (QString error; ! Project::repoint (u, from, to, error))
            failed << error;
    Setlist::folderMovedEverywhere (projectsDir(), from, to);
    setlist.folderMoved (from, to);
    setlistRun.checked.remove (from);
    setlistRun.dirty = true;
    QSettings s;
    QStringList recents = s.value ("recentProjects").toStringList();
    for (QString& r : recents)
        r = Project::movedPath (r, from, to);
    recents.removeDuplicates();
    s.setValue ("recentProjects", recents);
    if (const QString last = s.value ("lastProject").toString(); ! last.isEmpty())
        s.setValue ("lastProject", Project::movedPath (last, from, to));
    return failed;
}

bool MainWindow::renameTitle (const QString& folder, const QString& wanted)
{
    if (followFolder() == Followed::Moved && ! QFileInfo::exists (folder))   // deja renomme dans le Finder entre-temps
        return renameTitle (QFileInfo (project.file).absolutePath(), wanted);
    const QString title = tr ("Rename Project"), from = QDir::cleanPath (folder), old = QFileInfo (from).completeBaseName(), name = Project::cleanName (wanted);
    const QString to = QFileInfo (from).absolutePath() + "/" + name + ".fuzzy";
    if (to == from)
        return true;
    const bool onlyCase = to.compare (from, Qt::CaseInsensitive) == 0;
    const bool open = ! project.file.isEmpty() && QDir::cleanPath (QFileInfo (project.file).absolutePath()).compare (from, Qt::CaseInsensitive) == 0;
    if (open && (transport->playing() || setlistRun.busy))
    {
        QMessageBox::information (this, title, tr ("%1 is playing. Press Stop first.").arg (old));
        return false;
    }
    if (QFileInfo::exists (to) && ! onlyCase)
    {
        QMessageBox::warning (this, title, tr ("A project named %1 already exists here.").arg (name));
        return false;
    }
    // Les projets qui utilisent un son de ce dossier (Save As garde parfois les fichiers de l'ancien)
    const QStringList users = projectsUsing (from), names = titlesOf (users);
    if (! open && ! project.file.isEmpty() && users.contains (QDir::cleanPath (project.file)))
    {
        QMessageBox::information (this, title, tr ("%1 is open and uses files of %2. Open another project first.").arg (project.name, old));
        return false;
    }
    if (! names.isEmpty()
        && QMessageBox::question (this, title, tr ("These projects use files of %1: %2.\nThey will be updated to find them under the new name. Rename?").arg (old, names.join (", ")))
               != QMessageBox::Yes)
        return false;
    if (open && (project.modified (sequencer, state, bpmBox->value()) || ! stagePlugins.isEmpty()) && ! saveProject())
        return false;
    if (! QDir().rename (from, to))
    {
        QMessageBox::warning (this, title, tr ("Cannot rename %1. Is the disk write-protected?").arg (from));
        return false;
    }
    const QStringList failed = titleMoved (from, to, users);
    if (open)
        openProjectFile (to + "/project.json", true);
    if (! failed.isEmpty())
        QMessageBox::warning (this, title, failed.join ("\n"));
    statusBar()->showMessage (tr ("%1 is now %2").arg (old, name), 5000);
    setlistSay (tr ("%1 is now %2").arg (old, name));
    return true;
}

// ------------------------------------------------------------------------------ renomme dans le Finder (NOM1a)
// Avant : l'ancien nom restait affiche, et Cmd+S recreait un dossier a l'ancien nom, sans les samples.

MainWindow::FolderSeen MainWindow::lookAtFolder (const QString& folder)
{
    FolderSeen s;
    const QFileInfo json (folder + "/project.json");
    if (! json.exists())
        return s;
    s.path = QDir::cleanPath (folder);
#ifdef Q_OS_UNIX
    struct stat st;
    if (::stat (QFile::encodeName (folder).constData(), &st) == 0)
    {
        s.disk = (quint64) st.st_dev;
        s.number = (quint64) st.st_ino;
    }
#endif
    s.size = json.size();
    s.time = json.lastModified().toMSecsSinceEpoch();
    return s;
}

MainWindow::Followed MainWindow::followFolder()
{
    if (project.file.isEmpty())
        return Followed::Same;
    const QString from = QDir::cleanPath (QFileInfo (project.file).absolutePath());
    const bool there = QFileInfo::exists (from);
    if (folderSeen.path != from)                     // jamais vu la : rien a comparer
    {
        if (there)
            noteFolder();
        return Followed::Same;
    }
    const FolderSeen now = there ? lookAtFolder (from) : FolderSeen {};
    const auto same = [this] (const FolderSeen& f) { return folderSeen.number != 0 && f.number == folderSeen.number && f.disk == folderSeen.disk; };
    if (there && (same (now) || folderSeen.number == 0 || now.path.isEmpty()))
    {
        if (! now.path.isEmpty())
            folderSeen = now;
        return Followed::Same;
    }
    // Le meme dossier, sous un autre nom, au meme endroit (ou dans le dossier des projets)
    QString to;
    QStringList alike, places { QFileInfo (from).absolutePath(), projectsDir() };
    places.removeDuplicates();
    for (const QString& p : std::as_const (places))
        for (const QFileInfo& d : QDir (p).entryInfoList (QDir::Dirs | QDir::NoDotAndDotDot))
            if (const FolderSeen f = lookAtFolder (d.filePath()); ! f.path.isEmpty() && f.path != from)
            {
                if (same (f) && to.isEmpty())
                    to = f.path;
                else if (f.size == folderSeen.size && f.time == folderSeen.time && ! alike.contains (f.path))
                    alike << f.path;
            }
    if (to.isEmpty() && there)                       // remplace par un autre du meme nom (synchronisation) : on reste la
    {
        folderSeen = now;
        return Followed::Same;
    }
    if (to.isEmpty() && alike.size() == 1)           // disque sans numeros fiables : le meme project.json, et un seul
        to = alike[0];
    if (to.isEmpty())
        return Followed::Gone;
    const QString old = project.name;
    QStringList users = projectsUsing (from);
    users.removeAll (to + "/project.json");          // lui-meme : ses chemins se lisent d'apres son dossier
    users.removeAll (to + "/stage/project.json");
    const QStringList names = titlesOf (users), failed = titleMoved (from, to, users);
    project.folderMoved (to);                        // d'abord : le rechargement des samples regarde ce dossier
    movePaths (from, to);
    noteFolder();
    setlistRun.file = project.file;                  // le meme titre : il reste « Ready » ou « Stopped »
    updateTitle();
    refreshAll();
    const QString text = old == project.name ? tr ("The folder of %1 was renamed").arg (old) : tr ("Folder renamed: %1 is now %2").arg (old, project.name);
    setlistSay (text + (names.isEmpty() ? QString() : ". " + tr ("Updated too: %1").arg (names.join (", "))) + (failed.isEmpty() ? QString() : ". " + failed.join (", ")), 8000);
    return Followed::Moved;
}

void MainWindow::followFolderSoon()
{
    QTimer::singleShot (250, this, [this]
    {
        if (! transport->playing() && ! setlistRun.busy && exportRun.phase == 0 && ! QApplication::activeModalWidget())
            followFolder();
    });
}

void MainWindow::movePaths (const QString& from, const QString& to)
{
    using session::State;
    const auto change = [&] (QString& p) { if (! p.isEmpty()) p = Project::movedPath (p, from, to); };
    const auto moved = [&] (const QString& p) { return Project::movedPath (p, from, to); };
    const auto edit = [&] (session::SoundEdit& e) { change (e.original); change (e.file); };
    const auto multi = [&] (QVector<session::MultiTrack>& tracks)
    {
        for (auto& track : tracks)
            for (auto& clip : track.clips)
            {
                change (clip.file);
                edit (clip.edit);
            }
    };
    const auto sound = [&] (SoundCopy& s)
    {
        change (s.sample);
        edit (s.edit);
        for (QString& f : s.fx.path)
            change (f);
    };
    // Le moteur a deja les plugins ouverts : rien a rouvrir, seulement le nouveau chemin
    for (size_t i = 0; i < state.samples.size(); ++i)
    {
        const QString was = state.samples[i];
        change (state.samples[i]);
        edit (state.soundEdit[i]);
        change (sentSamples[i]);
        padsToReload = padsToReload || (state.samples[i] != was && ! plugins::isPluginSound (was));
    }
    for (auto& chain : state.fxPath)
        for (QString& f : chain)
            change (f);
    for (auto& chain : sentFx)
        for (QString& f : chain)
            change (f);
    multi (state.multi);
    for (size_t i = 0; i < sentClips.size(); ++i)
        if (const QString was = sentClips[i]; ! was.isEmpty())
        {
            change (sentClips[i]);
            if (sentClips[i] != was)
                clipsToReload.insert ((int) i);
        }
    {
        std::lock_guard<std::mutex> lk (undoLock);   // Cmd+Z suit aussi
        for (auto* stack : { &undoStack, &redoStack })
            for (auto& step : *stack)
            {
                for (auto& s : step.sounds)
                    sound (s.second);
                change (step.clip.file);
                for (auto& clip : step.clips)        // MA1
                    change (clip.file);
                for (auto& row : step.fxRows)
                    for (QString& f : row.second.path)
                        change (f);
                multi (step.multi);
                for (auto& chain : step.multiFxPath)
                    for (QString& f : chain)
                        change (f);
                for (QString& f : step.fxPath)
                    change (f);
                for (auto& f : step.files)
                {
                    change (f.from);
                    change (f.to);
                }
            }
    }
    for (auto& s : soundClips)
        sound (s.second);
    change (fxClipFile);
    for (QString& f : brTrial)
        change (f);
    change (brDir);
    change (fileDir);
    // Copies automatiques, plantages, essais : par fichier de plugin
    const auto keys = [&] (auto& table)
    {
        const auto old = std::exchange (table, {});
        for (auto it = old.cbegin(); it != old.cend(); ++it)
            table.insert (moved (it.key()), it.value());
    };
    const auto set = [&] (QSet<QString>& files)
    {
        for (const QString& f : std::exchange (files, {}))
            files.insert (moved (f));
    };
    keys (settingsCopies);
    keys (triedPlugins);
    keys (otherFormat);
    for (QString& f : triedPlugins)
        change (f);
    for (QString& f : otherFormat)
        change (f);
    keys (loadCrashCount);
    keys (instrumentNames);
    for (auto& p : pendingCopies)
        change (p.first);
    for (auto& r : revivals)
        change (r.path);
    for (auto* files : { &touchedPlugins, &pluginWindows, &stagePlugins, &setAsidePlugins })
        set (*files);
    plugins::pathsMoved (moved);
    // Les samples et les blocs audio : relus a leur nouvelle place, mais jamais pendant la lecture (mw_disk.cpp : au Stop)
    if (! transport->playing())
        reloadCopies();
}
