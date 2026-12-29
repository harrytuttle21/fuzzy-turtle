// fuzzy : Live FX (PF1, 29/12/2026) : les effets de jeu, a la toute fin du master, tenus au doigt sur un ruban. Un effet choisi, une
// place sur le ruban (0 a 1), quatre reglages. Doigt leve : le son redevient normal (Return, ou la fin de l'echo et de la reverb).
// Tant que rien n'est touche, le son n'est pas change du tout. Seulement les calculs et les textes, sans JUCE ni Qt : le moteur
// et l'appli lisent la meme liste. PF1a : Filter, Crush, Echo, Reverb. PF1b : Pitch, Tape Stop, Stutter, Reverse (replay.h).
// Licence : GPLv3.
#pragma once

#include "replay.h"

#include <cstdint>
#include <utility>

namespace fzfx::live
{
enum Fx { Pitch, TapeStop, FilterFx, Crush, Stutter, ReverseFx, Echo, ReverbFx, kCount };
constexpr int kKnobs = 4, kMarks = 5;
constexpr const char* kFamilies[] { "PITCH", "MOD", "PERFORM" };   // les boutons de la Maschine

struct Knob
{
    const char* name;
    float start;
    int steps;                                       // 0 : continu
    std::string (*text)(float);
};
struct Info
{
    const char* id;                                  // garde dans les reglages de l'appli : ne jamais le changer
    const char* name;
    int family;
    bool middle;                                     // le milieu du ruban : rien ne change
    const char* note;
    std::array<const char*, kMarks> marks;           // sous le ruban, de gauche a droite
    std::array<Knob, kKnobs> knobs;
};

// ---- les reglages en clair
template <size_t N> int choice (float v, const float (&)[N]) { return std::clamp ((int) std::lround (v * (float) (N - 1)), 0, (int) N - 1); }
constexpr float kRange[] { 2, 5, 7, 12, 24 };        // Pitch, en demi-tons
constexpr float kRestart[] { 0, 1, 4 }, kStart[] { 0, 0.25f, 0.5f, 1 };              // en noires
constexpr const char* kRestartNames[] { "Now", "1/4", "1 bar" };
constexpr const char* kStartNames[] { "Now", "1/16", "1/8", "1/4" };
inline float range (float v) { return kRange[choice (v, kRange)]; }
inline float grain (float v) { return 0.02f * std::pow (7.5f, v); }                   // 20 a 150 ms
inline float tapeCut (float v) { return v < 0.005f ? 0.0f : 20.0f * std::pow (25.0f, v); }                 // Reverse, Low Cut : Off, 20 a 500 Hz
inline std::string rangeText (float v) { return say ("%.0f st", range (v)); }
inline std::string grainText (float v) { return say ("%.0f ms", 1000.0 * grain (v)); }
inline std::string restartText (float v) { return kRestartNames[choice (v, kRestart)]; }
inline std::string startText (float v) { return kStartNames[choice (v, kStart)]; }
inline std::string tapeCutText (float v) { return v < 0.005f ? "Off" : hertz (tapeCut (v)); }
inline float back (float v) { return 0.02f * std::pow (50.0f, v); }                  // Return : 20 ms a 1 s
inline std::string backText (float v) { return say ("%.0f ms", 1000.0 * back (v)); }
inline std::string slopeText (float v) { return v >= 0.5f ? "24 dB" : "12 dB"; }
constexpr int kEchoTimes = 5;
constexpr int kEchoTime[kEchoTimes] { 2, 5, 7, 8, 10 };                               // parmi ceux de Fuzzy Delay : 1/16, 1/8, 1/8 D, 1/4, 1/4 D
inline int echoTime (float v) { return kEchoTime[std::clamp ((int) std::lround (v * (kEchoTimes - 1)), 0, kEchoTimes - 1)]; }
inline std::string echoText (float v) { return delay::kTimeNames[echoTime (v)]; }
inline std::string feedbackText (float v) { return percent (delay::feedback (v)); }
inline std::string decayText (float v) { return say ("%.1f s", reverb::decay (v)); }
inline std::string lowCutText (float v) { return space::cutText (space::lowCut (v)); }
inline std::string highCutText (float v) { return space::cutText (space::highCut (v)); }

inline const std::array<Info, kCount>& effects()
{
    static const Knob mix { "Mix", 1.0f, 0, percent }, start { "Start", 2.0f / 3, 4, startText };
    static const Knob ret { "Return", 0.30f, 0, backText };
    static const std::array<Info, kCount> list { {
        { "pitch", "Pitch", 0, true, "Middle: normal. The tempo does not change", { "", "", "", "", "" },
          { { { "Range", 0.75f, 5, rangeText }, { "Grain", 0.35f, 0, grainText }, mix, ret } } },
        { "tapestop", "Tape Stop", 0, false, "Slide right: the song slows down, down to a full stop", { "100 %", "75 %", "50 %", "25 %", "Stop" },
          { { { "Inertia", 0.45f, 0, backText }, { "Noise", 0.0f, 0, percent }, { "Restart", 0.5f, 3, restartText }, ret } } },
        { "filter", "Filter", 1, true, "Middle: normal. Left: the bass stays. Right: the highs stay", { "Low pass", "", "Normal", "", "High pass" },
          { { { "Resonance", 0.25f, 0, percent }, { "Drive", 0.10f, 0, percent }, { "Slope", 1.0f, 2, slopeText }, ret } } },
        { "crush", "Crush", 1, false, "Slide right: fewer bits, then a lower sample rate", { "Clean", "", "", "", "Broken" },
          { { { "Tone", 1.0f, 0, highCutText }, { "Drive", 0.20f, 0, percent }, { "Mix", 1.0f, 0, percent }, ret } } },
        { "stutter", "Stutter", 2, false, "Repeats what just played. Slide right: shorter and shorter", { "", "", "", "", "" },
          { { { "Gate", 0.85f, 0, percent }, { "Fade", 0.0f, 0, percent }, mix, start } } },
        { "reverse", "Reverse", 2, false, "Plays what just played, backwards", { "", "", "", "", "" },
          { { { "Fade", 0.15f, 0, percent }, { "Low Cut", 0.0f, 0, tapeCutText }, mix, start } } },
        { "echo", "Echo", 2, false, "Slide right: more echo. Let go: the echoes die away", { "Dry", "25 %", "50 %", "75 %", "100 %" },
          { { { "Time", 0.5f, kEchoTimes, echoText }, { "Feedback", 0.65f, 0, feedbackText }, { "Low Cut", 0.55f, 0, lowCutText }, { "High Cut", 0.60f, 0, highCutText } } } },
        { "reverb", "Reverb", 2, false, "Slide right: the song moves away. Let go: the tail rings out", { "Dry", "25 %", "50 %", "75 %", "100 %" },
          { { { "Decay", 0.65f, 0, decayText }, { "Low Cut", 0.60f, 0, lowCutText }, { "High Cut", 0.60f, 0, highCutText }, { "Width", 1.0f, 0, percent } } } } } };
    return list;
}

// ---- le ruban en clair
constexpr float kStill = 0.03f;                      // autour du milieu : rien
inline float lowHz (float x) { return 60.0f * std::pow (300.0f, std::clamp (2 * x, 0.0f, 1.0f)); }          // 60 Hz a 18 kHz (milieu)
inline float highHz (float x) { return 20.0f * std::pow (400.0f, std::clamp (2 * x - 1, 0.0f, 1.0f)); }     // 20 Hz (milieu) a 8 kHz
inline float bits (float x) { return 16.0f - 13.0f * x; }
inline float hold (float x) { return 44100.0f * std::pow (0.07f, x); }                                      // 44 a 3 kHz
constexpr const char* kStutterNames[kStutters] { "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/64" };
constexpr const char* kReverseNames[kReverses] { "1 bar", "1/2", "1/4", "1/8" };
inline int cells (int fx) { return fx == Stutter ? kStutters : fx == ReverseFx ? kReverses : 0; }            // 0 : un ruban continu
inline const char* cellName (int fx, int c) { return fx == Stutter ? kStutterNames[c] : kReverseNames[c]; }
inline float semitones (float x, float rangeKnob) { return std::abs (x - 0.5f) < 0.02f ? 0.0f : (2 * x - 1) * range (rangeKnob); }
// Sous le ruban : Pitch suit son reglage Range
inline std::string mark (int fx, int m, float firstKnob)
{
    if (fx != Pitch) return effects()[(size_t) fx].marks[(size_t) m];
    const float s = range (firstKnob) * (float) (m - 2) / 2;
    return m == 2 ? "Normal" : fzfx::say (s == std::floor (s) ? "%+.0f" : "%+.1f", s);
}
inline std::string say (int fx, float x, float firstKnob)
{
    switch (fx)
    {
        case Pitch: { const float s = semitones (x, firstKnob); return s == 0 ? "Normal" : fzfx::say ("%+.1f semitones", s); }
        case TapeStop: return x > 0.985f ? "Stopped" : "Speed " + percent (1 - x);
        case Stutter: return std::string ("Repeat ") + kStutterNames[cell (x, kStutters)];
        case ReverseFx: return std::string ("Backwards, by ") + kReverseNames[cell (x, kReverses)];
        case FilterFx: return std::abs (x - 0.5f) < kStill ? "Normal" : x < 0.5f ? "Low pass " + hertz (lowHz (x)) : "High pass " + hertz (highHz (x));
        case Crush: return x < 0.005f ? "Clean" : fzfx::say ("%.0f bits, ", bits (x)) + hertz (hold (x));
        case Echo: return "Echo " + percent (x);
        case ReverbFx: return "Reverb " + percent (x);
        default: return "";
    }
}

// ------------------------------------------------------------------------------------------------ le son
class Master
{
public:
    Master() { for (int f = 0; f < kCount; ++f) for (int k = 0; k < kKnobs; ++k) knobs[(size_t) f][(size_t) k] = effects()[(size_t) f].knobs[(size_t) k].start; }

    // --- n'importe quel fil
    void strip (int fx, float x, bool on)            // en un seul mot : l'effet, la place et le doigt changent ensemble
    {
        if (fx < 0 || fx >= kCount || ! std::isfinite (x)) return;
        const auto at = (std::uint32_t) std::lround (65535.0f * std::clamp (x, 0.0f, 1.0f));
        finger.store (at | (std::uint32_t) fx << 16 | (on ? 1u << 24 : 0u));
    }
    void set (int fx, int knob, float v)
    {
        if (fx >= 0 && fx < kCount && knob >= 0 && knob < kKnobs && std::isfinite (v))
            knobs[(size_t) fx][(size_t) knob].store (std::clamp (v, 0.0f, 1.0f));
    }

    // --- fil audio
    // L'effet choisi rejoue ce qui vient de passer : le moteur appelle process meme sans doigt, pour qu'il l'ecoute
    bool listening() const { const int f = (int) (finger.load() >> 16 & 0xff); return f == Pitch || f == TapeStop || f == Stutter || f == ReverseFx; }
    void rest() { if (past.from != past.now) past.skip (0); }   // pas appele ce bloc : ce qui est garde n'est plus « juste avant »
    void panic()                                     // Shift + MUTE : plus de doigt, plus de queue
    {
        finger.store (finger.load() & 0xffffffu);
        stutter.stop();
        reverse.stop();
        tape.stop();
        if (ringing[Echo] > 0) echo.silence.store (true);
        if (ringing[ReverbFx] > 0) room.silence.store (true);
    }
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        for (Core* c : { (Core*) &low, (Core*) &high, (Core*) &echo, (Core*) &room }) c->prepare (rate);
        place = { 0.5f, 0, 0.5f, 0, 0, 0, 0, 0 };
        past.prepare (rate);
        shifter.prepare (rate);
        tape.prepare (rate);
        stutter.prepare (rate);
        reverse.prepare (rate);
        ringing = {};
        tone = {};
        turn = 1;
        heldL = heldR = 0;
    }
    bool busy() const                                // faux : le son n'est pas touche
    {
        if (finger.load() >> 24 || shifter.busy() || tape.busy() || stutter.busy() || reverse.busy()) return true;
        for (int f = 0; f < kCount; ++f) if (! still (f) || ringing[(size_t) f] > 0) return true;
        return false;
    }
    void process (float* left, float* right, int n, const SongTime& song)
    {
        if (! busy() && ! listening()) return;
        Beat beat { 60.0 / song.bpm * rate, song.quarter, song.playing };
        for (int at = 0; at < n; at += kPart)
        {
            if (song.playing) beat.quarter = song.quarter + at / beat.perQuarter;
            const int count = std::min (kPart, n - at);
            past.write (left + at, right + at, count);
            if (busy()) part (left + at, right + at, count, song, beat);
        }
    }

private:
    static constexpr int kPart = 32;
    static float neutral (int f) { return f == FilterFx || f == Pitch ? 0.5f : 0.0f; }
    bool still (int f) const { return place[(size_t) f] == neutral (f); }
    float knob (int f, int k) const { return knobs[(size_t) f][(size_t) k].load (std::memory_order_relaxed); }

    // La place glisse vers le doigt (8 ms : pas de craquement), ou revient au repos : en Return pour Filter et Crush, vite pour les autres
    void slide (int f, bool on, float x, int n)
    {
        float& p = place[(size_t) f];
        if (on)
        {
            p += (x - p) * (1.0f - std::exp (-(float) n / (float) (0.008 * rate)));
            if (std::abs (x - p) < 1.0e-4f) p = x;
            from[(size_t) f] = p;
            return;
        }
        const float home = neutral (f), time = f == FilterFx || f == Crush || f == Pitch ? back (knob (f, 3)) : 0.03f;
        const float step = std::abs (from[(size_t) f] - home) * (float) n / (float) (time * rate);
        p = p > home ? std::max (home, p - step) : std::min (home, p + step);
        if (std::abs (p - home) < 1.0e-5f) p = home;
    }

    void part (float* left, float* right, int n, const SongTime& song, const Beat& beat)
    {
        const std::uint32_t now = finger.load();
        const int fx = (int) (now >> 16 & 0xff);
        const bool on = now >> 24;
        const float x = (float) (now & 0xffff) / 65535.0f;
        std::array<float, kCount> before = place;
        for (int f = 0; f < kCount; ++f)
            if (f != TapeStop && f != Stutter && f != ReverseFx) slide (f, on && f == fx, x, n);
        const float st = semitones (place[Pitch], knob (Pitch, 0));
        shifter.process (past, left, right, n, st != 0, st, grain (knob (Pitch, 1)), knob (Pitch, 2));
        tape.process (past, left, right, n, beat, on && fx == TapeStop, x > 0.985f ? 1.0f : x, back (knob (TapeStop, 0)), knob (TapeStop, 1), kRestart[choice (knob (TapeStop, 2), kRestart)], back (knob (TapeStop, 3)));
        reverse.process (past, left, right, n, beat, on && fx == ReverseFx, x, knob (ReverseFx, 0), tapeCut (knob (ReverseFx, 1)), knob (ReverseFx, 2), kStart[choice (knob (ReverseFx, 3), kStart)]);
        stutter.process (past, left, right, n, beat, on && fx == Stutter, x, std::max (0.05f, knob (Stutter, 0)), knob (Stutter, 1), knob (Stutter, 2), kStart[choice (knob (Stutter, 3), kStart)]);
        if (! (before[FilterFx] == 0.5f && still (FilterFx))) filter (left, right, n, before[FilterFx], song);
        if (! (before[Crush] == 0 && still (Crush))) crush (left, right, n, before[Crush]);
        if (! (before[Echo] == 0 && still (Echo)) || ringing[Echo] > 0) send (Echo, left, right, n, before[Echo], song);
        if (! (before[ReverbFx] == 0 && still (ReverbFx)) || ringing[ReverbFx] > 0) send (ReverbFx, left, right, n, before[ReverbFx], song);
    }

    // Deux filtres l'un apres l'autre : celui de gauche s'efface au milieu, celui de droite aussi. Pas de changement de type, donc pas de saut
    void filter (float* left, float* right, int n, float was, const SongTime& song)
    {
        const float res = knob (FilterFx, 0), drive = knob (FilterFx, 1);
        const bool steep = knob (FilterFx, 2) >= 0.5f;
        const auto amount = [] (float away) { return std::clamp ((away - 0.005f) / (kStill - 0.005f), 0.0f, 1.0f); };
        const auto run = [&] (filt::Filter& f, int type, float hz, float a, float b, bool& idle)
        {
            if (a <= 0 && b <= 0)
            {
                if (! std::exchange (idle, true)) f.prepare (rate);   // fini : le prochain geste part de zero
                return;
            }
            idle = false;
            std::array<float, kPart> l, r;
            std::copy (left, left + n, l.begin());
            std::copy (right, right + n, r.begin());
            const float v[filt::Count] { std::log10 (hz / 20) / 3, res, drive, 0, 0.5f, 0.5f, 1.0f, filt::stepValue (type * 2 + (steep ? 0 : 1), filt::kTypes) };
            f.process (l.data(), r.data(), n, v, song);
            for (int i = 0; i < n; ++i)
            {
                const float m = a + (b - a) * (float) (i + 1) / (float) n;
                left[i] += (l[(size_t) i] - left[i]) * m;
                right[i] += (r[(size_t) i] - right[i]) * m;
            }
        };
        const float p = place[FilterFx];
        run (low, filt::Low, lowHz (p), amount (0.5f - was), amount (0.5f - p), lowIdle);
        run (high, filt::High, highHz (p), amount (was - 0.5f), amount (p - 0.5f), highIdle);
    }

    void crush (float* left, float* right, int n, float was)
    {
        const float drive = knob (Crush, 1), hz = space::highCut (knob (Crush, 0)), g = 1.0f + 7.0f * drive * drive, level = std::pow (g, -0.45f);
        const float dull = hz <= 0 ? 1.0f : onePole (1.0 / (2.0 * 3.14159265358979 * hz), rate);
        for (int i = 0; i < n; ++i)
        {
            const float p = was + (place[Crush] - was) * (float) (i + 1) / (float) n, m = std::min (1.0f, p / 0.04f) * knob (Crush, 2);
            const float size = std::exp2 (bits (p) - 1);
            turn += std::min (1.0, hold (p) / rate);
            const float l = left[i], r = right[i];
            if (turn >= 1)                           // un nouvel echantillon garde
            {
                turn -= std::floor (turn);
                const auto rough = [&] (float v) { const float d = drive < 0.001f ? v : std::tanh (g * v) * level; return std::round (d * size) / size; };
                heldL = rough (l);
                heldR = rough (r);
            }
            tone[0] += (heldL - tone[0]) * dull; tone[1] += (tone[0] - tone[1]) * dull;
            tone[2] += (heldR - tone[2]) * dull; tone[3] += (tone[2] - tone[3]) * dull;
            left[i] = l + (tone[1] - l) * m;
            right[i] = r + (tone[3] - r) * m;
        }
    }

    // Echo, Reverb : le ruban regle ce qui entre ; le doigt leve, plus rien n'entre et la fin sonne jusqu'au silence
    void send (int f, float* left, float* right, int n, float was, const SongTime& song)
    {
        std::array<float, kPart> l, r;
        for (int i = 0; i < n; ++i)
        {
            const float p = was + (place[(size_t) f] - was) * (float) (i + 1) / (float) n;
            l[(size_t) i] = left[i] * p;
            r[(size_t) i] = right[i] * p;
            if (f == ReverbFx)                       // le morceau s'eloigne : le son direct baisse (-15 dB au plus)
            {
                left[i] *= 1 - 0.82f * p * p;
                right[i] *= 1 - 0.82f * p * p;
            }
        }
        if (f == Echo)
        {
            const float v[delay::Count] { (float) echoTime (knob (Echo, 0)) / (float) (delay::kTimes - 1), knob (Echo, 1), knob (Echo, 2), knob (Echo, 3), 0.08f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f };
            echo.process (l.data(), r.data(), n, v, song);
        }
        else
        {
            const float v[reverb::Count] { 0.65f, knob (ReverbFx, 0), 0.20f, knob (ReverbFx, 1), knob (ReverbFx, 2), knob (ReverbFx, 3), 0.0f, 1.0f, 0.5f, 0.0f };
            room.process (l.data(), r.data(), n, v, song);
        }
        float loud = 0;
        for (int i = 0; i < n; ++i)
        {
            loud = std::max (loud, std::max (std::abs (l[(size_t) i]), std::abs (r[(size_t) i])));
            left[i] += l[(size_t) i];
            right[i] += r[(size_t) i];
        }
        // Silencieux 5 secondes avant d'arreter : plus long que le plus lent des echos (4,5 s a 20 BPM), donc rien ne revient plus tard
        int& ring = ringing[(size_t) f];
        if (! still (f) || loud > 1.0e-4f) ring = (int) (5 * rate);
        else ring = std::max (0, ring - n);
    }

    std::array<std::array<std::atomic<float>, kKnobs>, kCount> knobs {};
    std::atomic<std::uint32_t> finger { FilterFx << 16 };
    double rate = 48000, turn = 1;
    Past past;
    Shifter shifter;
    Tape tape;
    Repeater stutter;
    Reverse reverse;
    filt::Filter low, high;
    delay::Delay echo;
    reverb::Reverb room;
    std::array<float, kCount> place { 0.5f, 0, 0.5f, 0, 0, 0, 0, 0 }, from { 0.5f, 0, 0.5f, 0, 0, 0, 0, 0 };
    std::array<int, kCount> ringing {};
    std::array<float, 4> tone {};
    float heldL = 0, heldR = 0;
    bool lowIdle = true, highIdle = true;
};
}
