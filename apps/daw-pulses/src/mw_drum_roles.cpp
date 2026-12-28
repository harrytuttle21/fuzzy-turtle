// Fuzzy John DAW Pulses — fenetre principale : les roles d'un kit de batterie (Drums 2c1, 22/12).
// roles.txt, dans le dossier du kit : une ligne par pad (« 13 Shaker ») ; # : commentaire. Lu au chargement du kit et
// quand on enregistre le fichier (bouton Edit Roles) ; garde dans le projet, par groupe. Les styles (Drums 2a)
// ecrivent sur le pad qui tient le role. Licence : GPLv3.
#include "main_window_local.h"

#include "drum_file.h"
#include "drums_view.h"

#include <QFileSystemWatcher>

QStringList MainWindow::drumsReadRoles (const QString& folder)
{
    QFile f (folder + "/roles.txt");
    if (! f.open (QIODevice::ReadOnly))
    {
        // Drums 3 : un kit qui range ses sons autrement (« pads » dans kit.json) : les roles sont les noms des sons
        if (kitOrder (folder).isEmpty())
            return {};
        QStringList out;
        static const QRegularExpression number ("^\\d{1,2}[\\s._-]+");
        for (const QString& s : kitPads (folder))
            out << QFileInfo (s).completeBaseName().remove (number).simplified().left (16).trimmed();
        out.resize (16);
        return out;
    }
    QString text = QString::fromUtf8 (f.read (20000));
    text.remove (QChar (0xFEFF));
    static const QRegularExpression line ("^\\s*(0?[1-9]|1[0-6])(?!\\d)[\\s.:=-]*(.*)$");
    QStringList out (16);
    bool any = false;
    for (const QString& l : text.split (QRegularExpression ("[\\r\\n]+")))
        if (const auto m = line.match (l); m.hasMatch())
        {
            const QString name = m.captured (2).simplified().left (16).trimmed();
            out[m.captured (1).toInt() - 1] = name;
            any = any || ! name.isEmpty();
        }
    return any ? out : QStringList();
}

QStringList MainWindow::drumsRoles (int g) const
{
    const QStringList& names = state.groupPads[(size_t) g].roleNames;
    return names.size() == 16 ? names : fixedRoles();
}

QStringList MainWindow::fixedRoles()
{
    QStringList out;
    for (int p = 1; p <= 16; ++p)
        out << DrumsView::roleName (p);
    return out;
}

QString MainWindow::drumsRole (int pad) const
{
    return drumsRoles (state.group).value (pad - 1);
}

int MainWindow::drumsPadOf (int role) const
{
    // le nom exact d'abord (un kit peut avoir Tambourine ET Shaker), puis un nom voisin
    return drumfile::padIn (drumsRoles (state.group), DrumsView::roleName (role));
}

void MainWindow::syncDrumNotes()
{
    // Drums 3 : les notes envoyees a un instrument MIDI suivent les roles (Clap = 39 sur n'importe quel pad)
    for (int g = 0; g < session::kGroups; ++g)
        if (const QStringList& now = state.groupPads[(size_t) g].roleNames; ! drumNotesKnown || drumNotesOf[(size_t) g] != now)
        {
            drumNotesOf[(size_t) g] = now;
            engine->setDrumNotes (g, drumfile::notesOf (drumsRoles (g)));
        }
    drumNotesKnown = true;
}

QString MainWindow::drumsKitFolder (int g) const
{
    // Le dossier le plus frequent parmi les samples du groupe (quelques sons peuvent avoir ete remplaces)
    QHash<QString, int> count;
    QString best;
    for (int p = 1; p <= 16; ++p)
        if (const QString s = state.sourceFile ((size_t) state.index (g, p)); ! s.isEmpty() && ! session::isInstrumentPath (s))
        {
            const QString dir = QFileInfo (s).absolutePath();
            if (++count[dir] > count.value (best, 0) || best.isEmpty())
                best = dir;
        }
    return best;
}

void MainWindow::drumsEditRoles()
{
    const QString folder = drumsKitFolder (state.group);
    if (folder.isEmpty() || ! QDir (folder).exists())
    {
        QMessageBox::information (this, tr ("Edit Roles"), tr ("Load a kit on this group first: its roles are in the file roles.txt, in the folder of the kit."));
        return;
    }
    const QString file = folder + "/roles.txt";
    if (! QFile::exists (file))
    {
        QString text = QString ("# %1 - roles of the pads: number, then name\n").arg (QFileInfo (folder).fileName());
        const QStringList own = drumsReadRoles (folder);   // l'ordre du kit, pas celui d'un ancien projet
        for (int p = 1; p <= 16; ++p)
            text += QString ("%1 %2\n").arg (p, 2, 10, QChar ('0')).arg (own.size() == 16 ? own[p - 1] : drumsRole (p));
        QSaveFile f (file);
        if (! f.open (QIODevice::WriteOnly) || f.write (text.toUtf8()) < 0 || ! f.commit())
        {
            QMessageBox::warning (this, tr ("Edit Roles"), tr ("Cannot write %1").arg (QDir::toNativeSeparators (file)));
            return;
        }
    }
    if (! rolesWatcher)
    {
        rolesWatcher = new QFileSystemWatcher (this);
        // un editeur remplace souvent le fichier au lieu de l'ecrire : le dossier est surveille aussi
        connect (rolesWatcher, &QFileSystemWatcher::fileChanged, this, [this] { QTimer::singleShot (150, this, &MainWindow::drumsRolesChanged); });
        connect (rolesWatcher, &QFileSystemWatcher::directoryChanged, this, [this] { QTimer::singleShot (150, this, &MainWindow::drumsRolesChanged); });
    }
    if (const QStringList old = rolesWatcher->files() + rolesWatcher->directories(); ! old.isEmpty())
        rolesWatcher->removePaths (old);
    rolesFolder = folder;
    rolesWatcher->addPaths ({ folder, file });
    drumsRolesChanged();                             // le fichier a pu changer depuis le chargement du kit
    if (! QDesktopServices::openUrl (QUrl::fromLocalFile (file)))
        statusBar()->showMessage (tr ("Open this file in a text editor: %1").arg (QDir::toNativeSeparators (file)), 8000);
}

void MainWindow::drumsRolesChanged()
{
    const QString file = rolesFolder + "/roles.txt";
    if (rolesFolder.isEmpty() || ! QFile::exists (file))
        return;                                      // en cours de remplacement (ou efface : les roles du projet restent)
    if (! rolesWatcher->files().contains (file))
        rolesWatcher->addPath (file);
    const QStringList read = drumsReadRoles (rolesFolder);
    const bool ordered = ! kitOrder (rolesFolder).isEmpty();
    const QStringList files = ordered ? kitPads (rolesFolder) : QStringList();
    bool changed = false;
    for (int g = 0; g < session::kGroups; ++g)
    {
        if (drumsKitFolder (g) != rolesFolder)
            continue;
        QStringList roles = read;
        if (ordered && read.size() == 16)            // Drums 3 : ancien projet, sons dans l'ordre d'avant : le role suit le son
            for (int p = 1; p <= 16; ++p)
                if (const int at = (int) files.indexOf (state.sourceFile ((size_t) state.index (g, p))); at >= 0)
                    roles[p - 1] = read[at];
        if (state.groupPads[(size_t) g].roleNames != roles)
        {
            state.groupPads[(size_t) g].roleNames = roles;
            changed = true;
        }
    }
    if (! changed)
        return;
    syncDrumNotes();
    drumsView->update();
    refreshMaschine();
    toast ("ROLES UPDATED");
}
