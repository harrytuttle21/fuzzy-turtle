// fuzzy : Live FX, deuxieme partie (PF1b, 29/12/2026) : les effets qui rejouent le son qui vient de passer : Pitch, Tape Stop,
// Stutter, Reverse. `Past` garde les dernieres secondes du morceau. Un saut d'un endroit a l'autre est toujours un fondu de
// quelques millisecondes. Inclus par live.h. Licence : GPLv3.
#pragma once

#include "effects.h"

#include <cstdint>
#include <utility>

namespace fzfx::live
{
using Place = std::int64_t;                          // un echantillon du morceau, compte depuis le debut

// Les dernieres secondes, a gauche et a droite
struct Past
{
    void prepare (double rate)                       // 16 secondes au moins : une mesure a l'envers a 30 BPM
    {
        size_t n = 1024;
        while ((double) n < 16 * rate) n *= 2;
        l.assign (n, 0.0f);
        r.assign (n, 0.0f);
        mask = (Place) n - 1;
        now = from = 0;
    }
    void write (const float* a, const float* b, int n)
    {
        for (int i = 0; i < n; ++i, ++now)
        {
            l[(size_t) (now & mask)] = std::isfinite (a[i]) ? a[i] : 0.0f;
            r[(size_t) (now & mask)] = std::isfinite (b[i]) ? b[i] : 0.0f;
        }
    }
    void skip (int n) { now += n; from = now; }      // rien n'est garde : ce qui precede n'existe plus
    bool has (Place p) const { return p >= from && p < now && p > now - mask; }
    struct Two { float l = 0, r = 0; };
    Two at (Place p) const { return has (p) ? Two { l[(size_t) (p & mask)], r[(size_t) (p & mask)] } : Two {}; }
    Two between (double p) const                     // entre deux echantillons (Tape Stop, Pitch)
    {
        const Place i = (Place) std::floor (p);
        const float f = (float) (p - (double) i);
        const Two a = at (i - 1), b = at (i), c = at (i + 1), d = at (i + 2);
        const auto curve = [f] (float x0, float x1, float x2, float x3)
        {
            const float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2 * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
            return ((c3 * f + c2) * f + c1) * f + x1;
        };
        return { curve (a.l, b.l, c.l, d.l), curve (a.r, b.r, c.r, d.r) };
    }
    std::vector<float> l, r;
    Place mask = 0, now = 0, from = 0;               // now : le prochain a ecrire
};

// Le morceau : ou l'on est, pour partir en mesure
struct Beat
{
    double perQuarter = 24000, quarter = 0;          // echantillons par noire ; place au debut du morceau de calcul
    bool playing = false;
};
// La ligne de la grille la plus proche (en noires `grid` ; 0 : tout de suite). Un appui un peu en retard retrouve l'attaque qui vient
// de passer ; un peu en avance (dernier quart), il attend la suivante. 8 ms d'avance : l'attaque est toujours dedans
inline Place lineNear (const Beat& b, double grid, Place now, double rate)
{
    if (grid <= 0 || ! b.playing) return now;
    const double line = std::floor (b.quarter / grid + 0.25) * grid;
    return now + (Place) std::llround ((line - b.quarter) * b.perQuarter - 0.008 * rate);
}

constexpr double kStutter[] { 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125, 0.0625 };       // en noires
constexpr double kReverse[] { 4, 2, 1, 0.5 };
constexpr int kStutters = 7, kReverses = 4;
inline int cell (float x, int count) { return std::clamp ((int) std::floor (x * (float) count), 0, count - 1); }

// Un volume qui monte et descend en ligne droite
struct Ramp
{
    float now = 0;
    float next (float to, float step) { return now = to > now ? std::min (to, now + step) : std::max (to, now - step); }
};

// ------------------------------------------------------------------------------------------------ Stutter
class Repeater
{
public:
    void prepare (double sampleRate) { rate = sampleRate; l.assign ((size_t) (3.1 * rate), 0.0f); r = l; on = false; level.now = 0; }
    bool busy() const { return on || level.now > 0; }
    void stop() { on = false; }
    // x : la longueur ; gate, fade, mix ; grid : le depart, en noires
    void process (const Past& past, float* left, float* right, int n, const Beat& beat, bool held, float x, float gate, float fade, float mix, double grid)
    {
        const Place first = past.now - n;            // la place du premier echantillon de ce morceau (deja ecrit dans past)
        if (held && ! on && level.now <= 0)          // un nouveau geste (le precedent a fini de s'effacer)
        {
            on = true;
            start = std::max (lineNear (beat, grid, first, rate), past.from);
            filled = 0;
            head = old = -1;
            fading = 0;
            open.now = 1;
            for (Place p = start; p < first && filled < (int) l.size(); ++p) keep (past.at (p));
        }
        if (! held) on = false;
        if (! busy()) return;
        const int whole = std::clamp ((int) std::lround (kStutter[cell (x, kStutters)] * beat.perQuarter), 64, (int) l.size() - 1);
        const int cross = std::min ((int) (0.003 * rate), whole / 4);
        const float quick = 1.0f / (float) (0.003 * rate), softer = fade <= 0 ? 0.0f : (float) (std::log (6.0) * fade / beat.perQuarter);
        for (int i = 0; i < n; ++i)
        {
            const Place t = first + i - start;
            if (t < 0) continue;
            if (t == filled && filled < (int) l.size()) keep ({ left[i], right[i] });
            const int want = (int) (t % whole);
            if (want != head + 1 && head >= 0) { old = head + 1; fading = cross; }
            head = want;
            float a = l[(size_t) head], b = r[(size_t) head];
            if (fading > 0)
            {
                const float k = (float) fading / (float) cross;
                if (old >= 0 && old < filled) { a += (l[(size_t) old] - a) * k; b += (r[(size_t) old] - b) * k; }
                ++old;
                --fading;
            }
            const float g = open.next (gate >= 0.995f || (float) head < gate * (float) whole ? 1.0f : 0.0f, quick) * (softer > 0 ? std::exp (-softer * (float) t) : 1.0f);
            const float m = level.next (on ? mix : 0.0f, quick);
            left[i] += (a * g - left[i]) * m;
            right[i] += (b * g - right[i]) * m;
        }
    }

private:
    void keep (Past::Two v) { l[(size_t) filled] = v.l; r[(size_t) filled] = v.r; ++filled; }
    double rate = 48000;
    std::vector<float> l, r;                         // le passage repete, depuis son debut
    Place start = 0;
    int filled = 0, head = -1, old = -1, fading = 0;
    Ramp level, open;
    bool on = false;
};

// ------------------------------------------------------------------------------------------------ Reverse
class Reverse
{
public:
    void prepare (double sampleRate) { rate = sampleRate; on = false; level.now = 0; low = {}; }
    bool busy() const { return on || level.now > 0; }
    void stop() { on = false; }
    void process (const Past& past, float* left, float* right, int n, const Beat& beat, bool held, float x, float fade, float lowCut, float mix, double grid)
    {
        const Place first = past.now - n;
        if (held && ! on && level.now <= 0)
        {
            on = true;
            start = lineNear (beat, grid, first, rate);
            head = old = -1;
            fading = 0;
            open.now = 1;
        }
        if (! held) on = false;
        if (! busy()) return;
        double length = kReverse[cell (x, kReverses)] * beat.perQuarter;
        while (length > 0.45 * (double) past.mask) length /= 2;
        const Place whole = std::max<Place> (256, std::llround (length));
        const int cross = (int) (0.005 * rate);
        const float quick = 1.0f / (float) (0.005 * rate), edge = std::max (0.004f * (float) rate, 0.5f * fade * (float) whole);
        const float k = lowCut <= 0 ? 0.0f : onePole (1.0 / (2.0 * 3.14159265358979 * lowCut), rate);
        for (int i = 0; i < n; ++i)
        {
            const Place t = first + i - start;
            if (t < 0) continue;
            const Place turn = start + t / whole * whole, u = t % whole, want = turn - 1 - u;
            // pas encore assez de passe (effet choisi a l'instant) : le son normal, jusqu'au tour suivant
            const bool there = past.has (want) && turn - whole >= past.from - (Place) (0.01 * rate);
            if (head >= 0 && want != head - 1) { old = head - 1; fading = cross; }
            head = want;
            auto v = past.at (want);
            if (fading > 0)
            {
                const float f = (float) fading / (float) cross;
                const auto o = past.at (old--);
                v.l += (o.l - v.l) * f;
                v.r += (o.r - v.r) * f;
                --fading;
            }
            if (k > 0)
            {
                low[0] += (v.l - low[0]) * k; low[1] += (v.r - low[1]) * k;
                v.l -= low[0]; v.r -= low[1];
            }
            const float g = open.next (fade <= 0 ? 1.0f : std::min (1.0f, std::min ((float) u, (float) (whole - u)) / edge), 1.5f * quick);
            const float m = level.next (on && there ? mix : 0.0f, quick);
            left[i] += (v.l * g - left[i]) * m;
            right[i] += (v.r * g - right[i]) * m;
        }
    }

private:
    double rate = 48000;
    Place start = 0, head = -1, old = -1;
    int fading = 0;
    std::array<float, 2> low {};
    Ramp level, open;
    bool on = false;
};

// ------------------------------------------------------------------------------------------------ Tape Stop
class Tape
{
public:
    void prepare (double sampleRate) { rate = sampleRate; on = cut = false; level.now = 0; wait = fading = 0; }
    bool busy() const { return on || level.now > 0; }
    void stop() { on = false; cut = true; wait = 0; }   // PANIC : sans attendre le temps
    // x : 0 = vitesse normale, 1 = arretee ; inertia et back en secondes ; noise : le souffle de la bande ; restart : en noires
    void process (const Past& past, float* left, float* right, int n, const Beat& beat, bool held, float x, float inertia, float noise, double restart, float back)
    {
        const Place first = past.now - n;
        if (held && ! on)
        {
            if (level.now <= 0) { head = (double) first; speed = 1; tone = {}; fading = 0; }   // (repris avant la fin du retour : elle continue)
            on = true;
            cut = false;
            wait = 0;
        }
        if (held) slow = 1 - x;
        else if (on)                                 // lache : la musique repart sur le temps
        {
            on = false;
            wait = restart <= 0 || ! beat.playing ? 0 : (int) std::llround ((std::ceil (beat.quarter / restart) * restart - beat.quarter) * beat.perQuarter);
        }
        if (! busy()) return;
        const float k = onePole (inertia, rate), up = 1.0f / (float) (0.003 * rate), down = 1.0f / (float) ((cut ? 0.01f : back) * rate);
        const int cross = (int) (0.02 * rate);
        for (int i = 0; i < n; ++i)
        {
            speed += (slow - speed) * k;
            if (slow <= 0 && speed < 0.004f) speed = 0;
            // Ralentie si longtemps (HOLD) que la memoire est pleine : elle reprend au present, en fondu
            if (head < (double) (first + i - past.mask + 2 * cross)) { old = head; head = (double) (first + i); fading = cross; }
            auto v = past.between (std::min (head, (double) (first + i)));
            head += speed;
            if (fading > 0)
            {
                const float f = (float) fading / (float) cross;
                const auto o = past.between (old);
                old += speed;
                v.l += (o.l - v.l) * f;
                v.r += (o.r - v.r) * f;
                --fading;
            }
            if (noise > 0)                           // plus sourd quand la bande ralentit
            {
                const float t = std::min (1.0f, 0.05f + 0.5f * speed), loud = 0.08f * noise * noise;
                tone[0] += (hiss() - tone[0]) * t; tone[1] += (hiss() - tone[1]) * t;
                v.l += tone[0] * loud; v.r += tone[1] * loud;
            }
            const float g = std::min (1.0f, speed / 0.06f);                    // arretee : silence, pas un son fige
            if (wait > 0) --wait;
            const float m = on || wait > 0 ? level.next (1, up) : level.next (0, down);
            left[i] += (v.l * g - left[i]) * m;
            right[i] += (v.r * g - right[i]) * m;
        }
    }

private:
    float hiss() { seed = seed * 1664525u + 1013904223u; return (float) (std::int32_t) seed / 2147483648.0f; }
    double rate = 48000, head = 0, old = 0;
    float speed = 1, slow = 1;
    int wait = 0, fading = 0;
    std::uint32_t seed = 1;
    std::array<float, 2> tone {};
    Ramp level;
    bool on = false, cut = false;
};

// ------------------------------------------------------------------------------------------------ Pitch
// Une tete de lecture plus rapide ou plus lente que le son ; quand elle s'eloigne trop, elle saute d'un grain, a l'endroit ou le son
// se ressemble le plus (sinon les notes tenues tremblent). Retard : un grain au plus, seulement pendant le geste.
class Shifter
{
public:
    void prepare (double sampleRate) { rate = sampleRate; level.now = 0; fading = 0; }
    bool busy() const { return level.now > 0; }
    void process (const Past& past, float* left, float* right, int n, bool wanted, float semitones, float grain, float mix)
    {
        const Place first = past.now - n;
        if (! wanted && ! busy()) return;
        const double ratio = std::exp2 (semitones / 12);
        const int cross = (int) (0.008 * rate), size = (int) (grain * rate), around = std::max (size / 3, (int) (0.008 * rate));
        const double least = 8 + std::max (0.0, ratio - 1) * cross, most = least + size + around + cross;
        const float quick = 1.0f / (float) (0.010 * rate);
        if (wanted && level.now <= 0) { head = (double) first - least - (ratio > 1 ? size : 0); fading = 0; }
        for (int i = 0; i < n; ++i)
        {
            const double lag = (double) (first + i) - head;
            if (fading <= 0 && ((ratio > 1 && lag < least) || lag > most))
            {
                old = head;
                head = closest (past, head, lag > most ? size : -size, around, first + i);
                fading = cross;
            }
            auto v = past.between (head);
            head += ratio;
            if (fading > 0)
            {
                const float f = (float) fading / (float) cross;
                const auto o = past.between (old);
                old += ratio;
                v.l += (o.l - v.l) * f;
                v.r += (o.r - v.r) * f;
                --fading;
            }
            const float m = level.next (wanted ? mix : 0.0f, quick);
            left[i] += (v.l - left[i]) * m;
            right[i] += (v.r - right[i]) * m;
        }
    }

private:
    // Autour de from + jump, a `around` pres : la place qui ressemble le plus a ce qui joue
    double closest (const Past& past, double from, int jump, int around, Place now) const
    {
        const Place a = (Place) std::floor (from);
        constexpr int kLook = 64;
        const int every = std::max (1, (int) (rate / 8000));
        const auto mono = [&past] (Place p) { const auto v = past.at (p); return v.l + v.r; };
        std::array<float, kLook> here;
        for (int k = 0; k < kLook; ++k) here[(size_t) k] = mono (a + (k - kLook / 2) * every);
        const auto like = [&] (Place p)
        {
            float with = 0, own = 1.0e-6f;
            for (int k = 0; k < kLook; ++k) { const float v = mono (p + (k - kLook / 2) * every); with += v * here[(size_t) k]; own += v * v; }
            return with / std::sqrt (own);
        };
        const Place last = now - 8 - (Place) (kLook / 2 * every);
        Place best = std::min (a + jump, now - 8);
        float most = -1.0e9f;
        const auto look = [&] (Place lo, Place hi, int step)
        {
            for (Place p = lo; p <= hi; p += step)
                if (p <= last && p - kLook * every >= past.from)
                    if (const float s = like (p); s > most) { most = s; best = p; }
        };
        look (a + jump - around, a + jump + around, every);
        const Place near = best;
        look (near - every + 1, near + every - 1, 1);
        return std::max ((double) best, (double) past.from) + (from - (double) a);
    }
    double rate = 48000, head = 0, old = 0;
    int fading = 0;
    Ramp level;
};
}
