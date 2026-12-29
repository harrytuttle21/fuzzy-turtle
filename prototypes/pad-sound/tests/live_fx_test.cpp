// PF1 (29/12) : Live FX, les calculs seuls : rien ne change sans doigt, effets mesures, retour au son normal, queues, PANIC, solidite.
// live_fx_tests
#include <fuzzy/live.h>
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>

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
Buf run (L::Master& m, Buf l, std::function<void (double)> each = {}, int block = 128, double bpm = 120)
{
    right = l;
    for (size_t at = 0; at < l.size(); at += (size_t) block)
    {
        if (each) each ((double) at / kRate);
        m.process (l.data() + at, right.data() + at, (int) std::min ((size_t) block, l.size() - at), { bpm, 0, false });
    }
    return l;
}
// un geste : doigt pose de `from` a `to`
std::function<void (double)> finger (L::Master& m, int fx, float x, double from, double to) { return [&m, fx, x, from, to] (double t) { m.strip (fx, x, t >= from && t < to); }; }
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
        m.strip (L::Pitch, 0.9f, true);
        check (run (m, song) == song && ! m.busy(), "un effet pas encore fait (PF1b) : rien");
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
        for (int fx : { (int) L::FilterFx, (int) L::Crush, (int) L::Echo, (int) L::ReverbFx })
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

    std::printf ("\n-- 6. Textes et cout\n");
    check (L::say (L::FilterFx, 0.5f) == "Normal" && L::say (L::FilterFx, 0.25f) == "Low pass 1.0 kHz" && L::say (L::FilterFx, 1) == "High pass 8.0 kHz" && L::say (L::Crush, 1) == "3 bits, 3.1 kHz" && L::say (L::Echo, 0.5f) == "Echo 50 %",
           L::say (L::FilterFx, 0.25f) + " / " + L::say (L::FilterFx, 1) + " / " + L::say (L::Crush, 1) + " / " + L::say (L::Echo, 0.5f));
    for (const auto& e : L::effects())
    {
        std::string all = e.name;
        for (const auto& k : e.knobs) if (e.ready) all += std::string ("  ") + k.name + " " + k.text (k.start);
        if (e.ready) check (e.knobs[0].name[0] != 0 && e.note[0] != 0, all);
    }
    for (int fx : { (int) L::FilterFx, (int) L::Crush, (int) L::Echo, (int) L::ReverbFx })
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
