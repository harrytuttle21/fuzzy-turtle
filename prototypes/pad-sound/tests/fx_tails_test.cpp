// V6u : test du moteur sans carte son : FX tails (queue des effets coupes).
// V6w1 : + lecture des positions du Multi (float32 + reste), voir la fin de main.
// Un faux effet « echo » (repetition toutes les 50 ms, chaque fois moitie moins fort) est pose dans la
// chaine du groupe A ; on le coupe (bypass, bouton FX) et on regarde ce qui sort ensuite.
// cmake -DFUZZY_ENGINE_TESTS=ON ; build/fx_tails_tests_artefacts/.../fx_tails_tests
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
void check (bool ok, const char* what)
{
    ++checks;
    failures += ok ? 0 : 1;
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what);
}

// Faux effet : sortie = entree + echo (50 ms, retour 0,5) ; ou gain x 2 (pour la chaine a 2 effets)
class FakeFx : public juce::AudioPluginInstance
{
public:
    explicit FakeFx (bool echoMode) : juce::AudioPluginInstance (BusesProperties()
        .withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())),
        echo (echoMode) {}
    bool echo;
    std::vector<float> line = std::vector<float> (2400);   // 50 ms a 48 kHz
    size_t pos = 0;
    int calls = 0;

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override
    {
        ++calls;
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const float in = audio.getSample (0, i);
            float out = in * 2.0f;
            if (echo)
            {
                const float delayed = line[pos];
                line[pos] = in + 0.5f * delayed;
                pos = (pos + 1) % line.size();
                out = in + delayed;
            }
            for (int c = 0; c < audio.getNumChannels(); ++c)
                audio.setSample (c, i, out);
        }
    }
    const juce::String getName() const override { return "FakeFx"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "FakeFx"; }
};

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    static constexpr int kChain = 0, kN = 256;       // chaine du groupe A ; blocs de 256
    std::vector<float> L = std::vector<float> (kN), R = std::vector<float> (kN);
    FakeFx* put (int k, bool echo)
    {
        auto slot = std::make_unique<PluginSlot>();
        auto fx = std::make_unique<FakeFx> (echo);
        FakeFx* raw = fx.get();
        slot->plugin = std::move (fx);
        slot->buffer.setSize (2, 4096);
        slot->rate = 48000;
        rack.swap (PluginRack::fxSlot (kChain, k), std::move (slot));
        return raw;
    }
    int slot (int k = 0) const { return PluginRack::fxSlot (kChain, k); }
    // un bloc comme le moteur : la chaine ne passe dans ses effets que si elle est active
    float block (float in)
    {
        std::fill (L.begin(), L.end(), in);
        std::fill (R.begin(), R.end(), in);
        if (rack.chainActive (kChain))
            rack.processChain (kChain, L.data(), R.data(), kN);
        float m = 0;
        for (float v : L) m = std::max (m, std::abs (v));
        return m;
    }
    float blocks (int n, float in) { float m = 0; for (int i = 0; i < n; ++i) m = std::max (m, block (in)); return m; }
    void fill() { blocks (20, 0.5f); }               // son continu : l'echo a de quoi repeter
};

} // namespace

int main()
{
    std::printf ("fx_tails_test\n");
    {
        std::printf ("\n-- Ring out (par defaut) : bypass, la queue de l'echo continue\n");
        Bench b;
        b.put (0, true);
        check (b.rack.fxTailsOn(), "reglage de depart : Ring out");
        b.fill();
        b.rack.setBypass (b.slot(), true);
        check (b.blocks (10, 0.0f) > 0.05f, "apres le bypass, entree silencieuse : l'echo s'entend encore");
        check (std::abs (b.block (0.1f) - 0.1f) > 0.001f, "le son qui arrive passe sans effet, la queue s'y ajoute");
        bool ended = false;
        int n = 0;
        for (; n < 48000 * 5 / Bench::kN && ! ended; ++n)
        {
            b.block (0.0f);
            ended = ! b.rack.chainActive (Bench::kChain);
        }
        check (ended, "la queue s'arrete toute seule au silence");
        check (n * Bench::kN < 48000 * 3, "... en moins de 3 s (pas les 20 s maximum)");
        check (std::abs (b.block (0.1f) - 0.1f) < 1e-6f, "ensuite : le son passe tel quel (effet saute)");
    }
    {
        std::printf ("\n-- Cut : comme avant, coupe net\n");
        Bench b;
        b.put (0, true);
        b.eng.setFxTails (false);
        b.fill();
        b.rack.setBypass (b.slot(), true);
        check (b.blocks (5, 0.0f) == 0.0f, "apres le bypass : silence tout de suite");
        b.eng.setFxTails (true);                     // repasser en Ring out ne reveille pas une vieille queue
        check (b.blocks (5, 0.0f) == 0.0f, "Ring out remis plus tard : pas de queue ancienne");
    }
    {
        std::printf ("\n-- bouton FX (toute la chaine coupee) : meme queue\n");
        Bench b;
        b.put (0, true);
        b.fill();
        b.rack.setChainOff (Bench::kChain, true);
        check (b.blocks (10, 0.0f) > 0.05f, "chaine coupee : l'echo s'entend encore");
        b.blocks (48000 * 3 / Bench::kN, 0.0f);
        check (! b.rack.chainActive (Bench::kChain), "puis la chaine s'arrete");
    }
    {
        std::printf ("\n-- rallumer pendant la queue : l'effet reprend sans coupure\n");
        Bench b;
        FakeFx* fx = b.put (0, true);
        b.fill();
        b.rack.setBypass (b.slot(), true);
        b.blocks (3, 0.0f);
        b.rack.setBypass (b.slot(), false);
        const int before = fx->calls;
        check (b.block (0.0f) > 0.05f, "rallume : la queue de l'echo continue (pas remis a zero)");
        check (fx->calls == before + 1, "l'effet tourne normalement (un passage par bloc)");
        check (b.rack.tailLeft[(size_t) b.slot()] == 0, "plus de queue en cours");
    }
    {
        std::printf ("\n-- Panic (Shift + MUTE) coupe les queues ; passer en Cut aussi\n");
        Bench b;
        b.put (0, true);
        b.fill();
        b.rack.setBypass (b.slot(), true);
        b.block (0.0f);
        b.rack.panic();
        check (b.blocks (3, 0.0f) == 0.0f, "apres Panic : silence");
        Bench c;
        c.put (0, true);
        c.fill();
        c.rack.setBypass (c.slot(), true);
        c.block (0.0f);
        c.eng.setFxTails (false);
        check (c.blocks (3, 0.0f) == 0.0f, "passer en Cut pendant la queue : silence");
    }
    {
        std::printf ("\n-- retirer l'effet : coupe net\n");
        Bench b;
        b.put (0, true);
        b.fill();
        b.rack.swap (b.slot(), nullptr);
        check (b.blocks (3, 0.0f) == 0.0f, "effet retire : pas de queue");
    }
    {
        std::printf ("\n-- 2 effets : la queue du 1er (coupe) passe dans le 2e (allume, gain x 2)\n");
        Bench b;
        b.put (0, true);
        b.put (1, false);
        b.fill();
        b.rack.setBypass (b.slot (0), true);
        b.block (0.0f);
        // queue seule (entree 0) : ce qui sort est la queue x 2 ; on compare avec la meme scene sans le 2e
        Bench c;
        c.put (0, true);
        c.fill();
        c.rack.setBypass (c.slot (0), true);
        c.block (0.0f);
        const float two = b.blocks (4, 0.0f), one = c.blocks (4, 0.0f);
        check (one > 0.01f && std::abs (two - 2.0f * one) < 0.01f, "la queue passe dans l'effet suivant");
    }
    {
        // V6w1 (12/12) : ce test voit l'interieur du moteur (private public) ; on y verifie aussi la
        // lecture des messages du Multi. Les temps arrivent en float32 + un reste : la somme est exacte.
        std::printf ("\n-- V6w1 : positions du Multi precises (float32 + reste)\n");
        EventQueue q; SampleBank bank; PluginRack rack; Engine eng (q, bank, rack);
        Requests requests;
        MidiBridge midi ([] (const juce::OSCMessage&) {});
        OscInput osc (q, requests, midi, eng);
        const double start = 1234.567891, fileIn = 61.000123, keep = 95.25, fadeIn = 0.125, fadeOut = 2.0000042;
        const auto f = [] (double t) { return (float) t; };
        const auto r = [] (double t) { return (float) (t - (double) (float) t); };
        juce::OSCMessage spot ("/fuzzy/proto/clip/spot");
        spot.addInt32 (3); spot.addInt32 (1); spot.addInt32 (-1);
        for (double t : { start, fileIn, keep, fadeIn, fadeOut }) spot.addFloat32 (f (t));
        for (double t : { start, fileIn, keep, fadeIn, fadeOut }) spot.addFloat32 (r (t));
        osc.oscMessageReceived (spot);
        const auto near = [] (double a, double b) { return std::abs (a - b) < 1e-9; };
        check (near (eng.spotStart[3][1].load(), start) && near (eng.spotIn[3][1].load(), fileIn)
                   && near (eng.spotKeep[3][1].load(), keep) && near (eng.spotFadeIn[3][1].load(), fadeIn)
                   && near (eng.spotFadeOut[3][1].load(), fadeOut),
               "clip/spot : debut, entree, duree, fondus exacts (1 ns)");
        juce::OSCMessage old ("/fuzzy/proto/clip/spot");   // ancienne appli : sans les restes
        old.addInt32 (3); old.addInt32 (2); old.addInt32 (-1);
        for (double t : { start, fileIn, keep, fadeIn, fadeOut }) old.addFloat32 (f (t));
        osc.oscMessageReceived (old);
        check (eng.spotStart[3][2].load() == (double) f (start) && std::abs (eng.spotStart[3][2].load() - start) > 1e-5,
               "ancienne appli (sans restes) : lue comme avant (float32)");
        juce::OSCMessage play ("/fuzzy/proto/clip/play");
        play.addFloat32 (f (start)); play.addFloat32 (r (start));
        osc.oscMessageReceived (play);
        check (near (eng.clipPos.load(), start), "clip/play : position exacte");
        juce::OSCMessage loop ("/fuzzy/proto/clip/loop");
        loop.addFloat32 (f (600.000021)); loop.addFloat32 (f (1199.999987));
        loop.addFloat32 (r (600.000021)); loop.addFloat32 (r (1199.999987));
        osc.oscMessageReceived (loop);
        check (near (eng.clipLoopFrom.load(), 600.000021) && near (eng.clipLoopTo.load(), 1199.999987),
               "clip/loop : debut et fin exacts");
    }
    std::printf ("\n%d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
