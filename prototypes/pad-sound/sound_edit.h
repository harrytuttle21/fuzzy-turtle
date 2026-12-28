// Fuzzy DAW Pulses — ED1 (28/12) : modifier le son d'un pad : normaliser (crete de la zone jouee a -1 dB), fondu d'ouverture et de
// fermeture. Toujours a partir du fichier d'origine, jamais touche ; un nouveau WAV, de la meme longueur a l'echantillon pres (Start et
// End restent au meme endroit). ED2 : etirer (duree) et accorder (hauteur) avant ; alors zone et fondus sont dans le son etire. Meme decodeur que la lecture. Une tache a part : la lecture n'est pas genee. Licence : GPLv3.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "signalsmith-stretch.h"      // ED2 (libs/third-party/signalsmith, MIT)
#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace soundedit
{
constexpr float kPeak = 0.8912509f;                   // -1 dB, comme l'export (NOR1)
constexpr int kQuiet = 64;                            // juste hors de la zone : silence, sinon un clic a la fin d'un fondu

struct Settings                                       // en secondes, dans le sens du fichier
{
    bool normalize = false;
    double from = 0, to = 0;                          // la zone jouee (Start -> End)
    double fadeIn = 0, fadeOut = 0;
    double stretch = 1, tune = 0;                     // ED2 : duree x stretch (1/4 a 4), hauteur + tune demi-tons
    double limit = 0;                                 // ED2 : seulement les premieres secondes du fichier (ce que lit un pad) ; 0 = tout
    bool stretched() const { return std::abs (stretch - 1) > 1e-6 || std::abs (tune) > 1e-3; }
};
struct Result { float gain = 1; int bits = 24; };

// Le gain des fondus a cette place : la meme courbe que les blocs de Multi Audio (sinus). a, b : la zone ; in, out : les fondus
inline float fadeAt (juce::int64 at, juce::int64 a, juce::int64 b, double in, double out)
{
    if ((in >= 1 && at < a && at >= a - kQuiet) || (out >= 1 && at >= b && at < b + kQuiet))
        return 0;
    if (at < a || at >= b)
        return 1;
    double g = 1;
    if (in >= 1 && (double) (at - a) < in)
        g *= std::sin (juce::MathConstants<double>::halfPi * (double) (at - a) / in);
    if (out >= 1 && (double) (b - 1 - at) < out)
        g *= std::sin (juce::MathConstants<double>::halfPi * (double) (b - 1 - at) / out);
    return (float) g;
}

// ED2 : etire et accorde tout le fichier dans un WAV de travail (32 bits flottants). Le debut et la fin restent a leur place, la
// longueur est exacte. Toujours le meme tirage : les memes reglages donnent le meme fichier
inline juce::String stretchTo (juce::AudioFormatManager& formats, const juce::File& from, const juce::File& to, const Settings& s,
                               const std::function<bool (double)>& goOn)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (from));
    if (reader == nullptr || reader->lengthInSamples <= 0) return "cannot read this file";
    const double rate = reader->sampleRate, factor = juce::jlimit (0.25, 4.0, s.stretch);
    juce::int64 length = reader->lengthInSamples;
    if (s.limit > 0)
        length = juce::jlimit<juce::int64> (1, length, std::llround (s.limit * rate));
    const juce::int64 wanted = std::max<juce::int64> (1, std::llround ((double) length * factor));
    const int channels = (int) std::min (2u, reader->numChannels);
    to.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (to.createOutputStream().release());
    if (stream == nullptr) return "cannot write in the folder";
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (rate).withNumChannels (channels).withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) return "cannot write this WAV";

    signalsmith::stretch::SignalsmithStretch<float> engine (1);
    engine.presetDefault (channels, (float) rate);
    engine.setTransposeSemitones ((float) juce::jlimit (-24.0, 24.0, s.tune), (float) (8000.0 / rate));
    juce::AudioBuffer<float> in, out (channels, 16384);
    juce::int64 readTo = 0;
    const auto take = [&] (juce::int64 upTo)          // la suite du fichier, puis du silence. -1 : illisible
    {
        const int n = (int) std::max<juce::int64> (0, upTo - readTo);
        in.setSize (channels, std::max (1, n), false, false, true);
        in.clear();
        const int real = (int) juce::jlimit<juce::int64> (0, n, length - readTo);
        if (real > 0 && ! reader->read (&in, 0, real, readTo, true, channels > 1))
            return -1;
        readTo += n;
        return n;
    };
    // Le moment du fichier qu'il faut avoir donne pour que la sortie arrive a cette place
    const auto needed = [&] (juce::int64 at) { return std::llround ((double) (at + engine.outputLatency()) / factor) + engine.inputLatency(); };
    const int first = take (engine.outputSeekLength ((float) (1 / factor)));
    if (first < 0) return "cannot read this file to the end";
    engine.outputSeek (in.getArrayOfReadPointers(), first);
    const juce::int64 body = std::max<juce::int64> (0, wanted - engine.intervalSamples());
    for (juce::int64 at = 0; at < body;)
    {
        if (! goOn ((double) at / (double) wanted)) return "stopped";
        const int n = (int) std::min<juce::int64> (out.getNumSamples(), body - at), given = take (needed (at + n));
        if (given < 0) return "cannot read this file to the end";
        engine.process (in.getArrayOfReadPointers(), given, out.getArrayOfWritePointers(), n);
        if (! writer->writeFromAudioSampleBuffer (out, 0, n)) return "cannot write: is the disk full?";
        at += n;
    }
    const int rest = (int) (wanted - body);
    engine.flush (out.getArrayOfWritePointers(), rest);
    if (! writer->writeFromAudioSampleBuffer (out, 0, rest) || ! writer->flush())
        return "cannot write: is the disk full?";
    return {};
}

// "" = ok. goOn (0..1) : faux = arreter. Ecrit a cote (« .part »), renomme a la fin
inline juce::String render (juce::AudioFormatManager& formats, const juce::File& from, const juce::File& to, const Settings& s, Result& result,
                            const std::function<bool (double)>& goOn, const juce::String& comment = {})
{
    result = {};
    if (s.stretched())                                // ED2 : d'abord un WAV de travail etire, puis comme d'habitude
    {
        if (! from.existsAsFile()) return "cannot read this file";
        if (to.exists()) return "a file with this name already exists";
        if (! to.getParentDirectory().createDirectory()) return "cannot write in the folder";
        const juce::File work = to.getSiblingFile (to.getFileNameWithoutExtension() + ".stretch.wav");
        juce::String error = stretchTo (formats, from, work, s, [&goOn] (double p) { return goOn (0.8 * p); });
        if (error.isEmpty())
        {
            Settings after = s;
            after.stretch = 1;
            after.tune = after.limit = 0;
            error = render (formats, work, to, after, result, [&goOn] (double p) { return goOn (0.8 + 0.2 * p); }, comment);
        }
        work.deleteFile();
        return error;
    }
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (from));
    if (reader == nullptr || reader->lengthInSamples <= 0) return "cannot read this file";
    if (to.exists()) return "a file with this name already exists";
    if (! to.getParentDirectory().createDirectory()) return "cannot write in the folder";
    const juce::int64 length = reader->lengthInSamples;
    const double rate = reader->sampleRate;
    const int channels = (int) std::min (2u, reader->numChannels);
    const auto place = [&] (double seconds) { return juce::jlimit<juce::int64> (0, length, (juce::int64) std::llround (seconds * rate)); };
    const juce::int64 a = place (s.from), b = std::max (a, place (s.to));
    const double zone = (double) (b - a);
    const double in = juce::jlimit (0.0, zone, s.fadeIn * rate), out = juce::jlimit (0.0, zone - in, s.fadeOut * rate);
    constexpr int kBlock = 65536;
    juce::AudioBuffer<float> block (channels, kBlock);
    const auto faded = [&] (juce::int64 at, int n)    // lit un morceau, avec ses fondus
    {
        if (! reader->read (&block, 0, n, at, true, channels > 1))
            return false;
        if (in >= 1 || out >= 1)
            for (int i = 0; i < n; ++i)
                if (const float g = fadeAt (at + i, a, b, in, out); g != 1.0f)
                    for (int c = 0; c < channels; ++c)
                        block.getWritePointer (c)[i] *= g;
        return true;
    };
    // 1. Le plus fort : de la zone (pour le gain) et de tout le fichier (pour ne jamais rien couper)
    float inside = 0, all = 0;
    for (juce::int64 at = 0; at < length; at += kBlock)
    {
        const int n = (int) std::min<juce::int64> (kBlock, length - at);
        if (! goOn (0.4 * (double) at / (double) length)) return "stopped";
        if (! faded (at, n)) return "cannot read this file to the end";
        all = std::max (all, block.getMagnitude (0, n));
        const int first = (int) juce::jlimit<juce::int64> (0, n, a - at), last = (int) juce::jlimit<juce::int64> (0, n, b - at);
        if (last > first)
            inside = std::max (inside, block.getMagnitude (first, last - first));
    }
    if (s.normalize && inside > 1e-5f)                // un silence reste un silence
        result.gain = kPeak / inside;
    result.bits = all * result.gain > 1.0f ? 32 : 24; // hors de la zone, ou un MP3 trop fort : 32 bits flottants, rien n'est coupe
    // 2. L'ecriture
    const juce::File part = to.getSiblingFile (to.getFileName() + ".part");
    part.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (part.createOutputStream().release());
    if (stream == nullptr) return "cannot write in the folder";
    juce::WavAudioFormat wav;
    std::unordered_map<juce::String, juce::String> notes;
    if (comment.isNotEmpty())
        notes[juce::WavAudioFormat::riffInfoComment] = comment;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (rate).withNumChannels (channels).withBitsPerSample (result.bits)
                                                   .withMetadataValues (notes)
                                                   .withSampleFormat (result.bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                        : juce::AudioFormatWriterOptions::SampleFormat::integral));
    juce::String error;
    if (writer == nullptr) error = "cannot write this WAV";
    for (juce::int64 at = 0; error.isEmpty() && at < length; at += kBlock)
    {
        const int n = (int) std::min<juce::int64> (kBlock, length - at);
        if (! goOn (0.4 + 0.6 * (double) at / (double) length))
            error = "stopped";
        else if (! faded (at, n))
            error = "cannot read this file to the end";
        else
        {
            block.applyGain (0, n, result.gain);
            if (! writer->writeFromAudioSampleBuffer (block, 0, n))
                error = "cannot write: is the disk full?";
        }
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

// Un rendu a la fois : une nouvelle demande arrete celle d'avant (on tire encore une poignee). La fin est redite jusqu'a la suivante
class SoundRenderer : private juce::Thread
{
public:
    enum State { idle = 0, working = 1, done = 2, failed = 3 };
    struct Status { int id = 0, state = idle; float progress = 0, gain = 1; juce::String error; };
    struct Ask { int id = 0; juce::File from, to; soundedit::Settings settings; juce::String comment; };

    SoundRenderer() : juce::Thread ("Sound renderer") {}
    ~SoundRenderer() override { stop(); }

    void start (Ask wanted)
    {
        stop();
        ask = std::move (wanted);
        set ({ ask.id, working, 0, 1, {} });
        startThread (juce::Thread::Priority::low);
    }
    void stop()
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
        soundedit::Result result;
        s.error = soundedit::render (formats, ask.from, ask.to, ask.settings, result, [&] (double p)
        {
            s.progress = (float) p;
            set (s);
            return ! threadShouldExit();
        }, ask.comment);
        s.gain = result.gain;
        s.state = s.error.isEmpty() ? done : failed;
        s.progress = 1;
        set (s);
    }
    void set (const Status& s) { const std::lock_guard<std::mutex> g (lock); now = s; }
    mutable std::mutex lock;
    Status now;
    Ask ask;
};
