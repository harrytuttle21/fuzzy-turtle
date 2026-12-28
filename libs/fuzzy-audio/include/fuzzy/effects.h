// fuzzy : effets maison (FX1, 28/12/2026) : Compressor, Transient, Filter. Seulement les calculs, sans JUCE ni Qt : la meme
// source pourra servir a un vrai plugin ou a une autre appli de la suite. Licence : GPLv3.
//
// Un reglage va de 0 a 1 (comme un parametre de plugin) ; `text` dit sa valeur en clair. process() traite left / right sur
// place, sans allocation ni verrou (moteur audio) ; aucun de ces effets ne retarde le son.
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
constexpr int kMaxParams = 12;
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
};
struct Preset { const char* name; std::vector<float> values; };

// Le morceau, pour ce qui est cale sur le tempo
struct SongTime { double bpm = 120, quarter = 0; bool playing = false; };   // quarter : place, en noires

class Core
{
public:
    virtual ~Core() = default;
    virtual void prepare (double sampleRate) = 0;    // remet aussi tout a zero
    virtual void process (float* left, float* right, int n, const float* values, const SongTime& time) = 0;

    // Pour la fenetre (fil principal), ecrit par le moteur audio
    std::atomic<float> inPeak { 0 }, outPeak { 0 };  // cretes du dernier bloc
    std::atomic<float> shown { 0 };                  // Compressor : reduction (dB, <= 0) ; Filter : frequence du moment (Hz)
    std::atomic<unsigned> blocks { 0 };              // avance tant que l'effet travaille
    static constexpr int kTrace = 340;               // Transient : ce qui vient de passer, avant et apres
    std::array<std::atomic<float>, kTrace> before {}, after {};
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
enum { Threshold, Ratio, Attack, Release, Knee, Makeup, Mix, LowCut, Count };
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
    }
    void process (float* left, float* right, int n, const float* v, const SongTime&) override
    {
        const float thr = threshold (v[Threshold]), slp = slope (v[Ratio]), kn = knee (v[Knee]);
        const float up = onePole (attack (v[Attack]), rate), down = onePole (release (v[Release]), rate);
        const float make = toGain (makeup (v[Makeup])), cut = lowCut (v[LowCut]);
        const float g = std::tan (kPi * std::min (0.45f, (float) (cut / rate))), a1 = 1.0f / (1.0f + g * (g + 1.4142f));
        gain.begin (make);
        mix.begin (v[Mix]);
        float in = 0, out = 0, most = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = right[i];
            float kl = l, kr = r;                    // ce qui commande la compression : sans les graves si Low Cut
            if (cut > 0)
            {
                kl = highPass (0, l, g, a1);
                kr = highPass (1, r, g, a1);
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
        }
        inPeak = in;
        outPeak = out;
        shown = -most;
        ++blocks;
    }

private:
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

// ------------------------------------------------------------------------------------------------ la liste
template <typename T> std::unique_ptr<Core> makeCore() { return std::make_unique<T>(); }

inline const std::vector<Spec>& all()
{
    static const std::vector<Spec> list {
        { "fuzzy.compressor", "Fuzzy Compressor",
          { { "threshold", "Threshold", 0.625f }, { "ratio", "Ratio", 0.3244f }, { "attack", "Attack", 0.6667f }, { "release", "Release", 0.5396f },
            { "knee", "Knee", 0.5f }, { "makeup", "Makeup", 0.0f }, { "mix", "Mix", 1.0f }, { "lowcut", "Low Cut", 0.0f } },
          { { "Default", { 0.625f, 0.3244f, 0.6667f, 0.5396f, 0.5f, 0.0f, 1.0f, 0.0f } },
            { "Drum Glue", { 0.62f, 0.33f, 0.80f, 0.50f, 0.60f, 0.10f, 1.0f, 0.45f } },
            { "Punchy Drums", { 0.52f, 0.46f, 0.83f, 0.35f, 0.30f, 0.20f, 1.0f, 0.30f } },
            { "Steady Bass", { 0.50f, 0.46f, 0.55f, 0.55f, 0.50f, 0.25f, 1.0f, 0.0f } },
            { "Vocal", { 0.52f, 0.36f, 0.50f, 0.55f, 0.70f, 0.22f, 1.0f, 0.60f } },
            { "Parallel Crush", { 0.25f, 0.75f, 0.20f, 0.45f, 0.20f, 0.60f, 0.35f, 0.0f } },
            { "Gentle Master", { 0.72f, 0.20f, 0.85f, 0.60f, 1.00f, 0.05f, 1.0f, 0.50f } } },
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
