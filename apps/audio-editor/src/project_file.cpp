// Fuzzy Quick Audio Editor — le projet .fuzzy (voir project_file.h). Licence : GPLv3.
#include "project_file.h"
#include "version.h"

#include <fuzzy/effects.h>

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
static QJsonArray effectsToJson (const std::vector<edit::Effect>& list, const edit::Song& s)
{
    QJsonArray all;
    for (const edit::Effect& e : list)
    {
        if (e.isPlugin())                             // AE6a : de quoi le retrouver, et ses reglages
        {
            const auto words = [] (const std::string& t) { return QString::fromStdString (t); };
            all.append (QJsonObject { { "kind", edit::kPlugin }, { "on", e.on }, { "state", e.state != nullptr ? words (*e.state) : QString() },
                                      { "plugin", QJsonObject { { "name", words (e.plug->name) }, { "maker", words (e.plug->maker) }, { "format", words (e.plug->format) }, { "description", words (e.plug->xml) } } } });
            continue;
        }
        const fzfx::Spec* spec = fzfx::find (e.kind);
        if (spec == nullptr) continue;
        QJsonObject values, o { { "kind", QString::fromStdString (e.kind) }, { "on", e.on } };
        for (size_t i = 0; i < std::min (spec->params.size(), e.values.size()); ++i) if (! spec->params[i].place && ! spec->params[i].listening) values[spec->params[i].id] = e.values[i];
        o["values"] = values;
        for (size_t i = 0; i < s.tracks.size(); ++i) if (e.key != 0 && s.tracks[i].id == e.key) o["sidechain"] = (int) i + 1;                // le rang de la piste
        all.append (o);
    }
    return all;
}
static std::vector<edit::Effect> effectsFromJson (const QJsonArray& all, int& id)
{
    std::vector<edit::Effect> list;
    for (const QJsonValue v : all)
    {
        const std::string kind = v["kind"].toString().toStdString();
        if (kind == edit::kPlugin && list.size() < edit::kEffects)
        {
            const QJsonValue p = v["plugin"];
            const auto words = [] (const QJsonValue& x) { return x.toString().toStdString(); };
            edit::Effect e { ++id, kind, {}, v["on"].toBool (true), 0, std::make_shared<const edit::Plug> (edit::Plug { words (p["name"]), words (p["maker"]), words (p["format"]), words (p["description"]) }), nullptr };
            if (const auto s = words (v["state"]); ! s.empty()) e.state = std::make_shared<const std::string> (s);
            list.push_back (e);
            continue;
        }
        const fzfx::Spec* spec = fzfx::find (kind);
        if (spec == nullptr || spec->instrument || list.size() >= edit::kEffects) continue;
        edit::Effect e { ++id, kind, {}, v["on"].toBool (true), std::max (0, v["sidechain"].toInt()), nullptr, nullptr };                 // les pistes relues ont leur rang pour id
        for (const fzfx::Param& p : spec->params) e.values.push_back (std::clamp ((float) v["values"][p.id].toDouble (p.start), 0.0f, 1.0f));
        list.push_back (e);
    }
    return list;
}
static QJsonObject plainSongToJson (const edit::Song&, std::vector<edit::SourcePtr>&);
QJsonObject songToJson (const edit::Song& s, std::vector<edit::SourcePtr>& sources)
{
    QJsonObject o = plainSongToJson (s, sources);
    if (std::abs (s.tempo - 120) > 1e-9) o["tempo"] = s.tempo;
    if (s.time != 0) o["time"] = s.time;
    if (edit::routed (s)) return { { "desk", o } };                                  // AE7b : une 0.13 refuse : elle perdrait les bus et les sorties
    if (edit::hasPlugins (s)) return { { "montage", o } };                           // de meme, une 0.11.0 refuse : elle perdrait les plugins
    return edit::hasEffects (s) ? QJsonObject { { "song", o } } : o;                 // une 0.6.0 n'y trouve rien et refuse : elle perdrait les effets
}
static QJsonObject plainSongToJson (const edit::Song& s, std::vector<edit::SourcePtr>& sources)
{
    Numbers numbers;
    sources.clear();
    if (! s.mixing)
    {
        QJsonObject o = soundToJson (s.tracks.front().sound, sources, numbers);
        if (! s.tracks.front().fx.empty()) o["effects"] = effectsToJson (s.tracks.front().fx, s);
        return o;
    }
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
        if (! t.fx.empty()) o["effects"] = effectsToJson (t.fx, s);
        if (std::any_of (t.sends.begin(), t.sends.end(), [] (float x) { return x > 0; })) { QJsonArray sends; for (float x : t.sends) sends.append (std::round (x * 1e4) / 1e4); o["sends"] = sends; }
        if (t.out != 0) o["out"] = t.out;
        tracks.append (o);
    }
    QJsonObject master { { "volume", s.master } };
    if (! s.masterFx.empty()) master["effects"] = effectsToJson (s.masterFx, s);
    QJsonObject all { { "rate", s.rate() }, { "tracks", tracks }, { "master", master }, { "markers", markersToJson (s.loose) } };
    QJsonArray buses;
    for (const edit::Bus& b : s.buses)
    {
        QJsonObject o { { "volume", b.volume }, { "pan", b.pan } };
        if (! b.name.empty()) o["name"] = QString::fromStdString (b.name);
        if (b.mute) o["mute"] = true;
        if (b.solo) o["solo"] = true;
        if (! b.fx.empty()) o["effects"] = effectsToJson (b.fx, s);
        if (b.out != 0) o["out"] = b.out;
        buses.append (o);
    }
    if (edit::routed (s)) all["buses"] = buses;
    return all;
}
bool empty (const QJsonObject& m) { return m["desk"].isObject() ? empty (m["desk"].toObject()) : m["montage"].isObject() ? empty (m["montage"].toObject()) : m["song"].isObject() ? empty (m["song"].toObject()) : m["pieces"].toArray().isEmpty() && m["tracks"].toArray().isEmpty(); }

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
    if (o["desk"].isObject()) return songFromJson (o["desk"].toObject(), sources, s);
    if (o["montage"].isObject()) return songFromJson (o["montage"].toObject(), sources, s);
    if (o["song"].isObject()) return songFromJson (o["song"].toObject(), sources, s);
    s = {};
    int effect = 0;
    const auto finish = [&] { s.tempo = std::clamp (o["tempo"].toDouble (120), 20.0, 300.0); s.time = std::clamp (o["time"].toInt(), 0, 2); };
    if (! o["tracks"].isArray())
    {
        edit::Sound one;
        if (! soundFromJson (o, sources, one) || one.pieces.empty()) return false;
        s = edit::single (one);
        s.tracks.front().fx = effectsFromJson (o["effects"].toArray(), effect);
        finish();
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
        one.fx = effectsFromJson (t["effects"].toArray(), effect);
        for (size_t b = 0; b < edit::kBuses; ++b) one.sends[b] = std::clamp ((float) t["sends"][(int) b].toDouble(), 0.0f, 1.0f);
        one.out = edit::validOut (t["out"].toInt());
        s.tracks.push_back (std::move (one));
    }
    s.master = std::clamp (o["master"]["volume"].toDouble(), edit::kQuiet, edit::kLoudest);
    s.masterFx = effectsFromJson (o["master"]["effects"].toArray(), effect);
    for (size_t b = 0; b < edit::kBuses; ++b)
    {
        const QJsonValue v = o["buses"][(int) b];
        edit::Bus& one = s.buses[b];
        one.name = v["name"].toString().toStdString();
        one.volume = std::clamp (v["volume"].toDouble(), edit::kQuiet, edit::kLoudest);
        one.pan = std::clamp (v["pan"].toDouble(), -1.0, 1.0);
        one.mute = v["mute"].toBool();
        one.solo = v["solo"].toBool();
        one.fx = effectsFromJson (v["effects"].toArray(), effect);
        one.out = edit::validOut (v["out"].toInt());
    }
    finish();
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
