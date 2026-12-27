// Fuzzy DAW Pulses — D3 (27/12) : convertir un fichier audio compresse (MP3, AAC, FLAC, Ogg) en WAV, pour qu'il puisse etre lu
// depuis le disque. Meme decodeur que la lecture : le WAV commence et finit exactement au meme endroit. Une tache a part : la
// lecture n'est pas genee. Le fichier d'origine n'est jamais touche. Licence : GPLv3.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace wavconvert
{
// "" = ok. peak : le plus fort du son decode (un MP3 peut depasser 1 ; en 16 et 24 bits, ce qui depasse est coupe).
// comment : ecrit dans le WAV (D3a : de quel fichier il vient).
// goOn (0..1) : faux = arreter. Ecrit a cote (« .part »), renomme a la fin : jamais de WAV incomplet.
inline juce::String convert (juce::AudioFormatManager& formats, const juce::File& from, const juce::File& to, int bits, float& peak,
                             const std::function<bool (double)>& goOn, const juce::String& comment = {})
{
    peak = 0;
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (from));
    if (reader == nullptr || reader->lengthInSamples <= 0) return "cannot read this file";
    if (to.exists()) return "a file with this name already exists";
    if (! to.getParentDirectory().createDirectory()) return "cannot write in the folder";
    const juce::File part = to.getSiblingFile (to.getFileName() + ".part");
    part.deleteFile();
    const int channels = (int) std::min (2u, reader->numChannels);
    std::unique_ptr<juce::OutputStream> stream (part.createOutputStream().release());
    if (stream == nullptr) return "cannot write in the folder";
    juce::WavAudioFormat wav;
    std::unordered_map<juce::String, juce::String> notes;
    if (comment.isNotEmpty())
        notes[juce::WavAudioFormat::riffInfoComment] = comment;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (reader->sampleRate).withNumChannels (channels).withBitsPerSample (bits)
                                                   .withMetadataValues (notes)
                                                   .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                 : juce::AudioFormatWriterOptions::SampleFormat::integral));
    juce::String error;
    if (writer == nullptr) error = "cannot write this WAV";
    constexpr int kBlock = 65536;
    juce::AudioBuffer<float> block (channels, kBlock);
    for (juce::int64 at = 0; error.isEmpty() && at < reader->lengthInSamples; at += kBlock)
    {
        const int n = (int) std::min<juce::int64> (kBlock, reader->lengthInSamples - at);
        if (! goOn ((double) at / (double) reader->lengthInSamples))
            error = "stopped";
        else if (! reader->read (&block, 0, n, at, true, channels > 1))
            error = "cannot read this file to the end";
        else if (peak = std::max (peak, block.getMagnitude (0, n)); ! writer->writeFromAudioSampleBuffer (block, 0, n))
            error = "cannot write: is the disk full?";
    }
    if (writer != nullptr && error.isEmpty() && ! writer->flush())
        error = "cannot write: is the disk full?";
    writer.reset();
    stream.reset();
    if (error.isEmpty() && ! part.moveFileTo (to))
        error = "cannot write in the folder";
    if (error.isNotEmpty())
        part.deleteFile();
    return error;
}
}

// Une conversion a la fois, dans sa tache. La fin est redite jusqu'a la demande suivante (un message UDP peut se perdre).
class WavConverter : private juce::Thread
{
public:
    enum State { idle = 0, working = 1, done = 2, failed = 3 };
    struct Status { int id = 0, state = idle; float progress = 0, peak = 0; juce::String error; };

    WavConverter() : juce::Thread ("WAV converter") {}
    ~WavConverter() override { stop(); }

    void start (int id, const juce::File& from, const juce::File& to, int bits, const juce::String& comment = {})
    {
        stop();
        note = comment;
        job = { from, to };
        wanted = bits == 16 || bits == 32 ? bits : 24;
        set ({ id, working, 0, 0, {} });
        startThread (juce::Thread::Priority::low);
    }
    void stop()                                       // rien ne reste du fichier en cours
    {
        stopThread (20000);
        set ({});
    }
    Status status() const { const std::lock_guard<std::mutex> g (lock); return now; }

private:
    void run() override
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();               // les memes que la lecture, dans le meme ordre
        Status s = status();
        s.error = wavconvert::convert (formats, job.first, job.second, wanted, s.peak, [&] (double p)
        {
            s.progress = (float) p;
            set (s);
            return ! threadShouldExit();
        }, note);
        s.state = s.error.isEmpty() ? done : failed;
        s.progress = 1;
        set (s);
    }
    void set (const Status& s) { const std::lock_guard<std::mutex> g (lock); now = s; }
    mutable std::mutex lock;
    Status now;
    std::pair<juce::File, juce::File> job;
    int wanted = 24;
    juce::String note;
};
