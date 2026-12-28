// M1 (26/12) : memoire des samples des pads, sans carte son.
// La copie a l'envers n'existe que si Reverse est allume ; un sample remplace est libere, mais jamais tant qu'une voix le lit.
// cmake -DFUZZY_ENGINE_TESTS=ON ; build/sample_memory_tests_artefacts/.../sample_memory_tests
// Bibliotheques d'abord : le « #define private public » ne doit toucher que le moteur
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include <hidapi.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_osc/juce_osc.h>
#define private public       // le test installe le faux plugin directement (PluginRack::swap)
#define main engine_main
#include "../main.cpp"
#undef main
#undef private
#include <cstdio>
#include <set>


namespace {

int checks = 0, failures = 0;
void check (bool ok, const std::string& what)
{
    ++checks;
    failures += ok ? 0 : 1;
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.c_str());
}

constexpr int kN = 128;

// Une rampe : on sait ou en est la lecture, et dans quel sens
std::unique_ptr<Sample> ramp (double seconds, float from = 0.1f, float to = 0.9f)
{
    auto s = std::make_unique<Sample>();
    const int n = (int) (seconds * 48000);
    s->rate = 48000;
    s->data.setSize (2, n + 1);
    s->data.clear();
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
            s->data.setSample (c, i, from + (to - from) * (float) i / (float) n);
    return s;
}

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    std::vector<float> L = std::vector<float> (kN), R = std::vector<float> (kN);
    Bench() { eng.prepareBuses (48000, kN); bank.keepMs = 60; }
    void hit (int pad, int mode = 0, int note = 60, int poly = 0)
    {
        PadEvent e;
        e.pad = pad;
        e.velocity = 127;
        e.note = note;
        if (poly > 0)
            e.poly = poly;
        e.tag = 0;
        e.mode = mode;
        e.ticks = juce::Time::getHighResolutionTicks();
        q.push (e);
    }
    std::vector<float> render (int blocks)
    {
        std::vector<float> out;
        float* outs[2] = { L.data(), R.data() };
        for (int b = 0; b < blocks; ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, kN, {});
            out.insert (out.end(), L.begin(), L.end());
        }
        return out;
    }
    void free() { bank.freeRetired ([this] (const Sample* s) { return eng.uses (s); }); }   // comme la boucle du moteur
    bool sounding() const { return std::any_of (eng.voices.begin(), eng.voices.end(), [] (const auto& v) { return v.active; }); }
    // Une note tenue sans fin de note s'arrete toute seule a 30 s
    void quiet() { for (int k = 0; k < 14000 && sounding(); ++k) render (1); }
};
void pause (int ms) { std::this_thread::sleep_for (std::chrono::milliseconds (ms)); }
double mb (double bytes) { return bytes / 1048576.0; }
std::string text (const char* f, double a, double b = 0) { char t[200]; std::snprintf (t, sizeof t, f, a, b); return t; }
bool same (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::abs (a[i] - b[i]) > 1e-6f) return false;
    return true;
}
bool heard (const std::vector<float>& a) { return std::any_of (a.begin(), a.end(), [] (float v) { return std::abs (v) > 0.01f; }); }

} // namespace

int main()
{
    std::printf ("sample_memory_test\n");
    {
        std::printf ("\n-- 0. Polyphonie a 16 (28/12) : cinq sons longs, 80 notes\n");
        Bench b;
        const auto on = [&] (int pad) { return std::count_if (b.eng.voices.begin(), b.eng.voices.end(), [pad] (const auto& v) { return v.active && v.pad == pad && v.fadeStep <= 0; }); };
        for (int pad = 1; pad <= 5; ++pad)
            b.bank.set (0, pad, ramp (2));
        for (int k = 0; k < 20; ++k)
        {
            for (int pad = 1; pad <= 5; ++pad)
                b.hit (pad, 0, 40 + k, 16);
            b.render (2);
        }
        check (on (1) == 16 && on (2) == 16 && on (3) == 16 && on (4) == 16 && on (5) == 16, "16 notes par son, aucune volee par un autre");
        b.hit (1, 0, 70, 1);
        b.render (2);
        check (on (1) == 1 && on (2) == 16, "Polyphony 1 : la nouvelle note arrete les autres de ce son, pas celles des autres sons");
    }
    const double one = (double) (48000 * 2 + 1) * 2 * sizeof (float);     // 2 s en stereo
    {
        std::printf ("\n-- 1. Un sample : une seule fois en memoire\n");
        Bench b;
        b.bank.set (0, 1, ramp (2));
        check (b.bank.bytesInUse() == one, text ("2 s en stereo : %.2f Mo (avant : %.2f)", mb (b.bank.bytesInUse()), mb (2 * one)));
        b.hit (1);
        check (heard (b.render (20)), "il joue");
        b.bank.setReverse (0, 1, false);
        check (b.bank.bytesInUse() == one && b.bank.bytesWaiting() == 0, "Reverse eteint, redit par l'appli : rien de plus");
    }
    {
        std::printf ("\n-- 2. Reverse : la copie existe, et joue a l'envers\n");
        Bench b, ref;
        b.bank.set (0, 1, ramp (2));
        b.bank.setReverse (0, 1, true);
        check (b.bank.bytesInUse() == 2 * one, "Reverse allume : la copie est faite");
        auto turned = ramp (2);
        turned->data.reverse (0, turned->data.getNumSamples());
        ref.bank.set (0, 1, std::move (turned));
        b.hit (1);
        ref.hit (1);
        const auto got = b.render (900);
        check (heard (got) && same (got, ref.render (900)), "meme son qu'un fichier retourne, du debut a la fin");
        const Sample* copy = b.bank.play (0, 1);
        b.bank.setReverse (0, 1, true);
        check (b.bank.play (0, 1) == copy, "Reverse redit : pas de deuxieme copie");
        b.bank.setReverse (0, 1, false);
        check (b.bank.play (0, 1) == b.bank.get (0, 1), "eteint : a l'endroit");
        b.quiet();
        pause (80);
        b.free();
        check (b.bank.bytesInUse() == one && b.bank.bytesWaiting() == 0, "eteint : la copie est rendue");
        b.bank.setReverse (0, 1, true);
        b.bank.set (0, 1, ramp (1));
        check (b.bank.play (0, 1) != b.bank.get (0, 1) && b.bank.bytesInUse() < 1.01 * one, "autre sample sur un son en Reverse : a l'envers aussi");
        b.bank.setReverse (0, 2, true);                  // Reverse d'abord, sample ensuite (ouverture d'un projet)
        check (b.bank.play (0, 2) == nullptr, "Reverse sans sample : rien, pas de plantage");
        b.bank.set (0, 2, ramp (1));
        check (b.bank.play (0, 2) != nullptr && b.bank.play (0, 2) != b.bank.get (0, 2), "le sample arrive apres : a l'envers");
    }
    {
        std::printf ("\n-- 3. Sample remplace pendant qu'il joue : jamais libere sous une voix\n");
        Bench b, ref;
        b.bank.set (0, 1, ramp (2));
        ref.bank.set (0, 1, ramp (2));
        b.hit (1);
        ref.hit (1);
        auto got = b.render (100);
        auto want = ref.render (100);
        b.bank.set (0, 1, ramp (2, 0.9f, 0.1f));
        pause (90);
        b.free();
        check (b.bank.bytesWaiting() == one, "le delai est passe, une note le joue encore : il reste");
        const auto more = b.render (800), wantMore = ref.render (800);
        got.insert (got.end(), more.begin(), more.end());
        want.insert (want.end(), wantMore.begin(), wantMore.end());
        check (heard (more) && same (got, want), "la note va au bout, son inchange");
        b.quiet();
        b.free();
        check (b.bank.bytesWaiting() == 0 && b.bank.bytesInUse() == one, "note finie : il est rendu");
        b.bank.set (0, 1, nullptr);
        b.free();
        check (b.bank.bytesInUse() == 0 && b.bank.bytesWaiting() == one, "pad vide : il attend le delai");
        pause (80);
        b.free();
        check (b.bank.bytesWaiting() == 0, "puis il est rendu");
    }
    {
        std::printf ("\n-- 4. Changer 50 fois de kit (16 pads) : la memoire ne monte plus\n");
        Bench b;
        double most = 0;
        for (int kit = 0; kit < 50; ++kit)
        {
            for (int pad = 1; pad <= 16; ++pad)
                b.bank.set (0, pad, ramp (0.5));
            b.hit (1 + kit % 16);
            b.render (4);
            pause (15);
            b.free();
            most = std::max (most, b.bank.bytesInUse() + b.bank.bytesWaiting());
        }
        b.quiet();
        pause (80);
        b.free();
        const double kit = b.bank.bytesInUse();
        check (b.bank.bytesWaiting() == 0, text ("a la fin : un seul kit, %.1f Mo (avant : %.0f)", mb (kit), mb (kit) * 100));
        check (most < kit * 12, text ("au plus fort : %.0f Mo", mb (most)));
    }
    {
        std::printf ("\n-- 5. Le son tourne dans son fil pendant que tout change (samples, Reverse)\n");
        Bench b;
        for (int pad = 1; pad <= 16; ++pad)
            b.bank.set (0, pad, ramp (0.3));
        std::atomic<bool> run { true };
        std::atomic<int> bad { 0 }, blocks { 0 };
        std::thread audio ([&]
        {
            juce::Random dice (5);
            std::vector<float> l (kN), r (kN);
            float* outs[2] = { l.data(), r.data() };
            while (run)
            {
                b.hit (1 + dice.nextInt (16), dice.nextInt (2));
                b.eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, kN, {});
                for (float v : l)
                    if (! std::isfinite (v) || std::abs (v) > 1.01f) ++bad;
                ++blocks;
                std::this_thread::sleep_for (std::chrono::microseconds (300));
            }
        });
        juce::Random dice (9);
        for (int k = 0; k < 3000; ++k)
        {
            const int pad = 1 + dice.nextInt (16);
            if (dice.nextInt (3) == 0)
                b.bank.setReverse (0, pad, dice.nextBool());
            else
                b.bank.set (0, pad, dice.nextInt (6) == 0 ? nullptr : ramp (0.05 + 0.2 * dice.nextDouble()));
            b.free();
            pause (1);
        }
        run = false;
        audio.join();
        check (bad == 0 && blocks > 1000, text ("%.0f blocs calcules, aucune valeur folle", blocks.load()));
        b.quiet();
        pause (80);
        b.free();
        check (b.bank.bytesWaiting() == 0, "a la fin : plus rien en attente");
    }
    std::printf ("\n-- S2b : l'onde detaillee d'un bloc (une crête par milliseconde)\n");
    {
        Sample smp;
        smp.rate = 44100;
        const int n = 44100 * 10;                    // 10 s : silence, un clic a 2,345 s (a droite), un son a 0,5 de 8 a 9 s
        smp.data.setSize (2, n);
        smp.data.clear();
        smp.data.setSample (1, (int) (2.3455 * 44100), -1.0f);
        for (int i = 8 * 44100; i < 9 * 44100; ++i)
            smp.data.setSample (0, i, i % 2 ? 0.5f : -0.5f);
        check (waveTotal (smp) == 10000, "10 s : 10000 crêtes");
        juce::MemoryBlock all;
        for (int first = 0; first < 10000; first += kWaveChunk)
            all.append (waveBytes (smp, first, kWaveChunk).getData(), waveBytes (smp, first, kWaveChunk).getSize());
        const auto at = [&all] (int i) { return (int) (unsigned char) all[(size_t) i]; };
        check (all.getSize() == 10000, "deux morceaux : 7500 + 2500");
        check (at (2344) == 0 && at (2345) == 255 && at (2346) == 0, "le clic est a la bonne milliseconde");
        check (at (7999) == 0 && at (8000) == 128 && at (8999) == 128 && at (9000) == 0, "le son : de 8 a 9 s, a moitie");
        check (waveBytes (smp, 20000, kWaveChunk).getSize() == 0 && waveBytes (smp, -5, 10).getSize() == 10, "hors du fichier : rien de faux");
        Sample empty;
        empty.rate = 48000;
        check (waveTotal (empty) == 0 && waveBytes (empty, 0, kWaveChunk).getSize() == 0, "fichier vide");
        check (kWaveChunk + 1200 < 9216, "un message tient dans un envoi UDP du Mac (9216 octets)");
    }
    std::printf ("\nsample_memory_test : %d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
