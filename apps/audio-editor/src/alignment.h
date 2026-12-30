// Fuzzy Quick Audio Editor — AE4b2 : mesurer le retard d'une boucle (un cable de la sortie vers l'entree). On joue cinq sons brefs,
// et on les cherche dans ce qui revient. Calculs seuls. Licence : GPLv3.
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace alignment
{
constexpr int kTimes = 5;
constexpr double kEvery = 0.6, kLong = 0.012, kReach = 0.28;          // secondes ; kReach : le plus grand ecart cherche
constexpr double kTotal = kEvery * (kTimes + 1);

inline std::vector<float> chirp (double rate)         // de 800 a 6000 Hz : une place sure, meme avec du souffle
{
    std::vector<float> c ((size_t) std::max (8.0, rate * kLong));
    const double pi = 3.14159265358979323846, n = (double) c.size();
    for (size_t i = 0; i < c.size(); ++i)
    {
        const double x = (double) i / n, t = (double) i / rate;
        c[i] = (float) (0.35 * std::sin (pi * x) * std::sin (2 * pi * (800 + 2600 * x) * t));
    }
    return c;
}
inline std::vector<float> signal (double rate)
{
    std::vector<float> s ((size_t) (rate * kTotal));
    const auto c = chirp (rate);
    for (int k = 1; k <= kTimes; ++k) std::copy (c.begin(), c.end(), s.begin() + (std::ptrdiff_t) std::llround (k * kEvery * rate));
    return s;
}
// Retard, en secondes, de ce qui revient ; `start` : la place, dans `take`, du debut de ce qu'on a joue. Rien : le son n'est pas revenu
inline std::optional<double> delay (const std::vector<float>& take, double rate, double start)
{
    const auto c = chirp (rate);
    double own = 0;
    for (float x : c) own += x * x;
    std::vector<double> found;
    const long reach = std::lround (kReach * rate), size = (long) c.size();
    for (int k = 1; k <= kTimes; ++k)
    {
        const long middle = std::lround (start + k * kEvery * rate);
        double best = 0, place = 0;
        for (long d = -reach; d <= reach; ++d)
        {
            const long a = middle + d;
            if (a < 0 || a + size > (long) take.size()) continue;
            double both = 0, there = 0;
            for (long i = 0; i < size; ++i) { const double x = take[(size_t) (a + i)]; both += x * c[(size_t) i]; there += x * x; }
            if (there < own * 1e-6) continue;         // plus de 60 dB en dessous : rien
            const double like = std::abs (both) / std::sqrt (own * there);           // un cable peut inverser le signe
            if (like > best) { best = like; place = (double) d; }
        }
        if (best > 0.6) found.push_back (place / rate);
    }
    if (found.size() < 4) return {};
    std::sort (found.begin(), found.end());
    const double middle = found[found.size() / 2];
    if (std::count_if (found.begin(), found.end(), [=] (double x) { return std::abs (x - middle) < 0.001; }) < 4) return {};
    return middle;
}
}
