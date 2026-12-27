// D1 (26/12) : longs fichiers lus depuis le disque, sans carte son : le meme son qu'en memoire (a l'image pres), depart, saut, boucle,
// fichier plus rapide que la carte, disque en retard (fondu), disque debranche, memoire, crêtes, MP3 / FLAC gardes en memoire.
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


static int bad = 0, count = 0;
static void check (bool ok, const juce::String& what)
{
    ++count;
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    bad += ok ? 0 : 1;
}

constexpr int kN = 128;
static juce::File folder() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fuzzy-disk-test"); }

// Un son qui dit ou il en est : gauche = sinus lent + bruit repetable, droite = autre chose
static juce::File makeFile (const juce::String& name, double seconds, double rate, juce::AudioFormat& format, int bits, int channels = 2)
{
    const juce::File f = folder().getChildFile (name);
    f.deleteFile();
    f.getParentDirectory().createDirectory();
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream().release());
    auto w = format.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits));
    juce::AudioBuffer<float> b (channels, 65536);
    juce::Random r (7);
    const long long total = (long long) (seconds * rate);
    for (long long at = 0; at < total; at += b.getNumSamples())
    {
        const int n = (int) std::min<long long> (b.getNumSamples(), total - at);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c)
                b.setSample (c, i, 0.3f * std::sin ((float) (at + i) * (c == 0 ? 0.011f : 0.017f)) + 0.1f * (r.nextFloat() - 0.5f));
        w->writeFromAudioSampleBuffer (b, 0, n);
    }
    return f;
}

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    ClipBank clips;
    juce::AudioFormatManager formats;
    std::vector<float> L, R;                              // tout ce qui est sorti
    Bench() { formats.registerBasicFormats(); eng.prepareBuses (48000, kN); eng.setClips (clips); }
    ~Bench() { clips.disk.stop(); }
    void run (int blocks, int pauseUs = 0)
    {
        std::vector<float> l (kN), r (kN);
        float* out[2] { l.data(), r.data() };
        juce::AudioIODeviceCallbackContext ctx {};
        for (int k = 0; k < blocks; ++k)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, out, 2, kN, ctx);
            L.insert (L.end(), l.begin(), l.end());
            R.insert (R.end(), r.begin(), r.end());
            if (pauseUs > 0)
                std::this_thread::sleep_for (std::chrono::microseconds (pauseUs));
        }
    }
    void clear() { L.clear(); R.clear(); }
    int late() { return clips.disk.totals().lateMs; }
};
static float apart (const std::vector<float>& a, const std::vector<float>& b)
{
    float d = a.size() == b.size() ? 0.0f : 9.0f;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, std::abs (a[i] - b[i]));
    return d;
}
static float loud (const std::vector<float>& a, size_t from, size_t to) { float v = 0; for (size_t i = from; i < std::min (to, a.size()); ++i) v = std::max (v, std::abs (a[i])); return v; }
static float jump (const std::vector<float>& a) { float v = 0; for (size_t i = 1; i < a.size(); ++i) v = std::max (v, std::abs (a[i] - a[i - 1])); return v; }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::puts ("disk_stream_tests");
    juce::WavAudioFormat wav;
    juce::AiffAudioFormat aiff;
    juce::FlacAudioFormat flac;
    const auto longFile = makeFile ("long.wav", 120, 44100, wav, 24);
    const auto fast = makeFile ("fast.aif", 40, 96000, aiff, 16);
    const auto mono = makeFile ("mono.wav", 60, 48000, wav, 16, 1);
    const auto shortFile = makeFile ("short.wav", 5, 48000, wav, 16);
    const auto packed = makeFile ("packed.flac", 60, 44100, flac, 16);
    const auto wait = [] (int ms) { juce::Thread::sleep (ms); };

    std::puts ("-- ce qui est lu depuis le disque");
    Bench mem, disk;
    disk.clips.setDisk (true, 8);
    int slot = 0;
    for (const auto& f : { longFile, fast, mono, shortFile, packed })
    {
        const auto a = mem.clips.load (mem.formats, slot, f.getFullPathName()), b = disk.clips.load (disk.formats, slot, f.getFullPathName());
        check (a.isEmpty() && b.isEmpty(), f.getFileName() + " charge");
        ++slot;
    }
    const auto from = [&] (int k) { return disk.clips.get (k)->disk != nullptr; };
    check (from (0) && from (1) && from (2) && ! from (3) && ! from (4) && ! mem.clips.get (0)->disk, "WAV et AIFF longs : disque ; court et FLAC : memoire ; reglage eteint : tout en memoire");
    check (disk.clips.compressedInMemory() == juce::StringArray ({ "packed.flac" }), "le FLAC est signale : " + disk.clips.compressedInMemory().joinIntoString (", "));
    bool same = true;
    for (int k = 0; k < 5; ++k)
    {
        const Sample &a = *mem.clips.get (k), &b = *disk.clips.get (k);
        same &= mem.clips.seconds (k) == disk.clips.seconds (k) && samplePeaks (a, 256) == samplePeaks (b, 256) && waveTotal (a) == waveTotal (b);
        for (int at = 0; at < waveTotal (a); at += kWaveChunk) same &= waveBytes (a, at, kWaveChunk) == waveBytes (b, at, kWaveChunk);
    }
    check (same, "meme duree, meme forme d'onde (les deux dessins)");

    std::puts ("-- le meme son qu'en memoire");
    for (Bench* b : { &mem, &disk })
    {
        b->eng.setTrack (0, false, false, 0.5f);
        b->eng.setTrack (1, false, false, 0.5f, 0.3f);
        b->eng.setTrack (2, false, false, 0.5f);
        b->eng.setSpot (0, 0, 0, 0.0);
        b->eng.setSpot (1, 0, 1, 1.5, 3.0, 6.0, 0.5, 0.5);
        b->eng.setSpot (2, 0, 2, 2.0, 0.0, 0.0);
    }
    wait (300);
    for (Bench* b : { &mem, &disk }) { b->eng.playClips (0); b->run (4000, b == &disk ? 100 : 0); }   // 10,7 s
    check (disk.late() == 0, "aucun retard (" + juce::String (disk.late()) + ")");
    check (loud (mem.L, 0, mem.L.size()) > 0.2f && apart (mem.L, disk.L) == 0 && apart (mem.R, disk.R) == 0, "10 s, trois pistes (44,1, 96 et 48 kHz, fondus, pan) : identique a l'image pres (" + juce::String (apart (mem.L, disk.L), 8) + ")");

    std::puts ("-- depart au curseur, boucle");
    for (Bench* b : { &mem, &disk }) { b->eng.stopClips(); b->run (20); b->clear(); b->eng.setCues ({ 71.25 }); }
    wait (300);
    for (Bench* b : { &mem, &disk }) { b->eng.playClips (71.25); b->run (800, b == &disk ? 100 : 0); }
    check (disk.late() == 0 && apart (mem.L, disk.L) == 0, "Play au milieu (71 s) : tout de suite, identique");
    for (Bench* b : { &mem, &disk }) { b->eng.stopClips(); b->run (20); b->clear(); b->eng.setCues ({ 30.0 }); b->eng.setClipLoop (30.0, 32.0); }
    wait (300);
    for (Bench* b : { &mem, &disk }) { b->eng.playClips (30.0); b->run (3000, b == &disk ? 100 : 0); b->eng.setClipLoop (-1, -1); }
    check (disk.late() == 0 && apart (mem.L, disk.L) == 0, "boucle de 2 s, 4 tours : identique, sans trou (retards : " + juce::String (disk.late()) + ")");

    std::puts ("-- saut a un endroit pas prepare, pendant la lecture");
    disk.clear();
    disk.eng.playClips (95.0);
    disk.run (1500, 500);
    const int missed = disk.late();
    const float end = loud (disk.L, disk.L.size() - 20000, disk.L.size());
    check (missed < 160 && end > 0.1f, "le son revient vite : " + juce::String (missed) + " ms de silence, puis " + juce::String (end, 2));
    check (jump (disk.L) < 0.25f, "en fondu, sans clic (plus grand saut " + juce::String (jump (disk.L), 3) + ")");

    std::puts ("-- memoire");
    const auto t = disk.clips.disk.totals();
    double held = 0, whole = 0;
    for (int k = 0; k < 3; ++k) { held += disk.clips.get (k)->disk->bytesHeld(); whole += disk.clips.get (k)->disk->bytesWhole(); }
    check (t.files == 3 && held < 0.2 * whole && held / 3 < 6.5e6, "trois fichiers : " + juce::String (held / 1e6, 1) + " Mo au lieu de " + juce::String (whole / 1e6, 0));

    std::puts ("-- disque debranche, puis revenu");
    disk.eng.setCues ({ 10.0 });
    disk.eng.playClips (10.0);
    disk.run (400, 300);
    const auto away = folder().getChildFile ("away.wav");
    longFile.moveFileTo (away);
    disk.clear();
    disk.run (2600, 150);
    check (disk.clips.disk.totals().lost == juce::StringArray ({ "long.wav" }), "le fichier manquant est nomme");
    disk.eng.setTrack (1, true, false, 0);
    disk.eng.setTrack (2, true, false, 0);
    disk.clear();
    disk.run (200);
    check (loud (disk.L, 0, disk.L.size()) == 0 && jump (disk.L) < 0.25f, "sa piste se tait, le moteur continue");
    away.moveFileTo (longFile);
    disk.run (2500, 300);
    check (loud (disk.L, disk.L.size() - 5000, disk.L.size()) > 0.1f && disk.clips.disk.totals().lost.isEmpty(), "le disque revient : le son aussi");
    disk.eng.stopClips();
    disk.run (20);

    std::puts ("-- reglage change");
    auto again = disk.clips.setDisk (false, 8);
    check (again.size() == 3, "eteint : les trois fichiers sont relus en memoire");
    for (const auto& [k, path] : again) disk.clips.load (disk.formats, k, path);
    check (! disk.clips.get (0)->disk && disk.clips.disk.totals().files == 0 && disk.clips.setDisk (false, 8).empty(), "plus rien sur le disque");
    check (disk.clips.setDisk (true, 8).size() == 4, "rallume : les longs sont relus (le FLAC est regarde aussi)");
    disk.clips.free (4);

    std::puts ("-- tenue : remplacer des fichiers pendant la lecture");
    for (int k = 0; k < 3; ++k) disk.clips.load (disk.formats, 0, longFile.getFullPathName());
    disk.eng.setTrack (0, false, false, 0.5f);
    disk.eng.playClips (5.0);
    for (int k = 0; k < 30; ++k)
    {
        disk.run (30, 50);
        disk.clips.load (disk.formats, 0, k % 2 == 0 ? mono.getFullPathName() : longFile.getFullPathName());
        disk.eng.playClips (k * 3.7);
        disk.clips.freeRetired();
    }
    check (true, "30 remplacements et sauts : pas de plantage");
    folder().deleteRecursively();
    std::printf ("\ndisk_stream_tests : %d controles, %d echec(s)\n", count, bad);
    return bad == 0 ? 0 : 1;
}
