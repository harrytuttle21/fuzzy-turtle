// Fuzzy Quick Audio Editor — le montage (AE1) : le son est une liste de morceaux, chacun lu dans un fichier jamais modifie. Couper,
// coller, retourner ou regler ne change que cette liste : annuler est immediat. Calculs seuls, sans Qt ni JUCE. Licence : GPLv3.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace edit
{
using Frames = std::int64_t;                          // places et durees, en echantillons

struct Peaks                                          // le plus bas et le plus haut, tous les kBin echantillons
{
    static constexpr int kBin = 256;
    std::vector<float> low[2], high[2];
};
struct Source                                         // un fichier ouvert
{
    std::string original, path;                       // celui de l'utilisateur ; celui qu'on lit (WAV de travail pour un MP3...)
    std::string name;
    Frames frames = 0;
    double rate = 44100;
    int channels = 2;
    bool cutShort = false;                            // le fichier s'arrete avant la fin annoncee (abime ?)
    Peaks peaks;
};
using SourcePtr = std::shared_ptr<const Source>;

enum Curve { smooth = 0, linear = 1, sCurve = 2 };
inline double shape (double x, int curve)
{
    x = std::clamp (x, 0.0, 1.0);
    constexpr double pi = 3.14159265358979323846;
    return curve == linear ? x : curve == sCurve ? 0.5 - 0.5 * std::cos (pi * x) : std::sin (pi / 2 * x);   // smooth : comme DAW Pulses
}
struct Ramp                                           // un fondu, vu d'un morceau : x = (at + step * place) / total
{
    double at = 0, step = 1, total = 1;
    int curve = smooth;
    double value (double place) const { return shape ((at + step * place) / total, curve); }
};

struct Piece
{
    SourcePtr source;                                 // vide : silence
    Frames from = 0, length = 0;
    bool reversed = false;
    bool split = false;                               // l'utilisateur a separe ici (touche S), au debut du morceau
    std::string label;                                // AE2a : nom de la partie qui commence ici (separation, ou tout debut du son)
    double gain = 1;
    std::vector<Ramp> ramps;

    double level (double place) const { double g = gain; for (const Ramp& r : ramps) g *= r.value (place); return g; }
    Frames sourceAt (Frames place) const { return reversed ? from + length - 1 - place : from + place; }
};
using Pieces = std::vector<Piece>;

inline Frames lengthOf (const Pieces& p) { Frames n = 0; for (const Piece& x : p) n += x.length; return n; }

struct Marker { Frames at = 0; std::string name; };    // AE2a : un repere (touche M), qui ne decoupe rien
struct Sound
{
    Pieces pieces;
    double rate = 44100;
    int channels = 2;
    std::vector<Marker> markers;                      // dans l'ordre
    Frames length() const { return lengthOf (pieces); }
};

inline Sound fromSource (const SourcePtr& s)
{
    Piece p;
    p.source = s;
    p.length = s->frames;
    return { { p }, s->rate, s->channels, {} };
}

// ------------------------------------------------------------------------------------------------ couper la liste
inline std::pair<Piece, Piece> halves (const Piece& p, Frames at)
{
    Piece a = p, b = p;
    a.length = at;
    b.length = p.length - at;
    (p.reversed ? a : b).from += p.reversed ? p.length - at : at;
    b.split = false;
    b.label.clear();
    for (Ramp& r : b.ramps) r.at += r.step * (double) at;
    return { a, b };
}
// Une limite de morceau a cette place ; rend le numero du morceau qui commence la
inline size_t boundary (Pieces& list, Frames at)
{
    Frames start = 0;
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (at <= start) return i;
        if (at < start + list[i].length)
        {
            auto [a, b] = halves (list[i], at - start);
            list[i] = std::move (a);
            list.insert (list.begin() + (std::ptrdiff_t) i + 1, std::move (b));
            return i + 1;
        }
        start += list[i].length;
    }
    return list.size();
}
inline Pieces part (Pieces list, Frames a, Frames b)
{
    const size_t first = boundary (list, a), last = boundary (list, b);
    return { list.begin() + (std::ptrdiff_t) first, list.begin() + (std::ptrdiff_t) std::max (first, last) };
}

// ------------------------------------------------------------------------------------------------ les parties, entre deux separations
struct Part { Frames a = 0, b = 0; std::string name; };                // nom vide : « Part 3 »
inline std::vector<Part> parts (const Sound& s)
{
    std::vector<Part> list;
    Frames at = 0;
    for (const Piece& p : s.pieces)
    {
        if (at == 0 || p.split) { if (! list.empty()) list.back().b = at; list.push_back ({ at, at, p.label }); }
        at += p.length;
    }
    if (! list.empty()) list.back().b = at;
    return list;
}
inline std::string nameAt (const Sound& s, Frames at)
{
    std::string name;
    for (const Part& p : parts (s)) if (p.a <= at) name = p.name;
    return name;
}
inline void tidy (Sound& s) { for (size_t i = 1; i < s.pieces.size(); ++i) if (! s.pieces[i].split) s.pieces[i].label.clear(); }

// ------------------------------------------------------------------------------------------------ les gestes
// Pour Copy et Duplicate : la premiere partie, prise en entier, reste une partie la ou on la colle
inline Pieces copy (const Sound& s, Frames a, Frames b)
{
    Pieces p = part (s.pieces, a, b);
    if (a == 0 && ! p.empty())
        if (const auto all = parts (s); ! all.front().name.empty() || (all.size() > 1 && b >= all.front().b)) p.front().split = true;
    return p;
}
inline void insert (Sound& s, Frames at, Pieces what)
{
    if (what.empty()) return;
    const Frames n = lengthOf (what);
    const size_t i = boundary (s.pieces, at);
    if (i == 0 && ! s.pieces.empty())
    {
        Piece& old = s.pieces.front();
        if (what.front().split) old.split = true;     // une partie collee avant la premiere : chacune garde son nom
        else { what.front().label = old.label; old.split = false; }
    }
    s.pieces.insert (s.pieces.begin() + (std::ptrdiff_t) i, what.begin(), what.end());
    for (Marker& m : s.markers) if (m.at >= at) m.at += n;
    tidy (s);
}
inline void remove (Sound& s, Frames a, Frames b)
{
    if (b <= a) return;
    const std::string after = nameAt (s, b);          // la partie dont il restera quelque chose
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    const bool split = first > 0 && s.pieces[first].split;                    // une separation juste avant ce qu'on enleve reste
    s.pieces.erase (s.pieces.begin() + (std::ptrdiff_t) first, s.pieces.begin() + (std::ptrdiff_t) last);
    if (first < s.pieces.size() && (split || first == 0) && ! s.pieces[first].split)
    {
        s.pieces[first].split = split;
        s.pieces[first].label = after;
    }
    std::erase_if (s.markers, [=] (const Marker& m) { return m.at >= a && m.at < b; });                   // 6a : un repere part avec le son
    for (Marker& m : s.markers) if (m.at >= b) m.at -= b - a;
    tidy (s);
}
inline void trim (Sound& s, Frames a, Frames b)
{
    const std::string name = nameAt (s, a);
    s.pieces = part (s.pieces, a, b);
    if (! s.pieces.empty()) { s.pieces[0].split = false; s.pieces[0].label = name; }
    std::erase_if (s.markers, [=] (const Marker& m) { return m.at < a || m.at >= b; });
    for (Marker& m : s.markers) m.at -= a;
}

inline bool split (Sound& s, Frames at)               // faux : rien a separer ici
{
    if (at <= 0 || at >= s.length()) return false;
    Piece& p = s.pieces[boundary (s.pieces, at)];
    if (p.split) return false;
    return p.split = true;
}
inline void unsplit (Sound& s, Frames at)             // 5a : la partie de gauche garde son nom
{
    if (at <= 0 || at >= s.length()) return;
    s.pieces[boundary (s.pieces, at)].split = false;
    tidy (s);
}
inline void moveSplit (Sound& s, Frames from, Frames to)               // entre les deux separations voisines
{
    const auto all = parts (s);
    for (size_t i = 1; i < all.size(); ++i)
        if (all[i].a == from)
        {
            to = std::clamp (to, all[i - 1].a + 1, all[i].b - 1);
            unsplit (s, from);
            Piece& p = s.pieces[boundary (s.pieces, to)];
            p.split = true;
            p.label = all[i].name;
            return;
        }
}
inline void rename (Sound& s, Frames partStart, const std::string& name)
{
    if (partStart < s.length()) s.pieces[boundary (s.pieces, partStart)].label = name;
}
inline bool mark (Sound& s, Frames at, const std::string& name)        // faux : il y en a deja un ici
{
    const auto place = std::lower_bound (s.markers.begin(), s.markers.end(), at, [] (const Marker& m, Frames x) { return m.at < x; });
    if (place != s.markers.end() && place->at == at) return false;
    s.markers.insert (place, { at, name });
    return true;
}
inline void silence (Sound& s, Frames a, Frames b)    // 6a : muet, meme duree
{
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    for (size_t i = first; i < last; ++i)
    {
        Piece quiet;
        quiet.length = s.pieces[i].length;
        quiet.split = s.pieces[i].split;
        quiet.label = s.pieces[i].label;
        s.pieces[i] = quiet;
    }
}
inline void reverse (Sound& s, Frames a, Frames b)
{
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    if (first >= last) return;
    std::vector<bool> marks;                          // les separations se retournent aussi, et les noms suivent leur son
    std::vector<std::string> names;
    Frames at = a;
    for (size_t i = first; i < last; ++i) { marks.push_back (s.pieces[i].split); names.push_back (nameAt (s, at)); at += s.pieces[i].length; }
    std::reverse (s.pieces.begin() + (std::ptrdiff_t) first, s.pieces.begin() + (std::ptrdiff_t) last);
    for (size_t i = first; i < last; ++i)
    {
        Piece& p = s.pieces[i];
        p.reversed = ! p.reversed;
        p.split = marks[i == first ? 0 : last - i];
        p.label = p.split || i == 0 ? names[last - 1 - i] : std::string();
        for (Ramp& r : p.ramps) { r.at += r.step * (double) (p.length - 1); r.step = -r.step; }
    }
    for (Marker& m : s.markers) if (m.at >= a && m.at < b) m.at = a + b - 1 - m.at;
    std::sort (s.markers.begin(), s.markers.end(), [] (const Marker& x, const Marker& y) { return x.at < y.at; });
}
inline void duplicate (Sound& s, Frames a, Frames b) { insert (s, b, copy (s, a, b)); }     // 8a : juste apres, pousse la suite

inline void gain (Sound& s, Frames a, Frames b, double by)
{
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    for (size_t i = first; i < last; ++i) s.pieces[i].gain *= by;
}
inline void fade (Sound& s, Frames a, Frames b, bool out, int curve)
{
    if (b <= a) return;
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    const double total = (double) (b - a);
    Frames at = 0;
    for (size_t i = first; i < last; ++i)
    {
        Ramp r;
        r.total = total;
        r.curve = curve;
        r.at = out ? total - 1 - (double) at : (double) at;
        r.step = out ? -1 : 1;
        s.pieces[i].ramps.push_back (r);
        at += s.pieces[i].length;
    }
}
inline std::vector<Frames> splits (const Sound& s)
{
    std::vector<Frames> list;
    Frames at = 0;
    for (const Piece& p : s.pieces) { if (p.split && at > 0) list.push_back (at); at += p.length; }
    return list;
}
// Entre deux separations (double-clic)
inline std::pair<Frames, Frames> pieceAround (const Sound& s, Frames at)
{
    Frames a = 0, b = s.length();
    for (Frames x : splits (s)) { if (x <= at) a = x; else { b = x; break; } }
    return { a, b };
}

// ------------------------------------------------------------------------------------------------ les raccords, sans clic
constexpr double kJoin = 0.003, kStart = 0.001;       // secondes
inline bool follows (const Piece& a, const Piece& b)  // b continue a : rien a fondre
{
    if (a.source == nullptr && b.source == nullptr) return true;
    return a.source == b.source && a.reversed == b.reversed
        && (a.reversed ? b.from + b.length == a.from : a.from + a.length == b.from)
        && (std::abs (a.level ((double) a.length) - b.level (0)) < 1e-3
            || std::abs (a.level ((double) a.length - 1) - b.level (-1)) < 1e-3);                         // un fondu qui commence ou finit ici
}
inline bool atSourceStart (const Piece& p) { return p.source == nullptr || (p.reversed ? p.from + p.length >= p.source->frames : p.from <= 0); }
inline bool atSourceEnd (const Piece& p) { return p.source == nullptr || (p.reversed ? p.from <= 0 : p.from + p.length >= p.source->frames); }
}
