// fuzzy : Fuzzy Bass (SY1, 29/12/2026) : une basse, une note a la fois. Seulement les calculs, sans JUCE ni Qt.
// Inclus par effects.h (il a besoin de fzfx::Core). Licence : GPLv3.
#pragma once

namespace fzfx::bass
{
// Les 8 premiers : la 1re page PARAMS de la Maschine
enum { Cutoff, Resonance, FilterEnv, FilterDecay, Sub, Fat, Drive, Volume, Wave, Octave, Attack, Decay, Sustain, Release, Slide, Velocity, Count };
enum { Saw, Square, Triangle, Sine };
constexpr int kWaves = 4, kOctaves = 4;
constexpr const char* kWaveNames[kWaves] { "Saw", "Square", "Tri", "Sine" };
constexpr const char* kOctaveNames[kOctaves] { "-2", "-1", "0", "+1" };
inline float between (float v, float from, float to) { return from * std::pow (to / from, v); }
inline float cutoff (float v) { return between (v, 30, 12000); }                     // Hz
inline float filterDecay (float v) { return between (v, 0.03f, 3); }                 // secondes, partout
inline float attack (float v) { return between (v, 0.001f, 1); }
inline float decay (float v) { return between (v, 0.03f, 4); }
inline float release (float v) { return between (v, 0.005f, 2); }
inline float slide (float v) { return v < 0.005f ? 0.0f : between (v, 0.005f, 0.5f); }
inline float volume (float v) { return -30.0f + 36.0f * v; }                         // dB
inline int step (float v, int count) { return std::clamp ((int) std::lround (v * (float) (count - 1)), 0, count - 1); }
constexpr float kEnvOctaves = 6;                     // Filter Env a fond : le filtre s'ouvre de 6 octaves
inline std::string seconds (float t) { return t < 0.01f ? say ("%.1f ms", 1000.0 * t) : t < 1 ? say ("%.0f ms", 1000.0 * t) : say ("%.1f s", t); }
inline std::string text (int p, float v)
{
    switch (p)
    {
        case Cutoff: return hertz (cutoff (v));
        case FilterDecay: return seconds (filterDecay (v));
        case Volume: return std::abs (volume (v)) < 0.05f ? "0 dB" : say ("%+.1f dB", volume (v));
        case Wave: return kWaveNames[step (v, kWaves)];
        case Octave: return kOctaveNames[step (v, kOctaves)];
        case Attack: return seconds (attack (v));
        case Decay: return seconds (decay (v));
        case Release: return seconds (release (v));
        case Slide: return slide (v) <= 0 ? "Off" : seconds (slide (v));
        default: return percent (v);
    }
}
// Le volume et le filtre d'une note tenue `held` secondes, a l'instant t (0 a 1) : pour le dessin, memes formules que le son
inline float volumeAt (float t, float held, const float* v)
{
    const float rise = attack (v[Attack]), s = v[Sustain];
    const auto open = [&] (float x) { return x < rise ? 1.2f * (1 - std::exp (-1.7918f * x / rise)) : s + (1 - s) * std::exp (-3 * (x - rise) / decay (v[Decay])); };
    return t <= held ? open (t) : open (held) * std::exp (-4 * (t - held) / release (v[Release]));
}
inline float filterAt (float t, const float* v) { return std::exp (-3 * t / filterDecay (v[FilterDecay])); }

class Bass final : public Core
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        inner = 2 * rate;                            // calcule a deux fois la frequence de la carte : pas de sifflement
        for (int k = 0; k < kTaps; ++k)
        {
            const double d = (k - kTaps / 2) / 2.0, x = 2.0 * (k - kTaps / 2) / (kTaps + 1);
            taps[(size_t) k] = (float) (0.5 * (d == 0.0 ? 1.0 : std::sin (3.14159265358979 * d) / (3.14159265358979 * d)) * (0.42 + 0.5 * std::cos (3.14159265358979 * x) + 0.08 * std::cos (2 * 3.14159265358979 * x)));
        }
        heldCount = 0;
        level = opened = 0;
        stage = Idle;
        waiting = 0;
        sinceOff = sinceOn = 1 << 30;
        quiet();
        smooth.fill (0);
        fresh = true;
        soft = onePole (0.01, rate);
        turn = onePole (0.02, rate);
    }

    void process (float* left, float* right, int n, const float* v, const SongTime& song) override
    {
        const double row = 15.0 / song.bpm * rate;   // une ligne d'un pattern
        // Dans un pattern, une note s'arrete un dixieme de ligne avant la suivante : avec Glide, on attend ce petit trou
        // avant de l'eteindre, pour savoir si elle glisse. Swing : le trou peut aller jusqu'a 0,6 ligne.
        const int patience = (int) std::min (0.06 * rate, 0.1 * row + 0.008 * rate), close = song.playing ? (int) (0.65 * row) : patience;
        const float glideTime = slide (v[Slide]);
        glides = glideTime > 0;
        const float toSlide = glides ? onePole (glideTime / 3, rate) : 1.0f;
        const float up = onePole (attack (v[Attack]) / 1.7918, rate), down = onePole (decay (v[Decay]) / 3, rate), away = onePole (release (v[Release]) / 4, rate);
        const float shut = onePole (filterDecay (v[FilterDecay]) / 3, rate), quick = onePole (0.0006, rate), cut = onePole (0.0012, rate);
        const int wave = step (v[Wave], kWaves);
        const float octaves = 12.0f * (float) (step (v[Octave], kOctaves) - 2);
        const std::array<float, kSmooth> goal { std::log2 (cutoff (v[Cutoff])), 3.9f * v[Resonance], kEnvOctaves * v[FilterEnv], v[Sub], v[Fat], v[Drive], toGain (volume (v[Volume])), v[Sustain], v[Velocity] };
        if (fresh) { smooth = goal; fresh = false; }
        float high = 0;
        int next = 0;
        for (int i = 0; i < n; ++i)
        {
            for (; next < noteCount && notes[(size_t) next].at <= i; ++next) hear (notes[(size_t) next], patience, close);
            sinceOff = std::min (sinceOff + 1, 1 << 30);
            sinceOn = std::min (sinceOn + 1, 1 << 30);
            if (waiting > 0 && --waiting == 0) stage = Falling;
            if (stage == Idle) { left[i] = right[i] = 0; continue; }

            for (size_t k = 0; k < kSmooth; ++k) smooth[k] += (goal[k] - smooth[k]) * turn;
            const auto& [open, res, env, sub, fat, drive, gain, sustain, touch] = smooth;
            switch (stage)
            {
                case Rising: level += (1.2f - level) * up; if (level >= 1) { level = 1; stage = Holding; } break;
                case Holding: level += (sustain - level) * down; break;
                case Falling: level += (-0.0003f - level) * away; break;
                case Killed: level += (-0.001f - level) * cut; break;
                default: break;
            }
            if (level <= 0 && stage >= Falling) { level = 0; stage = Idle; quiet(); left[i] = right[i] = 0; continue; }
            opened += opening ? (1.05f - opened) * quick : -opened * shut;
            if (opened >= 1) { opened = 1; opening = false; }
            pitch += (target - pitch) * toSlide;
            force += (wanted - force) * soft;

            const float hz = 440.0f * std::exp2 ((pitch + octaves - 69) / 12), apart = std::exp2 (fat * 14.0f / 1200);   // Fat : jusqu'a 28 centiemes entre les deux
            const double d1 = std::min (0.45, hz / (fat > 0.001f ? apart : 1.0f) / inner), d2 = std::min (0.45, hz * apart / inner), ds = std::min (0.45, 0.5 * hz / inner);
            // le filtre : le bouton, l'enveloppe, un peu la hauteur de la note, un peu la force
            const float where = open + env * opened + 0.3f * (pitch + octaves - 36) / 12 + touch * 2.0f * (force - 0.8f);
            const float g = std::tan (kPi * std::min (0.42f, std::exp2 (std::clamp (where, 4.4f, 14.3f)) / (float) inner)), G = g / (1 + g), G2 = G * G, share = 1 / (1 + g), solve = 1 / (1 + res * G2 * G2);
            const float hot = toGain (26.0f * drive), blend = std::min (1.0f, 6.0f * drive), bias = 0.12f * drive, zero = std::tanh (bias), even = 0.45f / (std::tanh (0.45f * hot + bias) - zero);
            const float second = 0.85f * std::min (1.0f, 3.0f * fat), both = 0.5f / std::sqrt (1 + second * second);
            for (int k = 0; k < 2; ++k)
            {
                float x = shape (wave, p1, d1);
                if (second > 0) x += second * shape (wave, p2, d2);
                x *= both;
                // filtre en echelle, 24 dB par octave, qui sature un peu comme un vrai
                const float back = (G2 * G * z[0] + G2 * z[1] + G * z[2] + z[3]) * share;
                float y = (x * (1 + 0.45f * res) - res * back) * solve;
                y = std::tanh (y * 0.8f) * 1.25f;
                for (auto& s : z) { const float m = (y - s) * G; y = m + s; s = y + m; }
                y += sub * 0.62f * (float) std::sin (2 * 3.14159265358979 * ps);   // le Sub ne passe pas par le filtre : il reste solide
                if (blend > 0) y += ((std::tanh (y * hot + bias) - zero) * even - y) * blend;
                const float still = y - dcIn + dcKeep * dcOut;   // pas de courant continu
                dcIn = y;
                dcOut = still;
                at = at == 0 ? kTaps - 1 : at - 1;
                past[(size_t) at] = past[(size_t) (at + kTaps)] = still;
                p1 += d1; p1 -= std::floor (p1);
                p2 += d2; p2 -= std::floor (p2);
                ps += ds; ps -= std::floor (ps);
            }
            float sound = 0;
            for (int k = 0; k < kTaps; ++k) sound += taps[(size_t) k] * past[(size_t) (at + k)];
            sound *= level * gain * (1 - touch * (1 - force * force));
            left[i] = right[i] = sound;
            high = std::max (high, std::abs (sound));
        }
        for (; next < noteCount; ++next) hear (notes[(size_t) next], patience, close);
        outPeak = high;
        shown = level;
        ++blocks;
    }

private:
    enum Stage { Idle, Rising, Holding, Falling, Killed };
    static constexpr int kTaps = 31, kSmooth = 9;
    static constexpr float dcKeep = 0.9997f;

    void hear (const Note& e, int patience, int close)
    {
        if (e.kind == Note::Kill) { heldCount = 0; waiting = 0; sinceOff = 1 << 30; if (stage != Idle) stage = Killed; return; }
        if (e.kind == Note::Quiet) { heldCount = 0; waiting = 0; if (stage == Rising || stage == Holding) stage = Falling; return; }
        const bool wasHeld = heldCount > 0;
        int k = 0;
        for (int j = 0; j < heldCount; ++j) if (held[(size_t) j] != e.note) held[(size_t) k++] = held[(size_t) j];
        const bool top = wasHeld && held[(size_t) (heldCount - 1)] == e.note && k < heldCount;
        if (e.kind == Note::On)
        {
            if (k == (int) held.size()) { for (size_t j = 1; j < held.size(); ++j) held[j - 1] = held[j]; --k; }
            held[(size_t) k] = e.note;
            heldCount = k + 1;
            const bool together = sinceOn < (int) (0.005 * rate);   // un accord : la derniere note, sans glisser
            const bool tied = glides && (wasHeld || waiting > 0) && (stage == Rising || stage == Holding);
            const bool near = glides && sinceOff < close && stage != Killed;
            target = (float) e.note;
            wanted = e.level;
            waiting = 0;
            if (! (tied || near) || together) pitch = target;
            if (! tied || together)
            {
                if (stage == Idle || level < 0.001f)   // du silence : l'onde repart toujours du meme endroit, chaque attaque est pareille
                {
                    quiet();
                    force = wanted;
                    opened = 0;
                }
                stage = Rising;
                if (! near || together) opening = true;
            }
            sinceOn = 0;
            return;
        }
        heldCount = k;
        if (! top) return;
        if (k > 0) { target = (float) held[(size_t) (k - 1)]; if (! glides) pitch = target; return; }   // une touche tenue dessous : on y revient
        sinceOff = 0;
        if (stage != Rising && stage != Holding) return;
        if (glides) waiting = patience;
        else stage = Falling;
    }
    void quiet()
    {
        p1 = p2 = 0.5;                               // (dents de scie : elles partent de zero)
        ps = 0;
        z = {};
        past.fill (0);
        dcIn = dcOut = 0;
        at = 0;
    }
    static float smoothStep (double p, double d)     // arrondit un saut sur deux echantillons : pas de sifflement (polyBLEP)
    {
        if (p < d) { const double t = p / d; return (float) (t + t - t * t - 1); }
        if (p > 1 - d) { const double t = (p - 1) / d; return (float) (t * t + t + t + 1); }
        return 0;
    }
    static float shape (int wave, double p, double d)
    {
        switch (wave)
        {
            case Saw: return (float) (2 * p - 1) - smoothStep (p, d);
            case Square: { const double q = p + 0.5 - std::floor (p + 0.5); return 0.8f * ((p < 0.5 ? -1.0f : 1.0f) - smoothStep (p, d) + smoothStep (q, d)); }
            case Triangle: { const double q = p + 0.75 - std::floor (p + 0.75); return 1.15f * (float) (1 - 4 * std::abs (q - 0.5)) * -1.0f; }
            default: return 1.1f * (float) -std::sin (2 * 3.14159265358979 * p);
        }
    }

    double rate = 48000, inner = 96000;
    std::array<float, kTaps> taps {};
    std::array<float, 2 * kTaps> past {};
    int at = 0;
    std::array<int, 16> held {};
    int heldCount = 0, waiting = 0, sinceOff = 1 << 30, sinceOn = 1 << 30;
    Stage stage = Idle;
    bool glides = false, opening = false, fresh = true;
    float level = 0, opened = 0, pitch = 48, target = 48, force = 0.8f, wanted = 0.8f, soft = 1, turn = 1;
    double p1 = 0, p2 = 0, ps = 0;
    std::array<float, 4> z {};
    float dcIn = 0, dcOut = 0;
    std::array<float, kSmooth> smooth {};
};
}
