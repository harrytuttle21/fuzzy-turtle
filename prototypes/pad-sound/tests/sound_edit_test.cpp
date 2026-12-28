// ED1 (28/12) : modifier le son d'un pad : gain, fondus, longueur gardee, rien de coupe, original intact, arret. sound_edit_tests
#include "../sound_edit.h"
#include <cstdio>
#include <vector>

static int bad = 0, count = 0;
static void check (bool ok, const juce::String& what)
{
    ++count;
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    bad += ok ? 0 : 1;
}

int main()
{
    std::puts ("sound_edit_tests");
    const juce::File folder = juce::File::createTempFile ("edit");
    folder.createDirectory();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    // 1 s a 48 kHz : 0,25 partout, mais 0,8 pendant les 100 premieres ms (hors de la zone jouee des essais)
    constexpr int kRate = 48000;
    const auto write = [&] (const juce::String& name, int channels, float loud, float level, int bits = 24)
    {
        juce::AudioBuffer<float> a (channels, kRate);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < kRate; ++i)
                a.setSample (c, i, i < 4800 ? loud : c == 0 ? level : -level / 2);
        const juce::File f = folder.getChildFile (name);
        std::unique_ptr<juce::OutputStream> out (f.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (kRate).withNumChannels (channels).withBitsPerSample (bits)
            .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint : juce::AudioFormatWriterOptions::SampleFormat::integral));
        w->writeFromAudioSampleBuffer (a, 0, kRate);
        return f;
    };
    struct Heard { juce::AudioBuffer<float> data; int bits = 0; double rate = 0; juce::String note; };
    const auto hear = [&] (const juce::File& f)
    {
        Heard h;
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr) return h;
        h.data.setSize ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&h.data, 0, h.data.getNumSamples(), 0, true, true);
        h.bits = (int) r->bitsPerSample;
        h.rate = r->sampleRate;
        h.note = r->metadataValues[juce::WavAudioFormat::riffInfoComment];
        return h;
    };
    const auto yes = [] (double) { return true; };
    const auto close = [] (float a, float b, float e = 0.0005f) { return std::abs (a - b) < e; };
    int n = 0;
    const auto next = [&] { return folder.getChildFile ("out" + juce::String (++n) + ".wav"); };
    soundedit::Result res;

    const juce::File src = write ("Kick.wav", 2, 0.8f, 0.25f);
    juce::MemoryBlock before, after;
    src.loadFileAsData (before);

    std::puts ("\n-- 1. Normaliser");
    juce::File to = next();
    juce::String e = soundedit::render (formats, src, to, { true, 0, 1, 0, 0 }, res, yes, "note [fz2:abc]");
    Heard h = hear (to);
    check (e.isEmpty() && h.data.getNumSamples() == kRate && h.data.getNumChannels() == 2 && h.rate == kRate && h.bits == 24, "tout le fichier : meme longueur, stereo, 24 bits " + e);
    check (close (h.data.getMagnitude (0, kRate), 0.8913f) && close (res.gain, 0.8913f / 0.8f), "crete a -1 dB");
    check (close (h.data.getSample (1, 20000), -0.125f * 0.8913f / 0.8f), "l'equilibre gauche / droite est garde");
    check (h.note == "note [fz2:abc]", "le WAV dit d'ou il vient");
    to = next();
    e = soundedit::render (formats, src, to, { true, 0.2, 1, 0, 0 }, res, yes);
    h = hear (to);
    check (e.isEmpty() && close (h.data.getMagnitude (9600, kRate - 9600), 0.8913f), "zone jouee (sans le debut fort) : c'est elle qui arrive a -1 dB");
    check (h.bits == 32 && h.data.getSample (0, 100) > 2.5f, "ce qui depasse hors de la zone n'est pas coupe (32 bits)");

    std::puts ("\n-- 2. Fondus");
    to = next();
    e = soundedit::render (formats, src, to, { false, 0.2, 0.8, 0.1, 0.2 }, res, yes);
    h = hear (to);
    const auto at = [&] (int i) { return h.data.getSample (0, i); };
    check (e.isEmpty() && at (9600) == 0 && close (at (9600 + 2400), 0.25f * std::sin (0.785398f)) && close (at (9600 + 4800), 0.25f), "ouverture : silence au Start, courbe en sinus, plein au bout");
    check (close (at (38399), 0) && close (at (38399 - 4800), 0.25f * std::sin (0.785398f)) && close (at (38399 - 9601), 0.25f), "fermeture : silence au End");
    check (at (9600 - 1) == 0 && at (38400) == 0 && at (38400 + 63) == 0, "silence juste avant et juste apres : pas de clic");
    check (close (at (100), 0.8f) && close (at (45000), 0.25f), "le reste du fichier ne change pas");
    float jump = 0;
    for (int i = 9601; i < 38400; ++i) jump = std::max (jump, std::abs (at (i) - at (i - 1)));
    check (jump < 0.001f, "aucun saut dans la zone");
    to = next();
    e = soundedit::render (formats, src, to, { true, 0.05, 0.2, 0.15, 0 }, res, yes);
    h = hear (to);
    check (close (h.data.getMagnitude (2400, 7200), 0.8913f), "normaliser + fondu : la crete est mesuree apres le fondu");
    to = next();
    e = soundedit::render (formats, src, to, { false, 0, 1, 5, 5 }, res, yes);
    check (e.isEmpty() && hear (to).data.getNumSamples() == kRate, "fondus plus longs que le son : ramenes a sa longueur");

    std::puts ("\n-- 3. Cas a part");
    to = next();
    e = soundedit::render (formats, write ("Silence.wav", 1, 0, 0), to, { true, 0, 1, 0, 0 }, res, yes);
    h = hear (to);
    check (e.isEmpty() && res.gain == 1.0f && h.data.getMagnitude (0, kRate) == 0 && h.data.getNumChannels() == 1, "un silence reste un silence ; mono reste mono");
    to = next();
    e = soundedit::render (formats, write ("Hot.wav", 1, 1.4f, 0.5f, 32), to, { false, 0, 1, 0, 0.1 }, res, yes);
    h = hear (to);
    check (h.bits == 32 && close (h.data.getMagnitude (0, kRate), 1.4f), "un fichier deja au-dessus de 0 dB : pas coupe");
    e = soundedit::render (formats, src, to, { true, 0, 1, 0, 0 }, res, yes);
    check (e.isNotEmpty() && close (hear (to).data.getMagnitude (0, kRate), 1.4f), "jamais par-dessus un fichier deja la");
    to = next();
    check (soundedit::render (formats, folder.getChildFile ("absent.wav"), to, { true, 0, 1, 0, 0 }, res, yes).isNotEmpty() && ! to.exists(), "fichier absent : dit, rien d'ecrit");
    for (const double stopAt : { 0.0, 0.4 })
    {
        e = soundedit::render (formats, src, to, { true, 0, 1, 0, 0 }, res, [stopAt] (double p) { return p < stopAt; });
        check (e == "stopped" && ! to.exists() && ! folder.getChildFile (to.getFileName() + ".part").exists(), "arrete en route : rien ne reste");
    }
    src.loadFileAsData (after);
    check (after == before, "l'original n'a pas change");

    std::puts ("\n-- 4. La tache");
    SoundRenderer task;
    const juce::File one = next(), two = next();
    task.start ({ 1, src, one, { true, 0, 1, 0, 0 }, {} });
    task.start ({ 2, src, two, { false, 0, 1, 0.1, 0 }, {} });
    for (int k = 0; k < 300 && task.status().state == SoundRenderer::working; ++k) juce::Thread::sleep (10);
    check (task.status().id == 2 && task.status().state == SoundRenderer::done && two.existsAsFile(), "une nouvelle demande remplace celle d'avant");
    task.stop();
    check (task.status().state == SoundRenderer::idle, "arretee : plus rien a dire");

    folder.deleteRecursively();
    std::printf ("\nsound_edit_tests : %d controles, %d echec(s)\n", count, bad);
    return bad ? 1 : 0;
}
