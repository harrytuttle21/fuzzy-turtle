// Fuzzy John DAW Pulses — File > Export Audio (V6j). Licence : GPLv3.
//
// Export en temps reel : l'appli joue le morceau (ou la zone de boucle de la Song ; EX1 : ou les pistes audio seules) du debut a la
// fin, et le moteur ecrit en meme temps sa sortie dans des fichiers WAV : le mix (sans le
// metronome) et, si demande, chaque groupe et chaque piste du Multi. Ce qu'on entend est ce qui
// est ecrit : plugins, effets, Mute / Solo compris. Un morceau de 3 minutes prend 3 minutes.
//
// Deroulement : demande au moteur (/export/start) -> il repond /export/ready -> Play ; le
// transport s'arrete tout seul a la fin (setStopAtSongRow) -> on laisse sonner la queue (reverbs)
// -> /export/stop -> le moteur ferme les fichiers, efface ceux qui sont restes muets, et repond
// /export/done. STOP, Cancel ou une erreur : /export/cancel, les fichiers sont effaces.
#include "main_window.h"
#include "engine_link.h"
#include "maschine_link.h"
#include "song_view.h"
#include "transport.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

namespace
{
// Un nom de fichier sans les caracteres que le Finder ou Windows refusent
QString fileSafe (QString s)
{
    for (const QChar c : QStringLiteral ("/\\:*?\"<>|"))
        s.replace (c, '-');
    return s.simplified();
}

QString clock (double seconds)
{
    const int s = (int) std::lround (std::max (0.0, seconds));
    return QString ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QChar ('0'));
}
}

double MainWindow::exportProgress() const
{
    if (exportRun.phase <= 1)
        return 0;
    if (exportRun.phase >= 4)
        return 1;
    const double total = exportRun.songSeconds + exportRun.tailMs / 1000.0;
    const double done = std::chrono::duration<double> (std::chrono::steady_clock::now() - exportRun.started).count();
    return std::clamp (done / std::max (0.1, total), 0.0, 1.0);
}

// EX1 : les pistes qu'on entend (Mute, Solo, volume AUDIO), jusqu'a la fin de leur dernier bloc
double MainWindow::audioEnd() const
{
    double end = 0;
    for (int t = 0; t < std::min ((int) state.multi.size(), 16); ++t)
        if (songView->audioHeard (t))
            for (const session::Clip& c : state.multi[t].clips)
                if (c.error.isEmpty())
                    end = std::max (end, c.start + c.shown());
    return end;
}

void MainWindow::exportAudio()
{
    if (exportRun.phase > 0)
        return;
    if (! engine->running())
    {
        QMessageBox::warning (this, tr ("Export Audio"), tr ("The audio engine is not running."));
        return;
    }
    const std::vector<seq::SongEntry> song = sequencer.song();
    const double audio = audioEnd();                 // EX1
    if (song.empty() && audio <= 0)
    {
        QMessageBox::information (this, tr ("Export Audio"),
                                  tr ("Nothing to export: the Song is empty, and no audio track plays. Add scenes in Songs, or an audio file in Multi Audio."));
        return;
    }
    int la = -1, lb = -1;
    sequencer.songLoopRange (la, lb);
    const bool hasLoop = la >= 0 && lb >= la && lb < (int) song.size();
    int totalRows = 0;
    for (const seq::SongEntry& e : song)
        totalRows += std::max (1, sequencer.entryRows (e));
    int loopRows = 0;
    for (int i = std::max (0, la); hasLoop && i <= lb; ++i)
        loopRows += std::max (1, sequencer.entryRows (song[(size_t) i]));

    QSettings set;
    QDialog d (this);
    d.setWindowTitle (tr ("Export Audio"));
    auto* form = new QFormLayout;
    auto* whole = new QRadioButton (tr ("Song: start to end (%1)").arg (clock (totalRows * transport->rowSeconds())));
    auto* loop = new QRadioButton (hasLoop ? tr ("Song loop: blocks %1 to %2 (%3)").arg (la + 1).arg (lb + 1).arg (clock (loopRows * transport->rowSeconds()))
                                           : tr ("Song loop (no loop zone set in the Song view)"));
    loop->setEnabled (hasLoop);
    auto* alone = new QRadioButton (audio > 0 ? tr ("Multi Audio only: the audio tracks, no pattern (%1)").arg (clock (audio))   // EX1
                                              : tr ("Multi Audio only (no audio track plays)"));
    alone->setObjectName ("exportAlone");
    alone->setToolTip (tr ("From the start of the project to the end of the last audio block, with the volumes, the effects and the buses of the tracks"));
    alone->setEnabled (audio > 0);
    if (song.empty())
        whole->setText (tr ("Song (empty)"));
    whole->setEnabled (! song.empty());
    (song.empty() ? alone : whole)->setChecked (true);
    auto* what = new QVBoxLayout;
    what->addWidget (whole);
    what->addWidget (loop);
    what->addWidget (alone);
    // EX1 (2a) : l'export de la Song s'arrete avec elle : le dire si l'audio va plus loin
    auto* cut = new QLabel (tr ("The audio goes on %1 after the end of the Song: it will be cut. To keep it, add an empty scene at the end of the Song.")
                                .arg (clock (std::max (1.0, audio - totalRows * transport->rowSeconds()))));
    cut->setObjectName ("exportCut");
    cut->setWordWrap (true);
    cut->setStyleSheet ("color:#fc8c28");
    what->addWidget (cut);
    form->addRow (tr ("What"), what);
    auto* groups = new QCheckBox (tr ("Also export each group (one file per group that plays)"));
    auto* tracks = new QCheckBox (tr ("Also export each Multi Audio track (one file per track that plays)"));
    groups->setChecked (set.value ("exportGroups", false).toBool());
    tracks->setChecked (set.value ("exportTracks", false).toBool());
    tracks->setEnabled (! state.multi.isEmpty());
    auto* stems = new QVBoxLayout;
    stems->addWidget (groups);
    stems->addWidget (tracks);
    auto* buses = new QCheckBox (tr ("Also export each effect bus (one file per bus that plays)"));   // BUS2 (choix 2a)
    buses->setObjectName ("exportBuses");
    buses->setToolTip (tr ("The effect alone: with the files of the groups, of the audio tracks and of the buses, you have the whole mix\n(except the effects of the master)."));
    buses->setChecked (set.value ("exportBuses", false).toBool());
    stems->addWidget (buses);
    const auto choose = [=, this]                    // EX1 : ce qui va avec chaque choix
    {
        cut->setVisible (whole->isChecked() && audio > totalRows * transport->rowSeconds() + 0.05);
        groups->setEnabled (! alone->isChecked());   // aucun pattern : pas de fichier par groupe
    };
    connect (whole, &QRadioButton::toggled, &d, choose);
    connect (alone, &QRadioButton::toggled, &d, choose);
    choose();
    form->addRow (tr ("Stems"), stems);
    auto* tail = new QSpinBox;
    tail->setRange (0, 10);
    tail->setSuffix (tr (" s"));
    tail->setValue (set.value ("exportTail", 2).toInt());
    tail->setToolTip (tr ("Extra time after the end, so reverbs and delays can ring out"));
    form->addRow (tr ("Tail"), tail);
    auto* format = new QComboBox;
    format->addItem (tr ("WAV 16-bit"), 16);
    format->addItem (tr ("WAV 24-bit"), 24);
    format->addItem (tr ("WAV 32-bit float"), 32);
    format->setCurrentIndex (std::max (0, format->findData (set.value ("exportBits", 24).toInt())));
    const double rate = engine->state().rate > 0 ? engine->state().rate : 0;
    form->addRow (tr ("Format"), format);
    auto* info = new QLabel (tr ("Real-time export: the music plays while it is written (%1). "
                                 "The metronome is left out. Mute and Solo are respected. "
                                 "Files go to %2.")
                                 .arg (rate > 0 ? QString ("%1 Hz").arg (rate, 0, 'f', 0) : tr ("sound card rate"),
                                       QSettings().value ("general/exportsDir").toString().isEmpty()
                                           ? tr ("the project's Exports folder")
                                           : QSettings().value ("general/exportsDir").toString()));   // lot 2b
    info->setWordWrap (true);
    info->setObjectName ("hint");
    auto* box = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button (QDialogButtonBox::Ok)->setText (tr ("Export"));
    connect (box, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect (box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    auto* col = new QVBoxLayout (&d);
    col->addLayout (form);
    col->addWidget (info);
    col->addWidget (box);
    d.setMinimumWidth (480);
    if (d.exec() != QDialog::Accepted)
        return;
    set.setValue ("exportGroups", groups->isChecked());
    set.setValue ("exportTracks", tracks->isChecked());
    set.setValue ("exportBuses", buses->isChecked());
    set.setValue ("exportTail", tail->value());
    set.setValue ("exportBits", format->currentData().toInt());
    startExport (loop->isChecked(), groups->isChecked(), tracks->isChecked() && tracks->isEnabled(),
                 tail->value() * 1000, format->currentData().toInt(), buses->isChecked(), alone->isChecked());
}

void MainWindow::startExport (bool loopOnly, bool groups, bool tracks, int tailMs, int bits, bool buses, bool audioOnly)
{
    const std::vector<seq::SongEntry> song = sequencer.song();
    const double audio = audioOnly ? audioEnd() : 0;   // EX1
    if ((audioOnly ? audio <= 0 : song.empty()) || exportRun.phase > 0)
        return;
    if (audioOnly)
        loopOnly = groups = false;
    // Debut et fin, en lignes du morceau
    int la = -1, lb = -1;
    sequencer.songLoopRange (la, lb);
    if (la < 0 || lb < la || lb >= (int) song.size())
        loopOnly = false;
    const int first = loopOnly ? la : 0, last = audioOnly ? -1 : loopOnly ? lb : (int) song.size() - 1;
    int startRow = 0, endRow = 0;
    for (int i = 0; i <= last; ++i)
    {
        const int rows = std::max (1, sequencer.entryRows (song[(size_t) i]));
        if (i < first)
            startRow += rows;
        endRow += rows;
    }

    // Dossier : <projet>.fuzzy/Exports/<nom> <date> ; lot 2b (08/12) : ou <Exports Folder>/<nom> <date>
    // si « Exports Folder » est regle (Preferences > General)
    const QString exportsDir = QSettings().value ("general/exportsDir").toString();
    const QString base = ! exportsDir.isEmpty() ? exportsDir
                       : project.file.isEmpty() ? QDir (projectsDir()).filePath ("Exports")
                                                : QDir (QFileInfo (project.file).absolutePath()).filePath ("Exports");
    const QString stamp = QDateTime::currentDateTime().toString ("yyyy-MM-dd HH'h'mm'm'ss");
    const QString folder = QDir (base).filePath (fileSafe (QString ("%1 %2%3").arg (project.name, stamp,
                                                                                     audioOnly ? QString (" audio") : loopOnly ? QString (" loop") : QString())));
    QStringList paths;
    for (int k = 0; k < 33 + session::State::kBuses; ++k)   // mix, 16 groupes, 16 pistes, 4 bus (BUS2)
        paths << QString();
    paths[0] = QDir (folder).filePath (fileSafe (project.name + (audioOnly ? " - Audio.wav" : " - Mix.wav")));
    if (groups)
        for (int g = 0; g < session::kGroups; ++g)
        {
            const QString label = state.groupLabel[(size_t) g].trimmed();
            paths[1 + g] = QDir (folder).filePath (fileSafe (QString ("Group %1%2.wav").arg (session::groupName (g),
                                                              label.isEmpty() ? QString() : " - " + label)));
        }
    if (tracks)
        for (int t = 0; t < std::min ((int) state.multi.size(), 16); ++t)
            paths[17 + t] = QDir (folder).filePath (fileSafe (QString ("Multi %1 - %2.wav").arg (t + 1).arg (state.multi[t].name)));

    if (buses)
        for (int b = 0; b < session::State::kBuses; ++b)
        {
            const QString& name = state.busName[(size_t) b];
            paths[33 + b] = QDir (folder).filePath (fileSafe (QString ("Bus %1%2.wav").arg (b + 1).arg (name.isEmpty() ? QString() : " - " + name)));
        }

    // On garde ce qui doit revenir apres l'export
    exportLate = engine->diskState().lateMs;         // D1
    exportRun = ExportRun {};
    exportRun.phase = 1;
    exportRun.folder = folder;
    exportRun.tailMs = tailMs;
    exportRun.bits = bits;
    exportRun.startRow = startRow;
    exportRun.songSeconds = audioOnly ? audio : (endRow - startRow) * transport->rowSeconds();
    exportRun.metro = transport->metronome();
    exportRun.songMode = sequencer.songMode();
    exportRun.songLoop = sequencer.songLoop();
    exportRun.follow = transport->multiFollowsSong();

    cancelCountIn();
    transport->stop();
    transport->setMetronome (false);                 // (le moteur l'ecarte aussi du fichier)
    transport->setMultiFollowsSong (! audioOnly);    // le Multi part avec la Song, quoi qu'il arrive (EX1 : ou tout seul)
    sequencer.setSongLoop (false);
    if (sequencer.songMode() == audioOnly)
        setSongMode (! audioOnly);
    if (! audioOnly)
        sequencer.songSeekRow (startRow);
    transport->setMultiSeconds (startRow * transport->rowSeconds());
    transport->setStopAtSongRow (audioOnly ? -1 : endRow);
    transport->setAudioOnlyUntil (audioOnly ? audio + 0.1 : -1);   // une petite marge : la fin du dernier bloc n'est jamais coupee

    exportRun.dialog = new QProgressDialog (tr ("Waiting for the audio engine..."), tr ("Cancel"), 0, 1000, this);
    exportRun.dialog->setWindowTitle (tr ("Export Audio"));
    exportRun.dialog->setWindowModality (Qt::WindowModal);
    exportRun.dialog->setMinimumDuration (0);
    exportRun.dialog->setAutoClose (false);
    exportRun.dialog->setAutoReset (false);
    exportRun.dialog->setValue (0);
    connect (exportRun.dialog, &QProgressDialog::canceled, this, [this] { cancelExport(); });
    exportRun.ticker = new QTimer (this);
    exportRun.ticker->setInterval (200);
    connect (exportRun.ticker, &QTimer::timeout, this, [this]
    {
        if (exportRun.phase == 0 || exportRun.dialog == nullptr)
            return;
        const double total = exportRun.songSeconds + exportRun.tailMs / 1000.0;
        if (exportRun.phase >= 2)
        {
            // V6m : le texte d'abord, la valeur ensuite : setValue d'une fenetre modale traite les
            // evenements en attente, et la fin de l'export peut fermer la fenetre a ce moment-la
            QPointer<QProgressDialog> d = exportRun.dialog;
            d->setLabelText (exportRun.phase == 3 ? tr ("Letting the tail ring out... %1 / %2").arg (clock (exportProgress() * total), clock (total))
                                                  : tr ("Exporting in real time... %1 / %2").arg (clock (exportProgress() * total), clock (total)));
            d->setValue ((int) (exportProgress() * 1000));
            if (! d || exportRun.phase == 0)
                return;
        }
        if (maschine)
            maschine->updateScreens();
    });
    exportRun.ticker->start();
    statusBar()->showMessage (tr ("Export: starting..."));
    engine->exportStart (bits, paths);
    // Le moteur ne repond pas : on abandonne proprement
    QTimer::singleShot (4000, this, [this]
    {
        if (exportRun.phase == 1 && ! exportRun.cancelled)
        {
            engine->exportCancel();
            finishExport (false, 0, 0, 0, { "error: the audio engine did not answer" });
        }
    });
}

void MainWindow::connectExport()
{
    connect (engine, &EngineLink::exportReady, this, [this] (double)
    {
        if (exportRun.phase != 1)
            return;
        if (exportRun.cancelled)                     // annule pendant l'attente : on le redit au moteur
        {
            engine->exportCancel();
            return;
        }
        exportRun.phase = 2;
        exportRun.started = std::chrono::steady_clock::now();
        transport->play();
    });
    connect (transport, &Transport::playingChanged, this, [this] (bool on)
    {
        if (on || exportRun.phase != 2)
            return;
        if (! transport->reachedSongEnd() || exportRun.cancelled)
        {
            cancelExport();                          // STOP (ecran, clavier ou Maschine) : annule
            return;
        }
        exportRun.phase = 3;                         // fin du morceau : la queue sonne encore
        QTimer::singleShot (exportRun.tailMs, this, [this]
        {
            if (exportRun.phase != 3)
                return;
            exportRun.phase = 4;
            engine->exportStop();
            QTimer::singleShot (6000, this, [this]   // pas de reponse : on rend la main quand meme
            {
                if (exportRun.phase == 4)
                    finishExport (false, 0, 0, 0, { "error: the audio engine did not close the files" });
            });
        });
    });
    connect (engine, &EngineLink::exportDone, this, [this] (bool ok, double peak, int dropped, double seconds, const QStringList& files)
    {
        if (exportRun.phase == 0)
            return;
        finishExport (ok && ! exportRun.cancelled, peak, dropped, seconds, files);
    });
}

void MainWindow::cancelExport()
{
    if (exportRun.phase == 0 || exportRun.cancelled)
        return;
    exportRun.cancelled = true;
    engine->exportCancel();
    if (transport->playing())
        transport->stop();
    if (exportRun.dialog)
        exportRun.dialog->setLabelText (tr ("Cancelling..."));
    statusBar()->showMessage (tr ("Export cancelled"), 3000);
    const int was = exportRun.phase;
    exportRun.phase = 4;
    QTimer::singleShot (was == 1 ? 1500 : 6000, this, [this]   // le moteur confirme (ou pas)
    {
        if (exportRun.phase == 4 && exportRun.cancelled)
            finishExport (false, 0, 0, 0, {});
    });
}

void MainWindow::finishExport (bool ok, double peak, int dropped, double seconds, const QStringList& files)
{
    if (exportRun.phase == 0)
        return;
    const ExportRun run = exportRun;
    exportRun.phase = 0;
    if (run.ticker)
    {
        run.ticker->stop();
        run.ticker->deleteLater();
    }
    if (run.dialog)
    {
        run.dialog->blockSignals (true);
        run.dialog->close();
        run.dialog->deleteLater();
    }
    exportRun.dialog = nullptr;
    exportRun.ticker = nullptr;

    // Tout revient comme avant
    transport->setStopAtSongRow (-1);
    transport->setAudioOnlyUntil (-1);               // EX1
    if (transport->playing())
        transport->stop();
    transport->setMetronome (run.metro);
    transport->setMultiFollowsSong (run.follow);
    sequencer.setSongLoop (run.songLoop);
    if (sequencer.songMode() != run.songMode)
        setSongMode (run.songMode);
    sequencer.songSeekRow (run.startRow);
    transport->setMultiSeconds (run.startRow * transport->rowSeconds());
    if (maschine)
        maschine->updateScreens();
    refreshMaschine();

    QString error;
    for (const QString& f : files)
        if (f.startsWith ("error: "))
            error = f.mid (7);
    if (! ok || ! error.isEmpty())                   // V6j1 : annule ou rate : pas de dossier vide qui reste
    {
        QDir().rmdir (run.folder);                   // seulement s'il est vide
        QDir().rmdir (QFileInfo (run.folder).absolutePath());   // et « Exports » s'il ne contient rien d'autre
    }
    if (! error.isEmpty())
    {
        QMessageBox::warning (this, tr ("Export Audio"), tr ("The export failed: %1").arg (error));
        return;
    }
    if (! ok)
    {
        statusBar()->showMessage (tr ("Export cancelled: no file kept"), 4000);
        return;
    }
    QStringList names;
    for (const QString& f : files)
        names << QFileInfo (f).fileName();
    QString text = tr ("%n file(s) written (%1) in:\n%2", "", (int) files.size()).arg (clock (seconds), run.folder);
    if (names.size() <= 12)
        text += "\n\n" + names.join ("\n");
    if (run.bits != 32 && peak > 0.966)              // -0,3 dB : la sortie est adoucie (tanh) : ca sature
        text += "\n\n" + tr ("Warning: the mix peaks at %1 dB, it is probably saturated. Lower the master or the loudest groups.")
                             .arg (20.0 * std::log10 (std::max (1e-6, peak)), 0, 'f', 1);
    if (engine->diskState().files > 0 && engine->diskState().lateMs > exportLate + 5)   // D1
        text += "\n\n" + tr ("Warning: the disk was late, %1 ms of silence in long audio files. Export again, or choose In memory in Settings > Audio.").arg (engine->diskState().lateMs - exportLate);
    if (dropped > 0)
        text += "\n\n" + tr ("Warning: %n block(s) could not be written in time (disk too slow?). Export again.", "", dropped);
    statusBar()->showMessage (tr ("Export finished: %1").arg (run.folder), 6000);
    toast ("EXPORT DONE");
    QMessageBox box (this);
    box.setWindowTitle (tr ("Export Audio"));
    box.setText (text);
    auto* show = box.addButton (tr ("Show in Finder"), QMessageBox::AcceptRole);
    box.addButton (QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == show)
        QDesktopServices::openUrl (QUrl::fromLocalFile (run.folder));
}
