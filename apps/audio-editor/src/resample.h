// Fuzzy Quick Audio Editor — AE2b : changer la frequence d'un son (sinus cardinal fenetre, 48 passages par zero, repliement coupe).
// Calculs seuls. Licence : GPLv3.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

class Resampler
{
public:
    Resampler (double from, double to) : step (from / to), cut (std::min (1.0, to / from) * 0.97), half ((int) std::ceil (kZeros / cut)), table ((size_t) kZeros * kFine + 2)
    {
        const double pi = 3.14159265358979323846, beta = 9;
        const auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / 2 / k) * (x / 2 / k); s += t; } return s; };
        for (size_t i = 0; i < table.size(); ++i)
        {
            const double x = (double) i / kFine, w = std::min (1.0, x / kZeros);
            table[i] = (float) ((i == 0 ? 1.0 : std::sin (pi * x) / (pi * x)) * bessel (beta * std::sqrt (1 - w * w)) / bessel (beta));
        }
    }
    int margin() const { return half + 1; }           // ce qu'il faut lire avant et apres
    double placeOf (std::int64_t out) const { return (double) out * step; }
    // `in[0]` est l'echantillon numero `first` de la source
    float at (const float* in, std::int64_t first, double place) const
    {
        const std::int64_t mid = (std::int64_t) std::floor (place);
        double sum = 0;
        for (std::int64_t i = mid - half + 1; i <= mid + half; ++i)
        {
            const double x = std::abs (place - (double) i) * cut * kFine;
            const size_t k = (size_t) x;
            if (k + 1 >= table.size()) continue;
            sum += in[i - first] * (table[k] + (float) (x - (double) k) * (table[k + 1] - table[k]));
        }
        return (float) (sum * cut);
    }

private:
    static constexpr int kZeros = 48, kFine = 512;
    double step, cut;
    int half;
    std::vector<float> table;
};
