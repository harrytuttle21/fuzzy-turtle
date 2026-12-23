// Fuzzy John DAW Pulses — Settings > Plugins > Manager > Test Separate Processes (P3a, 23/12) : mesure « un processus par
// plugin » sur cet ordinateur (fuzzy_pad_sound --test-processes, voir process_bench.h). Un programme a part, sans son : le
// jeu, le projet et le moteur ne changent pas. Le compte rendu se copie. Licence : GPLv3.
#include "main_window_local.h"
#include "plugin_tester.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QProcess>

QStringList MainWindow::projectPluginFiles() const
{
    // Un fichier par plugin ouvert (le meme plugin sur 3 pads : 3 fois), instruments puis effets
    QStringList out;
    for (const QString& s : state.samples)
        if (plugins::isPluginSound (s))
            out << s;
    for (const auto& chain : state.fxPath)
        for (const QString& f : chain)
            if (plugins::isPluginSound (f))
                out << f;
    return out;
}

void MainWindow::stopProcessTest (const QString& why)
{
    if (! processTest)
        return;
    QProcess* p = processTest;
    processTest = nullptr;
    p->disconnect (this);
    p->kill();                                       // ses assistants s'arretent d'eux-memes
    p->waitForFinished (2000);
    p->deleteLater();
    processStatus = why;
    if (processChanged)
        processChanged();
}

void MainWindow::startProcessTest()
{
    if (processTest || ! canTestPlugins())
        return;
    if (pluginTester && pluginTester->running())
    {
        QMessageBox::information (this, tr ("Test Separate Processes"), tr ("Another plugin test is running: wait for its end, or stop it."));
        return;
    }
    processReport.clear();
    const QString program = EngineLink::findEngine();
    if (program.isEmpty())
    {
        processStatus = tr ("The audio engine was not found in the app: build DAW Pulses again (cmake --build apps/daw-pulses/build)");
        processChanged();
        return;
    }
    const auto& audio = engine->state();
    const QStringList files = projectPluginFiles();
    QStringList args { "--test-processes", "--buffer", QString::number (audio.buffer > 0 ? audio.buffer : 128),
                       "--rate", QString::number (audio.rate > 0 ? (int) audio.rate : 48000) };
    if (! files.isEmpty())
        args << "--files" << files;                  // toujours en dernier
    processStatus = tr ("Starting...");
    processTest = new QProcess (this);
    processTest->setStandardErrorFile (QProcess::nullDevice());   // bavardage des plugins
    const auto read = [this]
    {
        while (processTest && processTest->canReadLine())
        {
            const QString line = QString::fromUtf8 (processTest->readLine()).trimmed();
            if (line == "LINE" || line.startsWith ("LINE "))
                processReport += line.mid (5) + "\n";
            else if (line.startsWith ("STEP "))
                processStatus = tr ("%1% - %2").arg (line.section (' ', 1, 1), line.section (' ', 2));
        }
        processChanged();
    };
    connect (processTest, &QProcess::readyReadStandardOutput, this, read);
    const auto ended = [this, read] (const QString& status)
    {
        if (! processTest)
            return;
        read();
        processTest->deleteLater();
        processTest = nullptr;
        processStatus = status;
        processChanged();
    };
    connect (processTest, &QProcess::errorOccurred, this, [ended] (QProcess::ProcessError e)
    {
        if (e == QProcess::FailedToStart)
            ended (tr ("The test could not start."));
    });
    connect (processTest, &QProcess::finished, this, [ended] (int code, QProcess::ExitStatus how)
    {
        ended (how == QProcess::NormalExit && code == 0 ? tr ("Finished. Copy Result puts it on the clipboard.")
                                                        : tr ("The test stopped before the end. Copy Result keeps what was measured."));
    });
    processTest->start (program, args);
    processChanged();
}

void MainWindow::showProcessTest()
{
    if (auto* open = findChild<QDialog*> ("processTest"))
    {
        open->raise();
        open->activateWindow();
        return;
    }
    // P3b : ouverte depuis Settings (fenetre qui bloque les autres) : elle lui appartient, sinon elle resterait dessous
    QWidget* settings = QApplication::activeModalWidget();
    auto* d = new QDialog (settings ? settings : this);
    d->setObjectName ("processTest");
    d->setAttribute (Qt::WA_DeleteOnClose);
    d->setWindowTitle (tr ("Test Separate Processes"));
    d->resize (900, 480);
    auto* col = new QVBoxLayout (d);
    const int count = (int) projectPluginFiles().size();
    auto* about = new QLabel (tr ("Measures how this computer behaves with one process per plugin: time, late blocks, memory. "
                                  "It is only a measurement, without sound: nothing changes in the app or in the project.\n"
                                  "Plugins of the open project: %1 (each one is opened twice). About 1 minute, plus the time to open them. "
                                  "Close the other apps first, and keep this window and Settings open.").arg (count));
    about->setWordWrap (true);
    col->addWidget (about);
    auto* report = new QPlainTextEdit;
    report->setObjectName ("processReport");
    report->setReadOnly (true);
    report->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
    col->addWidget (report, 1);
    auto* status = new QLabel;
    status->setObjectName ("processStatus");
    status->setWordWrap (true);
    col->addWidget (status);
    auto* row = new QHBoxLayout;
    auto* start = new QPushButton (tr ("Start"));
    start->setObjectName ("startProcessTest");
    auto* stop = new QPushButton (tr ("Stop"));
    stop->setObjectName ("stopProcessTest");
    auto* copy = new QPushButton (tr ("Copy Result"));
    copy->setObjectName ("copyProcessTest");
    auto* close = new QPushButton (tr ("Close"));
    for (auto* b : { start, stop, copy, close })
        b->setAutoDefault (false);
    row->addWidget (start);
    row->addWidget (stop);
    row->addStretch (1);
    row->addWidget (copy);
    row->addWidget (close);
    col->addLayout (row);
    processChanged = [this, report, status, start, stop, copy]
    {
        if (report->toPlainText() != processReport)
        {
            report->setPlainText (processReport);
            report->moveCursor (QTextCursor::End);
        }
        status->setText (processStatus);
        start->setEnabled (processTest == nullptr);
        stop->setEnabled (processTest != nullptr);
        copy->setEnabled (! processReport.isEmpty());
    };
    processChanged();
    connect (start, &QPushButton::clicked, this, &MainWindow::startProcessTest);
    connect (stop, &QPushButton::clicked, this, [this] { stopProcessTest (tr ("Test stopped.")); });
    connect (copy, &QPushButton::clicked, this, [this, status] { QGuiApplication::clipboard()->setText (processReport.trimmed()); status->setText (tr ("Result copied.")); });
    connect (close, &QPushButton::clicked, d, &QDialog::close);
    connect (d, &QObject::destroyed, this, [this]
    {
        processChanged = [] {};
        stopProcessTest (tr ("Test stopped."));      // fenetre fermee : l'essai aussi ; le compte rendu reste
    });
    d->show();
}
