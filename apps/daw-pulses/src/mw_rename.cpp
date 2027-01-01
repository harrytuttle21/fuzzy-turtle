// Fuzzy DAW Pulses — fenetre principale : renommer un titre (NOM1, 31/12, choix 1a, 2a, 3a). File > Rename Project..., ou double-clic
// sur un titre dans Setlist > Edit. Le dossier NOM.fuzzy change de nom ; suivent : les setlists, Open Recent, et les projets qui
// utilisent des fichiers de ce dossier. Le projet ouvert est enregistre avant, puis rouvert : aucun ancien chemin ne reste. Licence : GPLv3.
#include "main_window_local.h"

#include <QInputDialog>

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

bool MainWindow::renameTitle (const QString& folder, const QString& wanted)
{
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
    QStringList places { QFileInfo (from).absolutePath(), projectsDir() }, users;
    places.removeDuplicates();
    QStringList files;
    for (const QString& p : std::as_const (places))
        for (const QFileInfo& d : QDir (p).entryInfoList ({ "*.fuzzy" }, QDir::Dirs | QDir::NoDotAndDotDot))
            files << QDir::cleanPath (d.filePath());
    for (const auto& t : setlist.titles)
        files << QDir::cleanPath (t.folder);
    files.removeDuplicates();
    for (const QString& f : std::as_const (files))
        if (QDir::cleanPath (f).compare (from, Qt::CaseInsensitive) != 0)
            for (const QString& json : { f + "/project.json", f + "/stage/project.json" })
                if (Project::filesFrom (json, from) > 0)
                    users << json;
    QStringList names;
    for (const QString& u : std::as_const (users))
        if (const QString n = u.section (".fuzzy/", 0, -2).section ('/', -1); ! names.contains (n))
            names << n;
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
    QStringList failed;
    for (const QString& u : std::as_const (users))
        if (QString error; ! Project::repoint (u, from, to, error))
            failed << error;
    // Setlists et recents
    Setlist::folderMovedEverywhere (projectsDir(), from, to);
    setlist.folderMoved (from, to);
    setlistRun.checked.remove (from);
    setlistRun.dirty = true;
    QSettings s;
    QStringList recents = s.value ("recentProjects").toStringList();
    for (QString& r : recents)
        if (QDir::cleanPath (r).startsWith (from + "/", Qt::CaseInsensitive))
            r = to + "/project.json";
    recents.removeDuplicates();
    s.setValue ("recentProjects", recents);
    if (QDir::cleanPath (s.value ("lastProject").toString()).startsWith (from + "/", Qt::CaseInsensitive))
        s.setValue ("lastProject", to + "/project.json");
    if (open)
        openProjectFile (to + "/project.json", true);
    if (! failed.isEmpty())
        QMessageBox::warning (this, title, failed.join ("\n"));
    statusBar()->showMessage (tr ("%1 is now %2").arg (old, name), 5000);
    setlistSay (tr ("%1 is now %2").arg (old, name));
    return true;
}
