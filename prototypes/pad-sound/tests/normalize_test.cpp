// NOR1 (27/12) : normaliser un export, sans carte son : un vrai export du moteur (mix trop fort, mix faible), gains, formats,
// fichiers de travail effaces, annulation, disque refuse ; et sans normaliser : le meme mix qu'avant. normalize_tests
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

// Faux instrument : un son constant
struct Fake : juce::AudioPluginInstance
{
    Fake() : juce::AudioPluginInstance (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    std::atomic<float> level { 0.25f };
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer&) override
    {
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                a.setSample (c, i, level.load());
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; }
    const juce::String getName() const override { return "Fake"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};
static Fake* install (PluginRack& rack, int slot)
{
    auto s = std::make_unique<PluginSlot>();
    auto fake = std::make_unique<Fake> ();
    Fake* raw = fake.get();
    s->plugin = std::move (fake);
    s->buffer.setSize (2, 4096);
    s->midi.ensureSize (2048);
    s->rate = 48000;
    rack.attach (*s, slot);
    rack.swap (slot, std::move (s));
    return raw;
}

static float db (float v) { return 20.0f * std::log10 (std::max (1e-9f, v)); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::puts ("normalize_tests");
    const juce::File folder = juce::File::createTempFile ("nor");
    folder.createDirectory();
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    eng.sampleRate = 48000;
    eng.prepareBuses (48000, 256);
    juce::TimeSliceThread disk ("disk");
    disk.startThread();
    Fake* synth = install (rack, 0);                  // groupe A, son 1
    const auto play = [&] (int blocks)
    {
        std::vector<std::vector<float>> data (2, std::vector<float> (256));
        std::vector<float*> ptr { data[0].data(), data[1].data() };
        juce::AudioIODeviceCallbackContext ctx {};
        for (int b = 0; b < blocks; ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, ptr.data(), 2, 256, ctx);
            juce::Thread::sleep (1);
        }
    };
    struct Heard { bool ok = false; float peak = 0; int bits = 0; juce::int64 length = 0; };
    const auto hear = [] (const juce::File& f)
    {
        Heard h;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        if (r == nullptr) return h;
        juce::AudioBuffer<float> a (2, (int) r->lengthInSamples);
        r->read (&a, 0, a.getNumSamples(), 0, true, true);
        h.ok = true;
        h.peak = a.getMagnitude (0, a.getNumSamples());
        h.bits = (int) r->bitsPerSample;
        h.length = r->lengthInSamples;
        return h;
    };
    // Comme la boucle principale du moteur : ouvrir, jouer, fermer, normaliser
    std::vector<normalize::Item> items;
    float raw = 0;
    const auto record = [&] (float level, bool on, int bits)
    {
        synth->level = level;
        play (40);
        std::vector<juce::String> paths ((size_t) Engine::kStems);
        paths[0] = folder.getChildFile ("Mix.wav").getFullPathName();
        paths[1] = folder.getChildFile ("Group A.wav").getFullPathName();
        juce::String error;
        auto ex = openExport (eng, disk, bits, paths, error, on);
        auto* set = ex.release();
        eng.exportSet.store (set);
        play (100);
        eng.exportSet.store (nullptr);
        play (4);
        for (auto& w : set->writers) w.reset();
        raw = set->rawPeak.load();
        items.clear();
        for (int k = 0; k < 2 && on; ++k)
            items.push_back ({ set->files[(size_t) k], juce::File (set->files[(size_t) k].getFullPathName().dropLastCharacters (5)), set->peak[(size_t) k].load(), k == 0 });
        delete set;
        return error;
    };
    ExportNormalizer n;
    const auto finish = [&] (int bits)
    {
        n.start (items, bits);
        for (int k = 0; k < 400 && n.status().state == ExportNormalizer::working; ++k) juce::Thread::sleep (10);
        const auto s = n.status();
        n.finish();
        return s;
    };
    const juce::File mix = folder.getChildFile ("Mix.wav"), group = folder.getChildFile ("Group A.wav");
    const auto parts = [&] { return folder.findChildFiles (juce::File::findFiles, false, "*.part").size(); };

    std::puts ("-- sans normaliser : comme avant");
    record (0.5f, false, 24);
    Heard h = hear (mix);
    check (h.ok && h.bits == 24 && std::abs (h.peak - std::tanh (0.5f)) < 0.001f && h.length == 100 * 256, "le mix arrondi par la sortie : " + juce::String (h.peak, 3));
    check (std::abs (raw - 0.5f) < 0.001f && parts() == 0, "la crete dite est celle d'avant l'arrondi : " + juce::String (raw, 3));
    record (1.2f, false, 24);
    check (raw > 1.0f && hear (mix).peak < 0.84f, "mix trop fort de 1,6 dB : la crete le dit (" + juce::String (db (raw), 1) + " dB), meme si le fichier reste a " + juce::String (db (hear (mix).peak), 1));

    std::puts ("-- mix faible : monte a -1 dB");
    mix.deleteFile(); group.deleteFile();
    check (record (0.1f, true, 24).isEmpty() && parts() == 2 && ! mix.exists(), "pendant l'export : des fichiers de travail seulement");
    auto s = finish (24);
    h = hear (mix);
    check (s.state == ExportNormalizer::done && std::abs (db (h.peak) + 1.0f) < 0.02f && h.bits == 24 && h.length == 100 * 256, "le mix : " + juce::String (db (h.peak), 2) + " dB, gain " + juce::String (db (s.gains.mix), 1));
    check (std::abs (db (hear (group).peak) + 1.0f) < 0.02f && std::abs (s.gains.mix - s.gains.others) < 1e-6f, "le groupe a pris le meme gain");
    check (parts() == 0 && folder.getNumberOfChildFiles (juce::File::findFiles) == 2, "aucun fichier de travail ne reste");

    std::puts ("-- mix trop fort : baisse, sans saturation");
    for (const int bits : { 16, 24, 32 })
    {
        record (3.0f, true, bits);
        const float work = hear (items[0].from).peak;
        s = finish (bits);
        h = hear (mix);
        check (std::abs (work - 3.0f) < 0.001f && std::abs (db (h.peak) + 1.0f) < 0.02f && h.bits == bits, juce::String (bits) + " bits : pris a +9,5 dB sans rien couper, ecrit a " + juce::String (db (h.peak), 2) + " dB");
    }

    std::puts ("-- les gains");
    auto g = normalize::gains ({ { {}, {}, 0.5f, true }, { {}, {}, 0.4f, false }, { {}, {}, 0.1f, false } });
    check (std::abs (g.mix - 1.7825f) < 0.001f && g.others == g.mix, "le meme pour tous");
    g = normalize::gains ({ { {}, {}, 0.5f, true }, { {}, {}, 1.0f, false } });
    check (std::abs (g.mix - 1.7825f) < 0.001f && std::abs (g.others - 1.0f) < 0.001f, "un groupe plus fort que le mix (limiteur sur le master) : il n'est pas coupe, le mix reste a -1 dB");
    g = normalize::gains ({ { {}, {}, 0.0f, true } });
    check (g.mix == 1.0f, "mix muet : rien");

    std::puts ("-- annuler, erreurs");
    record (0.1f, true, 24);
    n.start (items, 24);
    n.stop();
    check (folder.getNumberOfChildFiles (juce::File::findFiles) == 0 && n.status().state == ExportNormalizer::idle, "annule en route : aucun fichier ne reste");
    record (0.1f, true, 24);
    n.start (items, 24);
    for (int k = 0; k < 400 && n.status().state == ExportNormalizer::working; ++k) juce::Thread::sleep (10);
    n.stop();
    check (folder.getNumberOfChildFiles (juce::File::findFiles) == 0, "annule juste apres la fin : pareil");
    record (0.1f, true, 24);
    items[1].to = juce::File ("/proc/nor/Group A.wav");
    s = finish (24);
    check (s.state == ExportNormalizer::failed && s.error.isNotEmpty() && folder.getNumberOfChildFiles (juce::File::findFiles) == 0, "un fichier impossible a ecrire : dit, et rien ne reste : " + s.error);

    folder.deleteRecursively();
    disk.stopThread (2000);
    std::printf ("\nnormalize_tests : %d controles, %d echec(s)\n", count, bad);
    return bad == 0 ? 0 : 1;
}
