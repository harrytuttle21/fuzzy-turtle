// BUS1 (26/12) : 4 bus d'effets, sans carte son : envois des groupes, effets, volume, pan, Mute, Solo, sortie, queue. bus_fx_tests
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


// Faux plugin : instrument (0,25 partout), son x 2, ou echo seul (50 ms, retour 0,5 : comme une reverb a 100 %)
struct Fake : juce::AudioPluginInstance
{
    enum Kind { Synth, Twice, Echo };
    explicit Fake (Kind k) : juce::AudioPluginInstance (k != Synth ? BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())
                                                                   : BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())), kind (k) {}
    const Kind kind;
    float level = 0.25f;
    int calls = 0;
    std::vector<float> line = std::vector<float> (2400);
    size_t pos = 0;
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer&) override
    {
        ++calls;
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            float out = level;
            if (kind == Twice) out = a.getSample (0, i) * 2.0f;
            if (kind == Echo)
            {
                out = line[pos];
                line[pos] = a.getSample (0, i) + 0.5f * out;
                pos = (pos + 1) % line.size();
            }
            for (int c = 0; c < std::min (2, a.getNumChannels()); ++c)
                a.setSample (c, i, out);
        }
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; }
    const juce::String getName() const override { return "Fake"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return kind == Synth; }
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
static Fake* install (PluginRack& rack, int slot, Fake::Kind kind)
{
    auto s = std::make_unique<PluginSlot>();
    auto fake = std::make_unique<Fake> (kind);
    Fake* raw = fake.get();
    s->plugin = std::move (fake);
    s->buffer.setSize (2, 4096);
    s->midi.ensureSize (2048);
    s->rate = 48000;
    rack.attach (*s, slot);
    rack.swap (slot, std::move (s));
    return raw;
}

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    std::vector<std::vector<float>> data;
    int outs = 4;
    Bench() { eng.prepareBuses (48000, 256); }
    // n blocs ; rend le dernier echantillon de chaque sortie (le son est constant), et garde le plus grand saut
    float jump = 0, last = 0;
    std::vector<float> run (int n = 4)
    {
        data.assign ((size_t) outs, std::vector<float> (256));
        std::vector<float*> ptr;
        for (auto& d : data) ptr.push_back (d.data());
        juce::AudioIODeviceCallbackContext ctx {};
        jump = 0;
        for (int b = 0; b < n; ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, ptr.data(), outs, 256, ctx);
            for (float v : data[0]) { jump = std::max (jump, std::abs (v - last)); last = v; }
        }
        std::vector<float> out;
        for (auto& d : data) out.push_back (d.back());
        return out;
    }
};
static juce::String text (const std::vector<float>& p) { juce::StringArray s; for (float v : p) s.add (juce::String (v, 3)); return s.joinIntoString (" "); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::puts ("bus_fx_tests");
    int count = 0;
    const auto is = [&] (float a, float want) { ++count; return std::abs (a - std::tanh (want)) < 0.002f; };
    Bench b;
    auto& e = b.eng;
    auto* synthA = install (b.rack, 0, Fake::Synth);     // A-01 : 0,25 ; B-01 : 0,25
    auto* synthB = install (b.rack, 16, Fake::Synth);
    synthB->level = 0.1f;

    std::puts ("-- envois");
    auto p = b.run();
    check (is (p[0], 0.35f) && p[2] == 0, "sans envoi : A + B, comme avant (" + text (p) + ")");
    auto* twice = install (b.rack, PluginRack::fxSlot (PluginRack::busChain (0), 0), Fake::Twice);
    p = b.run();
    check (is (p[0], 0.35f), "un effet sur le Bus 1, rien d'envoye : le son ne change pas");
    e.setSend (1, 0, 0, 0.5f);
    p = b.run();
    check (is (p[0], 0.35f + 0.25f * 0.5f * 2), "A envoie la moitie, effet x 2 : le son normal, plus 0,25 (" + text (p) + ")");
    check (e.busMeters[0].exchange (0) > 0.24f && e.busMeters[1].load() == 0, "vumetre du Bus 1, pas du Bus 2");
    e.setSend (1, 1, 0, 1.0f);
    p = b.run();
    check (is (p[0], 0.35f + 0.25f + 0.2f), "A et B dans le meme bus : un seul effet pour les deux");
    e.setSend (1, 1, 0, 0);
    e.setSend (1, 0, 2, 1.0f);
    p = b.run();
    check (is (p[0], 0.35f + 0.25f + 0.25f), "A vers deux bus ; le Bus 3 n'a pas d'effet : une copie du son");
    e.setSend (1, 0, 2, 0);
    e.setSend (1, 0, 9, 1.0f); e.setSend (1, 99, 0, 1.0f); e.setSend (5, 0, 0, 1.0f); e.setSend (1, 0, 1, std::nanf ("")); e.setBus (7, true, true, 0, 0);
    p = b.run();
    check (is (p[0], 0.6f), "messages hors limites : ignores");

    std::puts ("-- effets du groupe, du master, volume");
    install (b.rack, PluginRack::fxSlot (0, 0), Fake::Twice);
    p = b.run();
    check (is (p[0], 0.5f + 0.1f + 0.5f), "l'envoi part apres les effets du groupe");
    b.rack.clear (PluginRack::fxSlot (0, 0));
    e.setSoundVolume (0, 0.5f);
    p = b.run();
    check (is (p[0], 0.125f + 0.1f + 0.125f), "volume baisse de moitie : l'envoi baisse aussi (choix 3a)");
    e.setSoundVolume (0, 1.0f);
    install (b.rack, PluginRack::fxSlot (PluginRack::kMasterChain, 0), Fake::Twice);
    p = b.run();
    check (is (p[0], 1.2f), "le bus passe dans les effets du master");
    b.rack.clear (PluginRack::fxSlot (PluginRack::kMasterChain, 0));

    std::puts ("-- volume, pan, Mute, Solo du bus");
    e.setBus (0, false, false, 0.5f, 0.5f);
    p = b.run();
    check (is (p[0], 0.35f + 0.125f), "volume du bus a la moitie");
    e.setBus (0, false, false, 1.0f, 0.0f);
    p = b.run();
    check (is (p[0], 0.6f) && is (p[1], 0.35f), "pan a gauche : l'effet seulement a gauche (" + text (p) + ")");
    e.setBus (0, true, false, 1.0f, 0.5f);
    p = b.run();
    check (is (p[0], 0.35f) && is (p[1], 0.35f), "Mute : le son normal reste");
    e.setBus (0, false, true, 1.0f, 0.5f);
    p = b.run();
    check (is (p[0], 0.25f), "Solo : on n'entend que le bus");
    e.setSend (1, 1, 1, 1.0f);
    p = b.run();
    check (is (p[0], 0.25f), "les autres bus se taisent aussi");
    e.setBus (1, false, true, 1.0f, 0.5f);
    p = b.run();
    check (is (p[0], 0.35f), "deux bus en solo : les deux");
    e.setBus (0, false, false, 1.0f, 0.5f);
    e.setBus (1, false, false, 1.0f, 0.5f);
    e.setSend (1, 1, 1, 0);
    p = b.run();
    check (is (p[0], 0.6f), "Solo eteint : tout revient");

    std::puts ("-- pas de clic quand on tourne");
    b.run (4);
    const auto smooth = [&] (const char* what) { b.run (3); check (b.jump < 0.01f, juce::String (what) + " : saut " + juce::String (b.jump, 4)); };
    e.setSend (1, 0, 0, 1.2f);          smooth ("envoi 0,5 -> 1,2");
    e.setBus (0, true, false, 1, 0.5f); smooth ("Mute du bus");
    e.setBus (0, false, true, 1, 0.5f); smooth ("Solo du bus");
    e.setBus (0, false, false, 1, 0.5f); smooth ("Solo eteint");
    e.setSend (1, 0, 0, 0);             smooth ("envoi remis a 0");
    e.setSend (1, 0, 0, 0.5f);          smooth ("envoi rallume");

    std::puts ("-- sorties");
    e.setOut (4, 0, 1);
    p = b.run();
    check (is (p[0], 0.35f) && is (p[2], 0.25f), "Bus 1 sur 3-4 seulement (" + text (p) + ")");
    e.setOut (4, 0, Engine::kBoth + 1);
    p = b.run();
    check (is (p[0], 0.6f) && is (p[2], 0.25f), "sur le Main et 3-4");
    e.setOut (4, 0, 3);
    p = b.run();
    check (is (p[0], 0.6f) && p[2] == 0, "sortie absente de la carte : sur le Main");
    e.setOut (4, 0, 0);
    e.setOut (1, 0, 1);
    p = b.run();
    check (is (p[2], 0.25f) && is (p[0], 0.1f + 0.25f), "groupe A sur 3-4 : son bus reste sur le Main");
    e.setOut (1, 0, 0);

    std::puts ("-- la queue finit quand le groupe se tait (choix 4a)");
    b.rack.clear (PluginRack::fxSlot (PluginRack::busChain (0), 0));
    auto* echo = install (b.rack, PluginRack::fxSlot (PluginRack::busChain (0), 0), Fake::Echo);
    synthB->level = 0;
    b.run (100);
    b.bank.setMuted (0, 1, true);
    p = b.run (2);
    check (p[0] > 0.05f, "groupe A coupe : l'echo sonne encore (" + text (p) + ")");
    p = b.run (400);
    check (std::abs (p[0]) < 0.001f, "puis le silence");
    b.bank.setMuted (0, 1, false);
    juce::ignoreUnused (twice, synthA);

    std::puts ("-- cout");
    const int before = echo->calls;
    b.run (10);
    check (echo->calls == before + 10, "un effet de bus est calcule une fois par bloc, meme avec plusieurs envois");
    b.rack.clear (PluginRack::fxSlot (PluginRack::busChain (0), 0));
    e.setSend (1, 0, 0, 0);
    synthB->level = 0.1f;
    p = b.run (10);
    check (is (p[0], 0.35f), "bus vide, sans envoi : le son d'avant");
    b.run (300);
    e.setSend (1, 0, 0, 1.0f);
    std::vector<std::vector<float>> big (4, std::vector<float> (5000));
    std::vector<float*> ptr;
    for (auto& d : big) ptr.push_back (d.data());
    juce::AudioIODeviceCallbackContext ctx {};
    e.audioDeviceIOCallbackWithContext (nullptr, 0, ptr.data(), 4, 5000, ctx);
    check (std::isfinite (big[0][4999]), "bloc plus grand que prevu : pas de plantage");

    std::puts ("-- BUS2 : envois d'un son");
    e.setBus (0, false, false, 1.0f, 0.5f);
    e.setBus (1, false, false, 1.0f, 0.5f);
    for (int k = 0; k < 4; ++k) { e.setSend (1, 0, k, 0); e.setSend (1, 1, k, 0); }
    p = b.run (400);
    check (is (p[0], 0.35f), "sans envoi : 0,25 + 0,1");
    e.setSend (0, 0, 0, 1.0f);
    p = b.run ();
    check (is (p[0], 0.6f), "A-01 a 1 dans un bus vide : son son une 2e fois (" + text (p) + ")");
    p = b.run ();
    check (is (p[0], 0.6f) && b.jump == 0, "le son normal ne change pas");
    e.setSend (0, 1, 0, 1.0f);
    e.setSend (0, 999, 0, 1.0f);
    e.setSend (0, 0, 9, 1.0f);
    e.setSend (7, 0, 0, 1.0f);
    p = b.run ();
    check (is (p[0], 0.6f), "un pad vide, ou un numero faux : rien");
    e.setSend (0, 1, 0, 0);
    e.setSend (1, 0, 0, 0.5f);
    p = b.run ();
    check (is (p[0], 0.6f + 0.125f), "l'envoi du groupe s'ajoute (" + text (p) + ")");
    e.setSend (1, 0, 0, 0);
    install (b.rack, PluginRack::fxSlot (0, 0), Fake::Twice);   // un effet sur le groupe A : x 2
    p = b.run (400);
    check (is (p[0], 0.5f + 0.1f + 0.25f), "pris avant les effets du groupe (" + text (p) + ")");
    install (b.rack, PluginRack::fxSlot (PluginRack::soundChain (0), 0), Fake::Twice);
    e.ensureSoundBus (0);
    p = b.run (400);
    check (is (p[0], 1.0f + 0.1f + 0.5f), "et apres ceux du son (" + text (p) + ")");
    b.rack.clear (PluginRack::fxSlot (0, 0));
    b.rack.clear (PluginRack::fxSlot (PluginRack::soundChain (0), 0));
    p = b.run (400);
    b.bank.setMuted (0, 1, true);
    p = b.run (400);
    check (is (p[0], 0.1f), "son coupe : plus d'envoi (" + text (p) + ")");
    b.bank.setMuted (0, 1, false);
    b.run (400);
    e.setSend (0, 0, 0, 0);
    p = b.run ();
    check (is (p[0], 0.35f), "plus d'envoi : comme avant");

    std::puts ("-- BUS2 : une piste audio, et les fichiers des bus");
    e.setSend (2, 3, 1, 1.0f);
    p = b.run ();
    check (is (p[0], 0.35f), "piste sans bloc : rien");
    e.setSend (2, 3, 1, 0);
    e.setSend (0, 0, 0, 1.0f);
    b.run (4);
    {
        juce::TimeSliceThread thread ("export");
        thread.startThread();
        const juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fuzzy-bus2");
        std::vector<juce::String> paths ((size_t) Engine::kStems);
        paths[0] = dir.getChildFile ("mix.wav").getFullPathName();
        for (int k = 0; k < 4; ++k)
            paths[(size_t) (Engine::kBusStem + k)] = dir.getChildFile ("bus" + juce::String (k + 1) + ".wav").getFullPathName();
        juce::String error;
        auto ex = openExport (e, thread, 32, paths, error);
        check (ex != nullptr && ex->buses && ! ex->multi && ! ex->groups, "export : les bus seuls " + error);
        e.exportSet.store (ex.get());
        b.run (100);
        e.exportSet.store (nullptr);
        check (std::abs (ex->peak[(size_t) Engine::kBusStem].load() - 0.25f) < 0.001f && ex->peak[(size_t) Engine::kBusStem + 1].load() == 0, "le bus 1 a son fichier (" + juce::String (ex->peak[(size_t) Engine::kBusStem].load(), 3) + "), le bus 2 est muet");
        for (auto& w : ex->writers) w.reset();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (ex->files[(size_t) Engine::kBusStem].createInputStream().release(), true));
        std::unique_ptr<juce::AudioFormatReader> mix (wav.createReaderFor (ex->files[0].createInputStream().release(), true));
        check (r != nullptr && mix != nullptr && r->lengthInSamples == 25600 && mix->lengthInSamples == r->lengthInSamples, "meme longueur que le mix");
        dir.deleteRecursively();
    }
    e.setSend (0, 0, 0, 0);
    b.run (4);

    std::puts ("-- Mute general");
    e.setSend (1, 0, 0, 0);
    e.setOut (1, 1, 1);
    p = b.run (400);
    check (is (p[0], 0.25f) && is (p[2], 0.1f), "avant : A sur le Main, B sur 3-4 (" + text (p) + ")");
    for (auto& m : e.meters) m = 0.0f;
    e.setAllMute (true);
    p = b.run (4);
    check (p[0] == 0 && p[1] == 0 && p[2] == 0 && p[3] == 0, "toutes les sorties se taisent (choix 1a)");
    check (b.jump < 0.002f, "en fondu, sans clic (plus grand saut " + juce::String (b.jump, 5) + ")");
    for (auto& m : e.meters) m = 0.0f;
    b.run (2);
    check (e.meters[16].load() == 0 && e.meters[0].load() > 0.2f, "vumetres : le master a zero, le groupe avance toujours");
    e.setAllMute (false);
    p = b.run (4);
    check (is (p[0], 0.25f) && is (p[2], 0.1f) && b.jump < 0.002f, "rallume : tout revient, sans clic");
    {
        MidiBridge midi ([] (const juce::OSCMessage&) {});
        const auto on = juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), off = juce::MidiMessage::noteOff (1, 60);
        check (midi.passes (on), "MIDI externe : les notes partent");
        midi.setSilent (true);
        check (! midi.passes (on) && midi.passes (off) && midi.passes (juce::MidiMessage::midiClock()), "coupe : plus de note, mais les fins de note et l'horloge");
        midi.setSilent (false);
        check (midi.passes (on), "rallume : elles repartent");
    }

    std::puts ("-- Fuzzy Maximizer en dernier sur le master : l'arrondi de sortie s'efface (FX3, choix 1a)");
    {
        e.setOut (1, 1, 0);
        synthA->level = 0.6f;
        b.run (20);
        p = b.run (4);
        check (p[0] == std::tanh (0.7f) || p[0] == std::tanh (0.6f + 0.1f), "sans lui : l'arrondi, exactement comme avant (" + text (p) + ")");
        const auto put = [&] (int chain, int k)
        {
            const auto f = juce::File::createTempFile (".fzplugin");
            juce::XmlElement root ("FUZZYPLUGIN");
            root.addChildElement (fuzzyfx::Effect::describe (*fzfx::find (fzfx::maxi::kId)).createXml().release());
            root.writeTo (f);
            juce::String name;
            const auto error = b.rack.load (PluginRack::fxSlot (chain, k), f, 48000, 256, name);
            f.deleteFile();
            return error;
        };
        check (put (0, 0).isEmpty(), "pose sur le groupe A");
        b.run (20);
        p = b.run (4);
        check (is (p[0], 0.7f), "sur un groupe : l'arrondi reste (" + text (p) + ")");
        b.rack.clear (PluginRack::fxSlot (0, 0));
        const int slot = PluginRack::fxSlot (PluginRack::kMasterChain, 0);
        b.run (20);
        check (put (PluginRack::kMasterChain, 0).isEmpty(), "pose sur le master");
        p = b.run (20);
        check (std::abs (p[0] - 0.7f) < 1e-4f && b.jump < 0.003f, "le son passe tel quel, sans clic (" + text (p) + ", saut " + juce::String (b.jump, 5) + ")");
        synthA->level = 2.0f;
        b.run (100);
        p = b.run (4);
        check (std::abs (p[0] - 0.8913f) < 2e-3f, "trop fort : il s'arrete a -1 dB (" + text (p) + ")");
        synthA->level = 0.6f;
        b.run (600);
        b.rack.setBypass (slot, true);
        p = b.run (20);
        check (is (p[0], 0.7f) && b.jump < 0.003f, "bypass : l'arrondi revient, sans clic (saut " + juce::String (b.jump, 5) + ")");
        b.rack.setBypass (slot, false);
        p = b.run (20);
        check (std::abs (p[0] - 0.7f) < 1e-4f && b.jump < 0.003f, "rallume : pareil (saut " + juce::String (b.jump, 5) + ")");
        auto* after = install (b.rack, slot + 1, Fake::Twice);
        juce::ignoreUnused (after);
        b.run (20);
        p = b.run (4);
        check (is (p[0], 1.4f), "un autre effet apres lui : l'arrondi protege encore (" + text (p) + ")");
        b.rack.setBypass (slot + 1, true);
        b.run (200);
        p = b.run (4);
        check (std::abs (p[0] - 0.7f) < 1e-3f, "cet effet en bypass : le Maximizer est de nouveau le dernier (" + text (p) + ")");
        b.rack.clear (slot + 1);
        b.rack.clear (slot);
        b.run (20);
        p = b.run (4);
        check (is (p[0], 0.7f), "retire : comme avant");
    }

    std::puts ("-- Side-chain de Fuzzy Compressor (SC1) : un autre son fait baisser celui-ci");
    {
        namespace c = fzfx::comp;
        synthA->level = 0.5f;                        // A-01 : le « kick » ; B-01 : la « basse »
        synthB->level = 0.1f;
        b.run (100);
        const auto put = [&] (int chain, int k, int key)
        {
            const auto f = juce::File::createTempFile (".fzplugin");
            juce::XmlElement root ("FUZZYPLUGIN");
            root.addChildElement (fuzzyfx::Effect::describe (*fzfx::find ("fuzzy.compressor")).createXml().release());
            root.writeTo (f);
            juce::String name;
            const auto error = b.rack.load (PluginRack::fxSlot (chain, k), f, 48000, 256, name);
            f.deleteFile();
            auto* fx = b.rack.get (PluginRack::fxSlot (chain, k))->own;
            const float v[] { c::Threshold, 0.75f, c::Ratio, 1.0f, c::Attack, 0.0f, c::Release, 0.0f, c::Knee, 0.0f, c::Key, c::keyValue (key) };   // -12 dB, Limit
            for (int i = 0; i < 12; i += 2) fx->knobs[(size_t) v[i]]->setValue (v[i + 1]);
            if (error.isEmpty() && chain < PluginRack::kSoundChainBase + 256 && chain >= PluginRack::kSoundChainBase) e.ensureSoundBus (chain - PluginRack::kSoundChainBase);
            return fx;
        };
        const float down = 0.2512f / 0.5f;           // 0,5 ramene a -12 dB : la basse baisse d'autant
        const int bass = PluginRack::soundChain (16);
        p = b.run();
        check (is (p[0], 0.6f), "au depart : 0,5 + 0,1 (" + text (p) + ")");
        auto* fx = put (bass, 0, 0);
        p = b.run (20);
        check (is (p[0], 0.6f), "Off : la basse, trop faible pour le seuil, ne baisse pas");
        e.soundBusReady[0].store (false);            // (deja prepare par les essais d'avant)
        fx->knobs[c::Key]->setValue (c::keyValue (c::keyOf (0, 1)));
        p = b.run (4);
        check (is (p[0], 0.6f), "le bus du kick pas encore pret (quelques ms) : rien ne baisse, rien ne casse");
        e.prepareKeys();
        p = b.run (100);
        check (is (p[0], 0.5f + 0.1f * down), "A-01 choisi : la basse baisse de moitie, le kick ne change pas (" + text (p) + ")");
        check (std::abs (fx->core->keyPeak.load() - 0.5f) < 1e-4f && std::abs (fx->core->inPeak.load() - 0.1f) < 1e-4f, "vumetres : Trigger 0,5, In 0,1");
        for (int k : { 0, 16 }) e.soundMeters[(size_t) k] = 0;
        b.run (4);
        const float kickShown = e.soundMeters[0].load(), bassShown = e.soundMeters[16].load();
        check (std::abs (bassShown - 0.1f * down) < 1e-3f && std::abs (kickShown - 0.5f) < 1e-3f, "vumetre d'un pad joue par un synthe : apres ses effets, la basse se voit baisser (SC1a) (" + juce::String (bassShown, 3) + ")");
        b.bank.setMuted (0, 1, true);
        p = b.run (200);
        check (is (p[0], 0.1f), "kick muet : la basse remonte en entier (3a) (" + text (p) + ")");
        b.bank.setMuted (0, 1, false);
        p = b.run (100);
        check (is (p[0], 0.5f + 0.1f * down), "kick de retour : elle baisse de nouveau");
        e.setSoundVolume (0, 0.25f);
        p = b.run (200);
        check (is (p[0], 0.125f + 0.1f), "kick tres baisse : sous le seuil, la basse ne baisse plus");
        e.setSoundVolume (0, 1.0f);
        install (b.rack, PluginRack::fxSlot (PluginRack::soundChain (0), 0), Fake::Twice);
        p = b.run (200);
        check (is (p[0], 1.0f + 0.1f * down), "un effet sur le kick : c'est le kick d'avant ses effets qui commande (" + text (p) + ")");
        b.rack.clear (PluginRack::fxSlot (PluginRack::soundChain (0), 0));
        fx->knobs[c::Key]->setValue (c::keyValue (c::keyOf (0, 2)));
        e.prepareKeys();
        p = b.run (200);
        check (is (p[0], 0.6f), "un pad qui ne joue pas : rien ne baisse");
        auto* clap = install (b.rack, 3, Fake::Synth);   // A-04
        clap->level = 0.5f;
        fx->knobs[c::Key]->setValue (c::keyValue (c::keyOf (0, 0)));
        e.prepareKeys();
        p = b.run (200);
        check (is (p[0], 1.0f + 0.1f * 0.2512f), "le groupe A entier : ses deux sons ensemble (" + text (p) + ")");
        b.rack.clear (3);
        b.rack.setBypass (PluginRack::fxSlot (bass, 0), true);
        p = b.run (400);
        e.soundMeters[16] = 0;
        b.run (4);
        check (std::abs (e.soundMeters[16].load() - 0.1f) < 1e-3f, "sans effet : son niveau, comme avant");
        check (is (p[0], 0.6f) && b.rack.keyCount == 0, "bypass : comme avant, et plus rien a copier");
        b.rack.clear (PluginRack::fxSlot (bass, 0));

        put (1, 0, c::keyOf (0, 1));                 // le groupe B
        e.prepareKeys();
        p = b.run (200);
        check (is (p[0], 0.5f + 0.1f * down), "pose sur le groupe de la basse : pareil");
        b.rack.clear (PluginRack::fxSlot (1, 0));
        put (PluginRack::busChain (1), 0, c::keyOf (0, 1));
        e.setSend (1, 1, 1, 1.0f);
        p = b.run (200);
        check (is (p[0], 0.6f + 0.1f * down), "sur un bus : seule la copie du bus baisse (" + text (p) + ")");
        e.setSend (1, 1, 1, 0);
        b.rack.clear (PluginRack::fxSlot (PluginRack::busChain (1), 0));
        put (PluginRack::kMasterChain, 0, c::keyOf (0, 1));
        p = b.run (200);
        check (is (p[0], 0.6f * down), "sur le master : tout baisse (" + text (p) + ")");
        b.rack.clear (PluginRack::fxSlot (PluginRack::kMasterChain, 0));
        fx = put (PluginRack::soundChain (0), 0, c::keyOf (0, 1));
        p = b.run (200);
        check (is (p[0], 0.2512f + 0.1f), "un son qui se commande lui-meme : comme Off");
        b.rack.clear (PluginRack::fxSlot (PluginRack::soundChain (0), 0));
        for (int k = 0; k < 4; ++k) put (PluginRack::soundChain (32 + k), 0, c::keyOf (k, 0));
        std::array<int, PluginRack::kKeySounds> keys {};
        check (b.rack.keysWanted (keys) == 4 && keys[0] == c::keyOf (0, 0) && keys[3] == c::keyOf (3, 0), "quatre Compressor, quatre sons differents");
        for (int k = 0; k < 4; ++k) b.rack.clear (PluginRack::fxSlot (PluginRack::soundChain (32 + k), 0));
        p = b.run (20);
        check (is (p[0], 0.6f), "tout retire : comme avant");
    }

    std::puts ("-- Live FX (PF1) : a la toute fin du master, mais avant le Maximizer");
    {
        namespace L = fzfx::live;
        const auto put = [&] (int k)
        {
            const auto f = juce::File::createTempFile (".fzplugin");
            juce::XmlElement root ("FUZZYPLUGIN");
            root.addChildElement (fuzzyfx::Effect::describe (*fzfx::find (fzfx::maxi::kId)).createXml().release());
            root.writeTo (f);
            juce::String name;
            const auto error = b.rack.load (PluginRack::fxSlot (PluginRack::kMasterChain, k), f, 48000, 256, name);
            f.deleteFile();
            return error;
        };
        synthA->level = 0.5f;
        synthB->level = 0.1f;
        b.run (100);
        p = b.run();
        check (is (p[0], 0.6f) && ! e.liveFx.busy(), "sans doigt : le son ne change pas");
        // le son du test est constant (0 Hz) : un passe-haut l'enleve entierement, un passe-bas le laisse
        e.liveFx.set (L::FilterFx, 0, 0);
        e.liveFx.set (L::FilterFx, 1, 0);
        e.liveFx.strip (L::FilterFx, 0.9f, true);
        p = b.run (100);
        check (std::abs (p[0]) < 1e-3f, "High pass : le son constant du test disparait (" + text (p) + ")");
        e.liveFx.strip (L::FilterFx, 0.1f, true);
        p = b.run (200);
        check (std::abs (p[0] - std::tanh (0.6f)) < 0.05f, "Low pass : il reste (" + text (p) + ")");
        e.liveFx.strip (L::FilterFx, 0.1f, false);
        p = b.run (60);
        check (is (p[0], 0.6f) && ! e.liveFx.busy(), "doigt leve : exactement comme avant");
        // apres un effet du master, avant le Maximizer : Crush a 3 bits arrondit 1,2 (x 2) a 1,25 ; le Maximizer ramene a -1 dB
        auto* twice = install (b.rack, PluginRack::fxSlot (PluginRack::kMasterChain, 0), Fake::Twice);
        juce::ignoreUnused (twice);
        e.liveFx.set (L::Crush, 1, 0);
        e.liveFx.strip (L::Crush, 1, true);
        p = b.run (60);
        check (is (p[0], 1.25f), "apres les effets du master : 1,2 arrondi a 1,25 (" + text (p) + ")");
        b.rack.setBypass (PluginRack::fxSlot (PluginRack::kMasterChain, 1), false);   // (laisse par l'essai d'avant)
        check (put (1).isEmpty(), "un Maximizer en dernier");
        p = b.run (400);
        check (std::abs (p[0] - 0.8913f) < 2e-3f, "le Maximizer passe apres Live FX : la sortie reste a -1 dB (" + text (p) + ")");
        e.liveFx.strip (L::Crush, 0, false);
        b.run (400);
        for (int k : { 0, 1 }) b.rack.clear (PluginRack::fxSlot (PluginRack::kMasterChain, k));
        p = b.run (60);
        check (is (p[0], 0.6f), "tout retire : comme avant");
        e.liveFx.strip (L::Echo, 1, true);
        b.run (300);
        check (e.liveFx.busy(), "echo en cours");
        b.q.push ({ kPanic, 0, -1, juce::Time::getHighResolutionTicks() });
        synthA->level = synthB->level = 0;
        p = b.run (40);
        check (std::abs (p[0]) < 1e-4f, "PANIC : l'echo se tait aussi (" + text (p) + ")");
        p = b.run (1100);
        check (! e.liveFx.busy(), "puis plus rien ne tourne");
        synthA->level = 0.5f;
        synthB->level = 0.1f;
        p = b.run (40);
        check (is (p[0], 0.6f), "le son d'apres : comme avant");
    }

    std::printf ("\nbus_fx_tests : %d echec(s)\n", bad);
    return bad == 0 ? 0 : 1;
}
