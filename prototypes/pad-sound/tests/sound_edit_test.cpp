// ED1 et ED2 (28/12) : modifier le son d'un pad : gain, fondus, longueur gardee, rien de coupe, original intact, arret. sound_edit_tests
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

    std::puts ("\n-- 5. ED2 : etirer et accorder");
    {
        // 4 temps a 120 (2 s) : un clic court a chaque temps, sur une note de 440 Hz a droite
        constexpr int kLen = 2 * kRate;
        juce::AudioBuffer<float> a (2, kLen);
        for (int i = 0; i < kLen; ++i)
        {
            const int beat = i % (kRate / 2);
            a.setSample (0, i, beat < 480 ? 0.7f * std::exp (-(float) beat / 100) * std::sin ((float) beat * 0.6f) : 0.0f);
            a.setSample (1, i, 0.4f * std::sin ((float) i * 440 * juce::MathConstants<float>::twoPi / kRate));
        }
        const juce::File loop = folder.getChildFile ("Loop.wav");
        {
            std::unique_ptr<juce::OutputStream> o (loop.createOutputStream().release());
            juce::WavAudioFormat wav;
            wav.createWriterFor (o, juce::AudioFormatWriterOptions {}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24))->writeFromAudioSampleBuffer (a, 0, kLen);
        }
        const auto pitch = [] (const juce::AudioBuffer<float>& d, int from, int to)   // passages par zero, voie de droite
        {
            int up = 0;
            for (int i = from + 1; i < to; ++i) up += d.getSample (1, i - 1) < 0 && d.getSample (1, i) >= 0 ? 1 : 0;
            return up * (double) kRate / (to - from);
        };
        const auto level = [] (const juce::AudioBuffer<float>& d, int c, int from, int len) { return d.getRMSLevel (c, juce::jlimit (0, d.getNumSamples() - len, from), len); };
        for (const auto& [factor, tune] : std::vector<std::pair<double, double>> { { 0.8, 0 }, { 1.25, 0 }, { 1, 3 }, { 1, -5 }, { 1.5, 12 }, { 0.25, 0 }, { 4, 0 } })
        {
            to = next();
            const auto began = juce::Time::getMillisecondCounterHiRes();
            e = soundedit::render (formats, loop, to, { false, 0, 2 * factor, 0, 0, factor, tune }, res, yes);
            const double ms = juce::Time::getMillisecondCounterHiRes() - began;
            h = hear (to);
            const int len = h.data.getNumSamples();
            const juce::String name = "x" + juce::String (factor) + ", " + juce::String (tune) + " demi-tons : ";
            check (e.isEmpty() && len == (int) std::llround (kLen * factor), name + "longueur exacte (" + juce::String (ms, 0) + " ms) " + e);
            const double heard = pitch (h.data, len / 4, 3 * len / 4), want = 440 * std::pow (2.0, tune / 12);
            check (std::abs (heard / want - 1) < 0.01, name + "hauteur " + juce::String (heard, 1) + " Hz pour " + juce::String (want, 1));
            check (level (h.data, 1, len / 2, 4800) > 0.2f && level (h.data, 1, 0, 960) > (factor > 2 ? 0.05f : 0.14f) &&   /* x4 : le tout debut est adouci */ level (h.data, 1, len, 960) > 0.14f, name + "le son est la du debut a la fin : " + juce::String (level (h.data, 1, 0, 960), 2) + " / " + juce::String (level (h.data, 1, len, 960), 2));
            if (factor >= 0.8 && factor <= 1.5)
            {
                float worst = 0;                      // chaque temps doit tomber a sa place
                for (int b = 0; b < 4; ++b)
                {
                    const int place = (int) (b * kRate / 2 * factor), from = std::max (0, place - 4800), end = std::min (len, place + 4800);
                    int best = from;
                    for (int i = from; i < end; ++i) if (std::abs (h.data.getSample (0, i)) > std::abs (h.data.getSample (0, best))) best = i;
                    worst = std::max (worst, std::abs (best - place) * 1000.0f / kRate);
                }
                check (worst < 12, name + "les temps tombent a leur place, a " + juce::String (worst, 1) + " ms pres");
            }
        }
        const juce::File one1 = next(), two1 = next();
        soundedit::render (formats, loop, one1, { true, 0, 5, 0.1, 0.1, 2.5, 0 }, res, yes);
        soundedit::render (formats, loop, two1, { true, 0, 5, 0.1, 0.1, 2.5, 0 }, res, yes);
        juce::MemoryBlock x, y;
        one1.loadFileAsData (x);
        two1.loadFileAsData (y);
        h = hear (one1);
        check (x == y && x.getSize() > 1000, "deux fois les memes reglages : exactement le meme fichier");
        check (close (h.data.getMagnitude (0, h.data.getNumSamples()), 0.8913f) && h.data.getSample (1, 0) == 0, "avec Normalize et fondus : mesures sur le son etire");
        to = next();
        e = soundedit::render (formats, loop, to, { false, 0, 2, 0, 0, 2, 0, 1.0 }, res, yes);
        check (e.isEmpty() && hear (to).data.getNumSamples() == kLen, "limite : seulement la premiere seconde, etiree a deux");
        to = next();
        const juce::File tiny = folder.getChildFile ("Tiny.wav");
        {
            std::unique_ptr<juce::OutputStream> o (tiny.createOutputStream().release());
            juce::WavAudioFormat wav;
            wav.createWriterFor (o, juce::AudioFormatWriterOptions {}.withSampleRate (kRate).withNumChannels (1).withBitsPerSample (16))->writeFromAudioSampleBuffer (a, 0, 700);
        }
        e = soundedit::render (formats, tiny, to, { false, 0, 1, 0, 0, 1.5, 2 }, res, yes);
        h = hear (to);
        check (e.isEmpty() && h.data.getNumSamples() == 1050 && h.data.getMagnitude (0, 1050) > 0.1f && h.data.getMagnitude (0, 1050) < 2, "un son de 15 ms : fait aussi, crete " + juce::String (h.data.getMagnitude (0, 1050), 2));
        to = next();
        e = soundedit::render (formats, loop, to, { false, 0, 8, 0, 0, 4, 0 }, res, [] (double p) { return p < 0.3; });
        check (e == "stopped" && ! to.exists() && folder.findChildFiles (juce::File::findFiles, false, "*.stretch.wav").isEmpty(), "arrete en route : aucun fichier de travail ne reste");
        check (soundedit::render (formats, folder.getChildFile ("absent.wav"), to, { false, 0, 1, 0, 0, 2, 0 }, res, yes).isNotEmpty() && ! to.exists(), "fichier absent : dit");
    }

    folder.deleteRecursively();
    std::printf ("\nsound_edit_tests : %d controles, %d echec(s)\n", count, bad);
    return bad ? 1 : 0;
}
