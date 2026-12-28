// Fuzzy DAW Pulses — NOR1 (27/12) : normaliser un export. Les fichiers sont d'abord ecrits en 32 bits flottants (« .part », rien
// n'est coupe) ; a la fin, un seul gain amene la crete du mix a -1 dB, et les fichiers sont ecrits au format demande. Les autres
// fichiers (groupes, pistes, bus) prennent le meme gain que le mix, pour garder leur equilibre ; si l'un d'eux depassait 0 dB, leur
// gain commun est plus petit (celui du mix ne change pas). Une tache a part. Licence : GPLv3.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <functional>
#include <mutex>
#include <vector>

namespace normalize
{
constexpr float kPeak = 0.8912509f;                   // -1 dB (choix 3a)

struct Item { juce::File from, to; float peak = 0; bool mix = false; };   // from : le fichier de travail, efface a la fin
struct Gains { float mix = 1, others = 1; };

inline Gains gains (const std::vector<Item>& items)
{
    Gains g;
    float mix = 0, others = 0;
    for (const Item& i : items)
        (i.mix ? mix : others) = std::max (i.mix ? mix : others, i.peak);
    if (mix > 1e-5f)                                  // un mix muet reste muet
        g.mix = kPeak / mix;
    g.others = others * g.mix > 1.0f ? 1.0f / others : g.mix;
    return g;
}

// "" = ok. goOn (0..1) : faux = arreter
inline juce::String rewrite (const juce::File& from, const juce::File& to, int bits, float gain, const std::function<bool (double)>& goOn)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (from.createInputStream().release(), true));
    if (reader == nullptr) return "cannot read the working file";
    to.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (to.createOutputStream().release());
    if (stream == nullptr) return "cannot write " + to.getFullPathName();
    const int channels = (int) reader->numChannels;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (reader->sampleRate).withNumChannels (channels).withBitsPerSample (bits)
                                                   .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                 : juce::AudioFormatWriterOptions::SampleFormat::integral));
    if (writer == nullptr) return "cannot write this WAV";
    constexpr int kBlock = 65536;
    juce::AudioBuffer<float> block (channels, kBlock);
    juce::String error;
    for (juce::int64 at = 0; error.isEmpty() && at < reader->lengthInSamples; at += kBlock)
    {
        const int n = (int) std::min<juce::int64> (kBlock, reader->lengthInSamples - at);
        if (! goOn ((double) at / (double) reader->lengthInSamples))
            error = "stopped";
        else if (! reader->read (&block, 0, n, at, true, channels > 1))
            error = "cannot read the working file to the end";
        else
        {
            block.applyGain (0, n, gain);
            if (! writer->writeFromAudioSampleBuffer (block, 0, n))
                error = "cannot write: is the disk full?";
        }
    }
    if (error.isEmpty() && ! writer->flush())
        error = "cannot write: is the disk full?";
    return error;
}
}

class ExportNormalizer : private juce::Thread
{
public:
    enum State { idle = 0, working = 1, done = 2, failed = 3 };
    struct Status { int state = idle; float progress = 0; normalize::Gains gains; juce::String error; };

    ExportNormalizer() : juce::Thread ("Export normalizer") {}
    ~ExportNormalizer() override { stop(); }

    void start (std::vector<normalize::Item> list, int wantedBits)
    {
        stop();
        items = std::move (list);
        bits = wantedBits;
        set ({ working, 0, normalize::gains (items), {} });
        startThread();
    }
    void stop()                                       // annule : aucun fichier ne reste, meme s'il vient de finir
    {
        const bool was = status().state != idle;
        stopThread (20000);
        if (was)
            clean();
        set ({});
    }
    void finish()                                     // fini et dit : les fichiers restent
    {
        stopThread (20000);
        set ({});
    }
    Status status() const { const std::lock_guard<std::mutex> g (lock); return now; }

private:
    void run() override
    {
        Status s = status();
        for (size_t k = 0; k < items.size() && s.error.isEmpty(); ++k)
        {
            const auto& i = items[k];
            s.error = normalize::rewrite (i.from, i.to, bits, i.mix ? s.gains.mix : s.gains.others, [&] (double p)
            {
                s.progress = (float) (((double) k + p) / (double) items.size());
                set (s);
                return ! threadShouldExit();
            });
            i.from.deleteFile();                      // au fur et a mesure : moins de place prise sur le disque
        }
        if (s.error.isNotEmpty())
            clean();
        s.state = s.error.isEmpty() ? done : failed;
        s.progress = 1;
        set (s);
    }
    void clean() const
    {
        for (const auto& i : items)
        {
            i.from.deleteFile();
            i.to.deleteFile();
        }
    }
    void set (const Status& s) { const std::lock_guard<std::mutex> g (lock); now = s; }
    mutable std::mutex lock;
    Status now;
    std::vector<normalize::Item> items;
    int bits = 24;
};
