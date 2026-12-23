// P1a (22/12) : vie d'un plugin dans le moteur : ferme seulement apres un certain temps, meme instance quand la
// frequence change, banc d'essai (--test-plugin). Faux plugin, sans carte son. plugin_life_tests
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#define private public
#include "../plugin_host.h"
#include "../plugin_bench.h"
#undef private

static std::atomic<int> stuck { 0 };                  // fermetures restees bloquees (2 s)
static std::atomic<bool> likeMassiveX { false };
static std::atomic<int> made { 0 }, gone { 0 }, wrong { 0 }, prepared { 0 }, blocks { 0 }, notesOn { 0 };

struct Fake : juce::AudioPluginInstance
{
    std::atomic<bool> ready { false }, inside { false };
    double rate = 0;
    juce::String state;
    bool instrument;
    int need = 0, got = 0;                           // comme Massive X : prepare son son avec les 30 premiers blocs
    std::mutex lock;
    std::condition_variable ready30;
    explicit Fake (bool synth) : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                                             .withOutput ("Out", juce::AudioChannelSet::stereo())), instrument (synth) { ++made; need = likeMassiveX ? 30 : 0; }
    ~Fake() override
    {
        std::unique_lock<std::mutex> l (lock);
        if (! ready30.wait_for (l, std::chrono::seconds (2), [this] { return got >= need; }))   // (lui attend sans fin)
            ++stuck;
        if (inside || ready) ++wrong;
        ++gone;
    }      // detruit pendant un bloc, ou sans releaseResources
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer& m) override
    {
        inside = true;
        if (! ready) ++wrong;                        // joue sans etre pret
        for (const auto e : m) notesOn += e.getMessage().isNoteOn();
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i) a.setSample (c, i, 0.1f);
        ++blocks;
        { const std::lock_guard<std::mutex> l (lock); ++got; }
        ready30.notify_all();
        if (! ready) ++wrong;
        inside = false;
    }
    void prepareToPlay (double r, int) override { if (inside) ++wrong; rate = r; ready = true; ++prepared; }
    void releaseResources() override { if (inside) ++wrong; ready = false; }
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
    void getStateInformation (juce::MemoryBlock& m) override { m.append (state.toRawUTF8(), state.getNumBytesAsUTF8()); }
    void setStateInformation (const void* d, int n) override { state = juce::String::fromUTF8 ((const char*) d, n); }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; d.pluginFormatName = "Fake"; d.isInstrument = instrument; }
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
    const auto synth = sound ("synth", true), effect = sound ("fx", false), absent = sound ("absent", true);
    juce::String name;
    {
        std::puts ("-- 1. Un plugin remplace n'est ferme qu'apres un certain temps d'ouverture");
        PluginRack rack;
        rack.formats.addFormat (std::make_unique<FakeFormat>());
        check (rack.retireMs == 2000 && rack.closeDelayMs == 20000, "par defaut : 2 s, et ouvert depuis 20 s au moins");
        rack.retireMs = 50;
        rack.closeDelayMs = 600;
        check (rack.closeBlocks == 50, "et 50 blocs de silence recus");
        rack.closeBlocks = 0;                        // (ici : seulement les durees)
        check (rack.replace (0, synth, 48000, 512, name).isEmpty(), "ouvert");
        const int before = gone;
        rack.clear (0);
        juce::Thread::sleep (200);
        rack.freeRetired();
        check (gone == before && rack.retiredCount() == 1, "ouvert depuis 0,2 s : il attend (avant : ferme)");
        juce::Thread::sleep (500);
        rack.freeRetired();
        check (gone == before + 1 && rack.retiredCount() == 0, "ouvert depuis 0,7 s : ferme");
        rack.replace (0, synth, 48000, 512, name);
        juce::Thread::sleep (700);
        rack.clear (0);
        rack.freeRetired();
        check (rack.retiredCount() == 1, "ancien, remplace a l'instant : le delai d'avant est garde");
        juce::Thread::sleep (80);
        rack.freeRetired();
        check (rack.retiredCount() == 0 && wrong == 0, "puis ferme tout de suite");
        rack.replace (0, synth, 48000, 512, name);
        rack.replace (1, synth, 48000, 512, name);
        juce::Thread::sleep (620);
        rack.replace (2, synth, 48000, 512, name);
        for (int i = 0; i < 3; ++i) rack.clear (i);
        juce::Thread::sleep (80);
        rack.freeRetired();
        check (rack.retiredCount() == 1, "trois plugins : les deux anciens fermes, le recent attend");
    }
    {
        wrong = 0;                                   // (le dernier de la section 1 est parti avec son rack)
        std::puts ("-- 2. Changement de frequence : la meme instance, pendant que le fil audio joue");
        PluginRack rack;
        rack.formats.addFormat (std::make_unique<FakeFormat>());
        rack.replace (3, synth, 48000, 512, name);
        rack.replace (PluginRack::fxSlot (0, 1), effect, 48000, 512, name);
        auto* p = dynamic_cast<Fake*> (rack.owned[3]->plugin.get());
        p->state = "tourne a la main";
        std::atomic<bool> quit { false };
        std::thread audio ([&]
        {
            std::array<PluginSlot*, 256> active {};
            std::vector<float> l (96), r (96);
            while (! quit)
            {
                PluginRack::Block b (rack);
                rack.noteOn (3, 60, 100, 0, 64);
                rack.process (96, active);
                rack.processChain (0, l.data(), r.data(), 96);
            }
        });
        const int madeBefore = made, goneBefore = gone;
        for (int k = 0; k < 200; ++k)
            rack.reprepare (k % 2 ? 48000 : 44100, 512);
        check (made == madeBefore && gone == goneBefore, "200 changements : aucun plugin recree ni detruit");
        check (rack.owned[3]->plugin.get() == p && p->state == "tourne a la main" && p->rate == 48000 && rack.owned[3]->rate == 48000, "la meme instance, ses reglages, la nouvelle frequence");
        check (wrong == 0, "jamais prepare pendant un bloc, jamais joue sans etre pret");
        const int was = blocks;
        juce::Thread::sleep (50);
        check (rack.has (3) && blocks > was, "il rejoue");
        const int pr = prepared;
        rack.reprepare (48000, 512);
        check (prepared == pr, "meme frequence : rien");
        quit = true;
        audio.join();
        rack.enterBlock();                           // fil audio bloque dans un plugin : recree, comme avant
        rack.reprepare (44100, 512);
        rack.leaveBlock();
        check (made == madeBefore + 2 && rack.has (3) && dynamic_cast<Fake*> (rack.owned[3]->plugin.get())->state == "tourne a la main", "fil audio bloque : recree avec ses reglages");
        rack.closeDelayMs = 0; rack.retireMs = 0;
        rack.freeRetired();
    }
    wrong = 0;
    {
        std::puts ("-- 2b. P1a2 : plugin qui attend des blocs audio pour se fermer (Massive X), remplace trop tot");
        likeMassiveX = true;
        PluginRack rack;
        rack.formats.addFormat (std::make_unique<FakeFormat>());
        rack.retireMs = 50;
        rack.closeDelayMs = 0;
        std::atomic<bool> quit { false };
        std::thread audio ([&]
        {
            std::array<PluginSlot*, 256> active {};
            while (! quit)
            {
                {
                    PluginRack::Block b (rack);
                    rack.noteOn (0, 60, 100, 0, 64);
                    rack.process (96, active);
                }
                juce::Thread::sleep (2);
            }
        });
        const int g = gone;
        double longest = 0;
        for (int k = 0; k < 4; ++k)
        {
            rack.replace (0, synth, 48000, 512, name);
            juce::Thread::sleep (k * 5);             // 0 a 7 blocs recus
        }
        rack.clear (0);
        for (int k = 0; k < 300 && rack.retiredCount() > 0; ++k)
        {
            const double t = juce::Time::getMillisecondCounterHiRes();
            rack.freeRetired();
            longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - t);
            juce::Thread::sleep (5);
        }
        check (gone - g == 4 && stuck == 0, "4 plugins fermes, " + juce::String (stuck.load()) + " bloque(s)");
        check (longest < 200, "fil principal jamais arrete plus de " + juce::String (longest, 1) + " ms");
        check (wrong == 0, "jamais joue par deux fils a la fois, jamais sans etre pret");
        quit = true;
        audio.join();
        rack.replace (0, synth, 48000, 512, name);   // fil audio bloque dans un bloc : on n'y touche pas
        rack.enterBlock();
        rack.clear (0);
        for (int k = 0; k < 20; ++k) { rack.freeRetired(); juce::Thread::sleep (11); }
        check (rack.retiredCount() == 1 && rack.retired[0]->fed == 0, "bloc en cours : ni silence ni fermeture");
        rack.leaveBlock();
        for (int k = 0; k < 80 && rack.retiredCount() > 0; ++k) { rack.freeRetired(); juce::Thread::sleep (11); }
        check (rack.retiredCount() == 0 && stuck == 0, "bloc fini : ferme");
        likeMassiveX = false;
    }
    wrong = 0;
    for (const bool isSynth : { true, false })
    {
        std::printf ("-- 3. Banc d'essai (%s)\n", isSynth ? "instrument" : "effet");
        PluginRack rack;
        rack.formats.addFormat (std::make_unique<FakeFormat>());
        PluginBench bench { rack, isSynth ? synth : effect };
        bench.scale = 0.03;
        juce::StringArray lines;
        bench.say = [&] (const juce::String& t) { lines.add (t); };
        const int m = made, g = gone, b = blocks, n = notesOn;
        const auto error = bench.run();
        check (error.isEmpty() && made - m == 6 && gone - g == 6 && stuck == 0, "6 ouvertures, 6 fermetures : " + juce::String (made - m) + " / " + juce::String (gone - g));
        check (wrong == 0 && blocks > b && (notesOn > n) == isSynth, "il a joue ; rien d'interdit");
        const auto all = lines.joinIntoString ("\n");
        check (lines[0] == "STEP 0 open 2" && all.contains ("rate 10") && all.contains ("rate 20") && all.contains ("close 20") && all.contains ("replace 1") && all.contains ("OPENED ") && all.contains ("after 3"), "etapes annoncees");
        int last = 0; bool up = true;
        for (auto& l : lines) if (l.startsWith ("STEP")) { const int pc = l.fromFirstOccurrenceOf ("STEP ", false, false).getIntValue(); up = up && pc >= last && pc < 101; last = pc; }
        check (up && last > 90, "pour-cent qui monte (" + juce::String (last) + ")");
    }
    {
        PluginRack rack;
        rack.formats.addFormat (std::make_unique<FakeFormat>());
        PluginBench bench { rack, absent };
        bench.scale = 0.03;
        bench.say = [] (const juce::String&) {};
        check (bench.run() == "it is absent", "plugin absent : l'erreur");
        bench.file = juce::File ("/nowhere/x.fzplugin");
        check (bench.run() == "file not found: /nowhere/x.fzplugin", "fichier absent : dit clairement");
    }
    for (auto& f : { synth, effect, absent }) f.deleteFile();
    std::printf ("%d echec(s)\n", failures);
    return failures != 0;
}
