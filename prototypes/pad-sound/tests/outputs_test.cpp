// E3 (24/12) : sorties separees, sans carte son : metronome, groupe, son, piste ; paire absente ; export complet. outputs_tests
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

static int bad = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    bad += ok ? 0 : 1;
}

// Faux plugin : son x 2 (effet), ou 0,25 partout (instrument)
struct Fake : juce::AudioPluginInstance
{
    explicit Fake (bool fx) : juce::AudioPluginInstance (fx ? BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())
                                                            : BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())), effect (fx) {}
    const bool effect;
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer&) override
    {
        for (int c = 0; c < std::min (2, a.getNumChannels()); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                a.setSample (c, i, effect ? a.getSample (c, i) * 2.0f : 0.25f);
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; }
    const juce::String getName() const override { return "Fake"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return ! effect; }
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
static void install (PluginRack& rack, int slot, bool fx)
{
    auto s = std::make_unique<PluginSlot>();
    s->plugin = std::make_unique<Fake> (fx);
    s->buffer.setSize (2, 4096);
    s->midi.ensureSize (2048);
    s->rate = 48000;
    rack.attach (*s, slot);
    rack.swap (slot, std::move (s));
}

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    std::vector<std::vector<float>> data;
    Bench() { eng.prepareBuses (48000, 256); }
    // Joue ces sons (groupe, pad ; groupe -1 = metronome) et rend la crete de chaque sortie
    std::vector<float> play (std::vector<std::pair<int, int>> notes, int outs, int blocks = 20)
    {
        data.assign ((size_t) outs, std::vector<float> (256));
        std::vector<float*> ptr;
        for (auto& d : data) ptr.push_back (d.data());
        std::vector<float> peak ((size_t) outs, 0.0f);
        for (auto [tag, pad] : notes)
        {
            PadEvent e { pad, 110, 60, 0 };
            e.tag = tag;
            e.synth = tag < 0 ? 6 : 0;
            e.gateMs = 40;
            q.push (e);
        }
        juce::AudioIODeviceCallbackContext ctx {};
        for (int b = 0; b < blocks; ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, ptr.data(), outs, 256, ctx);
            for (size_t c = 0; c < peak.size(); ++c)
                for (float v : data[c]) peak[c] = std::max (peak[c], std::abs (v));
        }
        play2 (ptr, outs, ctx);                          // la fin du son s'eteint avant l'essai suivant
        return peak;
    }
    void play2 (std::vector<float*>& ptr, int outs, juce::AudioIODeviceCallbackContext& ctx)
    {
        PadEvent e; e.pad = kPanic; q.push (e);
        for (int b = 0; b < 200; ++b) eng.audioDeviceIOCallbackWithContext (nullptr, 0, ptr.data(), outs, 256, ctx);
    }
};
static juce::String text (const std::vector<float>& p) { juce::StringArray s; for (float v : p) s.add (juce::String (v, 3)); return s.joinIntoString (" "); }
static bool only (const std::vector<float>& p, int pair)
{
    for (int c = 0; c < (int) p.size(); ++c)
        if ((p[(size_t) c] > 0.01f) != (c / 2 == pair)) return false;
    return true;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::puts ("outputs_tests");
    Bench b;
    auto p = b.play ({ { 0, 1 }, { -1, 1 } }, 4);
    check (only (p, 0), "au depart : tout sur 1-2, 3-4 muettes (" + text (p) + ")");
    const float before = b.play ({ { 0, 1 } }, 4)[0];

    std::puts ("-- metronome");
    b.eng.setOut (3, 0, 1);
    check (only (b.play ({ { -1, 1 } }, 4), 1), "le metronome seul sur 3-4");
    check (only (b.play ({ { 0, 1 } }, 4), 0), "les sons restent sur 1-2");
    check (only (b.play ({ { -1, 1 } }, 2), 0), "carte a 2 sorties : il revient sur 1-2");
    b.eng.setOut (3, 0, 0);

    std::puts ("-- un groupe, un son");
    b.eng.setOut (1, 2, 1);
    check (only (b.play ({ { 2, 1 } }, 4), 1) && only (b.play ({ { 0, 1 } }, 4), 0), "groupe C sur 3-4, groupe A sur 1-2");
    b.eng.setOut (0, 2 * 16 + 4, 0);
    check (only (b.play ({ { 2, 5 } }, 4), 0) && only (b.play ({ { 2, 6 } }, 4), 1), "son C-05 remis sur 1-2, les autres sons de C sur 3-4");
    b.eng.setOut (1, 2, 0);
    b.eng.setOut (0, 2 * 16 + 4, 2);
    check (only (b.play ({ { 2, 5 } }, 6), 2) && only (b.play ({ { 2, 6 } }, 6), 0), "un seul son du groupe sur 5-6");
    check (only (b.play ({ { 2, 5 } }, 4), 0), "5-6 absentes : avec son groupe, sur 1-2");
    b.eng.setOut (1, 2, 1);
    check (only (b.play ({ { 2, 5 } }, 4), 1), "et son groupe est sur 3-4 : avec lui");
    b.eng.setOut (0, 2 * 16 + 4, -1);
    check (only (b.play ({ { 2, 5 } }, 6), 1), "remis comme son groupe");
    p = b.play ({ { 0, 1 }, { 2, 1 } }, 4);
    check (p[0] > 0.01f && p[2] > 0.01f && std::abs (p[0] - p[2]) < 0.1f, "les deux ensemble : chacun sa sortie, meme niveau (" + text (p) + ")");
    check (b.eng.meters[2].exchange (0) > 0.01f, "le vumetre du groupe marche toujours");

    std::puts ("-- piste du Multi, son avec effets");
    ClipBank clips;
    b.eng.setClips (clips);
    b.eng.setOut (2, 3, 1);
    check (only (b.play ({ { 0, 1 } }, 4), 0), "une piste reglee sur 3-4 ne change pas les sons");
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto wav = juce::File::createTempFile (".wav");
        {
            juce::AudioBuffer<float> flat (2, 48000);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 48000; ++i) flat.setSample (c, i, 0.25f);
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> w (format.createWriterFor (new juce::FileOutputStream (wav), 48000, 2, 16, {}, 0));
            w->writeFromAudioSampleBuffer (flat, 0, 48000);
        }
        check (clips.load (formats, 0, wav.getFullPathName()).isEmpty(), "bloc audio charge");
        b.eng.setSpot (3, 0, 0, 0.0);
        b.eng.playClips (0);
        check (only (b.play ({}, 4), 1), "la piste 4 du Multi sur 3-4");
        b.eng.setOut (2, 3, 0);
        b.eng.playClips (0);
        check (only (b.play ({}, 4), 0), "remise sur 1-2");
        b.eng.stopClips();
        b.eng.clearSpots (3);
        wav.deleteFile();
    }
    {   // instrument plugin en B-01 ; effets x 2 : sur ce son, sur le groupe B, sur le master
        install (b.rack, 16, false);
        const auto level = [&] (int outs) { b.play ({}, outs, 4); return b.play ({}, outs, 4); };
        const auto near = [] (float a, float want) { return std::abs (a - std::tanh (want)) < 0.01f; };
        p = level (4);
        check (only (p, 0) && near (p[0], 0.25f), "plugin en B-01 : sur 1-2 (" + text (p) + ")");
        install (b.rack, PluginRack::fxSlot (PluginRack::kMasterChain, 0), true);
        install (b.rack, PluginRack::fxSlot (1, 0), true);
        p = level (4);
        check (near (p[0], 1.0f), "effets du groupe et du master : x 4");
        b.eng.setOut (1, 1, 1);
        p = level (4);
        check (only (p, 1) && near (p[2], 0.5f), "groupe B sur 3-4 : ses effets, pas ceux du master");
        b.eng.setOut (0, 16, 2);
        p = level (6);
        check (only (p, 2) && near (p[4], 0.25f), "le son B-01 sur 5-6 : ni ceux du groupe, ni ceux du master");
        b.eng.ensureSoundBus (16);
        install (b.rack, PluginRack::fxSlot (PluginRack::soundChain (16), 0), true);
        p = level (6);
        check (only (p, 2) && near (p[4], 0.5f), "avec un effet a lui : il le garde");
        b.eng.setOut (0, 16, 0);
        p = level (6);
        check (only (p, 0) && near (p[0], 1.0f), "remis sur 1-2 : son effet et ceux du master");
        b.eng.setOut (0, 16, -1);
        b.eng.setOut (1, 1, 0);
        for (int slot : { 16, PluginRack::fxSlot (PluginRack::kMasterChain, 0), PluginRack::fxSlot (1, 0), PluginRack::fxSlot (PluginRack::soundChain (16), 0) })
            b.rack.clear (slot);
    }
    std::puts ("-- les deux : Main et 3-4 (le casque du batteur)");
    {
        const auto both = [] (const std::vector<float>& x) { return x[0] > 0.01f && std::abs (x[0] - x[2]) < 0.001f && std::abs (x[1] - x[3]) < 0.001f; };
        b.eng.setOut (0, 0, 101);
        p = b.play ({ { 0, 1 } }, 4);
        check (both (p) && std::abs (p[0] - before) < 0.05f, "un son : sur le Main comme avant, et sur 3-4 (" + text (p) + ")");
        check (only (b.play ({ { 0, 2 } }, 4), 0) && only (b.play ({ { 0, 1 } }, 2), 0), "les autres : Main seulement ; carte a 2 sorties : Main");
        b.eng.setOut (0, 0, -1);
        b.eng.setOut (1, 0, 101);
        check (both (b.play ({ { 0, 2 } }, 4)), "un groupe");
        b.eng.setOut (1, 0, 0);
        b.eng.setOut (3, 0, 101);
        check (both (b.play ({ { -1, 1 } }, 4)), "le metronome");
        b.eng.setOut (3, 0, 0);
        install (b.rack, 16, false);
        install (b.rack, PluginRack::fxSlot (PluginRack::soundChain (16), 0), true);
        install (b.rack, PluginRack::fxSlot (PluginRack::kMasterChain, 0), true);
        b.eng.setOut (0, 16, 101);
        b.play ({}, 4, 4);
        p = b.play ({}, 4, 4);
        check (std::abs (p[0] - std::tanh (1.0f)) < 0.01f && std::abs (p[2] - std::tanh (0.5f)) < 0.01f, "plugin avec son effet : Main avec l'effet du master, 3-4 sans (" + text (p) + ")");
        b.eng.setOut (0, 16, -1);
        for (int slot : { 16, PluginRack::fxSlot (PluginRack::kMasterChain, 0), PluginRack::fxSlot (PluginRack::soundChain (16), 0) })
            b.rack.clear (slot);
        b.eng.playOn[2] = b.eng.playOn[3] = true;
        b.eng.setOut (1, 0, 101);
        check (both (b.play ({ { 0, 1 } }, 4)), "casque de la Maschine+ : pas deux fois");
        b.eng.setOut (1, 0, 0);
        b.eng.playOn[2] = b.eng.playOn[3] = false;
    }
    std::puts ("-- casque de la Maschine+ : il recoit deja le mix");
    b.eng.playOn[2] = b.eng.playOn[3] = true;
    p = b.play ({ { 0, 1 } }, 4);
    check (p[0] > 0.01f && std::abs (p[0] - p[2]) < 0.001f, "le mix partout");
    b.eng.setOut (3, 0, 1);
    p = b.play ({ { -1, 1 } }, 4);
    check (only (p, 1), "le metronome dans le casque seulement");
    p = b.play ({ { 0, 1 }, { -1, 1 } }, 4);
    check (p[0] > 0.01f && p[2] > p[0] + 0.01f, "avec le mix");
    b.eng.setOut (3, 0, 0);
    b.eng.playOn[2] = b.eng.playOn[3] = false;

    std::puts ("-- volume, sortie coupee, export");
    b.eng.setOut (1, 0, 1);
    b.eng.setSoundVolume (0, 0.5f);
    b.play ({}, 4, 2);
    p = b.play ({ { 0, 1 } }, 4);
    check (only (p, 1) && p[2] < before * 0.75f, "le volume du son compte aussi sur 3-4");
    b.eng.setSoundVolume (0, 1.0f);
    Engine::ExportSet ex;
    b.eng.exportSet.store (&ex);
    b.eng.setOut (3, 0, 1);
    p = b.play ({ { 0, 1 } }, 4);
    check (only (p, 0), "export : tout revient dans le mix (choix 2a)");
    check (only (b.play ({ { -1, 1 } }, 4), 1), "sauf le metronome, qui garde sa sortie");
    b.eng.exportSet.store (nullptr);
    b.eng.setOut (9, 0, 1); b.eng.setOut (0, 999, 1); b.eng.setOut (1, -1, 1); b.eng.setOut (1, 0, 99);
    check (only (b.play ({ { 0, 1 } }, 4), 0), "valeurs impossibles : sans effet, ou Main");
    std::printf ("outputs_tests : %d echec(s)\n", bad);
    return bad == 0 ? 0 : 1;
}
