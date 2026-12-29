// fuzzy : effets maison (28/12/2026) : Compressor, Transient, Filter (FX1), Delay, Reverb (FX2), Maximizer
// (FX3), EQ (FX4) ; synthes : Fuzzy Bass (SY1, bass.h), Fuzzy Synth
// (SY2, synth.h). Seulement les calculs, sans JUCE ni Qt : la meme source pourra servir a un vrai plugin ou a une autre appli de la suite. Licence : GPLv3.
//
// Un reglage va de 0 a 1 (comme un parametre de plugin) ; `text` dit sa valeur en clair. process() traite left / right sur
// place, sans allocation ni verrou (moteur audio) ; seul le Maximizer retarde le son (2 ms).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace fzfx
{
constexpr int kMaxParams = 24;
constexpr float kPi = 3.14159265358979f;

inline float toDb (float gain) { return 20.0f * std::log10 (std::max (gain, 1.0e-6f)); }
inline float toGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float onePole (double seconds, double rate) { return seconds <= 0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }

struct Param
{
    const char* id;                                  // garde dans les projets : ne jamais le changer
    const char* name;
    float start = 0;                                 // valeur de depart (double-clic)
    int steps = 0;                                   // 0 : continu ; sinon nombre de crans
    bool centred = false;                            // -100 % a +100 % : l'arc part du milieu
    bool listening = false;                          // sert a ecouter : un projet rouvert le remet au depart (Same Level)
    bool place = false;                              // SC1 : un endroit du morceau (Side-chain) : un preset n'y touche pas
};
struct Preset { const char* name; std::vector<float> values; };

// Le morceau, pour ce qui est cale sur le tempo
struct SongTime { double bpm = 120, quarter = 0; bool playing = false; };   // quarter : place, en noires

// Le son qui vient de sortir, pour en dessiner le spectre (ecrit par le moteur audio, lu par la fenetre)
struct Scope
{
    static constexpr int kSize = 8192;
    std::array<std::atomic<float>, kSize> data {};
    std::atomic<unsigned> at { 0 };
    std::atomic<float> rate { 48000 };
};

// Une note recue par un synthe, a l'echantillon `at` du bloc
struct Note
{
    enum Kind { On, Off, Quiet, Kill };              // Quiet : toutes les notes finissent ; Kill : silence tout de suite
    int at = 0;
    Kind kind = On;
    int note = 60;
    float level = 0.8f;                              // force, 0 a 1
};

class Core
{
public:
    virtual ~Core() = default;
    virtual void prepare (double sampleRate) = 0;    // remet aussi tout a zero
    virtual void process (float* left, float* right, int n, const float* values, const SongTime& time) = 0;

    virtual int latency() const { return 0; }        // echantillons
    std::array<Note, 256> notes {};                  // synthe : les notes du bloc, dans l'ordre, posees avant process()
    int noteCount = 0;
    virtual const Scope* scope() const { return nullptr; }   // EQ
    // SC1 : Compressor, Side-chain : le son qui declenche, pose par le moteur avant process() (aucun : silence, rien ne baisse)
    const float* keyLeft = nullptr;
    const float* keyRight = nullptr;
    std::atomic<float> keyPeak { 0 };
    // Maximizer : allume ou eteint en jouant, il passe du son direct au sien en 10 ms (sinon son retard claque)
    bool wanted = true;                              // fil audio
    virtual bool leaving() const { return false; }   // eteint, mais le fondu n'est pas fini : l'appeler encore
    std::atomic<bool> silence { false };             // Shift + MUTE : les echos et la reverb en cours s'arretent (sans clic)

    // Pour la fenetre (fil principal), ecrit par le moteur audio
    std::atomic<float> inPeak { 0 }, outPeak { 0 };  // cretes du dernier bloc
    std::atomic<float> shown { 0 };                  // Compressor : reduction (dB, <= 0) ; Filter : frequence du moment (Hz)
    std::atomic<unsigned> blocks { 0 };              // avance tant que l'effet travaille
    static constexpr int kTrace = 340;               // Transient : ce qui vient de passer, avant et apres
    std::array<std::atomic<float>, kTrace> before {}, after {}, cut {};   // cut : Maximizer, reduction (dB, >= 0)
    std::atomic<float> loudness { -100 };            // Maximizer : LUFS, sur 3 secondes
    std::atomic<int> tracePos { 0 };
};

struct Spec
{
    const char* id;                                  // garde dans les projets : ne jamais le changer
    const char* name;
    std::vector<Param> params;
    std::vector<Preset> presets;                     // le 1er : les valeurs de depart
    std::string (*text) (int param, float value);
    std::unique_ptr<Core> (*make)();
    int mix = -1;                                    // >= 0 : le Mix depend de l'endroit (100 % sur un bus) : un preset n'y touche pas
    bool instrument = false;                         // SY1 : se pose sur un pad et joue des notes
};

inline std::string say (const char* format, double v) { char t[40]; std::snprintf (t, sizeof t, format, v); return t; }
inline std::string percent (float v) { return say ("%.0f %%", 100.0 * v); }
inline std::string centred (float v)
{
    const long p = std::lround (200.0 * (v - 0.5));
    return p == 0 ? "0 %" : say ("%+.0f %%", (double) p);
}
inline std::string hertz (double f) { return f < 1000 ? say ("%.0f Hz", f) : say ("%.1f kHz", f / 1000.0); }

// Un reglage qui change glisse vers sa nouvelle valeur (20 ms) : pas de craquement quand on tourne un bouton
struct Glide
{
    float now = 0, step = 1;
    bool fresh = true;
    void prepare (double rate, double seconds = 0.02) { step = onePole (seconds, rate); fresh = true; }
    void begin (float target) { if (fresh) { now = target; fresh = false; } }
    float next (float target) { return now += (target - now) * step; }
};

// ------------------------------------------------------------------------------------------------ Compressor
namespace comp
{
enum { Threshold, Ratio, Attack, Release, Knee, Makeup, Mix, LowCut, Key, Count };
// SC1 : ce qui declenche la compression. 0 : le son lui-meme (Off) ; sinon, pour chacun des 16 groupes : le groupe entier, puis ses 16 pads
constexpr int kKeyGroups = 16, kKeyPads = 16, kKeys = 1 + kKeyGroups * (1 + kKeyPads);
inline int key (float v) { return std::clamp ((int) std::lround (v * (float) (kKeys - 1)), 0, kKeys - 1); }
inline float keyValue (int k) { return (float) k / (float) (kKeys - 1); }
inline int keyOf (int group, int pad) { return 1 + group * (1 + kKeyPads) + pad; }   // pad 0 : le groupe entier ; 1 a 16
inline int keyGroup (int k) { return k < 1 ? -1 : (k - 1) / (1 + kKeyPads); }
inline int keyPad (int k) { return k < 1 ? 0 : (k - 1) % (1 + kKeyPads); }
inline std::string groupLetter (int g) { return std::string (1, (char) ('A' + g % 8)) + (g >= 8 ? "2" : ""); }
inline std::string keyText (int k)                   // sans les noms : A-01, ou A (all)
{
    if (k < 1) return "Off";
    return groupLetter (keyGroup (k)) + (keyPad (k) == 0 ? " (all)" : say ("-%02.0f", keyPad (k)));
}
inline float threshold (float v) { return -48.0f + 48.0f * v; }                     // dB
inline float slope (float v) { return v >= 0.999f ? 1.0f : 1.0f - 1.0f / (1.0f + 19.0f * v * v); }   // 0 : rien, 1 : limite
inline float attack (float v) { return 0.0001f * std::pow (1000.0f, v); }           // 0,1 a 100 ms
inline float release (float v) { return 0.01f * std::pow (100.0f, v); }             // 10 ms a 1 s
inline float knee (float v) { return 12.0f * v; }
inline float makeup (float v) { return 24.0f * v; }
inline float lowCut (float v) { return v < 0.005f ? 0.0f : 20.0f * std::pow (15.0f, v); }   // 20 a 300 Hz
// Ce que le compresseur retire (dB, >= 0) a un son de ce niveau
inline float reduction (float db, float thr, float slp, float kn)
{
    const float over = db - thr;
    if (2.0f * over <= -kn) return 0;
    if (kn > 0 && 2.0f * over < kn) return slp * (over + kn / 2) * (over + kn / 2) / (2 * kn);
    return slp * over;
}
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Threshold: return say ("%.1f dB", threshold (v));
        case Ratio: return v >= 0.999f ? "Limit" : say ("%.1f : 1", 1.0 + 19.0 * v * v);
        case Attack: return say (attack (v) < 0.01f ? "%.1f ms" : "%.0f ms", 1000.0 * attack (v));
        case Release: return say ("%.0f ms", 1000.0 * release (v));
        case Knee: return say ("%.1f dB", knee (v));
        case Makeup: return makeup (v) < 0.05f ? "0 dB" : say ("+%.1f dB", makeup (v));
        case LowCut: return lowCut (v) <= 0 ? "Off" : hertz (lowCut (v));
        case Key: return keyText (key (v));
        default: return percent (v);
    }
}

class Compressor final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        held = smooth = 0;
        low = {};
        gain.prepare (rate);
        mix.prepare (rate);
        every = std::max (1, (int) (rate * kStep));
        count = 0;
        loudest = lowest = 0;
        for (auto& t : before) t = 0.0f;
        for (auto& t : cut) t = 0.0f;
    }
    static constexpr double kStep = 0.008;           // une colonne du dessin (Side-chain)
    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        const bool other = key (v[Key]) > 0;         // SC1 : un autre son commande
        const float thr = threshold (v[Threshold]), slp = slope (v[Ratio]), kn = knee (v[Knee]);
        const float up = onePole (attack (v[Attack]), rate), down = onePole (release (v[Release]), rate);
        const float make = toGain (makeup (v[Makeup])), bottom = lowCut (v[LowCut]);
        const float g = std::tan (kPi * std::min (0.45f, (float) (bottom / rate))), a1 = 1.0f / (1.0f + g * (g + 1.4142f));
        gain.begin (make);
        mix.begin (v[Mix]);
        float in = 0, out = 0, most = 0, trigger = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = right[i];
            float kl = l, kr = r;                    // ce qui commande la compression : sans les graves si Low Cut
            if (other)
            {
                kl = keyLeft != nullptr && std::isfinite (keyLeft[i]) ? keyLeft[i] : 0.0f;
                kr = keyRight != nullptr && std::isfinite (keyRight[i]) ? keyRight[i] : 0.0f;
            }
            if (bottom > 0)
            {
                kl = highPass (0, kl, g, a1);
                kr = highPass (1, kr, g, a1);
            }
            const float want = reduction (toDb (std::max (std::abs (kl), std::abs (kr))), thr, slp, kn);
            held = std::max (want, held + (want - held) * down);   // le relachement, puis l'attaque : pas de grincement dans les graves
            smooth += (held - smooth) * up;
            const float wet = toGain (-smooth) * gain.next (make), m = mix.next (v[Mix]);
            left[i] = l * (1.0f - m + m * wet);
            right[i] = r * (1.0f - m + m * wet);
            in = std::max (in, std::max (std::abs (l), std::abs (r)));
            out = std::max (out, std::max (std::abs (left[i]), std::abs (right[i])));
            most = std::max (most, smooth);
            if (other)                               // le dessin : le son qui declenche, et de combien celui-ci baisse
            {
                const float k = std::max (std::abs (kl), std::abs (kr));
                trigger = std::max (trigger, k);
                loudest = std::max (loudest, k);
                lowest = std::max (lowest, smooth);
                if (++count >= every)
                {
                    const int at = tracePos.load (std::memory_order_relaxed);
                    before[(size_t) at] = loudest;
                    cut[(size_t) at] = -toDb (1.0f - m + m * toGain (-lowest));
                    tracePos = (at + 1) % kTrace;
                    count = 0;
                    loudest = lowest = 0;
                }
            }
        }
        inPeak = in;
        outPeak = out;
        keyPeak = trigger;
        shown = -most;
        ++blocks;
    }

private:
    int every = 384, count = 0;
    float loudest = 0, lowest = 0;
    float highPass (int c, float x, float g, float a1)
    {
        auto& s = low[(size_t) c];
        const float v3 = x - s[1], v1 = a1 * s[0] + g * a1 * v3, v2 = s[1] + g * v1;
        s[0] = 2 * v1 - s[0];
        s[1] = 2 * v2 - s[1];
        return x - 1.4142f * v1 - v2;
    }
    double rate = 48000;
    float held = 0, smooth = 0;
    std::array<std::array<float, 2>, 2> low {};
    Glide gain, mix;
};
}

// ------------------------------------------------------------------------------------------------ Transient
namespace trans
{
enum { Attack, Sustain, Output, Mix, SoftClip, Count };
constexpr float kRange = 15.0f, kIgnored = 2.0f;     // dB : effet au plus fort ; ondulation d'un son tenu, laissee de cote
inline float output (float v) { return 24.0f * (v - 0.5f); }                        // -12 a +12 dB
inline float softClip (float x)                      // droit jusqu'a -3 dB, puis arrondi : jamais au-dela de 0 dB
{
    const float a = std::abs (x);
    return a <= 0.7f ? x : std::copysign (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f), x);
}
inline std::string text (int p, float v)
{
    if (p == Output) { const long d = std::lround (240.0 * (v - 0.5)); return d == 0 ? "0 dB" : say ("%+.1f dB", (double) d / 10.0); }
    if (p == SoftClip) return v >= 0.5f ? "On" : "Off";
    return p == Mix ? percent (v) : centred (v);
}

class Transient final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        level = rising = falling = 1.0e-5f;
        trim = 0;
        out.prepare (rate);
        mix.prepare (rate);
        every = std::max (1, (int) (rate * 0.006));
        count = 0;
        peakIn = peakOut = 0;
        for (auto& t : before) t = 0.0f;
        for (auto& t : after) t = 0.0f;
    }
    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        const float atk = 2.0f * v[Attack] - 1.0f, sus = 2.0f * v[Sustain] - 1.0f, vol = toGain (output (v[Output]));
        const bool clip = v[SoftClip] >= 0.5f;
        const float fall = onePole (0.060, rate), slow = onePole (0.020, rate), tail = onePole (0.400, rate), glide = onePole (0.0004, rate);
        out.begin (vol);
        mix.begin (v[Mix]);
        float in = 0, most = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = right[i], x = std::max (std::max (std::abs (l), std::abs (r)), 1.0e-5f);
            // trois niveaux : le son ; le meme, qui monte lentement (ecart = l'attaque) ; le meme, qui descend lentement (ecart = la suite)
            level = x > level ? x : level + (x - level) * fall;
            rising = level > rising ? rising + (level - rising) * slow : level;
            falling = level > falling ? level : falling + (level - falling) * tail;
            const float a = std::clamp (toDb (level / rising) - kIgnored, 0.0f, kRange);
            const float s = std::clamp (toDb (falling / level) - kIgnored, 0.0f, kRange);
            trim += (atk * a + sus * s - trim) * glide;
            const float g = toGain (trim) * out.next (vol), m = mix.next (v[Mix]);
            float wl = l * g, wr = r * g;
            if (clip) { wl = softClip (wl); wr = softClip (wr); }
            left[i] = l + (wl - l) * m;
            right[i] = r + (wr - r) * m;
            const float pi = std::max (std::abs (l), std::abs (r)), po = std::max (std::abs (left[i]), std::abs (right[i]));
            in = std::max (in, pi);
            most = std::max (most, po);
            peakIn = std::max (peakIn, pi);
            peakOut = std::max (peakOut, po);
            if (++count >= every)
            {
                const int at = tracePos.load();
                before[(size_t) at] = peakIn;
                after[(size_t) at] = peakOut;
                tracePos = (at + 1) % kTrace;
                peakIn = peakOut = 0;
                count = 0;
            }
        }
        inPeak = in;
        outPeak = most;
        ++blocks;
    }

private:
    double rate = 48000;
    float level = 0, rising = 0, falling = 0, trim = 0, peakIn = 0, peakOut = 0;
    int every = 288, count = 0;
    Glide out, mix;
};
}

// ------------------------------------------------------------------------------------------------ Filter
namespace filt
{
enum { Cutoff, Resonance, Drive, LfoRate, LfoDepth, Follow, Mix, Type, Count };
enum { Low, High, Band, Notch };
constexpr int kTypes = 8, kRates = 8;
constexpr const char* kTypeNames[kTypes] { "Low 24", "Low 12", "High 24", "High 12", "Band 24", "Band 12", "Notch 24", "Notch 12" };
constexpr const char* kRateNames[kRates] { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" };
constexpr double kRateQuarters[kRates] { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125 };
inline int step (float v, int count) { return std::clamp ((int) std::lround (v * (float) (count - 1)), 0, count - 1); }
inline float stepValue (int i, int count) { return (float) i / (float) (count - 1); }
inline float cutoff (float v) { return 20.0f * std::pow (1000.0f, v); }              // 20 Hz a 20 kHz
struct Shape { int type; bool steep; };
inline Shape shape (float v) { const int t = step (v, kTypes); return { t / 2, t % 2 == 0 }; }
// Les facteurs de resonance des deux etages (12 dB : le second seul). A 0 : tout droit (Butterworth)
inline float sharp (float res, bool steep, int type) { return (steep && type < Band ? 1.3066f : 0.7071f) + 11.0f * res * res; }
constexpr float kFirst = 0.5412f;
// Plus la resonance monte, plus le reste baisse : la pointe ne depasse pas 10 dB environ (sur scene, elle ne hurle pas)
inline float tame (float q, float rest) { return std::sqrt (rest / q); }
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Cutoff: return hertz (cutoff (v));
        case LfoRate: return kRateNames[step (v, kRates)];
        case Type: return kTypeNames[step (v, kTypes)];
        case LfoDepth: case Follow: return centred (v);
        default: return percent (v);
    }
}
// La courbe (gain a la frequence f), pour la dessiner : la meme que le calcul du son
inline float response (float f, float fc, float res, Shape s)
{
    const float w = f / fc, ww = w * w, q = sharp (res, s.steep, s.type);
    const auto stage = [&] (float quality)
    {
        const float d = std::sqrt ((1 - ww) * (1 - ww) + ww / (quality * quality));
        return (s.type == Low ? 1.0f : s.type == High ? ww : s.type == Band ? w / quality : std::abs (1 - ww)) / d;
    };
    const float level = s.type < Band ? tame (q, sharp (0, s.steep, s.type)) : 1.0f;
    return level * stage (q) * (s.steep ? stage (s.type < Band ? kFirst : q) : 1.0f);
}

class Filter final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        state = {};
        env = 0;
        phase = 0;
        pitch.prepare (rate / kChunk);
        res.prepare (rate / kChunk);
        drive.prepare (rate);
        mix.prepare (rate);
        swap = 1;
        last = { -1, false };
    }
    void process (float* left, float* right, int n, const float* v, const SongTime& time) override
    {
        const double beats = kRateQuarters[step (v[LfoRate], kRates)], perSample = time.bpm / 60.0 / rate / beats;
        if (time.playing)                            // cale sur le morceau ; a l'arret, il tourne tout seul au meme tempo
            phase = time.quarter / beats - std::floor (time.quarter / beats);
        const float depth = 3.0f * (2.0f * v[LfoDepth] - 1.0f), follow = 4.0f * (2.0f * v[Follow] - 1.0f);   // octaves
        const float rise = onePole (0.004, rate), fall = onePole (0.120, rate);
        const Shape s = shape (v[Type]);
        if (s.type != last.type || s.steep != last.steep)   // autre type : fondu de 10 ms depuis le son d'entree, pas de claquement
        {
            swap = last.type < 0 ? 1.0f : 0.0f;
            last = s;
            state = {};
        }
        pitch.begin (v[Cutoff]);
        res.begin (v[Resonance]);
        drive.begin (v[Drive]);
        mix.begin (v[Mix]);
        const float swapStep = (float) (1.0 / (0.010 * rate));
        float in = 0, out = 0, fc = 1000;
        for (int at = 0; at < n; at += kChunk)
        {
            const int len = std::min (kChunk, n - at);
            const float lfo = (float) std::sin (2.0 * 3.14159265358979 * phase);
            phase += perSample * len;
            phase -= std::floor (phase);
            const float loud = std::clamp ((toDb (env) + 40.0f) / 40.0f, 0.0f, 1.0f);
            fc = std::clamp (cutoff (pitch.next (v[Cutoff])) * std::exp2 (depth * lfo + follow * loud), 20.0f, (float) std::min (20000.0, 0.45 * rate));
            const float q = sharp (res.next (v[Resonance]), s.steep, s.type), g = std::tan (kPi * (float) (fc / rate));
            const Stage first = stage (g, s.type < Band ? kFirst : q), second = stage (g, q);
            const float level = s.type < Band ? tame (q, sharp (0, s.steep, s.type)) : 1.0f;
            for (int i = at; i < at + len; ++i)
            {
                const float l = left[i], r = right[i], x = std::max (std::abs (l), std::abs (r));
                env += (x - env) * (x > env ? rise : fall);
                const float d = drive.next (v[Drive]), m = mix.next (v[Mix]) * swap;
                swap = std::min (1.0f, swap + swapStep);
                float wl = warm (l, d) * level, wr = warm (r, d) * level;
                if (s.steep)
                {
                    wl = run (0, first, wl, s.type);
                    wr = run (1, first, wr, s.type);
                }
                wl = run (2, second, wl, s.type);
                wr = run (3, second, wr, s.type);
                left[i] = l + (wl - l) * m;
                right[i] = r + (wr - r) * m;
                in = std::max (in, x);
                out = std::max (out, std::max (std::abs (left[i]), std::abs (right[i])));
            }
        }
        inPeak = in;
        outPeak = out;
        shown = fc;
        ++blocks;
    }

private:
    static constexpr int kChunk = 16;                // la frequence est recalculee toutes les 16 images
    struct Stage { float g, k, a; };
    static Stage stage (float g, float q) { return { g, 1.0f / q, 1.0f / (1.0f + g * (g + 1.0f / q)) }; }
    static float warm (float x, float d)             // Drive : 0 a 18 dB dans une saturation douce
    {
        if (d < 0.001f) return x;
        const float g = 1.0f + 7.0f * d * d, full = std::min (1.0f, d * 10.0f);
        return x + (std::tanh (g * x) * std::pow (g, -0.35f) - x) * full;
    }
    float run (int which, const Stage& s, float x, int type)
    {
        auto& z = state[(size_t) which];
        const float v3 = x - z[1], v1 = s.a * (z[0] + s.g * v3), v2 = z[1] + s.g * v1;
        z[0] = 2 * v1 - z[0];
        z[1] = 2 * v2 - z[1];
        return type == Low ? v2 : type == High ? x - s.k * v1 - v2 : type == Band ? s.k * v1 : x - s.k * v1;
    }
    double rate = 48000, phase = 0;
    std::array<std::array<float, 2>, 4> state {};
    float env = 0, swap = 1;
    Shape last { -1, false };
    Glide pitch, res, drive, mix;
};
}

// ------------------------------------------------------------------------------------------------ commun a Delay et Reverb
namespace space
{
inline float lowCut (float v) { return v < 0.005f ? 0.0f : 20.0f * std::pow (50.0f, v); }        // 20 Hz a 1 kHz
inline float highCut (float v) { return v > 0.995f ? 0.0f : 1000.0f * std::pow (20.0f, v); }     // 1 a 20 kHz ; 0 : pas de coupure
inline std::string cutText (float hz) { return hz <= 0 ? "Off" : hertz (hz); }
// Jusqu'a 50 %, l'effet monte et le son direct reste entier ; ensuite le direct descend
inline float dry (float mix) { return mix <= 0.5f ? 1.0f : 2.0f * (1.0f - mix); }
inline float wet (float mix) { return mix <= 0.5f ? 2.0f * mix : 1.0f; }

// Duck : l'effet baisse (24 dB au plus) tant que le son direct joue
struct Ducker
{
    void prepare (double rate) { up = onePole (0.004, rate); down = onePole (0.090, rate); slow = onePole (0.010, rate); env = 0; gain = 1; }
    float next (float in, float amount)
    {
        env += (in - env) * (in > env ? up : down);
        const float want = amount < 0.001f ? 1.0f : toGain (-24.0f * amount * std::clamp ((toDb (env) + 40.0f) / 24.0f, 0.0f, 1.0f));
        return gain += (want - gain) * slow;
    }
    float up = 1, down = 1, slow = 1, env = 0, gain = 1;
};
// Shift + MUTE : 5 ms pour se taire, puis 45 ms sourd (les sons s'arretent en 10 ms : leur fin ne doit pas laisser d'echo)
struct Hush
{
    void prepare (double rate) { fall = 1.0f / (float) (0.005 * rate); whole = (int) (0.05 * rate); left = 0; level = 1; }
    void begin (std::atomic<bool>& ask) { if (ask.exchange (false, std::memory_order_relaxed)) left = whole; }
    bool done() { if (left != 1) return false; left = 0; level = 1; return true; }   // vrai : vider maintenant
    float next()
    {
        if (left <= 0) return 1.0f;
        left = std::max (1, left - 1);
        return level = std::max (0.0f, level - fall);
    }
    float fall = 1, level = 1;
    int whole = 0, left = 0;
};
struct Ring                                          // une ligne a retard ; 1 <= d < taille
{
    void prepare (double samples) { size_t n = 64; while ((double) n < samples + 8) n *= 2; data.assign (n, 0.0f); mask = (unsigned) n - 1; }
    float at (unsigned w, float d) const             // place exacte : au bit pres (Hold, Freeze) ; entre deux : interpolee
    {
        const unsigned i = (unsigned) d;
        const float f = d - (float) i, a = data[(w - i) & mask], b = data[(w - i - 1) & mask];
        if (f < 1.0e-6f) return a;
        const float before = data[(w - i + 1) & mask], after = data[(w - i - 2) & mask];
        const float c1 = 0.5f * (b - before), c2 = before - 2.5f * a + 2.0f * b - 0.5f * after, c3 = 0.5f * (after - before) + 1.5f * (a - b);
        return ((c3 * f + c2) * f + c1) * f + a;
    }
    void clear() { std::fill (data.begin(), data.end(), 0.0f); }
    std::vector<float> data;
    unsigned mask = 0;
};
inline float tamed (float x) { const float a = std::abs (x); return a <= 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f), x); }   // jamais au-dela de +6 dB dans une boucle
}

// ------------------------------------------------------------------------------------------------ Delay
namespace delay
{
enum { Time, Feedback, LowCut, HighCut, Mod, Width, Duck, Mix, Mode, Hold, Count };
constexpr int kTimes = 14;
constexpr const char* kTimeNames[kTimes] { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/2 T", "1/4 D", "1/2", "1/2 D", "1 bar" };
constexpr double kQuarters[kTimes] { 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 4.0 / 3, 1.5, 2, 3, 4 };
constexpr double kLongest = 8.0;                     // secondes ; au-dela (tempo tres lent), la moitie
inline int time (float v) { return std::clamp ((int) std::lround (v * (kTimes - 1)), 0, kTimes - 1); }
inline float feedback (float v) { return 0.95f * v; }
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Time: return kTimeNames[time (v)];
        case Feedback: return percent (feedback (v));
        case LowCut: return space::cutText (space::lowCut (v));
        case HighCut: return space::cutText (space::highCut (v));
        case Mode: return v >= 0.5f ? "Ping-Pong" : "Stereo";
        case Hold: return v >= 0.5f ? "On" : "Off";
        default: return percent (v);
    }
}

class Delay final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        for (auto& l : line) l.prepare ((kLongest + 0.05) * rate);
        w = 0;
        to = from = 0;
        fade = 1;
        turn = 0;
        low = high = {};
        written = 0;
        hush.prepare (rate);
        duck.prepare (rate);
        for (auto* g : { &fb, &mod, &width, &mix, &ping, &hold }) g->prepare (rate, 0.03);
    }
    void process (float* left, float* right, int n, const float* v, const SongTime& song) override
    {
        double samples = kQuarters[time (v[Time])] * 60.0 / song.bpm * rate;
        while (samples > kLongest * rate) samples /= 2;
        const float want = (float) std::round (std::max (samples, 0.004 * rate));
        if (to <= 0) to = from = want;
        const float hz1 = space::lowCut (v[LowCut]), hz2 = space::highCut (v[HighCut]);
        const float kLow = hz1 <= 0 ? 0.0f : onePole (1.0 / (2.0 * 3.14159265358979 * hz1), rate), kHigh = hz2 <= 0 ? 1.0f : onePole (1.0 / (2.0 * 3.14159265358979 * hz2), rate);
        const float toFb = feedback (v[Feedback]), toPing = v[Mode] >= 0.5f ? 1.0f : 0.0f, toHold = v[Hold] >= 0.5f ? 1.0f : 0.0f;
        fb.begin (toFb); mod.begin (v[Mod]); width.begin (v[Width]); mix.begin (v[Mix]); ping.begin (toPing); hold.begin (toHold);
        hush.begin (silence);
        const float fadeStep = (float) (1.0 / (0.05 * rate)), deep = (float) (0.0025 * rate);
        const double spin = 2.0 * 3.14159265358979 * 0.55 / rate;
        const float lfoL = (float) std::sin (turn), lfoR = (float) std::cos (turn), nextL = (float) std::sin (turn + spin * n), nextR = (float) std::cos (turn + spin * n);
        turn = std::fmod (turn + spin * n, 2.0 * 3.14159265358979);
        float in = 0, out = 0;
        for (int i = 0; i < n; ++i, ++w)
        {
            if (hush.done())                         // (lignes trop longues pour etre videes ici : on ne relit que ce qui suit)
            {
                written = 0;
                low = high = {};
                for (unsigned k = 1; k < 4; ++k) for (auto& q : line) q.data[(w - k) & q.mask] = 0;
            }
            if (fade >= 1.0f && std::abs (want - to) > std::max (1.0f, to * 0.0005f))   // autre duree ou autre tempo : fondu, la hauteur ne bouge pas
            {
                from = to;
                to = want;
                fade = 0;
            }
            const float l = left[i], r = right[i], h = hold.next (toHold), p = ping.next (toPing), m = mix.next (v[Mix]), wide = width.next (v[Width]);
            const float md = mod.next (v[Mod]), depth = h > 0.999f || md < 0.002f ? 0.0f : deep * md * md * (1.0f - h), part = (float) i / (float) n;
            const std::array<float, 2> shift { depth * (1.0f + lfoL + (nextL - lfoL) * part), depth * (1.0f + lfoR + (nextR - lfoR) * part) };
            std::array<float, 2> echo {};
            const auto read = [&] (size_t c, float d) { return d > (float) written ? 0.0f : line[c].at (w, d); };
            if (fade < 1.0f)
            {
                const bool loop = h > 0.5f;          // Hold : un fondu qui n'ajoute jamais d'energie
                const float a = loop ? 1.0f - fade : std::sqrt (1.0f - fade), b = loop ? fade : std::sqrt (fade);
                for (size_t c = 0; c < 2; ++c) echo[c] = a * read (c, from + shift[c]) + b * read (c, to + shift[c]);
                fade = std::min (1.0f, fade + fadeStep);
            }
            else
                for (size_t c = 0; c < 2; ++c) echo[c] = read (c, to + shift[c]);
            for (size_t c = 0; c < 2; ++c)           // plus fin et plus sombre a chaque tour ; Hold : la boucle ne s'use pas
            {
                high[c] += (echo[c] - high[c]) * kHigh;
                low[c] += (high[c] - low[c]) * kLow;
                echo[c] += (high[c] - low[c] - echo[c]) * (h > 0.999f ? 0.0f : 1.0f - h);
            }
            const float back = fb.next (toFb) * (1.0f - h) + h, open = 1.0f - h, mono = 0.5f * (l + r);
            line[0].data[w & line[0].mask] = space::tamed (open * (l + (mono - l) * p) + back * (echo[0] + (echo[1] - echo[0]) * p));
            line[1].data[w & line[1].mask] = space::tamed (open * r * (1.0f - p) + back * (echo[1] + (echo[0] - echo[1]) * p));
            written = std::min (written + 1, 1 << 23);
            const float x = std::max (std::abs (l), std::abs (r)), level = hush.next() * space::wet (m) * duck.next (x, v[Duck]), direct = space::dry (m);
            const float mid = 0.5f * (echo[0] + echo[1]), side = 0.5f * (echo[0] - echo[1]) * wide;
            left[i] = l * direct + (mid + side) * level;
            right[i] = r * direct + (mid - side) * level;
            in = std::max (in, x);
            out = std::max (out, std::max (std::abs (left[i]), std::abs (right[i])));
        }
        inPeak = in;
        outPeak = out;
        ++blocks;
    }

private:
    double rate = 48000, turn = 0;
    std::array<space::Ring, 2> line;
    unsigned w = 0;
    int written = 0;                                 // ce que la ligne contient de bon
    float to = 0, from = 0, fade = 1;
    std::array<float, 2> low {}, high {};
    space::Ducker duck;
    space::Hush hush;
    Glide fb, mod, width, mix, ping, hold;
};
}

// ------------------------------------------------------------------------------------------------ Reverb
namespace reverb
{
enum { Size, Decay, PreDelay, LowCut, HighCut, Width, Duck, Mix, Type, Freeze, Count };
enum { Room, Hall, Plate };
constexpr int kTypes = 3, kLines = 16, kEarly = 6;
constexpr const char* kTypeNames[kTypes] { "Room", "Hall", "Plate" };
inline int type (float v) { return std::clamp ((int) std::lround (v * (kTypes - 1)), 0, kTypes - 1); }
inline float decay (float v) { return 0.2f * std::pow (60.0f, v); }                  // 0,2 a 12 s (le temps de perdre 60 dB)
inline float preDelay (float v) { return 0.25f * v * v; }                           // 0 a 250 ms
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Decay: return say (decay (v) < 10 ? "%.1f s" : "%.0f s", decay (v));
        case PreDelay: return say ("%.0f ms", 1000.0 * preDelay (v));
        case LowCut: return space::cutText (space::lowCut (v));
        case HighCut: return space::cutText (space::highCut (v));
        case Type: return kTypeNames[type (v)];
        case Freeze: return v >= 0.5f ? "On" : "Off";
        default: return percent (v);
    }
}
// Le caractere de chaque type : taille des lignes, aigus qui s'eteignent plus vite, premieres reflexions, diffusion, ondulation
struct Character { float small, big, bright, early, diffusion, spread, wave, level; };
constexpr Character kCharacters[kTypes] { { 0.28f, 0.95f, 0.45f, 0.48f, 0.62f, 0.55f, 0.16f, 0.82f }, { 0.65f, 1.90f, 0.40f, 0.30f, 0.66f, 1.00f, 0.30f, 1.12f }, { 0.36f, 0.95f, 0.72f, 0.0f, 0.72f, 0.75f, 0.24f, 0.95f } };

// 16 lignes a retard qui se renvoient le son (matrice de Hadamard : aucune energie creee), apres 4 diffuseurs par cote
class Reverb final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        for (auto& l : line) l.prepare (0.18 * rate);
        for (auto& p : pre) p.prepare (0.42 * rate);
        for (auto& side : diffuser) for (auto& d : side) d.prepare (0.03 * rate);
        hush.prepare (rate);
        turned = onePole (0.03, rate / kChunk);
        w = 0;
        now = next = {};
        fade = 1;
        ready = false;
        empty();
        for (int k = 0; k < kLines; ++k) phase[(size_t) k] = (double) k * 0.39;
        wave.fill (0);
        duck.prepare (rate);
        for (auto* g : { &width, &mix, &freeze }) g->prepare (rate, 0.04);
    }
    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        const Shape want = shape (type (v[Type]), v[Size], preDelay (v[PreDelay]));
        const Character& c = kCharacters[type (v[Type])];
        const std::array<float, 4> goal { decay (v[Decay]), c.bright, c.diffusion, c.level };
        if (! ready) { now = next = want; smooth = goal; ready = true; }
        const float toFreeze = v[Freeze] >= 0.5f ? 1.0f : 0.0f;
        const float hz1 = std::max (18.0f, space::lowCut (v[LowCut])), hz2 = space::highCut (v[HighCut]);   // (18 Hz : jamais de courant continu dans la boucle)
        const float lowG = std::tan (kPi * (float) std::min (0.45, hz1 / rate)), highG = std::tan (kPi * (float) std::min (0.45, (hz2 <= 0 ? 20000.0f : hz2) / rate));
        width.begin (v[Width]); mix.begin (v[Mix]); freeze.begin (toFreeze);
        hush.begin (silence);
        const float fadeStep = (float) (1.0 / (0.06 * rate));
        float in = 0, out = 0;
        for (int at = 0; at < n; at += kChunk)
        {
            const int len = std::min (kChunk, n - at);
            if (fade >= 1.0f && toFreeze < 0.5f && ! (want == next))   // autre taille, autre type : fondu, la hauteur ne bouge pas (Freeze : plus tard)
            {
                now = next;
                next = want;
                fade = 0;
            }
            // chaque ligne perd juste ce qu'il faut pour que le son dure `t60` (les aigus : moins longtemps)
            if (hush.done())
            {
                for (auto& q : line) q.clear();
                for (auto& q : pre) q.clear();
                for (auto& side : diffuser) for (auto& q : side) q.clear();
                empty();
            }
            for (size_t k = 0; k < smooth.size(); ++k) smooth[k] += (goal[k] - smooth[k]) * turned;
            const float h = freeze.now, t60 = smooth[0], diffusion = smooth[2];
            std::array<float, kLines> a, b, from, step;
            float kept = 0;
            for (size_t k = 0; k < kLines; ++k)
            {
                const float seconds = next.length[k] / (float) rate, lowGain = std::exp (-6.9077553f * seconds / t60), highGain = std::exp (-6.9077553f * seconds / (t60 * smooth[1]));
                const float pole = (lowGain - highGain) / (lowGain + highGain);
                kept += lowGain * lowGain;
                a[k] = pole * (1.0f - h);
                b[k] = lowGain * (1.0f - pole) * (1.0f - h) + 0.99999f * h;
                phase[k] += 2.0 * 3.14159265358979 * (0.31 + 0.047 * (double) k) * len / rate;
                if (phase[k] > 6.28318530717959) phase[k] -= 6.28318530717959;
                const float target = h > 0.0f || toFreeze > 0 ? 0.0f : (float) (c.wave * 0.001 * rate) * (1.0f + (float) std::sin (phase[k]));
                from[k] = wave[k];
                const float to = wave[k] + std::clamp (target - wave[k], -0.05f, 0.05f);   // Freeze : revient a une place exacte, sans saut
                step[k] = (to - wave[k]) / (float) len;
                wave[k] = to;
            }
            const float feed = 0.42f * smooth[3] * std::pow (std::max (1.0e-4f, 1.0f - kept / kLines), 0.35f);
            for (int i = at; i < at + len; ++i, ++w)
            {
                const float l = left[i], r = right[i], hold = freeze.next (toFreeze), open = 1.0f - hold;
                const std::array<float, 2> clean { cut (0, l, lowG, highG), cut (1, r, lowG, highG) };
                std::array<float, 2> x {}, first {};
                const float f0 = fade < 1.0f ? std::sqrt (1.0f - fade) : 0.0f, f1 = fade < 1.0f ? std::sqrt (fade) : 1.0f;
                const float g0 = 1.0f - fade, g1 = fade;   // dans la boucle : un fondu qui n'ajoute jamais d'energie
                for (size_t s = 0; s < 2; ++s)
                {
                    auto& p = pre[s];
                    p.data[w & p.mask] = clean[s];
                    x[s] = f1 * p.at (w, next.before) + (f0 > 0 ? f0 * p.at (w, now.before) : 0.0f);
                    if (next.earlyGain > 0 || (f0 > 0 && now.earlyGain > 0))
                        for (size_t e = 0; e < kEarly; ++e)
                            first[s] += f1 * next.earlyGain * kEarlyGains[e] * p.at (w, next.before + next.early[s][e]) + (f0 > 0 ? f0 * now.earlyGain * kEarlyGains[e] * p.at (w, now.before + now.early[s][e]) : 0.0f);
                    for (size_t d = 0; d < 4; ++d)   // diffuseurs : une attaque devient un nuage
                    {
                        auto& q = diffuser[s][d];
                        const float z = g1 * q.at (w, next.diffuse[s][d]) + (g0 > 0 ? g0 * q.at (w, now.diffuse[s][d]) : 0.0f), in1 = x[s] + diffusion * z;
                        q.data[w & q.mask] = in1;
                        x[s] = z - diffusion * in1;
                    }
                }
                std::array<float, kLines> y;
                for (size_t k = 0; k < kLines; ++k)
                {
                    const float d = from[k] + step[k] * (float) (i - at);
                    const float got = g1 * line[k].at (w, next.length[k] + d) + (g0 > 0 ? g0 * line[k].at (w, now.length[k] + d) : 0.0f);
                    y[k] = damp[k] = b[k] * got + a[k] * damp[k];
                }
                if (fade < 1.0f) fade = std::min (1.0f, fade + fadeStep);
                float wl = 0, wr = 0;
                for (size_t k = 0; k < kLines; k += 4)
                {
                    wl += y[k] - y[k + 2];
                    wr += y[k + 1] - y[k + 3];
                }
                for (size_t half = 1; half < kLines; half *= 2)
                    for (size_t k = 0; k < kLines; k += 2 * half)
                        for (size_t j = k; j < k + half; ++j)
                        {
                            const float p = y[j], q = y[j + half];
                            y[j] = p + q;
                            y[j + half] = p - q;
                        }
                const float inL = x[0] * feed * open, inR = x[1] * feed * open;
                for (size_t k = 0; k < kLines; ++k)
                    line[k].data[w & line[k].mask] = 0.25f * y[k] + (k & 1 ? inR : inL) * (k & 4 ? -1.0f : 1.0f);
                wl += first[0] * open;
                wr += first[1] * open;
                const float peak = std::max (std::abs (l), std::abs (r)), m = mix.next (v[Mix]), level = hush.next() * space::wet (m) * duck.next (peak, v[Duck]), direct = space::dry (m);
                const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width.next (v[Width]);
                left[i] = l * direct + (mid + side) * level;
                right[i] = r * direct + (mid - side) * level;
                in = std::max (in, peak);
                out = std::max (out, std::max (std::abs (left[i]), std::abs (right[i])));
            }
        }
        inPeak = in;
        outPeak = out;
        ++blocks;
    }

private:
    static constexpr int kChunk = 16;
    static constexpr std::array<float, kLines> kLengths { 23.3f, 26.9f, 29.3f, 31.7f, 34.1f, 37.9f, 41.3f, 43.7f, 47.9f, 52.1f, 56.3f, 61.1f, 65.7f, 71.3f, 78.1f, 85.9f };   // ms
    static constexpr float kDiffuse[2][4] { { 4.71f, 7.93f, 11.27f, 14.83f }, { 5.03f, 7.37f, 12.11f, 14.29f } };
    static constexpr float kEarlyTimes[2][kEarly] { { 7.1f, 13.9f, 19.3f, 29.7f, 37.1f, 47.3f }, { 9.3f, 11.7f, 22.9f, 27.1f, 41.9f, 44.7f } };
    static constexpr float kEarlyGains[kEarly] { 0.80f, -0.66f, 0.58f, 0.47f, -0.38f, 0.30f };
    struct Shape                                     // tout ce qui est une longueur, en echantillons entiers
    {
        std::array<float, kLines> length {};
        std::array<std::array<float, 4>, 2> diffuse {};
        std::array<std::array<float, kEarly>, 2> early {};
        float before = 1, earlyGain = 0;
        bool operator== (const Shape&) const = default;
    };
    Shape shape (int t, float size, float wait) const
    {
        const Character& c = kCharacters[t];
        const float ms = (float) (rate / 1000.0), scale = c.small + (c.big - c.small) * std::round (size * 200.0f) / 200.0f;
        Shape s;
        for (size_t k = 0; k < kLines; ++k)
            s.length[k] = 2.0f * std::round (0.5f * kLengths[k] * scale * ms) + (k % 3 == 1 ? 1.0f : 3.0f);   // longueurs impaires : moins de resonances communes
        for (size_t side = 0; side < 2; ++side)
        {
            for (size_t d = 0; d < 4; ++d) s.diffuse[side][d] = std::round (kDiffuse[side][d] * c.spread * ms);
            for (size_t e = 0; e < kEarly; ++e) s.early[side][e] = std::round (kEarlyTimes[side][e] * (0.35f + 1.4f * scale) * 0.8f * ms);
        }
        s.before = 1.0f + std::round (wait * (float) rate);
        s.earlyGain = c.early;
        return s;
    }
    void empty() { damp.fill (0); filter = {}; }
    struct Cut { float hp1 = 0, hp2 = 0, lp1 = 0, lp2 = 0; };
    float cut (size_t side, float x, float g1, float g2)   // Low Cut et High Cut, 12 dB par octave
    {
        auto& z = filter[side];
        const float a1 = 1.0f / (1.0f + g1 * (g1 + 1.4142f)), v3 = x - z.hp2, v1 = a1 * (z.hp1 + g1 * v3), v2 = z.hp2 + g1 * v1;
        z.hp1 = 2 * v1 - z.hp1;
        z.hp2 = 2 * v2 - z.hp2;
        const float y = x - 1.4142f * v1 - v2, a2 = 1.0f / (1.0f + g2 * (g2 + 1.4142f)), u3 = y - z.lp2, u1 = a2 * (z.lp1 + g2 * u3), u2 = z.lp2 + g2 * u1;
        z.lp1 = 2 * u1 - z.lp1;
        z.lp2 = 2 * u2 - z.lp2;
        return u2;
    }
    double rate = 48000;
    std::array<space::Ring, kLines> line;
    std::array<space::Ring, 2> pre;
    std::array<std::array<space::Ring, 4>, 2> diffuser;
    unsigned w = 0;
    Shape now, next;
    float fade = 1;
    bool ready = false;
    std::array<float, 4> smooth {};                  // Decay et caractere : glissent aussi
    float turned = 1;
    space::Hush hush;
    std::array<float, kLines> damp {}, wave {};
    std::array<double, kLines> phase {};
    std::array<Cut, 2> filter {};
    space::Ducker duck;
    Glide width, mix, freeze;
};
}

// ------------------------------------------------------------------------------------------------ Maximizer
namespace maxi
{
enum { Gain, Ceiling, Punch, Release, Auto, Same, Count };
constexpr const char* kId = "fuzzy.maximizer";
inline float gain (float v) { return 24.0f * v; }                                    // dB
inline float ceiling (float v) { return -12.0f + 12.0f * v; }                        // dB
inline float release (float v) { return 0.01f * std::pow (100.0f, v); }              // 10 ms a 1 s
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Gain: return gain (v) < 0.05f ? "0 dB" : say ("+%.1f dB", gain (v));
        case Ceiling: return ceiling (v) > -0.05f ? "0 dB" : say ("%.1f dB", ceiling (v));
        case Release: return say ("%.0f ms", 1000.0 * release (v));
        case Auto: case Same: return v >= 0.5f ? "On" : "Off";
        default: return percent (v);
    }
}

// La plus grande valeur des `size` dernieres
struct Highest
{
    void prepare (int n) { size = n; value.assign ((size_t) n + 1, 0.0f); when.assign ((size_t) n + 1, 0); first = count = 0; now = 0; }
    float next (float x)
    {
        const int all = size + 1;
        while (count > 0 && value[(size_t) ((first + count - 1) % all)] <= x) --count;
        value[(size_t) ((first + count) % all)] = x;
        when[(size_t) ((first + count) % all)] = now;
        ++count;
        if (now - when[(size_t) first] >= (unsigned) size) { first = (first + 1) % all; --count; }
        ++now;
        return value[(size_t) first];
    }
    std::vector<float> value;
    std::vector<unsigned> when;
    int size = 1, first = 0, count = 0;
    unsigned now = 0;
};
// La moyenne des `size` dernieres : une baisse qui arrive en douceur, mais finie quand la crete passe
struct Average
{
    void prepare (int n) { data.assign ((size_t) n, 0.0f); at = 0; sum = 0; }
    float next (float x)
    {
        sum += (double) x - (double) data[at];
        data[at] = x;
        at = at + 1 < data.size() ? at + 1 : 0;
        return (float) std::max (0.0, sum / (double) data.size());
    }
    std::vector<float> data;
    size_t at = 0;
    double sum = 0;
};
constexpr int kPhases = 4, kHalf = 12;               // le son vu 4 fois plus finement : les cretes entre deux echantillons
struct Sinc
{
    Sinc()
    {
        for (int p = 0; p < kPhases; ++p)
            for (int k = 0; k <= 2 * kHalf; ++k)
                up[(size_t) p][(size_t) k] = at ((double) k - kHalf + (double) p / kPhases);
        for (int u = 0; u <= 2 * kHalf * kPhases; ++u)
            down[(size_t) u] = at ((double) u / kPhases - kHalf) / (float) kPhases;
    }
    static float at (double d)
    {
        constexpr double pi = 3.14159265358979;
        if (std::abs (d) < 1.0e-9) return 1.0f;
        if (std::abs (d) >= kHalf || std::abs (d - std::round (d)) < 1.0e-9) return 0.0f;
        const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 20; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; } return sum; };
        const double x = d / kHalf;                  // fenetre de Kaiser : juste jusque dans les aigus
        return (float) (std::sin (pi * d) / (pi * d) * bessel (3.5 * std::sqrt (1 - x * x)) / bessel (3.5));
    }
    std::array<std::array<float, 2 * kHalf + 1>, kPhases> up {};
    std::array<float, 2 * kHalf * kPhases + 1> down {};
};
inline const Sinc& sinc() { static const Sinc table; return table; }

// Les derniers echantillons, toujours lisibles d'un trait (ecrits deux fois)
struct Line
{
    void prepare (int n) { size = n; data.assign ((size_t) (2 * n), 0.0f); at = 0; }
    void push (float x) { at = at == 0 ? size - 1 : at - 1; data[(size_t) at] = data[(size_t) (at + size)] = x; }
    const float* last() const { return data.data() + at; }   // last()[d] : il y a d echantillons
    std::vector<float> data;
    int size = 1, at = 0;
};

// Volume ressenti (norme ITU-R BS.1770) : le poids des frequences pour l'oreille, puis l'energie
struct Weight
{
    void prepare (double rate)
    {
        const double pi = 3.14159265358979;
        double k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196, vh = std::pow (10.0, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
        a = { (float) ((vh + vb * k / q + k * k) / a0), (float) (2 * (k * k - vh) / a0), (float) ((vh - vb * k / q + k * k) / a0), (float) (2 * (k * k - 1) / a0), (float) ((1 - k / q + k * k) / a0) };
        k = std::tan (pi * 38.13547087602444 / rate);
        q = 0.5003270373238773;
        a0 = 1 + k / q + k * k;
        b = { 1, -2, 1, (float) (2 * (k * k - 1) / a0), (float) ((1 - k / q + k * k) / a0) };
        z = {};
    }
    float next (size_t c, float x)
    {
        const float y = a[0] * x + z[c][0];
        z[c][0] = a[1] * x - a[3] * y + z[c][1];
        z[c][1] = a[2] * x - a[4] * y;
        const float w = b[0] * y + z[c][2];
        z[c][2] = b[1] * y - b[3] * w + z[c][3];
        z[c][3] = b[2] * y - b[4] * w;
        return w;
    }
    std::array<float, 5> a {}, b {};
    std::array<std::array<float, 4>, 2> z {};
};

// Deux etages. 1 : une baisse douce, prevue 0,75 ms d'avance ; les attaques peuvent en depasser un peu (Punch) et sont
// arrondies. 2 : un garde-fou tres rapide : rien ne depasse Ceiling, meme entre deux echantillons.
class Maximizer final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        sinc();
        ahead1 = std::max (8, (int) std::lround (0.00075 * rate));
        ahead2 = std::max (8, (int) std::lround (0.00060 * rate));
        for (auto& k : weight) k.prepare (rate);
        column = std::max (1, (int) (3.0 * rate / kTrace));
        slice = std::max (1, (int) (0.1 * rate));
        energy = {};
        sliceIn = sliceOut = 0;
        sliceLeft = slice;
        slices = 0;
        trimTo = 0;
        columnIn = columnOut = columnCut = 0;
        columnLeft = column;
        clean();
    }
    int latency() const override { return 3 * kHalf + ahead1 + ahead2 - 2; }
    bool leaving() const override { return ! wanted && mixIn > 0; }

    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        const float punch = v[Punch], room = 6.0f * punch;
        const bool automatic = v[Auto] >= 0.5f, same = v[Same] >= 0.5f;
        const float back = std::exp (-1.0f / (float) ((automatic ? 0.080 : (double) release (v[Release])) * rate)), back2 = std::exp (-1.0f / (float) (0.030 * rate));
        const float follow = onePole (0.4, rate), attack = onePole (0.012, rate), step = (float) (1.0 / (0.010 * rate));
        push.begin (toGain (gain (v[Gain])));
        top.begin (ceiling (v[Ceiling]));
        trim.begin (1);
        if (wanted && asleep) clean();               // rallume : rien de l'ancien son
        const auto& table = sinc();
        float in = 0, out = 0, most = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i % 16 == 0)                         // Ceiling glisse aussi
            {
                topDb = top.next (ceiling (v[Ceiling]));
                topGain = toGain (topDb);
            }
            const std::array<float, 2> dry { left[i], right[i] };
            const float g = push.next (toGain (gain (v[Gain])));
            // 1. la crete du son pousse, entre les echantillons aussi
            float peak = 0;
            for (size_t c = 0; c < 2; ++c)
            {
                raw[c].push (dry[c] * g);
                for (size_t p = 0; p < kPhases; ++p)
                {
                    const float x = p == 0 ? raw[c].last()[kHalf] : dot (table.up[p].data(), raw[c].last(), 2 * kHalf + 1);
                    fine[c][p].push (x);
                    peak = std::max (peak, std::abs (x));
                }
            }
            const float need = hold.next (peak > topGain ? toDb (peak) - topDb : 0.0f);   // tenu 12 ms : une basse ne fait pas trembler le volume
            quick = std::max (need, quick * back);
            slow += (quick - slow) * follow;         // Auto Release : revient vite, mais pas tout de suite entierement si le son reste fort
            const float held = automatic ? std::max (quick, slow) : quick;
            settled = held > settled ? settled + (held - settled) * attack : held;
            const float passing = std::min (held - settled, room);   // ce qu'une attaque a le droit de depasser
            const float bend = smoothBend.next (highestBend.next (passing));   // l'arrondi, seulement pendant une attaque
            knee = bend > 0 ? topGain * std::exp (-0.115129255f * 0.42f * bend) : topGain;
            const float cut1 = smooth1.next (highest1.next (std::max (0.0f, held - passing))), g1 = cut1 > 0 ? std::exp (-0.115129255f * cut1) : 1.0f;
            // l'attaque qui depasse encore est arrondie, a 4 fois la frequence (pas de sifflement)
            for (size_t c = 0; c < 2; ++c)
                for (size_t p = 0; p < kPhases; ++p)
                {
                    const float x = fine[c][p].last()[ahead1 - 1] * g1, y = rounded (x);
                    if (p == 0) base[c].push (x);
                    if (std::abs (y - x) > 0) rounding = 2 * kHalf + 2;
                    over[c].push (y - x);
                }
            std::array<float, 2> sound;
            float peak2 = 0;
            for (size_t c = 0; c < 2; ++c)
            {
                sound[c] = base[c].last()[kHalf];
                if (rounding > 0)                    // over[0] est la phase 3 : le centre est la phase 0 d'il y a kHalf echantillons
                    sound[c] += dot (table.down.data(), over[c].last() + (kPhases - 1), 2 * kHalf * kPhases + 1);
                held2[c].push (sound[c]);
                for (size_t p = 0; p < kPhases; ++p)
                    peak2 = std::max (peak2, std::abs (p == 0 ? held2[c].last()[kHalf] : dot (table.up[p].data(), held2[c].last(), 2 * kHalf + 1)));
            }
            rounding = std::max (0, rounding - 1);
            // 2. le garde-fou
            const float need2 = peak2 > topGain ? toDb (peak2) - topDb : 0.0f;
            guard = std::max (highest2.next (need2), guard * back2);
            const float cut2 = smooth2.next (guard), g2 = cut2 > 0 ? std::exp (-0.115129255f * cut2) : 1.0f;
            const float level = trim.next (same ? toGain (trimTo) : 1.0f);
            if (warming > 0) --warming;              // le fondu attend que le son retarde soit la
            else mixIn = wanted ? std::min (1.0f, mixIn + step) : std::max (0.0f, mixIn - step);
            float loud = 0;
            for (size_t c = 0; c < 2; ++c)
            {
                const float wet = held2[c].last()[kHalf + ahead2 - 1] * g2, a = weight[0].next (c, dry[c]), b = weight[1].next (c, wet);
                sliceIn += a * a;
                sliceOut += b * b;
                const float y = mixIn >= 1.0f ? wet * level : dry[c] + (wet * level - dry[c]) * mixIn;
                (c == 0 ? left : right)[i] = y;
                loud = std::max (loud, std::abs (y));
            }
            const float hot = std::max (std::abs (dry[0]), std::abs (dry[1])), cut12 = cut1 + cut2;
            in = std::max (in, hot);
            out = std::max (out, loud);
            most = std::max (most, cut12);
            columnIn = std::max (columnIn, hot * g);
            columnOut = std::max (columnOut, loud);
            columnCut = std::max (columnCut, cut12);
            if (--columnLeft <= 0)
            {
                const int at = tracePos.load (std::memory_order_relaxed);
                before[(size_t) at] = columnIn;
                after[(size_t) at] = columnOut;
                cut[(size_t) at] = columnCut;
                tracePos = (at + 1) % kTrace;
                columnIn = columnOut = columnCut = 0;
                columnLeft = column;
            }
            if (--sliceLeft <= 0) measure (level);
        }
        asleep = ! wanted && mixIn <= 0;
        inPeak = in;
        outPeak = out;
        shown = -most;
        ++blocks;
    }

private:
    static float dot (const float* a, const float* b, int n)
    {
        std::array<float, 4> s {};
        int k = 0;
        for (; k + 4 <= n; k += 4)
            for (int j = 0; j < 4; ++j) s[(size_t) j] += a[k + j] * b[k + j];
        for (; k < n; ++k) s[0] += a[k] * b[k];
        return s[0] + s[1] + s[2] + s[3];
    }
    float rounded (float x) const
    {
        const float a = std::abs (x);
        if (a <= knee) return x;
        const float soft = topGain - knee;
        return std::copysign (soft < 1.0e-5f ? topGain : knee + soft * std::tanh ((a - knee) / soft), x);
    }
    void measure (float level)                       // toutes les 100 ms, sur les 3 dernieres secondes
    {
        energy[(size_t) (slices % 30)] = { sliceIn / slice, sliceOut / slice };
        ++slices;
        sliceIn = sliceOut = 0;
        sliceLeft = slice;
        double a = 0, b = 0;
        const int count = std::min (30, slices);
        for (int k = 0; k < count; ++k) { a += energy[(size_t) k][0]; b += energy[(size_t) k][1]; }
        a /= count;
        b /= count;
        if (a > 1.0e-6 && b > 1.0e-7)                // (silence : la correction ne bouge plus)
            trimTo = std::clamp ((float) (10 * std::log10 (a / b)), -30.0f, 0.0f);
        loudness = (float) (-0.691 + 10 * std::log10 (std::max (1.0e-10, b))) + toDb (level);
    }
    void clean()
    {
        for (size_t c = 0; c < 2; ++c)
        {
            raw[c].prepare (2 * kHalf + 1);
            for (auto& p : fine[c]) p.prepare (ahead1);
            base[c].prepare (kHalf + 1);
            over[c].prepare ((2 * kHalf + 1) * kPhases + kPhases);
            held2[c].prepare (std::max (2 * kHalf + 1, kHalf + ahead2));
        }
        hold.prepare ((int) (0.0125 * rate));
        highest1.prepare (ahead1);
        smooth1.prepare (ahead1);
        highestBend.prepare (ahead1);
        smoothBend.prepare (ahead1);
        highest2.prepare (ahead2);
        smooth2.prepare (ahead2);
        quick = slow = settled = guard = 0;
        warming = latency() + kHalf;
        mixIn = 0;
        asleep = false;
        rounding = 0;
        push.prepare (rate, 0.02);
        top.prepare (rate / 16, 0.02);
        trim.prepare (rate, 0.10);
    }

    double rate = 48000;
    int ahead1 = 40, ahead2 = 32;
    std::array<Line, 2> raw, base, over, held2;
    std::array<std::array<Line, kPhases>, 2> fine;
    Highest hold, highest1, highest2, highestBend;
    Average smooth1, smooth2, smoothBend;
    float quick = 0, slow = 0, settled = 0, guard = 0, topDb = 0, topGain = 1, knee = 1;
    int rounding = 0;
    Glide push, top, trim;
    float mixIn = 0;                                 // 0 : le son direct ; 1 : celui du Maximizer
    int warming = 0;
    bool asleep = false;
    std::array<Weight, 2> weight;
    std::array<std::array<double, 2>, 30> energy {};
    double sliceIn = 0, sliceOut = 0;
    float trimTo = 0, columnIn = 0, columnOut = 0, columnCut = 0;
    int slice = 4800, sliceLeft = 4800, slices = 0, column = 400, columnLeft = 400;
};
}

// ------------------------------------------------------------------------------------------------ EQ
namespace eq
{
// Les 8 premiers : la 1re page PARAMS de la Maschine
enum { LowCut, LowGain, Mid1Freq, Mid1Gain, Mid2Freq, Mid2Gain, HighGain, HighCut, LowFreq, Mid1Width, Mid2Width, HighFreq, Output, Count };
enum Band { CutLow, Low, Mid1, Mid2, High, CutHigh, kBands };
struct Place { int freq, gain, width; float from, to; };     // reglages d'une bande (-1 : elle ne l'a pas), et ses frequences (Hz)
constexpr Place kPlaces[kBands] { { LowCut, -1, -1, 20, 1000 }, { LowFreq, LowGain, -1, 30, 600 }, { Mid1Freq, Mid1Gain, Mid1Width, 40, 16000 },
                                  { Mid2Freq, Mid2Gain, Mid2Width, 40, 16000 }, { HighFreq, HighGain, -1, 1500, 16000 }, { HighCut, -1, -1, 1000, 20000 } };
constexpr const char* kBandNames[kBands] { "Low Cut", "Low", "Mid 1", "Mid 2", "High", "High Cut" };
inline float hz (int band, float v) { return kPlaces[band].from * std::pow (kPlaces[band].to / kPlaces[band].from, v); }
inline float place (int band, float f) { return std::clamp (std::log (f / kPlaces[band].from) / std::log (kPlaces[band].to / kPlaces[band].from), 0.0f, 1.0f); }
inline float gain (float v) { return 30.0f * (v - 0.5f); }                            // -15 a +15 dB
inline float lift (float db) { return 0.5f + db / 30.0f; }
inline float width (float v) { return 0.2f * std::pow (15.0f, v); }                   // 0,2 a 3 octaves
inline float wide (float octaves) { return std::log (octaves / 0.2f) / std::log (15.0f); }
inline float output (float v) { return 24.0f * (v - 0.5f); }
inline bool off (int band, float v) { return band == CutLow ? v < 0.005f : band == CutHigh && v > 0.995f; }
inline std::string decibels (float db) { return std::abs (db) < 0.05f ? "0 dB" : say ("%+.1f dB", db); }
inline std::string text (int p, float v)
{
    for (int b = 0; b < kBands; ++b)
    {
        if (p == kPlaces[b].freq) return off (b, v) ? "Off" : hertz (hz (b, v));
        if (p == kPlaces[b].gain) return decibels (gain (v));
        if (p == kPlaces[b].width) return say ("%.1f oct", width (v));
    }
    return decibels (output (v));
}

// Un filtre a deux poles (TPT : reste stable quand on le tourne en jouant) ; la courbe est calculee avec les memes nombres
struct Shape
{
    float g = 0, k = 1, m0 = 1, m1 = 0, m2 = 0, a1 = 1, a2 = 0, a3 = 0;
    Shape& ready() { a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; return *this; }
    float response (float frequency, double rate) const
    {
        const double w = std::tan (3.14159265358979 * std::min (0.4999, (double) frequency / rate)) / (double) g, re = 1 - w * w, im = (double) k * w;
        const double up = (double) m0 * re + (double) m2, side = (double) m0 * im + (double) m1 * w;
        return (float) std::sqrt ((up * up + side * side) / (re * re + im * im));
    }
};
inline Shape shape (int band, int stage, float frequency, float db, float octaves, double rate)
{
    Shape s;
    const float t = std::tan (kPi * (float) std::min (0.46, (double) frequency / rate)), a = std::pow (10.0f, db / 40.0f);
    s.g = t;
    if (band == CutLow || band == CutHigh)           // 24 dB par octave : deux filtres
    {
        s.k = stage == 0 ? 1.8477591f : 0.7653669f;
        if (band == CutLow) { s.m1 = -s.k; s.m2 = -1; }
        else { s.m0 = 0; s.m2 = 1; }
    }
    else if (band == Low) { s.g = t / std::sqrt (a); s.k = 1.4142136f; s.m1 = s.k * (a - 1); s.m2 = a * a - 1; }
    else if (band == High) { s.g = t * std::sqrt (a); s.k = 1.4142136f; s.m0 = a * a; s.m1 = s.k * (1 - a) * a; s.m2 = 1 - a * a; }
    else { s.k = 2.0f * std::sinh (0.34657359f * octaves) / a; s.m1 = s.k * (a * a - 1); }
    return s.ready();
}
// Ce que l'EQ fait a cette frequence (dB)
inline float response (float frequency, const float* v, double rate)
{
    float db = output (v[Output]);
    for (int b = 0; b < kBands; ++b)
    {
        const auto& p = kPlaces[b];
        const bool cut = p.gain < 0;
        if (cut ? off (b, v[p.freq]) : std::abs (gain (v[p.gain])) < 0.001f) continue;
        for (int stage = 0; stage < (cut ? 2 : 1); ++stage)
            db += toDb (shape (b, stage, hz (b, v[p.freq]), cut ? 0 : gain (v[p.gain]), p.width < 0 ? 1 : width (v[p.width]), rate).response (frequency, rate));
    }
    return db;
}

class Equalizer final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        seen.rate = (float) rate;
        fresh = true;
        state = {};
        part = {};
        slide = onePole (0.02, rate / kChunk);
        level.prepare (rate);
    }
    const Scope* scope() const override { return &seen; }
    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        if (fresh)
        {
            std::copy (v, v + Count, now.begin());
            for (int b : { (int) CutLow, (int) CutHigh }) part[(size_t) b] = off (b, v[kPlaces[b].freq]) ? 0.0f : 1.0f;
            fresh = false;
        }
        const float out = toGain (output (v[Output])), step = (float) (1.0 / (0.02 * rate));
        level.begin (out);
        float in = 0, high = 0;
        unsigned w = seen.at.load (std::memory_order_relaxed);
        for (int at = 0; at < n; at += kChunk)
        {
            const int len = std::min (kChunk, n - at);
            for (size_t k = 0; k < Count; ++k)       // tout glisse (20 ms) ; arrive tout pres : exactement la
                now[k] = std::abs (v[k] - now[k]) < 1.0e-4f ? v[k] : now[k] + (v[k] - now[k]) * slide;
            std::array<bool, kBands> works {};
            for (int b = 0; b < kBands; ++b)
            {
                const auto& p = kPlaces[b];
                const bool cut = p.gain < 0;
                works[(size_t) b] = cut ? part[(size_t) b] > 0 || ! off (b, v[p.freq]) : std::abs (gain (now[(size_t) p.gain])) > 0.0005f;
                if (! works[(size_t) b]) { state[(size_t) b] = {}; continue; }
                for (int stage = 0; stage < (cut ? 2 : 1); ++stage)
                    shapes[(size_t) b][(size_t) stage] = shape (b, stage, hz (b, now[(size_t) p.freq]), cut ? 0 : gain (now[(size_t) p.gain]), p.width < 0 ? 1 : width (now[(size_t) p.width]), rate);
            }
            for (int i = at; i < at + len; ++i)
            {
                std::array<float, 2> x { left[i], right[i] };
                in = std::max (in, std::max (std::abs (x[0]), std::abs (x[1])));
                for (size_t b = 0; b < kBands; ++b)
                {
                    if (! works[b]) continue;
                    const bool cut = b == CutLow || b == CutHigh;
                    if (cut)                         // allume ou eteint : fondu
                        part[b] = off ((int) b, v[kPlaces[b].freq]) ? std::max (0.0f, part[b] - step) : std::min (1.0f, part[b] + step);
                    for (size_t c = 0; c < 2; ++c)
                    {
                        float y = x[c];
                        for (size_t stage = 0; stage < (cut ? 2u : 1u); ++stage)
                        {
                            const auto& s = shapes[b][stage];
                            auto& z = state[b][stage][c];
                            const float v3 = y - z[1], v1 = s.a1 * z[0] + s.a2 * v3, v2 = z[1] + s.a2 * z[0] + s.a3 * v3;
                            z[0] = 2 * v1 - z[0];
                            z[1] = 2 * v2 - z[1];
                            y = s.m0 * y + s.m1 * v1 + s.m2 * v2;
                        }
                        x[c] = cut && part[b] < 1.0f ? x[c] + (y - x[c]) * part[b] : y;
                    }
                }
                const float g = level.next (out);
                if (std::abs (g - out) < 1.0e-4f) level.now = out;   // arrive : exactement la
                left[i] = x[0] * g;
                right[i] = x[1] * g;
                high = std::max (high, std::max (std::abs (left[i]), std::abs (right[i])));
                seen.data[w % Scope::kSize].store (0.5f * (left[i] + right[i]), std::memory_order_relaxed);
                ++w;
            }
        }
        seen.at.store (w, std::memory_order_release);
        inPeak = in;
        outPeak = high;
        ++blocks;
    }

private:
    static constexpr int kChunk = 16;
    double rate = 48000;
    bool fresh = true;
    float slide = 1;
    std::array<float, Count> now {};
    std::array<float, kBands> part {};
    std::array<std::array<Shape, 2>, kBands> shapes {};
    std::array<std::array<std::array<std::array<float, 2>, 2>, 2>, kBands> state {};
    Glide level;
    Scope seen;
};

// Un preset : Low Cut (Hz, 0 : Off), Low, Mid 1, Mid 2, High, High Cut (Hz, 0 : Off), Output
struct Bell { float hz, db, octaves; };
struct Shelf { float hz, db; };
inline std::vector<float> preset (float lowCut, Shelf low, Bell mid1, Bell mid2, Shelf high, float highCut, float out)
{
    std::vector<float> v ((size_t) Count);
    v[LowCut] = lowCut <= 0 ? 0.0f : place (CutLow, lowCut);
    v[HighCut] = highCut <= 0 ? 1.0f : place (CutHigh, highCut);
    v[LowFreq] = place (Low, low.hz);
    v[LowGain] = lift (low.db);
    v[Mid1Freq] = place (Mid1, mid1.hz);
    v[Mid1Gain] = lift (mid1.db);
    v[Mid1Width] = wide (mid1.octaves);
    v[Mid2Freq] = place (Mid2, mid2.hz);
    v[Mid2Gain] = lift (mid2.db);
    v[Mid2Width] = wide (mid2.octaves);
    v[HighFreq] = place (High, high.hz);
    v[HighGain] = lift (high.db);
    v[Output] = 0.5f + out / 24.0f;
    return v;
}
}

}
#include "bass.h"
#include "synth.h"
namespace fzfx
{
// ------------------------------------------------------------------------------------------------ la liste
template <typename T> std::unique_ptr<Core> makeCore() { return std::make_unique<T>(); }

inline const std::vector<Spec>& all()
{
    static const std::vector<Spec> list {
        { "fuzzy.compressor", "Fuzzy Compressor",
          { { "threshold", "Threshold", 0.625f }, { "ratio", "Ratio", 0.3244f }, { "attack", "Attack", 0.6667f }, { "release", "Release", 0.5396f },
            { "knee", "Knee", 0.5f }, { "makeup", "Makeup", 0.0f }, { "mix", "Mix", 1.0f }, { "lowcut", "Low Cut", 0.0f }, { "key", "Side-chain", 0.0f, comp::kKeys, false, false, true } },
          { { "Default", { 0.625f, 0.3244f, 0.6667f, 0.5396f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f } },
            { "Drum Glue", { 0.62f, 0.33f, 0.80f, 0.50f, 0.60f, 0.10f, 1.0f, 0.45f, 0.0f } },
            { "Punchy Drums", { 0.52f, 0.46f, 0.83f, 0.35f, 0.30f, 0.20f, 1.0f, 0.30f, 0.0f } },
            { "Steady Bass", { 0.50f, 0.46f, 0.55f, 0.55f, 0.50f, 0.25f, 1.0f, 0.0f, 0.0f } },
            { "Vocal", { 0.52f, 0.36f, 0.50f, 0.55f, 0.70f, 0.22f, 1.0f, 0.60f, 0.0f } },
            { "Parallel Crush", { 0.25f, 0.75f, 0.20f, 0.45f, 0.20f, 0.60f, 0.35f, 0.0f, 0.0f } },
            { "Gentle Master", { 0.72f, 0.20f, 0.85f, 0.60f, 1.00f, 0.05f, 1.0f, 0.50f, 0.0f } },
            { "Kick Ducks Bass", { 0.58f, 0.51f, 0.3333f, 0.59f, 0.25f, 0.0f, 1.0f, 0.0f, 0.0f } },
            { "Soft Duck", { 0.71f, 0.32f, 0.57f, 0.54f, 0.50f, 0.0f, 1.0f, 0.0f, 0.0f } },
            { "Hard Pump", { 0.38f, 0.76f, 0.16f, 0.77f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f } } },
          comp::text, makeCore<comp::Compressor> },
        { "fuzzy.transient", "Fuzzy Transient",
          { { "attack", "Attack", 0.5f, 0, true }, { "sustain", "Sustain", 0.5f, 0, true }, { "output", "Output", 0.5f, 0, true }, { "mix", "Mix", 1.0f }, { "softclip", "Soft Clip", 0.0f, 2 } },
          { { "Default", { 0.5f, 0.5f, 0.5f, 1.0f, 0.0f } },
            { "Snappy Kick", { 0.80f, 0.30f, 0.50f, 1.0f, 1.0f } },
            { "Tight Drums", { 0.60f, 0.20f, 0.50f, 1.0f, 0.0f } },
            { "Big Room", { 0.55f, 0.80f, 0.45f, 1.0f, 1.0f } },
            { "Soft Hits", { 0.25f, 0.55f, 0.55f, 1.0f, 0.0f } },
            { "Loud Snare", { 0.75f, 0.60f, 0.62f, 1.0f, 1.0f } } },
          trans::text, makeCore<trans::Transient> },
        { "fuzzy.filter", "Fuzzy Filter",
          { { "cutoff", "Cutoff", 1.0f }, { "resonance", "Resonance", 0.0f }, { "drive", "Drive", 0.0f }, { "lforate", "LFO Rate", 4.0f / 7.0f, filt::kRates },
            { "lfodepth", "LFO Depth", 0.5f, 0, true }, { "follow", "Follow", 0.5f, 0, true }, { "mix", "Mix", 1.0f }, { "type", "Type", 0.0f, filt::kTypes } },
          { { "Default", { 1.0f, 0.0f, 0.0f, 4.0f / 7.0f, 0.5f, 0.5f, 1.0f, 0.0f } },
            { "Slow Wah", { 0.55f, 0.45f, 0.20f, 3.0f / 7.0f, 0.62f, 0.5f, 1.0f, 0.0f } },
            { "Auto Wah", { 0.38f, 0.60f, 0.25f, 4.0f / 7.0f, 0.5f, 0.85f, 1.0f, 4.0f / 7.0f } },
            { "Dark Bass", { 0.45f, 0.30f, 0.45f, 4.0f / 7.0f, 0.5f, 0.62f, 1.0f, 0.0f } },
            { "1/8 Pulse", { 0.60f, 0.40f, 0.10f, 5.0f / 7.0f, 0.80f, 0.5f, 1.0f, 0.0f } },
            { "Thin Radio", { 0.63f, 0.20f, 0.50f, 4.0f / 7.0f, 0.5f, 0.5f, 1.0f, 5.0f / 7.0f } },
            { "Low Cut 100 Hz", { 0.233f, 0.0f, 0.0f, 4.0f / 7.0f, 0.5f, 0.5f, 1.0f, 2.0f / 7.0f } } },
          filt::text, makeCore<filt::Filter> },
        { "fuzzy.delay", "Fuzzy Delay",
          { { "time", "Time", 7.0f / 13.0f, delay::kTimes }, { "feedback", "Feedback", 0.50f }, { "lowcut", "Low Cut", 0.35f }, { "highcut", "High Cut", 0.62f },
            { "mod", "Mod", 0.10f }, { "width", "Width", 1.0f }, { "duck", "Duck", 0.0f }, { "mix", "Mix", 0.30f }, { "mode", "Mode", 1.0f, 2 }, { "hold", "Hold", 0.0f, 2 } },
          { { "Default", { 7.0f / 13.0f, 0.50f, 0.35f, 0.62f, 0.10f, 1.0f, 0.0f, 0.30f, 1.0f, 0.0f } },
            { "Clean Eighths", { 5.0f / 13.0f, 0.42f, 0.30f, 0.85f, 0.0f, 0.70f, 0.40f, 0.30f, 0.0f, 0.0f } },
            { "Slapback", { 0.0f, 0.10f, 0.20f, 0.70f, 0.0f, 0.60f, 0.0f, 0.25f, 0.0f, 0.0f } },
            { "Dub Echo", { 8.0f / 13.0f, 0.78f, 0.55f, 0.32f, 0.45f, 0.80f, 0.25f, 0.25f, 0.0f, 0.0f } },
            { "Triplet Rain", { 3.0f / 13.0f, 0.62f, 0.45f, 0.75f, 0.15f, 1.0f, 0.30f, 0.25f, 1.0f, 0.0f } },
            { "Wide Quarter", { 8.0f / 13.0f, 0.45f, 0.40f, 0.80f, 0.25f, 1.0f, 0.45f, 0.25f, 1.0f, 0.0f } },
            { "Worn Tape", { 5.0f / 13.0f, 0.65f, 0.50f, 0.25f, 0.80f, 0.70f, 0.0f, 0.25f, 0.0f, 0.0f } } },
          delay::text, makeCore<delay::Delay>, delay::Mix },
        { "fuzzy.reverb", "Fuzzy Reverb",
          { { "size", "Size", 0.60f }, { "decay", "Decay", 0.52f }, { "predelay", "Pre-Delay", 0.12f }, { "lowcut", "Low Cut", 0.45f }, { "highcut", "High Cut", 0.60f },
            { "width", "Width", 1.0f }, { "duck", "Duck", 0.0f }, { "mix", "Mix", 0.25f }, { "type", "Type", 0.5f, reverb::kTypes }, { "freeze", "Freeze", 0.0f, 2 } },
          { { "Default", { 0.60f, 0.52f, 0.12f, 0.45f, 0.60f, 1.0f, 0.0f, 0.25f, 0.5f, 0.0f } },
            { "Warm Hall", { 0.65f, 0.60f, 0.30f, 0.50f, 0.50f, 1.0f, 0.0f, 0.20f, 0.5f, 0.0f } },
            { "Drum Room", { 0.40f, 0.28f, 0.0f, 0.42f, 0.78f, 0.90f, 0.0f, 0.20f, 0.0f, 0.0f } },
            { "Bright Plate", { 0.60f, 0.50f, 0.22f, 0.58f, 0.92f, 1.0f, 0.0f, 0.20f, 1.0f, 0.0f } },
            { "Vocal Plate", { 0.50f, 0.45f, 0.45f, 0.62f, 0.72f, 1.0f, 0.35f, 0.20f, 1.0f, 0.0f } },
            { "Endless Pad", { 1.0f, 0.93f, 0.35f, 0.60f, 0.55f, 1.0f, 0.30f, 0.20f, 0.5f, 0.0f } },
            { "Small and Dark", { 0.15f, 0.30f, 0.0f, 0.40f, 0.30f, 0.80f, 0.0f, 0.20f, 0.0f, 0.0f } } },
          reverb::text, makeCore<reverb::Reverb>, reverb::Mix },
        { maxi::kId, "Fuzzy Maximizer",
          { { "gain", "Gain", 0.0f }, { "ceiling", "Ceiling", 11.0f / 12.0f }, { "punch", "Punch", 0.40f }, { "release", "Release", 0.50f }, { "auto", "Auto Release", 1.0f, 2 },
            { "same", "Same Level", 0.0f, 2, false, true } },
          { { "Default", { 0.0f, 11.0f / 12.0f, 0.40f, 0.50f, 1.0f, 0.0f } },
            { "Loud and Clean", { 0.25f, 11.0f / 12.0f, 0.40f, 0.50f, 1.0f, 0.0f } },
            { "Gentle Lift", { 0.125f, 11.0f / 12.0f, 0.15f, 0.65f, 1.0f, 0.0f } },
            { "Punchy Drums", { 0.29f, 11.0f / 12.0f, 1.0f, 0.35f, 0.0f, 0.0f } },
            { "Very Loud", { 0.42f, 0.97f, 0.60f, 0.40f, 1.0f, 0.0f } },
            { "Safety Only", { 0.0f, 0.975f, 0.0f, 0.55f, 1.0f, 0.0f } } },
          maxi::text, makeCore<maxi::Maximizer> },
        { "fuzzy.eq", "Fuzzy EQ",
          { { "lowcut", "Low Cut", 0.0f }, { "lowgain", "Low Gain", 0.5f, 0, true }, { "mid1freq", "Mid 1 Freq", eq::place (eq::Mid1, 400) }, { "mid1gain", "Mid 1 Gain", 0.5f, 0, true },
            { "mid2freq", "Mid 2 Freq", eq::place (eq::Mid2, 2500) }, { "mid2gain", "Mid 2 Gain", 0.5f, 0, true }, { "highgain", "High Gain", 0.5f, 0, true }, { "highcut", "High Cut", 1.0f },
            { "lowfreq", "Low Freq", eq::place (eq::Low, 120) }, { "mid1width", "Mid 1 Width", eq::wide (1) }, { "mid2width", "Mid 2 Width", eq::wide (1) },
            { "highfreq", "High Freq", eq::place (eq::High, 8000) }, { "output", "Output", 0.5f, 0, true } },
          { { "Default", eq::preset (0, { 120, 0 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 8000, 0 }, 0, 0) },
            { "Less Mud", eq::preset (35, { 120, 0 }, { 300, -4.5f, 1.2f }, { 3000, 1.5f, 1.5f }, { 9000, 1.5f }, 0, 0) },
            { "Kick Weight", eq::preset (28, { 120, 0 }, { 60, 4, 0.9f }, { 350, -4, 1.2f }, { 5000, 2 }, 0, -1) },
            { "Snare Body", eq::preset (90, { 120, 0 }, { 200, 3, 1 }, { 4500, 3, 1.4f }, { 10000, 1 }, 0, -1) },
            { "Clear Voice", eq::preset (100, { 160, 0 }, { 300, -3, 1.2f }, { 3500, 3, 1.5f }, { 10000, 2 }, 0, 0) },
            { "Room for the Bass", eq::preset (120, { 220, -3 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 8000, 0 }, 0, 0) },
            { "Air", eq::preset (0, { 120, 0 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 12000, 4 }, 0, 0) },
            { "Warm and Soft", eq::preset (0, { 140, 2.5f }, { 400, 0, 1 }, { 3000, -2.5f, 1.8f }, { 7000, -2 }, 14000, 0) },
            { "Phone", eq::preset (450, { 120, 0 }, { 800, 2, 1 }, { 1800, 6, 1 }, { 8000, 0 }, 3000, -2) } },
          eq::text, makeCore<eq::Equalizer> },
        // SY1 : reglages dans l'ordre Cutoff, Resonance, Filter Env, Filter Decay, Sub, Fat, Drive, Volume | Wave, Octave, Attack, Decay, Sustain, Release, Glide, Velocity
        { "fuzzy.bass", "Fuzzy Bass",
          { { "cutoff", "Cutoff", 0.42f }, { "resonance", "Resonance", 0.20f }, { "filterenv", "Filter Env", 0.40f }, { "filterdecay", "Filter Decay", 0.42f }, { "sub", "Sub", 0.45f },
            { "fat", "Fat", 0.20f }, { "drive", "Drive", 0.25f }, { "volume", "Volume", 0.75f }, { "wave", "Wave", 0.0f, bass::kWaves }, { "octave", "Octave", 1.0f / 3.0f, bass::kOctaves },
            { "attack", "Attack", 0.05f }, { "decay", "Decay", 0.55f }, { "sustain", "Sustain", 0.70f }, { "release", "Release", 0.25f }, { "glide", "Glide", 0.0f }, { "velocity", "Velocity", 0.50f } },
          { { "Default", { 0.42f, 0.20f, 0.40f, 0.42f, 0.45f, 0.20f, 0.25f, 0.75f, 0.0f, 1.0f / 3, 0.05f, 0.55f, 0.70f, 0.25f, 0.0f, 0.50f } },
            { "Deep Sub", { 0.40f, 0.0f, 0.10f, 0.35f, 0.30f, 0.0f, 0.05f, 0.80f, 1.0f, 1.0f / 3, 0.12f, 0.60f, 0.90f, 0.35f, 0.30f, 0.30f } },
            { "Acid Line", { 0.30f, 0.82f, 0.62f, 0.38f, 0.0f, 0.0f, 0.45f, 0.83f, 0.0f, 1.0f / 3, 0.0f, 0.55f, 0.45f, 0.10f, 0.52f, 0.60f } },
            { "Reese", { 0.50f, 0.15f, 0.12f, 0.60f, 0.35f, 1.0f, 0.30f, 0.72f, 0.0f, 1.0f / 3, 0.20f, 0.60f, 1.0f, 0.45f, 0.35f, 0.30f } },
            { "Funk Pluck", { 0.36f, 0.45f, 0.58f, 0.28f, 0.25f, 0.10f, 0.20f, 0.87f, 1.0f / 3, 1.0f / 3, 0.0f, 0.42f, 0.15f, 0.15f, 0.0f, 0.80f } },
            { "Hollow Square", { 0.48f, 0.25f, 0.25f, 0.45f, 0.55f, 0.0f, 0.15f, 0.75f, 1.0f / 3, 1.0f / 3, 0.05f, 0.50f, 0.75f, 0.25f, 0.0f, 0.45f } },
            { "Growl", { 0.45f, 0.50f, 0.45f, 0.62f, 0.40f, 0.45f, 0.90f, 0.66f, 0.0f, 1.0f / 3, 0.10f, 0.60f, 0.85f, 0.30f, 0.30f, 0.50f } },
            { "Soft Triangle", { 0.55f, 0.10f, 0.15f, 0.40f, 0.30f, 0.15f, 0.10f, 0.80f, 2.0f / 3, 1.0f / 3, 0.15f, 0.55f, 0.80f, 0.35f, 0.0f, 0.50f } },
            { "Long Boom", { 0.45f, 0.0f, 0.35f, 0.15f, 0.0f, 0.0f, 0.35f, 0.80f, 1.0f, 1.0f / 3, 0.0f, 0.85f, 0.0f, 0.50f, 0.25f, 0.30f } },
            { "Rubber", { 0.33f, 0.62f, 0.50f, 0.50f, 0.40f, 0.10f, 0.20f, 0.75f, 2.0f / 3, 1.0f / 3, 0.10f, 0.50f, 0.60f, 0.25f, 0.40f, 0.65f } } },
          bass::text, makeCore<bass::Bass>, -1, true },
        // SY2 : Cutoff, Resonance, Filter Env, Filter Decay, Unison, Chorus, LFO Depth, Volume | Attack, Decay, Sustain, Release, LFO Rate, LFO To, Width, Drive
        //       | Wave 1, Wave 2, Mix 2, Tune 2, Octave, Play, Glide, Velocity
        { "fuzzy.synth", "Fuzzy Synth",
          { { "cutoff", "Cutoff", 0.48f }, { "resonance", "Resonance", 0.15f }, { "filterenv", "Filter Env", 0.25f }, { "filterdecay", "Filter Decay", 0.55f }, { "unison", "Unison", 0.35f },
            { "chorus", "Chorus", 0.40f }, { "lfodepth", "LFO Depth", 0.20f }, { "volume", "Volume", 0.70f }, { "attack", "Attack", 0.62f }, { "decay", "Decay", 0.60f }, { "sustain", "Sustain", 0.75f },
            { "release", "Release", 0.58f }, { "lforate", "LFO Rate", 0.20f, poly::kRates }, { "lfoto", "LFO To", 0.0f, poly::kTargets }, { "width", "Width", 0.70f }, { "drive", "Drive", 0.10f },
            { "wave1", "Wave 1", 0.0f, bass::kWaves }, { "wave2", "Wave 2", 1.0f / 3, bass::kWaves }, { "mix2", "Mix 2", 0.45f }, { "tune2", "Tune 2", 0.5f, poly::kTunes, true },
            { "octave", "Octave", 2.0f / 3, bass::kOctaves }, { "play", "Play", 0.0f, 2 }, { "glide", "Glide", 0.0f }, { "velocity", "Velocity", 0.40f } },
          { { "Default", { 0.48f, 0.15f, 0.25f, 0.55f, 0.35f, 0.4f, 0.2f, 0.7f, 0.62f, 0.6f, 0.75f, 0.58f, 0.2f, 0.0f, 0.7f, 0.1f, 0.0f, 1.0f / 3, 0.45f, 12.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.4f } },
            { "Slow Strings", { 0.55f, 0.05f, 0.1f, 0.6f, 0.7f, 0.55f, 0.12f, 0.68f, 0.74f, 0.6f, 0.9f, 0.66f, 0.1f, 0.0f, 0.9f, 0.05f, 0.0f, 0.0f, 0.5f, 12.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.3f } },
            { "House Stab", { 0.5f, 0.3f, 0.45f, 0.38f, 0.45f, 0.2f, 0.0f, 0.76f, 0.0f, 0.42f, 0.1f, 0.36f, 0.5f, 0.0f, 0.7f, 0.25f, 0.0f, 0.0f, 0.6f, 19.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.6f } },
            { "Bright Lead", { 0.66f, 0.25f, 0.25f, 0.5f, 0.55f, 0.25f, 0.18f, 0.86f, 0.1f, 0.55f, 0.8f, 0.42f, 0.7f, 0.5f, 0.6f, 0.3f, 0.0f, 1.0f / 3, 0.4f, 12.0f / 24, 2.0f / 3, 1.0f, 0.45f, 0.4f } },
            { "Pluck", { 0.42f, 0.25f, 0.55f, 0.32f, 0.2f, 0.25f, 0.0f, 0.78f, 0.0f, 0.4f, 0.0f, 0.42f, 0.5f, 0.0f, 0.6f, 0.1f, 0.0f, 2.0f / 3, 0.4f, 24.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.7f } },
            { "Glass Bell", { 0.75f, 0.0f, 0.15f, 0.5f, 0.1f, 0.5f, 0.08f, 0.62f, 0.0f, 0.62f, 0.0f, 0.66f, 0.3f, 0.5f, 0.8f, 0.0f, 1.0f, 1.0f, 0.45f, 24.0f / 24, 1.0f, 0.0f, 0.0f, 0.6f } },
            { "Soft Organ", { 0.6f, 0.0f, 0.0f, 0.5f, 0.0f, 0.6f, 0.1f, 0.56f, 0.15f, 0.5f, 1.0f, 0.3f, 0.5f, 1.0f, 0.6f, 0.1f, 1.0f, 1.0f / 3, 0.35f, 24.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.1f } },
            { "Hollow Pad", { 0.45f, 0.2f, 0.15f, 0.65f, 0.25f, 0.65f, 0.3f, 0.64f, 0.72f, 0.6f, 0.85f, 0.64f, 0.1f, 0.0f, 1.0f, 0.0f, 1.0f / 3, 2.0f / 3, 0.6f, 0.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.3f } },
            { "Trance Gate", { 0.62f, 0.15f, 0.2f, 0.55f, 0.9f, 0.3f, 1.0f, 0.72f, 0.2f, 0.6f, 1.0f, 0.45f, 1.0f, 1.0f, 1.0f, 0.15f, 0.0f, 0.0f, 0.6f, 12.0f / 24, 2.0f / 3, 0.0f, 0.0f, 0.2f } },
            { "Fat Fifths", { 0.4f, 0.35f, 0.4f, 0.5f, 0.6f, 0.15f, 0.0f, 0.7f, 0.1f, 0.6f, 0.7f, 0.45f, 0.3f, 0.0f, 0.7f, 0.5f, 0.0f, 0.0f, 0.8f, 19.0f / 24, 1.0f / 3, 0.0f, 0.0f, 0.5f } },
            { "Wobble", { 0.35f, 0.45f, 0.1f, 0.5f, 0.4f, 0.1f, 0.85f, 0.90f, 0.05f, 0.6f, 0.95f, 0.35f, 0.8f, 0.0f, 0.5f, 0.45f, 0.0f, 1.0f / 3, 0.6f, 12.0f / 24, 1.0f / 3, 1.0f, 0.3f, 0.3f } } },
          poly::text, makeCore<poly::Synth>, -1, true },
    };
    return list;
}
inline const Spec* find (const std::string& id)
{
    for (const Spec& s : all())
        if (id == s.id)
            return &s;
    return nullptr;
}
} // namespace fzfx
