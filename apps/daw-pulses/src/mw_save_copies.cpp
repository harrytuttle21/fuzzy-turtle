// Fuzzy DAW Pulses — SWS1 (27/12, choix 1a 2a 3a) : « Save With Samples » copie aussi les fichiers des pistes audio dans le dossier
// du projet ; « Save As » demande s'il faut emporter ceux qui sont dans l'ancien dossier. La copie se fait dans une tache, avec
// avancement et Cancel. Les fichiers d'origine ne sont ni deplaces ni changes. Licence : GPLv3.
#include "main_window_local.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QProgressDialog>
#include <QStorageInfo>
#include <QThread>

#include <atomic>

namespace
{
QString sizeText (double bytes)
{
    return bytes < 1e9 ? MainWindow::tr ("%1 MB").arg (std::ceil (bytes / 1e6), 0, 'f', 0) : MainWindow::tr ("%1 GB").arg (bytes / 1e9, 0, 'f', 1);
}

QString shortList (QStringList names)                // 12 noms au plus : la fenetre reste a l'ecran
{
    const int more = (int) names.size() - 12;
    if (more > 0)
        names = names.mid (0, 12) << MainWindow::tr ("and %1 more").arg (more);
    return names.join ("\n");
}

// Ecrit a cote (« .part »), renomme a la fin : jamais de copie incomplete. "" = ok
QString copyFile (const QString& from, const QString& to, std::atomic<qint64>& done, const std::atomic<bool>& stop)
{
    QFile in (from), out (to + ".part");
    if (! in.open (QIODevice::ReadOnly))
        return MainWindow::tr ("cannot be read");
    if (! out.open (QIODevice::WriteOnly))
        return MainWindow::tr ("cannot write in the folder");
    QByteArray block (4 << 20, Qt::Uninitialized);
    QString error;
    while (error.isEmpty() && ! in.atEnd())
    {
        const qint64 n = in.read (block.data(), block.size());
        if (stop)
            error = "stopped";
        else if (n < 0)
            error = MainWindow::tr ("cannot be read to the end");
        else if (out.write (block.constData(), n) != n)
            error = MainWindow::tr ("cannot be written: is the disk full?");
        done += std::max<qint64> (0, n);
    }
    const auto when = in.fileTime (QFileDevice::FileModificationTime);
    if (error.isEmpty() && ! out.flush())
        error = MainWindow::tr ("cannot be written: is the disk full?");
    if (error.isEmpty())
        out.setFileTime (when, QFileDevice::FileModificationTime);
    out.close();
    if (error.isEmpty() && ! out.rename (to))
        error = MainWindow::tr ("cannot write in the folder");
    if (! error.isEmpty())
        out.remove();
    return error;
}
}

// Les fichiers son du projet (pads et blocs audio) qui ne sont pas dans `folder`. onlyIn : seulement ceux de ce dossier-la
MainWindow::SampleCopies MainWindow::copiesFor (const QString& folder, const QString& onlyIn) const
{
    SampleCopies out;
    const QString inside = QDir::cleanPath (folder) + "/", source = onlyIn.isEmpty() ? QString() : QDir::cleanPath (onlyIn) + "/";
    QStringList seen, taken;
    const auto add = [&] (const QString& path)
    {
        const QString file = QDir::cleanPath (path);
        if (path.isEmpty() || seen.contains (path) || file.startsWith (inside) || (! source.isEmpty() && ! file.startsWith (source)))
            return;
        seen << path;
        const QFileInfo src (path);
        if (! src.isFile())
        {
            out.missing << src.fileName();
            return;
        }
        // Meme nom deja la : le meme contenu (enregistre deux fois) sert encore ; un autre : un numero
        QString to = folder + "/samples/" + src.fileName();
        const QString mark = QFileInfo::exists (to) ? fileMark (path) : QString();
        bool ready = false;
        for (int k = 2; ! ready && (QFileInfo::exists (to) || taken.contains (to, Qt::CaseInsensitive)); ++k)
        {
            ready = ! mark.isEmpty() && ! taken.contains (to, Qt::CaseInsensitive) && fileMark (to) == mark;
            if (! ready)
                to = folder + "/samples/" + src.completeBaseName() + QString (" (%1).").arg (k) + src.suffix();
        }
        taken << to;
        out.files.append ({ path, to, ready ? 0 : src.size(), ready });
        out.bytes += ready ? 0 : src.size();
    };
    for (const QString& sample : state.samples)
        if (session::isInstrumentPath (sample))
        {
            const QString name = QFileInfo (session::instrumentFile (sample)).fileName();
            if (! out.instruments.contains (name))
                out.instruments << name;
        }
        else if (! plugins::isPluginSound (sample))
            add (sample);
    for (size_t i = 0; i < state.samples.size(); ++i)   // ED1 : l'original aussi, pour pouvoir refaire le son sur l'autre ordinateur
        if (state.edited (i) && QFileInfo (state.soundEdit[i].original).isFile())
            add (state.soundEdit[i].original);
    for (const auto& track : state.multi)
        for (const auto& clip : track.clips)
            add (clip.file);
    for (const auto& track : state.multi)            // ED3 : et l'original d'un bloc modifie
        for (const auto& clip : track.clips)
            if (clip.edited() && QFileInfo (clip.edit.original).isFile())
                add (clip.edit.original);
    return out;
}

// Faux : annule, rien ne reste. failed : ceux qui n'ont pas pu etre copies (le projet garde l'original)
bool MainWindow::runCopies (SampleCopies& copies, QStringList& failed)
{
    if (copies.files.isEmpty())
        return true;
    QDir().mkpath (QFileInfo (copies.files.first().to).absolutePath());
    std::atomic<qint64> done { 0 };
    std::atomic<bool> stop { false };
    std::atomic<int> at { 0 };
    QList<QString> errors (copies.files.size());
    std::unique_ptr<QThread> task (QThread::create ([&]
    {
        for (int i = 0; i < copies.files.size() && ! stop; ++i)
        {
            at = i;
            if (! copies.files[i].ready)
                errors[i] = copyFile (copies.files[i].from, copies.files[i].to, done, stop);
        }
    }));
    QProgressDialog bar (tr ("Copying the files into the project..."), tr ("Cancel"), 0, 1000, this);
    bar.setObjectName ("copyBar");
    bar.setWindowTitle (tr ("Save Project"));
    bar.setWindowModality (Qt::WindowModal);
    bar.setMinimumDuration (400);
    bar.setAutoClose (false);
    bar.setAutoReset (false);
    QEventLoop loop;
    connect (task.get(), &QThread::finished, &loop, &QEventLoop::quit);
    connect (&bar, &QProgressDialog::canceled, &loop, [&stop] { stop = true; });
    QTimer tick;
    connect (&tick, &QTimer::timeout, &loop, [&]
    {
        const int i = at;
        bar.setLabelText (tr ("%1 (%2 of %3)").arg (QFileInfo (copies.files[i].from).fileName()).arg (i + 1).arg (copies.files.size()));
        bar.setValue ((int) (1000.0 * (double) done / (double) std::max<qint64> (1, copies.bytes)));
    });
    tick.start (60);
    task->start();
    loop.exec();
    task->wait();
    if (stop)
    {
        dropCopies (copies, errors);
        return false;
    }
    for (int i = (int) copies.files.size() - 1; i >= 0; --i)
        if (! errors[i].isEmpty())
        {
            failed.prepend (tr ("%1 (%2)").arg (QFileInfo (copies.files[i].from).fileName(), errors[i]));
            copies.files.removeAt (i);
        }
    return true;
}

// Retire les copies faites a l'instant (jamais un fichier qui etait deja la)
void MainWindow::dropCopies (const SampleCopies& copies, const QStringList& errors)
{
    for (int i = 0; i < copies.files.size(); ++i)
        if (! copies.files[i].ready && errors.value (i).isEmpty())
            QFile::remove (copies.files[i].to);
}

// Le projet utilise les copies (back : revient aux originaux). Pendant la lecture, le moteur garde le fichier qu'il lit, au contenu
// identique, et prend la copie au Stop : pas de trou dans le son
void MainWindow::useCopies (const SampleCopies& copies, bool back)
{
    QHash<QString, QString> to;
    for (const auto& c : copies.files)
        to.insert (back ? c.to : c.from, back ? c.from : c.to);
    if (to.isEmpty())
        return;
    const auto change = [&to] (QString& path) { if (const auto it = to.constFind (path); it != to.constEnd()) path = *it; };
    for (QString& sample : state.samples)
        if (! session::isInstrumentPath (sample) && ! plugins::isPluginSound (sample))
            change (sample);
    for (auto& e : state.soundEdit)                  // ED1
    {
        change (e.original);
        change (e.file);
    }
    const bool playing = transport->playing();
    for (auto& track : state.multi)
        for (auto& clip : track.clips)
        {
            change (clip.edit.original);             // ED3
            change (clip.edit.file);
            if (to.contains (clip.file))
            {
                change (clip.file);
                if (playing && clip.slot >= 0 && ! sentClips[(size_t) clip.slot].isEmpty())
                {
                    sentClips[(size_t) clip.slot] = clip.file;
                    clipsToReload.insert (clip.slot);
                }
            }
        }
    {
        std::lock_guard<std::mutex> lk (undoLock);   // Cmd+Z suit aussi (Convert to WAV, pistes retirees)
        for (auto* stack : { &undoStack, &redoStack })
            for (auto& step : *stack)
            {
                for (auto& f : step.files)
                {
                    change (f.from);
                    change (f.to);
                }
                for (auto& track : step.multi)
                    for (auto& clip : track.clips)
                    {
                        change (clip.file);
                        change (clip.edit.original);
                        change (clip.edit.file);
                    }
            }
    }
    syncSamples();
    syncClips();
    multiChanged();
    refreshAll();
}

void MainWindow::reloadCopies()                      // au Stop
{
    if (std::exchange (padsToReload, false))         // NOM1a : dossier renomme dans le Finder
    {
        const QString folder = QFileInfo (project.file).absolutePath();
        for (size_t i = 0; i < state.samples.size(); ++i)
            if (! plugins::isPluginSound (state.samples[i]) && Project::movedPath (state.samples[i], folder, "/") != state.samples[i])
                sentSamples[i] = "?";
        syncSamples();
    }
    for (const int slot : std::exchange (clipsToReload, {}))
        sentClips[(size_t) slot].clear();
    syncClips();
}

// Avant d'enregistrer dans `folder` : demande, copie, et le projet utilise les copies. Faux : on n'enregistre pas
bool MainWindow::copyIntoProject (const QString& folder, bool withSamples, SampleCopies& copies, QStringList& failed)
{
    const QString opened = project.file;
    const QString old = project.file.isEmpty() ? QString() : QFileInfo (project.file).absolutePath();
    if (! withSamples && (old.isEmpty() || QDir::cleanPath (old) == QDir::cleanPath (folder)))
        return true;
    copies = copiesFor (folder, withSamples ? QString() : old);
    if (withSamples)
        failed = copies.missing;
    int count = 0;
    for (const auto& c : copies.files)
        count += c.ready ? 0 : 1;
    if (count > 0)
    {
        const double left = (double) QStorageInfo (QFileInfo (folder).absolutePath()).bytesAvailable();
        const bool fits = left < 0 || (double) copies.bytes + 200e6 < left;   // on garde un peu de place libre
        const QString title = withSamples ? tr ("Save Project With Samples") : tr ("Save Project As");
        if (withSamples && ! fits)
        {
            QMessageBox::warning (this, title, tr ("Not enough room: the %1 file(s) need %2, %3 free. Nothing was saved.").arg (count).arg (sizeText ((double) copies.bytes), sizeText (left)));
            return false;
        }
        QMessageBox box (QMessageBox::Question, title, {}, QMessageBox::NoButton, this);
        auto* cancel = box.addButton (QMessageBox::Cancel);
        auto* copy = box.addButton (withSamples ? tr ("Copy and Save") : tr ("Copy them"), QMessageBox::AcceptRole);
        QPushButton* leave = nullptr;
        if (withSamples)
            box.setText (tr ("%1 file(s) will be copied into the project: %2 (%3 free).\nYour original files are not moved or changed.")
                             .arg (count).arg (sizeText ((double) copies.bytes), sizeText (left)));
        else
        {
            leave = box.addButton (tr ("Leave them there"), QMessageBox::DestructiveRole);
            copy->setEnabled (fits);
            box.setText (tr ("%1 sound file(s) are inside the folder of the old project (%2).\nCopy them into the new one? %3 needed, %4 free.\n\n"
                             "If you leave them there, the new project needs the old folder: do not delete it.")
                             .arg (count).arg (QFileInfo (old).fileName(), sizeText ((double) copies.bytes), sizeText (left)));
        }
        box.setDefaultButton (copy->isEnabled() ? copy : leave);
        box.exec();
        if (box.clickedButton() == leave && leave != nullptr)
        {
            copies = {};
            return true;
        }
        if (box.clickedButton() == cancel || box.clickedButton() != copy)
            return false;
    }
    if (! runCopies (copies, failed))
    {
        statusBar()->showMessage (tr ("Cancelled: nothing was saved"), 4000);
        return false;
    }
    if (project.file != opened)                      // un autre projet a ete ouvert pendant la copie (Maschine) : on n'y touche pas
    {
        dropCopies (copies);
        return false;
    }
    useCopies (copies, false);
    return true;
}

// Apres « Save With Samples » : ce que l'autre ordinateur devra avoir en plus
void MainWindow::tellCopies (const SampleCopies& copies, const QStringList& failed)
{
    int count = 0;
    for (const auto& c : copies.files)
        count += c.ready ? 0 : 1;
    const QString said = tr ("%1 file(s) copied into %2").arg (count).arg (project.name + ".fuzzy/samples");
    QStringList names;
    for (const auto& use : projectPlugins())
        if (! use.info.builtIn())                    // FX1 : rien a installer
            names << use.info.name;
    names.removeDuplicates();
    QStringList text;
    if (! failed.isEmpty())
        text << tr ("Not copied:") + "\n" + shortList (failed);
    if (! copies.instruments.isEmpty())
        text << tr ("Instruments, not copied (install them on the other computer):") + "\n" + shortList (copies.instruments);
    if (! names.isEmpty())
        text << tr ("Plugins (their settings are in the project, the plugins must be installed):") + "\n" + shortList (names);
    statusBar()->showMessage (said, 4000);
    if (! text.isEmpty())
        QMessageBox (failed.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, tr ("Save Project With Samples"),
                     tr ("Project saved. %1.").arg (said) + "\n\n" + text.join ("\n\n"), QMessageBox::Ok, this).exec();
}
