// Fuzzy VJing Player — le tempo : les temps, le Tap, et la limite des flashs. Sans Qt. Licence : GPLv3.
// Une seule horloge declenche le strobe ET les effets « Beat » : ils tombent ensemble, donc ne s'additionnent jamais.
// Public photosensible : jamais plus de 3 departs dans une seconde, quels que soient le tempo et les Tap.
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace beat
{
inline constexpr double kSlowest = 40, kFastest = 240;
inline constexpr double kSafeRate = 2.95, kSafeGap = 0.335;        // departs par seconde ; secondes entre deux departs

// Trop rapide : un temps sur deux (puis sur quatre), pour rester en mesure
inline int heldBeats (double bpm, int every) { while (bpm / 60 / every > kSafeRate) every *= 2; return every; }

class Clock
{
public:
    double bpm() const { return tempo; }
    void setBpm (double b, double now)                             // sans sauter dans la mesure
    {
        const double at = beats (now);
        tempo = std::clamp (b, kSlowest, kFastest);
        origin = now - at * 60 / tempo;
    }
    void align (double now) { origin = now - std::round (beats (now)) * 60 / tempo; }     // un temps tombe maintenant
    double beats (double now) const { return (now - origin) * tempo / 60; }

    // A chaque image. every : temps entre deux flashs du strobe
    void step (double now, int every)
    {
        const int held = heldBeats (tempo, 1);
        const auto k = (long long) std::floor (beats (now) / held + 1e-6);
        if (k == last) return;
        last = k;
        if (now - start < kSafeGap) return;
        start = now;
        if (const int e = std::max (held, heldBeats (tempo, every)); (k * held) % e == 0) flashStart = now;
    }
    double pulse (double now) const                                // 1 sur le temps, puis redescend jusqu'au suivant
    {
        const double x = 1 - (now - start) / (0.9 * heldBeats (tempo, 1) * 60 / tempo);
        return x > 0 ? std::min (1.0, x * x) : 0;
    }
    double flash (double now) const                                // un eclair bref : plein 50 ms, eteint a 150
    {
        return std::clamp (1.5 - (now - flashStart) / 0.1, 0.0, 1.0);
    }
    double started() const { return start; }
private:
    double tempo = 120, origin = 0, start = -10, flashStart = -10;
    long long last = -1;
};

class Tap                                                          // la moyenne des derniers coups
{
public:
    std::optional<double> hit (double now)
    {
        if (! times.empty() && now - times.back() > 2) times.clear();
        times.push_back (now);
        if (times.size() > 9) times.erase (times.begin());
        if (times.size() < 3 || now <= times.front()) return {};
        const double b = 60 * double (times.size() - 1) / (now - times.front());
        return std::clamp (std::round (b * 10) / 10, kSlowest, kFastest);
    }
private:
    std::vector<double> times;
};
}
