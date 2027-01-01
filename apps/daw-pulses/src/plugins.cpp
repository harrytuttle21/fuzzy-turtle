#include "plugins.h"

#include <fuzzy/effects.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QVariantMap>
#include <QDir>
#include <QSettings>
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QtEndian>

#include <algorithm>

namespace plugins
{
QString listFile()
{
    return QDir::homePath() + "/.config/fuzzy-turtle/plugins.xml";
}

static Info readInfo (const QXmlStreamAttributes& a)
{
    Info info;
    info.name = a.value ("name").toString();
    info.maker = a.value ("manufacturer").toString();
    info.format = a.value ("format").toString();
    info.category = a.value ("category").toString();
    info.file = a.value ("file").toString();
    info.version = a.value ("version").toString();
    info.uid = a.value ("uid").toString();
    info.instrument = a.value ("isInstrument").toString() == "1";
    QXmlStreamWriter w (&info.xml);                  // l'element tel quel (pour recreer le plugin)
    w.writeStartElement ("PLUGIN");
    for (const auto& attr : a)
        w.writeAttribute (attr.qualifiedName().toString(), attr.value().toString());
    w.writeEndElement();
    return info;
}

QList<Info> load()
{
    QList<Info> out;
    QFile f (listFile());
    if (! f.open (QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml (&f);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("KNOWNPLUGINS"))
            continue;                                // on descend dans la liste
        if (xml.name() == QLatin1String ("PLUGIN"))
            out << readInfo (xml.attributes());
        xml.skipCurrentElement();
    }
    std::sort (out.begin(), out.end(), [] (const Info& x, const Info& y) { return x.name.compare (y.name, Qt::CaseInsensitive) < 0; });
    return out;
}

QList<Info> builtIn()
{
    QList<Info> out;
    for (const fzfx::Spec& s : fzfx::all())
    {
        QXmlStreamAttributes a;                      // la meme description que le moteur (fuzzyfx::Effect::describe)
        for (const auto& [name, value] : { std::pair { "name", s.name }, { "format", "Fuzzy" }, { "category", s.instrument ? "Instrument" : "Fx" }, { "manufacturer", "Fuzzy Turtle Software" },
                                           { "version", "1" }, { "file", s.id }, { "isInstrument", s.instrument ? "1" : "0" }, { "numInputs", s.instrument ? "0" : "2" }, { "numOutputs", "2" } })
            a.append (QString::fromLatin1 (name), QString::fromUtf8 (value));
        out << readInfo (a);
    }
    std::sort (out.begin(), out.end(), [] (const Info& x, const Info& y) { return x.name.compare (y.name, Qt::CaseInsensitive) < 0; });
    return out;
}

static QList<Info> ours (bool instruments)
{
    QList<Info> out = builtIn();
    out.removeIf ([instruments] (const Info& p) { return p.instrument != instruments; });
    return out;
}

QList<Info> instruments()
{
    QList<Info> out = ours (true);
    for (const Info& p : load())
        if (p.instrument && usable (p))              // coche dans Settings > Plugins > Manager
            out << p;
    return out;
}

QList<Info> effects()
{
    QList<Info> out = ours (false);
    for (const Info& p : load())
        if (! p.instrument && usable (p))            // coche dans Settings > Plugins > Manager
            out << p;
    return out;
}

QString newSoundFile()
{
    const QString dir = QDir::homePath() + "/.config/fuzzy-turtle/plugin-sounds";   // avant le 1er enregistrement du projet
    QDir().mkpath (dir);
    return dir + "/" + QUuid::createUuid().toString (QUuid::WithoutBraces) + ".fzplugin";
}

// V6c : le son colle recoit sa propre copie du fichier, sinon les deux pads partageraient
// le meme etat et le premier enregistrement du projet ecraserait l'un avec l'autre.
QString copySound (const QString& soundFile)
{
    if (! isPluginSound (soundFile) || ! QFile::exists (soundFile))
        return soundFile;
    const QString path = newSoundFile();
    if (! QFile::copy (soundFile, path))
        return soundFile;
    QFile::setPermissions (path, QFile::permissions (path) | QFileDevice::WriteOwner);
    setSyncOn (path, syncOn (soundFile));            // P2
    return path;
}

QString newSound (const Info& plugin)
{
    const QString path = newSoundFile();
    QFile f (path);
    if (! f.open (QIODevice::WriteOnly))
        return {};
    QString text;
    QXmlStreamWriter w (&text);
    w.writeStartDocument();
    w.writeStartElement ("FUZZYPLUGIN");
    w.writeAttribute ("name", plugin.name);
    w.writeCharacters ("");
    w.writeEndElement();
    w.writeEndDocument();
    text.replace ("</FUZZYPLUGIN>", plugin.xml + "</FUZZYPLUGIN>");
    f.write (text.toUtf8());
    return path;
}

static QHash<QString, QString>& names()
{
    static QHash<QString, QString> cache;
    return cache;
}
static QSet<QString>& syncOffFiles()
{
    static QSet<QString> files;
    return files;
}
bool syncOn (const QString& soundFile) { return ! syncOffFiles().contains (soundFile); }
void setSyncOn (const QString& soundFile, bool on)
{
    if (on)
        syncOffFiles().remove (soundFile);
    else if (! soundFile.isEmpty())
        syncOffFiles().insert (soundFile);
}

void forgetName (const QString& soundFile) { names().remove (soundFile); }

void pathsMoved (const std::function<QString (const QString&)>& moved)
{
    const auto old = std::exchange (names(), {});
    for (auto it = old.cbegin(); it != old.cend(); ++it)
        names().insert (moved (it.key()), it.value());
    for (const QString& f : std::exchange (syncOffFiles(), {}))
        syncOffFiles().insert (moved (f));
}

QString nameOf (const QString& soundFile)
{
    auto& cache = names();
    if (auto it = cache.constFind (soundFile); it != cache.constEnd())
        return *it;
    QFile f (soundFile);
    QString name;
    if (f.open (QIODevice::ReadOnly))
    {
        QXmlStreamReader xml (&f);
        if (xml.readNextStartElement())
            name = xml.attributes().value ("name").toString();
    }
    cache.insert (soundFile, name);
    return name;
}
}

namespace plugins
{
QString keyOf (const QString& soundFile)
{
    QFile f (soundFile);
    if (! f.open (QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml (&f);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("PLUGIN"))
        {
            const auto a = xml.attributes();
            return a.value ("format").toString() + "|" + a.value ("file").toString() + "|" + a.value ("name").toString();
        }
        if (xml.name() != QLatin1String ("FUZZYPLUGIN"))
            xml.skipCurrentElement();
    }
    return {};
}

QStringList scanCrashed()
{
    QStringList out;
    QFile f (listFile());
    if (! f.open (QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml (&f);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("KNOWNPLUGINS"))
            continue;
        if (xml.name() == QLatin1String ("BLACKLISTED"))
            out << xml.attributes().value ("id").toString();
        xml.skipCurrentElement();
    }
    return out;
}

// --- RC5e3 : plugin qui fait planter le moteur pendant son chargement --------------------------------
QString loadingNoteFile()
{
    const QString env = qEnvironmentVariable ("FUZZY_CRASH_NOTE");
    return env.isEmpty() ? QDir::homePath() + "/.config/fuzzy-turtle/engine-loading.txt" : env;
}

LoadSuspect loadSuspect (const QString& noteText, qint64 crashMs, qint64 graceMs)
{
    struct Line { QString what; int slot; qint64 ms; QString name, file; };
    QList<Line> lines;
    for (const QString& text : noteText.split ('\n', Qt::SkipEmptyParts))
    {
        const QStringList f = text.split ('\t');
        bool okSlot = false, okMs = false;
        if (f.size() < 5)
            continue;                                // ligne coupee (plantage pendant l'ecriture) : ignoree
        const Line l { f[0], f[1].toInt (&okSlot), f[2].toLongLong (&okMs), f[3], f[4] };
        if (okSlot && okMs && (l.what == "loading" || l.what == "done"))
            lines.append (l);
    }
    LoadSuspect out;
    // 1) un plugin commence et jamais fini : c'est lui (le dernier, si plusieurs)
    for (int i = lines.size() - 1; i >= 0; --i)
    {
        if (lines[i].what != "loading")
            continue;
        bool finished = false;
        for (int j = i + 1; j < lines.size(); ++j)
            finished |= lines[j].what == "done" && lines[j].slot == lines[i].slot;
        if (! finished)
        {
            out = { lines[i].slot, lines[i].name, lines[i].file, true };
            return out;
        }
    }
    // 2) sinon le dernier ouvert juste avant le plantage (ses taches de fond demarrent a l'ouverture)
    for (int i = lines.size() - 1; i >= 0; --i)
        if (lines[i].what == "done")
        {
            const qint64 age = crashMs - lines[i].ms;
            if (age >= -1000 && age <= graceMs)
                out = { lines[i].slot, lines[i].name, lines[i].file, false };
            break;
        }
    return out;
}

void markLoadCrash (const QString& name)
{
    if (name.isEmpty())
        return;
    QVariantMap bad = QSettings().value ("plugins/badLoads").toMap();
    bad.insert (name, QDateTime::currentDateTime().toString ("dd/MM/yyyy HH:mm"));
    QSettings().setValue ("plugins/badLoads", bad);
}

QString loadCrashDate (const QString& name)
{
    return QSettings().value ("plugins/badLoads").toMap().value (name).toString();
}

void forgetLoadCrash (const QString& name)
{
    QVariantMap bad = QSettings().value ("plugins/badLoads").toMap();
    bad.remove (name);
    QSettings().setValue ("plugins/badLoads", bad);
    for (const char* list : { "plugins/badPlays", "plugins/badProcesses" })   // 3b, P3d
    {
        QVariantMap plays = QSettings().value (list).toMap();
        plays.remove (name);
        QSettings().setValue (list, plays);
    }
}

// 3b (22/12), P3d : « nombre;date » par plugin
static QString crashNote (const char* list, const QString& name) { return QSettings().value (list).toMap().value (name).toString(); }
static void addCrash (const char* list, const QString& name)
{
    if (name.isEmpty())
        return;
    QVariantMap bad = QSettings().value (list).toMap();
    bad.insert (name, QString ("%1;%2").arg (crashNote (list, name).section (';', 0, 0).toInt() + 1).arg (QDateTime::currentDateTime().toString ("dd/MM/yyyy HH:mm")));
    QSettings().setValue (list, bad);
}
void markPlayCrash (const QString& name) { addCrash ("plugins/badPlays", name); }
int playCrashCount (const QString& name) { return crashNote ("plugins/badPlays", name).section (';', 0, 0).toInt(); }
QString playCrashDate (const QString& name) { return crashNote ("plugins/badPlays", name).section (';', 1); }
void markOwnCrash (const QString& name) { addCrash ("plugins/badProcesses", name); }
int ownCrashCount (const QString& name) { return crashNote ("plugins/badProcesses", name).section (';', 0, 0).toInt(); }
QString ownCrashDate (const QString& name) { return crashNote ("plugins/badProcesses", name).section (';', 1); }

// --- P1a : essai des plugins (Settings > Plugins > Manager) ------------------------------------------
TestResult testResult (const QString& key)
{
    const QStringList f = QSettings().value ("plugins/tests").toMap().value (key).toStringList();
    return { f.value (0), f.value (1), f.value (2), f.value (3), f.value (4).toInt() };
}

void setTestResult (const QString& key, const QString& state, const QString& version, const QString& detail, int openMs)
{
    QVariantMap all = QSettings().value ("plugins/tests").toMap();
    all.insert (key, QStringList { state, QDateTime::currentDateTime().toString ("dd/MM/yyyy HH:mm"), version, detail, QString::number (openMs) });
    QSettings().setValue ("plugins/tests", all);
}

void forgetTestResult (const QString& key)
{
    QVariantMap all = QSettings().value ("plugins/tests").toMap();
    all.remove (key);
    QSettings().setValue ("plugins/tests", all);
}

QString testStepText (const QString& step, const QString& age)
{
    const QString what = step == "open" ? QObject::tr ("opening") : step == "play" ? QObject::tr ("playing")
                       : step == "rate" ? QObject::tr ("changing the sample rate") : step == "close" ? QObject::tr ("closing")
                       : step == "after" ? QObject::tr ("just closed") : step == "replace" ? QObject::tr ("replacing it quickly") : step;
    if (step == "open" && age.toInt() > 1)           // P1a2 : age = le numero de l'ouverture
        return QObject::tr ("opening no. %1").arg (age);
    return age.isEmpty() || (step != "close" && step != "after") ? what : QObject::tr ("%1, after %2 s open").arg (what, age);
}

QString testText (const Info& plugin)
{
    const TestResult r = testResult (plugin.key());
    if (r.state.isEmpty())
        return {};
    const QString when = r.date + (r.version == plugin.version ? QString() : ", " + QObject::tr ("older version"));
    const QString step = testStepText (r.detail.section (';', 0, 0), r.detail.section (';', 1));
    const QString opens = r.openMs > 0 ? QObject::tr (", opens in %1 s").arg (r.openMs / 1000.0, 0, 'f', 1) : QString();   // P1a2
    if (r.state == "ok")
        return QString::fromUtf8 ("✓ ") + QObject::tr ("Test OK%1 (%2)").arg (opens, when);
    if (r.state == "early")                          // sans danger dans le moteur : il attend (closeDelayMs)
        return QString::fromUtf8 ("✓ ") + QObject::tr ("Test OK when open for %1 s or more, crashes when closed earlier%2 (%3)")
                                              .arg (r.detail.section (';', 2), opens, when);
    return QString::fromUtf8 ("⚠ ") + (r.state == "crash" ? QObject::tr ("Test: crashed (%1) (%2)").arg (step, when)
                                       : r.state == "hang" ? QObject::tr ("Test: no answer for 2 min (%1) (%2)").arg (step, when)
                                                           : QObject::tr ("Test: did not open: %1 (%2)").arg (r.detail, when));
}

// --- RC4b3 : plugins qui ne s'ouvrent pas ------------------------------------------------------------
bool forgetCrash (const QString& id)
{
    QFile f (listFile());
    if (! f.open (QIODevice::ReadOnly))
        return false;
    const QByteArray before = f.readAll();
    f.close();
    QByteArray after;
    bool found = false;
    QXmlStreamReader xml (before);
    QXmlStreamWriter w (&after);
    while (! xml.atEnd())
    {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String ("BLACKLISTED")
            && xml.attributes().value ("id") == id)
        {
            found = true;
            xml.skipCurrentElement();
            continue;
        }
        if (xml.tokenType() != QXmlStreamReader::Invalid)
            w.writeCurrentToken (xml);
    }
    if (! found || xml.hasError())
        return false;                                // liste illisible : on n'y touche pas
    QSaveFile out (listFile());
    return out.open (QIODevice::WriteOnly) && out.write (after) == after.size() && out.commit();
}

Info infoOf (const QString& soundFile)
{
    QFile f (soundFile);
    if (! f.open (QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml (&f);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("PLUGIN"))
            return readInfo (xml.attributes());
        if (xml.name() != QLatin1String ("FUZZYPLUGIN"))
            xml.skipCurrentElement();
    }
    return {};
}

QString missingDisk (const QString& path)
{
    const QString name = path.startsWith ("/Volumes/") ? path.section ('/', 2, 2) : QString();
    return name.isEmpty() || QDir ("/Volumes/" + name).exists() ? QString() : name;
}

QString shortFormat (const QString& format) { return format == "AudioUnit" ? QStringLiteral ("AU") : format; }

QStringList cpusOf (const QString& bundle)
{
    // Debut du programme dans Contents/MacOS : un seul processeur, ou une table (« universal »)
    QStringList out;
    const auto files = QDir (bundle + "/Contents/MacOS").entryInfoList (QDir::Files);
    for (const auto& info : files)
    {
        QFile f (info.absoluteFilePath());
        if (! f.open (QIODevice::ReadOnly))
            continue;
        const QByteArray head = f.read (4096);
        if (head.size() < 8)
            continue;
        const auto big = [&head] (qsizetype at) { return at + 4 <= head.size() ? qFromBigEndian<quint32> (head.constData() + at) : 0u; };
        const auto add = [&out] (quint32 type)
        {
            const QString cpu = type == 0x01000007u ? "x86_64" : type == 0x0100000cu ? "arm64" : type == 7u ? "i386" : QString();
            if (! cpu.isEmpty() && ! out.contains (cpu))
                out << cpu;
        };
        const quint32 magic = big (0);
        if (magic == 0xcffaedfeu || magic == 0xcefaedfeu)     // un seul processeur
            add (qFromLittleEndian<quint32> (head.constData() + 4));
        else if (magic == 0xcafebabeu || magic == 0xcafebabfu)   // plusieurs
            for (quint32 i = 0; i < std::min (big (4), 16u); ++i)
                add (big (8 + (qsizetype) i * (magic == 0xcafebabeu ? 20 : 32)));
    }
    return out;
}

static bool wrongCpu (const QString& bundle, const QString& cpu)
{
    const QStringList cpus = cpusOf (bundle);
    return ! cpus.isEmpty() && ! cpus.contains (cpu);
}

static bool samePlugin (const Info& a, const Info& b)
{
    const auto same = [] (const QString& x, const QString& y) { return x.compare (y, Qt::CaseInsensitive) == 0; };
    return same (a.name, b.name) && a.instrument == b.instrument && (a.maker.isEmpty() || b.maker.isEmpty() || same (a.maker, b.maker));
}

QString whyNotOpened (const QString& soundFile, const QString& engineError, const QString& cpu)
{
    const auto tell = [] (const char* text) { return QCoreApplication::translate ("plugins", text); };
    if (! QFile::exists (soundFile))
    {
        const QString disk = missingDisk (soundFile);
        return disk.isEmpty() ? tell ("its settings file was not found: %1").arg (soundFile)
                              : tell ("disk \"%1\" not connected").arg (disk);
    }
    const Info p = infoOf (soundFile);
    const bool path = QDir::isAbsolutePath (p.file);     // (un AU n'a pas de chemin)
    if (p.builtIn())
        return engineError;
    if (p.format == "VST")
        return tell ("VST2: not supported. Use its VST3 or AU version");
    if (path && ! missingDisk (p.file).isEmpty())
        return tell ("disk \"%1\" not connected").arg (missingDisk (p.file));
    const QList<Info> known = load();
    QString here;                                    // version trouvee sur cet ordinateur
    bool listed = false;
    for (const Info& k : known)
        if (k.format == p.format && samePlugin (k, p))
        {
            listed = true;
            if (here.isEmpty() || k.file == p.file)
                here = k.version;
        }
    QString why = engineError;
    if (path && ! QFile::exists (p.file))
        why = tell ("not installed on this computer (%1)").arg (p.file);
    else if (path && wrongCpu (p.file, cpu))
        why = cpusOf (p.file).contains ("arm64") ? tell ("Apple silicon only: this Mac has an Intel processor")
                                                 : tell ("Intel only: this Mac needs its Apple silicon version");
    else if (p.format == "AudioUnit" && ! known.isEmpty() && ! listed)
        why = tell ("not installed on this computer (AU)");
    if (! p.version.isEmpty())                       // choix 2a : la version, seulement dans ce message
        why += "\n" + (! here.isEmpty() && here != p.version ? tell ("Saved with version %1, this computer has %2").arg (p.version, here)
                                                             : tell ("Saved with version %1").arg (p.version));
    return why;
}

Info findElsewhere (const Info& wanted, bool sameFormat, const QString& cpu)
{
    if (wanted.name.isEmpty())
        return {};
    const auto all = load();
    for (const Info& k : all)
        if ((k.format == wanted.format) == sameFormat && k.file != wanted.file && samePlugin (k, wanted) && usable (k)
            && (! QDir::isAbsolutePath (k.file) || (QFile::exists (k.file) && ! wrongCpu (k.file, cpu))))
            return k;
    return {};
}

QString withSettingsOf (const Info& plugin, const QString& soundFile)
{
    QFile in (soundFile);
    if (! in.open (QIODevice::ReadOnly))
        return {};
    QString state;
    QXmlStreamReader xml (&in);
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String ("STATE"))
            state = xml.readElementText();
        else if (xml.name() != QLatin1String ("FUZZYPLUGIN"))
            xml.skipCurrentElement();
    }
    const QString path = newSound (plugin);
    setSyncOn (path, syncOn (soundFile));            // P2 : le meme plugin, ailleurs
    if (path.isEmpty() || state.isEmpty())
        return path;
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly))
        return {};
    QString text = QString::fromUtf8 (f.readAll());
    f.close();
    text.replace ("</FUZZYPLUGIN>", "<STATE>" + state.toHtmlEscaped() + "</STATE></FUZZYPLUGIN>");
    const QByteArray bytes = text.toUtf8();
    return f.open (QIODevice::WriteOnly) && f.write (bytes) == bytes.size() ? path : QString();
}

bool separate() { return QSettings().value ("plugins/separate", false).toBool(); }
void setSeparate (bool on) { QSettings().setValue ("plugins/separate", on); }
QStringList keptInside() { return QSettings().value ("plugins/inside").toStringList(); }
void setKeptInside (const QStringList& names) { QSettings().setValue ("plugins/inside", names); }
bool keepWindows() { return QSettings().value ("plugins/keepWindows", false).toBool(); }
void setKeepWindows (bool on) { QSettings().setValue ("plugins/keepWindows", on); }
bool keysInWindows() { return QSettings().value ("plugins/keysInWindows", false).toBool(); }
void setKeysInWindows (bool on) { QSettings().setValue ("plugins/keysInWindows", on); }
QStringList closedWindows() { return QSettings().value ("plugins/closeWindows").toStringList(); }
void setClosedWindows (const QStringList& names) { QSettings().setValue ("plugins/closeWindows", names); }
QStringList disabled() { return QSettings().value ("plugins/disabled").toStringList(); }
void setDisabled (const QStringList& keys) { QSettings().setValue ("plugins/disabled", keys); }
bool formatOn (const QString& format) { return QSettings().value ("plugins/use" + format, true).toBool(); }
QStringList extraPaths() { return QSettings().value ("plugins/paths").toStringList(); }

QStringList standardPaths()
{
#if defined(Q_OS_MACOS)
    return { "/Library/Audio/Plug-Ins/VST3", QDir::homePath() + "/Library/Audio/Plug-Ins/VST3",
             "/Library/Audio/Plug-Ins/Components (Audio Units)", QDir::homePath() + "/Library/Audio/Plug-Ins/Components (Audio Units)" };
#elif defined(Q_OS_WIN)
    return { "C:/Program Files/Common Files/VST3" };
#else
    return { QDir::homePath() + "/.vst3", "/usr/lib/vst3", "/usr/local/lib/vst3" };
#endif
}

bool usable (const Info& plugin)
{
    return formatOn (plugin.format) && ! disabled().contains (plugin.key());
}
}
