// Fuzzy Quick Audio Editor — AE2b : le niveau percu d'un son entier, en LUFS (ITU-R BS.1770-4 : filtre K, blocs de 400 ms, deux seuils).
// Un son mono compte comme joue des deux cotes. Calculs seuls. Licence : GPLv3.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

class Loudness
{
public:
    explicit Loudness (double rate) : hop (std::max (1, (int) std::lround (rate * 0.1)))
    {
        const double pi = 3.14159265358979323846;
        {   // les aigus, un peu plus forts
            const double k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196, vh = std::pow (10.0, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416), a = 1 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
        }
        {   // les graves, moins
            const double k = std::tan (pi * 38.13547087602444 / rate), q = 0.5003270373238773, a = 1 + k / q + k * k;
            pass = { 1, -2, 1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
        }
    }
    void add (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = side[0].run (l[i], shelf, pass), b = side[1].run (r[i], shelf, pass);
            sum += a * a + b * b;
            if (++count == hop) { hops.push_back (sum / hop); sum = 0; count = 0; }
        }
    }
    double lufs() const                               // -200 : silence
    {
        std::vector<double> blocks;
        for (size_t i = 0; i + 4 <= hops.size(); ++i) blocks.push_back ((hops[i] + hops[i + 1] + hops[i + 2] + hops[i + 3]) / 4);
        if (blocks.empty())                           // moins de 400 ms : tout d'un bloc
        {
            double all = sum;
            for (double h : hops) all += h * hop;
            const double n = (double) hops.size() * hop + count;
            return n > 0 ? level (all / n) : -200;
        }
        const auto mean = [&] (double above)
        {
            double t = 0;
            int n = 0;
            for (double b : blocks) if (level (b) > above) { t += b; ++n; }
            return n > 0 ? t / n : 0.0;
        };
        const double first = mean (-70);
        return first > 0 ? level (mean (level (first) - 10)) : -200;
    }

private:
    struct Filter { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Side
    {
        double z[4] {};
        double run (double x, const Filter& f, const Filter& g)
        {
            const double y = f.b0 * x + z[0];
            z[0] = f.b1 * x - f.a1 * y + z[1];
            z[1] = f.b2 * x - f.a2 * y;
            const double w = g.b0 * y + z[2];
            z[2] = g.b1 * y - g.a1 * w + z[3];
            z[3] = g.b2 * y - g.a2 * w;
            return w;
        }
    };
    static double level (double power) { return power > 1e-20 ? -0.691 + 10 * std::log10 (power) : -200; }
    int hop, count = 0;
    double sum = 0;
    std::vector<double> hops;
    Filter shelf, pass;
    Side side[2];
};
