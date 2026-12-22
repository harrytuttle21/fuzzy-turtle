// Fuzzy John DAW Pulses — fenetre principale : les roles d'un kit de batterie (Drums 2c1, 22/12).
// roles.txt, dans le dossier du kit : une ligne par pad (« 13 Shaker ») ; # : commentaire. Lu au chargement du kit et
// quand on enregistre le fichier (bouton Edit Roles) ; garde dans le projet, par groupe. Les styles (Drums 2a)
// ecrivent sur le pad qui tient le role. Licence : GPLv3.
#include "main_window_local.h"

#include "drums_view.h"

#include <QFileSystemWatcher>

namespace
{
// « Closed HH », « closed-hat », « CH » : le meme role (0 : inconnu)
int fixedRole (const QString& name)
{
    QString key;
    for (const QChar c : name.toLower())
        if (c.isLetter())
            key += c;
    static const QHash<QString, int> roles {
        { "kick", 1 }, { "bassdrum", 1 }, { "bd", 1 }, { "kickdrum", 1 },
        { "snare", 2 }, { "sd", 2 }, { "snaredrum", 2 },
        { "closedhh", 3 }, { "closedhat", 3 }, { "closedhihat", 3 }, { "ch", 3 }, { "chh", 3 }, { "hihat", 3 }, { "hat", 3 }, { "hh", 3 }, { "hhclosed", 3 },
        { "openhh", 4 }, { "openhat", 4 }, { "openhihat", 4 }, { "oh", 4 }, { "ohh", 4 }, { "hhopen", 4 },
        { "clap", 5 }, { "handclap", 5 }, { "cp", 5 },
        { "rim", 6 }, { "rimshot", 6 }, { "sidestick", 6 }, { "rs", 6 },
        { "lowtom", 7 }, { "tomlow", 7 }, { "floortom", 7 }, { "lt", 7 },
        { "midtom", 8 }, { "tommid", 8 }, { "mt", 8 }, { "tom", 8 },
        { "hightom", 9 }, { "tomhigh", 9 }, { "hitom", 9 }, { "ht", 9 },
        { "crash", 10 }, { "cymbal", 10 }, { "ride", 11 }, { "cowbell", 12 },
        { "tambourine", 13 }, { "tamb", 13 }, { "shaker", 13 }, { "maracas", 13 },
        { "congahi", 14 }, { "conga", 14 }, { "bongo", 14 }, { "bongohi", 14 }, { "congalo", 15 }, { "bongolo", 15 }, { "perc", 16 } };
    return roles.value (key, 0);
}
}

QStringList MainWindow::drumsReadRoles (const QString& folder)
{
    QFile f (folder + "/roles.txt");
    if (! f.open (QIODevice::ReadOnly))
        return {};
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

QString MainWindow::drumsRole (int pad) const
{
    const QStringList& names = state.groupPads[(size_t) state.group].roleNames;
    return names.size() == 16 ? names.value (pad - 1) : DrumsView::roleName (pad);
}

int MainWindow::drumsPadOf (int role) const
{
    const QStringList& names = state.groupPads[(size_t) state.group].roleNames;
    if (names.size() != 16)
        return role;
    // le nom exact d'abord (un kit peut avoir Tambourine ET Shaker), puis un nom voisin
    for (int p = 1; p <= 16; ++p)
        if (names[p - 1].compare (DrumsView::roleName (role), Qt::CaseInsensitive) == 0)
            return p;
    for (int p = 1; p <= 16; ++p)
        if (fixedRole (names[p - 1]) == role)
            return p;
    return 0;
}

QString MainWindow::drumsKitFolder (int g) const
{
    // Le dossier le plus frequent parmi les samples du groupe (quelques sons peuvent avoir ete remplaces)
    QHash<QString, int> count;
    QString best;
    for (int p = 1; p <= 16; ++p)
        if (const QString s = state.samples[(size_t) state.index (g, p)]; ! s.isEmpty() && ! session::isInstrumentPath (s))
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
        for (int p = 1; p <= 16; ++p)
            text += QString ("%1 %2\n").arg (p, 2, 10, QChar ('0')).arg (drumsRole (p));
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
    const QStringList roles = drumsReadRoles (rolesFolder);
    bool changed = false;
    for (int g = 0; g < session::kGroups; ++g)
        if (drumsKitFolder (g) == rolesFolder && state.groupPads[(size_t) g].roleNames != roles)
        {
            state.groupPads[(size_t) g].roleNames = roles;
            changed = true;
        }
    if (! changed)
        return;
    drumsView->update();
    refreshMaschine();
    toast ("ROLES UPDATED");
}
