// Test du moteur sans carte son : Shift + MUTE (panic) et coupures sur un son plugin.
// Un faux plugin garde les notes qui sonnent ; comme beaucoup de vrais plugins, il IGNORE
// le message « All Notes Off » (CC 123) : seules les vraies fins de note l'arretent.
// cmake -DFUZZY_ENGINE_TESTS=ON ; build/panic_tests_artefacts/.../panic_tests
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

struct Bench
{
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng { q, bank, rack };
    FakeSynth* synth = nullptr;
    std::vector<float> L = std::vector<float> (256), R = std::vector<float> (256);
    static constexpr int kGroup = 0, kPad = 5;       // son A 05
    Bench()
    {
        auto slot = std::make_unique<PluginSlot>();
        auto fake = std::make_unique<FakeSynth>();
        synth = fake.get();
        slot->plugin = std::move (fake);
        slot->buffer.setSize (2, 4096);
        rack.swap (kGroup * 16 + kPad - 1, std::move (slot));
    }
    void render (int blocks = 2)
    {
        float* outs[2] { L.data(), R.data() };
        juce::AudioIODeviceCallbackContext ctx {};
        for (int b = 0; b < blocks; ++b)
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, 256, ctx);
    }
    void note (int n, int gateMs)                     // gateMs > 0 : note du pattern ; 0 : pad tenu
    {
        PadEvent e { kPad, 100, n, 0 };
        e.tag = kGroup; e.mode = 1; e.gateMs = gateMs;
        q.push (e);
    }
    void panic() { q.push ({ kPanic, 0, -1, juce::Time::getHighResolutionTicks() }); }
    float level() const { float m = 0; for (float v : L) m = std::max (m, std::abs (v)); return m; }
    void cut() { PadEvent e { kPad, 0, -1, 0 }; e.tag = kGroup; e.cut = true; q.push (e); }
};

} // namespace

int main()
{
    std::printf ("plugin_panic_test\n");
    {
        std::printf ("\n-- note du pattern (Song en lecture), puis Shift + MUTE\n");
        Bench b;
        b.note (60, 4000);                            // note de 4 s, fin programmee
        b.render();
        check (b.synth->sounding.count (60) == 1, "la note du pattern sonne");
        b.panic();
        b.render();
        check (b.synth->sounding.empty(), "apres Shift + MUTE : plus aucune note");
        check (b.synth->allSoundOff >= 1, "le plugin a recu All Sound Off (CC 120)");
        check (b.synth->sustainOff >= 1, "le plugin a recu pedale relachee (CC 64 = 0)");
    }
    {
        std::printf ("\n-- pad tenu (sans duree), puis Shift + MUTE\n");
        Bench b;
        b.note (64, 0);
        b.note (67, 0);
        b.render();
        check (b.synth->sounding.size() == 2, "deux notes tenues sonnent");
        b.panic();
        b.render();
        check (b.synth->sounding.empty(), "apres Shift + MUTE : plus aucune note");
    }
    {
        std::printf ("\n-- coupure par un autre pad (Cuts) : fins de note, sans All Sound Off\n");
        Bench b;
        b.note (62, 4000);
        b.render();
        b.cut();
        b.render();
        b.synth->allSoundOff = 0;
        // (All Sound Off ne sert qu'au panic ; une coupure envoie de vraies fins de note)
        check (b.synth->sounding.empty(), "apres la coupure : plus aucune note");
    }
    {
        std::printf ("\n-- apres Shift + MUTE, une nouvelle note joue normalement\n");
        Bench b;
        b.note (60, 4000);
        b.render();
        b.panic();
        b.render();
        b.note (72, 200);
        b.render();
        check (b.synth->sounding.count (72) == 1, "nouvelle note jouee");
    }
    {
        std::printf ("\n-- volume d'un son plugin (le faux plugin ignore la force de frappe)\n");
        Bench b;
        b.note (60, 0);
        b.render (4);
        const float full = b.level();
        check (full > 0.1f, "le son plugin sonne");
        // l'appli envoie le volume du son (x groupe x master) en pour mille : 500 = moitie
        b.eng.setSoundVolume (Bench::kGroup * 16 + Bench::kPad - 1, 0.5f);
        b.render (2);                                 // le volume glisse sur un bloc (pas de clic)
        const float half = b.level();
        check (std::abs (half - full * 0.5f) < 0.02f, "volume 50 % : niveau divise par 2 (note deja en cours)");
        b.eng.setSoundVolume (Bench::kGroup * 16 + Bench::kPad - 1, 0.0f);
        b.render (2);
        check (b.level() < 0.001f, "volume 0 : silence");
    }
    {
        std::printf ("\n-- 08/12 option B : volume d'un son de synthese / sample (meme reglage)\n");
        auto synthLevel = [] (float volBefore, float volAfter)
        {
            Bench b;
            const int slot = Bench::kGroup * 16 + 6 - 1;           // son A 06 : sans sample = synthese
            b.eng.setSoundVolume (slot, volBefore);
            PadEvent e { 6, 100, 60, 0 };
            e.tag = Bench::kGroup;
            b.q.push (e);
            b.render (2);
            b.eng.setSoundVolume (slot, volAfter);
            b.render (2);
            return b.level();
        };
        const float full = synthLevel (1.0f, 1.0f);
        check (full > 0.01f, "le son de synthese sonne");
        check (std::abs (synthLevel (0.5f, 0.5f) / full - 0.5f) < 0.02f, "volume 50 % : niveau divise par 2");
        check (std::abs (synthLevel (1.0f, 0.5f) / full - 0.5f) < 0.02f, "volume baisse pendant la note : elle baisse aussi");
        check (synthLevel (1.0f, 0.0f) < 0.0001f, "volume 0 : silence");
    }
    {
        std::printf ("\n-- lot 3 : pan d'une piste du Multi (bloc audio, apres les effets)\n");
        // un fichier de 2 s, son constant 0,5 sur les deux canaux
        const juce::File wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fuzzy_pan_test.wav");
        {
            juce::WavAudioFormat fmt;
            wav.deleteFile();
            std::unique_ptr<juce::FileOutputStream> out (wav.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (out.get(), 48000, 2, 24, {}, 0));
            out.release();
            juce::AudioBuffer<float> b (2, 96000);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 96000; ++i)
                    b.setSample (c, i, 0.5f);
            w->writeFromAudioSampleBuffer (b, 0, 96000);
        }
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        ClipBank clips;
        check (clips.load (formats, 0, wav.getFullPathName()).isEmpty(), "bloc charge");
        auto levels = [&] (float pan)
        {
            Bench b;
            b.eng.prepareBuses (48000, 256);
            b.eng.setClips (clips);
            b.eng.setSpot (0, 0, 0, 0.0);
            b.eng.setTrack (0, false, false, 1.0f, pan);
            b.eng.playClips (0.0);
            b.render (4);
            float l = 0, r = 0;
            for (int i = 0; i < 256; ++i) { l = std::max (l, std::abs (b.L[(size_t) i])); r = std::max (r, std::abs (b.R[(size_t) i])); }
            return std::pair { l, r };
        };
        const auto c = levels (0.5f), left = levels (0.0f), right = levels (1.0f), half = levels (0.75f);
        std::printf ("  (centre %.3f / %.3f ; gauche %.3f / %.3f ; droite %.3f / %.3f ; 3/4 droite %.3f / %.3f)\n",
                     c.first, c.second, left.first, left.second, right.first, right.second, half.first, half.second);
        check (c.first > 0.1f && std::abs (c.first - c.second) < 0.01f, "centre : gauche = droite");
        check (left.second < 0.001f && std::abs (left.first - c.first) < 0.01f, "tout a gauche : droite muette, gauche intacte");
        check (right.first < 0.001f && std::abs (right.second - c.second) < 0.01f, "tout a droite : gauche muette, droite intacte");
        check (std::abs (half.first - c.first * 0.5f) < 0.02f && std::abs (half.second - c.second) < 0.01f, "3/4 a droite : gauche a moitie");
        {
            std::printf ("\n-- lot 3 : boucle du Multi (0,5 s a 1,0 s)\n");
            Bench b;
            b.eng.prepareBuses (48000, 256);
            b.eng.setClips (clips);
            b.eng.setSpot (0, 0, 0, 0.0);
            b.eng.setClipLoop (0.5, 1.0);
            b.eng.playClips (0.9);
            b.render (38);                                // 38 x 256 / 48000 = 0,203 s
            const double at = b.eng.timeline.position();
            std::printf ("  (position apres 0,203 s depuis 0,9 s : %.3f s)\n", at);
            check (std::abs (at - 0.603) < 0.01, "la timeline est revenue au debut de la boucle");
            check (b.level() > 0.1f, "le son continue apres le retour");
            b.eng.setClipLoop (-1, -1);
            b.eng.playClips (0.9);
            b.render (38);
            check (std::abs (b.eng.timeline.position() - 1.103) < 0.01, "sans boucle : elle continue tout droit");
        }
        wav.deleteFile();
    }
    std::printf ("\nplugin_panic_test : %d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
