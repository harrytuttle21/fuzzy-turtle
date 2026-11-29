// Test des sons plugins (VST3) sans carte son : chargement, notes, etat enregistre puis relu.
// Usage : plugin_tests chemin/Plugin.vst3
#define main engine_main
#include "../main.cpp"
#undef main

static float play (EventQueue& q, Engine& eng, int note, int gateMs)
{
    std::vector<float> L (256), R (256); float* outs[2] { L.data(), R.data() };
    juce::AudioIODeviceCallbackContext ctx {};
    PadEvent e { 5, 100, note, 0 }; e.tag = 0; e.mode = 1; e.gateMs = gateMs;
    q.push (e);
    float peak = 0;
    for (int b = 0; b < 20; ++b)
    {
        eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, 256, ctx);
        for (float v : L) peak = std::max (peak, std::abs (v));
    }
    return peak;
}

int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    EventQueue q; SampleBank bank; PluginRack rack; Engine eng (q, bank, rack);
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* f : rack.formats.getFormats())
        f->findAllTypesForFile (types, argv[1]);
    if (types.isEmpty()) { std::puts ("FAIL: plugin not found"); return 1; }
    std::printf ("found %s (%s) instrument %d\n", types[0]->name.toRawUTF8(), types[0]->pluginFormatName.toRawUTF8(), types[0]->isInstrument);
    // Un .fzplugin comme l'ecrit l'appli : la description seule
    juce::XmlElement root ("FUZZYPLUGIN");
    root.setAttribute ("name", types[0]->name);
    root.addChildElement (types[0]->createXml().release());
    const juce::File first = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("t1.fzplugin");
    root.writeTo (first);
    juce::String name;
    auto err = rack.load (4, first, 48000, 4096, name);
    std::printf ("load: '%s' %s\n", err.toRawUTF8(), name.toRawUTF8());
    if (err.isNotEmpty()) return 1;
    const float p1 = play (q, eng, 69, 50);
    // Changer un reglage, l'enregistrer, recharger : le reglage revient
    PluginSlot* s = rack.get (4);
    if (! s->plugin->getParameters().isEmpty())
        s->plugin->getParameters()[0]->setValueNotifyingHost (0.1f);
    const float p2 = play (q, eng, 69, 50);
    const juce::File saved = first.getSiblingFile ("t2.fzplugin");
    std::printf ("save: %d\n", rack.save (4, saved));
    rack.clear (4);
    const float silent = play (q, eng, 69, 50);
    {   // laisse mourir le son de synthese (sans nouvelle note)
        std::vector<float> L (256), R (256); float* outs[2] { L.data(), R.data() };
        juce::AudioIODeviceCallbackContext ctx {};
        for (int b = 0; b < 400; ++b) eng.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, 256, ctx);
    }
    err = rack.load (4, saved, 48000, 4096, name);
    const float value = rack.get (4)->plugin->getParameters()[0]->getValue();
    std::printf ("reloaded parameter %.3f (expected 0.100)\n", value);
    const float p3 = play (q, eng, 69, 50);
    std::printf ("peaks: first %.3f, after change %.3f, unloaded (default sound) %.3f, reloaded %.3f\n", p1, p2, silent, p3);
    const bool ok = p1 > 0.05f && std::abs (p3 - p2) < 0.02f && std::abs (p1 - p2) > 0.05f;
    std::puts (ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}
