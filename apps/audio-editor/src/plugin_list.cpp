// Fuzzy Quick Audio Editor — la liste des plugins (voir plugin_list.h). Licence : GPLv3.
#include "plugin_list.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>

namespace plugins
{
QString dawFile()
{
    const QString other = qEnvironmentVariable ("FUZZY_DAW_PLUGINS");                   // (tests)
    return other.isEmpty() ? QDir::homePath() + "/.config/fuzzy-turtle/plugins.xml" : other;
}
QString ownFile() { return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/plugins.xml"; }
Source source() { return (Source) std::clamp (QSettings().value ("plugins/source").toInt(), 0, 2); }
void setSource (Source s) { QSettings().setValue ("plugins/source", (int) s); }

static QList<Info> read (const QString& file, QStringList* dead = nullptr)
{
    QList<Info> list;
    QFile f (file);
    if (! f.open (QIODevice::ReadOnly)) return list;
    QXmlStreamReader xml (&f);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("KNOWNPLUGINS")) continue;
        const auto a = xml.attributes();
        if (xml.name() == QLatin1String ("PLUGIN"))
        {
            Info i { a.value ("name").toString(), a.value ("manufacturer").toString(), a.value ("format").toString(), a.value ("file").toString(), {}, a.value ("isInstrument").toString() == "1" };
            QXmlStreamWriter w (&i.xml);
            w.writeStartElement ("PLUGIN");
            for (const auto& x : a) w.writeAttribute (x.qualifiedName().toString(), x.value().toString());
            w.writeEndElement();
            if (! i.instrument && ! i.name.isEmpty()) list << i;
        }
        else if (dead != nullptr && xml.name() == QLatin1String ("BLACKLISTED")) *dead << a.value ("id").toString();
        xml.skipCurrentElement();
    }
    std::stable_sort (list.begin(), list.end(), [] (const Info& x, const Info& y) { return x.name.compare (y.name, Qt::CaseInsensitive) < 0; });
    return list;
}
Source inUse()
{
    const Source s = source();
    return s != automatic ? s : read (dawFile()).isEmpty() ? own : daw;
}
QString fileInUse() { return inUse() == daw ? dawFile() : ownFile(); }
bool known() { return QFileInfo::exists (fileInUse()); }
QList<Info> all() { return read (fileInUse()); }
QList<Info> usable()
{
    QList<Info> list = all();
    const QStringList off = QSettings().value (kOff).toStringList(), formats = QSettings().value (kFormatsOff).toStringList();
    list.removeIf ([&] (const Info& i) { return off.contains (i.key()) || formats.contains (i.format); });
    return list;
}
static QXmlStreamAttributes wordsOf (const QString& xml) { QXmlStreamReader r (xml); return r.readNextStartElement() ? r.attributes() : QXmlStreamAttributes(); }
static QString plain (const QString& t) { QString out; for (const QChar c : t.toLower()) if (c.isLetterOrNumber()) out += c; return out; }
static bool sameMaker (const QString& a, const QString& b) { const QString x = plain (a), y = plain (b); return x.isEmpty() || y.isEmpty() || x.contains (y) || y.contains (x); }
QString locate (const QString& xml, const QString& maker)
{
    const auto a = wordsOf (xml);
    const QString file = a.value ("file").toString(), name = a.value ("name").toString(), id = a.value ("uniqueId").toString();
    if (! QDir::isAbsolutePath (file) || QFileInfo::exists (file)) return xml;         // un AU : macOS le retrouve par son nom
    QString second;
    for (const Info& i : all())
    {
        if (i.format != a.value ("format").toString() || i.name != name || ! QFileInfo::exists (i.file)) continue;
        if (const QString other = wordsOf (i.xml).value ("uniqueId").toString(); ! id.isEmpty() && other == id) return i.xml;
        if (second.isEmpty() && sameMaker (i.maker, maker)) second = i.xml;
    }
    return second.isEmpty() ? xml : second;
}
Info twin (const QString& name, const QString& maker, const QString& format)
{
    const auto bare = [] (const QString& n, const QString& m) { const QString x = plain (n), y = plain (m); return ! y.isEmpty() && x.startsWith (y) && x != y ? x.mid (y.size()) : x; };            // « FabFilter Pro-Q 3 », « Pro-Q 3 »
    for (const Info& i : usable())
        if (i.format != format && sameMaker (i.maker, maker) && bare (i.name, i.maker.isEmpty() ? maker : i.maker) == bare (name, maker.isEmpty() ? i.maker : maker)) return i;
    return {};
}
QStringList crashed() { QStringList dead; read (fileInUse(), &dead); return dead; }
bool forgetCrash (const QString& id)
{
    if (inUse() != own) return false;
    QFile f (ownFile());
    if (! f.open (QIODevice::ReadOnly)) return false;
    QXmlStreamReader in (&f);
    QByteArray text;
    QXmlStreamWriter out (&text);
    bool skip = false, found = false;
    while (! in.atEnd())
    {
        in.readNext();
        if (in.isStartElement() && in.name() == QLatin1String ("BLACKLISTED") && in.attributes().value ("id") == id) skip = found = true;
        if (! skip && in.tokenType() != QXmlStreamReader::Invalid) out.writeCurrentToken (in);
        if (skip && in.isEndElement()) skip = false;
    }
    f.close();
    QSaveFile to (ownFile());
    return found && ! in.hasError() && to.open (QIODevice::WriteOnly) && to.write (text) == text.size() && to.commit();
}

bool has (const QString& list, const QString& key) { return QSettings().value (list).toStringList().contains (key); }
void put (const QString& list, const QString& key, bool yes)
{
    QSettings s;
    QStringList l = s.value (list).toStringList();
    l.removeAll (key);
    if (yes) l << key;
    s.setValue (list, l);
}
bool ownProcess() { return QSettings().value ("plugins/ownProcess", true).toBool(); }
void setOwnProcess (bool on) { QSettings().setValue ("plugins/ownProcess", on); }
QString helper()
{
    const QString other = qEnvironmentVariable ("FUZZY_PLUGIN_HELPER"), here = QCoreApplication::applicationDirPath();      // (tests)
    for (const QString& f : { other, here + "/../Helpers/fuzzy_plugin_helper", here + "/helpers/fuzzy_plugin_helper" })
        if (! f.isEmpty() && QFileInfo (f).isExecutable()) return QFileInfo (f).canonicalFilePath();
    return {};
}

Search::~Search() { stop(); }
void Search::start()
{
    if (running()) return;
    attempts = 0;
    finished = false;
    words = tr ("Searching…");
    emit progress (words);
    run();
}
void Search::stop()
{
    if (process == nullptr) return;
    process->disconnect (this);
    process->kill();
    process->waitForFinished (1000);
    process->deleteLater();
    process = nullptr;
}
void Search::end (const QString& error)
{
    process->deleteLater();
    process = nullptr;
    words.clear();
    emit done (error);
}
void Search::run()
{
    if (process != nullptr) process->deleteLater();
    process = new QProcess (this);
    QProcess* p = process;
    connect (p, &QProcess::readyReadStandardOutput, this, [this, p]
    {
        for (const QString& line : QString::fromUtf8 (p->readAllStandardOutput()).split ('\n', Qt::SkipEmptyParts))
            if (line.startsWith ("SCAN ")) emit progress (words = tr ("Checking %1").arg (QFileInfo (line.mid (5).trimmed()).fileName()));
            else if (line.startsWith ("DONE")) finished = true;
    });
    connect (p, &QProcess::errorOccurred, this, [this] (QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end (tr ("The search could not start.")); });
    connect (p, &QProcess::finished, this, [this] (int code, QProcess::ExitStatus status)
    {
        if (finished) return end ({});
        if ((status == QProcess::CrashExit || code != 0) && ++attempts < 30)            // celui qui a plante est mis de cote : on continue
        {
            emit progress (words = tr ("A plugin crashed: it is set aside, the search goes on…"));
            return run();
        }
        end (tr ("The search stopped before the end."));
    });
    QDir().mkpath (QFileInfo (ownFile()).absolutePath());
    QStringList formats { "VST3", "AudioUnit" };
    p->start (helper(), { "--scan-plugins", ownFile(), "--plugin-formats", formats.join (','), "--plugin-paths", QSettings().value (kFolders).toStringList().join (';') });
}
}
