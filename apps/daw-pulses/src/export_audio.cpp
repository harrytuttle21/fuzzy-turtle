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
// NOR1 (27/12) : « Normalize » : le moteur ecrit d'abord des fichiers de travail (mix pris avant l'arrondi de la sortie), puis,
// apres /export/stop, les vrais fichiers avec un gain (crete du mix a -1 dB) ; il dit ou il en est par /export/normalize.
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
#include <QStorageInfo>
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
        return exportRun.normalizing > 0 ? std::min (1.0, exportRun.normalizing) : 1;   // NOR1
    const double total = exportRun.songSeconds + exportRun.tailMs / 1000.0;
    const double done = std::chrono::duration<double> (std::chrono::steady_clock::now() - exportRun.started).count();
    return std::clamp (done / std::max (0.1, total), 0.0, 1.0);
}

// Dossier : <projet>.fuzzy/Exports ; lot 2b (08/12) : ou « Exports Folder » s'il est regle (Preferences > General)
QString MainWindow::exportBase() const
{
    const QString chosen = QSettings().value ("general/exportsDir").toString();
    return ! chosen.isEmpty()     ? chosen
         : project.file.isEmpty() ? QDir (projectsDir()).filePath ("Exports")
                                  : QDir (QFileInfo (project.file).absolutePath()).filePath ("Exports");
}

// NOR1 : tous les fichiers de travail (stereo, 32 bits), et un fichier fini a cote (ils sont effaces un par un)
double MainWindow::exportSpace (double seconds, double rate, int files, int bits)
{
    return seconds * rate * 2 * (4.0 * files + bits / 8.0);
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

    if (hasLoop && lb + 1 == (int) song.size())      // MA2a : jusqu'a END
        loopRows += sequencer.songTail();

    QSettings set;
    QDialog d (this);
    d.setWindowTitle (tr ("Export Audio"));
    auto* form = new QFormLayout;
    // MA2 : la song jusqu'a END ; pas de repere : jusqu'au bout de l'audio
    const double scenes = totalRows * transport->rowSeconds(), marked = songEndSeconds();
    const double finish = song.empty() ? 0 : marked > scenes + 1e-3 ? marked : marked < 0 && audio > scenes + 0.05 ? audio : 0;
    double turnFrom = -1, turnTo = -1;
    const bool hasTurn = audioLoop (turnFrom, turnTo);
    auto* whole = new QRadioButton ((finish > 0 ? tr ("Song: scenes only (%1)") : tr ("Song: start to end (%1)")).arg (clock (scenes)));
    auto* toEnd = new QRadioButton (finish <= 0 ? QString() : (marked > 0 ? tr ("Song, to END (%1)") : tr ("Song, to the end of the audio (%1)")).arg (audio::fineTime (finish)));
    toEnd->setObjectName ("exportToEnd");
    toEnd->setToolTip (tr ("After the last scene, the patterns stop and the audio goes on"));
    auto* turn = new QRadioButton (hasTurn ? tr ("Audio loop (%1)").arg (audio::fineTime (turnTo - turnFrom)) : tr ("Audio loop (Multi Audio: right-click a sound, Loop This Block)"));
    turn->setObjectName ("exportTurn");
    turn->setToolTip (tr ("The audio tracks alone. The file has exactly the length of the loop, to go round without a gap in a sampler"));
    turn->setEnabled (hasTurn);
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
    (song.empty() ? alone : marked > 0 && finish > 0 ? toEnd : whole)->setChecked (true);   // MA2 : END pose : jusqu'a lui
    auto* what = new QVBoxLayout;
    what->addWidget (whole);
    if (finish > 0)
        what->addWidget (toEnd);
    what->addWidget (loop);
    what->addWidget (turn);
    what->addWidget (alone);
    // EX1 (2a) : l'export de la Song s'arrete avec elle : le dire si l'audio va plus loin
    auto* cut = new QLabel (tr ("The audio goes on %1 after the end of the Song: it will be cut. To keep it, choose \"Song, to the end of the audio\".")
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
    auto* tail = new QSpinBox;
    const auto choose = [=, this]                    // EX1 : ce qui va avec chaque choix
    {
        tail->setEnabled (! turn->isChecked());      // MA2 : un tour exact
        cut->setVisible (whole->isChecked() && audio > totalRows * transport->rowSeconds() + 0.05);
        groups->setEnabled (! alone->isChecked() && ! turn->isChecked());   // aucun pattern : pas de fichier par groupe
    };
    connect (whole, &QRadioButton::toggled, &d, choose);
    connect (alone, &QRadioButton::toggled, &d, choose);
    connect (toEnd, &QRadioButton::toggled, &d, choose);
    connect (turn, &QRadioButton::toggled, &d, choose);
    choose();
    form->addRow (tr ("Stems"), stems);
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
    auto* level = new QCheckBox (tr ("Normalize (loudest point of the mix at -1 dB)"));   // NOR1 (3a)
    level->setObjectName ("exportNormalize");
    level->setToolTip (tr ("The whole file is turned up or down at once, at the end: nothing is compressed.\n"
                           "A mix that is too loud comes out clean, so it can sound a little different from what you hear.\n"
                           "The files of the groups, tracks and buses get the same change: their balance stays the same."));
    level->setChecked (set.value ("exportNormalize", false).toBool());
    form->addRow (tr ("Level"), level);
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
    set.setValue ("exportNormalize", level->isChecked());
    if (level->isChecked())                          // NOR1 : la place des fichiers de travail
    {
        const double seconds = (turn->isChecked() ? turnTo - turnFrom : toEnd->isChecked() ? finish : alone->isChecked() ? audio : (loop->isChecked() ? loopRows : totalRows) * transport->rowSeconds()) + tail->value();
        const int files = 1 + (groups->isChecked() && groups->isEnabled() ? session::kGroups : 0)
                        + (tracks->isChecked() && tracks->isEnabled() ? std::min ((int) state.multi.size(), 16) : 0)
                        + (buses->isChecked() ? session::State::kBuses : 0);
        const double need = exportSpace (seconds, rate > 0 ? rate : 48000, files, format->currentData().toInt());
        QString where = exportBase();
        while (! QFileInfo::exists (where) && QFileInfo (where).absolutePath() != where)
            where = QFileInfo (where).absolutePath();
        const double room = (double) QStorageInfo (where).bytesAvailable();
        if (room >= 0 && need > room)
        {
            QMessageBox ask (QMessageBox::Warning, tr ("Export Audio"),
                             tr ("Normalize needs up to %1 MB on this disk while it exports, and only %2 MB are free.\n\n"
                                 "Make some room, export fewer files, or untick Normalize.")
                                 .arg (need / 1e6, 0, 'f', 0).arg (room / 1e6, 0, 'f', 0),
                             QMessageBox::Cancel, this);
            auto* anyway = ask.addButton (tr ("Export Anyway"), QMessageBox::AcceptRole);
            ask.setDefaultButton (QMessageBox::Cancel);
            ask.exec();
            if (ask.clickedButton() != anyway)
                return;
        }
    }
    startExport (loop->isChecked(), groups->isChecked(), tracks->isChecked() && tracks->isEnabled(),
                 tail->value() * 1000, format->currentData().toInt(), buses->isChecked(), alone->isChecked() || turn->isChecked(), level->isChecked(),
                 toEnd->isChecked() ? finish : 0, turn->isChecked());
}

// EXN1 : des fichiers de ce nom sont deja la (choix 2a) : Replace (« old » = ceux a remplacer), Keep Both (tous les nouveaux prennent
// le meme numero) ou Cancel (faux). Chaque export a son dossier date : c'est donc tres rare.
bool MainWindow::askOverwrite (QStringList& paths, QStringList& old)
{
    const auto there = [] (const QStringList& list)
    {
        QStringList l;
        for (const QString& p : list)
            if (! p.isEmpty() && QFileInfo::exists (p))
                l << p;
        return l;
    };
    old = there (paths);
    if (old.isEmpty())
        return true;
    QStringList names;
    for (const QString& p : old.mid (0, 12))
        names << QFileInfo (p).fileName();
    if (old.size() > 12)
        names << "...";
    QMessageBox ask (QMessageBox::Warning, tr ("Export Audio"),
                     tr ("%n file(s) with the same name already here:", "", (int) old.size()) + "\n\n" + names.join ("\n") + "\n\n" + QFileInfo (old[0]).absolutePath(),
                     QMessageBox::Cancel, this);
    auto* replace = ask.addButton (tr ("Replace"), QMessageBox::DestructiveRole);
    auto* both = ask.addButton (tr ("Keep Both"), QMessageBox::AcceptRole);
    ask.setDefaultButton (both);
    ask.exec();
    if (ask.clickedButton() == replace)
        return true;
    old.clear();
    if (ask.clickedButton() != both)
        return false;
    for (int n = 2; ; ++n)
    {
        QStringList next = paths;
        for (QString& p : next)
            if (! p.isEmpty())
                p = p.chopped (4) + QString (" %1.wav").arg (n);
        if (there (next).isEmpty())
        {
            paths = next;
            return true;
        }
    }
}

void MainWindow::startExport (bool loopOnly, bool groups, bool tracks, int tailMs, int bits, bool buses, bool audioOnly, bool normalize, double toEnd, bool audioTurn)
{
    double turnFrom = -1, turnTo = -1;               // MA2 : un tour de la boucle audio
    if (audioTurn && ! audioLoop (turnFrom, turnTo))
        return;
    if (audioTurn)
    {
        audioOnly = true;
        tailMs = 0;
    }
    const std::vector<seq::SongEntry> song = sequencer.song();
    const double audio = audioTurn ? turnTo - turnFrom : audioOnly ? audioEnd() : 0;   // EX1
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

    const int scenesEnd = endRow;
    if (loopOnly && lb + 1 == (int) song.size())     // MA2a : la zone contient la derniere scene : jusqu'a END
        endRow += sequencer.songTail();
    else if (toEnd > 0 && ! loopOnly && ! audioOnly)   // MA2 : les lignes apres les scenes
        endRow = std::max (endRow, (int) std::ceil (toEnd / transport->rowSeconds() - 1e-3));

    const QString base = exportBase();               // puis /<nom> <date>
    const QString stamp = QDateTime::currentDateTime().toString ("yyyy-MM-dd HH'h'mm'm'ss");
    const QString folder = QDir (base).filePath (fileSafe (QString ("%1 %2%3").arg (project.name, stamp,
                                                                                     audioTurn ? QString (" audio loop") : audioOnly ? QString (" audio") : loopOnly ? QString (" loop") : QString())));
    QStringList paths;
    for (int k = 0; k < 33 + session::State::kBuses; ++k)   // mix, 16 groupes, 16 pistes, 4 bus (BUS2)
        paths << QString();
    // EXN1 (28/12) : ce qui a ete exporte, apres le nom et avant « .wav »
    const QString end = (loopOnly || audioTurn ? QString ("_loop") : QString()) + (normalize ? "_norm" : "") + ".wav";
    const QString stemEnd = (audioOnly ? "_audio" : "") + end;
    paths[0] = QDir (folder).filePath (fileSafe (project.name + (audioOnly ? " - Audio" : " - Mix") + end));
    if (groups)
        for (int g = 0; g < session::kGroups; ++g)
        {
            const QString label = state.groupLabel[(size_t) g].trimmed();
            paths[1 + g] = QDir (folder).filePath (fileSafe (QString ("Group %1%2").arg (session::groupName (g),
                                                              label.isEmpty() ? QString() : " - " + label) + stemEnd));
        }
    if (tracks)
        for (int t = 0; t < std::min ((int) state.multi.size(), 16); ++t)
            paths[17 + t] = QDir (folder).filePath (fileSafe (QString ("Multi %1 - %2").arg (t + 1).arg (state.multi[t].name) + stemEnd));

    if (buses)
        for (int b = 0; b < session::State::kBuses; ++b)
        {
            const QString& name = state.busName[(size_t) b];
            paths[33 + b] = QDir (folder).filePath (fileSafe (QString ("Bus %1%2").arg (b + 1).arg (name.isEmpty() ? QString() : " - " + name) + stemEnd));
        }
    QStringList old;                                 // EXN1 : ceux qu'on remplace
    if (! askOverwrite (paths, old))
        return;

    // On garde ce qui doit revenir apres l'export
    exportLate = engine->diskState().lateMs;         // D1
    exportRun = ExportRun {};
    exportRun.phase = 1;
    exportRun.id = ++exportCount;                    // (ses attentes ne touchent pas au suivant)
    exportRun.folder = folder;
    exportRun.tailMs = tailMs;
    exportRun.bits = bits;
    exportRun.normalize = normalize;
    for (const QString& f : old)                     // gardes a cote jusqu'a la fin : Cancel ou une erreur les remet
        if (QFile::remove (f + ".previous"); QFile::rename (f, f + ".previous"))
            exportRun.previous << f;
    exportRun.startRow = startRow;
    exportRun.songSeconds = audioOnly ? audio : (endRow - startRow) * transport->rowSeconds();
    exportRun.metro = transport->metronome();
    exportRun.songMode = sequencer.songMode();
    exportRun.songLoop = sequencer.songLoop();
    exportRun.follow = transport->multiFollowsSong();
    exportRun.turn = audioTurn;                      // MA2
    exportRun.end = sequencer.songEnd();

    cancelCountIn();
    transport->stop();
    transport->setMetronome (false);                 // (le moteur l'ecarte aussi du fichier)
    transport->setMultiFollowsSong (! audioOnly);    // le Multi part avec la Song, quoi qu'il arrive (EX1 : ou tout seul)
    sequencer.setSongLoop (audioTurn);               // MA2 : l'audio tourne ; le moteur ecrit un tour, quand il repart a son debut
    sequencer.setSongEnd (endRow > scenesEnd ? seq::SongEnd { seq::SongEnd::Fixed, (double) endRow } : seq::SongEnd {});
    if (sequencer.songMode() == audioOnly)
        setSongMode (! audioOnly);
    if (! audioOnly)
        sequencer.songSeekRow (startRow);
    transport->setMultiSeconds (startRow * transport->rowSeconds());
    transport->setStopAtSongRow (audioOnly ? -1 : endRow);
    if (audioTurn)                                   // MA2 : 10 secondes avant la fin de la boucle au plus : les effets ont le temps de sonner
    {
        transport->setMultiSeconds (std::max (turnFrom, turnTo - 10));
        transport->setAudioOnlyUntil (turnTo + audio + 0.2, true);
        exportRun.songSeconds = audio + std::min (audio, 10.0) + 0.2;
    }
    else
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
            d->setLabelText (exportRun.cancelled ? tr ("Cancelling...")
                             : exportRun.normalizing > 0 ? tr ("Normalizing... %1 %").arg ((int) (exportRun.normalizing * 100))   // NOR1
                             : exportRun.phase == 3 ? tr ("Letting the tail ring out... %1 / %2").arg (clock (exportProgress() * total), clock (total))
                                                  : tr ("Exporting in real time... %1 / %2").arg (clock (exportProgress() * total), clock (total)));
            d->setValue ((int) (exportProgress() * 1000));
            if (! d || exportRun.phase == 0)
                return;
        }
        if (maschine)
            maschine->updateScreens();
        // pas de nouvelles du moteur : on rend la main quand meme (NOR1 : normaliser peut durer, il dit ou il en est)
        if (exportRun.phase == 4 && ! exportRun.cancelled && std::chrono::steady_clock::now() - exportRun.news > std::chrono::seconds (6))
            finishExport (false, 0, 0, 0, { "error: the audio engine did not close the files" });
    });
    exportRun.ticker->start();
    statusBar()->showMessage (tr ("Export: starting..."));
    engine->exportStart (bits, paths, normalize, audioTurn);
    // Le moteur ne repond pas : on abandonne proprement
    QTimer::singleShot (4000, this, [this, id = exportRun.id]
    {
        if (exportRun.id == id && exportRun.phase == 1 && ! exportRun.cancelled)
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
        QTimer::singleShot (exportRun.tailMs, this, [this, id = exportRun.id]
        {
            if (exportRun.id != id || exportRun.phase != 3)
                return;
            exportRun.phase = 4;
            exportRun.news = std::chrono::steady_clock::now();
            engine->exportStop();
        });
    });
    connect (engine, &EngineLink::exportDone, this, [this] (bool ok, double peak, int dropped, double seconds, const QStringList& files)
    {
        if (exportRun.phase == 0)
            return;
        if (ok && exportRun.cancelled)               // Cancel est arrive trop tard au moteur : les fichiers sont deja la
            for (const QString& f : files)
                QFile::remove (f);
        if (ok && ! exportRun.cancelled && exportRun.turn && seconds <= 0)   // MA2 : la boucle n'est pas repartie
        {
            for (const QString& f : files)
                QFile::remove (f);
            finishExport (false, 0, 0, 0, { "error: the audio loop did not play" });
            return;
        }
        finishExport (ok && ! exportRun.cancelled, peak, dropped, seconds, files);
    });
    connect (engine, &EngineLink::exportNormalizing, this, [this] (double progress, double mixGain, double othersGain)   // NOR1
    {
        if (exportRun.phase != 4)
            return;
        exportRun.news = std::chrono::steady_clock::now();
        exportRun.normalizing = std::max (0.001, progress);
        exportRun.mixGain = mixGain;
        exportRun.othersGain = othersGain;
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
    QTimer::singleShot (was == 1 ? 1500 : 6000, this, [this, id = exportRun.id]   // le moteur confirme (ou pas)
    {
        if (exportRun.id == id && exportRun.phase == 4 && exportRun.cancelled)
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
    sequencer.setSongEnd (run.end);                  // MA2
    syncSongEnd();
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
    for (const QString& f : run.previous)            // EXN1 : remplaces pour de bon, ou remis
        if (ok && error.isEmpty())
            QFile::remove (f + ".previous");
        else
        {
            QFile::remove (f);
            QFile::rename (f + ".previous", f);
        }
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
    const auto db = [] (double v) { return 20.0 * std::log10 (std::max (1e-6, v)); };
    const auto plus = [db] (double v) { const double d = db (v); return QString ("%1%2 dB").arg (d >= 0 ? "+" : "").arg (d, 0, 'f', 1); };
    if (run.normalize)                               // NOR1
    {
        text += "\n\n" + tr ("Normalized: %1, the loudest point of the mix is at -1 dB.").arg (plus (run.mixGain));
        if (names.size() > 1 && std::abs (db (run.othersGain) - db (run.mixGain)) > 0.05)
            text += " " + tr ("The other files: %1, so that none is cut (they are louder than the mix).").arg (plus (run.othersGain));
    }
    else if (peak > 1.005)                           // NOR1 (4a) : avant l'arrondi de la sortie, aussi en 32 bits
        text += "\n\n" + tr ("Warning: the mix goes %1 dB over the limit: its loudest parts are saturated. Lower the master or the loudest groups, or tick Normalize.")
                             .arg (db (peak), 0, 'f', 1);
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
