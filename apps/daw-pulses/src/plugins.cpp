#include "plugins.h"

#include <QDir>
#include <QSettings>
#include <QFile>
#include <QHash>
#include <QUuid>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace plugins
{
QString listFile()
{
    return QDir::homePath() + "/.config/fuzzy-turtle/plugins.xml";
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
        if (xml.name() != QLatin1String ("PLUGIN"))
        {
            xml.skipCurrentElement();
            continue;
        }
        const auto a = xml.attributes();
        Info info;
        info.name = a.value ("name").toString();
        info.maker = a.value ("manufacturer").toString();
        info.format = a.value ("format").toString();
        info.category = a.value ("category").toString();
        info.file = a.value ("file").toString();
        info.instrument = a.value ("isInstrument").toString() == "1";
        QXmlStreamWriter w (&info.xml);              // l'element tel quel (pour recreer le plugin)
        w.writeStartElement ("PLUGIN");
        for (const auto& attr : a)
            w.writeAttribute (attr.qualifiedName().toString(), attr.value().toString());
        w.writeEndElement();
        out << info;
        xml.skipCurrentElement();
    }
    std::sort (out.begin(), out.end(), [] (const Info& x, const Info& y) { return x.name.compare (y.name, Qt::CaseInsensitive) < 0; });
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

QString nameOf (const QString& soundFile)
{
    static QHash<QString, QString> cache;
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

QStringList disabled() { return QSettings().value ("plugins/disabled").toStringList(); }
void setDisabled (const QStringList& keys) { QSettings().setValue ("plugins/disabled", keys); }
bool formatOn (const QString& format) { return QSettings().value ("plugins/use" + format, true).toBool(); }
QStringList extraPaths() { return QSettings().value ("plugins/paths").toStringList(); }

QStringList standardPaths()
{
#if defined(Q_OS_MAC)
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
