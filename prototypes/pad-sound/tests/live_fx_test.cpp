// PF1 (29/12) : Live FX, les calculs seuls (les 8 effets) : rien ne change sans doigt, effets mesures, retour au son normal, queues, PANIC, solidite.
// live_fx_tests
#include <fuzzy/live.h>
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <tuple>

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const std::string& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.c_str()); }
std::string num (double a) { char t[40]; std::snprintf (t, sizeof t, "%.2f", a); return t; }
using Buf = std::vector<float>;
constexpr double kRate = 48000;
namespace L = fzfx::live;
Buf sine (double hz, double amp, double seconds) { Buf b ((size_t) (seconds * kRate)); for (size_t i = 0; i < b.size(); ++i) b[i] = (float) (amp * std::sin (2 * 3.14159265358979 * hz * (double) i / kRate)); return b; }
double rms (const Buf& b, double from, double to) { double s = 0; size_t n = 0; for (size_t i = (size_t) (from * kRate); i < std::min (b.size(), (size_t) (to * kRate)); ++i, ++n) s += (double) b[i] * b[i]; return std::sqrt (s / (double) std::max<size_t> (1, n)); }
double db (double g) { return 20 * std::log10 (std::max (g, 1e-9)); }
double jump (const Buf& b, double from, double to) { double m = 0; for (size_t i = (size_t) (from * kRate) + 1; i < std::min (b.size(), (size_t) (to * kRate)); ++i) m = std::max (m, (double) std::abs (b[i] - b[i - 1])); return m; }
Buf right;
Buf run (L::Master& m, Buf l, std::function<void (double)> each = {}, int block = 128, double bpm = 120, bool playing = false)
{
    right = l;
    for (size_t at = 0; at < l.size(); at += (size_t) block)
    {
        if (each) each ((double) at / kRate);
        m.process (l.data() + at, right.data() + at, (int) std::min ((size_t) block, l.size() - at), { bpm, playing ? (double) at / kRate * bpm / 60 : 0, playing });
    }
    return l;
}
// un geste : doigt pose de `from` a `to`
std::function<void (double)> finger (L::Master& m, int fx, float x, double from, double to) { return [&m, fx, x, from, to] (double t) { m.strip (fx, x, t >= from && t < to); }; }
// Combien d'un son pur de `hz` (amplitude)
double tone (const Buf& b, double hz, double from, double to) { double c = 0, s = 0; size_t n = 0; for (size_t i = (size_t) (from * kRate); i < (size_t) (to * kRate); ++i, ++n) { const double a = 2 * 3.14159265358979 * hz * (double) i / kRate; c += b[i] * std::cos (a); s += b[i] * std::sin (a); } return 2 * std::hypot (c, s) / (double) n; }
Buf noise (double seconds) { std::mt19937 dice (3); std::uniform_real_distribution<float> any (-0.3f, 0.3f); Buf b ((size_t) (seconds * kRate)); for (auto& v : b) v = any (dice); return b; }
bool same (const Buf& a, size_t at, const Buf& b, size_t from, size_t n) { for (size_t i = 0; i < n; ++i) if (std::abs (a[at + i] - b[from + i]) > 1e-6f) return false; return true; }
bool finite (const Buf& b) { return std::all_of (b.begin(), b.end(), [] (float v) { return std::isfinite (v); }); }
}

int main()
{
    std::printf ("live_fx_tests\n\n-- 1. Sans doigt\n");
    const auto song = sine (220, 0.4, 2);
    {
        L::Master m;
        m.prepare (kRate);
        check (run (m, song) == song && ! m.busy(), "rien de touche : le son est le meme, a l'echantillon pres");
        for (int fx = 0; fx < L::kCount; ++fx) for (int k = 0; k < L::kKnobs; ++k) m.set (fx, k, 0.9f);
        check (run (m, song) == song, "les reglages seuls ne changent rien");
        for (int fx = 0; fx < L::kCount; ++fx)
        {
            m.strip (fx, 0.9f, false);
            check (run (m, song) == song && ! m.busy(), std::string (L::effects()[(size_t) fx].name) + " choisi, sans doigt : le son ne change pas");
        }
        m.strip (99, 0.5f, true); m.strip (-1, 0.5f, true); m.strip (L::Crush, std::nanf (""), true); m.set (99, 0, 1); m.set (0, 9, 1); m.set (L::Echo, 1, std::nanf (""));
        check (run (m, song) == song, "valeurs hors limites : ignorees");
        m.strip (L::FilterFx, 0.5f, true);
        check (run (m, song) == song && m.busy(), "doigt au milieu du filtre : rien ne change");
    }

    std::printf ("\n-- 2. Filter\n");
    for (const auto& [hz, x, want, what] : { std::tuple { 4000.0, 0.25f, -20.0, "a gauche (1 kHz) : un aigu de 4 kHz disparait" }, { 60.0, 0.25f, 0.0, "a gauche : une basse de 60 Hz reste" },
                                             { 60.0, 0.75f, -20.0, "a droite (400 Hz) : la basse disparait" }, { 4000.0, 0.75f, 0.0, "a droite : l'aigu reste" } })
    {
        L::Master m;
        m.prepare (kRate);
        m.set (L::FilterFx, 0, 0);
        m.set (L::FilterFx, 1, 0);
        const auto in = sine (hz, 0.4, 2);
        const auto out = run (m, in, finger (m, L::FilterFx, x, 0.5, 1.5));
        const double during = db (rms (out, 1.0, 1.4) / rms (in, 1.0, 1.4));
        check (want < 0 ? during < want : std::abs (during) < 0.5, std::string (what) + " : " + num (during) + " dB");
        const size_t back = (size_t) (1.75 * kRate);
        check (std::equal (out.begin() + (long) back, out.end(), in.begin() + (long) back) && ! m.busy(), "doigt leve : le son d'origine exact, en moins de 250 ms");
        check (jump (out, 0.4, 1.9) < jump (in, 0.4, 1.9) * 1.25 + 0.01, "sans clic : " + num (1000 * jump (out, 0.4, 1.9)) + " contre " + num (1000 * jump (in, 0.4, 1.9)) + " milliemes");
    }
    {
        L::Master m;
        m.prepare (kRate);
        const auto in = sine (80, 0.4, 2);
        const auto out = run (m, in, [&] (double t) { m.strip (L::FilterFx, (float) (0.5 + 0.5 * std::sin (t * 9)), true); });
        check (finite (out) && jump (out, 0, 2) < 0.03, "aller-retour rapide d'un bout a l'autre : sans clic, " + num (1000 * jump (out, 0, 2)) + " milliemes");
        double most = 0;
        for (const float hz : { 80.f, 200.f, 500.f, 1200.f, 3000.f })
        {
            L::Master loud;
            loud.prepare (kRate);
            loud.set (L::FilterFx, 0, 1);
            const float x = 0.5f * std::log (hz / 60) / std::log (300.0f);
            const auto tone = sine (hz, 0.2, 1);
            most = std::max (most, db (rms (run (loud, tone, finger (loud, L::FilterFx, x, 0, 2)), 0.5, 1) / rms (tone, 0.5, 1)));
        }
        check (most < 11, "Resonance a fond : la pointe ne depasse pas " + num (most) + " dB");
    }

    std::printf ("\n-- 3. Crush\n");
    {
        L::Master m;
        m.prepare (kRate);
        m.set (L::Crush, 1, 0);
        const auto out = run (m, song, finger (m, L::Crush, 1.0f, 0.5, 1.5));
        Buf diff = out;
        for (size_t i = 0; i < diff.size(); ++i) diff[i] -= song[i];
        check (db (rms (diff, 1, 1.4) / rms (song, 1, 1.4)) > -12 && std::abs (db (rms (out, 1, 1.4) / rms (song, 1, 1.4))) < 3, "a fond : tres abime, a peu pres aussi fort");
        std::vector<float> seen;
        for (size_t i = 48000; i < 49000; ++i) if (std::find (seen.begin(), seen.end(), out[i]) == seen.end()) seen.push_back (out[i]);
        check (seen.size() < 12, "3 bits : " + std::to_string (seen.size()) + " valeurs differentes");
        const size_t back = (size_t) (1.7 * kRate);
        check (std::equal (out.begin() + (long) back, out.end(), song.begin() + (long) back) && ! m.busy(), "doigt leve : le son d'origine exact");
        L::Master soft;
        soft.prepare (kRate);
        soft.set (L::Crush, 1, 0);
        const auto light = run (soft, song, finger (soft, L::Crush, 0.02f, 0, 2));
        for (size_t i = 0; i < diff.size(); ++i) diff[i] = light[i] - song[i];
        check (db (rms (diff, 1, 2) / rms (song, 1, 2)) < -20, "au tout debut du ruban : presque rien");
        L::Master none;
        none.prepare (kRate);
        none.set (L::Crush, 2, 0);
        check (run (none, song, finger (none, L::Crush, 1, 0, 2)) == song, "Mix a 0 % : le son d'origine");
    }

    std::printf ("\n-- 4. Echo, Reverb : la fin sonne, le son direct revient\n");
    {
        Buf hit ((size_t) (12 * kRate));
        for (size_t i = 0; i < 4800; ++i) hit[i + 4800] = (float) (0.5 * std::exp (-(double) i / 800) * std::sin (2 * 3.14159265 * 300 * (double) i / kRate));
        L::Master m;
        m.prepare (kRate);
        const auto out = run (m, hit, finger (m, L::Echo, 1, 0, 0.35));   // 1/8 D a 120 : 0,375 s
        const auto at = [&] (const Buf& b, double t) { return rms (b, t, t + 0.05); };
        const double direct = at (out, 0.1);
        check (std::abs (db (direct / at (hit, 0.1))) < 0.1, "le coup direct ne change pas");
        const Buf r = right;
        const double e1 = std::max (at (out, 0.475), at (r, 0.475)), e2 = std::max (at (out, 0.85), at (r, 0.85)), e3 = std::max (at (out, 1.225), at (r, 1.225));
        check (db (e1 / direct) > -6 && e2 < e1 && e3 < e2 && e3 > 0.003, "echos a 0,375 s (1/8 pointe), qui s'eteignent apres le doigt : " + num (db (e1 / direct)) + ", " + num (db (e2 / direct)) + ", " + num (db (e3 / direct)) + " dB");
        check (rms (out, 0.65, 0.8) < e1 / 10, "rien entre deux echos");

        L::Master room;
        room.prepare (kRate);
        const auto wet = run (room, hit, finger (room, L::ReverbFx, 1, 0, 0.5));
        check (rms (wet, 0.6, 1.0) > 0.002 && rms (wet, 2, 2.4) < rms (wet, 0.6, 1.0) / 2, "Reverb : une queue, qui baisse : " + num (db (rms (wet, 0.6, 1.0) / direct)) + ", " + num (db (rms (wet, 2, 2.4) / direct)) + " dB");
        const auto tone = sine (220, 0.4, 3);
        L::Master far;
        far.prepare (kRate);
        far.strip (L::ReverbFx, 1, true);
        far.set (L::ReverbFx, 1, 1);                 // (sans grave dans la reverb : on mesure le son direct)
        const auto away = run (far, tone);
        check (db (rms (away, 1, 3) / rms (tone, 1, 3)) < 3, "a fond : pas plus fort que le son d'origine : " + num (db (rms (away, 1, 3) / rms (tone, 1, 3))) + " dB");
    }
    {
        L::Master m;
        m.prepare (kRate);
        const auto in = sine (220, 0.4, 14);
        Buf cutIn = in;
        std::fill (cutIn.begin() + 48000, cutIn.end(), 0.0f);
        m.set (L::Echo, 1, 0.2f);
        const auto out = run (m, cutIn, finger (m, L::Echo, 1, 0, 0.9));
        check (! m.busy() && std::all_of (out.end() - 48000, out.end(), [] (float v) { return v == 0; }), "la queue finie : l'effet s'arrete tout a fait");
    }

    {
        // un accord tenu 6 secondes, reglages de depart : aucun effet ne fait bondir le volume du morceau
        Buf chord ((size_t) (6 * kRate));
        for (size_t i = 0; i < chord.size(); ++i) for (const double hz : { 110.0, 220.0, 277.2, 329.6, 440.0, 554.4 }) chord[i] += (float) (0.07 * std::sin (2 * 3.14159265358979 * hz * (double) i / kRate));
        for (int fx = 0; fx < L::kCount; ++fx)
        {
            double most = -100;
            for (const float x : { 0.1f, 0.4f, 0.75f, 1.0f })
            {
                L::Master m;
                m.prepare (kRate);
                m.strip (fx, x, true);
                most = std::max (most, db (rms (run (m, chord), 3, 6) / rms (chord, 3, 6)));
            }
            check (most < 4, std::string ("volume, accord tenu : ") + L::effects()[(size_t) fx].name + " au plus " + num (most) + " dB");
        }
    }

    std::printf ("\n-- 5. Changer d'effet, PANIC, solidite\n");
    {
        L::Master m;
        m.prepare (kRate);
        const auto out = run (m, song, [&] (double t) { t < 0.7 ? m.strip (L::FilterFx, 0.2f, true) : t < 1.2 ? m.strip (L::Crush, 0.3f, true) : m.strip (L::Echo, 0.0f, false); });
        check (finite (out) && std::abs (out.back() - song.back()) < 1e-6, "Filter puis Crush sans lever : le premier rend la main, puis tout redevient normal");
        L::Master p;
        p.prepare (kRate);
        const auto echo = run (p, song, [&] (double t) { if (t < 0.5) p.strip (L::Echo, 1, true); else if (t < 0.503) p.panic(); });
        Buf after = echo;
        for (size_t i = 0; i < after.size(); ++i) after[i] -= song[i];
        check (rms (after, 0.4, 0.5) > 0.05 && rms (after, 0.6, 2.0) < 1e-4, "PANIC : plus de doigt, plus d'echo");
        std::mt19937 dice (7);
        std::uniform_real_distribution<float> any (0, 1);
        L::Master wild;
        wild.prepare (kRate);
        double top = 0;
        bool ok = true;
        for (int round = 0; round < 400; ++round)
        {
            Buf b (1 + dice() % 700);
            for (auto& v : b) v = 2 * any (dice) - 1;
            for (int k = 0; k < 3; ++k) wild.set ((int) (dice() % L::kCount), (int) (dice() % L::kKnobs), any (dice));
            wild.strip ((int) (dice() % L::kCount), any (dice), any (dice) < 0.8f);
            const auto o = run (wild, b, {}, (int) b.size(), 60 + 120 * any (dice));
            ok &= finite (o);
            for (float v : o) top = std::max (top, (double) std::abs (v));
        }
        check (ok && top < 12, "gestes et reglages au hasard sur un bruit a 0 dB : jamais de son casse (crete " + num (top) + ")");
        for (int block : { 32, 480, 2048 })
        {
            L::Master a, b;
            a.prepare (kRate); b.prepare (kRate);
            a.strip (L::FilterFx, 0.3f, true); b.strip (L::FilterFx, 0.3f, true);
            const auto x = run (a, song, {}, 32), y = run (b, song, {}, block);
            double most = 0;
            for (size_t i = 0; i < x.size(); ++i) most = std::max (most, (double) std::abs (x[i] - y[i]));
            check (most < 1e-4, "meme son avec des blocs de " + std::to_string (block));
        }
    }

    std::printf ("\n-- 6. Pitch\n");
    for (const auto& [hz, x, st] : { std::tuple { 440.0, 1.0f, 12.0 }, { 440.0, 0.0f, -12.0 }, { 440.0, 0.75f, 6.0 }, { 55.0, 1.0f, 12.0 }, { 82.0, 0.0f, -12.0 }, { 110.0, 0.25f, -6.0 } })
    {
        L::Master m;
        m.prepare (kRate);
        const auto in = sine (hz, 0.4, 4);
        const auto out = run (m, in, finger (m, L::Pitch, x, 0.5, 3));
        const double want = hz * std::exp2 (st / 12), level = rms (out, 1, 2.9) / rms (in, 1, 2.9);
        // l'energie autour de la note voulue (un saut de grain l'elargit un peu)
        double most = 0;
        for (double f = want * 0.99; f < want * 1.01; f += 0.25) most = std::max (most, tone (out, f, 1, 2.9));
        check (most > 0.33 && std::abs (db (level)) < 1, num (hz) + " Hz, " + num (st) + " demi-tons : " + num (want) + " Hz a " + num (most / 0.4 * 100) + " %, volume " + num (db (level)) + " dB");
        check (jump (out, 0.4, 3.5) < 0.4 * 2 * 3.1416 * std::max (hz, want) / kRate * 1.6 + 0.004, "sans clic : " + num (1000 * jump (out, 0.4, 3.5)) + " milliemes");
        const size_t back = (size_t) (3.25 * kRate);
        check (std::equal (out.begin() + (long) back, out.end(), in.begin() + (long) back) && ! m.busy(), "doigt leve : le son d'origine exact");
    }
    {
        L::Master m;
        m.prepare (kRate);
        check (run (m, song, finger (m, L::Pitch, 0.5f, 0, 2)) == song, "doigt au milieu : rien ne change");
        const auto wah = run (m, song, [&] (double t) { m.strip (L::Pitch, (float) (0.5 + 0.5 * std::sin (t * 7)), true); });
        check (finite (wah) && jump (wah, 0, 2) < 0.4 * 2 * 3.1416 * 440 / kRate * 1.8, "glisse d'un bout a l'autre : sans clic, " + num (1000 * jump (wah, 0, 2)) + " milliemes");
        Buf hits ((size_t) (4 * kRate));                       // des coups secs : ils restent a leur place dans le temps
        for (int h = 0; h < 8; ++h) for (size_t i = 0; i < 6000; ++i) hits[(size_t) h * 24000 + i] = (float) (0.6 * std::exp (-(double) i / 900) * std::sin (2 * 3.14159265 * 200 * (double) i / kRate));
        for (float x : { 0.0f, 1.0f })
        {
            L::Master d;
            d.prepare (kRate);
            const auto out = run (d, hits, finger (d, L::Pitch, x, 0, 4));
            double worst = 0, top = 0;
            int extra = 0;
            for (int h = 2; h < 8; ++h)
            {
                size_t at = (size_t) h * 24000 - 2000;
                while (at < (size_t) h * 24000 + 12000 && std::abs (out[at]) < 0.05f) ++at;
                worst = std::max (worst, ((double) at - h * 24000.0) / kRate * 1000);
                for (size_t i = 0; i < 24000 && (size_t) h * 24000 + i < out.size(); ++i) { top = std::max (top, (double) std::abs (out[(size_t) h * 24000 + i])); if (i > 12000 && std::abs (out[(size_t) h * 24000 + i]) > 0.05f) ++extra; }
            }
            check (worst < 110 && extra == 0 && top < 0.75, std::string (x > 0.5f ? "+12" : "-12") + ", batterie : au plus " + num (worst) + " ms de retard, pas de coup en trop, crete " + num (top));
        }
    }

    std::printf ("\n-- 7. Tape Stop\n");
    {
        L::Master m;
        m.prepare (kRate);
        const auto in = sine (440, 0.4, 5);
        const auto half = run (m, in, finger (m, L::TapeStop, 0.5f, 0.5, 3), 128, 120, true);
        check (tone (half, 220, 1.5, 2.9) > 0.38, "a moitie : 440 Hz devient 220 Hz");
        check (jump (half, 0.4, 4) < 0.4 * 2 * 3.1416 * 440 / kRate * 1.5, "sans clic");
        L::Master n;
        n.prepare (kRate);
        const auto stop = run (n, in, finger (n, L::TapeStop, 1, 1, 3.1), 128, 120, true);
        check (rms (stop, 1.02, 1.08) > 0.1 && rms (stop, 2.2, 3.1) < 1e-4, "a fond : ralentit, puis le silence");
        check (rms (stop, 3.1, 3.48) < 1e-4 && rms (stop, 3.6, 3.9) > 0.2, "Restart 1/4 : lache a 3,1 s, la musique repart sur le temps, a 3,5 s");
        check (same (stop, (size_t) (3.8 * kRate), in, (size_t) (3.8 * kRate), 48000) && ! n.busy(), "ensuite : le son d'origine exact, dans le temps");
        L::Master now;
        now.prepare (kRate);
        now.set (L::TapeStop, 2, 0);
        const auto quick = run (now, in, finger (now, L::TapeStop, 1, 1, 3.1), 128, 120, true);
        check (rms (quick, 3.17, 3.4) > 0.2, "Restart Now : tout de suite");
        L::Master bar;
        bar.prepare (kRate);
        bar.set (L::TapeStop, 2, 1);
        const auto four = run (bar, in, finger (bar, L::TapeStop, 1, 1, 3.1), 128, 120, true);
        check (rms (four, 3.1, 3.98) < 1e-4 && rms (four, 4.1, 4.5) > 0.2, "Restart 1 bar : a la mesure (4 s)");
        L::Master cut;
        cut.prepare (kRate);
        cut.set (L::TapeStop, 2, 1);
        const auto panic = run (cut, in, [&] (double t) { if (t < 2.5) cut.strip (L::TapeStop, 1, t > 1); else if (t < 2.503) cut.panic(); }, 128, 120, true);
        check (rms (panic, 2.55, 2.9) > 0.2, "PANIC : la musique revient tout de suite, sans attendre la mesure");
        const auto still = run (now, in, finger (now, L::TapeStop, 0, 0.5, 3), 128, 120, true);
        check (rms (still, 1, 2) > 0.28 * 0.98 && jump (still, 0, 5) < 0.03, "tout a gauche : vitesse normale");
        L::Master air;
        air.prepare (kRate);
        air.set (L::TapeStop, 1, 1);
        const Buf quiet ((size_t) (3 * kRate));
        const auto hiss = run (air, quiet, finger (air, L::TapeStop, 0.3f, 0, 3), 128, 120, true);
        check (db (rms (hiss, 1, 2)) > -45 && db (rms (hiss, 1, 2)) < -25, "Noise a fond : un souffle a " + num (db (rms (hiss, 1, 2))) + " dB");
        L::Master slow;                              // HOLD a mi-vitesse pendant une minute : la memoire est pleine a 44 s
        slow.prepare (kRate);
        const auto minute = sine (440, 0.4, 60);
        const auto kept = run (slow, minute, finger (slow, L::TapeStop, 0.5f, 0.5, 70), 512, 120, true);
        double quietest = 1;
        for (double t = 1; t < 59; t += 0.05) quietest = std::min (quietest, rms (kept, t, t + 0.05));
        check (tone (kept, 220, 50, 50.5) > 0.3 && quietest > 0.1 && jump (kept, 0, 60) < 0.04, "ralentie une minute : toujours a mi-vitesse, sans trou ni clic : " + num (tone (kept, 220, 50, 50.5)) + ", " + num (quietest) + ", " + num (1000 * jump (kept, 0, 60)));
    }

    std::printf ("\n-- 8. Stutter\n");
    {
        const auto in = noise (6);                   // un bruit : chaque instant est unique
        // 1/8 a 120 BPM = 0,25 s ; doigt a 1,03 s : en retard sur le temps (1 s), la boucle part quand meme du temps
        for (const auto& [x, quarters, name] : { std::tuple { 0.05f, 1.0, "1/4" }, { 0.2f, 0.5, "1/8" }, { 0.35f, 1.0 / 3, "1/8 T" }, { 0.5f, 0.25, "1/16" }, { 0.65f, 1.0 / 6, "1/16 T" }, { 0.8f, 0.125, "1/32" }, { 0.95f, 0.0625, "1/64" } })
        {
            L::Master m;
            m.prepare (kRate);
            m.set (L::Stutter, 0, 1);
            const auto out = run (m, in, finger (m, L::Stutter, x, 1.03, 4), 128, 120, true);
            const size_t loop = (size_t) std::lround (quarters * 24000), start = 48000 - 384, first = start + (24000 / loop + 1) * loop;
            bool ok = true;
            for (size_t k = 0; k < 4 && first + (k + 1) * loop < 4 * 48000; ++k) ok &= same (out, first + k * loop + 200, in, start + 200, loop - 250);
            check (ok, std::string (name) + " : le passage qui commence sur le temps, repete a l'identique");
            check (same (out, (size_t) (4.05 * kRate), in, (size_t) (4.05 * kRate), 48000) && ! m.busy(), "doigt leve : le son d'origine exact");
        }
        const auto starts = [&] (double at, float knob) { L::Master m; m.prepare (kRate); m.set (L::Stutter, 0, 1); m.set (L::Stutter, 3, knob); return run (m, in, finger (m, L::Stutter, 0.2f, at, 4), 128, 120, true); };
        const auto early = starts (1.22, 2.0f / 3);
        check (same (early, 48000, in, 48000, 12000 - 400) && same (early, 72000 + 200, in, 60000 + 200, 11000), "un peu en avance (1,22 s) : attend la ligne suivante (1,25 s)");
        const auto quarter = starts (1.3, 1);
        check (same (quarter, 72000 + 12000 + 200, in, 48000 + 200, 11000), "Start 1/4 : depuis le temps d'avant (1 s)");
        L::Master soft;
        soft.prepare (kRate);
        soft.set (L::Stutter, 0, 0.5f);
        soft.set (L::Stutter, 1, 0.5f);
        const auto fade = run (soft, in, finger (soft, L::Stutter, 0.2f, 1, 4), 128, 120, true);
        check (rms (fade, 1.38, 1.48) < 1e-4 && rms (fade, 1.02, 1.1) > 0.1, "Gate 50 % : la moitie de chaque repetition est muette");
        check (rms (fade, 1.76, 1.85) < rms (fade, 1.26, 1.35) * 0.6 && rms (fade, 3.51, 3.6) < rms (fade, 1.26, 1.35) * 0.1, "Fade : de plus en plus doux");
        L::Master slide;
        slide.prepare (kRate);
        const auto low = sine (110, 0.4, 4);
        const auto out = run (slide, low, [&] (double t) { slide.strip (L::Stutter, (float) std::fmod (t * 0.9, 1.0), t > 0.5 && t < 3.5); }, 128, 120, true);
        check (finite (out) && jump (out, 0, 4) < 0.02, "glisse d'une longueur a l'autre : sans clic, " + num (1000 * jump (out, 0, 4)) + " milliemes");
        L::Master still;
        still.prepare (kRate);
        still.set (L::Stutter, 0, 1);
        const auto stopped = run (still, in, finger (still, L::Stutter, 0.2f, 1.03, 4));
        check (same (stopped, (size_t) (1.032 * kRate) + 12000 + 200, stopped, (size_t) (1.032 * kRate) + 24000 + 200, 11000), "lecture arretee : part tout de suite");
        L::Master gap;                               // le moteur s'est repose : ce qui est garde n'est plus « juste avant »
        gap.prepare (kRate);
        gap.strip (L::Stutter, 0.2f, false);
        run (gap, sine (300, 0.4, 1), {}, 128, 120, true);
        gap.rest();
        gap.strip (L::Stutter, 0.2f, true);
        const Buf quiet (24000);
        check (rms (run (gap, quiet, {}, 128, 120, true), 0, 0.5) < 1e-6, "apres un repos du moteur : rien d'ancien ne revient");
    }

    std::printf ("\n-- 9. Reverse\n");
    {
        const auto in = noise (8);
        for (const auto& [x, quarters, name] : { std::tuple { 0.1f, 4.0, "1 bar" }, { 0.4f, 2.0, "1/2" }, { 0.6f, 1.0, "1/4" }, { 0.9f, 0.5, "1/8" } })
        {
            L::Master m;
            m.prepare (kRate);
            m.set (L::ReverseFx, 0, 0);
            m.strip (L::ReverseFx, x, false);        // choisi : il ecoute
            const auto out = run (m, in, finger (m, L::ReverseFx, x, 4.03, 7), 128, 120, true);
            const size_t loop = (size_t) std::lround (quarters * 24000), start = 192000 - 384, turn = start + (loop < 48000 ? loop : 0);
            bool ok = true;
            for (size_t u = turn == start ? 3000 : 400; u < std::min<size_t> (loop - 400, 130000); ++u) ok &= std::abs (out[turn + u] - in[turn - 1 - u]) < 1e-6f;
            check (ok, std::string (name) + " : le passage d'avant, exactement a l'envers");
            check (same (out, (size_t) (7.05 * kRate), in, (size_t) (7.05 * kRate), 40000) && ! m.busy(), "doigt leve : le son d'origine exact");
        }
        L::Master fresh;
        fresh.prepare (kRate);
        const auto out = run (fresh, in, finger (fresh, L::ReverseFx, 0.6f, 0.05, 3), 128, 120, true);
        check (same (out, 0, in, 0, 23000) && ! same (out, 26000, in, 26000, 1000), "pas encore de passe : le son normal, puis a l'envers au tour suivant");
        L::Master thin;
        thin.prepare (kRate);
        thin.set (L::ReverseFx, 1, 1);
        const auto bass = sine (50, 0.4, 4);
        const auto cut = run (thin, bass, finger (thin, L::ReverseFx, 0.6f, 1, 4), 128, 120, true);
        check (db (rms (cut, 2, 3.5) / rms (bass, 2, 3.5)) < -15, "Low Cut a fond (500 Hz) : une basse de 50 Hz baisse de " + num (db (rms (cut, 2, 3.5) / rms (bass, 2, 3.5))) + " dB");
        L::Master soft;
        soft.prepare (kRate);
        const auto smooth = run (soft, bass, [&] (double t) { soft.strip (L::ReverseFx, (float) std::fmod (t * 0.7, 1.0), t > 1 && t < 3.6); }, 128, 120, true);
        check (jump (smooth, 0, 4) < 0.02, "glisse d'une longueur a l'autre : sans clic, " + num (1000 * jump (smooth, 0, 4)) + " milliemes");
    }
    {
        // Du plus long au plus court, tempo lent, blocs differents : meme son
        const auto in = noise (5);
        for (int fx : { (int) L::Pitch, (int) L::TapeStop, (int) L::Stutter, (int) L::ReverseFx })
        {
            const auto with = [&] (int block) { L::Master m; m.prepare (kRate); m.strip (fx, 0.3f, false); return run (m, in, finger (m, fx, 0.3f, 1.024, 3.072), block, 120, true); };
            const auto a = with (32), b = with (512);
            double most = 0;
            for (size_t i = 0; i < a.size(); ++i) most = std::max (most, (double) std::abs (a[i] - b[i]));
            check (most < 1e-4, std::string (L::effects()[(size_t) fx].name) + " : meme son avec des blocs de 32 et de 512 (" + num (most) + ")");
        }
    }

    std::printf ("\n-- 10. Textes et cout\n");
    check (L::say (L::Pitch, 1, 0.75f) == "+12.0 semitones" && L::say (L::Pitch, 0.25f, 0) == "-1.0 semitones" && L::say (L::Pitch, 0.5f, 1) == "Normal" && L::mark (L::Pitch, 0, 0.5f) == "-7" && L::mark (L::Pitch, 3, 0.5f) == "+3.5" && L::mark (L::Pitch, 2, 0) == "Normal",
           L::say (L::Pitch, 1, 0.75f) + " / " + L::mark (L::Pitch, 0, 0.5f) + " / " + L::mark (L::Pitch, 3, 0.5f));
    check (L::say (L::TapeStop, 1, 0) == "Stopped" && L::say (L::TapeStop, 0.25f, 0) == "Speed 75 %" && L::say (L::Stutter, 0, 0) == "Repeat 1/4" && L::say (L::Stutter, 1, 0) == "Repeat 1/64" && L::say (L::ReverseFx, 0.3f, 0) == "Backwards, by 1/2",
           L::say (L::TapeStop, 0.25f, 0) + " / " + L::say (L::Stutter, 1, 0) + " / " + L::say (L::ReverseFx, 0.3f, 0));
    check (L::say (L::FilterFx, 0.5f, 0) == "Normal" && L::say (L::FilterFx, 0.25f, 0) == "Low pass 1.0 kHz" && L::say (L::FilterFx, 1, 0) == "High pass 8.0 kHz" && L::say (L::Crush, 1, 0) == "3 bits, 3.1 kHz" && L::say (L::Echo, 0.5f, 0) == "Echo 50 %",
           L::say (L::FilterFx, 0.25f, 0) + " / " + L::say (L::FilterFx, 1, 0) + " / " + L::say (L::Crush, 1, 0) + " / " + L::say (L::Echo, 0.5f, 0));
    for (const auto& e : L::effects())
    {
        std::string all = e.name;
        for (const auto& k : e.knobs) all += std::string ("  ") + k.name + " " + k.text (k.start);
        check (e.knobs[0].name[0] != 0 && e.note[0] != 0, all);
    }
    for (int fx = 0; fx < L::kCount; ++fx)
    {
        L::Master m;
        m.prepare (kRate);
        m.strip (fx, 0.8f, true);
        const auto in = sine (220, 0.3, 10);
        const auto t0 = std::chrono::steady_clock::now();
        run (m, in);
        const double cost = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10 * 100;
        check (cost < 6, std::string (L::effects()[(size_t) fx].name) + " : " + num (cost) + " % d'un coeur");
    }
    std::printf ("\nlive_fx_tests : %d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
