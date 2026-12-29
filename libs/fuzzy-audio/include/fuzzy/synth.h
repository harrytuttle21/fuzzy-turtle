// fuzzy : Fuzzy Synth (SY2, 29/12/2026) : nappes, leads, stabs ; 8 notes a la fois. Seulement les calculs, sans JUCE ni Qt.
// Inclus par effects.h, apres bass.h (memes formules de temps et de texte). Licence : GPLv3.
#pragma once

#include <cstdint>

namespace fzfx::poly
{
// Trois pages PARAMS de la Maschine : le son en jeu, puis l'enveloppe et le LFO, puis les ondes
enum { Cutoff, Resonance, FilterEnv, FilterDecay, Unison, Chorus, LfoDepth, Volume,
       Attack, Decay, Sustain, Release, LfoRate, LfoTo, Width, Drive,
       Wave1, Wave2, Mix2, Tune2, Octave, Play, Slide, Velocity, Count };
enum { ToFilter, ToPitch, ToVolume };
constexpr int kVoices = 8, kRates = 11, kTargets = 3, kTunes = 25;
constexpr const char* kRateNames[kRates] { "4 bars", "2 bars", "1 bar", "1/2", "1/4 D", "1/4", "1/8 D", "1/4 T", "1/8", "1/8 T", "1/16" };
constexpr double kRateQuarters[kRates] { 16, 8, 4, 2, 1.5, 1, 0.75, 2.0 / 3, 0.5, 1.0 / 3, 0.25 };
constexpr const char* kTargetNames[kTargets] { "Filter", "Pitch", "Volume" };
constexpr const char* kPlayNames[2] { "Poly", "Mono" };
using bass::between; using bass::step; using bass::seconds;
inline float cutoff (float v) { return between (v, 60, 16000); }
inline float filterDecay (float v) { return between (v, 0.03f, 6); }
inline float attack (float v) { return between (v, 0.001f, 4); }
inline float decay (float v) { return between (v, 0.03f, 8); }
inline float release (float v) { return between (v, 0.005f, 8); }
inline float slide (float v) { return v < 0.005f ? 0.0f : between (v, 0.005f, 1); }
inline int tune (float v) { return step (v, kTunes) - 12; }                          // demi-tons
constexpr float kEnvOctaves = 6;
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Cutoff: return hertz (cutoff (v));
        case FilterDecay: return seconds (filterDecay (v));
        case Volume: return bass::text (bass::Volume, v);
        case Attack: return seconds (attack (v));
        case Decay: return seconds (decay (v));
        case Release: return seconds (release (v));
        case LfoRate: return kRateNames[step (v, kRates)];
        case LfoTo: return kTargetNames[step (v, kTargets)];
        case Wave1: case Wave2: return bass::kWaveNames[step (v, bass::kWaves)];
        case Tune2: return tune (v) == 0 ? "0" : say ("%+.0f", tune (v));
        case Octave: return bass::kOctaveNames[step (v, bass::kOctaves)];
        case Play: return kPlayNames[step (v, 2)];
        case Slide: return slide (v) <= 0 ? "Off" : seconds (slide (v));
        default: return percent (v);
    }
}
inline float volumeAt (float t, float held, const float* v)
{
    const float rise = attack (v[Attack]), s = v[Sustain];
    const auto open = [&] (float x) { return x < rise ? 1.2f * (1 - std::exp (-1.7918f * x / rise)) : s + (1 - s) * std::exp (-3 * (x - rise) / decay (v[Decay])); };
    return t <= held ? open (t) : open (held) * std::exp (-4 * (t - held) / release (v[Release]));
}
inline float filterAt (float t, const float* v) { return std::exp (-3 * t / filterDecay (v[FilterDecay])); }

inline float soften (float x)                        // tanh, en plus leger (ecart : 2 % au plus)
{
    x = std::clamp (x, -3.0f, 3.0f);
    return x * (27 + x * x) / (27 + 9 * x * x);
}

class Synth final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        inner = 2 * rate;
        for (int k = 0; k < kTaps; ++k)
        {
            const double d = (k - kTaps / 2) / 2.0, x = 2.0 * (k - kTaps / 2) / (kTaps + 1);
            taps[(size_t) k] = (float) (0.5 * (d == 0.0 ? 1.0 : std::sin (3.14159265358979 * d) / (3.14159265358979 * d)) * (0.42 + 0.5 * std::cos (3.14159265358979 * x) + 0.08 * std::cos (2 * 3.14159265358979 * x)));
        }
        for (auto& p : past) p.fill (0);
        at = ringing = 0;
        voices = {};
        for (size_t k = 0; k < kVoices; ++k) voices[k].lean = (k % 2 ? 1.0f : -1.0f) * (0.4f + 0.2f * (float) (k / 2 % 4));   // chaque note a sa place, a gauche ou a droite
        heldCount = waiting = 0;
        sinceOff = sinceOn = 1 << 30;
        counter = 0;
        turn = onePole (0.02, rate / kPart);
        fresh = true;
        beat = 0;
        wave = 0;
        size_t size = 64;
        while (size < (size_t) (0.03 * rate) + 8) size *= 2;
        line.assign (size, 0.0f);
        lineAt = 0;
        sway = 0;
        mono = -1;
    }

    void process (float* left, float* right, int n, const float* v, const SongTime& song) override
    {
        const double row = 15.0 / song.bpm * rate;   // comme Fuzzy Bass (SY1) : le petit trou entre deux notes d'un pattern
        patience = (int) std::min (0.06 * rate, 0.1 * row + 0.008 * rate);
        close = song.playing ? (int) (0.65 * row) : patience;
        const float glideTime = slide (v[Slide]);
        glides = glideTime > 0;
        pace.slide = glides ? onePole (glideTime / 3, rate / kPart) : 1.0f;
        pace.up = onePole (attack (v[Attack]) / 1.7918, rate);
        pace.down = onePole (decay (v[Decay]) / 3, rate);
        pace.away = onePole (release (v[Release]) / 4, rate);
        pace.shut = onePole (filterDecay (v[FilterDecay]) / 3, rate);
        pace.quick = onePole (0.0006, rate);
        pace.cut = onePole (0.0012, rate);
        pace.soft = onePole (0.01, rate / kPart);
        waves = { step (v[Wave1], bass::kWaves), step (v[Wave2], bass::kWaves) };
        apart = (float) tune (v[Tune2]);
        octaves = 12.0f * (float) (step (v[Octave], bass::kOctaves) - 2);
        const Dials goal { std::log2 (cutoff (v[Cutoff])), 3.8f * v[Resonance], kEnvOctaves * v[FilterEnv], v[Unison], v[Width], v[Drive], v[Mix2], v[Sustain], v[Velocity], v[LfoDepth], toGain (bass::volume (v[Volume])), v[Chorus] };
        if (fresh) { dials = goal; loudNow = goal[Loud]; fresh = false; }
        if (const int now = step (v[Play], 2); now != mono)   // Poly <-> Mono en jouant : les notes en cours finissent
        {
            if (mono >= 0) hear ({ 0, Note::Quiet, -1, 0 });
            mono = now;
        }
        to = step (v[LfoTo], kTargets);
        const double length = kRateQuarters[step (v[LfoRate], kRates)], perSample = song.bpm / 60 / rate;

        float high = 0, loudest = 0;
        int next = 0, i = 0;
        while (i < n)
        {
            for (; next < noteCount && notes[(size_t) next].at <= i; ++next) hear (notes[(size_t) next]);
            int len = std::min (kPart - counter, n - i);   // les morceaux tombent toujours au meme endroit : le son ne depend pas de la carte
            if (next < noteCount) len = std::min (len, std::max (1, notes[(size_t) next].at - i));
            if (counter == 0)
            {
                for (size_t k = 0; k < goal.size(); ++k) dials[k] += (goal[k] - dials[k]) * turn;
                if (song.playing) beat = song.quarter + i * perSample;
                const double place = beat / length;
                wave += ((float) std::sin (2 * 3.14159265358979 * (place - std::floor (place))) - wave) * std::min (1.0f, 3 * turn);
                if (! song.playing) beat += kPart * perSample;
                for (auto& o : voices) if (o.stage != Idle) aim (o);
            }
            std::array<std::array<float, kPart>, 2> soundL {}, soundR {};
            bool any = false;
            for (auto& o : voices)
                if (o.stage != Idle)
                {
                    sing (o, len, soundL, soundR);
                    any = true;
                    loudest = std::max (loudest, o.level);
                }
            if (any) ringing = (int) (0.05 * rate) + kTaps;
            const float gain = dials[Loud] * (to == ToVolume ? 1 - dials[Sway] * (0.5f - 0.5f * wave) : 1.0f), chorus = dials[Swirl];
            for (int k = 0; k < len; ++k, ++i)
            {
                sinceOff = std::min (sinceOff + 1, 1 << 30);
                sinceOn = std::min (sinceOn + 1, 1 << 30);
                if (waiting > 0 && --waiting == 0 && voices[0].stage != Idle) voices[0].stage = Falling;
                if (ringing <= 0) { left[i] = right[i] = 0; loudNow = gain; continue; }
                if (! any) --ringing;
                for (size_t half = 0; half < 2; ++half)
                {
                    at = at == 0 ? kTaps - 1 : at - 1;
                    past[0][(size_t) at] = past[0][(size_t) (at + kTaps)] = soundL[half][(size_t) k];
                    past[1][(size_t) at] = past[1][(size_t) (at + kTaps)] = soundR[half][(size_t) k];
                }
                float l = 0, r = 0;
                for (size_t t = 0; t < kTaps; ++t) { l += taps[t] * past[0][(size_t) at + t]; r += taps[t] * past[1][(size_t) at + t]; }
                swirl (l, r, chorus);
                loudNow += (gain - loudNow) * pace.soft * 0.5f;
                left[i] = l * loudNow;
                right[i] = r * loudNow;
                high = std::max (high, std::max (std::abs (left[i]), std::abs (right[i])));
            }
            counter = (counter + len) % kPart;
        }
        for (; next < noteCount; ++next) hear (notes[(size_t) next]);
        outPeak = high;
        shown = loudest;
        ++blocks;
    }
    int sounding() const { int k = 0; for (const auto& o : voices) k += o.stage != Idle; return k; }   // (tests)

private:
    enum Stage { Idle, Rising, Holding, Falling, Killed };
    enum { Open, Peak, Env, Copies, Wide, Heat, Second, Keep, Touch, Sway, Loud, Swirl, kDials };
    using Dials = std::array<float, kDials>;
    static constexpr int kTaps = 31, kPart = 8;      // filtre et hauteur : recalcules tous les 8 echantillons
    struct Pace { float slide = 1, up = 1, down = 1, away = 1, shut = 1, quick = 1, cut = 1, soft = 1; };
    struct Voice
    {
        Stage stage = Idle;
        int note = -1;
        unsigned age = 0;
        bool opening = false, first = true;
        float level = 0, opened = 0, pitch = 60, target = 60, force = 0.8f, wanted = 0.8f, lean = 0;
        // Onde 1 et onde 2 ; pour chacune : au milieu, copie a gauche, copie a droite (Unison), et une place vide : le processeur
        // les calcule par quatre. Un tour = 2^32 : la phase revient toute seule au debut, sans jamais perdre en precision.
        std::array<std::array<std::uint32_t, 4>, 2> phase {}, speed {};
        std::array<std::array<float, 4>, 2> edge {};   // 1 / vitesse
        std::array<std::array<float, 4>, 2> z {};
        float g = 0, gStep = 0;
    };

    void aim (Voice& o)
    {
        o.pitch += (o.target - o.pitch) * pace.slide;
        o.force += (o.wanted - o.force) * pace.soft;
        const float depth = dials[Sway], note = o.pitch + octaves + (to == ToPitch ? 12 * depth * depth * depth * wave : 0.0f);
        const float hz = 440.0f * std::exp2 ((note - 69) / 12), hz2 = hz * std::exp2 (apart / 12), away = std::exp2 (dials[Copies] * 22.0f / 1200);
        const std::array<std::array<float, 4>, 2> all { { { hz, hz / away, hz * away, hz }, { hz2, hz2 / away, hz2 * away, hz2 } } };
        for (size_t w = 0; w < 2; ++w)
            for (size_t k = 0; k < 4; ++k)
            {
                const double d = std::min (0.45, all[w][k] / inner);
                o.speed[w][k] = (std::uint32_t) (d * 4294967296.0);
                o.edge[w][k] = (float) (1 / d);
            }
        const float where = dials[Open] + dials[Env] * o.opened + 0.35f * (note - 60) / 12 + dials[Touch] * 2.0f * (o.force - 0.8f) + (to == ToFilter ? 3 * depth * wave : 0.0f);
        const float g = std::tan (kPi * std::min (0.42f, std::exp2 (std::clamp (where, 5.0f, 14.3f)) / (float) inner));
        if (o.first) { o.g = g; o.gStep = 0; o.first = false; }
        else o.gStep = (g - o.g) / kPart;
    }

    void sing (Voice& o, int len, std::array<std::array<float, kPart>, 2>& outL, std::array<std::array<float, kPart>, 2>& outR)
    {
        const float copies = std::min (1.0f, 2.5f * dials[Copies]) * 0.8f, second = dials[Second], res = dials[Peak];
        const std::array<float, 2> mix { 1 - 0.5f * second, second };
        const float even = 0.30f / std::sqrt ((mix[0] * mix[0] + mix[1] * mix[1]) * (1 + 2 * copies * copies));
        const float wide = dials[Wide], near = 0.5f + 0.5f * wide, far = 0.5f - 0.5f * wide;
        const float hot = toGain (24.0f * dials[Heat]), blend = std::min (1.0f, 6.0f * dials[Heat]), back1 = 0.35f / soften (0.35f * hot);
        const bool two = second > 0.001f, more = copies > 0.001f;
        const float lean = mono == 1 ? 0.0f : 0.45f * wide * o.lean, panL = std::sqrt (0.5f * (1 - lean)) * 1.41421356f, panR = std::sqrt (0.5f * (1 + lean)) * 1.41421356f;
        const size_t sides = more ? 2 : 1;
        for (int i = 0; i < len; ++i)
        {
            switch (o.stage)
            {
                case Rising: o.level += (1.2f - o.level) * pace.up; if (o.level >= 1) { o.level = 1; o.stage = Holding; } break;
                case Holding: o.level += (dials[Keep] - o.level) * pace.down; break;
                case Falling: o.level += (-0.0003f - o.level) * pace.away; break;
                case Killed: o.level += (-0.001f - o.level) * pace.cut; break;
                default: break;
            }
            if (o.level <= 0 && o.stage >= Falling) { o.level = 0; o.stage = Idle; o.note = -1; return; }
            o.opened += o.opening ? (1.05f - o.opened) * pace.quick : -o.opened * pace.shut;
            if (o.opened >= 1) { o.opened = 1; o.opening = false; }
            const float loud = o.level * (1 - dials[Touch] * (1 - o.force * o.force));
            o.g += o.gStep;
            const float share = 1 / (1 + o.g), G = o.g * share, G2 = G * G, solve = 1 / (1 + res * G2 * G2);
            for (size_t half = 0; half < 2; ++half)
            {
                std::array<float, 4> a = tones (waves[0], o.phase[0], o.edge[0]);
                for (auto& y : a) y *= mix[0];
                if (two)
                {
                    const auto b = tones (waves[1], o.phase[1], o.edge[1]);
                    for (size_t j = 0; j < 4; ++j) a[j] += mix[1] * b[j];
                }
                for (size_t w = 0; w < 2; ++w)
                    for (size_t j = 0; j < 4; ++j) o.phase[w][j] += o.speed[w][j];
                std::array<float, 2> x { a[0], a[0] };
                if (more)
                {
                    x[0] += 1.41421356f * copies * (a[1] * near + a[2] * far);
                    x[1] += 1.41421356f * copies * (a[2] * near + a[1] * far);
                }
                for (size_t c = 0; c < sides; ++c)
                {
                    auto& z = o.z[c];
                    const float feed = (G2 * G * z[0] + G2 * z[1] + G * z[2] + z[3]) * share;
                    float y = soften ((x[c] * even * (1 + 0.45f * res) - res * feed) * solve);
                    for (auto& s : z) { const float m = (y - s) * G; y = m + s; s = y + m; }
                    if (blend > 0) y += (soften (y * hot) * back1 - y) * blend;
                    x[c] = y * loud;
                }
                if (sides == 1) { x[1] = x[0]; o.z[1] = o.z[0]; }
                outL[half][(size_t) i] += x[0] * panL;
                outR[half][(size_t) i] += x[1] * panR;
            }
        }
    }

    void swirl (float& l, float& r, float amount)    // chorus : deux copies dont le retard ondule, l'une a l'envers de l'autre
    {
        const size_t mask = line.size() - 1;
        line[lineAt & mask] = 0.5f * (l + r);
        ++lineAt;
        if (amount < 0.001f) return;
        sway += 0.55 / rate;
        if (sway >= 1) sway -= 1;
        const float t = (float) (sway < 0.5 ? 4 * sway - 1 : 3 - 4 * sway), bend = 1.5f * t - 0.5f * t * t * t;
        const auto tap = [&] (double seconds)
        {
            const double d = seconds * rate;
            const auto k = (size_t) d;
            const float f = (float) (d - (double) k), a = line[(lineAt - k) & mask], b = line[(lineAt - 1 - k) & mask], c = line[(lineAt - 2 - k) & mask], e = line[(lineAt - 3 - k) & mask];
            const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2 * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
            return ((c3 * f + c2) * f + c1) * f + b;
        };
        const float a = tap (0.0085 + 0.0026 * bend), b = tap (0.0085 - 0.0026 * bend), near = 0.5f + 0.5f * dials[Wide], far = 1 - near, wet = 0.75f * amount, keep = 1 - 0.3f * amount;
        l = l * keep + wet * (a * near + b * far);
        r = r * keep + wet * (b * near + a * far);
    }

    // Les memes formes que Fuzzy Bass, sans aucun « si » : quatre ondes a la fois. c : place depuis le saut, de -0,5 a 0,5 tour
    static std::array<float, 4> tones (int kind, const std::array<std::uint32_t, 4>& phase, const std::array<float, 4>& edge)
    {
        constexpr float turnOf = 1.0f / 4294967296.0f;
        std::array<float, 4> out;
        const auto round = [] (float c, float e) { const float t = std::abs (c) * e, u = 1 - (t < 1 ? t : 1); return std::copysign (u * u, c); };   // polyBLEP
        const auto fold = [] (float c) { const float a = std::abs (c), b = 0.5f - a; return std::copysign (a < b ? a : b, c); };
        switch (kind)
        {
            case bass::Saw:
                for (size_t j = 0; j < 4; ++j)
                {
                    const float c = (float) (std::int32_t) phase[j] * turnOf, s = (float) (std::int32_t) (phase[j] ^ 0x80000000u) * turnOf;
                    out[j] = 2 * s + round (c, edge[j]);
                }
                break;
            case bass::Square:
                for (size_t j = 0; j < 4; ++j)
                {
                    const float c = (float) (std::int32_t) phase[j] * turnOf, s = (float) (std::int32_t) (phase[j] ^ 0x80000000u) * turnOf;
                    out[j] = 0.8f * (round (c, edge[j]) - round (s, edge[j]) - std::copysign (1.0f, c));
                }
                break;
            case bass::Triangle:
                for (size_t j = 0; j < 4; ++j) out[j] = -4.6f * fold ((float) (std::int32_t) phase[j] * turnOf);
                break;
            default:
                for (size_t j = 0; j < 4; ++j)
                {
                    const float t = 6.28318531f * fold ((float) (std::int32_t) phase[j] * turnOf), s = t * t;
                    out[j] = -1.1f * t * (1 + s * (-1.0f / 6 + s * (1.0f / 120 + s * (-1.0f / 5040 + s / 362880))));
                }
        }
        return out;
    }

    void begin (Voice& o, int note, float force, bool openToo, bool jump)
    {
        if (o.stage == Idle || o.level < 0.001f)     // du silence : chaque attaque est pareille
        {
            const auto part = [] (double p) { return (std::uint32_t) (p * 4294967296.0); };
            o.phase = { { { part (0.5), part (0.77), part (0.19), 0 }, { part (0.5), part (0.31), part (0.63), 0 } } };
            o.z = {};
            o.level = o.opened = 0;
            o.force = force;
            o.first = true;
        }
        o.stage = Rising;
        o.note = note;
        o.age = ++born;
        if (openToo) o.opening = true;
        reach (o, note, force, jump);
    }
    void reach (Voice& o, int note, float force, bool jump)
    {
        o.target = (float) note;
        o.wanted = force;
        if (jump) o.pitch = o.target;
        aim (o);
    }
    void hear (const Note& e)
    {
        const auto on = [] (const Voice& o) { return o.stage == Rising || o.stage == Holding; };
        if (e.kind == Note::Kill || e.kind == Note::Quiet)
        {
            heldCount = waiting = 0;
            if (e.kind == Note::Kill) sinceOff = 1 << 30;
            for (auto& o : voices)
                if (e.kind == Note::Kill ? o.stage != Idle : on (o)) o.stage = e.kind == Note::Kill ? Killed : Falling;
            return;
        }
        if (mono == 1) { hearMono (e); return; }
        if (e.kind == Note::Off)
        {
            for (auto& o : voices) if (o.note == e.note && on (o)) o.stage = Falling;
            return;
        }
        // une place : la meme note, une place libre, la plus ancienne qui s'eteint, sinon la plus ancienne
        Voice* best = nullptr;
        const auto rank = [&] (const Voice& o) { return o.stage != Idle && o.note == e.note ? 3 : o.stage == Idle ? 2 : ! on (o) ? 1 : 0; };
        for (auto& o : voices)
            if (best == nullptr || rank (o) > rank (*best) || (rank (o) == rank (*best) && o.age < best->age)) best = &o;
        begin (*best, e.note, e.level, true, true);
    }
    void hearMono (const Note& e)                    // les memes regles que Fuzzy Bass (choix 1a : deux notes glissent si elles se touchent)
    {
        auto& o = voices[0];
        const bool playing = o.stage == Rising || o.stage == Holding, wasHeld = heldCount > 0;
        int k = 0;
        for (int j = 0; j < heldCount; ++j) if (held[(size_t) j] != e.note) held[(size_t) k++] = held[(size_t) j];
        const bool top = wasHeld && held[(size_t) (heldCount - 1)] == e.note && k < heldCount;
        if (e.kind == Note::On)
        {
            if (k == (int) held.size()) { for (size_t j = 1; j < held.size(); ++j) held[j - 1] = held[j]; --k; }
            held[(size_t) k] = e.note;
            heldCount = k + 1;
            const bool together = sinceOn < (int) (0.005 * rate), tied = glides && (wasHeld || waiting > 0) && playing, near = glides && sinceOff < close && o.stage != Killed;
            waiting = 0;
            sinceOn = 0;
            const bool jump = ! (tied || near) || together;
            if (! tied || together) begin (o, e.note, e.level, ! near || together, jump);
            else reach (o, e.note, e.level, jump);
            return;
        }
        heldCount = k;
        if (! top) return;
        if (k > 0) { reach (o, held[(size_t) (k - 1)], o.wanted, ! glides); return; }
        sinceOff = 0;
        if (! playing) return;
        if (glides) waiting = patience;
        else o.stage = Falling;
    }

    double rate = 48000, inner = 96000, beat = 0, sway = 0;
    std::array<float, kTaps> taps {};
    std::array<std::array<float, 2 * kTaps>, 2> past {};
    std::array<Voice, kVoices> voices {};
    std::array<int, 16> held {};
    std::array<int, 2> waves {};
    int at = 0, ringing = 0, counter = 0, mono = -1, to = ToFilter;
    int heldCount = 0, waiting = 0, patience = 0, close = 0, sinceOff = 1 << 30, sinceOn = 1 << 30;
    unsigned born = 0;
    bool glides = false, fresh = true;
    float turn = 1, wave = 0, apart = 0, octaves = 0, loudNow = 0;
    Pace pace;
    Dials dials {};
    std::vector<float> line;
    size_t lineAt = 0;
};
}
