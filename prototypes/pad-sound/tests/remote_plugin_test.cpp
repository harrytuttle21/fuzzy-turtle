// P3b, P3c (23/12) : un instrument ou un effet dans son propre processus : son, notes, tempo, parametres, LEARN, reglages, frequence,
// remplacement, plantage, blocage, ouverture ratee ou en arriere-plan (P3d). Faux plugin, sans carte son. remote_plugin_tests
// Le programme de test est aussi l'assistant (--plugin-process), comme le moteur.
#include <algorithm>
#include <array>
#include <cstdio>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../plugin_process.h"

// Sortie 1 : 0,5 x Gain par note tenue ; sortie 2 : tempo / 1000 pendant la lecture. Note 1 : plante ; note 2 : se bloque 1 s
void pressClose();
struct Fake : juce::AudioPluginInstance
{
    juce::String state;
    double rate = 0;
    int held = 0;
    // Effets (nom « Fx... ») : son x 2 x Gain ; FxMono : une seule sortie ; FxSlow : 3 ms par bloc ; FxEcho : + le bloc d'avant / 2
    static BusesProperties shape (const juce::String& name)
    {
        const auto out = name == "FxMono" ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        return name.startsWith ("Fx") ? BusesProperties().withInput ("In", out).withOutput ("Out", out) : BusesProperties().withOutput ("Out", out);
    }
    explicit Fake (const juce::String& name) : juce::AudioPluginInstance (shape (name)), title (name)
    {
        addHostedParameter (std::make_unique<Gain> (*this));
    }
    struct Gain : HostedParameter
    {
        explicit Gain (Fake& f) : owner (f) {}
        Fake& owner;
        std::atomic<float> v { 1.0f };
        float getValue() const override { return v.load(); }
        void setValue (float x) override { v.store (x); }
        float getDefaultValue() const override { return 1; }
        juce::String getName (int) const override { return "Gain"; }
        juce::String getLabel() const override { return {}; }
        juce::String getText (float x, int) const override { return juce::String (juce::roundToInt (x * 100)) + " %"; }
        float getValueForText (const juce::String&) const override { return 0; }
        juce::String getParameterID() const override { return "gain"; }
    };
    juce::String title;
    void prepareToPlay (double r, int) override { rate = r; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer& m) override
    {
        const float g = getParameters()[0]->getValue();
        if (title.startsWith ("Fx"))
        {
            if (title == "FxSlow") { const double t = fzproc::nowMs(); while (fzproc::nowMs() - t < 3) juce::Thread::sleep (1); }
            for (int c = 0; c < std::min (2, a.getNumChannels()); ++c)
                for (int i = 0; i < a.getNumSamples(); ++i)
                {
                    const float dry = a.getSample (c, i);
                    a.setSample (c, i, title == "FxEcho" ? dry + echo[c] * 0.5f : dry * 2.0f * g);
                    if (title == "FxEcho" && i == a.getNumSamples() - 1) echo[c] = a.getSample (c, i);
                }
            return;
        }
        double tempo = 0;
        if (auto* h = getPlayHead())
            if (const auto p = h->getPosition())
                tempo = p->getIsPlaying() ? p->getBpm().orFallback (0) : 0;
        int at = 0;
        const auto fill = [&] (int to) { for (; at < to; ++at) { a.setSample (0, at, 0.5f * g * (float) held); a.setSample (1, at, (float) tempo / 1000.0f); } };
        for (const auto e : m)
        {
            fill (e.samplePosition);
            const auto msg = e.getMessage();
            if (msg.isNoteOn() && msg.getNoteNumber() == 1) raise (SIGSEGV);
            if (msg.isNoteOn() && msg.getNoteNumber() == 2) juce::Thread::sleep (1000);
            if (msg.isNoteOn() && msg.getNoteNumber() == 3) juce::MessageManager::callAsync ([] { pressClose(); });   // W1
            if (msg.isNoteOn()) ++held;
            if (msg.isNoteOff()) held = std::max (0, held - 1);
            if (msg.isAllNotesOff()) held = 0;
        }
        fill (a.getNumSamples());
        if (state == "touch" && ++blocks == 40)          // comme un bouton tourne dans sa fenetre
            juce::MessageManager::callAsync ([this] { getParameters()[0]->setValueNotifyingHost (0.25f); });
    }
    int blocks = 0;
    float echo[2] {};
    void getStateInformation (juce::MemoryBlock& b) override
    {
        if (state == "stuck") juce::Thread::sleep (3000);
        if (state == "big") { b.setSize (6000000); b.fillWith ('z'); return; }
        const auto t = "rate " + juce::String ((int) rate) + " gain " + juce::String (getParameters()[0]->getValue(), 2) + " " + state;
        b.append (t.toRawUTF8(), t.getNumBytesAsUTF8());
    }
    void setStateInformation (const void* d, int n) override { state = juce::String::fromUTF8 (static_cast<const char*> (d), n); }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = title; d.pluginFormatName = "Fake"; d.isInstrument = true; }
    const juce::String getName() const override { return title; }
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
};
void pressClose()                                        // W1 : la croix de la fenetre, dans ce processus
{
    for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)
        if (auto* w = dynamic_cast<juce::DocumentWindow*> (juce::Desktop::getInstance().getComponent (i)); w != nullptr && w->isVisible())
            return w->closeButtonPressed();
}
struct FakeFormat : juce::AudioPluginFormat
{
    juce::String getName() const override { return "Fake"; }
    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String&) override {}
    bool fileMightContainThisPluginType (const juce::String&) override { return true; }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return f; }
    bool pluginNeedsRescanning (const juce::PluginDescription&) override { return false; }
    bool doesPluginStillExist (const juce::PluginDescription&) override { return true; }
    bool canScanForPlugins() const override { return false; }
    bool isTrivialToScan() const override { return true; }
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return {}; }
    juce::FileSearchPath getDefaultLocationsToSearch() override { return {}; }
    void createPluginInstance (const juce::PluginDescription& d, double, int, PluginCreationCallback done) override
    {
        if (d.name == "OpenCrash") raise (SIGSEGV);
        if (d.name == "OpenStuck") juce::Thread::sleep (30000);
        if (d.name == "OpenSlow") juce::Thread::sleep (600);
        if (d.name == "OpenFail") { done (nullptr, "no licence"); return; }
        done (std::make_unique<Fake> (d.name), {});
    }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }
};

static int bad = 0;
constexpr int kN = 128;
static void check (bool ok, const juce::String& what)
{
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    std::fflush (stdout);
    bad += ok ? 0 : 1;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 4 && juce::String (argv[1]) == "--plugin-process")
        PluginProcess::run (argv[2], juce::File (argv[3]), [] (PluginRack& r) { r.formats.addFormat (std::make_unique<FakeFormat>()); });

    if (argc >= 4 && juce::String (argv[1]) == "--real")   // --real fuzzy_pad_sound son.fzplugin : le vrai moteur, un vrai plugin
    {
        PluginRack rack;
        rack.separateProgram = juce::File (argv[2]).getFullPathName();
        juce::String name;
        const auto error = rack.load (0, juce::File (argv[3]), 48000, 4096, name);
        std::printf ("%s : %s\n", name.toRawUTF8(), error.isEmpty() ? "ouvert" : error.toRawUTF8());
        if (error.isNotEmpty()) return 1;
        rack.noteOn (0, 60, 100, 0, 64);
        std::array<PluginSlot*, 256> active {};
        float peak = 0;
        for (int k = 0; k < 400; ++k)
        {
            { const PluginRack::Block b (rack); rack.clock.beginBlock (kN, 48000); rack.process (kN, active); }
            peak = std::max (peak, rack.get (0)->buffer.getMagnitude (0, kN));
            juce::Thread::sleep (2);
        }
        std::printf ("niveau %.3f, %d parametres, %d blocs en retard, %lld Mo\n", peak, rack.paramCount (0), rack.remoteAt (0)->lateBlocks.load(), (long long) (rack.remoteAt (0)->memoryUsed() >> 20));
        // P3d : arrete net, puis rouvert pendant que la boucle continue
        int slot = -1;
        bool later = false;
        juce::String wrong;
        rack.crashNow (0);
        double longest = 0, back = 0;
        for (const double t0 = fzproc::nowMs(); fzproc::nowMs() - t0 < 60000 && back == 0; juce::Thread::sleep (2))
        {
            const double t = fzproc::nowMs();
            if (rack.takeCrashed (slot, name)) wrong = rack.openSoon (0, juce::File (argv[3]), 48000, 4096, name, later);
            if (rack.takeOpened (slot, name, wrong, 48000, 4096)) back = fzproc::nowMs() - t0;
            { const PluginRack::Block b (rack); rack.clock.beginBlock (kN, 48000); rack.process (kN, active); }
            longest = std::max (longest, fzproc::nowMs() - t);
        }
        rack.noteOn (0, 60, 100, 0, 64);
        float again = 0;
        for (int k = 0; k < 200; ++k)
        {
            { const PluginRack::Block b (rack); rack.clock.beginBlock (kN, 48000); rack.process (kN, active); }
            again = std::max (again, rack.get (0)->buffer.getMagnitude (0, kN));
            juce::Thread::sleep (2);
        }
        std::printf ("relance : %s en %.0f ms, niveau %.3f, tour le plus long %.1f ms\n", wrong.isEmpty() ? "revenu" : wrong.toRawUTF8(), back, again, longest);
        return peak > 0 && again > 0 ? 0 : 1;
    }
    const auto dir = juce::File::createTempFile ("p3b");
    dir.createDirectory();
    const auto sound = [&] (const juce::String& name, const juce::String& state = "start")
    {
        const auto f = dir.getChildFile (name + "-" + state + ".fzplugin");
        juce::MemoryBlock b (state.toRawUTF8(), state.getNumBytesAsUTF8());
        f.replaceWithText ("<FUZZYPLUGIN name=\"" + name + "\"><PLUGIN name=\"" + name + "\" format=\"Fake\" file=\"" + name + "\" uniqueId=\"1\" isInstrument=\"1\"/><STATE>" + b.toBase64Encoding() + "</STATE></FUZZYPLUGIN>");
        return f;
    };
    const auto stateOf = [] (const juce::File& f)
    {
        juce::MemoryBlock b;
        if (auto xml = juce::XmlDocument::parse (f))
            if (auto* st = xml->getChildByName ("STATE"))
                b.fromBase64Encoding (st->getAllSubText().trim());
        return b;
    };
    auto rackOwner = std::make_unique<PluginRack>();
    PluginRack& rack = *rackOwner;
    rack.formats.addFormat (std::make_unique<FakeFormat>());
    rack.separateProgram = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    rack.retireMs = 100;
    std::array<PluginSlot*, 256> active {};
    const auto block = [&] (int n = kN)                  // un bloc, comme le fil audio
    {
        const PluginRack::Block b (rack);
        rack.clock.beginBlock (n, 48000);
        return rack.process (n, active);
    };
    const auto play = [&] (int blocks) { for (int k = 0; k < blocks; ++k) { block(); juce::Thread::sleep (2); } };
    const auto level = [&] (int slot, int channel = 0) { return rack.get (slot)->buffer.getSample (channel, kN - 1); };
    const auto near = [] (float a, float b) { return std::abs (a - b) < 0.002f; };
    juce::String name;

    std::puts ("remote_plugin_tests\n-- 1. Ouvrir, jouer");
    check (rack.load (0, sound ("Keys"), 48000, 4096, name).isEmpty() && name == "Keys" && rack.remoteAt (0) != nullptr, "ouvert dans son processus");
    check (rack.remoteAt (0)->pid() > 0 && rack.separateCount() == 1, "numero " + juce::String ((int) rack.remoteAt (0)->pid()));
    play (3);
    check (near (level (0), 0), "silence au depart");
    rack.noteOn (0, 60, 100, 0, 64);
    play (5);
    check (near (level (0), 0.5f), "une note : " + juce::String (level (0)));
    rack.noteOn (0, 64, 100, 5 * kN + 40, 64);           // fin programmee au milieu d'un bloc
    play (3);
    check (near (level (0), 1.0f), "deux notes");
    block(); juce::Thread::sleep (2); block(); juce::Thread::sleep (2); block();
    const float* l = rack.get (0)->buffer.getReadPointer (0);
    check (near (l[39], 1.0f) && near (l[41], 0.5f), "fin de note a l'echantillon pres (40)");
    rack.noteOff (0, 60);
    play (3);
    check (near (level (0), 0), "note relachee : silence");
    rack.noteOn (0, 60, 100, -1, 64);
    play (3);
    rack.panic();
    play (3);
    check (near (level (0), 0), "PANIC");

    std::puts ("-- 2. Tempo et Sync");
    rack.clock.row (140, 0, {});
    play (4);
    check (near (level (0, 1), 0.140f), "tempo recu : " + juce::String (level (0, 1) * 1000));
    rack.setSync (0, false);
    play (3);
    check (near (level (0, 1), 0), "Sync eteint : ni tempo ni lecture");
    rack.setSync (0, true);
    rack.clock.stopped (140);
    play (3);
    check (near (level (0, 1), 0), "Stop");

    std::puts ("-- 3. Parametres, LEARN, reglages");
    PluginRack::ParamInfo info;
    check (rack.paramCount (0) == 1 && rack.paramInfo (0, 0, info) && info.name == "Gain" && info.text == "100 %", "lu : Gain, 100 %");
    check (rack.setParam (0, 0, 0.5f) && rack.paramInfo (0, 0, info) && near (info.value, 0.5f) && info.text == "50 %", "change : 50 %");
    check (! rack.paramInfo (0, 1, info) && ! rack.setParam (0, 9, 1), "numero qui n'existe pas : refuse");
    rack.noteOn (0, 60, 100, 0, 64);
    play (4);
    check (near (level (0), 0.25f), "le son suit");
    rack.noteOff (0, -1);
    const auto saved = dir.getChildFile ("saved.fzplugin");
    check (rack.save (0, saved) && stateOf (saved).toString() == "rate 48000 gain 0.50 start", "enregistre avec ses reglages");
    int slot = -1, index = -1;
    play (30);
    check (! rack.takeTouched (slot, index), "un reglage venu de nous n'est pas pris pour un geste");
    check (rack.load (1, sound ("Keys", "touch"), 48000, 4096, name).isEmpty() && rack.separateCount() == 2, "deuxieme instrument : deuxieme processus");
    bool touched = false;
    for (int k = 0; k < 200 && ! touched; ++k)
    {
        play (1);
        rack.takeCrashed (slot, name);
        touched = rack.takeTouched (slot, index);
    }
    check (touched && slot == 1 && index == 0, "touche dans sa fenetre : LEARN le sait");
    check (rack.load (2, sound ("Keys", "big"), 48000, 4096, name).isEmpty() && rack.save (2, saved) && stateOf (saved).getSize() == 6000000, "gros reglages (6 Mo)");

    std::puts ("-- 4. Frequence, et instrument reste dans le moteur");
    const auto before = rack.remoteAt (0)->pid();
    rack.reprepare (44100, 4096);
    play (3);
    check (rack.remoteAt (0)->pid() == before && rack.save (0, saved) && stateOf (saved).toString().startsWith ("rate 44100 gain 0.50"), "44100 : meme processus, reglages gardes");
    rack.inside = { "Fake|Piano" };
    check (rack.load (3, sound ("Piano"), 44100, 4096, name).isEmpty() && rack.remoteAt (3) == nullptr, "exception du Manager : dans le moteur");
    rack.noteOn (3, 60, 100, 0, 64);
    rack.noteOn (0, 60, 100, 0, 64);
    play (4);
    check (near (level (3), 0.5f) && near (level (0), 0.25f), "les deux jouent ensemble");

    std::puts ("-- 5. Remplacer, retirer");
    const auto old = rack.remoteAt (2)->pid();
    rack.clear (2);
    for (int k = 0; k < 40 && rack.retiredCount() > 0; ++k) { rack.freeRetired(); juce::Thread::sleep (10); }
    check (rack.retiredCount() == 0 && kill (old, 0) != 0, "retire : son processus est parti (sans attendre 20 s)");

    std::puts ("-- 6. Bloque une seconde : les autres jouent");
    rack.noteOn (1, 2, 100, 0, 64);
    double worst = 0;
    int lateAt = 0;
    for (int k = 0; k < 60; ++k)
    {
        const double t = fzproc::nowMs();
        block();
        const double took = fzproc::nowMs() - t;
        if (took > 1.2) ++lateAt;
        worst = std::max (worst, took);
        juce::Thread::sleep (2);
    }
    check (near (level (3), 0.5f) && near (level (0), 0.25f) && near (level (1), 0), "lui seul se tait");
    check (rack.remoteAt (1)->lateBlocks.load() <= 2, "attendu une fois seulement (" + juce::String (lateAt) + " blocs longs, le pire " + juce::String (worst, 1) + " ms)");
    rack.noteOn (1, 60, 100, 0, 64);                     // jouee pendant le blocage : pas perdue
    juce::Thread::sleep (1100);
    play (6);
    check (near (level (1), 0.25f), "debloque : il rejoue, sa note l'attendait (" + juce::String (level (1)) + ")");

    std::puts ("-- 7. Plante : lui seul se tait, ses reglages restent");
    check (! rack.takeCrashed (slot, name), "rien a signaler avant");
    rack.setParam (0, 0, 0.5f);
    rack.save (0, saved);
    rack.noteOn (0, 1, 100, 0, 64);
    play (20);
    check (rack.takeCrashed (slot, name) && slot == 0 && name == "Keys", "signale, avec son nom");
    check (! rack.takeCrashed (slot, name), "une seule fois");
    rack.noteOff (1, 2);
    play (4);
    check (near (level (0), 0) && near (level (3), 0.5f) && near (level (1), 0.125f), "les autres jouent toujours");
    check (rack.has (0) && rack.paramCount (0) == -1 && rack.separateCount() == 1, "l'emplacement reste, sans parametres");
    const auto after = dir.getChildFile ("after.fzplugin");
    check (rack.save (0, after) && stateOf (after).toString() == stateOf (saved).toString(), "enregistrer le projet : ses derniers reglages connus");
    check (rack.load (0, after, 44100, 4096, name).isEmpty() && rack.remoteAt (0)->running(), "rouvert");
    rack.noteOn (0, 60, 100, 0, 64);
    play (4);
    check (near (level (0), 0.5f), "il rejoue");

    std::puts ("-- 8. Effets (P3c)");
    {
        std::array<float, kN> l1 {}, r1 {};
        const auto pass = [&] (int chain, float in = 0.1f)   // un bloc de son constant dans cette chaine
        {
            l1.fill (in);
            r1.fill (-in);
            { const PluginRack::Block b (rack); rack.processChain (chain, l1.data(), r1.data(), kN); }
            juce::Thread::sleep (2);
        };
        const int fx = PluginRack::fxSlot (0, 0), fx2 = PluginRack::fxSlot (0, 1), m = PluginRack::fxSlot (PluginRack::kMasterChain, 2);
        const auto effect = [&] (const juce::String& t) { const auto f = sound (t); f.replaceWithText (f.loadFileAsString().replace ("isInstrument=\"1\"", "isInstrument=\"0\"")); return f; };
        check (rack.load (fx, effect ("FxGain"), 44100, 4096, name).isEmpty() && rack.remoteAt (fx) != nullptr && rack.remoteAt (fx)->effect, "un effet du groupe A dans son processus");
        for (int k = 0; k < 3; ++k) pass (0);
        check (near (l1[kN - 1], 0.2f) && near (r1[kN - 1], -0.2f), "il traite le son, gauche et droite");
        check (rack.setParam (fx, 0, 0.25f), "son parametre");
        pass (0); pass (0);
        check (near (l1[kN - 1], 0.05f), "le son suit");
        rack.setParam (fx, 0, 1.0f);
        rack.load (fx2, effect ("FxGain"), 44100, 4096, name);
        for (int k = 0; k < 3; ++k) pass (0);
        check (near (l1[kN - 1], 0.4f), "deux effets a la suite : x 4");
        const auto first = rack.remoteAt (fx)->pid(), second = rack.remoteAt (fx2)->pid();
        rack.moveFx (0, 0, 1);
        check (rack.remoteAt (fx)->pid() == second && rack.remoteAt (fx2)->pid() == first, "deplace : chacun garde son processus");
        rack.setBypass (fx2, true);
        for (int k = 0; k < 3; ++k) pass (0);
        check (near (l1[kN - 1], 0.2f), "bypass");
        rack.setBypass (fx2, false);
        rack.load (m, effect ("FxMono"), 44100, 4096, name);
        for (int k = 0; k < 3; ++k) pass (PluginRack::kMasterChain);
        check (near (l1[kN - 1], 0.2f) && near (r1[kN - 1], 0.2f), "effet mono (master) : sa sortie a gauche et a droite");
        const auto saved2 = dir.getChildFile ("fx.fzplugin");
        check (rack.save (m, saved2) && stateOf (saved2).toString().contains ("gain 1.00 start"), "enregistre");

        // Bloque, puis plante : le son passe sans l'effet, sans saut
        for (int k = 0; k < 3; ++k) pass (0);
        kill (first, SIGSTOP);
        juce::Thread::sleep (30);
        pass (0);
        float jump = 0;
        for (int i = 1; i < kN; ++i) jump = std::max (jump, std::abs (l1[(size_t) i] - l1[(size_t) i - 1]));
        check (near (l1[kN - 1], 0.2f) && jump < 0.01f, "bloque : le son passe sans lui, en fondu (plus grand pas " + juce::String (jump, 4) + ")");
        const double t = fzproc::nowMs();
        for (int k = 0; k < 10; ++k) { l1.fill (0.1f); const PluginRack::Block b (rack); rack.processChain (0, l1.data(), r1.data(), kN); }
        check (fzproc::nowMs() - t < 20, "et on ne l'attend plus");
        kill (first, SIGCONT);
        for (int k = 0; k < 10; ++k) pass (0);
        check (near (l1[kN - 1], 0.4f), "debloque : il traite de nouveau");
        kill (first, SIGKILL);
        for (int k = 0; k < 10; ++k) pass (0);
        check (near (l1[kN - 1], 0.2f), "plante : le son passe sans lui, l'autre effet travaille");
        check (rack.takeCrashed (slot, name) && slot == fx2 && name == "FxGain", "signale : le 2e effet du groupe A");
        kill (rack.remoteAt (m)->pid(), SIGKILL);
        for (int k = 0; k < 10; ++k) pass (PluginRack::kMasterChain);
        check (near (l1[kN - 1], 0.1f) && near (r1[kN - 1], -0.1f), "effet du master plante : le son continue");
        rack.takeCrashed (slot, name);
        rack.clear (fx2);

        // Queue d'un effet coupe (Ring out) : comme dans le moteur
        rack.load (fx2, effect ("FxEcho"), 44100, 4096, name);
        for (int k = 0; k < 6; ++k) pass (0);
        rack.setBypass (fx2, true);
        pass (0, 0.0f);
        const float ring = std::abs (l1[kN - 1]);
        for (int k = 0; k < 30; ++k) pass (0, 0.0f);
        check (ring > 0.05f && std::abs (l1[kN - 1]) < 0.001f, "FX tails : la queue sonne puis s'eteint (" + juce::String (ring, 3) + ")");
        rack.clear (fx); rack.clear (fx2); rack.setBypass (fx2, false);

        // Plusieurs chaines ensemble : meme resultat, en meme temps
        rack.inside.add ("Fake|FxEcho");
        std::vector<std::array<float, kN>> bus (12);
        std::vector<PluginRack::ChainRun> runs;
        for (int c = 0; c < 6; ++c)
        {
            rack.load (PluginRack::fxSlot (c, 0), effect (c < 4 ? "FxSlow" : "FxGain"), 44100, 4096, name);
            if (c % 2 == 0) rack.load (PluginRack::fxSlot (c, 1), effect (c == 0 ? "FxEcho" : "FxGain"), 44100, 4096, name);
            runs.push_back ({ c, bus[(size_t) c * 2].data(), bus[(size_t) c * 2 + 1].data() });
        }
        check (rack.remoteAt (PluginRack::fxSlot (0, 1)) == nullptr && rack.remoteAt (PluginRack::fxSlot (2, 1)) != nullptr, "effets separes et effet reste dans le moteur, melanges");
        double took = 0;
        const int big = 1024;                                // (un bloc plus long : 23 ms, pour les effets lents)
        std::vector<std::vector<float>> wide (12, std::vector<float> ((size_t) big));
        for (size_t c = 0; c < 6; ++c) runs[c] = { (int) c, wide[c * 2].data(), wide[c * 2 + 1].data() };
        for (int k = 0; k < 6; ++k)
        {
            for (auto& w : wide) std::fill (w.begin(), w.end(), 0.1f);
            const double from = fzproc::nowMs();
            { const PluginRack::Block b (rack); rack.processChains (runs.data(), 6, big); }
            took = fzproc::nowMs() - from;
            juce::Thread::sleep (5);
        }
        const auto end = [&] (int c) { return wide[(size_t) c * 2][(size_t) big - 1]; };
        check (near (end (1), 0.2f) && near (end (2), 0.4f) && near (end (4), 0.4f) && near (end (5), 0.2f) && end (0) > 0.2f, "6 chaines : chacune son resultat");
        check (took < 9, "4 effets de 3 ms : " + juce::String (took, 1) + " ms ensemble (12 l'un apres l'autre)");
        for (int c = 0; c < 6; ++c) { rack.clear (PluginRack::fxSlot (c, 0)); rack.clear (PluginRack::fxSlot (c, 1)); }
    }

    std::puts ("-- 9. Ouverture ratee");
    check (rack.replace (4, sound ("OpenFail"), 44100, 4096, name) == "no licence" && ! rack.has (4), "refus du plugin : sa raison");
    check (rack.replace (4, sound ("OpenCrash"), 44100, 4096, name) == "crashed while opening" && ! rack.has (4), "plante en s'ouvrant : le moteur continue");
    {
        RemotePlugin r (juce::PluginDescription {});
        r.openMs = 400;
        check (r.open (rack.separateProgram, sound ("OpenStuck"), 48000, 128) == "no answer while opening", "ne finit pas de s'ouvrir : abandonne");
    }
    std::puts ("-- 10. Ouvrir sans attendre (P3d)");
    {
        bool later = false;
        juce::String error;
        std::array<juce::String, 16> said;               // la reponse de chaque instrument
        const auto until = [&] (int want)                // la boucle principale : elle joue pendant l'ouverture ; le plus long tour
        {
            double longest = 0;
            int got = 0;
            for (double from = fzproc::nowMs(); got < want && fzproc::nowMs() - from < 15000;)
            {
                const double t0 = fzproc::nowMs();
                while (rack.takeOpened (slot, name, error, 44100, 4096)) { ++got; if (slot < 16) said[(size_t) slot] = error; }
                block();
                longest = std::max (longest, fzproc::nowMs() - t0);
                juce::Thread::sleep (2);
            }
            return got == want ? longest : 99999.0;
        };
        rack.load (6, sound ("Keys"), 44100, 4096, name);
        rack.noteOn (6, 60, 100, 0, 64);
        play (4);
        const auto oldPid = rack.remoteAt (6)->pid();
        double t0 = fzproc::nowMs();
        check (rack.openSoon (6, sound ("OpenSlow"), 44100, 4096, name, later).isEmpty() && later && fzproc::nowMs() - t0 < 50, "demande : rendue tout de suite");
        rack.setSync (6, false);
        rack.takeOpened (slot, name, error, 44100, 4096);
        play (4);
        check (rack.isOpening (6) && rack.remoteAt (6)->pid() == oldPid && near (level (6), 0.5f), "l'ancien joue pendant ce temps");
        const auto copy = dir.getChildFile ("copy.fzplugin");
        check (rack.save (6, copy) && copy.loadFileAsString() == sound ("OpenSlow").loadFileAsString(), "enregistrer pendant l'ouverture : son fichier");
        const double longest = until (1);
        check (longest < 100 && slot == 6 && error.isEmpty() && name == "OpenSlow" && ! rack.isOpening (6), "ouvert ; le moteur n'a jamais attendu plus de " + juce::String (longest, 1) + " ms");
        check (rack.remoteAt (6)->pid() != oldPid && ! rack.get (6)->head.on.load(), "remplace, avec son Sync eteint");
        t0 = fzproc::nowMs();
        for (int i = 7; i < 13; ++i) rack.openSoon (i, sound ("OpenSlow"), 44100, 4096, name, later);
        rack.cancelOpening (12);
        const double all5 = until (5);
        t0 = fzproc::nowMs() - t0;
        check (all5 < 100 && t0 < 2400 && ! rack.has (12), "cinq de 600 ms : quatre ensemble puis un (" + juce::String (t0, 0) + " ms) ; un annule");
        rack.openSoon (7, sound ("OpenCrash"), 44100, 4096, name, later);
        rack.openSoon (8, sound ("OpenFail"), 44100, 4096, name, later);
        rack.openSoon (9, sound ("OpenSlow"), 44100, 4096, name, later);
        rack.clear (9);
        until (2);
        check (said[7] == "crashed while opening" && said[8] == "no licence" && ! rack.has (7) && ! rack.has (8) && ! rack.has (9), "ratees : la raison, et l'emplacement se vide");
        check (rack.openSoon (7, sound ("Piano"), 44100, 4096, name, later).isEmpty() && ! later && rack.has (7), "garde dans le moteur : tout de suite");
        const int from = PluginRack::fxSlot (3, 0), to = PluginRack::fxSlot (3, 2);
        rack.openSoon (from, sound ("OpenSlow"), 44100, 4096, name, later);
        rack.moveFx (3, 0, 2);
        until (1);
        check (slot == to && rack.has (to) && ! rack.has (from), "effet deplace pendant son ouverture : il arrive a sa nouvelle place");
        for (int i = 6; i < 13; ++i) rack.clear (i);
        rack.clear (to);
    }

    std::puts ("-- 11. Muet, puis arrete (P3d) ; Crash Test");
    {
        bool stopped = false;
        rack.load (6, sound ("Keys"), 44100, 4096, name);
        auto* r = rack.remoteAt (6);
        r->hangMs = 300;
        r->hangOpenMs = 900;
        const auto pid = r->pid();
        const auto wait = [&] (int most) { const double t0 = fzproc::nowMs(); while (fzproc::nowMs() - t0 < most) { block(); if (rack.takeCrashed (slot, name, &stopped)) return fzproc::nowMs() - t0; juce::Thread::sleep (2); } return -1.0; };
        check (wait (500) < 0, "il repond : rien");
        kill (pid, SIGSTOP);
        juce::Thread::sleep (1200);                      // la boucle principale etait occupee ailleurs
        check (wait (150) < 0, "le compte part quand on regarde");
        const double took = wait (2000);
        check (took > 80 && took < 500 && slot == 6 && stopped && kill (pid, 0) != 0, "muet : arrete et signale comme bloque");
        check (rack.save (6, after) && stateOf (after).toString() == "start", "ses reglages restent");
        rack.load (6, sound ("Keys"), 44100, 4096, name);
        check (rack.crashNow (6) && wait (500) >= 0 && slot == 6 && ! stopped, "Crash Test : signale comme plante");
        rack.load (7, sound ("Piano"), 44100, 4096, name);
        check (! rack.crashNow (7) && ! rack.crashNow (6) && ! rack.crashNow (20), "refuse : dans le moteur, deja plante, vide");
        rack.clear (6); rack.clear (7);
    }
    std::puts ("-- 12. Copie automatique, sans attendre (P3e)");
    {
        bool ok = false, open = false;
        juce::File file;
        const auto copy = dir.getChildFile ("copies").getChildFile ("1.fzplugin");
        double longest = 0;
        const auto wait = [&] (auto done) { for (const double t0 = fzproc::nowMs(); fzproc::nowMs() - t0 < 6000;) { const double t = fzproc::nowMs(); block(); rack.takeCrashed (slot, name); const bool now = done(); longest = std::max (longest, fzproc::nowMs() - t); if (now) return true; juce::Thread::sleep (2); } return false; };
        const auto copied = [&] { return rack.takeCopied (slot, file, ok); };
        rack.load (6, sound ("Keys"), 44100, 4096, name);
        rack.setParam (6, 0, 0.25f);
        check (rack.copySoon (6, copy) && ! rack.copySoon (6, copy), "demandee ; pas deux a la fois");
        check (wait (copied) && ok && slot == 6 && file == copy && stateOf (copy).toString() == "rate 44100 gain 0.25 start", "ecrite, avec ses reglages du moment");
        check (juce::XmlDocument::parse (copy)->getChildByName ("PLUGIN") != nullptr && ! copied(), "un vrai fichier de son, signale une fois");
        rack.setParam (6, 0, 0.75f);
        rack.copySoon (6, copy);
        check (rack.save (6, after) && stateOf (after).toString().contains ("0.75") && wait (copied) && ok, "enregistrer pendant une copie : les deux arrivent");
        rack.load (7, sound ("Keys", "stuck"), 44100, 4096, name);
        rack.remoteAt (7)->hangMs = 500;                 // (sa copie prend 3 s)
        rack.noteOn (6, 60, 100, 0, 64);
        rack.noteOn (7, 60, 100, 0, 64);
        longest = 0;
        check (rack.copySoon (7, copy) && wait (copied) && ok && slot == 7, "un plugin qui met 3 s : elle arrive");
        check (longest < 100 && near (level (6), 0.375f) && near (level (7), 0.5f), "le moteur n'a jamais attendu plus de " + juce::String (longest, 1) + " ms, et tout joue");
        rack.copySoon (7, copy);
        rack.crashNow (7);
        check (wait (copied) && ! ok && slot == 7, "plante pendant sa copie : dit que non");
        check (! rack.copySoon (7, copy) && ! rack.copySoon (3, copy) && ! rack.copySoon (20, copy) && ! rack.copySoon (-1, copy), "refuse : plante, dans le moteur, vide");
        const auto window = [&] { return rack.takeWindow (slot, open); };
        check (! window(), "aucune fenetre");
        rack.openEditor (6, "A-07");
        check (wait (window) && slot == 6 && open, "fenetre ouverte : signalee");
        rack.closeEditor (6);
        check (wait (window) && slot == 6 && ! open && ! window(), "fermee : signalee");
        check (rack.openSoon (7, copy, 44100, 4096, name, ok).isEmpty() && ok, "relance avec la copie");
        juce::String error;
        check (wait ([&] { return rack.takeOpened (slot, name, error, 44100, 4096); }) && error.isEmpty(), "ouvert");
        rack.clear (6); rack.clear (7);
    }
    std::puts ("-- 13. Fenetres gardees pretes (W1)");
    {
        bool open = false;
        const auto turn = [&] (int ms) { for (const double t0 = fzproc::nowMs(); fzproc::nowMs() - t0 < ms;) { block(); juce::MessageManager::getInstance()->runDispatchLoopUntil (5); rack.trimWindows(); while (rack.takeWindow (slot, open)) {} } };
        const auto until = [&] (auto done) { for (const double t0 = fzproc::nowMs(); fzproc::nowMs() - t0 < 5000; turn (10)) if (done()) return true; return false; };
        // un son : « Piano » est dans le moteur, « Keys » a son processus
        const auto cross = [&] (int i) { if (rack.remoteAt (i)) { rack.noteOn (i, 3, 100, 0, 64); } else rack.dismissEditor (i); };
        for (const char* kind : { "Piano", "Keys" })
        {
            const juce::String who (kind);
            for (int i = 6; i < 12; ++i) rack.load (i, sound (kind), 44100, 4096, name);
            rack.setWindowRules (0, {});
            rack.openEditor (6, "A-07");
            check (until ([&] { return rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6); }), who + " : fenetre ouverte");
            cross (6);
            check (until ([&] { return ! (rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6)); }) && ! rack.editorIsKept (6), "option eteinte : la croix la detruit, comme avant");
            rack.setWindowRules (4, {});
            for (int i = 6; i < 12; ++i)
            {
                rack.openEditor (i, "son");
                until ([&] { return rack.remoteAt (i) ? rack.remoteAt (i)->windowOpen() : rack.editorIsOpen (i); });
                if (i == 6 && ! rack.remoteAt (6)) rack.windowAtForTest (6).setTopLeftPosition (33, 44);
                cross (i);
                until ([&] { return rack.editorIsKept (i); });
            }
            turn (100);
            check (rack.keptWindows() == 4 && ! rack.editorIsKept (6) && ! rack.editorIsKept (7) && rack.editorIsKept (8) && rack.editorIsKept (11), "6 fermees : les 4 dernieres sont gardees");
            if (! rack.remoteAt (8)) rack.windowAtForTest (8).setTopLeftPosition (33, 44);
            rack.openEditor (8, "son 9");
            check (until ([&] { return rack.remoteAt (8) ? rack.remoteAt (8)->windowOpen() : rack.editorIsOpen (8); }) && rack.keptWindows() == 3, "rouverte : elle revient");
            if (! rack.remoteAt (8))
                check (rack.windowAtForTest (8).getX() == 33 && rack.windowAtForTest (8).getName().startsWith ("son 9 - "), "a sa place, avec son titre");
            cross (8);
            until ([&] { return rack.editorIsKept (8); });
            rack.openEditor (6, "son"); until ([&] { return rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6); }); cross (6);
            until ([&] { return rack.editorIsKept (6); });
            turn (100);
            check (rack.keptWindows() == 4 && rack.editorIsKept (8) && ! rack.editorIsKept (9), "une de plus : la moins recente (pas celle qui vient de servir) est detruite");
            rack.clear (11);
            check (rack.keptWindows() == 3, "plugin retire : sa fenetre aussi");
            rack.setWindowRules (4, { "Fake|" + who });
            check (until ([&] { return rack.keptWindows() == 0; }), "exception : detruites tout de suite");
            rack.openEditor (6, "son"); until ([&] { return rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6); }); cross (6);
            check (until ([&] { return ! (rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6)); }) && ! rack.editorIsKept (6), "et la croix la detruit");
            rack.setWindowRules (4, { "Autre" });
            rack.openEditor (6, "son"); until ([&] { return rack.remoteAt (6) ? rack.remoteAt (6)->windowOpen() : rack.editorIsOpen (6); }); cross (6);
            check (until ([&] { return rack.editorIsKept (6); }), "exception enlevee : gardee");
            rack.setWindowRules (0, {});
            check (until ([&] { return rack.keptWindows() == 0; }), "option eteinte : tout est libere");
            for (int i = 6; i < 12; ++i) rack.clear (i);
        }
        // un effet deplace emporte sa fenetre : la croix ferme la bonne
        rack.setWindowRules (0, {});
        const int one = PluginRack::fxSlot (0, 0), two = PluginRack::fxSlot (0, 1);
        rack.load (one, sound ("Piano"), 44100, 4096, name);
        rack.load (two, sound ("Piano"), 44100, 4096, name);
        rack.openEditor (one, "FX 1");
        rack.moveFx (0, 0, 1);
        rack.windowAtForTest (two).closeButtonPressed();
        check (until ([&] { return ! rack.editorIsOpen (two); }), "effet deplace, fenetre ouverte : la croix marche");
        rack.clear (one); rack.clear (two);
    }
    rack.load (5, sound ("Keys", "stuck"), 44100, 4096, name);
    rack.remoteAt (5)->saveMs = 200;
    check (! rack.save (5, after), "ne repond pas : l'enregistrement le dit (pas de vieux reglages en silence)");
    const double t = fzproc::nowMs();
    for (int k = 0; k < 20; ++k) rack.paramInfo (5, 0, info);
    check (fzproc::nowMs() - t < 400, "et on ne l'attend plus a chaque question");
    std::vector<pid_t> all;
    for (int i : { 0, 1, 5 }) all.push_back (rack.remoteAt (i)->pid());
    rackOwner.reset();
    check (std::all_of (all.begin(), all.end(), [] (pid_t p) { return kill (p, 0) != 0; }), "fin : aucun processus ne reste");
    dir.deleteRecursively();
    std::printf ("remote_plugin_tests : %d echec(s)\n", bad);
    return bad == 0 ? 0 : 1;
}
