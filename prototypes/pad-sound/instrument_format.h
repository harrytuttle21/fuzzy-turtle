// fuzzy : lecture des instruments multi-samples SFZ (.sfz) et Decent Sampler (.dspreset).
// En-tete seul, C++17 standard (aucune dependance) : le meme fichier sert au moteur
// (prototypes/pad-sound) et a DAW Pulses (apps/daw-pulses/src). Garder les deux copies identiques.
//
// Ce qui est lu : fichiers des samples, notes basse / haute / de base, velocites, accordage,
// volume, debut / fin, boucle, round robin (alternance), enveloppe (attack / release).
// Ignore : effets, interfaces, scripts, samples joues au relachement (trigger=release),
// fondus entre couches. Pedale / controles : seuls les samples valables au repos sont gardes.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fzinst
{
struct Zone
{
    std::string path;                    // fichier audio (chemin complet)
    int lokey = 0, hikey = 127, root = 60;
    int lovel = 1, hivel = 127;
    double tune = 0;                     // demi-tons ajoutes a la hauteur (accordage)
    double gainDb = 0;
    long long start = 0, end = -1;       // en echantillons du fichier (end -1 = jusqu'au bout)
    bool loop = false;
    long long loopStart = -1, loopEnd = -1;
    int rrPos = 1, rrLen = 1;            // round robin : position dans le cycle, longueur du cycle
};

struct Instrument
{
    std::string name, error;
    std::vector<Zone> zones;
    double attack = -1, release = -1;    // secondes (-1 : non precise)
    bool empty() const { return zones.empty(); }
    // Notes ou il y a au moins un sample (pour un kit : une note par pad)
    std::vector<int> keys() const
    {
        std::set<int> k;
        for (const auto& z : zones)
            for (int n = z.lokey; n <= z.hikey; ++n)
                k.insert (n);
        return { k.begin(), k.end() };
    }
    // Ressemble a un kit de batterie : chaque sample sur une seule note, a sa hauteur
    bool looksLikeKit() const
    {
        if (zones.empty()) return false;
        int single = 0;
        for (const auto& z : zones)
            if (z.lokey == z.hikey) ++single;
        return single * 10 >= (int) zones.size() * 9;
    }
};

// --- outils ----------------------------------------------------------------------------
inline std::string lower (std::string s)
{
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

inline std::string trim (const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace ((unsigned char) s[a])) ++a;
    while (b > a && std::isspace ((unsigned char) s[b - 1])) --b;
    return s.substr (a, b - a);
}

inline std::string dirOf (const std::string& file)
{
    const auto p = file.find_last_of ("/\\");
    return p == std::string::npos ? std::string() : file.substr (0, p);
}

inline std::string baseName (const std::string& file)
{
    std::string n = file.substr (file.find_last_of ("/\\") == std::string::npos ? 0 : file.find_last_of ("/\\") + 1);
    const auto dot = n.rfind ('.');
    return dot == std::string::npos ? n : n.substr (0, dot);
}

inline std::string joinPath (const std::string& dir, std::string rel)
{
    std::replace (rel.begin(), rel.end(), '\\', '/');
    if (! rel.empty() && rel[0] == '/') return rel;            // deja complet
    if (dir.empty()) return rel;
    return dir + "/" + rel;
}

// Note : nombre (60) ou nom (c4, C#4, db4 ; c4 = 60)
inline int noteValue (const std::string& text, int fallback)
{
    const std::string t = lower (trim (text));
    if (t.empty()) return fallback;
    if (std::isdigit ((unsigned char) t[0]) || t[0] == '-')
    {
        try { return std::clamp (std::stoi (t), -1, 127); } catch (...) { return fallback; }
    }
    static const std::map<char, int> base { { 'c', 0 }, { 'd', 2 }, { 'e', 4 }, { 'f', 5 }, { 'g', 7 }, { 'a', 9 }, { 'b', 11 } };
    const auto it = base.find (t[0]);
    if (it == base.end()) return fallback;
    int n = it->second;
    size_t i = 1;
    if (i < t.size() && t[i] == '#') { ++n; ++i; }
    else if (i < t.size() && t[i] == 'b' && i + 1 < t.size() && (std::isdigit ((unsigned char) t[i + 1]) || t[i + 1] == '-')) { --n; ++i; }
    try { return std::clamp (n + 12 * (std::stoi (t.substr (i)) + 1), 0, 127); } catch (...) { return fallback; }
}

inline double number (const std::string& text, double fallback)
{
    try { return std::stod (trim (text)); } catch (...) { return fallback; }
}

inline bool readFile (const std::string& path, std::string& out)
{
    std::ifstream f (path, std::ios::binary);
    if (! f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

// --- SFZ -------------------------------------------------------------------------------
inline std::string sfzText (const std::string& file, int depth, std::map<std::string, std::string>& defines)
{
    std::string raw;
    if (depth > 8 || ! readFile (file, raw)) return {};
    // commentaires
    std::string text;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == '/' && i + 1 < raw.size() && raw[i + 1] == '/')
            while (i < raw.size() && raw[i] != '\n') ++i;
        else if (raw[i] == '/' && i + 1 < raw.size() && raw[i + 1] == '*')
        {
            i += 2;
            while (i + 1 < raw.size() && ! (raw[i] == '*' && raw[i + 1] == '/')) ++i;
            ++i;
            continue;
        }
        if (i < raw.size()) text += raw[i];
    }
    // #define / #include, ligne par ligne
    std::istringstream lines (text);
    std::string line, out;
    while (std::getline (lines, line))
    {
        const std::string t = trim (line);
        if (t.rfind ("#define", 0) == 0)
        {
            std::istringstream d (t.substr (7));
            std::string name, value;
            d >> name;
            std::getline (d, value);
            defines[name] = trim (value);
            continue;
        }
        if (t.rfind ("#include", 0) == 0)
        {
            const auto a = t.find ('"'), b = t.rfind ('"');
            if (a != std::string::npos && b > a)
                out += sfzText (joinPath (dirOf (file), t.substr (a + 1, b - a - 1)), depth + 1, defines) + "\n";
            continue;
        }
        for (const auto& [name, value] : defines)       // $NOM -> valeur (les plus longs d'abord : map triee)
            for (size_t p = line.find (name); p != std::string::npos; p = line.find (name, p + value.size()))
                line.replace (p, name.size(), value);
        out += line + "\n";
    }
    return out;
}

inline Instrument loadSfz (const std::string& file)
{
    Instrument inst;
    inst.name = baseName (file);
    std::map<std::string, std::string> defines;
    const std::string text = sfzText (file, 0, defines);
    if (text.empty()) { inst.error = "cannot read the file"; return inst; }

    using Ops = std::map<std::string, std::string>;
    Ops control, global, master, group, region;
    std::string scope;
    std::vector<Ops> regions;
    auto flushRegion = [&]
    {
        if (scope != "region") return;
        Ops all = global;
        for (const auto& kv : master) all[kv.first] = kv.second;
        for (const auto& kv : group) all[kv.first] = kv.second;
        for (const auto& kv : region) all[kv.first] = kv.second;
        regions.push_back (all);
    };
    // Decoupage : <entete> et nom=valeur (une valeur va jusqu'au prochain « nom= » ou entete)
    size_t i = 0;
    const size_t n = text.size();
    auto isName = [] (char c) { return std::isalnum ((unsigned char) c) || c == '_'; };
    while (i < n)
    {
        if (std::isspace ((unsigned char) text[i])) { ++i; continue; }
        if (text[i] == '<')
        {
            const size_t e = text.find ('>', i);
            if (e == std::string::npos) break;
            flushRegion();
            scope = lower (trim (text.substr (i + 1, e - i - 1)));
            if (scope == "region") region.clear();
            else if (scope == "group") { group.clear(); }
            else if (scope == "master") { master.clear(); group.clear(); }
            else if (scope == "global") { global.clear(); master.clear(); group.clear(); }
            i = e + 1;
            continue;
        }
        size_t a = i;
        while (i < n && isName (text[i])) ++i;
        if (i >= n || text[i] != '=' || i == a) { while (i < n && text[i] != '\n' && text[i] != '<') ++i; continue; }
        const std::string key = lower (text.substr (a, i - a));
        ++i;
        // valeur : jusqu'a la fin de ligne, a un entete ou au debut du prochain « nom= »
        size_t v = i, end = i;
        while (end < n && text[end] != '\n' && text[end] != '\r' && text[end] != '<')
        {
            if (std::isspace ((unsigned char) text[end]))
            {
                size_t k = end;
                while (k < n && (text[k] == ' ' || text[k] == '\t')) ++k;
                size_t m = k;
                while (m < n && isName (text[m])) ++m;
                if (m > k && m < n && text[m] == '=') break;
            }
            ++end;
        }
        const std::string value = trim (text.substr (v, end - v));
        i = end;
        Ops* target = scope == "control" ? &control : scope == "global" ? &global : scope == "master" ? &master
                    : scope == "group" ? &group : scope == "region" ? &region : nullptr;
        if (target) (*target)[key] = value;
    }
    flushRegion();

    const std::string defaultPath = control.count ("default_path") ? control["default_path"] : std::string();
    std::map<int, double> ccDefault;                   // valeurs des controles au repos (set_ccN)
    for (const auto& [k, v] : control)
        if (k.rfind ("set_cc", 0) == 0) ccDefault[std::atoi (k.c_str() + 6)] = number (v, 0);
    // Changement d'articulation (keyswitch) : celle par defaut, sinon la premiere
    int swDefault = -1;
    for (const auto& r : regions)
        if (r.count ("sw_default")) swDefault = noteValue (r.at ("sw_default"), -1);
    if (swDefault < 0)
        for (const auto& r : regions)
            if (r.count ("sw_last")) swDefault = swDefault < 0 ? noteValue (r.at ("sw_last"), -1) : std::min (swDefault, noteValue (r.at ("sw_last"), 127));

    auto get = [] (const Ops& r, std::initializer_list<const char*> names, const std::string& fallback = {}) -> std::string
    {
        for (const char* nm : names)
            if (auto it = r.find (nm); it != r.end()) return it->second;
        return fallback;
    };
    for (const auto& r : regions)
    {
        std::string sample = get (r, { "sample" });
        if (sample.empty() || sample[0] == '*') continue;                 // generateur (*sine...) : ignore
        if (lower (get (r, { "trigger" })) == "release") continue;       // joue au relachement : ignore
        if (r.count ("sw_last") && noteValue (r.at ("sw_last"), -1) != swDefault) continue;
        bool ok = true;                                                    // controles au repos (pedale...)
        for (const auto& [k, v] : r)
        {
            const bool lo = k.rfind ("locc", 0) == 0, hi = k.rfind ("hicc", 0) == 0;
            if (! lo && ! hi) continue;
            const int cc = std::atoi (k.c_str() + 4);
            const double now = ccDefault.count (cc) ? ccDefault[cc] : 0;
            if ((lo && now < number (v, 0)) || (hi && now > number (v, 127))) ok = false;
        }
        if (! ok) continue;
        Zone z;
        z.path = joinPath (dirOf (file), defaultPath + sample);
        if (r.count ("key"))
            z.lokey = z.hikey = z.root = noteValue (r.at ("key"), 60);
        z.lokey = noteValue (get (r, { "lokey" }), z.lokey);
        z.hikey = noteValue (get (r, { "hikey" }), r.count ("key") ? z.hikey : 127);
        z.root = noteValue (get (r, { "pitch_keycenter" }), r.count ("key") ? z.root : 60);
        if (z.lokey < 0 || z.hikey < 0) continue;
        z.lovel = std::clamp ((int) number (get (r, { "lovel" }), 1), 1, 127);
        z.hivel = std::clamp ((int) number (get (r, { "hivel" }), 127), 1, 127);
        z.tune = number (get (r, { "tune" }), 0) / 100.0 + number (get (r, { "transpose" }), 0);
        z.gainDb = number (get (r, { "volume" }), 0);
        if (r.count ("amplitude"))
            z.gainDb += 20.0 * std::log10 (std::max (0.001, number (r.at ("amplitude"), 100) / 100.0));
        z.start = (long long) number (get (r, { "offset" }), 0);
        if (r.count ("end"))
        {
            const long long e = (long long) number (r.at ("end"), -1);
            if (e < 0) continue;                                           // end=-1 : region muette
            z.end = e > 0 ? e : -1;
        }
        const std::string mode = lower (get (r, { "loop_mode", "loopmode" }));
        z.loop = mode == "loop_continuous" || mode == "loop_sustain";
        z.loopStart = (long long) number (get (r, { "loop_start", "loopstart" }), -1);
        z.loopEnd = (long long) number (get (r, { "loop_end", "loopend" }), -1);
        z.rrLen = std::max (1, (int) number (get (r, { "seq_length" }), 1));
        z.rrPos = std::clamp ((int) number (get (r, { "seq_position" }), 1), 1, z.rrLen);
        inst.zones.push_back (z);
        if (inst.attack < 0 && r.count ("ampeg_attack")) inst.attack = number (r.at ("ampeg_attack"), -1);
        if (inst.release < 0 && r.count ("ampeg_release")) inst.release = number (r.at ("ampeg_release"), -1);
    }
    if (inst.zones.empty()) inst.error = "no playable sample in this file";
    return inst;
}

// --- Decent Sampler (.dspreset, XML) ---------------------------------------------------
inline std::string xmlDecode (std::string s)
{
    static const std::pair<const char*, const char*> ents[] { { "&apos;", "'" }, { "&quot;", "\"" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&amp;", "&" } };
    for (const auto& [e, c] : ents)
        for (size_t p = s.find (e); p != std::string::npos; p = s.find (e, p + 1))
            s.replace (p, std::string (e).size(), c);
    return s;
}

inline double dsVolumeDb (const std::string& text)
{
    const std::string t = lower (trim (text));
    if (t.empty()) return 0;
    if (t.size() > 2 && t.substr (t.size() - 2) == "db") return number (t.substr (0, t.size() - 2), 0);
    return 20.0 * std::log10 (std::max (0.0001, number (t, 1)));        // lineaire (1 = 0 dB)
}

inline Instrument loadDecent (const std::string& file)
{
    Instrument inst;
    inst.name = baseName (file);
    std::string text;
    if (! readFile (file, text)) { inst.error = "cannot read the file"; return inst; }
    using Attrs = std::map<std::string, std::string>;
    std::vector<std::pair<std::string, Attrs>> stack;       // <groups>, <group> ouverts
    std::map<int, int> rrCount;                              // groupe -> nombre de positions (round robin)
    for (size_t i = text.find ('<'); i != std::string::npos; i = text.find ('<', i + 1))
    {
        if (text.compare (i, 4, "<!--") == 0) { i = text.find ("-->", i); if (i == std::string::npos) break; continue; }
        if (text.compare (i, 2, "<?") == 0) continue;
        const size_t e = text.find ('>', i);
        if (e == std::string::npos) break;
        std::string tag = text.substr (i + 1, e - i - 1);
        if (! tag.empty() && tag[0] == '/')                    // fermeture
        {
            const std::string name = lower (trim (tag.substr (1)));
            if (! stack.empty() && stack.back().first == name) stack.pop_back();
            continue;
        }
        const bool selfClosed = ! tag.empty() && tag.back() == '/';
        if (selfClosed) tag.pop_back();
        size_t p = 0;
        while (p < tag.size() && ! std::isspace ((unsigned char) tag[p])) ++p;
        const std::string name = lower (tag.substr (0, p));
        Attrs attrs;
        while (p < tag.size())
        {
            while (p < tag.size() && std::isspace ((unsigned char) tag[p])) ++p;
            const size_t a = p;
            while (p < tag.size() && tag[p] != '=' && ! std::isspace ((unsigned char) tag[p])) ++p;
            const std::string key = tag.substr (a, p - a);
            while (p < tag.size() && tag[p] != '"' && tag[p] != '\'') ++p;
            if (p >= tag.size()) break;
            const char q = tag[p++];
            const size_t b = tag.find (q, p);
            if (b == std::string::npos) break;
            attrs[key] = xmlDecode (tag.substr (p, b - p));
            p = b + 1;
        }
        if (name == "groups" || name == "group")
        {
            if (! selfClosed) stack.push_back ({ name, attrs });
            continue;
        }
        if (name != "sample") continue;
        bool inGroups = false;
        for (const auto& s : stack) inGroups |= s.first == "groups";
        if (! inGroups) continue;
        // Attributs herites : <groups> puis <group> puis <sample>
        Attrs all;
        double gainDb = 0, tune = 0;
        bool rr = false, rrModeSet = false;
        for (const auto& [tagName, a] : stack)
        {
            for (const auto& kv : a) if (kv.first != "volume" && kv.first != "tuning") all[kv.first] = kv.second;
            if (a.count ("volume")) gainDb += dsVolumeDb (a.at ("volume"));
            if (a.count ("tuning")) tune += number (a.at ("tuning"), 0);
            if (a.count ("seqMode")) { rr = lower (a.at ("seqMode")) == "round_robin"; rrModeSet = true; }
            if (tagName == "group" && a.count ("enabled") && lower (a.at ("enabled")) == "false") all["__off"] = "1";
        }
        for (const auto& kv : attrs) if (kv.first != "volume" && kv.first != "tuning") all[kv.first] = kv.second;
        if (attrs.count ("volume")) gainDb += dsVolumeDb (attrs.at ("volume"));
        if (attrs.count ("tuning")) tune += number (attrs.at ("tuning"), 0);
        if (attrs.count ("seqMode")) { rr = lower (attrs.at ("seqMode")) == "round_robin"; rrModeSet = true; }
        if (! rrModeSet && all.count ("seqPosition"))
            rr = true;                                           // positions sans mode : alternance
        if (all.count ("__off") || ! all.count ("path")) continue;
        bool ccOk = true;                                        // controles au repos (pedale : 0)
        for (const auto& [k, v] : all)
        {
            const std::string lk = lower (k);
            const bool lo = lk.rfind ("locc", 0) == 0, hi = lk.rfind ("hicc", 0) == 0;
            if ((lo && 0 < number (v, 0)) || (hi && 0 > number (v, 127))) ccOk = false;
        }
        if (! ccOk) continue;
        if (all.count ("trigger") && lower (all["trigger"]) == "release") continue;
        Zone z;
        z.path = joinPath (dirOf (file), all["path"]);
        z.root = noteValue (all.count ("rootNote") ? all["rootNote"] : "60", 60);
        z.lokey = noteValue (all.count ("loNote") ? all["loNote"] : "0", 0);
        z.hikey = noteValue (all.count ("hiNote") ? all["hiNote"] : "127", 127);
        z.lovel = std::clamp ((int) number (all.count ("loVel") ? all["loVel"] : "1", 1), 1, 127);
        z.hivel = std::clamp ((int) number (all.count ("hiVel") ? all["hiVel"] : "127", 127), 1, 127);
        z.tune = tune;
        z.gainDb = gainDb;
        z.start = all.count ("start") ? (long long) number (all["start"], 0) : 0;
        z.end = all.count ("end") ? (long long) number (all["end"], -1) : -1;
        z.loop = all.count ("loopEnabled") && lower (all["loopEnabled"]) == "true";
        z.loopStart = all.count ("loopStart") ? (long long) number (all["loopStart"], -1) : -1;
        z.loopEnd = all.count ("loopEnd") ? (long long) number (all["loopEnd"], -1) : -1;
        if (rr && all.count ("seqPosition"))
        {
            z.rrPos = std::max (1, (int) number (all["seqPosition"], 1));
            z.rrLen = all.count ("seqLength") ? std::max (1, (int) number (all["seqLength"], 1)) : 0;   // 0 : calcule plus bas
        }
        if (inst.attack < 0 && all.count ("attack")) inst.attack = number (all["attack"], -1);
        if (inst.release < 0 && all.count ("release")) inst.release = number (all["release"], -1);
        inst.zones.push_back (z);
    }
    // Round robin sans longueur donnee : la plus grande position trouvee
    int maxPos = 1;
    for (const auto& z : inst.zones) maxPos = std::max (maxPos, z.rrPos);
    for (auto& z : inst.zones)
        if (z.rrLen == 0) z.rrLen = maxPos;
    if (inst.zones.empty()) inst.error = "no playable sample in this file";
    return inst;
}

// --- Entree ---------------------------------------------------------------------------
// Chemin d'instrument dans un projet : « fichier.sfz » (un son melodique) ou
// « fichier.sfz#key=38 » (un pad d'un kit : seulement les samples de la note 38)
inline bool isInstrumentPath (const std::string& path)
{
    const std::string p = lower (path.substr (0, path.find ('#')));
    auto ends = [&] (const char* s) { const std::string e (s); return p.size() >= e.size() && p.compare (p.size() - e.size(), e.size(), e) == 0; };
    return ends (".sfz") || ends (".dspreset");
}

inline std::string instrumentFile (const std::string& path) { return path.substr (0, path.find ('#')); }

inline int instrumentKey (const std::string& path)           // -1 : instrument entier
{
    const auto p = path.find ("#key=");
    return p == std::string::npos ? -1 : std::atoi (path.c_str() + p + 5);
}

inline Instrument load (const std::string& path)
{
    const std::string file = instrumentFile (path);
    const std::string l = lower (file);
    Instrument inst = l.size() >= 9 && l.compare (l.size() - 9, 9, ".dspreset") == 0 ? loadDecent (file) : loadSfz (file);
    const int key = instrumentKey (path);
    if (key >= 0)                                            // pad d'un kit : les samples de cette note
    {
        std::vector<Zone> keep;
        for (auto z : inst.zones)
            if (z.lokey <= key && key <= z.hikey)
            {
                z.tune += key - z.root;                      // joue a la hauteur de la note du kit
                z.root = -1;                                 // -1 : la note d'origine du pad
                z.lokey = 0;
                z.hikey = 127;
                keep.push_back (z);
            }
        inst.zones = keep;
        if (inst.zones.empty()) inst.error = "no sample on this note";
    }
    return inst;
}
} // namespace fzinst
