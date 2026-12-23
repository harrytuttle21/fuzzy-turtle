// DAW Pulses : voir plugin_tester.h.
#include "plugin_tester.h"
#include "engine_link.h"
#include "plugins.h"

#include <QFile>

PluginTester::PluginTester (QObject* parent) : QObject (parent)
{
    silence.setSingleShot (true);
    connect (&silence, &QTimer::timeout, this, [this]
    {
        if (running())
            done ("hang", step + ";" + age);
    });
}

PluginTester::~PluginTester() { cleanUp(); }

void PluginTester::start (const QList<Item>& items)
{
    if (running() || items.isEmpty())
        return;
    queue = items;
    total = (int) items.size();
    index = good = 0;
    problems.clear();
    next();
}

void PluginTester::stop()
{
    if (! running())
        return;
    cleanUp();
    for (const Item& i : std::as_const (queue))
        if (i.temporary)
            QFile::remove (i.soundFile);
    queue.clear();
    say (tr ("Test stopped."));
    emit finished (text);
}

void PluginTester::cleanUp()
{
    silence.stop();
    if (process)
    {
        QProcess* p = process;
        process = nullptr;
        p->disconnect (this);
        p->kill();
        p->waitForFinished (2000);
        p->deleteLater();
    }
    if (now.temporary)
        QFile::remove (now.soundFile);
    now = {};
}

void PluginTester::next()
{
    if (queue.isEmpty())
    {
        say (problems.isEmpty() ? tr ("Test finished: %n plugin(s) OK.", nullptr, good)
                                : tr ("Test finished: %1 OK, problem with: %2").arg (good).arg (problems.join (", ")));
        emit finished (text);
        return;
    }
    now = queue.takeFirst();
    ++index;
    ages.clear();
    early.clear();
    opens = openMs = 0;
    launch();
}

void PluginTester::launch()
{
    buffer.clear();
    failure.clear();
    passed = false;
    step = "open";
    age = "1";
    const QString program = EngineLink::findEngine();
    if (program.isEmpty())
    {
        cleanUp();
        queue.clear();
        say (tr ("The audio engine was not found in the app: build DAW Pulses again (cmake --build apps/daw-pulses/build)"));
        emit finished (text);
        return;
    }
    say (tr ("Testing %1 (%2 of %3)...").arg (now.name).arg (index).arg (total));
    process = new QProcess (this);
    process->setProcessChannelMode (QProcess::SeparateChannels);
    process->setStandardErrorFile (QProcess::nullDevice());   // bavardage du plugin
    connect (process, &QProcess::readyReadStandardOutput, this, &PluginTester::read);
    connect (process, &QProcess::errorOccurred, this, [this] (QProcess::ProcessError e)
    {
        if (e == QProcess::FailedToStart)
            done ("fail", tr ("the test could not start"));
    });
    connect (process, &QProcess::finished, this, [this] (int, QProcess::ExitStatus)
    {
        read();
        if (passed)
            early.isEmpty() ? done ("ok", {}) : done ("early", early + ";" + QString::number (ages.first()));
        else if (! failure.isEmpty())
            done ("fail", failure);
        else
        {
            // Parti sans rien dire : pendant la derniere action annoncee. Plante parce qu'il a ete ferme trop tot ? On
            // continue avec les durees plus longues : le moteur, lui, attend 20 s
            QList<int> longer;
            if (step == "close" || step == "after" || step == "replace")
                for (int a : { 2, 5, 10, 20 })
                    if (a > age.toInt())
                        longer << a;
            if (longer.isEmpty())
            {
                done ("crash", step + ";" + age);
                return;
            }
            early = step + ";" + age;
            ages = longer;
            silence.stop();
            process->deleteLater();
            process = nullptr;
            launch();
        }
    });
    silence.start (silentMs);
    QStringList args { "--test-plugin", now.soundFile };
    if (! ages.isEmpty())
    {
        QStringList list;
        for (int a : std::as_const (ages))
            list << QString::number (a);
        args << "--test-ages" << list.join (',');
    }
    process->start (program, args);
}

void PluginTester::read()
{
    if (! process)
        return;
    buffer += process->readAllStandardOutput();
    for (int end = (int) buffer.indexOf ('\n'); end >= 0; end = (int) buffer.indexOf ('\n'))
    {
        const QString line = QString::fromUtf8 (buffer.left (end)).trimmed();
        buffer.remove (0, end + 1);
        if (line == "PASS")
            passed = true;
        else if (line.startsWith ("FAIL "))
            failure = line.mid (5);
        else if (line.startsWith ("OPENED ") && openMs == 0)
            openMs = line.mid (7).toInt();
        else if (line.startsWith ("STEP "))
        {
            const QStringList f = line.split (' ');
            if (f.size() < 4)
                continue;
            silence.start (silentMs);
            step = f[2];
            age = f[3];
            if (step == "open")
                age = QString::number (++opens);
            say (tr ("Testing %1 (%2 of %3): %4% - %5").arg (now.name).arg (index).arg (total).arg (f[1], plugins::testStepText (step, {})));
        }
    }
}

void PluginTester::done (const QString& state, const QString& detail)
{
    plugins::setTestResult (now.key, state, now.version, detail, openMs);
    state == "ok" || state == "early" ? (void) ++good : (void) (problems << now.name);
    cleanUp();
    emit tested();
    QTimer::singleShot (0, this, [this] { if (! running()) next(); });
}
