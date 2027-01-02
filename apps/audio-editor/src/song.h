// Fuzzy Quick Audio Editor — AE4b1 : plusieurs pistes. Une seule : tout marche comme avant. Des qu'on ajoute une piste (`mixing`),
// rien ne bouge plus quand on efface : il reste un vide (6a), et ce qu'on colle ou depose recouvre (7a). « All Tracks » : toutes les
// pistes au meme endroit, et la suite se rapproche. Calculs seuls, sans Qt ni JUCE. Licence : GPLv3.
#pragma once
#include "edit.h"

#include <array>
#include <functional>

namespace edit
{
constexpr int kTracks = 16;
constexpr double kQuiet = -60, kLoudest = 6;          // dB ; kQuiet : silence
constexpr size_t kEffects = 4;                        // par piste, par bus, et sur le Master
constexpr size_t kBuses = 4;                          // AE7b
// La sortie d'une piste ou d'un bus : 0 : le Master ; 1 : 1-2 seulement, 2 : 3-4 seulement... ; kBoth + 2 : le Master et 3-4
constexpr int kPairs = 4, kBoth = 100;
inline int validOut (int out) { const int p = out % kBoth; return out < 0 || out > kBoth + kPairs || p < 1 || p > kPairs ? 0 : out; }
inline std::string busTitle (const std::string& name, size_t b) { return name.empty() ? "Bus " + std::to_string (b + 1) : name; }
inline int pairOf (int out) { return out % kBoth - 1; }                 // -1 : aucune autre que celle du Master
struct Plug { std::string name, maker, format, xml; };  // AE6a : un plugin VST3 ou AU ; xml : de quoi le retrouver (JUCE)
inline const char* const kPlugin = "plugin";
struct Effect                                         // AE4c : un effet Fuzzy, et ses reglages ; ou un plugin (kind : kPlugin)
{
    int id = 0;                                       // le meme tant que l'effet existe
    std::string kind;                                 // « fuzzy.reverb »
    std::vector<float> values;
    bool on = true;
    int key = 0;                                      // Compressor, side-chain : la piste qui commande (son id), 0 : aucune
    std::shared_ptr<const Plug> plug;                 // AE6a
    std::shared_ptr<const std::string> state;         // ses reglages, en texte : ceux de la derniere fois qu'on les lui a demandes
    bool isPlugin() const { return plug != nullptr; }
    bool operator== (const Effect&) const = default;
};
struct Track
{
    int id = 0;                                       // le meme tant que la piste existe
    std::string name;
    int color = 0;
    Sound sound;
    double volume = 0, pan = 0;                       // dB ; -1 a gauche, 1 a droite
    bool mute = false, solo = false;
    std::vector<Effect> fx;                           // dans l'ordre
    std::array<float, kBuses> sends {};               // vers les bus, de 0 a 1, apres ses effets, son volume et son pan
    int out = 0;
};
struct Bus                                            // AE7b : recoit un peu de chaque piste ; ses effets, puis volume et pan, puis le Master
{
    std::string name;                                 // vide : « Bus 1 »
    double volume = 0, pan = 0;
    bool mute = false, solo = false;
    std::vector<Effect> fx;
    int out = 0;
    bool operator== (const Bus& b) const { return name == b.name && std::abs (volume - b.volume) < 1e-9 && std::abs (pan - b.pan) < 1e-9 && mute == b.mute && solo == b.solo && fx == b.fx && out == b.out; }
};
struct Song
{
    std::vector<Track> tracks;                        // jamais vide
    bool mixing = false;                              // « + Track » a servi
    double master = 0;                                // dB
    std::vector<Effect> masterFx;
    std::array<Bus, kBuses> buses;
    double tempo = 120;                               // noires par minute
    int time = 0;                                     // 0 : 4/4, 1 : 3/4, 2 : 6/8
    int only = -1;                                    // export « Each track » : elle seule, sans Master ni bus
    int onlyBus = -1;                                 // de meme, un bus seul
    std::vector<Marker> loose;                        // les reperes, avec plusieurs pistes ; avec une seule, ils sont dans son `sound`
    double rate() const { return tracks.empty() ? 44100 : tracks.front().sound.rate; }
    Frames length() const { Frames n = 0; for (const Track& t : tracks) n = std::max (n, t.sound.length()); return n; }
    int channels() const { return mixing || ! tracks.front().fx.empty() ? 2 : tracks.front().sound.channels; }      // un effet peut elargir un son mono
    std::vector<Marker>& markers() { return mixing ? loose : tracks.front().sound.markers; }
    const std::vector<Marker>& markers() const { return mixing ? loose : tracks.front().sound.markers; }
};
inline Song single (const Sound& s) { Song g; g.tracks.push_back ({ 1, {}, 0, s, 0, 0, false, false, {}, {}, 0 }); return g; }

inline double gainOf (double db) { return db <= kQuiet ? 0 : std::abs (db) < 1e-9 ? 1 : std::pow (10.0, db / 20); }
struct Sides { float l = 1, r = 1; };
inline bool anySolo (const Song& s) { return std::any_of (s.tracks.begin(), s.tracks.end(), [] (const Track& t) { return t.solo; }); }
inline bool audible (const Song& s, size_t i) { return ! s.mixing || (! s.tracks[i].mute && (s.tracks[i].solo || ! anySolo (s))); }
inline Sides level (const Track& t) { const Mix m = panOf (t.pan); const double g = gainOf (t.volume); return { (float) (g * m.ll), (float) (g * m.rr) }; }
inline bool commands (const Song& s, size_t i) { return s.only >= 0 || s.onlyBus >= 0 ? ! s.tracks[i].mute : audible (s, i); }                    // side-chain : une piste muette ne commande rien
// Toutes les chaines d'effets : les pistes, les bus, le Master
template <typename Any, typename Do> void eachChain (Any& s, Do&& what) { for (auto& t : s.tracks) what (t.fx); for (auto& b : s.buses) what (b.fx); what (s.masterFx); }
inline bool feeds (const Song& s, size_t bus) { return s.mixing && std::any_of (s.tracks.begin(), s.tracks.end(), [bus] (const Track& t) { return t.sends[bus] > 0; }); }
inline bool usesBuses (const Song& s) { for (size_t b = 0; b < kBuses; ++b) if (feeds (s, b)) return true; return false; }
inline bool hasEffects (const Song& s)
{
    if (s.mixing && ! s.masterFx.empty()) return true;
    for (size_t b = 0; b < kBuses; ++b) if (! s.buses[b].fx.empty() && feeds (s, b)) return true;
    return std::any_of (s.tracks.begin(), s.tracks.end(), [] (const Track& t) { return ! t.fx.empty(); });
}
// Le son d'une piste, et ce qu'elle envoie ; un bus en Solo ne fait taire que le son direct
inline bool busSolo (const Song& s) { return std::any_of (s.buses.begin(), s.buses.end(), [] (const Bus& b) { return b.solo; }); }
// Jamais deux fois le meme numero : un plugin retire peut revenir avec Undo
inline int newEffect (const Song& s) { static int last = 0; int n = last; eachChain (s, [&n] (const std::vector<Effect>& l) { for (const Effect& e : l) n = std::max (n, e.id); }); return last = n + 1; }
inline bool hasPlugins (const Song& s) { bool any = false; eachChain (s, [&any] (const std::vector<Effect>& l) { for (const Effect& e : l) any |= e.isPlugin(); }); return any; }
inline Sides heardLevel (const Song& s, size_t i)                       // volume et pan, ou rien si elle se tait
{
    if (s.onlyBus >= 0) return s.tracks[i].mute ? Sides { 0, 0 } : level (s.tracks[i]);                 // un bus seul : ce que toutes lui envoient
    return s.only >= 0 ? ((int) i == s.only ? level (s.tracks[i]) : Sides { 0, 0 }) : ! s.mixing ? Sides {} : audible (s, i) ? level (s.tracks[i]) : Sides { 0, 0 };
}
inline bool direct (const Song& s, size_t i) { return s.onlyBus < 0 && (s.only >= 0 || ! s.mixing || s.tracks[i].solo || ! busSolo (s)); }
inline Sides busLevel (const Song& s, size_t n)
{
    const Bus& b = s.buses[n];
    const bool yes = s.onlyBus >= 0 ? (int) n == s.onlyBus : s.only < 0 && s.mixing && ! b.mute && (b.solo || ! busSolo (s));
    const Mix m = panOf (b.pan);
    const double g = gainOf (b.volume);
    return yes ? Sides { (float) (g * m.ll), (float) (g * m.rr) } : Sides { 0, 0 };
}
inline bool needsDesk (const Song& s) { return hasEffects (s) || usesBuses (s) || (s.mixing && busSolo (s)); }                      // sinon, une simple somme
// Ce qu'une version d'avant ne sait pas lire
inline bool routed (const Song& s) { return usesBuses (s) || std::any_of (s.buses.begin(), s.buses.end(), [] (const Bus& b) { return ! (b == Bus {}); }) || std::any_of (s.tracks.begin(), s.tracks.end(), [] (const Track& t) { return t.out != 0; }); }
// Le meme mixage ? (les sons ne comptent pas)
inline bool sameMix (const Song& a, const Song& b)
{
    const auto near = [] (double x, double y) { return std::abs (x - y) < 1e-9; };
    bool same = near (a.master, b.master) && near (a.tempo, b.tempo) && a.time == b.time && a.masterFx == b.masterFx && a.buses == b.buses && a.tracks.size() == b.tracks.size();
    for (size_t i = 0; same && i < a.tracks.size(); ++i)
    {
        const Track &x = a.tracks[i], &y = b.tracks[i];
        same = near (x.volume, y.volume) && near (x.pan, y.pan) && x.mute == y.mute && x.solo == y.solo && x.fx == y.fx && x.sends == y.sends && x.out == y.out;
    }
    return same;
}

// ------------------------------------------------------------------------------------------------ les vides
inline Piece hole (Frames n) { Piece p; p.length = n; p.split = true; return p; }
struct Clip { Part part; bool empty = false; };       // empty : un vide entre deux sons
inline std::vector<Clip> clips (const Sound& s)
{
    std::vector<Clip> list;
    for (const Part& p : parts (s)) list.push_back ({ p, true });
    Frames at = 0;
    size_t k = 0;
    for (const Piece& p : s.pieces)
    {
        while (k + 1 < list.size() && at >= list[k].part.b) ++k;
        if (p.source != nullptr) list[k].empty = false;
        at += p.length;
    }
    return list;
}
// Deux vides qui se touchent n'en font qu'un ; le dernier ne sert a rien
inline void settle (Sound& s)
{
    std::erase_if (s.pieces, [] (const Piece& p) { return p.length <= 0; });
    Pieces out;
    for (const Clip& c : clips (s))
    {
        if (! c.empty) { Pieces p = part (s.pieces, c.part.a, c.part.b); out.insert (out.end(), p.begin(), p.end()); continue; }
        const Frames n = c.part.b - c.part.a;
        if (! out.empty() && out.back().source == nullptr && out.back().split && out.back().label.empty()) out.back().length += n;
        else out.push_back (hole (n));
    }
    while (! out.empty() && out.back().source == nullptr && out.back().split && out.back().label.empty()) out.pop_back();
    s.pieces = std::move (out);
    if (! s.pieces.empty()) s.pieces.front().split = s.pieces.front().source == nullptr;
}
inline void pad (Sound& s, Frames to) { if (const Frames n = to - s.length(); n > 0) s.pieces.push_back (hole (n)); }
inline bool inHole (const Sound& s, Frames at) { for (const Clip& c : clips (s)) if (at >= c.part.a && at < c.part.b) return c.empty; return true; }
// Le son d'une piste, sans le vide du debut
inline std::pair<Frames, Frames> content (const Sound& s) { for (const Clip& c : clips (s)) if (! c.empty) return { c.part.a, s.length() }; return { 0, s.length() }; }

// Met `what` a la place de ce qui est entre a et b ; ce qui reste de chaque cote garde son nom. Longueurs differentes : la suite bouge
inline void replace (Sound& s, Frames a, Frames b, Pieces what)
{
    pad (s, a);
    b = std::clamp (b, a, std::max (a, s.length()));
    const std::string after = nameAt (s, b);
    const size_t first = boundary (s.pieces, a), last = boundary (s.pieces, b);
    if (last < s.pieces.size() && ! s.pieces[last].split) { s.pieces[last].split = true; s.pieces[last].label = after; }
    if (! what.empty()) what.front().split = true;
    s.pieces.erase (s.pieces.begin() + (std::ptrdiff_t) first, s.pieces.begin() + (std::ptrdiff_t) last);
    s.pieces.insert (s.pieces.begin() + (std::ptrdiff_t) first, what.begin(), what.end());
}
inline void cover (Sound& s, Frames at, const Pieces& what) { replace (s, at, at + lengthOf (what), what); settle (s); }
inline void punch (Sound& s, Frames a, Frames b) { b = std::min (b, s.length()); if (b > a) cover (s, a, { hole (b - a) }); }
inline void insertHere (Sound& s, Frames at, Pieces what)              // pousse la suite
{
    if (at >= s.length() && std::all_of (what.begin(), what.end(), [] (const Piece& p) { return p.source == nullptr; })) return;
    replace (s, at, at, std::move (what));
    settle (s);
}
inline void takeOut (Sound& s, Frames a, Frames b)    // la suite se rapproche ; un son coupe au milieu reste un seul son
{
    b = std::min (b, s.length());
    if (b <= a) return;
    bool same = a > 0 && b < s.length();
    for (const Part& p : parts (s)) if (p.a >= a && p.a <= b && p.a > 0) same = false;
    replace (s, a, b, {});
    if (same) unsplit (s, a);
    settle (s);
}
inline Pieces pickUp (const Sound& s, Frames a, Frames b)              // Copy : le premier son garde son nom
{
    Pieces p = part (s.pieces, a, b);
    if (! p.empty()) { p.front().split = true; if (p.front().label.empty() && ! inHole (s, a)) p.front().label = nameAt (s, a); }
    if (const Frames n = b - a - lengthOf (p); n > 0) p.push_back (hole (n));
    return p;
}

// ------------------------------------------------------------------------------------------------ les gestes, sur une piste ou toutes
inline std::vector<size_t> scope (const Song& s, size_t active, bool all)
{
    std::vector<size_t> list;
    for (size_t i = 0; i < s.tracks.size(); ++i) if (i == active || (all && s.mixing)) list.push_back (i);
    return list;
}
inline void onMarkers (Song& s, const std::function<void (Sound&)>& what)            // les reperes bougent avec toutes les pistes
{
    Sound time;
    Piece p;
    p.length = std::max<Frames> (1, s.length());
    for (const Marker& m : s.loose) p.length = std::max (p.length, m.at + 1);
    time.pieces = { p };
    time.markers = s.loose;
    what (time);
    s.loose = time.markers;
}
inline void remove (Song& s, size_t active, bool all, Frames a, Frames b)
{
    if (! s.mixing) return remove (s.tracks[0].sound, a, b);
    if (! all) return punch (s.tracks[active].sound, a, b);
    onMarkers (s, [=] (Sound& t) { remove (t, a, std::min (b, t.length())); });
    for (Track& t : s.tracks) takeOut (t.sound, a, b);
}
inline void trim (Song& s, size_t active, bool all, Frames a, Frames b)
{
    if (! s.mixing) return trim (s.tracks[0].sound, a, b);
    const Frames end = s.length();
    if (end > b) remove (s, active, all, b, end);
    if (a > 0) remove (s, active, all, 0, a);
}
inline void silence (Song& s, size_t active, bool all, Frames a, Frames b)
{
    for (size_t i : scope (s, active, all)) { silence (s.tracks[i].sound, a, b); if (s.mixing) settle (s.tracks[i].sound); }
}
inline void reverse (Song& s, size_t active, bool all, Frames a, Frames b)
{
    for (size_t i : scope (s, active, all))
    {
        Sound& t = s.tracks[i].sound;
        if (s.mixing)
        {
            pad (t, b);
            bool gap = false;
            for (const Clip& c : clips (t)) gap |= c.empty && c.part.b > a && c.part.a < b;
            for (Frames x : { a, b })                 // sinon un vide et un son se melent
            {
                const std::string name = nameAt (t, x);
                if (gap && split (t, x)) rename (t, x, name);
            }
        }
        reverse (t, a, std::min (b, t.length()));
        if (s.mixing) settle (t);
    }
    if (s.mixing && all) onMarkers (s, [=] (Sound& t) { reverse (t, a, std::min (b, t.length())); });
}
inline bool split (Song& s, size_t active, bool all, Frames at)
{
    bool done = false;
    for (size_t i : scope (s, active, all))
    {
        Sound& t = s.tracks[i].sound;
        if (s.mixing && inHole (t, at)) continue;
        const std::string name = nameAt (t, at);
        if (! split (t, at)) continue;
        if (s.mixing) { rename (t, at, name); settle (t); }
        done = true;
    }
    return done;
}

// Ce qu'on a copie : un morceau par piste
struct Copied { int track = 0; Pieces pieces; int channels = 2; };
inline std::vector<Copied> copy (const Song& s, size_t active, bool all, Frames a, Frames b)
{
    std::vector<Copied> list;
    for (size_t i : scope (s, active, all))
        list.push_back ({ s.tracks[i].id, s.mixing ? pickUp (s.tracks[i].sound, a, b) : copy (s.tracks[i].sound, a, b), s.tracks[i].sound.channels });
    return list;
}
// Une seule piste copiee : va sur la piste choisie. Plusieurs : chacune sur la sienne
inline void paste (Song& s, size_t active, bool all, Frames at, const std::vector<Copied>& what)
{
    Frames n = 0;
    for (const Copied& c : what) n = std::max (n, lengthOf (c.pieces));
    if (! s.mixing) { Pieces p = what.front().pieces; join (s.tracks[0].sound, p, what.front().channels); return insert (s.tracks[0].sound, at, p); }
    if (all) onMarkers (s, [=] (Sound& t) { Piece p; p.length = n; insert (t, std::min (at, t.length()), { p }); });
    for (size_t i = 0; i < s.tracks.size(); ++i)
    {
        Track& t = s.tracks[i];
        const Copied* mine = nullptr;
        for (const Copied& c : what) if (what.size() == 1 ? i == active : c.track == t.id) mine = &c;
        if (mine == nullptr) { if (all) insertHere (t.sound, at, { hole (n) }); continue; }
        Pieces p = mine->pieces;
        join (t.sound, p, mine->channels);
        if (! all) cover (t.sound, at, p);
        else insertHere (t.sound, at, std::move (p));
    }
}
inline void duplicate (Song& s, size_t active, bool all, Frames a, Frames b)
{
    if (! s.mixing) return duplicate (s.tracks[0].sound, a, b);
    paste (s, active, all, b, copy (s, active, all, a, b));
}

// 7a : un son glisse par son nom ; il recouvre ce qui est dessous
inline void moveClip (Song& s, size_t from, size_t part_, size_t to, Frames at)
{
    const auto all = parts (s.tracks[from].sound);
    if (part_ >= all.size() || to >= s.tracks.size()) return;
    const Part p = all[part_];
    Pieces what = part (s.tracks[from].sound.pieces, p.a, p.b);
    what.front().split = true;
    what.front().label = p.name.empty() && to != from ? s.tracks[from].name : p.name;
    const int channels = s.tracks[from].sound.channels;
    punch (s.tracks[from].sound, p.a, p.b);
    if (to != from) join (s.tracks[to].sound, what, channels);
    cover (s.tracks[to].sound, std::max<Frames> (0, at), what);
}

// ------------------------------------------------------------------------------------------------ les pistes
inline int addTrack (Song& s, const std::string& name, const std::string& firstName)                 // rend son rang
{
    if (! s.mixing) { s.loose = std::move (s.tracks[0].sound.markers); s.tracks[0].sound.markers.clear(); s.tracks[0].name = firstName; s.mixing = true; }
    Track t;
    for (const Track& x : s.tracks) { t.id = std::max (t.id, x.id); }
    ++t.id;
    for (bool used = true; used; ) { used = false; for (const Track& x : s.tracks) if (x.color % 8 == t.color && s.tracks.size() < 8) used = true; if (used) ++t.color; }
    if (s.tracks.size() >= 8) t.color = (int) s.tracks.size() % 8;
    t.name = name;
    t.sound = { {}, s.rate(), 1, {} };
    s.tracks.push_back (std::move (t));
    return (int) s.tracks.size() - 1;
}
}
