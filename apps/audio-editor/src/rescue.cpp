// Fuzzy Quick Audio Editor — la copie de secours (voir rescue.h). Licence : GPLv3.
#include "rescue.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <map>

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

bool Rescue::write (const edit::Sound& s, const QString& name, int edits)
{
    std::map<const edit::Source*, int> numbers;
    QJsonArray sources, pieces;
    for (const edit::Piece& p : s.pieces)
    {
        int source = -1;
        if (p.source != nullptr)
        {
            const auto [it, fresh] = numbers.try_emplace (p.source.get(), (int) numbers.size());
            source = it->second;
            if (fresh)
                sources.append (QJsonObject { { "original", QString::fromStdString (p.source->original) }, { "path", QString::fromStdString (p.source->path) },
                                              { "name", QString::fromStdString (p.source->name) }, { "frames", (double) p.source->frames } });
        }
        QJsonObject o { { "source", source }, { "from", (double) p.from }, { "length", (double) p.length }, { "gain", p.gain } };
        if (p.reversed) o["reversed"] = true;
        if (p.split) o["split"] = true;
        QJsonArray ramps;
        for (const edit::Ramp& r : p.ramps) ramps.append (QJsonArray { r.at, r.step, r.total, r.curve });
        if (! ramps.isEmpty()) o["ramps"] = ramps;
        pieces.append (o);
    }
    const QDateTime now = QDateTime::currentDateTime();
    QSaveFile f (own + "/rescue.json");
    if (! f.open (QIODevice::WriteOnly)) return false;
    f.write (QJsonDocument (QJsonObject { { "version", 1 }, { "name", name }, { "when", now.toString (Qt::ISODate) }, { "edits", edits },
                                          { "rate", s.rate }, { "channels", s.channels }, { "sources", sources }, { "pieces", pieces } }).toJson());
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
bool Rescue::load (const QString& folder, edit::Sound& s, std::vector<std::shared_ptr<edit::Source>>& sources, QString& name, int& edits)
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
        sources.push_back (one);
    }
    for (const QJsonValue v : o["pieces"].toArray())
    {
        edit::Piece p;
        const int n = v["source"].toInt (-1);
        if (n >= (int) sources.size()) return false;
        if (n >= 0) p.source = sources[(size_t) n];
        p.from = (edit::Frames) v["from"].toDouble();
        p.length = (edit::Frames) v["length"].toDouble();
        p.gain = v["gain"].toDouble (1);
        p.reversed = v["reversed"].toBool();
        p.split = v["split"].toBool();
        if (p.length <= 0 || p.from < 0 || (p.source != nullptr && p.from + p.length > p.source->frames)) return false;
        for (const QJsonValue r : v["ramps"].toArray()) p.ramps.push_back ({ r[0].toDouble(), r[1].toDouble (1), std::max (1.0, r[2].toDouble (1)), r[3].toInt() });
        s.pieces.push_back (p);
    }
    s.rate = o["rate"].toDouble (44100);
    s.channels = o["channels"].toInt (2);
    name = o["name"].toString();
    edits = o["edits"].toInt();
    return ! s.pieces.empty() && s.rate > 0;
}
