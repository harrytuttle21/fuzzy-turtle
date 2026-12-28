// Fuzzy DAW Pulses — ED3b (28/12, choix 1a) : amener les blocs audio au tempo du projet. Une liste d'abord : le tempo de chaque bloc se
// verifie et se corrige avant de lancer. Toujours a partir du fichier d'origine ; Normalize et Tune deja regles sont gardes. Rien ne
// change avant que tout soit pret ; un seul Cmd+Z. Jamais automatique. Licence : GPLv3.
#include "main_window_local.h"

#include <QElapsedTimer>
#include <QProgressBar>

namespace
{
struct Row
{
    int track = 0, index = 0;
    session::Clip clip;
    double tempo = 120;                              // celui du bloc tel qu'on l'entend (se corrige)
    QString problem;                                 // vide : on peut l'etirer
};

// Les reglages du bloc pour jouer au tempo voulu : ceux qu'il a deja, et la duree depuis l'original
session::SoundEdit stretched (const Row& r, double project)
{
    const bool was = r.clip.edited();
    session::SoundEdit e = was ? r.clip.edit : session::SoundEdit {};
    const double before = was ? e.factor() : 1.0;
    if (! was)
        e.original = r.clip.file;
    e.file.clear();
    e.bars = 0;
    e.bpm = before * r.tempo;                        // le tempo du son d'origine
    e.newBpm = project;
    const double ratio = e.factor() / before;
    e.from *= ratio;                                 // Normalize : le meme passage
    e.to *= ratio;
    return e;
}

QString problemOf (const Row& r, double project)
{
    if (! r.clip.error.isEmpty() || r.clip.length <= 0)
        return MainWindow::tr ("file not found");
    if (r.clip.edited() && ! QFileInfo (r.clip.edit.original).isFile())
        return MainWindow::tr ("original file not found");
    const double from = r.clip.edited() ? r.clip.edit.factor() : 1.0, raw = from * r.tempo / project;
    if (raw < 0.25 || raw > 4.0)
        return MainWindow::tr ("too far: 4 times at most");
    if (r.clip.length * r.tempo / project > 1200)
        return MainWindow::tr ("longer than 20 minutes");
    return {};
}
}

// La meme commande dans tous les menus de l'audio (Multi Audio et Songs) ; jamais pendant la lecture
void MainWindow::addStretchAll (QMenu& menu)
{
    auto* all = menu.addAction (transport->playing() ? tr ("Stretch Blocks to the Project Tempo... (press Stop first)")
                                                     : tr ("Stretch Blocks to the Project Tempo..."), this, [this] { openStretchAll(); });
    all->setEnabled (! transport->playing() && engine->running()
                     && std::any_of (state.multi.cbegin(), state.multi.cend(), [] (const session::MultiTrack& t) { return ! t.clips.isEmpty(); }));
}

void MainWindow::openStretchAll()
{
    if (openLoopDialog || transport->playing() || ! engine->running())
        return;
    const double project = transport->bpm();
    std::vector<Row> rows;
    for (int t = 0; t < state.multi.size(); ++t)
        for (int i = 0; i < state.multi.at (t).clips.size(); ++i)
        {
            const session::Clip& c = state.multi.at (t).clips.at (i);
            rows.push_back ({ t, i, c, c.bpm > 0 ? c.bpm : project, {} });
        }
    if (rows.empty())
        return;

    QDialog d (this);
    d.setObjectName ("stretchAll");
    d.setWindowTitle (tr ("Stretch Blocks to the Project Tempo"));
    auto* col = new QVBoxLayout (&d);
    auto* intro = new QLabel (tr ("The checked blocks go to %1 BPM. Their pitch does not change.\n"
                                  "First check the tempo of each block: a block takes the tempo of the project when you drop it, it may not be its own.\n"
                                  "Your original files are not changed.").arg (QString::number (project, 'g', 6)));
    intro->setWordWrap (true);
    col->addWidget (intro);
    auto* table = new QTableWidget ((int) rows.size(), 5);
    table->setObjectName ("stretchTable");
    table->setHorizontalHeaderLabels ({ tr ("Block"), tr ("Track"), tr ("Place"), tr ("Tempo now"), tr ("Length") });
    table->verticalHeader()->hide();
    table->setSelectionMode (QAbstractItemView::NoSelection);
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode (0, QHeaderView::Stretch);
    for (const int c : { 1, 2, 4 })
        table->horizontalHeader()->setSectionResizeMode (c, QHeaderView::ResizeToContents);
    table->setColumnWidth (3, 130);
    table->verticalHeader()->setDefaultSectionSize (36);
    col->addWidget (table, 1);
    auto* info = new QLabel;
    info->setObjectName ("stretchInfo");
    info->setWordWrap (true);
    col->addWidget (info);
    auto* bar = new QProgressBar;
    bar->setObjectName ("stretchBar");
    bar->setRange (0, 1000);
    bar->hide();
    col->addWidget (bar);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Cancel);
    auto* go = buttons->addButton (tr ("Stretch"), QDialogButtonBox::AcceptRole);
    go->setObjectName ("stretchGo");
    go->setAutoDefault (false);                      // Entree dans une case valide le tempo, ne lance rien
    buttons->button (QDialogButtonBox::Cancel)->setAutoDefault (false);
    col->addWidget (buttons);

    struct Job { session::SoundEdit edit; QString to; std::vector<int> rows; bool made = false; };
    struct Run { std::vector<Job> jobs; int at = -1, id = 0; QStringList failed; QElapsedTimer heard; bool on = false; } run;
    std::vector<QDoubleSpinBox*> boxes;

    const auto needs = [&] (const Row& r) { return std::abs (r.tempo - project) > 0.004; };
    const auto chosen = [&] (int k) { return table->item (k, 0)->checkState() == Qt::Checked && rows[(size_t) k].problem.isEmpty() && needs (rows[(size_t) k]); };
    const auto show = [&]
    {
        int count = 0;
        const QSignalBlocker quiet (table);
        for (int k = 0; k < (int) rows.size(); ++k)
        {
            Row& r = rows[(size_t) k];
            r.problem = problemOf (r, project);
            auto* name = table->item (k, 0);
            const bool can = r.problem.isEmpty() && needs (r);
            name->setFlags (can ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
            if (! can)
                name->setCheckState (Qt::Unchecked);
            table->item (k, 4)->setText (! r.problem.isEmpty() ? r.problem : needs (r) ? tr ("x %1").arg (r.tempo / project, 0, 'f', 2) : tr ("already there"));
            count += chosen (k) ? 1 : 0;
        }
        go->setEnabled (count > 0 && ! run.on);
        go->setText (count > 0 ? tr ("Stretch %n block(s)", "", count) : tr ("Stretch"));
        info->setStyleSheet ({});
        info->setText (count > 0 ? QString() : tr ("Nothing to do: no checked block with another tempo."));
    };
    {
        const QSignalBlocker quiet (table);
        for (int k = 0; k < (int) rows.size(); ++k)
        {
            Row& r = rows[(size_t) k];
            auto* name = new QTableWidgetItem (QFileInfo (r.clip.sourceFile()).fileName() + (r.clip.edited() ? tr (" (edited)") : QString()));
            name->setToolTip (r.clip.file);
            name->setCheckState (needs (r) ? Qt::Checked : Qt::Unchecked);
            table->setItem (k, 0, name);
            table->setItem (k, 1, new QTableWidgetItem (state.multi.at (r.track).name));
            table->setItem (k, 2, new QTableWidgetItem (songView->placeText (r.clip.start)));
            table->setItem (k, 3, new QTableWidgetItem);
            table->setItem (k, 4, new QTableWidgetItem);
            auto* box = new QDoubleSpinBox;
            box->setRange (20, 400);
            box->setDecimals (2);
            box->setKeyboardTracking (false);
            box->setValue (r.tempo);
            box->setToolTip (tr ("The tempo of this block as you hear it now. The other blocks of the same sound follow"));
            table->setCellWidget (k, 3, box);
            boxes.push_back (box);
            connect (box, &QDoubleSpinBox::valueChanged, &d, [&, k] (double v)
            {
                // Une boucle collee huit fois : corriger une fois suffit
                const QString file = rows[(size_t) k].clip.file;
                const double old = rows[(size_t) k].tempo;
                for (int j = 0; j < (int) rows.size(); ++j)
                    if (j == k || (rows[(size_t) j].clip.file == file && std::abs (rows[(size_t) j].tempo - old) < 0.005))
                    {
                        rows[(size_t) j].tempo = v;
                        const QSignalBlocker b (boxes[(size_t) j]), q (table);
                        boxes[(size_t) j]->setValue (v);
                        table->item (j, 0)->setCheckState (std::abs (v - project) > 0.004 ? Qt::Checked : Qt::Unchecked);
                    }
                show();
            });
        }
    }
    connect (table, &QTableWidget::itemChanged, &d, show);
    show();

    const auto stop = [&]                            // rien n'a change : la liste redevient libre
    {
        if (run.on)
            engine->renderSound (0);
        run.on = false;
        bar->hide();
        table->setEnabled (true);
        show();
    };
    const auto finish = [&]
    {
        engine->renderSound (0);
        run.on = false;
        // Dans le dossier du projet, puis d'un seul coup dans les blocs
        QStringList fresh;
        std::vector<ClipEdit> edits;
        static int batches = 0;
        ++batches;
        for (Job& job : run.jobs)
        {
            if (! job.made)
                continue;
            session::SoundEdit e = job.edit;
            bool wrote = false;
            e.file = e.neutral() ? e.original : keepRendered (job.to, e.original, &wrote);
            if (e.file.isEmpty())                    // disque plein : tout ou rien
            {
                for (const QString& f : fresh)
                    QFile::remove (f);
                stop();
                return;
            }
            if (wrote)
                fresh << e.file;
            for (const int k : job.rows)
                edits.push_back ({ rows[(size_t) k].track, rows[(size_t) k].index, rows[(size_t) k].clip.file, e, false, this->project.file, batches });
        }
        clipEdits.insert (clipEdits.end(), edits.begin(), edits.end());
        d.accept();
    };
    std::function<void()> next = [&]
    {
        for (++run.at; run.at < (int) run.jobs.size() && run.jobs[(size_t) run.at].edit.neutral(); ++run.at)
            run.jobs[(size_t) run.at].made = true;   // revenu au tempo de l'original : le fichier d'origine
        if (run.at >= (int) run.jobs.size())
            return finish();
        static int ids = 1000000;                    // jamais les numeros de la fenetre Edit Sound
        run.id = ++ids;
        run.heard.start();
        const Job& job = run.jobs[(size_t) run.at];
        info->setText (tr ("%1 (%2 of %3)").arg (QFileInfo (job.edit.original).fileName()).arg (run.at + 1).arg (run.jobs.size()));
        engine->renderSound (run.id, job.edit, job.to);
    };
    const auto lost = [&] (const QString& why)
    {
        run.failed << tr ("%1 (%2)").arg (QFileInfo (run.jobs[(size_t) run.at].edit.original).fileName(), why);
    };
    connect (engine, &EngineLink::soundRendered, &d, [&] (int id, int stage, double progress, double, const QString& error)
    {
        if (! run.on || id != run.id)                // une vieille nouvelle, ou la fin redite
            return;
        run.heard.start();
        bar->setValue ((int) (1000 * (run.at + progress) / (double) run.jobs.size()));
        if (stage == 1)
            return;
        Job& job = run.jobs[(size_t) run.at];
        job.made = stage == 2 && QFileInfo::exists (job.to);
        if (! job.made)
            lost (error.isEmpty() ? tr ("no file written") : error);
        next();
    });
    QTimer watch;
    connect (&watch, &QTimer::timeout, &d, [&]
    {
        if (! run.on || run.heard.elapsed() < convertPatience)
            return;
        stop();
        info->setStyleSheet ("color: #ff9040;");
        info->setText (tr ("Not done: no answer from the audio engine"));
    });
    watch.start (300);
    connect (go, &QPushButton::clicked, &d, [&]
    {
        if (run.on)
            return;
        if (transport->bpm() != project)             // change depuis la Maschine
        {
            info->setStyleSheet ("color: #ff9040;");
            info->setText (tr ("The tempo of the project has changed: close this window and open it again"));
            return;
        }
        if (! soundEditPlace (&d))
            return;
        soundEditTrials = std::make_unique<QTemporaryDir>();
        if (! soundEditTrials->isValid())
        {
            info->setText (tr ("Not done: cannot write in the temporary folder"));
            return;
        }
        run.jobs.clear();
        run.failed.clear();
        run.at = -1;
        for (int k = 0; k < (int) rows.size(); ++k)
        {
            if (! chosen (k))
                continue;
            const session::SoundEdit e = stretched (rows[(size_t) k], project);
            const auto same = std::find_if (run.jobs.begin(), run.jobs.end(), [&e] (const Job& j) { return j.edit.original == e.original && j.edit.sameSound (e); });
            if (same != run.jobs.end())              // le meme son, les memes reglages : calcule une fois
                same->rows.push_back (k);
            else
                run.jobs.push_back ({ e, soundEditTrials->filePath (QString ("stretch-%1.wav").arg (run.jobs.size() + 1)), { k }, false });
        }
        if (run.jobs.empty())
            return;
        run.on = true;
        table->setEnabled (false);
        go->setEnabled (false);
        bar->setValue (0);
        bar->show();
        next();
    });
    connect (buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.resize (820, std::min (640, 260 + 36 * (int) rows.size()));
    openLoopDialog = &d;                             // une seule fenetre de ce genre a la fois
    const bool ok = d.exec() == QDialog::Accepted;
    openLoopDialog = nullptr;
    if (run.on)                                      // Cancel pendant le calcul
        engine->renderSound (0);
    soundEditTrials.reset();
    if (! ok)
        return;
    if (transport->playing())                        // lancee entre-temps depuis la Maschine
        statusBar()->showMessage (tr ("The blocks change at the next Stop"), 5000);
    else
        applyClipEdits();
    if (! run.failed.isEmpty())
        QMessageBox::warning (this, tr ("Stretch Blocks to the Project Tempo"), tr ("Not stretched, these blocks did not change:") + "\n" + run.failed.join ("\n"));
}
