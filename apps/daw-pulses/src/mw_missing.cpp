// Fuzzy John DAW Pulses — fenetre principale : fichiers introuvables d'un projet (RC4b).
// Samples des pads, instruments, blocs de Multi Audio, plugins : a l'ouverture (ou File > Find Missing Files...),
// la liste de ce qui manque ; on cherche dans un dossier ou un disque, ou on montre un fichier. Rien n'est ecrit
// dans le projet avant de l'enregistrer. Licence : GPLv3.
#include "main_window_local.h"

#include <QDirIterator>
#include <QProgressDialog>
#include <QTreeWidget>

namespace
{
QString baseOf (const QString& path) { return path.section ('#', 0, 0); }   // « kit.sfz#key=38 » -> le fichier

bool isFile (const QString& path) { return QFileInfo::exists (path); }

// Memes lettres, meme forme : le Mac range « é » en deux signes
QString key (const QString& name) { return name.normalized (QString::NormalizationForm_C).toLower(); }
}

int MainWindow::sameEnd (const QString& a, const QString& b)
{
    // Combien de noms identiques en partant de la fin : /x/Drums/Kick.wav et /y/Drums/Kick.wav -> 2
    const QStringList la = key (a).split ('/', Qt::SkipEmptyParts), lb = key (b).split ('/', Qt::SkipEmptyParts);
    int n = 0;
    while (n < la.size() && n < lb.size() && la[la.size() - 1 - n] == lb[lb.size() - 1 - n])
        ++n;
    return n;
}

QList<MainWindow::MissingFile> MainWindow::missingFiles() const
{
    QList<MissingFile> list;
    auto add = [&list] (const QString& path, const QString& where)
    {
        const QString file = baseOf (path);
        if (file.isEmpty() || isFile (file))
            return;
        for (auto& m : list)
            if (m.path == file)
            {
                if (! m.where.contains (where))
                    m.where << where;
                return;
            }
        list.append ({ file, { where }, {}, false });
    };
    for (int i = 0; i < kGroups * 16; ++i)
        add (state.samples[(size_t) i], QString ("%1 %2").arg (groupName (i / 16)).arg (i % 16 + 1, 2, 10, QChar ('0')));
    for (const auto& track : state.multi)
        for (const auto& clip : track.clips)
            add (clip.file, tr ("Multi Audio: %1").arg (track.name));
    for (const auto& chain : state.fxPath)
        for (const auto& p : chain)
            add (p, tr ("Effects"));
    return list;
}

int MainWindow::searchMissing (QList<MissingFile>& list, const QString& folder, const std::function<bool (int files)>& keepGoing)
{
    // Cherche par le nom, sous-dossiers compris ; plusieurs fichiers du meme nom : celui dont les dossiers
    // ressemblent le plus a l'ancien chemin. keepGoing : faux = arreter
    QMultiHash<QString, int> wanted;
    for (int i = 0; i < list.size(); ++i)
        if (list[i].found.isEmpty())
            wanted.insert (key (QFileInfo (list[i].path).fileName()), i);
    QHash<int, int> best, ties;
    int seen = 0;
    QDirIterator it (folder, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString file = it.next();
        if (++seen % 500 == 0 && keepGoing && ! keepGoing (seen))
            break;
        const auto who = wanted.values (key (it.fileName()));
        for (int i : who)
        {
            const int score = sameEnd (file, list[i].path);
            // Reglages d'un plugin (« B-01.fzplugin ») : le meme nom existe dans tous les projets : son projet aussi
            if (plugins::isPluginSound (file) && score < 3)
                continue;
            if (score > best.value (i))
            {
                best[i] = score;
                ties[i] = 1;
                list[i].found = file;
            }
            else if (score == best.value (i))
                ++ties[i];
        }
    }
    int n = 0;
    for (auto b = best.cbegin(); b != best.cend(); ++b, ++n)
        list[b.key()].several = ties.value (b.key()) > 1;
    return n;
}

void MainWindow::locateMissing (QList<MissingFile>& list, int index, const QString& file)
{
    // Le fichier montre ; ceux qui etaient dans le meme dossier (ou en dessous) sont sans doute a cote
    list[index].found = file;
    list[index].several = false;
    const int same = sameEnd (file, list[index].path);
    const auto above = [same] (const QString& p) { return p.section ('/', 0, -1 - std::max (1, same)); };
    const QString from = above (list[index].path), to = above (file);
    if (from.isEmpty())
        return;
    for (auto& m : list)
        if (m.found.isEmpty() && m.path.startsWith (from + "/") && isFile (to + m.path.mid (from.size())))
            m.found = to + m.path.mid (from.size());
}

int MainWindow::applyFound (const QList<MissingFile>& list)
{
    int n = 0;
    QHash<QString, QString> moved;
    for (const auto& m : list)
        if (! m.found.isEmpty())
        {
            moved.insert (m.path, m.found);
            if (plugins::isPluginSound (m.path))
                plugins::setSyncOn (m.found, plugins::syncOn (m.path));   // P2
            ++n;
        }
    if (! n)
        return 0;
    const auto fix = [&moved] (QString& path)
    {
        const auto it = moved.constFind (baseOf (path));
        if (path.isEmpty() || it == moved.constEnd())
            return false;
        path = *it + path.mid (baseOf (path).size());
        return true;
    };
    for (size_t i = 0; i < state.samples.size(); ++i)
        if (fix (state.samples[i]))
            sentSamples[i] = "?";                    // a renvoyer au moteur, meme si le chemin n'a pas change (disque rebranche)
    const auto fixEdit = [&fix] (session::SoundEdit& e)   // ED1 : l'original est souvent a cote du son retrouve
    {
        if (e.original.isEmpty())
            return;
        const bool found = fix (e.file);
        const QString near = QFileInfo (e.file).absolutePath() + "/" + QFileInfo (e.original).fileName();
        if (! fix (e.original) && found && ! isFile (e.original) && isFile (near))
            e.original = near;
    };
    for (auto& e : state.soundEdit)
        fixEdit (e);
    for (auto& track : state.multi)
        for (auto& clip : track.clips)
        {
            fix (clip.file);
            fixEdit (clip.edit);                     // ED3
        }
    for (auto& chain : state.fxPath)
        for (auto& p : chain)
            fix (p);
    syncSamples();
    syncClips (true);
    syncFx (true);
    if (multiView)
        multiChanged();
    refreshAll();
    toast (tr ("%1 file(s) found. Save the project to keep them").arg (n));
    return n;
}

void MainWindow::offerMissingFiles (bool asked)
{
    const QList<MissingFile> start = missingFiles();
    if (start.isEmpty())
    {
        if (asked)
            QMessageBox::information (this, tr ("Missing Files"), tr ("Nothing is missing: every sample, instrument and plugin file of this project was found."));
        return;
    }
    if (missingDialog)
        missingDialog->close();
    auto* d = new QDialog (this);
    missingDialog = d;
    d->setObjectName ("missingFiles");
    d->setAttribute (Qt::WA_DeleteOnClose);
    d->setWindowTitle (tr ("Missing Files"));
    d->resize (860, 420);
    auto* col = new QVBoxLayout (d);
    auto* text = new QLabel;
    text->setWordWrap (true);
    col->addWidget (text);
    auto* tree = new QTreeWidget;
    tree->setRootIsDecorated (false);
    tree->setSelectionMode (QAbstractItemView::SingleSelection);
    tree->setHeaderLabels ({ tr ("File"), tr ("Used by"), tr ("Where") });
    tree->setColumnWidth (0, 220);
    tree->setColumnWidth (1, 150);
    tree->setTextElideMode (Qt::ElideMiddle);
    col->addWidget (tree, 1);
    auto* row = new QHBoxLayout;
    auto* search = new QPushButton (tr ("Search in a Folder..."));
    auto* locate = new QPushButton (tr ("Locate..."));
    auto* again = new QPushButton (tr ("Check Again"));
    auto* skip = new QPushButton (tr ("Skip"));
    auto* use = new QPushButton (tr ("Use Found Files"));
    search->setToolTip (tr ("Choose a folder or a disk: the files are searched by name, in its subfolders too"));
    locate->setToolTip (tr ("Show where the chosen file is; the files next to it are found too"));
    again->setToolTip (tr ("After plugging in a disk"));
    skip->setToolTip (tr ("Keep the project open: those sounds stay silent. File > Find Missing Files... comes back here"));
    for (auto* b : { search, locate, again })
        row->addWidget (b);
    row->addStretch (1);
    row->addWidget (skip);
    row->addWidget (use);
    col->addLayout (row);
    use->setDefault (true);

    auto list = std::make_shared<QList<MissingFile>> (start);
    auto show = [list, tree, text, use, locate]
    {
        const int keep = std::max (0, tree->indexOfTopLevelItem (tree->currentItem()));
        tree->clear();
        int found = 0, several = 0;
        QStringList disks;
        for (const auto& m : *list)
        {
            found += ! m.found.isEmpty();
            several += m.several;
            if (const QString disk = plugins::missingDisk (m.path); m.found.isEmpty() && ! disk.isEmpty() && ! disks.contains (disk))
                disks << disk;
            auto* item = new QTreeWidgetItem (tree, { QFileInfo (m.path).fileName(),
                                                      m.where.size() > 4 ? m.where.mid (0, 4).join (", ") + "..." : m.where.join (", "),
                                                      m.found.isEmpty() ? tr ("missing: %1").arg (m.path)
                                                                        : (m.several ? tr ("check it (several with this name): ") : QString()) + m.found });
            item->setToolTip (1, m.where.join (", "));
            item->setToolTip (2, m.found.isEmpty() ? m.path : tr ("Before: %1\nNow: %2").arg (m.path, m.found));
            item->setForeground (2, m.found.isEmpty() ? QColor (235, 110, 100) : m.several ? QColor (235, 190, 90) : QColor (110, 210, 130));
        }
        tree->setCurrentItem (tree->topLevelItem (std::min (keep, tree->topLevelItemCount() - 1)));
        QString t = found == 0 ? tr ("%1 file(s) of this project were not found: those sounds stay silent.").arg (list->size())
                               : tr ("%1 of %2 file(s) found.").arg (found).arg (list->size())
                                     + (several ? " " + tr ("%1 to check: other files have the same name.").arg (several) : QString());
        if (! disks.isEmpty())
            t += "\n" + tr ("Disk not connected: %1. Plug it in, then Check Again.").arg (disks.join (", "));
        text->setText (t);
        use->setEnabled (found > 0);
        locate->setEnabled (! list->isEmpty());
    };
    show();
    connect (search, &QPushButton::clicked, d, [this, d, list, show]
    {
        const QString dir = QFileDialog::getExistingDirectory (d, tr ("Search in a Folder"), QSettings().value ("missing/folder", QDir::homePath()).toString());
        if (dir.isEmpty())
            return;
        QSettings().setValue ("missing/folder", dir);
        QProgressDialog wait (tr ("Searching..."), tr ("Stop"), 0, 0, d);
        wait.setWindowModality (Qt::WindowModal);
        wait.setMinimumDuration (400);
        wait.setValue (0);
        const int n = searchMissing (*list, dir, [&wait] (int files)
        {
            wait.setLabelText (tr ("Searching... %1 files seen").arg (files));
            QCoreApplication::processEvents();
            return ! wait.wasCanceled();
        });
        wait.close();
        show();
        toast (tr ("%1 file(s) found").arg (n));
    });
    connect (locate, &QPushButton::clicked, d, [d, list, show, tree]
    {
        const int i = tree->indexOfTopLevelItem (tree->currentItem());
        if (i < 0 || i >= list->size())
            return;
        const QString name = QFileInfo ((*list)[i].path).fileName(), suffix = QFileInfo (name).suffix();
        const QString file = QFileDialog::getOpenFileName (d, tr ("Where is %1?").arg (name), QSettings().value ("missing/folder", QDir::homePath()).toString(),
                                                           suffix.isEmpty() ? QString() : tr ("Same type (*.%1);;All files (*)").arg (suffix));
        if (file.isEmpty())
            return;
        QSettings().setValue ("missing/folder", QFileInfo (file).absolutePath());
        locateMissing (*list, i, file);
        show();
    });
    connect (again, &QPushButton::clicked, d, [list, show]
    {
        for (auto& m : *list)
            if (m.found.isEmpty() && isFile (m.path))
                m.found = m.path;                    // le disque est revenu : le meme chemin
        show();
    });
    connect (skip, &QPushButton::clicked, d, &QDialog::reject);
    connect (use, &QPushButton::clicked, d, [this, d, list] { applyFound (*list); d->accept(); });
    d->open();                                       // l'appli continue derriere (pas de boucle bloquante)
}
