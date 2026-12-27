// Fuzzy DAW Pulses — D3 (27/12, choix 1a 2a 3a, qualite au choix) : convertir en WAV les longs fichiers compresses (MP3, AAC, FLAC, Ogg)
// pour qu'ils soient lus depuis le disque. Le WAV va dans le dossier « samples » du projet, et le projet l'utilise ; le fichier
// d'origine n'est ni change ni efface ; Cmd+Z revient au fichier d'origine. C'est le moteur qui convertit. Licence : GPLv3.
#include "main_window_local.h"

#include <QFormLayout>
#include <QListWidget>
#include <QProgressBar>
#include <QStorageInfo>

namespace
{
QString mb (double bytes)
{
    return bytes < 1e9 ? MainWindow::tr ("%1 MB").arg (std::ceil (bytes / 1e6), 0, 'f', 0) : MainWindow::tr ("%1 GB").arg (bytes / 1e9, 0, 'f', 1);
}
}

// Le meme projet, le meme son, un autre fichier. Blocs audio : partout ; pads : vers le WAV, seulement en modes Audio et Audio SP
// (les autres modes ne lisent que les 30 premieres secondes : rien a y gagner)
int MainWindow::swapFiles (const QList<QPair<QString, QString>>& files, bool audioPadsOnly)
{
    QHash<QString, QString> to;
    for (const auto& f : files)
        to.insert (f.first, f.second);
    int n = 0;
    for (int i = 0; i < kGroups * 16; ++i)
        if (const auto it = to.constFind (state.samples[(size_t) i]); it != to.constEnd() && (! audioPadsOnly || state.isAudio (i / 16, i % 16 + 1)))
        {
            state.samples[(size_t) i] = *it;
            ++n;
        }
    for (auto& track : state.multi)
        for (auto& clip : track.clips)
            if (const auto it = to.constFind (clip.file); it != to.constEnd())
            {
                clip.file = *it;
                clip.error.clear();
                ++n;
            }
    syncSamples();
    syncClips();
    multiChanged();
    refreshAll();
    return n;
}

QString MainWindow::freeWavName (const QString& folder, const QString& source, const QStringList& taken)
{
    const QString base = folder + "/" + QFileInfo (source).completeBaseName();
    QString name = base + ".wav";
    for (int k = 2; QFileInfo::exists (name) || taken.contains (name, Qt::CaseInsensitive); ++k)   // le Mac ne distingue pas les majuscules
        name = base + QString (" (%1).wav").arg (k);
    return name;
}

void MainWindow::openConvert (QWidget* parent)
{
    const auto disk = engine->diskState();
    if (disk.compressed.isEmpty() || transport->playing())
        return;
    if (project.file.isEmpty())                      // les WAV vont dans le dossier du projet
    {
        if (QMessageBox::question (parent, tr ("Convert to WAV"), tr ("The WAV files go into the project folder.\nSave the project first?"),
                                   QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Save) != QMessageBox::Save
            || ! saveProjectAs() || project.file.isEmpty())
            return;
    }
    const QString projectFile = project.file, folder = QFileInfo (project.file).absolutePath() + "/samples";

    auto* d = new QDialog (parent);
    d->setObjectName ("convertDialog");
    d->setAttribute (Qt::WA_DeleteOnClose);
    d->setWindowTitle (tr ("Convert to WAV"));
    auto* col = new QVBoxLayout (d);
    auto* intro = new QLabel (tr ("These long files are compressed, so they stay in memory. As WAV, they can be read from disk.\n"
                                  "The WAV files go into the project (samples folder) and the project uses them.\n"
                                  "Your original files are not changed or deleted. Undo goes back to them."));
    intro->setWordWrap (true);
    col->addWidget (intro);
    auto* list = new QListWidget;
    list->setObjectName ("convertList");
    col->addWidget (list, 1);
    auto* form = new QFormLayout;
    auto* quality = new QComboBox;
    quality->setObjectName ("convertQuality");
    quality->addItem (tr ("16-bit: smallest files"), 16);
    quality->addItem (tr ("24-bit: recommended"), 24);
    quality->addItem (tr ("32-bit float: exactly the same sound"), 32);
    quality->setCurrentIndex (std::max (0, quality->findData (QSettings().value ("audio/convertBits", 24).toInt())));
    quality->setToolTip (tr ("Size of one stereo minute at 44.1 kHz: about 11 MB in 16-bit, 16 MB in 24-bit, 21 MB in 32-bit.\n\n"
                             "A loud MP3 can go a little above 0 dB. 16 and 24-bit cut what is above; 32-bit float keeps it."));
    form->addRow (tr ("Quality"), quality);
    col->addLayout (form);
    auto* place = new QLabel;
    place->setObjectName ("convertPlace");
    place->setWordWrap (true);
    col->addWidget (place);
    auto* bar = new QProgressBar;
    bar->setObjectName ("convertBar");
    bar->setRange (0, 1000);
    bar->hide();
    col->addWidget (bar);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Cancel);
    auto* go = buttons->addButton (tr ("Convert"), QDialogButtonBox::AcceptRole);
    go->setObjectName ("convertGo");
    col->addWidget (buttons);

    struct Job { QString from, to; };
    struct Run
    {
        QList<Job> jobs;
        int at = -1, id = 0;
        QList<QPair<QString, QString>> done;
        QStringList failed, loud;
        QElapsedTimer heard;                         // derniere nouvelle du moteur
        bool over = false;
    };
    auto run = std::make_shared<Run>();
    for (const QString& file : disk.compressed)
    {
        const double samples = disk.packedSamples.value (file);
        auto* item = new QListWidgetItem (QFileInfo (file).fileName(), list);
        item->setToolTip (file);
        item->setData (Qt::UserRole, file);
        item->setData (Qt::UserRole + 1, samples);
        item->setFlags (Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState (Qt::Checked);
    }
    const auto refresh = [=]
    {
        const int bits = quality->currentData().toInt();
        double need = 0;
        int files = 0;
        for (int i = 0; i < list->count(); ++i)
        {
            auto* item = list->item (i);
            const double bytes = item->data (Qt::UserRole + 1).toDouble() * bits / 8;
            const QString text = QFileInfo (item->data (Qt::UserRole).toString()).fileName() + "   " + mb (bytes);
            if (item->text() != text)
                item->setText (text);
            if (item->checkState() == Qt::Checked)
            {
                need += bytes;
                ++files;
            }
        }
        const double left = (double) QStorageInfo (QFileInfo (projectFile).absolutePath()).bytesAvailable();
        const bool fits = left < 0 || need + 200e6 < left;   // on garde un peu de place libre
        place->setText (fits ? tr ("Needs %1 on the disk of the project (%2 free).").arg (mb (need), mb (left))
                             : tr ("Not enough room on the disk of the project: needs %1, %2 free.").arg (mb (need), mb (left)));
        go->setEnabled (files > 0 && fits && run->at < 0);
    };
    connect (list, &QListWidget::itemChanged, d, refresh);
    connect (quality, &QComboBox::activated, d, [quality, refresh]
    {
        QSettings().setValue ("audio/convertBits", quality->currentData().toInt());
        refresh();
    });
    refresh();

    // Annuler ou rater : rien ne change dans le projet, et les WAV deja faits par cette fenetre s'en vont
    const auto drop = [this, run]
    {
        if (run->over)
            return;
        run->over = true;
        if (run->at >= 0)
            engine->convert (0);
        for (const auto& f : run->done)
            QFile::remove (f.second);
    };
    connect (d, &QDialog::rejected, d, drop);
    connect (buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);

    auto next = std::make_shared<std::function<void()>>();
    const auto apply = [=, this]
    {
        if (run->over)
            return;
        if (project.file != projectFile)             // un autre projet a ete ouvert entre-temps (Maschine)
            return d->reject();
        run->over = true;
        engine->convert (0);
        if (! run->done.isEmpty())
        {
            UndoStep step;
            step.label = tr ("Convert to WAV");
            for (const auto& f : run->done)
                step.files.append ({ f.second, f.first });
            step.filesBack = true;
            {
                std::lock_guard<std::mutex> lk (undoLock);
                undoStack.push_back (std::move (step));
                if (undoStack.size() > 100)
                    undoStack.erase (undoStack.begin());
                redoStack.clear();
            }
            swapFiles (run->done, true);
        }
        QStringList text;
        if (! run->done.isEmpty())
            text << tr ("%n file(s) converted. Save the project to keep them.", "", (int) run->done.size());
        if (! run->loud.isEmpty())
            text << tr ("Louder than 0 dB, the peaks were cut: %1. To keep them, undo and convert again in 32-bit float.").arg (run->loud.join (", "));
        if (! run->failed.isEmpty())
            text << tr ("Not converted, still in memory: %1").arg (run->failed.join (", "));
        list->hide();
        intro->hide();
        quality->hide();
        form->labelForField (quality)->hide();
        place->setAlignment (Qt::AlignTop | Qt::AlignLeft);
        col->setStretchFactor (place, 1);
        bar->hide();
        place->setText (text.join ("\n\n"));
        go->hide();
        buttons->button (QDialogButtonBox::Cancel)->setText (tr ("Close"));
    };
    const auto finish = [=, this]                    // lancee entre-temps depuis la Maschine : jamais de changement pendant la lecture
    {
        if (! transport->playing() || run->done.isEmpty())
            return apply();
        bar->setValue (1000);
        place->setText (tr ("Converted. The project uses the WAV files at the next Stop."));
        connect (transport, &Transport::playingChanged, d, [apply] (bool on) { if (! on) apply(); });
    };
    *next = [=, this]
    {
        if (++run->at >= run->jobs.size())
            return finish();
        const Job& job = run->jobs[run->at];
        place->setText (tr ("Converting %1 (%2 of %3)").arg (QFileInfo (job.from).fileName()).arg (run->at + 1).arg (run->jobs.size()));
        run->id = ++convertId;
        run->heard.start();
        engine->convert (run->id, job.from, job.to, quality->currentData().toInt());
    };
    connect (go, &QPushButton::clicked, d, [=]
    {
        if (run->at >= 0)
            return;
        QDir().mkpath (folder);
        QStringList taken;
        for (int i = 0; i < list->count(); ++i)
            if (auto* item = list->item (i); item->checkState() == Qt::Checked)
            {
                const QString from = item->data (Qt::UserRole).toString(), to = freeWavName (folder, from, taken);
                taken << to;
                run->jobs.append ({ from, to });
            }
        list->setEnabled (false);
        quality->setEnabled (false);
        go->setEnabled (false);
        bar->show();
        (*next)();
    });
    connect (engine, &EngineLink::converting, d, [=] (int id, int stage, double progress, double peak, const QString& error)
    {
        if (run->over || run->at < 0 || id != run->id)   // une vieille nouvelle
            return;
        run->heard.start();
        bar->setValue ((int) (1000 * (run->at + progress) / std::max<qsizetype> (1, run->jobs.size())));
        if (stage == 1)
            return;
        const Job job = run->jobs[run->at];
        const QString name = QFileInfo (job.from).fileName();
        if (stage == 2 && QFileInfo::exists (job.to))
        {
            run->done.append ({ job.from, job.to });
            if (peak > 1.0 && quality->currentData().toInt() != 32)
                run->loud << QString ("%1 (+%2 dB)").arg (name).arg (20 * std::log10 (peak), 0, 'f', 1);
        }
        else
            run->failed << tr ("%1 (%2)").arg (name, error.isEmpty() ? tr ("no file written") : error);
        (*next)();
    });
    auto* watch = new QTimer (d);                    // le moteur ne repond plus : on arrete la
    connect (watch, &QTimer::timeout, d, [=, this]
    {
        if (run->over || run->at < 0 || run->at >= run->jobs.size() || run->heard.elapsed() < convertPatience)
            return;
        for (int i = run->at; i < run->jobs.size(); ++i)
            run->failed << tr ("%1 (no answer from the audio engine)").arg (QFileInfo (run->jobs[i].from).fileName());
        run->at = (int) run->jobs.size() - 1;
        (*next)();
    });
    watch->start (500);
    d->resize (560, 380);
    d->open();
}
