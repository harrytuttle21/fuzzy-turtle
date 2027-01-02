// Fuzzy Quick Audio Editor — des faux plugins, pour les tests : ils s'ouvrent comme des vrais, dans leur processus ou dans l'appli.
// Compile dans editor_test, et dans un petit programme de test qui remplace fuzzy_plugin_helper. Licence : GPLv3.
#include <juce_audio_processors/juce_audio_processors.h>

#include <csignal>

namespace audio
{
extern std::function<void (juce::AudioPluginFormatManager&)> extraFormats;
int pluginHelper (int, char**);
}

namespace
{
// Gain : son x 2 x Gain. Late : 300 echantillons de retard, annonces. Echo : se repete toutes les 4800. Beat : tempo / 1000 et place.
// Bomb : plante si le son depasse 0,9. Mono : une seule sortie. Broken : rend autre chose qu'un nombre
struct Fake : juce::AudioPluginInstance
{
    struct Knob : HostedParameter
    {
        Knob (juce::String n, float x, int s = 0) : name (std::move (n)), v (x), steps (s) {}
        juce::String name;
        std::atomic<float> v;
        int steps;
        float getValue() const override { return v.load(); }
        void setValue (float x) override { v.store (x); }
        float getDefaultValue() const override { return 1; }
        juce::String getName (int) const override { return name; }
        juce::String getLabel() const override { return {}; }
        juce::String getText (float x, int) const override { return steps == 2 ? juce::String (x >= 0.5f ? "On" : "Off") : juce::String (juce::roundToInt (x * 100)) + " %"; }
        float getValueForText (const juce::String&) const override { return 0; }
        juce::String getParameterID() const override { return name; }
        int getNumSteps() const override { return steps == 2 ? 2 : juce::AudioProcessor::getDefaultNumParameterSteps(); }
        bool isDiscrete() const override { return steps == 2; }
        bool isBoolean() const override { return steps == 2; }
    };
    static BusesProperties shape (const juce::String& n)
    {
        const auto s = n == "Mono" ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        return BusesProperties().withInput ("In", s).withOutput ("Out", s);
    }
    explicit Fake (const juce::String& n) : juce::AudioPluginInstance (shape (n)), title (n)
    {
        addHostedParameter (std::make_unique<Knob> ("Gain", 0.5f));
        addHostedParameter (std::make_unique<Knob> ("Warm", 1.0f, 2));
        for (int i = 3; i <= 10; ++i) addHostedParameter (std::make_unique<Knob> ("Knob " + juce::String (i), 0.3f));
        if (n == "Late") setLatencySamples (300);
    }
    juce::String title;
    std::vector<float> line[2];
    size_t at = 0;
    void prepareToPlay (double, int) override { reset(); }
    void reset() override { for (auto& l : line) l.assign (title == "Late" ? 300 : 4800, 0.0f); at = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& a, juce::MidiBuffer&) override
    {
        const float g = getParameters()[0]->getValue();
        const int channels = std::min (2, a.getNumChannels());
        if (title == "Bomb" && a.getMagnitude (0, a.getNumSamples()) > 0.9f) raise (SIGKILL);
        if (title == "Beat")
        {
            const auto p = getPlayHead() != nullptr ? getPlayHead()->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
            for (int i = 0; i < a.getNumSamples(); ++i)
            {
                a.setSample (0, i, p ? (float) p->getBpm().orFallback (0) / 1000 : 0.0f);
                a.setSample (1, i, p ? (float) p->getPpqPosition().orFallback (0) / 100 : 0.0f);
            }
            return;
        }
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            for (int c = 0; c < channels; ++c)
            {
                float& x = a.getWritePointer (c)[i];
                auto& l = line[c];
                if (title == "Late") { const float old = l[at]; l[at] = x; x = old; }
                else if (title == "Echo") { x += l[at] * 0.5f; l[at] = x; }
                else if (title == "Broken") x = std::numeric_limits<float>::quiet_NaN();
                else x *= 2 * g;
            }
            at = (at + 1) % line[0].size();
        }
    }
    void getStateInformation (juce::MemoryBlock& b) override { const auto t = juce::String (getParameters()[0]->getValue(), 3); b.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
    void setStateInformation (const void* d, int n) override { getParameters()[0]->setValue (juce::String::fromUTF8 (static_cast<const char*> (d), n).getFloatValue()); }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = title; d.pluginFormatName = "Fake"; }
    const juce::String getName() const override { return title; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
};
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
        if (d.name == "Slow") juce::Thread::sleep (600);
        if (juce::File::isAbsolutePath (d.fileOrIdentifier) && ! juce::File (d.fileOrIdentifier).exists()) { done (nullptr, "no such file"); return; }
        if (d.name == "Locked") { done (nullptr, "no licence"); return; }
        done (std::make_unique<Fake> (d.name), {});
    }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }
};
}

void fakePlugins() { audio::extraFormats = [] (juce::AudioPluginFormatManager& f) { f.addFormat (std::make_unique<FakeFormat>()); }; }
