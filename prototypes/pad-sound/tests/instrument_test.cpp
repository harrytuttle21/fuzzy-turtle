// Test des instruments SFZ / Decent Sampler sans carte son : chargement, notes, alternance.
// Usage : instrument_tests <fichier.sfz|.dspreset> [note...]
#define main engine_main
#include "../main.cpp"
#undef main

int main (int argc, char** argv)
{
    if (argc < 2) { std::puts ("usage: instrument_tests file [notes]"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng (q, bank, rack);
    juce::StringArray missing; juce::String error;
    const auto t0 = juce::Time::getMillisecondCounter();
    auto set = loadInstrument (formats, argv[1], 60, missing, error);
    std::printf ("zones %d, %.1f MB, %u ms, missing [%s], error '%s'\n", set ? (int) set->zones.size() : 0,
                 set ? set->megabytes : 0.0, juce::Time::getMillisecondCounter() - t0,
                 missing.joinIntoString (", ").toRawUTF8(), error.toRawUTF8());
    if (! set) return 1;
    bank.setZones (0, 5, std::move (set));
    std::vector<float> L (256), R (256); float* outs[2] { L.data(), R.data() };
    juce::AudioIODeviceCallbackContext ctx {};
    std::vector<int> notes;
    for (int a = 2; a < argc; ++a) notes.push_back (std::atoi (argv[a]));
    if (notes.empty()) notes = { 40, 48, 60, 60, 60, 60, 60, 72, 90 };
    int failures = 0;
    for (int n : notes)
    {
        PadEvent e { 5, 100, n, 0 }; e.tag = 0; e.mode = 1; e.gateMs = 200;
        q.push (e);
        float peak = 0;
        for (int b = 0; b < 40; ++b)
        {
            eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, 256, ctx);
            for (float v : L) peak = std::max (peak, std::abs (v));
        }
        std::printf ("note %d: peak %.3f\n", n, peak);
        failures += peak < 0.001f;
    }
    return failures == 0 ? 0 : 1;
}
