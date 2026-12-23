// P2 (23/12) : tempo, lecture, position et signature donnes aux plugins ; bouton Sync. Faux plugin, sans carte son.
// play_clock_tests
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#define private public
#include "../plugin_host.h"
#undef private

using Pos = juce::Optional<juce::AudioPlayHead::PositionInfo>;
struct Fake : juce::AudioPluginInstance
{
    Pos seen, whenPrepared;
    int blocks = 0;
    explicit Fake (bool) : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                                       .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    Pos ask() const { return getPlayHead() != nullptr ? getPlayHead()->getPosition() : juce::nullopt; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override { seen = ask(); ++blocks; }
    void prepareToPlay (double, int) override { whenPrepared = ask(); }
    void releaseResources() override {}
    const juce::String getName() const override { return "Fake"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override { m.append ("x", 1); }
    void setStateInformation (const void*, int) override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; d.pluginFormatName = "Fake"; }
};

struct FakeFormat : juce::AudioPluginFormat
{
    juce::String getName() const override { return "Fake"; }
    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String&) override {}
    bool fileMightContainThisPluginType (const juce::String&) override { return true; }
    juce::String getNameOfPluginFromIdentifier (const juce::String& s) override { return s; }
    bool pluginNeedsRescanning (const juce::PluginDescription&) override { return false; }
    bool doesPluginStillExist (const juce::PluginDescription&) override { return true; }
    bool canScanForPlugins() const override { return false; }
    bool isTrivialToScan() const override { return true; }
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return {}; }
    juce::FileSearchPath getDefaultLocationsToSearch() override { return {}; }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }
    void createPluginInstance (const juce::PluginDescription& d, double, int, PluginCreationCallback done) override
    {
        if (d.fileOrIdentifier == "absent") done (nullptr, "it is absent");
        else done (std::make_unique<Fake> (d.isInstrument), {});
    }
};

static juce::File sound (const char* id, bool synth)
{
    juce::PluginDescription d;
    d.name = "Fake"; d.pluginFormatName = "Fake"; d.fileOrIdentifier = id; d.isInstrument = synth;
    juce::XmlElement root ("FUZZYPLUGIN");
    root.setAttribute ("name", "Fake");
    root.addChildElement (d.createXml().release());
    juce::MemoryBlock m; m.append ("preset", 6);
    root.createNewChildElement ("STATE")->addTextElement (m.toBase64Encoding());
    const auto f = juce::File::createTempFile (".fzplugin");
    root.writeTo (f);
    return f;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    int failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { failures += ! ok; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8()); };
    const auto near = [] (double a, double b, double by = 1e-6) { return std::abs (a - b) < by; };
    PluginRack rack;
    rack.formats.addFormat (std::make_unique<FakeFormat>());
    juce::String name;
    const auto synth = sound ("synth", true);
    using R = PluginRack;
    const int a1 = 0, c5 = 2 * 16 + 4, groupB = R::fxSlot (1, 0), soundC5 = R::fxSlot (R::soundChain (c5), 1), master = R::fxSlot (R::kMasterChain, 0), track = R::fxSlot (R::multiChain (3), 0);
    for (int s : { a1, c5, groupB, soundC5, master, track })
        check (rack.replace (s, synth, 48000, 4096, name).isEmpty(), "charge : emplacement " + juce::String (s));
    const auto fake = [&] (int s) { return dynamic_cast<Fake*> (rack.owned[(size_t) s]->plugin.get()); };
    std::array<PluginSlot*, 256> active {};
    std::vector<float> l (4096), r (4096);
    double sr = 48000;
    const auto block = [&] (int n)
    {
        PluginRack::Block b (rack);
        rack.clock.beginBlock (n, sr);
        rack.process (n, active);
        for (int c : { 1, R::soundChain (c5), R::kMasterChain, R::multiChain (3) })
            rack.processChain (c, l.data(), r.data(), n);
    };
    std::array<PlayClock::Bar, 16> bars;
    bars[1] = { 3, 4, 0 };
    bars[2] = { 7, 8, 0 };
    const auto at = [&] (int s) { return *fake (s)->seen->getPpqPosition(); };

    std::puts ("-- 1. A l'arret, puis Play");
    check (fake (a1)->whenPrepared.hasValue(), "la position existe deja quand le plugin se prepare");
    block (256);
    check (! fake (a1)->seen->getIsPlaying() && near (*fake (a1)->seen->getBpm(), 120), "arret : lecture eteinte, 120");
    rack.clock.stopped (97.5);
    block (256);
    check (near (*fake (a1)->seen->getBpm(), 97.5) && ! fake (a1)->seen->getIsPlaying(), "tempo change a l'arret : 97,5");
    rack.clock.row (120, 0, bars);
    block (256);
    check (fake (a1)->seen->getIsPlaying() && near (at (a1), 0) && near (*fake (a1)->seen->getBpm(), 120) && *fake (a1)->seen->getTimeInSamples() == 0, "Play : position 0 au premier bloc, tempo du morceau");
    block (256);
    check (near (at (a1), 256.0 / 48000 * 2) && *fake (a1)->seen->getTimeInSamples() == 256, "bloc suivant : il a avance de 256 echantillons");
    for (int s : { c5, groupB, soundC5, master, track })
        check (fake (s)->seen.hasValue() && near (at (s), at (a1)), "meme position pour l'emplacement " + juce::String (s));

    std::puts ("-- 2. 60 s de lecture : des messages irreguliers (0 a 6 ms de retard), une carte son un peu rapide");
    {
        rack.clock.stopped (120);
        block (256);
        juce::Random dice (3);
        double back = 0, worst = 0, sum = 0, before = -1, step = 0;
        int row = 0, blocks = 0;
        double next = 0;                             // heure de reception de la ligne suivante
        const double cardRate = 48000 * 1.0001;      // l'horloge de la carte et celle de l'appli ne sont jamais egales
        juce::int64 samplesBefore = -1;
        bool even = true;
        for (juce::int64 played = 0; played < 48000 * 60; played += 256)
        {
            const double now = (double) played / cardRate;
            while (next <= now)
            {
                rack.clock.row (120, row, bars);
                ++row;
                next = row * 0.125 + dice.nextDouble() * 0.006;
            }
            block (256);
            const double p = at (a1);
            if (before >= 0)
            {
                back = std::max (back, before - p);
                step = std::max (step, std::abs (p - before - 256.0 / 48000 * 2));
                even = even && *fake (a1)->seen->getTimeInSamples() == samplesBefore + 256;
            }
            before = p;
            samplesBefore = *fake (a1)->seen->getTimeInSamples();
            const double off = p / 2 - now;          // en secondes
            worst = std::max (worst, std::abs (off));
            sum += off;
            ++blocks;
        }
        check (back <= 0, "jamais en arriere");
        check (worst < 0.012, "toujours a moins de 12 ms : " + juce::String (worst * 1000, 1) + " ms");
        check (std::abs (sum / blocks) < 0.009, "en moyenne : " + juce::String (sum / blocks * 1000, 1) + " ms");
        check (step < 256.0 / 48000 * 2 * 0.021, "avance reguliere (2 % au plus)");
        check (even, "compteur d'echantillons sans trou");
    }
    std::puts ("-- 3. Tempo change en lecture, boucle, saut");
    rack.clock.row (120, 100, bars);
    block (240);
    check (near (at (a1), 25), "saut a la ligne 100 : 25 noires");
    rack.clock.row (180, 101, bars);
    block (240);
    check (near (at (a1), 25.25), "ligne 101, arrivee bien plus tot : la position suit");
    block (240);
    check (near (*fake (a1)->seen->getBpm(), 180) && near (at (a1) - 25.25, 240.0 / 48000 * 3), "180 : il avance 1,5 fois plus vite");
    rack.clock.row (180, 32, bars);
    block (240);
    check (near (at (a1), 8) && *fake (a1)->seen->getTimeInSamples() == (juce::int64) std::llround (8 * 60.0 / 180 * 48000), "retour de boucle a la ligne 32 : 8 noires, d'un coup");

    std::puts ("-- 4. Signature et debut de mesure : ceux du pattern du groupe (choix 2a)");
    bars[2].inBar = 5;
    rack.clock.row (120, 47, bars);                  // groupe B : 3/4, la mesure commence ici ; C : 7/8, 5 lignes plus tot
    block (240);
    const auto sig = [&] (int s) { const auto t = *fake (s)->seen->getTimeSignature(); return juce::String (t.numerator) + "/" + juce::String (t.denominator) + " " + juce::String (*fake (s)->seen->getPpqPositionOfLastBarStart(), 2); };
    check (sig (a1) == "4/4 11.75", "A 01 : " + sig (a1));
    check (sig (groupB) == "3/4 11.75", "effet du groupe B : " + sig (groupB));
    check (sig (c5) == "7/8 10.50" && sig (soundC5) == "7/8 10.50", "C 05 et son effet : " + sig (c5));
    check (sig (master) == "4/4 8.00" && sig (track) == "4/4 8.00", "master et Multi Audio : " + sig (master));
    for (int i = 0; i < 400; ++i) block (240);       // 2 s sans message : 4 noires plus loin, mesures suivantes
    check (sig (c5) == "7/8 14.00" && sig (groupB) == "3/4 14.75", "les mesures avancent seules : " + sig (c5) + ", " + sig (groupB));

    std::puts ("-- 5. Stop, frequence, bouton Sync (choix 3a)");
    rack.clock.stopped (120);
    block (240);
    const double stop = at (a1);
    block (240);
    check (! fake (a1)->seen->getIsPlaying() && near (at (a1), stop), "Stop : la position ne bouge plus");
    rack.clock.row (120, 4, bars);
    rack.reprepare (44100, 4096);
    sr = 44100;
    block (441);
    block (441);
    check (near (at (a1), 1.02), "44,1 kHz : 10 ms = 0,02 noire");
    rack.setSync (a1, false);
    rack.setSync (groupB, false);
    block (240);
    check (! fake (a1)->seen.hasValue() && ! fake (groupB)->seen.hasValue() && fake (c5)->seen.hasValue(), "Sync eteint : plus rien, comme avant ; les autres suivent");
    rack.moveFx (1, 0, 2);
    check (! rack.owned[(size_t) R::fxSlot (1, 2)]->head.on, "effet deplace : son bouton le suit");
    rack.recreate (a1, 48000, 4096);
    block (240);
    check (! fake (a1)->seen.hasValue(), "plugin recree : toujours eteint");
    rack.setSync (a1, true);
    block (240);
    check (fake (a1)->seen->getIsPlaying(), "rallume : il suit");
    rack.setSync (a1, false);
    rack.replace (a1, synth, 44100, 4096, name);
    block (240);
    check (fake (a1)->seen.hasValue(), "un autre plugin sur ce pad : allume (l'appli redit les eteints)");
    rack.setSync (-1, false);
    rack.setSync (77, false);                        // vide : rien

    std::puts ("-- 6. Un plugin remplace : lecture arretee, puis ferme");
    auto* old = fake (c5);
    rack.clear (c5);
    block (240);                                     // le fil audio a fini son bloc
    rack.freeRetired();
    check (old->seen.hasValue() && ! old->seen->getIsPlaying(), "il recoit son silence, lecture arretee");
    for (int i = 0; i < 500; ++i) rack.clock.row (120, i, bars);   // carte son arretee : la file deborde sans mal
    block (240);
    check (fake (a1)->seen->getIsPlaying(), "file de messages pleine : pas de plantage");

    synth.deleteFile();
    std::printf ("play_clock_tests : %d echec(s)\n", failures);
    std::fflush (stdout);
    std::_Exit (failures ? 1 : 0);
}
