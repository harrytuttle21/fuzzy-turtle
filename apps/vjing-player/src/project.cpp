// Fuzzy VJing Player — voir project.h. Licence : GPLv3.
#include "project.h"
#include "bank.h"
#include "version.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUuid>

namespace project
{
static QString say (const char* t) { return QCoreApplication::translate ("Project", t); }
static QJsonObject readFile (const QString& file)
{
    QFile f (file);
    return f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
}
static bool writeFile (const QString& file, const QJsonObject& o)      // tout, ou rien
{
    QSaveFile f (file);
    const QByteArray text = QJsonDocument (o).toJson();
    return f.open (QIODevice::WriteOnly) && f.write (text) == text.size() && f.commit();
}

QString folderOf (const QString& path)
{
    const QFileInfo f (path);
    return QDir::cleanPath (f.fileName() == "project.json" ? f.absolutePath() : f.absoluteFilePath());
}
bool isProject (const QString& path) { return QFileInfo (path).fileName() == "project.json" || (QFileInfo (path).isDir() && QFile::exists (path + "/project.json")); }
QString kindOf (const QString& folder)
{
    if (! QFile::exists (folder + "/project.json")) return {};
    const QString k = readFile (folder + "/project.json")["format"].toString();
    return k.isEmpty() ? "?" : k;
}

QString load (const QString& folder, QJsonObject& state)
{
    const QJsonObject data = readFile (folder + "/project.json");
    const QString kind = data["format"].toString();
    if (kind == "fuzzy-proto") return say ("this is a DAW Pulses project, open it with DAW Pulses");
    if (kind != "fuzzy-project") return say ("this is not a Fuzzy project, or it is damaged");
    const QJsonObject apps = data["apps"].toObject();
    if (! apps.contains ("vjing")) return say ("it holds nothing for the VJing Player");
    QJsonObject s = apps["vjing"].toObject();
    if (data["version"].toInt (1) > 1 || s["version"].toInt (1) > 1) return say ("it was made with a newer version of the app");
    QHash<QString, QJsonObject> media;
    for (const QJsonValue m : data["media"].toArray()) media[m["id"].toString()] = m.toObject();
    QJsonArray banks;
    for (const QJsonValue b : s["banks"].toArray())
    {
        QJsonObject bank = b.toObject();
        QJsonArray list;
        for (const QJsonValue v : bank["slots"].toArray())
        {
            QJsonObject one = v.toObject();
            if (one.contains ("shape") || one.contains ("text") || one.contains ("camera")) { list.append (one); continue; }       // une forme, un texte, une webcam : pas de fichier
            const QJsonObject m = media.value (one.take ("media").toString());
            if (m["path"].toString().isEmpty()) continue;
            one["path"] = QDir::cleanPath (QDir (folder).absoluteFilePath (m["path"].toString()));
            one["size"] = m["size"];
            if (const QString copy = m["optimized"].toString(); ! copy.isEmpty()) one["optimized"] = QDir::cleanPath (QDir (folder).absoluteFilePath (copy));
            list.append (one);
        }
        bank["slots"] = list;
        banks.append (bank);
    }
    s["banks"] = banks;
    if (const double t = data["timing"].toObject()["tempo"].toDouble(); t > 0) s["tempo"] = t;
    state = s;
    return {};
}

// Relatif au projet si le fichier est dedans
static std::pair<QString, bool> placed (const QString& folder, const QString& path)
{
    const QString inside = QDir (folder).relativeFilePath (path);
    const bool ours = ! inside.startsWith ("..") && ! QDir::isAbsolutePath (inside);
    return { ours ? inside : path, ours };
}
QString save (const QString& folder, const QJsonObject& state, bool fresh)
{
    if (! QDir().mkpath (folder)) return say ("cannot create the folder");
    const QString file = folder + "/project.json", now = QDateTime::currentDateTimeUtc().toString (Qt::ISODate), me = "fuzzy-vjing-player/" + vjVersion();
    QJsonObject data = readFile (file), meta = fresh ? QJsonObject() : data["meta"].toObject(), timing = data["timing"].toObject(), apps = data["apps"].toObject();
    QJsonObject mine = state;
    QJsonArray media, banks;
    for (const QJsonValue m : data["media"].toArray()) if (! m["id"].toString().startsWith ("vj")) media.append (m);     // ceux des autres applis
    QHash<QString, QString> ids;
    for (const QJsonValue b : state["banks"].toArray())
    {
        QJsonObject bank = b.toObject();
        QJsonArray list;
        for (const QJsonValue v : bank["slots"].toArray())
        {
            QJsonObject one = v.toObject();
            if (one.contains ("shape") || one.contains ("text") || one.contains ("camera")) { list.append (one); continue; }
            const QString path = one.take ("path").toString();
            const double size = one.take ("size").toDouble();
            const QString copy = one.take ("optimized").toString();
            QString& id = ids[path];
            if (id.isEmpty())
            {
                id = "vj" + QString::number (ids.size());
                const auto [stored, ours] = placed (folder, path);
                QJsonObject m { { "id", id }, { "kind", Bank::isPicture (path) ? "image" : "video" }, { "path", stored }, { "embedded", ours }, { "size", size } };
                if (! copy.isEmpty()) m["optimized"] = placed (folder, copy).first;
                media.append (m);
            }
            one["media"] = id;
            list.append (one);
        }
        bank["slots"] = list;
        banks.append (bank);
    }
    mine["banks"] = banks;
    mine["version"] = 1;
    timing["tempo"] = mine.take ("tempo");
    apps["vjing"] = mine;
    if (meta["id"].toString().isEmpty()) { meta["id"] = QUuid::createUuid().toString (QUuid::WithoutBraces); meta["created"] = now; meta["createdBy"] = me; }
    meta["title"] = QFileInfo (folder).completeBaseName();
    meta["modified"] = now;
    meta["modifiedBy"] = me;
    data["format"] = "fuzzy-project";
    data["version"] = 1;
    data["meta"] = meta;
    data["timing"] = timing;
    data["media"] = media;
    data["apps"] = apps;
    if (QFile::exists (file)) { QFile::remove (folder + "/project.bak.json"); QFile::copy (file, folder + "/project.bak.json"); }
    return writeFile (file, data) ? QString() : say ("cannot write in the folder: is the disk full?");
}

QStringList nearby (const QString& folder)
{
    if (folder.isEmpty()) return {};
    const QString up = QFileInfo (folder).absolutePath();
    QStringList l { folder + "/media/video", folder + "/media/images", folder, up };
    for (const QFileInfo& d : QDir (up).entryInfoList (QDir::Dirs | QDir::NoDotAndDotDot)) if (l.size() < 60) l << d.absoluteFilePath();
    return l;
}
QStringList filesOf (const QJsonObject& state)
{
    QStringList l;
    for (const QJsonValue b : state["banks"].toArray())
        for (const QJsonValue v : b["slots"].toArray())
            for (const char* k : { "path", "optimized" })
                if (const QString p = v[k].toString(); ! p.isEmpty() && ! l.contains (p)) l << p;
    return l;
}
QStringList copiesOf (const QJsonObject& state)
{
    QStringList l;
    for (const QJsonValue b : state["banks"].toArray())
        for (const QJsonValue v : b["slots"].toArray())
            if (const QString p = v["optimized"].toString(); ! p.isEmpty() && ! l.contains (p)) l << p;
    return l;
}
QString copyFor (const QString& folder, const QString& video, const QStringList& taken)
{
    for (int k = 1; ; ++k)
        if (const QString f = folder + "/optimized/" + QFileInfo (video).completeBaseName() + (k > 1 ? " " + QString::number (k) : QString()) + ".mov"; ! QFile::exists (f) && ! taken.contains (f))
            return f;
}
QStringList unusedCopies (const QString& folder, const QJsonObject& state)
{
    QStringList used = copiesOf (state), l;
    QJsonObject onDisk;
    if (! load (folder, onDisk).isEmpty()) return {}; // projet illisible : ne rien effacer
    used += copiesOf (onDisk);
    for (const QFileInfo& f : QDir (folder + "/optimized").entryInfoList ({ "*.mov", "*.mov.part" }, QDir::Files)) if (! used.contains (f.absoluteFilePath())) l << f.absoluteFilePath();
    return l;
}

// Meme taille, meme debut, meme fin : deja copie
static bool same (const QString& a, const QString& b)
{
    QFile x (a), y (b);
    if (! x.open (QIODevice::ReadOnly) || ! y.open (QIODevice::ReadOnly) || x.size() != y.size()) return false;
    if (x.read (1 << 20) != y.read (1 << 20)) return false;
    const qint64 end = std::max<qint64> (0, x.size() - (1 << 20));
    return x.seek (end) && y.seek (end) && x.readAll() == y.readAll();
}
void Copy::run()
{
    QStringList made;
    const auto giveUp = [&] (const QString& why) { for (const QString& f : made) QFile::remove (f); moved.clear(); error = why; };
    QHash<QString, QString> to;
    qint64 need = 0;
    total = 0;
    for (const QString& f : from)
    {
        const QFileInfo i (f);
        if (! i.isFile() || ! QDir (folder).relativeFilePath (f).startsWith ("..")) continue;     // absent, ou deja dans le projet
        const QString dir = folder + (optimized.contains (f) ? "/optimized" : Bank::isPicture (f) ? "/media/images" : "/media/video");
        QString target;
        bool there = false;
        for (int k = 1; ; ++k)                        // deux videos du meme nom : « NOM 2 »
        {
            target = dir + "/" + i.completeBaseName() + (k > 1 ? " " + QString::number (k) : QString()) + "." + i.suffix();
            if (to.values().contains (target)) continue;
            if (! QFile::exists (target)) break;
            if (same (f, target)) { there = true; break; }
        }
        to[f] = target;
        if (there) moved[f] = target;
        else { need += i.size(); total += i.size(); }
    }
    if (! QDir().mkpath (folder + "/media/video") || ! QDir().mkpath (folder + "/media/images") || (! optimized.isEmpty() && ! QDir().mkpath (folder + "/optimized"))) return giveUp (say ("cannot create the folder"));
    if (const QStorageInfo disk (folder); disk.isValid() && disk.bytesAvailable() < need + (200 << 20))
        return giveUp (say ("not enough room on the disk: %1 GB needed").arg (double (need) / 1e9, 0, 'f', 1));
    for (const QString& f : from)
    {
        if (! to.contains (f) || moved.contains (f)) continue;
        const QString target = to[f], part = target + ".part";
        QFile in (f), out (part);
        if (! in.open (QIODevice::ReadOnly) || ! out.open (QIODevice::WriteOnly)) return giveUp (say ("cannot copy “%1”").arg (QFileInfo (f).fileName()));
        for (;;)
        {
            const QByteArray block = in.read (4 << 20);
            if (block.isEmpty()) break;
            if (stop || out.write (block) != block.size()) { out.close(); QFile::remove (part); return giveUp (stop ? "stopped" : say ("the disk is full")); }
            done += block.size();
        }
        out.close();
        if (! in.atEnd() || out.size() != in.size() || ! QFile::rename (part, target)) { QFile::remove (part); return giveUp (say ("cannot copy “%1”").arg (QFileInfo (f).fileName())); }
        made << target;
        moved[f] = target;
    }
}

QString sessionFile() { return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/session.json"; }
bool writeSession (const QJsonObject& state, const QString& folder, bool unsaved)
{
    QDir().mkpath (QFileInfo (sessionFile()).absolutePath());
    return writeFile (sessionFile(), { { "version", 1 }, { "state", state }, { "project", folder }, { "unsaved", unsaved } });
}
bool readSession (QJsonObject& state, QString& folder, bool& unsaved)
{
    const QJsonObject o = readFile (sessionFile());
    if (! o.contains ("state")) return false;
    state = o["state"].toObject();
    folder = o["project"].toString();
    unsaved = o["unsaved"].toBool();
    return true;
}
}
