// Fuzzy Quick Audio Editor — la copie de secours (voir rescue.h). Licence : GPLv3.
#include "rescue.h"
#include "project_file.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>


QString Rescue::root() { return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/rescue"; }

Rescue::Rescue() : own (root() + "/" + QUuid::createUuid().toString (QUuid::WithoutBraces))
{
    QDir().mkpath (own);
    lock = std::make_unique<QLockFile> (own + "/lock");
    lock->setStaleLockTime (0);                       // tenu tant que l'appli tourne ; libre des qu'elle est morte
    lock->tryLock (0);
}
Rescue::~Rescue()
{
    lock->unlock();
    discard (own);
    for (const QString& f : adopted) discard (f);
}
QString Rescue::workFile() { return own + QString ("/work %1.wav").arg (++files); }
void Rescue::discard (const QString& folder) { if (folder.startsWith (root() + "/")) QDir (folder).removeRecursively(); }
void Rescue::adopt (const QString& folder) { if (! adopted.contains (folder)) adopted << folder; }
void Rescue::clear()
{
    QFile::remove (own + "/rescue.json");
    for (const QString& f : adopted) QFile::remove (f + "/rescue.json");      // ses WAV de travail servent encore
    last = {};
}

bool Rescue::write (const edit::Sound& s, const QString& name, int edits, const QString& project)
{
    std::vector<edit::SourcePtr> used;
    QJsonObject o = projectfile::soundToJson (s, used);
    QJsonArray sources;
    for (const auto& one : used)
        sources.append (QJsonObject { { "original", QString::fromStdString (one->original) }, { "path", QString::fromStdString (one->path) },
                                      { "name", QString::fromStdString (one->name) }, { "frames", (double) one->frames }, { "nativeRate", one->nativeRate } });
    const QDateTime now = QDateTime::currentDateTime();
    QSaveFile f (own + "/rescue.json");
    if (! f.open (QIODevice::WriteOnly)) return false;
    o["version"] = 1;
    o["name"] = name;
    o["when"] = now.toString (Qt::ISODate);
    o["edits"] = edits;
    o["sources"] = sources;
    if (! project.isEmpty()) o["project"] = project;
    f.write (QJsonDocument (o).toJson());
    if (! f.commit()) return false;
    for (const QString& old : adopted) QFile::remove (old + "/rescue.json");  // la notre la remplace
    last = now;
    return true;
}

static QJsonObject readFile (const QString& folder)
{
    QFile f (folder + "/rescue.json");
    return f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
}
std::vector<Rescue::Found> Rescue::found() const
{
    std::vector<Found> list;
    for (const QFileInfo& d : QDir (root()).entryInfoList (QDir::Dirs | QDir::NoDotAndDotDot))
    {
        const QString folder = root() + "/" + d.fileName();
        if (folder == own || adopted.contains (folder)) continue;
        QLockFile other (folder + "/lock");
        other.setStaleLockTime (0);
        if (! other.tryLock (0)) continue;            // une autre fenetre de l'appli, encore ouverte
        other.unlock();
        const QJsonObject o = readFile (folder);
        if (o["pieces"].toArray().isEmpty()) { discard (folder); continue; }                  // rien a sauver
        list.push_back ({ folder, o["name"].toString(), QDateTime::fromString (o["when"].toString(), Qt::ISODate), o["edits"].toInt() });
    }
    std::sort (list.begin(), list.end(), [] (const Found& a, const Found& b) { return a.when > b.when; });
    return list;
}
bool Rescue::load (const QString& folder, edit::Sound& s, std::vector<std::shared_ptr<edit::Source>>& sources, QString& name, int& edits, QString& project)
{
    const QJsonObject o = readFile (folder);
    sources.clear();
    s = {};
    for (const QJsonValue v : o["sources"].toArray())
    {
        auto one = std::make_shared<edit::Source>();
        one->original = v["original"].toString().toStdString();
        one->path = v["path"].toString().toStdString();
        one->name = v["name"].toString().toStdString();
        one->frames = (edit::Frames) v["frames"].toDouble();
        one->nativeRate = v["nativeRate"].toDouble();
        sources.push_back (one);
    }
    name = o["name"].toString();
    edits = o["edits"].toInt();
    project = o["project"].toString();
    return projectfile::soundFromJson (o, { sources.begin(), sources.end() }, s);
}
