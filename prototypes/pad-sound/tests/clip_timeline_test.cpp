// T2 (25/12) : timeline du Multi Audio, sans carte son : quel passage du fichier on entend apres un changement de tempo, un saut,
// une boucle ; fondu de 5 ms ; places qui attendent le depart (hold). Le fichier d'essai est une rampe : sa valeur (faible : le limiteur ne la change pas) dit l'endroit lu.
// clip_timeline_tests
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
#define private public
#define main engine_main
#include "../main.cpp"
#undef main
#undef private

static int bad = 0, count = 0;
static void check (bool ok, const juce::String& what)
{
    ++count;
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    bad += ok ? 0 : 1;
}

constexpr double kLong = 40.0;                       // duree du fichier (s)
constexpr int kRate = 48000, kBlock = 256;

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    ClipBank clips;
    std::vector<float> l, r, all;
    float unit = 1;
    Bench()
    {
        eng.prepareBuses (kRate, kBlock);
        eng.setClips (clips);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto wav = juce::File::createTempFile (".wav");
        {
            const int n = (int) (kLong * kRate);
            juce::AudioBuffer<float> ramp (1, n);
            for (int i = 0; i < n; ++i)
                ramp.setSample (0, i, 0.002f + 0.01f * (float) i / (float) n);
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> w (format.createWriterFor (new juce::FileOutputStream (wav), kRate, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (ramp, 0, n);
        }
        check (clips.load (formats, 0, wav.getFullPathName()).isEmpty(), "fichier d'essai charge");
        wav.deleteFile();
        // gain du chemin complet (pan au centre, master)
        eng.setSpot (0, 0, 0, 0.0);
        eng.playClips (0);
        run (0.5);
        unit = all.back() / (0.002f + 0.01f * (float) (0.5 / kLong));
        eng.stopClips();
        run (0.05);
        eng.clearSpots (0);
    }
    void run (double seconds)
    {
        all.clear();
        l.assign (kBlock, 0); r.assign (kBlock, 0);
        float* out[2] { l.data(), r.data() };
        juce::AudioIODeviceCallbackContext ctx {};
        for (int b = 0; b < (int) std::lround (seconds * kRate / kBlock); ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, out, 2, kBlock, ctx);
            all.insert (all.end(), l.begin(), l.end());
        }
    }
    double heard() const { return ((double) all.back() / unit - 0.002) / 0.01 * kLong; }   // endroit du fichier (s), a la fin du dernier bloc
    float step() const                                // plus grand ecart entre deux echantillons (un clic)
    {
        float most = 0;
        for (size_t i = 1; i < all.size(); ++i)
            most = std::max (most, std::abs (all[i] - all[i - 1]) / unit / 0.02f);
        return most;
    }
    float quietest() const { float m = 1e9f; for (float v : all) m = std::min (m, v / unit / 0.02f); return m; }
};

static bool near (double a, double b, double by = 0.004) { return std::abs (a - b) <= by; }

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    Bench b;
    const double blockS = (double) kBlock / kRate;

    std::printf ("\n-- 1. Tempo du bloc = tempo du projet : comme avant\n");
    b.eng.setSpot (0, 0, 0, 2.0);
    b.eng.playClips (0);
    b.run (1.9);
    check (b.quietest() == 0.0f && std::abs (b.all.back()) < 1e-6f, "avant le bloc : rien");
    b.run (3.0);
    check (near (b.heard(), 2.9), juce::String ("au milieu du bloc : ") + juce::String (b.heard(), 3) + " s du fichier");
    b.eng.playClips (12.0);
    b.run (1.0);
    check (near (b.heard(), 11.0), "saut : 11 s du fichier");

    std::printf ("\n-- 2. 120 -> 121 a 16 s : l'audio continue, sans saut\n");
    const double row120 = 60.0 / 120 / 4, row121 = 60.0 / 121 / 4;
    b.eng.stopClips();
    b.run (0.05);
    b.eng.setSpot (0, 0, 0, 0.0);
    b.eng.playClips (0);
    b.run (16.0);
    const double before = b.heard();
    b.eng.holdClips();                                // le tempo change : les places attendent la mesure
    b.eng.setSpot (0, 0, 0, 0.0, 0, 0, 0, 0, 121.0 / 120);
    b.run (0.5);
    check (near (b.heard(), before + 0.5) && b.step() < 0.001f, "en attendant la mesure : rien ne bouge");
    b.eng.playClips (132 * row121, 0.003);            // ligne 132 = 16,5 s a 120
    b.run (0.5);
    check (near (b.heard(), 17.0, 0.006) && b.step() < 0.001f, juce::String ("a la mesure : ") + juce::String (b.heard(), 3) + " s (avant la T2 : " + juce::String (132 * row121 + 0.5, 3) + ")");
    b.run (8.0);
    const double late = b.heard();
    // retour a 120 : la bonne ligne = 132 + 8,5 s a 121
    const double rows = 132 + 8.5 / row121;
    b.eng.holdClips();
    b.eng.setSpot (0, 0, 0, 0.0);
    b.eng.playClips (rows * row120, 0.003);
    b.run (1.0);
    check (near (late, 25.0, 0.006) && near (b.heard(), rows * row120 + 1.0, 0.006), juce::String ("retour a 120 : recale de ") + juce::String ((rows * row120 - late) * 1000, 0) + " ms");
    check (b.quietest() > 0.1f, "sans trou");

    std::printf ("\n-- 3. Petit ecart : pas de saut pour rien\n");
    const double here = b.heard();
    b.eng.playClips (here + 0.015, 0.020);
    b.run (0.2);
    check (near (b.heard(), here + (double) b.all.size() / kRate, 0.001), "15 ms avec 20 acceptees : l'audio continue");
    b.eng.playClips (here + 0.2 + 0.030, 0.020);
    b.run (0.2);
    check (near (b.heard(), here + 0.43, 0.004), "30 ms : recale");

    std::printf ("\n-- 4. Un autre tempo : le passage de la mesure ; un bloc suivant part a sa place\n");
    b.eng.stopClips();
    b.run (0.05);
    const double row130 = 60.0 / 130 / 4;
    b.eng.setSpot (0, 0, 0, 0.0, 0, 10.0, 0, 0, 130.0 / 120);   // 10 s gardees
    b.eng.setSpot (0, 1, 0, 128 * row130, 5.0, 0, 0, 0, 130.0 / 120);   // mesure 9
    b.eng.playClips (64 * row130);                    // mesure 5 : 8 s dans une prise faite a 120
    b.run (1.0);
    check (near (b.heard(), 9.0), juce::String ("mesure 5 a 130 : ") + juce::String (b.heard(), 3) + " s du fichier (la mesure 5 enregistree a 120 : 8 s)");
    b.run (1.2);
    check (std::abs (b.all.back()) < 1e-6f, "la prise finit a sa vraie fin");
    b.eng.playClips (128 * row130);
    b.run (0.02);
    check (near (b.heard(), 5.02), "bloc de la mesure 9 : depuis son debut");
    b.eng.playClips (127 * row130);
    b.run (16 * 0 + row130 + 0.5);
    check (near (b.heard(), 5.5, blockS + 0.002), "et quand la lecture y arrive : aussi");

    std::printf ("\n-- 5. Boucle du Multi : fondu, attaque gardee\n");
    b.eng.stopClips();
    b.eng.clearSpots (0);
    b.run (0.05);
    b.eng.setSpot (0, 0, 0, 0.0);
    b.eng.setClipLoop (2.0, 4.0);
    b.eng.playClips (3.0);
    b.run (1.5);
    check (near (b.heard(), 2.5) && b.quietest() > 0.1f, "retour au milieu d'une prise");
    b.eng.setClipLoop (0.0, 4.0);
    b.eng.playClips (3.5);
    b.run (0.49);
    b.run (0.03);
    // le bloc part de 0 : son anti-clic de 2 ms seulement, plus l'ancien passage qui s'eteint
    check (near (b.heard(), 0.01, 0.012), "retour au debut d'un bloc : il part de son debut");
    b.eng.setClipLoop (-1, -1);

    std::printf ("\n-- 6. Ordres pris ensemble\n");
    b.eng.playClips (1.0);
    b.eng.playClips (6.0);
    b.run (0.5);
    check (near (b.heard(), 6.5), "deux departs de suite : le dernier");
    b.eng.setSpot (0, 0, 0, 0.0, 1.0);
    b.run (0.1);
    check (near (b.heard(), 7.6), "place changee pendant la lecture, sans hold : tout de suite");
    b.eng.holdClips();
    b.eng.setSpot (0, 0, 0, 0.0, 3.0);
    b.eng.stopClips();
    b.run (0.05);
    b.eng.playClips (0);
    b.run (0.5);
    check (near (b.heard(), 3.5), "STOP pendant l'attente : les nouvelles places servent au Play suivant");
    b.eng.stopClips();
    b.run (0.05);
    b.eng.holdClips();
    b.eng.setSpot (0, 0, 0, 0.0, 4.0);
    b.eng.playClips (0);
    b.run (0.1);
    check (near (b.heard(), 4.1), "hold a l'arret : sans effet");

    std::printf ("\n-- 7. Un son tenu (100 Hz) : ni clic, ni trou a un saut\n");
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto wav = juce::File::createTempFile (".wav");
        {
            const int n = 10 * kRate;
            juce::AudioBuffer<float> sine (1, n);
            for (int i = 0; i < n; ++i)
                sine.setSample (0, i, 0.02f * (float) std::sin (juce::MathConstants<double>::twoPi * 100.0 * i / kRate));
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> w (format.createWriterFor (new juce::FileOutputStream (wav), kRate, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (sine, 0, n);
        }
        check (b.clips.load (formats, 1, wav.getFullPathName()).isEmpty(), "son charge");
        wav.deleteFile();
        b.eng.clearSpots (0);
        b.eng.setSpot (1, 0, 1, 0.0);
        b.eng.playClips (0);
        b.run (1.0);
        const float normal = b.step();
        float worst = 0, loop = 0;
        for (int k = 1; k < 20; ++k)                  // des sauts qui tombent n'importe ou dans l'onde
        {
            b.eng.playClips (1.0 + 0.1037 * k);
            b.run (0.0507);
            worst = std::max (worst, b.step());
        }
        b.eng.setClipLoop (2.0, 2.1037);
        b.eng.playClips (2.05);
        b.run (1.0);
        loop = b.step();
        b.eng.setClipLoop (-1, -1);
        check (worst < normal * 2 && loop < normal * 2, juce::String ("plus grand ecart entre 2 echantillons : tenu ") + juce::String (normal, 4)
               + ", sauts " + juce::String (worst, 4) + ", boucle " + juce::String (loop, 4) + " (un clic : 0,1 a 1)");
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int t = 0; t < 16; ++t) for (int k = 0; k < 32; ++k) b.eng.setSpot (t, k, 1, k * 0.3);
        b.eng.playClips (0);
        b.run (blockS);
        const double jump = juce::Time::getMillisecondCounterHiRes() - t0;
        check (jump < 2.0, juce::String ("512 blocs deplaces d'un coup : ") + juce::String (jump, 2) + " ms");
        for (int t = 0; t < 16; ++t) b.eng.clearSpots (t);
        b.eng.stopClips();
        b.run (0.05);
    }
    {   // le message OSC
        Requests requests;
        MidiBridge midi ([] (const juce::OSCMessage&) {});
        OscInput osc (b.q, requests, midi, b.eng);
        juce::OSCMessage spot ("/fuzzy/proto/clip/spot");
        spot.addInt32 (2); spot.addInt32 (4); spot.addInt32 (0);
        for (int i = 0; i < 10; ++i) spot.addFloat32 (0.0f);
        spot.addFloat32 (1.25f);
        b.eng.playClips (0);
        osc.oscMessageReceived (juce::OSCMessage ("/fuzzy/proto/clip/hold"));
        osc.oscMessageReceived (spot);
        juce::OSCMessage play ("/fuzzy/proto/clip/play");
        play.addFloat32 (2.0f); play.addFloat32 (0.0f); play.addFloat32 (0.02f);
        check (b.eng.timeline.held && b.eng.timeline.asked[2][4].rate == 1.25, "messages hold et spot (rate)");
        osc.oscMessageReceived (play);
        check (! b.eng.timeline.held && std::abs (b.eng.timeline.jumpWithin - 0.02) < 1e-6, "message play (ecart accepte)");
    }
    std::printf ("\n-- 8. MA2 : une boucle exactement de la longueur d'un son\n");
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        constexpr int kSamples = 480 * 73;            // un son tenu dont la fin se raccorde au debut ; pas un multiple du bloc de calcul
        const auto value = [] (long long i) { return 0.02f * (float) std::cos (juce::MathConstants<double>::twoPi * (double) (i % 480) / 480 + 0.3); };
        const auto wav = juce::File::createTempFile (".wav");
        {
            juce::AudioBuffer<float> sine (1, kSamples);
            for (int i = 0; i < kSamples; ++i)
                sine.setSample (0, i, value (i));
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> w (format.createWriterFor (new juce::FileOutputStream (wav), kRate, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (sine, 0, kSamples);
        }
        check (b.clips.load (formats, 2, wav.getFullPathName()).isEmpty(), "son charge");
        for (int t = 0; t < 16; ++t) b.eng.clearSpots (t);
        b.eng.setClipLoop (-1, -1);
        b.eng.stopClips();
        b.run (0.1);
        const double start = 2.0, length = (double) kSamples / kRate;
        const auto worstFrom = [&] (size_t from)      // ecart avec le son repete sans fin
        {
            float most = 0;
            for (size_t i = from; i < b.all.size(); ++i)
                most = std::max (most, std::abs (b.all[i] / b.unit - value ((long long) i)));
            return most;
        };
        const auto sixTurns = [&] (const juce::String& how)
        {
            b.eng.setSpot (3, 0, 2, start);
            b.eng.setClipLoop (start, start + (float) length);   // la duree annoncee a l'appli est arrondie
            b.eng.playClips (start);
            b.run (length * 6.3);
            const float most = worstFrom (kRate / 100);
            check (most < 1e-4f, how + "six tours : chaque echantillon est le bon (plus grand ecart : " + juce::String (most, 6) + ")");
        };
        sixTurns ("");

        b.eng.setSpot (3, 0, 2, start, 0.1, 0.25);    // un bloc rogne : 0,25 s, qui ne se raccorde pas : pas de trou non plus
        b.eng.setClipLoop (start, start + 0.25);
        b.eng.playClips (start);
        b.run (1.2);
        int silent = 0, now = 0;
        for (size_t i = 500; i < b.all.size(); ++i)
        {
            now = std::abs (b.all[i] / b.unit) < 1e-5f ? now + 1 : 0;
            silent = std::max (silent, now);
        }
        check (silent < 3, "bloc rogne : pas de blanc au raccord (" + juce::String (silent) + " echantillon(s))");
        float drift = 0;
        for (size_t i = 24000; i < 24000 + 2000; ++i) // 2 tours de 12000 echantillons : le bloc repart de 0,1 s du fichier
            drift = std::max (drift, std::abs (b.all[i] / b.unit - value (4800 + (long long) (i - 24000))));
        check (drift < 1e-4f, "et le tour dure exactement 0,25 s (" + juce::String (drift, 6) + ")");

        b.eng.setSpot (3, 0, 2, start, 0, 0, 0.1, 0.1);   // ses fondus a lui restent
        b.eng.setClipLoop (start, start + length);
        b.eng.playClips (start);
        b.run (length * 2.5);
        check (std::abs (b.all[(size_t) kSamples + 20] / b.unit) < 0.05f * 0.02f, "les fondus du bloc restent au raccord");

#ifndef OLD_ENGINE
        std::printf ("\n-- 9. MA2 : export d'un tour exact\n");
        b.eng.setSpot (3, 0, 2, start);
        for (const bool normalize : { false, true })
        {
            b.eng.stopClips();
            b.run (0.1);
            juce::TimeSliceThread thread ("disk");
            thread.startThread();
            const auto file = juce::File::createTempFile (".wav");
            juce::String error;
            auto* set = openExport (b.eng, thread, 32, { file.getFullPathName() }, error, normalize, true).release();
            b.eng.exportSet.store (set);
            b.run (0.3);                              // l'appli met un moment a lancer la lecture
            b.eng.playClips (start + length - 0.5);
            for (int k = 0; k < 40; ++k)              // (les fichiers s'ecrivent dans une autre tache)
            {
                b.run ((length + 1.2) / 40);
                juce::Thread::sleep (2);
            }
            b.eng.exportSet.store (nullptr);
            b.run (0.05);
            for (auto& w : set->writers) w.reset();
            check (set->frames.load() == kSamples && set->dropped.load() == 0, "duree : " + juce::String (set->frames.load()) + " echantillons sur " + juce::String (kSamples));
            std::unique_ptr<juce::AudioFormatReader> r (juce::WavAudioFormat().createReaderFor (set->files[0].createInputStream().release(), true));
            check (r != nullptr && r->lengthInSamples == kSamples, "le fichier aussi");
            if (r != nullptr)
            {
                juce::AudioBuffer<float> a (2, kSamples);
                r->read (&a, 0, kSamples, 0, true, true);
                float most = 0;
                for (int i = 0; i < kSamples; ++i)
                    most = std::max (most, std::abs (a.getSample (0, i) / b.unit - value (i)));
                check (most < 1e-4f, juce::String (normalize ? "(a normaliser) " : "") + "du premier au dernier echantillon, sans fondu ni decalage (" + juce::String (most, 6) + ")");
            }
            set->files[0].deleteFile();
            delete set;
        }
#endif
        wav.deleteFile();
    }
    std::printf ("\nclip_timeline_tests : %d controles, %d echec(s)\n", count, bad);
    return bad == 0 ? 0 : 1;
}
