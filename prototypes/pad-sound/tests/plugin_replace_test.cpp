// RC4b3 : un plugin qui ne s'ouvre pas ne laisse pas l'ancien plugin de l'emplacement en place
// (il jouait, et l'enregistrement du projet ecrivait SES reglages dans le fichier du plugin absent).
// cmake -DFUZZY_ENGINE_TESTS=ON ; plugin_replace_tests
#include <algorithm>
#include <array>
#include <atomic>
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

class FakeSynth : public juce::AudioPluginInstance
{
public:
    FakeSynth() : juce::AudioPluginInstance (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    std::set<int> sounding;                           // notes qui sonnent
    int allSoundOff = 0, allNotesOff = 0, sustainOff = 0;

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) sounding.insert (msg.getNoteNumber());
            else if (msg.isNoteOff()) sounding.erase (msg.getNoteNumber());
            else if (msg.isAllSoundOff()) { ++allSoundOff; sounding.clear(); }   // CC 120 : respecte
            else if (msg.isAllNotesOff()) ++allNotesOff;                          // CC 123 : ignore
            else if (msg.isSustainPedalOff()) ++sustainOff;
        }
        for (int c = 0; c < audio.getNumChannels(); ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample (c, i, sounding.empty() ? 0.0f : 0.2f);
    }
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
    const auto check = [&] (bool ok, const char* what) { failures += ! ok; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what); };
    auto rack = std::make_unique<PluginRack>();
    const juce::File f = juce::File::createTempFile (".fzplugin");
    f.replaceWithText ("<FUZZYPLUGIN name=\"Absent\"><PLUGIN name=\"Absent\" format=\"VST3\" file=\"/none/Absent.vst3\" uniqueId=\"1\" uid=\"1\"/>"
                       "<STATE>absent</STATE></FUZZYPLUGIN>");
    const auto before = f.loadFileAsString();
    for (int slot : { 4, PluginRack::fxSlot (0, 1) })   // instrument, effet
    {
        auto s = std::make_unique<PluginSlot>();
        s->plugin = std::make_unique<FakeSynth>();
        s->description.name = "OldProject";
        s->buffer.setSize (2, 4096);
        rack->swap (slot, std::move (s));
        juce::String name;
        check (rack->replace (slot, f, 48000, 512, name).isNotEmpty(), "le plugin absent donne une erreur");
        check (! rack->has (slot), "l'emplacement est vide");
        check (! rack->save (slot, f), "enregistrer : refuse");
        check (f.loadFileAsString() == before, "le fichier du plugin absent est intact");
    }
    f.deleteFile();
    rack.reset();
    std::printf ("%d echec(s)\n", failures);
    return failures != 0;
}
