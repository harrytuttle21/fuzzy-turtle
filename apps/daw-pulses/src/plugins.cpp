#include "plugins.h"

#include <QDir>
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

QString newSound (const Info& plugin)
{
    const QString dir = QDir::homePath() + "/.config/fuzzy-turtle/plugin-sounds";   // avant le 1er enregistrement du projet
    QDir().mkpath (dir);
    const QString path = dir + "/" + QUuid::createUuid().toString (QUuid::WithoutBraces) + ".fzplugin";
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
