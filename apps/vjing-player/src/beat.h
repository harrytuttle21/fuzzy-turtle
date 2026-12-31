// Fuzzy VJing Player — le tempo : les temps, le Tap, et la limite des flashs. Sans Qt. Licence : GPLv3.
// Une seule horloge declenche le strobe ET les effets « Beat » : ils tombent ensemble, donc ne s'additionnent jamais.
// Public photosensible : jamais plus de 3 departs dans une seconde, quels que soient le tempo et les Tap.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <vector>

namespace beat
{
inline constexpr double kSlowest = 40, kFastest = 240;
inline constexpr double kFollowSlowest = 20, kFollowFastest = 300;  // une horloge recue peut aller plus loin
inline constexpr double kSafeRate = 2.95, kSafeGap = 0.335;        // departs par seconde ; secondes entre deux departs

inline double now() { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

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
    void sync (double b, double at, double now)                    // une horloge de l'exterieur : son tempo, et ou elle en est
    {
        tempo = std::clamp (b, kFollowSlowest, kFollowFastest);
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

// L'horloge MIDI : 24 coups par temps, qui arrivent avec un peu de retard, parfois par paquets, parfois avec un trou.
// Une droite passe par les derniers coups : le tempo et la place dans la mesure ne tremblent pas.
class Follow
{
public:
    static constexpr int kPerBeat = 24;
    void tick (double t)
    {
        if (t - lastTick > 0.5) { points.clear(); odd.clear(); ready = false; if (! fresh) known = sure = false; }      // elle s'etait tue
        fresh = false;
        ++count;
        lastTick = t;
        const Point p { double (count), t };
        if (ready)
        {
            const double late = (t - (first + slope * count)) / slope;              // en coups
            if (std::abs (late) > 0.6)
            {
                odd.push_back (p);
                if (odd.size() < 8) return;                                          // un paquet en retard : la suite le dira
                double a, b;
                fit (odd, a, b);
                if (b * kPerBeat < 60 / (kFollowFastest * 1.01)) { odd.erase (odd.begin()); return; }      // tout un paquet d'un coup : attendre la suite
                if (late >= 3 && std::abs (b / slope - 1) < 0.04)                    // meme tempo, mais plus tard : des coups se sont perdus
                {
                    const double lost = std::round (late);
                    for (Point& o : odd) o.n += lost;
                    count += (long long) lost;
                    points.insert (points.end(), odd.begin(), odd.end());
                }
                else points = odd;                                                   // le tempo a change d'un coup
                odd.clear();
                return refit();
            }
            odd.clear();
        }
        points.push_back (p);
        if (points.size() >= kPerBeat) ready = true;
        refit();
    }
    void start (int from = 0)                                       // le prochain coup porte ce numero (0 : debut du morceau)
    {
        const long long shift = from - 1 - count;
        for (auto* l : { &points, &odd }) for (Point& p : *l) p.n += double (shift);
        count += shift;
        offset = 0;
        floor = double (from) / kPerBeat;
        known = sure = fresh = true;
        if (points.size() > 1) refit();
    }
    void clear() { *this = Follow(); }
    bool locked (double now) const { return ready && now - lastTick < 0.5 && slope > 0 && bpm() >= kFollowSlowest * 0.99 && bpm() <= kFollowFastest * 1.01; }
    double bpm() const { return 60 / (slope * kPerBeat); }
    double beats (double now) const { return std::max (floor, (now - first) / slope / kPerBeat + offset); }
    void place (double at, double now, bool byHand) { floor = -1e18; offset += at - beats (now); known = true; sure |= byHand; }
    bool isPlaced() const { return known; }
    bool isSure() const { return sure; }                            // on sait vraiment ou tombe le temps : Start recu, ou un Tap
    double heard() const { return lastTick; }
private:
    struct Point { double n, t; };
    static void fit (const std::vector<Point>& l, double& a, double& b)              // t = a + b n
    {
        double n = 0, t = 0, nn = 0, nt = 0;
        for (const Point& p : l) { n += p.n - l[0].n; t += p.t - l[0].t; }
        n /= double (l.size());
        t /= double (l.size());
        for (const Point& p : l) { const double x = p.n - l[0].n - n; nn += x * x; nt += x * (p.t - l[0].t - t); }
        b = nn > 0 ? nt / nn : 0;
        a = l[0].t + t - b * (n + l[0].n);
    }
    void refit()
    {
        size_t old = 0;                                              // deux temps, ou 1,6 s si c'est plus long
        while (points.size() - old > 2 * kPerBeat && points.back().t - points[old].t > 1.6) ++old;
        points.erase (points.begin(), points.begin() + (long) old);
        fit (points, first, slope);
    }
    std::vector<Point> points, odd;
    long long count = -1;
    double first = 0, slope = 0, lastTick = -10, offset = 0, floor = -1e18;
    bool ready = false, known = false, sure = false, fresh = false;
};
}
