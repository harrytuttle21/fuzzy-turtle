// V6z (19/12) : parametres des plugins pour la Maschine : lire (nom, valeur, texte, crans), changer, et savoir
// lequel a ete touche dans la fenetre du plugin (LEARN), sans compter les changements venus de la Maschine.
// cmake -DFUZZY_ENGINE_TESTS=ON ; plugin_params_tests
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#define private public
#include "../plugin_host.h"
#undef private

// Les plugins de JUCE n'acceptent que des « HostedParameter » : un parametre simple, continu ou a crans
struct FakeParam : juce::AudioPluginInstance::HostedParameter
{
    FakeParam (juce::String n, int s, float v, juce::StringArray c = {}) : name (std::move (n)), steps (s), value (v), choices (std::move (c)) {}
    juce::String name;
    int steps;                                        // 0 : continu
    float value;
    juce::StringArray choices;
    float getValue() const override { return value; }
    void setValue (float v) override { value = v; }
    float getDefaultValue() const override { return 0; }
    juce::String getName (int) const override { return name; }
    juce::String getLabel() const override { return {}; }
    float getValueForText (const juce::String&) const override { return 0; }
    juce::String getParameterID() const override { return name; }
    int getNumSteps() const override { return steps > 0 ? steps : juce::AudioProcessor::getDefaultNumParameterSteps(); }
    bool isDiscrete() const override { return steps > 0; }
    bool isBoolean() const override { return steps == 2 && choices.isEmpty(); }
    int index() const { return juce::roundToInt (value * (float) (steps - 1)); }
    juce::String getText (float v, int) const override
    {
        if (steps == 0) return juce::String (juce::roundToInt (v * 100)) + " %";
        const int k = juce::roundToInt (v * (float) (steps - 1));
        return choices.isEmpty() ? (k ? "On" : "Off") : choices[k];
    }
};

class FakeSynth : public juce::AudioPluginInstance
{
public:
    FakeSynth() : juce::AudioPluginInstance (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        auto c = std::make_unique<FakeParam> ("Cutoff", 0, 0.5f);
        auto w = std::make_unique<FakeParam> ("Wave", 3, 0.0f, juce::StringArray { "Sine", "Saw", "Square" });
        auto o = std::make_unique<FakeParam> ("Chorus", 2, 0.0f);
        cutoff = c.get();
        wave = w.get();
        on = o.get();
        addHostedParameter (std::move (c));
        addHostedParameter (std::move (w));
        addHostedParameter (std::move (o));
    }
    FakeParam* cutoff;
    FakeParam* wave;
    FakeParam* on;
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer&) override { a.clear(); }
    const juce::String getName() const override { return "FakeSynth"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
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
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "FakeSynth"; }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    int failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { failures += ! ok; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8()); };
    auto rack = std::make_unique<PluginRack>();
    const int slot = PluginRack::slotOf (0, 2, 5), fx = PluginRack::slotOf (1, PluginRack::kMasterChain, 1);
    check (slot == 2 * 16 + 4 && fx == PluginRack::fxSlot (16, 1), "adresses : instrument C 05, effet MASTER 2");
    int kind = -1, a = -1, b = -1;
    PluginRack::whereIs (fx, kind, a, b);
    check (kind == 1 && a == 16 && b == 1, "et dans l'autre sens");
    check (PluginRack::slotOf (0, 2, 0) == -1 && PluginRack::slotOf (1, 999, 0) == -1, "adresses fausses : -1");
    check (rack->paramCount (slot) == -1, "pas de plugin : -1");

    auto made = std::make_unique<PluginSlot>();
    auto* synth = new FakeSynth();
    made->plugin.reset (synth);
    made->buffer.setSize (2, 512);
    PluginRack::watch (*made);
    rack->swap (slot, std::move (made));
    check (rack->paramCount (slot) == 3, "3 parametres");
    PluginRack::ParamInfo info;
    check (rack->paramInfo (slot, 0, info) && info.name == "Cutoff" && info.steps == 0 && std::abs (info.value - 0.5f) < 0.001f, "Cutoff : continu, 0.5 (" + info.text + ")");
    rack->paramInfo (slot, 0, info);
    check (info.text == "50 %", "texte affiche du Cutoff : " + info.text);
    check (rack->paramInfo (slot, 1, info) && info.name == "Wave" && info.steps == 3 && info.text == "Sine", "Wave : 3 crans, Sine");
    check (rack->paramInfo (slot, 2, info) && info.steps == 2, "Chorus : marche / arret (2 crans)");
    check (! rack->paramInfo (slot, 3, info), "pas de 4e parametre");

    int s = -1, i = -1;
    check (rack->setParam (slot, 1, 0.5f) && synth->wave->index() == 1, "changer Wave depuis la Maschine : Saw");
    check (! rack->takeTouched (s, i), "ce changement n'est pas un « touche »");
    synth->cutoff->setValueNotifyingHost (0.8f);     // bouton tourne dans la fenetre du plugin
    check (rack->takeTouched (s, i) && s == slot && i == 0, "Cutoff touche dans la fenetre : signale");
    check (! rack->takeTouched (s, i), "une seule fois");
    synth->on->beginChangeGesture();                 // un clic dans la fenetre
    synth->on->endChangeGesture();
    check (rack->takeTouched (s, i) && i == 2, "clic sur Chorus : signale");
    synth->wave->setValueNotifyingHost (1.0f);       // meme parametre que la Maschine, dans les 500 ms : ignore
    check (! rack->takeTouched (s, i), "meme parametre juste apres la Maschine : ignore");

    rack.reset();
    std::printf ("%d echec(s)\n", failures);
    return failures != 0;
}
