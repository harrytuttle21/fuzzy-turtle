// Fuzzy Quick Audio Editor — le projet .fuzzy (voir project_file.h). Licence : GPLv3.
#include "project_file.h"
#include "version.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <map>

namespace projectfile
{
static QString say (const char* t) { return QCoreApplication::translate ("Project", t); }

using Numbers = std::map<const edit::Source*, int>;
static QJsonArray markersToJson (const std::vector<edit::Marker>& list)
{
    QJsonArray markers;
    for (const edit::Marker& m : list) markers.append (QJsonObject { { "at", (double) m.at }, { "name", QString::fromStdString (m.name) } });
    return markers;
}
static QJsonObject soundToJson (const edit::Sound& s, std::vector<edit::SourcePtr>& sources, Numbers& numbers)
{
    QJsonArray pieces;
    for (const edit::Piece& p : s.pieces)
    {
        int source = -1;
        if (p.source != nullptr)
        {
            const auto [it, fresh] = numbers.try_emplace (p.source.get(), (int) numbers.size());
            source = it->second;
            if (fresh) sources.push_back (p.source);
        }
        QJsonObject o { { "source", source }, { "from", (double) p.from }, { "length", (double) p.length }, { "gain", p.gain } };
        if (p.reversed) o["reversed"] = true;
        if (p.split) o["split"] = true;
        if (! p.mix.plain()) o["mix"] = QJsonArray { p.mix.ll, p.mix.lr, p.mix.rl, p.mix.rr };
        if (! p.label.empty()) o["name"] = QString::fromStdString (p.label);
        QJsonArray ramps;
        for (const edit::Ramp& r : p.ramps) ramps.append (QJsonArray { r.at, r.step, r.total, r.curve });
        if (! ramps.isEmpty()) o["ramps"] = ramps;
        pieces.append (o);
    }
    return { { "rate", s.rate }, { "channels", s.channels }, { "pieces", pieces }, { "markers", markersToJson (s.markers) } };
}
QJsonObject songToJson (const edit::Song& s, std::vector<edit::SourcePtr>& sources)
{
    Numbers numbers;
    sources.clear();
    if (! s.mixing) return soundToJson (s.tracks.front().sound, sources, numbers);
    QJsonArray tracks;
    for (const edit::Track& t : s.tracks)
    {
        QJsonObject o = soundToJson (t.sound, sources, numbers);
        o.remove ("markers");
        o.remove ("rate");
        o["name"] = QString::fromStdString (t.name);
        o["color"] = t.color;
        o["volume"] = t.volume;
        o["pan"] = t.pan;
        if (t.mute) o["mute"] = true;
        if (t.solo) o["solo"] = true;
        tracks.append (o);
    }
    return { { "rate", s.rate() }, { "tracks", tracks }, { "master", QJsonObject { { "volume", s.master } } }, { "markers", markersToJson (s.loose) } };
}
bool empty (const QJsonObject& m) { return m["pieces"].toArray().isEmpty() && m["tracks"].toArray().isEmpty(); }

static bool soundFromJson (const QJsonObject& o, const std::vector<edit::SourcePtr>& sources, edit::Sound& s)
{
    s = {};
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
        if (const QJsonArray m = v["mix"].toArray(); m.size() == 4)
            p.mix = { (float) m[0].toDouble(), (float) m[1].toDouble(), (float) m[2].toDouble(), (float) m[3].toDouble() };
        p.label = v["name"].toString().toStdString();
        if (p.length <= 0 || p.from < 0) return false;
        for (const QJsonValue r : v["ramps"].toArray())
            p.ramps.push_back ({ r[0].toDouble(), r[1].toDouble (1), std::max (1.0, r[2].toDouble (1)), r[3].toInt() });
        s.pieces.push_back (p);
    }
    s.rate = o["rate"].toDouble (44100);
    s.channels = o["channels"].toInt (2) > 1 ? 2 : 1;
    for (const QJsonValue v : o["markers"].toArray())
        edit::mark (s, std::clamp<edit::Frames> ((edit::Frames) v["at"].toDouble(), 0, s.length()), v["name"].toString().toStdString());
    return s.rate > 0;
}
bool songFromJson (const QJsonObject& o, const std::vector<edit::SourcePtr>& sources, edit::Song& s)
{
    s = {};
    if (! o["tracks"].isArray())
    {
        edit::Sound one;
        if (! soundFromJson (o, sources, one) || one.pieces.empty()) return false;
        s = edit::single (one);
        return true;
    }
    s.mixing = true;
    int id = 0;
    for (const QJsonValue v : o["tracks"].toArray())
    {
        QJsonObject t = v.toObject();
        t["rate"] = o["rate"];
        edit::Track one;
        if (! soundFromJson (t, sources, one.sound)) return false;
        one.id = ++id;
        one.name = t["name"].toString().toStdString();
        one.color = std::max (0, t["color"].toInt());
        one.volume = std::clamp (t["volume"].toDouble(), edit::kQuiet, edit::kLoudest);
        one.pan = std::clamp (t["pan"].toDouble(), -1.0, 1.0);
        one.mute = t["mute"].toBool();
        one.solo = t["solo"].toBool();
        s.tracks.push_back (std::move (one));
    }
    s.master = std::clamp (o["master"]["volume"].toDouble(), edit::kQuiet, edit::kLoudest);
    edit::Sound marks;
    for (const QJsonValue v : o["markers"].toArray()) edit::mark (marks, std::max<edit::Frames> (0, (edit::Frames) v["at"].toDouble()), v["name"].toString().toStdString());
    s.loose = marks.markers;
    return ! s.tracks.empty() && (int) s.tracks.size() <= edit::kTracks;
}

QString folderOf (const QString& path)
{
    const QFileInfo f (path);
    return f.fileName() == "project.json" ? f.absolutePath() : f.absoluteFilePath();
}
bool isProject (const QString& path) { return QFileInfo (path).fileName() == "project.json" || (QFileInfo (path).isDir() && QFile::exists (path + "/project.json")); }

static QJsonObject readFile (const QString& folder)
{
    QFile f (folder + "/project.json");
    return f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
}
QString kindOf (const QString& folder)
{
    if (! QFile::exists (folder + "/project.json")) return {};
    const QString k = readFile (folder)["format"].toString();
    return k.isEmpty() ? "?" : k;
}

QString load (const QString& folder, Loaded& l)
{
    l = {};
    l.data = readFile (folder);
    const QString kind = l.data["format"].toString();
    if (kind == "fuzzy-proto") return say ("this is a DAW Pulses project, open it with DAW Pulses");
    if (kind != "fuzzy-project") return say ("this is not a Fuzzy project, or it is damaged");
    if (l.data["version"].toInt (1) > 1) return say ("it was made with a newer version of the app");
    l.montage = l.data["apps"].toObject()["audioEditor"].toObject();
    if (empty (l.montage)) return say ("it holds nothing for the Quick Audio Editor");
    std::map<QString, QJsonObject> all;
    for (const QJsonValue m : l.data["media"].toArray()) all[m["id"].toString()] = m.toObject();
    for (const QJsonValue used : l.montage["sources"].toArray())
    {
        const auto it = all.find (used["media"].toString());
        if (it == all.end()) return say ("it is damaged");
        const QJsonObject& m = it->second;
        l.media.push_back ({ QDir::cleanPath (QDir (folder).absoluteFilePath (m["path"].toString())), m["sha256"].toString(),
                             (qint64) m["size"].toDouble(), (edit::Frames) used["frames"].toDouble(), m["sampleRate"].toDouble(), used["rate"].toDouble() });
    }
    return {};
}

QString save (const QString& folder, QJsonObject& data, const edit::Song& s, const std::function<QString (const QString&)>& hash, const std::map<QString, QString>& moved)
{
    if (! QDir().mkpath (folder)) return say ("cannot create the folder");
    const QString now = QDateTime::currentDateTimeUtc().toString (Qt::ISODate), me = "fuzzy-audio-editor/" + editorVersion();
    std::vector<edit::SourcePtr> used;
    QJsonObject montage = songToJson (s, used), apps = data["apps"].toObject(), meta = data["meta"].toObject(), timing = data["timing"].toObject();
    // Nos sons d'avant laissent leur place ; ceux des autres applis restent
    std::vector<QString> before;
    for (const QJsonValue o : apps["audioEditor"].toObject()["sources"].toArray()) before.push_back (o["media"].toString());
    QJsonArray media, sources;
    int number = 0;
    for (const QJsonValue m : data["media"].toArray())
    {
        const QString id = m["id"].toString();
        if (std::find (before.begin(), before.end(), id) != before.end()) continue;
        media.append (m);
        if (id.startsWith ("ae")) number = std::max (number, id.mid (2).toInt());
    }
    for (const auto& one : used)
    {
        const QString first = QString::fromStdString (one->original), path = moved.count (first) > 0 ? moved.at (first) : first, inside = QDir (folder).relativeFilePath (path), id = "ae" + QString::number (++number);
        const bool ours = ! inside.startsWith ("..") && ! QDir::isAbsolutePath (inside);
        media.append (QJsonObject { { "id", id }, { "kind", "audio" }, { "path", ours ? inside : path }, { "embedded", ours }, { "sha256", hash (first) },
                                    { "size", (double) QFileInfo (path).size() }, { "duration", (double) one->frames / one->rate },
                                    { "sampleRate", one->nativeRate > 0 ? one->nativeRate : one->rate }, { "channels", one->channels } });
        QJsonObject used_ { { "media", id }, { "frames", (double) one->frames } };
        if (one->nativeRate > 0 && std::abs (one->nativeRate - one->rate) > 0.5) used_["rate"] = one->rate;           // converti pour ce montage
        sources.append (used_);
    }
    montage["sources"] = sources;
    apps["audioEditor"] = montage;
    if (meta["id"].toString().isEmpty()) { meta["id"] = QUuid::createUuid().toString (QUuid::WithoutBraces); meta["created"] = now; meta["createdBy"] = me; }
    meta["title"] = QFileInfo (folder).completeBaseName();
    meta["modified"] = now;
    meta["modifiedBy"] = me;
    if (! timing.contains ("sampleRate")) timing["sampleRate"] = s.rate();
    QJsonObject d = data;
    d["format"] = "fuzzy-project";
    d["version"] = 1;
    d["meta"] = meta;
    d["timing"] = timing;
    d["media"] = media;
    d["apps"] = apps;
    const QString file = folder + "/project.json";
    if (QFile::exists (file)) { QFile::remove (folder + "/project.bak.json"); QFile::copy (file, folder + "/project.bak.json"); }
    QSaveFile out (file);                             // tout, ou rien
    if (! out.open (QIODevice::WriteOnly) || out.write (QJsonDocument (d).toJson()) < 0 || ! out.commit()) return say ("cannot write in the folder: is the disk full?");
    data = d;
    return {};
}

QString findNear (const Media& m, const QString& folder)
{
    const QString name = QFileInfo (m.path).fileName();
    const auto good = [&] (const QString& dir) { const QFileInfo f (dir + "/" + name); return f.isFile() && f.size() == m.size; };
    const QString up = QFileInfo (folder).absolutePath();
    for (const QString& d : { folder, up }) if (good (d)) return d + "/" + name;
    for (const QFileInfo& d : QDir (up).entryInfoList (QDir::Dirs | QDir::NoDotAndDotDot)) if (good (d.absoluteFilePath())) return d.absoluteFilePath() + "/" + name;
    return {};
}

std::string sha256 (const std::string& file, std::string& result, const std::function<bool (double)>& goOn)
{
    QFile f (QString::fromStdString (file));
    if (! f.open (QIODevice::ReadOnly)) return "cannot read " + file;
    QCryptographicHash h (QCryptographicHash::Sha256);
    for (;;)
    {
        const QByteArray block = f.read (4 << 20);
        if (block.isEmpty()) break;
        h.addData (block);
        if (! goOn (f.size() > 0 ? (double) f.pos() / (double) f.size() : 0)) return "stopped";
    }
    if (! f.atEnd()) return "cannot read " + file;
    result = h.result().toHex().toStdString();
    return {};
}
}
