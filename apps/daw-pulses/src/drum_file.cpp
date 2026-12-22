// Drums 3 : voir drum_file.h.
#include "drum_file.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace drumfile
{
namespace
{
constexpr std::array<int, 16> kNotes { 36, 38, 42, 46, 39, 37, 41, 45, 48, 49, 51, 56, 54, 63, 64, 62 };   // par role fixe
const char* const kParts[3] { "A", "B", "Fill" };
constexpr int kDivision = 480, kRow = kDivision / 4;   // une ligne = une double croche
constexpr int kNameMax = 11;                         // « NOM Fill » : 16 lettres, comme les styles

bool same (const QString& a, const QString& b) { return a.compare (b, Qt::CaseInsensitive) == 0; }
}

int roleOf (const QString& name)
{
    QString key;
    for (const QChar c : name.toLower())
        if (c.isLetter())
            key += c;
    static const QHash<QString, int> roles {
        { "kick", 1 }, { "bassdrum", 1 }, { "bd", 1 }, { "kickdrum", 1 },
        { "snare", 2 }, { "sd", 2 }, { "snaredrum", 2 },
        { "closedhh", 3 }, { "closedhat", 3 }, { "closedhihat", 3 }, { "ch", 3 }, { "chh", 3 }, { "hihat", 3 }, { "hat", 3 }, { "hh", 3 }, { "hhclosed", 3 },
        { "openhh", 4 }, { "openhat", 4 }, { "openhihat", 4 }, { "oh", 4 }, { "ohh", 4 }, { "hhopen", 4 },
        { "clap", 5 }, { "handclap", 5 }, { "cp", 5 },
        { "rim", 6 }, { "rimshot", 6 }, { "sidestick", 6 }, { "rs", 6 },
        { "lowtom", 7 }, { "tomlow", 7 }, { "floortom", 7 }, { "lt", 7 },
        { "midtom", 8 }, { "tommid", 8 }, { "mt", 8 }, { "tom", 8 },
        { "hightom", 9 }, { "tomhigh", 9 }, { "hitom", 9 }, { "ht", 9 },
        { "crash", 10 }, { "cymbal", 10 }, { "ride", 11 }, { "cowbell", 12 },
        { "tambourine", 13 }, { "tamb", 13 }, { "shaker", 13 }, { "maracas", 13 },
        { "congahi", 14 }, { "conga", 14 }, { "bongo", 14 }, { "bongohi", 14 }, { "congalo", 15 }, { "bongolo", 15 }, { "perc", 16 } };
    return roles.value (key, 0);
}

int noteOf (int role) { return role >= 1 && role <= 16 ? kNotes[(size_t) role - 1] : 0; }

int roleOfNote (int note)
{
    switch (note)
    {
        case 35: case 36: return 1;
        case 38: case 40: return 2;
        case 42: case 44: return 3;
        case 46: return 4;
        case 39: return 5;
        case 37: return 6;
        case 41: case 43: return 7;
        case 45: case 47: return 8;
        case 48: case 50: return 9;
        case 49: case 52: case 55: case 57: return 10;
        case 51: case 53: case 59: return 11;
        case 56: return 12;
        case 54: case 69: case 70: case 82: return 13;   // tambourin, cabasa, maracas, shaker
        case 60: case 63: case 65: return 14;            // bongo, conga, timbale : aigu
        case 61: case 64: case 66: return 15;            // grave
        default: return note >= 27 && note <= 87 ? 16 : 0;
    }
}

std::array<int, 16> notesOf (const QStringList& roles)
{
    std::array<int, 16> out {};
    std::vector<int> left (kNotes.begin(), kNotes.end());
    for (int p = 0; p < 16; ++p)
        if (const int n = noteOf (roleOf (roles.value (p))))
        {
            out[(size_t) p] = n;
            left.erase (std::remove (left.begin(), left.end(), n), left.end());
        }
    for (int p = 0; p < 16; ++p)
        if (out[(size_t) p] == 0)
        {
            const int mine = kNotes[(size_t) p];     // sa note habituelle si elle est libre
            const auto at = std::find (left.begin(), left.end(), mine);
            const auto pick = at != left.end() ? at : left.begin();
            out[(size_t) p] = *pick;                 // toujours une : pas plus de pads que de notes
            left.erase (pick);
        }
    return out;
}

std::array<int, 16> follow (const QStringList& before, const QStringList& after)
{
    std::array<int, 16> to {};
    std::array<bool, 16> used {};
    const auto place = [&] (int from, int dest) { to[(size_t) from] = dest + 1; used[(size_t) dest] = true; };
    for (int pass = 0; pass < 2; ++pass)             // le meme nom, puis le meme role fixe (Shaker : Tambourine)
        for (int p = 0; p < 16; ++p)
        {
            const QString name = before.value (p);
            if (to[(size_t) p] != 0 || name.isEmpty())
                continue;
            const auto fits = [&] (int q)
            {
                return ! used[(size_t) q] && (pass == 0 ? same (after.value (q), name) : roleOf (name) > 0 && roleOf (after.value (q)) == roleOf (name));
            };
            if (fits (p))
            {
                place (p, p);
                continue;
            }
            for (int q = 0; q < 16; ++q)
                if (fits (q))
                {
                    place (p, q);
                    break;
                }
        }
    for (int p = 0; p < 16; ++p)                     // sans equivalent : sur place si possible
        if (to[(size_t) p] == 0 && ! used[(size_t) p])
            place (p, p);
    for (int p = 0; p < 16; ++p)
        for (int q = 0; q < 16 && to[(size_t) p] == 0; ++q)
            if (! used[(size_t) q])
                place (p, q);
    return to;
}

// ------------------------------------------------------------------------------ .fzdrum

bool Rhythm::swung() const
{
    for (const Part& part : parts)
        for (const Line& l : part.lines)
            for (const Hit& h : l.hits)
                if (h.offset > 0 && h.step % 2 == 1)
                    return true;
    return false;
}

Rhythm read (const QString& path, QString& error)
{
    Rhythm r;
    r.path = path;
    r.name = QFileInfo (path).completeBaseName().simplified().left (kNameMax).trimmed();
    error.clear();
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly))
    {
        error = QObject::tr ("the file cannot be opened");
        return r;
    }
    const QByteArray data = f.read (1 << 20);
    QJsonParseError e;
    const QJsonObject doc = QJsonDocument::fromJson (data, &e).object();
    if (e.error != QJsonParseError::NoError)
    {
        error = QObject::tr ("line %1: %2").arg (data.left (e.offset).count ('\n') + 1).arg (e.errorString());
        return r;
    }
    if (doc["format"].toString() != "fuzzy-drums")
    {
        error = QObject::tr ("\"format\": \"fuzzy-drums\" is missing");
        return r;
    }
    r.bpm = std::clamp (doc["bpm"].toInt (120), 20, 400);
    bool any = false;
    for (size_t v = 0; v < 3; ++v)
    {
        const QJsonObject o = doc["patterns"].toObject()[kParts[v]].toObject();
        if (o.isEmpty())
            continue;
        Part& part = r.parts[v];
        part.meter = seq::meterNamed (o["signature"].toString (doc["signature"].toString()).toStdString());
        part.length = std::clamp (o["length"].toInt (seq::kMeters[(size_t) part.meter].steps), 1, seq::kMaxRows);
        const QJsonObject lines = o["lines"].toObject();
        for (auto it = lines.begin(); it != lines.end(); ++it)
        {
            Line line { it.key().simplified().left (16).trimmed(), {} };
            for (const auto& value : it->toArray())
            {
                // [pas, force, decalage, duree, demi-tons] ou le pas seul
                const QJsonArray a = value.isArray() ? value.toArray() : QJsonArray { value };
                const int step = a.at (0).toInt() - 1;
                if (step < 0 || step >= part.length)
                    continue;
                line.hits.push_back ({ step, std::clamp (a.at (1).toInt (100), 1, 127),
                                       std::clamp (a.at (2).toInt (0), -seq::kTiming / 2, seq::kTiming / 2),
                                       std::clamp (a.at (3).toInt (1), 1, part.length - step), std::clamp (a.at (4).toInt (0), -48, 48) });
            }
            if (! line.role.isEmpty() && ! line.hits.empty())
                part.lines.push_back (std::move (line));
        }
        any = any || ! part.lines.empty();
    }
    if (r.parts[0].length == 0 || ! any)
        error = QObject::tr ("the pattern A is missing or empty");
    return r;
}

QByteArray toJson (const Rhythm& r)
{
    // Ecrit a la main : une ligne de texte par instrument, facile a lire et a modifier
    const auto quoted = [] (const QString& s)
    {
        const QByteArray a = QJsonDocument (QJsonArray { s }).toJson (QJsonDocument::Compact);
        return a.mid (1, a.size() - 2);
    };
    const int meter = r.parts[0].meter;
    QByteArray out = "{\n  \"format\": \"fuzzy-drums\",\n  \"version\": 1,\n  \"bpm\": " + QByteArray::number (r.bpm)
                   + ",\n  \"signature\": \"" + seq::kMeters[(size_t) meter].name + "\",\n  \"patterns\": {";
    bool first = true;
    for (size_t v = 0; v < 3; ++v)
    {
        const Part& part = r.parts[v];
        if (part.length == 0)
            continue;
        out += QByteArray (first ? "" : ",") + "\n    \"" + kParts[v] + "\": {\n      \"length\": " + QByteArray::number (part.length) + ",\n";
        first = false;
        if (part.meter != meter)
            out += QByteArray ("      \"signature\": \"") + seq::kMeters[(size_t) part.meter].name + "\",\n";
        out += "      \"lines\": {";
        for (size_t i = 0; i < part.lines.size(); ++i)
        {
            out += (i ? ",\n        " : "\n        ") + quoted (part.lines[i].role) + ": [";
            for (size_t k = 0; k < part.lines[i].hits.size(); ++k)
            {
                const Hit& h = part.lines[i].hits[k];
                const std::array<int, 5> all { h.step + 1, h.velocity, h.offset, h.length, h.pitch };
                const int n = h.pitch != 0 ? 5 : h.length != 1 ? 4 : h.offset != 0 ? 3 : 2;
                out += k ? ", [" : "[";
                for (int j = 0; j < n; ++j)
                    out += (j ? ", " : "") + QByteArray::number (all[(size_t) j]);
                out += "]";
            }
            out += "]";
        }
        out += part.lines.empty() ? "}\n    }" : "\n      }\n    }";
    }
    return out + "\n  }\n}\n";
}

std::vector<Rhythm> list (const QString& folder, const QStringList& taken)
{
    std::vector<Rhythm> out;
    QStringList names = taken;
    int seen = 0;
    for (const QFileInfo& f : QDir (folder).entryInfoList ({ "*.fzdrum" }, QDir::Files, QDir::Name | QDir::IgnoreCase))
    {
        if (++seen > 500)
            break;
        QString error;
        Rhythm r = read (f.absoluteFilePath(), error);
        if (! error.isEmpty() || r.name.isEmpty())
            continue;
        const QString base = r.name;                 // un nom deja pris (« Funk ») : « Funk 2 »
        for (int n = 2; names.contains (r.name, Qt::CaseInsensitive); ++n)
        {
            const QString tail = QString (" %1").arg (n);
            r.name = base.left (kNameMax - (int) tail.size()).trimmed() + tail;
        }
        names << r.name;
        out.push_back (std::move (r));
    }
    return out;
}

// ------------------------------------------------------------------------------ patterns

Part fromPattern (const seq::Pattern& p, const QStringList& roles, const std::function<int (int)>& noteOfPad)
{
    Part part;
    part.length = p.length;
    part.meter = p.meter;
    QStringList names;
    for (int pad = 1; pad <= 16; ++pad)
    {
        Line line;
        for (int r = 0; r < p.length; ++r)
            if (const seq::Cell& c = p.rows[(size_t) r][(size_t) pad - 1]; ! c.empty())
                line.hits.push_back ({ r, std::clamp (c.velocity, 1, 127), c.offset, std::clamp (c.length, 1, p.length - r), c.note - noteOfPad (pad) });
        if (line.hits.empty())
            continue;
        const QString base = roles.value (pad - 1).isEmpty() ? QString ("Pad %1").arg (pad) : roles[pad - 1];
        line.role = base;
        for (int n = 2; names.contains (line.role, Qt::CaseInsensitive); ++n)   // deux pads du meme nom
            line.role = QString ("%1 %2").arg (base.left (13)).arg (n);
        names << line.role;
        part.lines.push_back (std::move (line));
    }
    return part;
}

int padIn (const QStringList& roles, const QString& role)
{
    for (int p = 0; p < 16; ++p)
        if (same (roles.value (p), role))
            return p + 1;
    if (const int want = roleOf (role))
        for (int p = 0; p < 16; ++p)
            if (roleOf (roles.value (p)) == want)
                return p + 1;
    if (const int pad = role.startsWith ("Pad ") ? role.mid (4).toInt() : 0; pad >= 1 && pad <= 16)
        return pad;
    return 0;
}

seq::Pattern make (const Part& part, const QStringList& roles, const std::function<int (int)>& noteOfPad, QStringList* absent)
{
    seq::Pattern p;
    p.length = std::max (1, part.length);
    p.meter = part.meter;
    for (const Line& l : part.lines)
    {
        const int pad = padIn (roles, l.role);
        if (pad == 0)
        {
            if (absent && ! absent->contains (l.role))
                *absent << l.role;
            continue;
        }
        for (const Hit& h : l.hits)
            if (seq::Cell& c = p.rows[(size_t) h.step][(size_t) pad - 1]; c.empty() || c.velocity < h.velocity)   // deux lignes, un pad : la plus forte
                c = { std::clamp (noteOfPad (pad) + h.pitch, 0, 127), h.velocity, h.length, h.offset };
    }
    return p;
}

// ------------------------------------------------------------------------------ MIDI

QByteArray toMidi (const seq::Pattern& p, const std::array<int, 16>& notes, const QString& name, double bpm, int shuffle)
{
    struct Event { int tick; bool on; int note, velocity; };
    std::vector<Event> events;
    const int end = p.length * kRow;
    for (int pad = 0; pad < 16; ++pad)
    {
        std::vector<Event> hits;                     // velocity > 0 ; note = duree provisoire dans len
        std::vector<int> len;
        for (int r = 0; r < p.length; ++r)
            if (const seq::Cell& c = p.rows[(size_t) r][(size_t) pad]; ! c.empty())
            {
                const double rows = r + c.offset / (double) seq::kTiming + (r % 2 == 1 ? shuffle / 100.0 * 0.5 : 0.0);   // comme la lecture
                hits.push_back ({ std::clamp ((int) std::lround (rows * kRow), 0, end - 1), true, notes[(size_t) pad], std::clamp (c.velocity, 1, 127) });
                len.push_back (std::max (1, c.length) * kRow);
            }
        for (size_t i = 0; i < hits.size(); ++i)
        {
            int off = std::min (hits[i].tick + len[i], end);
            if (i + 1 < hits.size())
                off = std::min (off, hits[i + 1].tick);
            events.push_back (hits[i]);
            events.push_back ({ std::max (off, hits[i].tick + 1), false, hits[i].note, 0 });
        }
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.tick != b.tick ? a.tick < b.tick : a.on < b.on; });

    QByteArray track;
    const auto vlq = [&track] (quint32 v)
    {
        QByteArray b (1, (char) (v & 0x7F));
        while (v >>= 7)
            b.prepend ((char) ((v & 0x7F) | 0x80));
        track += b;
    };
    const auto be = [] (quint32 v, int n)
    {
        QByteArray b;
        for (int i = n - 1; i >= 0; --i)
            b += (char) (v >> (8 * i) & 0xFF);
        return b;
    };
    const auto meta = [&] (int type, const QByteArray& data)
    {
        track += '\0';                               // au temps 0
        track += (char) 0xFF;
        track += (char) type;
        vlq ((quint32) data.size());
        track += data;
    };
    meta (0x03, name.toUtf8().left (100));
    meta (0x51, be ((quint32) std::lround (60000000.0 / std::clamp (bpm, 20.0, 400.0)), 3));
    const QStringList m = QString (seq::kMeters[(size_t) p.meter].name).split ('/');
    const int den = m.value (1).toInt() == 8 ? 3 : 2;   // puissance de 2 : 4 ou 8
    meta (0x58, QByteArray (1, (char) m.value (0).toInt()) + (char) den + (char) (den == 3 ? 12 : 24) + (char) 8);
    int at = 0;
    for (const Event& e : events)
    {
        vlq ((quint32) (e.tick - at));
        at = e.tick;
        track += (char) (e.on ? 0x99 : 0x89);        // canal 10 : batterie
        track += (char) e.note;
        track += (char) e.velocity;
    }
    vlq ((quint32) (end - at));                      // la fin de piste garde la longueur du pattern
    track += QByteArray ("\xFF\x2F\x00", 3);
    return QByteArray ("MThd") + be (6, 4) + be (0, 2) + be (1, 2) + be (kDivision, 2) + "MTrk" + be ((quint32) track.size(), 4) + track;
}

bool write (const QString& path, const QByteArray& data)
{
    QSaveFile f (path);
    return f.open (QIODevice::WriteOnly) && f.write (data) == data.size() && f.commit();
}
}
