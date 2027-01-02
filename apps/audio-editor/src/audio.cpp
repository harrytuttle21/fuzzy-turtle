// Fuzzy Quick Audio Editor — fichiers et carte son, avec JUCE (voir audio.h). Licence : GPLv3.
#include "audio.h"
#include "desk.h"
#include "loudness.h"
#include "resample.h"
#include "tagging.h"

#include <lame.h>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <chrono>
#include <limits>
#include <unordered_map>

namespace audio
{
using edit::Frames;
using edit::Piece;

static juce::File fileOf (const std::string& path) { return juce::File (juce::String::fromUTF8 (path.c_str())); }
static std::string text (const juce::String& words) { return words.toStdString(); }

// ------------------------------------------------------------------------------------------------ lire le montage
struct Reader::Files
{
    juce::AudioFormatManager formats;
    std::map<const edit::Source*, std::unique_ptr<juce::AudioFormatReader>> open;
    juce::AudioFormatReader* get (const edit::SourcePtr& source)
    {
        auto [it, fresh] = open.try_emplace (source.get());
        if (fresh) it->second.reset (formats.createReaderFor (fileOf (source->path)));
        return it->second.get();
    }
};

Reader::Reader (edit::Sound sound) : files (std::make_unique<Files>()), s (std::move (sound))
{
    files->formats.registerBasicFormats();
    Frames at = 0;
    for (const Piece& p : s.pieces) { starts.push_back (at); at += p.length; }
}
Reader::~Reader() = default;

// `place` peut depasser la fin du morceau : la suite du fichier, pour les raccords
void Reader::readPiece (const Piece& p, Frames place, int count, float* l, float* r)
{
    std::fill (l, l + count, 0.0f);
    std::fill (r, r + count, 0.0f);
    if (p.source == nullptr) return;
    auto* file = files->get (p.source);
    if (file == nullptr) { ok = false; return; }
    float* both[2] = { l, r };
    juce::AudioBuffer<float> out (both, 2, count);
    if (! file->read (&out, 0, count, p.reversed ? p.sourceAt (place + count - 1) : p.sourceAt (place), true, true)) ok = false;
    if (p.reversed) { std::reverse (l, l + count); std::reverse (r, r + count); }
    if (! p.mix.plain())
        for (int i = 0; i < count; ++i)
        {
            const float a = l[i], b = r[i];
            l[i] = p.mix.ll * a + p.mix.lr * b;
            r[i] = p.mix.rl * a + p.mix.rr * b;
        }
    if (p.ramps.empty())
    {
        if (std::abs (p.gain - 1) > 1e-9) out.applyGain ((float) p.gain);
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        const float g = (float) p.level ((double) (place + i));
        l[i] *= g;
        r[i] *= g;
    }
}

bool Reader::read (float* left, float* right, Frames start, int count)
{
    ok = true;
    std::fill (left, left + count, 0.0f);
    std::fill (right, right + count, 0.0f);
    const Frames stop = start + count, join = std::max<Frames> (1, std::llround (edit::kJoin * s.rate)), soft = std::max<Frames> (1, std::llround (edit::kStart * s.rate));
    size_t i = (size_t) std::max<std::ptrdiff_t> (0, std::upper_bound (starts.begin(), starts.end(), start) - starts.begin() - 1);
    for (; i < s.pieces.size() && starts[i] < stop; ++i)
    {
        const Piece& p = s.pieces[i];
        const Frames a = std::max (start, starts[i]), b = std::min (stop, starts[i] + p.length);
        if (b <= a) continue;
        float *l = left + (a - start), *r = right + (a - start);
        readPiece (p, a - starts[i], (int) (b - a), l, r);
        if (i == 0)
        {
            if (! edit::atSourceStart (p))
                for (Frames k = a; k < std::min (b, soft); ++k) { const float w = (float) k / (float) soft; l[k - a] *= w; r[k - a] *= w; }
        }
        else if (const Piece& before = s.pieces[i - 1]; ! edit::follows (before, p))
        {
            const Frames n = std::min (join, p.length), end = std::min (b, starts[i] + n);
            if (a < end)
            {
                const int m = (int) (end - a);
                for (auto& e : extra) e.resize ((size_t) m);
                readPiece (before, before.length + a - starts[i], m, extra[0].data(), extra[1].data());
                for (int k = 0; k < m; ++k)
                {
                    const float w = ((float) (a - starts[i] + k) + 0.5f) / (float) n;
                    l[k] = l[k] * w + extra[0][(size_t) k] * (1 - w);
                    r[k] = r[k] * w + extra[1][(size_t) k] * (1 - w);
                }
            }
        }
        if (i + 1 == s.pieces.size() && ! edit::atSourceEnd (p))
        {
            const Frames end = starts[i] + p.length, n = std::min (join, p.length);
            for (Frames k = std::max (a, end - n); k < b; ++k) { const float w = (float) (end - 1 - k) / (float) n; l[k - a] *= w; r[k - a] *= w; }
        }
    }
    if (s.channels == 1)                              // un son stereo colle dans un son mono
        for (int k = 0; k < count; ++k) left[k] = right[k] = 0.5f * (left[k] + right[k]);
    return ok;
}

// ------------------------------------------------------------------------------------------------ ouvrir
// Un fichier compresse, en WAV de travail (32 bits flottants : un MP3 peut depasser 0 dB). La duree annoncee d'un MP3 est parfois un
// peu trop longue : on garde alors ce qui se lit (wav_convert.h, de DAW Pulses, refuserait le fichier)
static std::string decode (juce::AudioFormatReader& file, const juce::File& to, bool& cutShort, const GoOn& goOn)
{
    if (! to.getParentDirectory().createDirectory()) return "cannot write the work file";
    to.deleteFile();
    const int channels = (int) std::min (2u, file.numChannels);
    std::unique_ptr<juce::OutputStream> stream (to.createOutputStream().release());
    if (stream == nullptr) return "cannot write the work file";
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (file.sampleRate).withNumChannels (channels).withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) return "cannot write the work file";
    constexpr int kBlock = 65536;
    juce::AudioBuffer<float> block (channels, kBlock);
    const Frames length = file.lengthInSamples;
    Frames got = 0;
    for (Frames at = 0; at < length; at += kBlock)
    {
        int n = (int) std::min<Frames> (kBlock, length - at);
        if (! goOn ((double) at / (double) length)) return kStopped;
        block.clear();
        const bool whole = file.read (&block, 0, n, at, true, channels > 1);
        if (! whole)                                  // ce qui manque est a zero
            while (n > 0 && block.getMagnitude (n - 1, 1) <= 0) --n;
        if (n > 0 && ! writer->writeFromAudioSampleBuffer (block, 0, n)) return "cannot write the work file: is the disk full?";
        got += n;
        if (! whole) break;
    }
    if (got == 0) return "cannot read this file";
    cutShort = (double) (length - got) > file.sampleRate;
    return writer->flush() ? "" : "cannot write the work file: is the disk full?";
}
static std::string scan (juce::AudioFormatReader& file, edit::Source& s, const GoOn& goOn)
{
    s.frames = file.lengthInSamples;
    s.rate = file.sampleRate;
    if (s.nativeRate <= 0) s.nativeRate = s.rate;
    s.channels = (int) std::min (2u, file.numChannels);
    s.peaks = {};
    constexpr int kBlock = 256 * edit::Peaks::kBin;
    juce::AudioBuffer<float> block (s.channels, kBlock);
    for (int c = 0; c < s.channels; ++c)
        for (auto* v : { &s.peaks.low[c], &s.peaks.high[c] }) v->reserve ((size_t) (s.frames / edit::Peaks::kBin + 1));
    for (Frames at = 0; at < s.frames; at += kBlock)
    {
        const int n = (int) std::min<Frames> (kBlock, s.frames - at);
        if (! goOn ((double) at / (double) s.frames)) return kStopped;
        if (! file.read (&block, 0, n, at, true, s.channels > 1)) return "cannot read this file to the end";
        for (int c = 0; c < s.channels; ++c)
            for (int i = 0; i < n; i += edit::Peaks::kBin)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (block.getReadPointer (c, i), std::min (edit::Peaks::kBin, n - i));
                s.peaks.low[c].push_back (range.getStart());
                s.peaks.high[c].push_back (range.getEnd());
            }
    }
    return {};
}
std::string reopen (edit::Source& s, const GoOn& goOn)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> file (formats.createReaderFor (fileOf (s.path)));
    if (file == nullptr || file->lengthInSamples <= 0) return "cannot read this file";
    return scan (*file, s, goOn);
}
std::string convert (const edit::Source& from, double rate, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn& goOn)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> file (formats.createReaderFor (fileOf (from.path)));
    if (file == nullptr || file->lengthInSamples <= 0) return "cannot read this file";
    const juce::File to = fileOf (workFile);
    to.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (to.createOutputStream().release());
    if (stream == nullptr) return "cannot write the work file";
    const int channels = from.channels;
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr) return "cannot write the work file";
    const Resampler change (from.rate, rate);
    const Frames length = std::max<Frames> (1, std::llround ((double) from.frames * rate / from.rate));
    constexpr int kBlock = 16384;
    juce::AudioBuffer<float> out (channels, kBlock), in;
    std::string error;
    for (Frames at = 0; error.empty() && at < length; at += kBlock)
    {
        const int n = (int) std::min<Frames> (kBlock, length - at);
        const Frames first = (Frames) std::floor (change.placeOf (at)) - change.margin(), last = (Frames) std::floor (change.placeOf (at + n)) + change.margin();
        in.setSize (channels, (int) (last - first + 1), false, false, true);
        if (! goOn (0.8 * (double) at / (double) length)) error = kStopped;
        else if (! file->read (&in, 0, in.getNumSamples(), first, true, channels > 1)) error = "cannot read this file";        // hors du fichier : silence
        else
        {
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < n; ++i) out.setSample (c, i, change.at (in.getReadPointer (c), first, change.placeOf (at + i)));
            if (! writer->writeFromAudioSampleBuffer (out, 0, n)) error = "cannot write the work file: is the disk full?";
        }
    }
    if (error.empty() && ! writer->flush()) error = "cannot write the work file: is the disk full?";
    writer.reset();
    auto s = std::make_shared<edit::Source>();
    s->original = from.original;
    s->name = from.name;
    s->nativeRate = from.nativeRate > 0 ? from.nativeRate : from.rate;
    s->cutShort = from.cutShort;
    s->path = workFile;
    if (error.empty()) error = reopen (*s, [&] (double p) { return goOn (0.8 + 0.2 * p); });
    if (error.empty()) result = s;
    else to.deleteFile();
    return error;
}
static std::string openNative (const std::string& name, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn& goOn);
std::string open (const std::string& name, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn& goOn, double rate)
{
    if (rate <= 0) return openNative (name, workFile, result, goOn);
    std::shared_ptr<edit::Source> own;
    if (const auto e = openNative (name, workFile, own, [&] (double p) { return goOn (0.5 * p); }); ! e.empty()) return e;
    if (std::abs (own->rate - rate) < 0.5) { result = own; return {}; }
    const std::string error = convert (*own, rate, workFile + ".rate.wav", result, [&] (double p) { return goOn (0.5 + 0.5 * p); });
    if (own->path != own->original) fileOf (own->path).deleteFile();
    return error;
}
static std::string openNative (const std::string& name, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn& goOn)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const juce::File from = fileOf (name);
    auto s = std::make_shared<edit::Source>();
    s->original = s->path = name;
    s->name = text (from.getFileName());
    std::unique_ptr<juce::AudioFormatReader> file (formats.createReaderFor (from));
    if (file == nullptr || file->lengthInSamples <= 0) return "cannot read this file";
    const auto kind = file->getFormatName();
    const bool direct = kind.startsWithIgnoreCase ("WAV") || kind.startsWithIgnoreCase ("AIFF");
    if (! direct)                                     // compresse : on ne peut pas aller vite a un endroit precis
    {
        if (const auto error = decode (*file, fileOf (workFile), s->cutShort, [&] (double p) { return goOn (0.7 * p); }); ! error.empty())
        {
            fileOf (workFile).deleteFile();
            return error;
        }
        if (kind.startsWithIgnoreCase ("MP3")) s->cutShort = false;                    // sa duree annoncee n'est qu'une estimation
        s->path = workFile;
    }
    const std::string error = reopen (*s, [&] (double p) { return goOn (direct ? p : 0.7 + 0.3 * p); });
    if (error.empty()) result = s;
    else if (! direct) fileOf (workFile).deleteFile();
    return error;
}

// ------------------------------------------------------------------------------------------------ mesurer, exporter
std::string measure (const edit::Sound& sound, Frames a, Frames b, Level& result, const GoOn& goOn)
{
    Reader reader (sound);
    Loudness loud (sound.rate);
    constexpr int kBlock = 32768;
    std::vector<float> l (kBlock), r (kBlock);
    result = {};
    for (Frames at = a; at < b; at += kBlock)
    {
        const int n = (int) std::min<Frames> (kBlock, b - at);
        if (! goOn ((double) (at - a) / (double) (b - a))) return kStopped;
        if (! reader.read (l.data(), r.data(), at, n)) return "cannot read the sound file";
        const auto left = juce::FloatVectorOperations::findMinAndMax (l.data(), n), right = juce::FloatVectorOperations::findMinAndMax (r.data(), n);
        result.left = std::max ({ result.left, -left.getStart(), left.getEnd() });
        result.right = std::max ({ result.right, -right.getStart(), right.getEnd() });
        loud.add (l.data(), r.data(), n);
    }
    result.lufs = loud.lufs();
    return {};
}
std::string peak (const edit::Sound& sound, Frames a, Frames b, float& result, const GoOn& goOn)
{
    Level level;
    const auto error = measure (sound, a, b, level, goOn);
    result = level.peak();
    return error;
}

static bool isOne (float x) { return ! (x < 1) && ! (x > 1); }
SongReader::SongReader (const edit::Song& s)
{
    if (edit::needsDesk (s))
    {
        desk = std::make_unique<Desk> (s, true);
        for (const edit::Track& t : s.tracks) list.push_back ({ std::make_unique<Reader> (t.sound), {} });
        return;
    }
    for (size_t i = 0; i < s.tracks.size(); ++i)
        if (const edit::Sides g = edit::heardLevel (s, i); g.l > 0 || g.r > 0) list.push_back ({ std::make_unique<Reader> (s.tracks[i].sound), g });
    if (s.mixing) master = (float) edit::gainOf (s.master);
}
SongReader::~SongReader() = default;
bool SongReader::read (float* left, float* right, Frames start, int count)
{
    if (desk != nullptr)
    {
        bool good = true;
        const int late = desk->latency();
        const auto pull = [&] (Frames from) { return [&good, this, from] (size_t i, float* x, float* y, int n) { good &= list[i].reader->read (x, y, from, n); }; };
        if (start != next)
        {
            desk->reset();
            float x[kChunk], y[kChunk];
            for (int done = 0; done < late; done += kChunk) { const int n = std::min (kChunk, late - done); desk->run (x, y, n, start + done, pull (start + done)); }
        }
        for (int done = 0; done < count; done += kChunk) { const int n = std::min (kChunk, count - done); desk->run (left + done, right + done, n, start + late + done, pull (start + late + done)); }
        next = start + count;
        wrong = desk->trouble();
        return good && wrong.empty();
    }
    if (list.size() == 1 && isOne (master) && isOne (list[0].level.l) && isOne (list[0].level.r)) return list[0].reader->read (left, right, start, count);           // au bit pres
    std::fill (left, left + count, 0.0f);
    std::fill (right, right + count, 0.0f);
    l.resize ((size_t) count);
    r.resize ((size_t) count);
    bool ok = true;
    for (One& one : list)
    {
        ok &= one.reader->read (l.data(), r.data(), start, count);
        juce::FloatVectorOperations::addWithMultiply (left, l.data(), one.level.l * master, count);
        juce::FloatVectorOperations::addWithMultiply (right, r.data(), one.level.r * master, count);
    }
    return ok;
}

Frames tailOf (const edit::Song& s)
{
    const Frames end = s.length(), most = std::llround (10 * s.rate()), before = std::llround (15 * s.rate()), quiet = std::llround (0.5 * s.rate());
    if (! edit::hasEffects (s) || end <= 0) return 0;
    SongReader reader (s);
    std::vector<float> l (4096), r (4096);
    for (Frames at = std::max<Frames> (0, end - before); at < end; )                 // les 15 dernieres secondes suffisent
    {
        const int n = (int) std::min<Frames> (4096, end - at);
        if (! reader.read (l.data(), r.data(), at, n)) return 0;
        at += n;
    }
    Frames last = 0;
    for (Frames at = 0; at < most && at - last < quiet; at += 4096)
    {
        reader.read (l.data(), r.data(), end + at, 4096);
        for (int i = 0; i < 4096; ++i) if (std::max (std::abs (l[(size_t) i]), std::abs (r[(size_t) i])) > 0.0003f) last = at + i;             // -70 dB
    }
    return last == 0 ? 0 : std::min<Frames> (most, last + std::llround (0.1 * s.rate()));
}

const char* extensionOf (Kind k) { return k == aiff ? ".aiff" : k == flac ? ".flac" : k == mp3 ? ".mp3" : k == ogg ? ".ogg" : ".wav"; }

// Ce qui ecrit un fichier, bloc par bloc : JUCE, ou LAME pour le MP3
struct Output
{
    virtual ~Output() = default;
    virtual bool write (juce::AudioBuffer<float>&, int count) = 0;
    virtual bool finish() = 0;
};
struct JuceOutput : Output
{
    std::unique_ptr<juce::AudioFormatWriter> writer;
    bool write (juce::AudioBuffer<float>& b, int n) override { return writer->writeFromAudioSampleBuffer (b, 0, n); }
    bool finish() override { writer.reset(); return true; }
};
struct LameOutput : Output
{
    std::unique_ptr<juce::OutputStream> stream;
    lame_t lame = lame_init();
    std::vector<unsigned char> bytes;
    juce::int64 begin = 0;
    ~LameOutput() override { if (lame != nullptr) lame_close (lame); }
    bool prepare (double rate, int channels, const Format& f)
    {
        if (lame == nullptr) return false;
        const int in = juce::roundToInt (rate);
        lame_set_in_samplerate (lame, in);            // un MP3 ne va pas au-dela de 48 kHz ; en dessous de 32, le debit serait limite
        lame_set_out_samplerate (lame, in == 32000 || in == 44100 || in == 48000 ? in : in % 11025 == 0 ? 44100 : 48000);
        lame_set_num_channels (lame, channels);
        lame_set_mode (lame, channels == 1 ? MONO : JOINT_STEREO);
        lame_set_VBR (lame, vbr_off);
        lame_set_brate (lame, f.kbps);
        lame_set_quality (lame, 2);
        lame_set_bWriteVbrTag (lame, 1);              // la duree exacte
        if (lame_init_params (lame) < 0) return false;
        const auto id3 = tagging::id3 (f.tags);
        if (! id3.empty() && ! stream->write (id3.data(), id3.size())) return false;
        begin = stream->getPosition();
        return true;
    }
    bool put (int n) { return n >= 0 && (n == 0 || stream->write (bytes.data(), (size_t) n)); }
    bool write (juce::AudioBuffer<float>& b, int n) override
    {
        bytes.resize ((size_t) (n * 2 + 8192));
        const float* l = b.getReadPointer (0);
        const float* r = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
        return put (lame_encode_buffer_ieee_float (lame, l, r, n, bytes.data(), (int) bytes.size()));
    }
    bool finish() override
    {
        bytes.resize (16384);
        if (! put (lame_encode_flush (lame, bytes.data(), (int) bytes.size()))) return false;
        const size_t n = lame_get_lametag_frame (lame, bytes.data(), bytes.size());
        if (n > 0 && n <= bytes.size() && (! stream->setPosition (begin) || ! stream->write (bytes.data(), n))) return false;
        stream->flush();
        auto* file = dynamic_cast<juce::FileOutputStream*> (stream.get());
        return file == nullptr || file->getStatus().wasOk();
    }
};
std::string save (const edit::Song& whole, Frames a, Frames b, const std::string& name, Format format, float& loudest, const GoOn& goOn, Frames tail)
{
    edit::Song song = whole;
    b = std::min (b, whole.length());
    if (a > 0 || b < whole.length()) for (edit::Track& t : song.tracks) edit::trim (t.sound, a, std::max (a, b));                    // une partie : ses bords sont adoucis aussi
    const Frames length = b - a + std::max<Frames> (0, tail), fade = std::min<Frames> (tail, std::llround (song.rate() * ((double) tail > 9.9 * song.rate() ? 2 : 0.1)));
    struct { double rate; int channels; } const sound { song.rate(), song.channels() };
    if (length <= 0) return "nothing to export";
    const juce::File to = fileOf (name), part = to.getSiblingFile (to.getFileName() + ".part");
    if (! to.getParentDirectory().createDirectory()) return "cannot write in the folder";
    part.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (part.createOutputStream().release());
    if (stream == nullptr) return "cannot write in the folder";
    std::unique_ptr<juce::AudioFormat> kind;
    using Options = juce::AudioFormatWriterOptions;
    auto options = Options {}.withSampleRate (sound.rate).withNumChannels (sound.channels).withBitsPerSample (format.bits);
    if (format.kind == wav)
    {
        kind = std::make_unique<juce::WavAudioFormat>();
        options = options.withSampleFormat (format.bits == 32 ? Options::SampleFormat::floatingPoint : Options::SampleFormat::integral);
    }
    else if (format.kind == aiff) kind = std::make_unique<juce::AiffAudioFormat>();
    else if (format.kind == flac) { kind = std::make_unique<juce::FlacAudioFormat>(); options = options.withQualityOptionIndex (5); }
    else if (format.kind == ogg)
    {
        kind = std::make_unique<juce::OggVorbisAudioFormat>();
        options = options.withBitsPerSample (32).withQualityOptionIndex (format.kbps >= 320 ? 9 : format.kbps >= 192 ? 6 : 4);
        std::unordered_map<juce::String, juce::String> words;
        const auto word = [&] (const char* id, const std::string& t) { if (! t.empty()) words[id] = juce::String::fromUTF8 (t.c_str()); };
        word (juce::OggVorbisAudioFormat::id3title, format.tags.title);
        word (juce::OggVorbisAudioFormat::id3artist, format.tags.artist);
        word (juce::OggVorbisAudioFormat::id3album, format.tags.album);
        if (format.tags.track > 0) word (juce::OggVorbisAudioFormat::id3trackNumber, std::to_string (format.tags.track));
        options = options.withMetadataValues (words);
    }
    std::unique_ptr<Output> writer;
    std::string error;
    if (format.kind == mp3)
    {
        auto o = std::make_unique<LameOutput>();
        o->stream = std::move (stream);
        if (! o->prepare (sound.rate, sound.channels, format)) error = "cannot write this format";
        writer = std::move (o);
    }
    else
    {
        auto o = std::make_unique<JuceOutput>();
        o->writer = kind->createWriterFor (stream, options);
        if (o->writer == nullptr) error = "cannot write this format";
        writer = std::move (o);
    }
    loudest = 0;
    if (error.empty())
    {
        SongReader reader (song);
        constexpr int kBlock = 32768;
        juce::AudioBuffer<float> block (2, kBlock);
        for (Frames at = 0; error.empty() && at < length; at += kBlock)
        {
            const int n = (int) std::min<Frames> (kBlock, length - at);
            if (! goOn ((double) at / (double) length)) error = kStopped;
            else if (! reader.read (block.getWritePointer (0), block.getWritePointer (1), at, n)) error = reader.trouble().empty() ? "cannot read the sound file" : reader.trouble();
            else
            {
                if (at + n > length - fade)           // un echo sans fin s'eteint quand meme
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
                        if (const Frames left = length - at - i; left < fade) block.getWritePointer (c)[i] *= (float) left / (float) fade;
                loudest = std::max (loudest, block.getMagnitude (0, n));
                juce::AudioBuffer<float> out (block.getArrayOfWritePointers(), sound.channels, n);
                if (! writer->write (out, n)) error = "cannot write: is the disk full?";
            }
        }
        if (error.empty() && ! writer->finish()) error = "cannot write: is the disk full?";
    }
    writer.reset();
    stream.reset();
    if (error.empty() && format.kind == flac && ! tagging::flac (part, format.tags)) error = "cannot write: is the disk full?";
    if (error.empty() && kind != nullptr)             // relu : la bonne duree, sinon il n'est pas entier (l'ecriture d'un AIFF ne dit pas tout)
    {
        std::unique_ptr<juce::AudioFormatReader> check (kind->createReaderFor (part.createInputStream().release(), true));
        if (check == nullptr || check->lengthInSamples != length) error = "the file could not be written completely: is the disk full?";
    }
    if (error.empty() && ! part.moveFileTo (to)) error = "cannot write in the folder";
    if (! error.empty()) part.deleteFile();
    return error;
}

// ------------------------------------------------------------------------------------------------ la forme d'onde
std::vector<Column> columns (const edit::Sound& s, double from, double per, int count, Reader* reader)
{
    std::vector<Column> list ((size_t) std::max (0, count));
    const Frames length = s.length();
    if (per < edit::Peaks::kBin && reader != nullptr)
    {
        const Frames start = (Frames) std::floor (from);
        const int n = (int) std::ceil (count * per) + 2;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        if (! reader->read (l.data(), r.data(), start, n)) return list;
        for (int x = 0; x < count; ++x)
        {
            const Frames a = (Frames) std::floor (from + x * per), b = std::max (a + 1, (Frames) std::floor (from + (x + 1) * per));
            if (a >= length || b <= 0) continue;
            Column& c = list[(size_t) x];
            c.any = true;
            const std::vector<float>* sides[2] = { &l, &r };
            for (int side = 0; side < 2; ++side)
            {
                const auto first = sides[side]->begin() + (a - start), last = sides[side]->begin() + std::min<Frames> (n, b + 1 - start);
                const auto [low, high] = std::minmax_element (first, last);          // + 1 : les colonnes se touchent
                c.low[side] = *low;
                c.high[side] = *high;
            }
        }
        return list;
    }
    size_t i = 0;
    Frames start = 0;
    for (int x = 0; x < count; ++x)
    {
        const Frames a = std::max<Frames> (0, (Frames) (from + x * per)), b = std::min (length, std::max (a + 1, (Frames) (from + (x + 1) * per)));
        if (a >= b) continue;
        while (i < s.pieces.size() && start + s.pieces[i].length <= a) start += s.pieces[i++].length;
        Column& c = list[(size_t) x];
        c.any = true;
        bool first = true;
        Frames at = start;
        for (size_t k = i; k < s.pieces.size() && at < b; at += s.pieces[k++].length)
        {
            const Piece& p = s.pieces[k];
            const Frames pa = std::max (a, at) - at, pb = std::min (b, at + p.length) - at;
            if (p.source == nullptr || pb <= pa) { if (first) first = false; else for (int side = 0; side < 2; ++side) { c.low[side] = std::min (c.low[side], 0.0f); c.high[side] = std::max (c.high[side], 0.0f); } continue; }
            const float g = (float) p.level (0.5 * (double) (pa + pb));
            const Frames s1 = p.sourceAt (pa), s2 = p.sourceAt (pb - 1);
            const size_t bin1 = (size_t) (std::min (s1, s2) / edit::Peaks::kBin), bin2 = (size_t) (std::max (s1, s2) / edit::Peaks::kBin);
            float in[2][2];                           // [cote][bas, haut] du fichier
            for (int side = 0; side < 2; ++side)
            {
                const auto& low = p.source->peaks.low[p.source->channels > 1 ? side : 0];
                const auto& high = p.source->peaks.high[p.source->channels > 1 ? side : 0];
                float lo = 1e9f, hi = -1e9f;
                for (size_t bin = bin1; bin <= bin2 && bin < low.size(); ++bin) { lo = std::min (lo, low[bin]); hi = std::max (hi, high[bin]); }
                if (hi < lo) lo = hi = 0;
                in[side][0] = lo * g;
                in[side][1] = hi * g;
            }
            const edit::Mix m = s.channels == 1 ? edit::after (edit::kMono, p.mix) : p.mix;
            for (int side = 0; side < 2; ++side)
            {
                const float a1 = side == 0 ? m.ll : m.rl, a2 = side == 0 ? m.lr : m.rr;
                float lo = a1 * in[0][0] + a2 * in[1][0], hi = a1 * in[0][1] + a2 * in[1][1];                // les melanges ne sont jamais negatifs
                c.low[side] = first ? lo : std::min (c.low[side], lo);
                c.high[side] = first ? hi : std::max (c.high[side], hi);
            }
            first = false;
        }
    }
    return list;
}

// ------------------------------------------------------------------------------------------------ la lecture
bool Player::silentForTests = false;
int Player::testPairs = 2;

namespace
{
double nowSeconds() { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); }
// L'heure d'un bloc, en secondes. macOS dit quand son premier echantillon sort ou est entre ; ailleurs, on prend l'heure qu'il est
double timeOf (const juce::AudioIODeviceCallbackContext& c, double without) { return c.hostTimeNs != nullptr ? (double) *c.hostTimeNs * 1e-9 : without; }

// Le montage pour la carte son : apres `b`, en boucle, on revient a `a`
class SoundSource : public juce::PositionableAudioSource
{
public:
    SoundSource (const edit::Sound& s, Frames from, Frames to, bool l) : reader (s), a (from), b (to), loop (l && to > from) {}
    Frames placeOf (Frames p) const { return loop && p >= b ? a + (p - b) % (b - a) : std::min (p, b); }
    void prepareToPlay (int, double) override {}
    void releaseResources() override {}
    void setNextReadPosition (juce::int64 p) override { next = p; }
    juce::int64 getNextReadPosition() const override { return next; }
    juce::int64 getTotalLength() const override { return loop ? std::numeric_limits<juce::int64>::max() / 4 : b; }
    bool isLooping() const override { return loop; }
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        info.clearActiveBufferRegion();
        float* l = info.buffer->getWritePointer (0, info.startSample);
        float* r = info.buffer->getWritePointer (1, info.startSample);
        for (int done = 0; done < info.numSamples;)
        {
            const Frames p = next + done, at = placeOf (p);
            if (at >= b) break;                       // la fin : silence
            const int n = (int) std::min<Frames> (info.numSamples - done, b - at);
            reader.read (l + done, r + done, at, n);
            done += n;
        }
        next += info.numSamples;
    }

private:
    Reader reader;
    const Frames a, b;
    const bool loop;
    std::atomic<juce::int64> next { 0 };
};
// Les pistes ensemble. Chacune est lue d'avance ; volumes et pan sont appliques au dernier moment : un reglage s'entend tout de suite
class MixSource : public juce::PositionableAudioSource
{
public:
    // tail : apres `b`, laisse finir les echos. endless : une prise peut depasser la fin du morceau
    struct Range { Frames a = 0, b = 0; bool loop = false; Frames count = 0; bool endless = false, tail = false; };
    MixSource (const edit::Song& s, Range w, juce::TimeSliceThread& disk, Outs o) : range (w), rate (s.rate()), outs (o), desk (s, false, o), strips (s.tracks.size()), wait (w.count)
    {
        range.loop = w.loop && w.b > w.a;
        for (Strip& x : strips)
        {
            const size_t i = (size_t) (&x - strips.data());
            x.sound = std::make_unique<SoundSource> (s.tracks[i].sound, w.a, w.b, w.loop);
            x.ahead = std::make_unique<juce::BufferingAudioSource> (x.sound.get(), disk, false, (int) (s.rate() * 1.5), 2);
        }
        set (s);
        for (auto& x : tap) x.resize (kTap);
    }
    void set (const edit::Song& s) { desk.set (s); bpm = s.tempo; time = s.time; }
    Frames placeOf (Frames p) const { return strips.front().sound->placeOf (p); }
    void prepareToPlay (int n, double r) override { for (Strip& x : strips) x.ahead->prepareToPlay (n, r); }
    void releaseResources() override { for (Strip& x : strips) x.ahead->releaseResources(); }
    void setNextReadPosition (juce::int64 p) override { next = p; for (Strip& x : strips) x.ahead->setNextReadPosition (p); }
    juce::int64 getNextReadPosition() const override { return next; }
    juce::int64 getTotalLength() const override { return range.loop || range.endless ? std::numeric_limits<juce::int64>::max() / 4 : range.b + (range.tail ? std::llround (10 * rate) : 0); }
    bool isLooping() const override { return range.loop; }
    bool finished() const { return over; }            // l'echo s'est eteint
    // L'heure de sortie du premier echantillon du morceau, decompte passe (AE4b2)
    const double* clock = nullptr;
    std::atomic<double> firstAt { -1.0 };
    // Avant de partir : attend le disque, et avale le retard des effets
    void waitReady()
    {
        juce::AudioBuffer<float> first (2, 4096);
        for (Strip& x : strips) x.ahead->waitForNextAudioBlockReady (juce::AudioSourceChannelInfo (first), 500);
        desk.reset();
        float x[kChunk], y[kChunk];
        for (int late = desk.latency(), done = 0; done < late; done += kChunk) mix (x, y, std::min (kChunk, late - done), next + done);
    }
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        const juce::ScopedNoDenormals fast;
        if (firstAt < 0 && clock != nullptr) firstAt = *clock + (double) wait / rate;
        info.clearActiveBufferRegion();
        desk.until = juce::Time::getMillisecondCounterHiRes() + 650.0 * info.numSamples / rate;     // les plugins : au plus deux tiers du bloc, ensemble
        for (int done = 0; done < info.numSamples;)
        {
            float l[kChunk], r[kChunk], tick[kChunk];
            bool aside = false;                       // des pistes ou des bus vont ailleurs que dans le Master
            int n = std::min (info.numSamples - done, kChunk);
            Frames p = next;                          // pour le metronome : negatif pendant le decompte
            if (wait > 0)
            {
                n = (int) std::min<Frames> (n, wait);
                std::fill (l, l + n, 0.0f);
                std::fill (r, r + n, 0.0f);
                p = next - wait;
                wait -= n;
            }
            else
            {
                mix (l, r, n, next + desk.latency());
                float loud = 0;
                for (int i = 0; i < n; ++i) loud = std::max ({ loud, std::abs (l[i]), std::abs (r[i]) });
                for (const Desk::Pair& x : desk.pairs) if (x.used) for (size_t i = 0; i < (size_t) n; ++i) loud = std::max ({ loud, std::abs (x.l[i]), std::abs (x.r[i]) });
                aside = true;
                if (range.tail && next >= range.b) { quiet = loud < 0.0005f ? quiet + n : 0; if ((double) quiet > 0.4 * rate) over = true; }
                listen (l, r, n);
                next += n;
            }
            juce::AudioBuffer<float>& to = *info.buffer;
            const int at = info.startSample + done, wide = to.getNumChannels();
            const auto send = [&] (int pair, const float* x, const float* y) { if (wide < 2) to.addFrom (0, at, x, n); else if (2 * pair + 1 < wide) { to.addFrom (2 * pair, at, x, n); to.addFrom (2 * pair + 1, at, y, n); } };
            if (const float v = click; v > 0)
            {
                for (int i = 0; i < n; ++i) tick[i] = v * beats::click (range.loop ? placeOf (p + i) : p + i, bpm, time, rate);
                const int way = clickOut, pair = edit::pairOf (way);
                const bool other = pair >= 0 && pair < outs.have && (pair != outs.main || way < edit::kBoth);
                if (! other || way > edit::kBoth) send (outs.main, tick, tick);
                if (other) send (pair, tick, tick);
            }
            send (outs.main, l, r);
            if (aside) for (size_t k = 0; k < desk.pairs.size(); ++k) if (desk.pairs[k].used) send ((int) k, desk.pairs[k].l.data(), desk.pairs[k].r.data());
            done += n;
        }
    }
    // Lu par la fenetre : le niveau percu, depuis Play
    void drain (Loudness& loud)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        loud.add (tap[0].data() + s1, tap[1].data() + s1, n1);
        loud.add (tap[0].data() + s2, tap[1].data() + s2, n2);
        fifo.finishedRead (n1 + n2);
    }
    std::atomic<float> peak[2] { 0.0f, 0.0f }, click { 0.0f };
    std::atomic<int> clickOut { 0 };
    std::vector<std::pair<float, float>> buses() { std::vector<std::pair<float, float>> all; for (size_t b = 0; b < edit::kBuses; ++b) all.push_back (desk.busPeak (b)); return all; }
    std::vector<std::pair<float, float>> tracks() { std::vector<std::pair<float, float>> all; for (size_t i = 0; i < desk.size(); ++i) all.push_back (desk.peak (i)); return all; }

private:
    void mix (float* l, float* r, int n, Frames place)
    {
        desk.run (l, r, n, placeOf (place), [this] (size_t i, float* x, float* y, int count)
        {
            float* both[2] = { x, y };
            juce::AudioBuffer<float> b (both, 2, count);
            strips[i].ahead->getNextAudioBlock (juce::AudioSourceChannelInfo (b));                                 // lue aussi quand elle est muette : elle reste en place
        });
    }
    void listen (const float* l, const float* r, int n)                              // pour les vumetres
    {
        const float* sides[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float loud = 0;
            for (int i = 0; i < n; ++i) loud = std::max (loud, std::abs (sides[c][i]));
            for (float before = peak[c]; loud > before && ! peak[c].compare_exchange_weak (before, loud);) {}
        }
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int c = 0; c < 2; ++c) { std::copy (sides[c], sides[c] + n1, tap[c].begin() + s1); std::copy (sides[c] + n1, sides[c] + n1 + n2, tap[c].begin() + s2); }
        fifo.finishedWrite (n1 + n2);
    }
    struct Strip { std::unique_ptr<SoundSource> sound; std::unique_ptr<juce::BufferingAudioSource> ahead; };
    Range range;
    const double rate;
    const Outs outs;
    Desk desk;
    std::vector<Strip> strips;
    Frames wait = 0, quiet = 0;
    std::atomic<bool> over { false };
    std::atomic<double> bpm { 120 };
    std::atomic<int> time { 0 };
    std::atomic<juce::int64> next { 0 };
    static constexpr int kTap = 1 << 16;
    juce::AbstractFifo fifo { kTap };
    std::vector<float> tap[2];
};
}

// Ce que la carte joue en plus du montage : l'entree (Monitor) et le bip d'essai
namespace
{
class ExtraSource : public juce::AudioSource
{
public:
    void prepareToPlay (int, double r) override { rate = r; }
    void releaseResources() override {}
    // Depuis l'entree. Trop plein (deux horloges differentes) : le surplus est oublie
    void push (const float* l, const float* r, int n, double from)
    {
        if (! monitor) return;
        inRate = from;
        inBlock = n;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) { ring[0][(size_t) (s1 + i)] = l[i]; ring[1][(size_t) (s1 + i)] = r[i]; }
        for (int i = 0; i < n2; ++i) { ring[0][(size_t) (s2 + i)] = l[n1 + i]; ring[1][(size_t) (s2 + i)] = r[n1 + i]; }
        fifo.finishedWrite (n1 + n2);
    }
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        info.clearActiveBufferRegion();
        const int wide = info.buffer->getNumChannels(), to = first + 1 < wide ? first.load() : 0;
        float* out[2] = { info.buffer->getWritePointer (to, info.startSample), info.buffer->getWritePointer (wide > 1 ? to + 1 : 0, info.startSample) };
        if (monitor)
        {
            const double step = rate > 0 ? inRate.load() / rate : 1;
            const int need = (int) std::ceil (info.numSamples * step) + 2, lead = need + std::max (need, inBlock.load());      // un peu d'avance, sinon des trous
            if (! flowing && fifo.getNumReady() >= lead) flowing = true;
            if (flowing && fifo.getNumReady() < need) flowing = false;
            if (flowing)
            {
                if (fifo.getNumReady() > lead * 3) skip (fifo.getNumReady() - lead);                    // le retard ne s'accumule pas
                for (int i = 0; i < info.numSamples; ++i)
                {
                    for (; place >= 1; place -= 1) skip (1);
                    int s1, n1, s2, n2;
                    fifo.prepareToRead (2, s1, n1, s2, n2);
                    const size_t a = (size_t) s1, b = (size_t) (n1 > 1 ? s1 + 1 : s2);
                    for (int c = 0; c < 2; ++c) out[c][i] += (float) (ring[c][a] * (1 - place) + ring[c][b] * place);
                    place += step;
                }
            }
        }
        for (int i = 0; i < info.numSamples && beep > 0; ++i)
        {
            const double total = rate * 0.5, t = total - beep;
            const float g = (float) (0.2 * std::min ({ 1.0, t / 400, beep / 400 }) * std::sin (2 * juce::MathConstants<double>::pi * 440 * t / rate));
            out[0][i] += g;
            if (out[1] != out[0]) out[1][i] += g;
            beep = beep - 1;
        }
    }
    void ring440() { beep = rate * 0.5; }
    std::atomic<bool> monitor { false };
    std::atomic<int> first { 0 };                     // la sortie du Master

private:
    void skip (int n) { fifo.finishedRead (std::min (n, fifo.getNumReady())); }
    static constexpr int kRing = 1 << 15;
    juce::AbstractFifo fifo { kRing };
    std::vector<float> ring[2] { std::vector<float> (kRing), std::vector<float> (kRing) };
    std::atomic<double> rate { 44100 }, inRate { 44100 }, beep { 0 };
    std::atomic<int> inBlock { 0 };
    double place = 0;
    bool flowing = false;
};

// L'entree : niveau, cretes pour le dessin, et le fichier (ecrit par une autre tache, jamais par celle de la carte)
class InputCallback : public juce::AudioIODeviceCallback
{
public:
    explicit InputCallback (ExtraSource& e) : extra (e) {}
    void audioDeviceIOCallbackWithContext (const float* const* in, int channels, float* const* out, int outs, int n, const juce::AudioIODeviceCallbackContext& context) override
    {
        for (int c = 0; c < outs; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
        if (channels < 1 || in[0] == nullptr) return;
        const float* sides[2] = { in[0], channels > 1 && in[1] != nullptr ? in[1] : in[0] };
        float loud = 0;
        for (int c = 0; c < std::min (2, channels); ++c)
        {
            const auto r = juce::FloatVectorOperations::findMinAndMax (sides[c], n);
            loud = std::max ({ loud, -r.getStart(), r.getEnd() });
        }
        for (float was = peak; loud > was && ! peak.compare_exchange_weak (was, loud);) {}
        extra.push (sides[0], sides[1], n, rate);
        const juce::SpinLock::ScopedTryLockType mine (lock);                          // pris seulement au debut et a la fin d'une prise
        if (! mine.isLocked() || writer == nullptr) return;
        if (firstAt < 0) { firstAt = timeOf (context, nowSeconds() - n / rate); stamped = context.hostTimeNs != nullptr; }
        if (! writer->write (sides, n)) lost += n;
        for (int i = 0; i < n; ++i)
        {
            low = std::min ({ low, sides[0][i], sides[1][i] });
            high = std::max ({ high, sides[0][i], sides[1][i] });
            if (++inBin == edit::Peaks::kBin)
            {
                int s1, n1, s2, n2;
                bins.prepareToWrite (1, s1, n1, s2, n2);
                if (n1 > 0) { lows[(size_t) s1] = low; highs[(size_t) s1] = high; bins.finishedWrite (1); }
                low = high = 0;
                inBin = 0;
            }
        }
        frames += n;
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { rate = d->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}

    ExtraSource& extra;
    std::atomic<float> peak { 0 };
    std::atomic<double> rate { 44100 }, firstAt { -1.0 };                 // firstAt : l'heure du premier echantillon de la prise
    std::atomic<bool> stamped { false };
    juce::SpinLock lock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    std::atomic<juce::int64> frames { 0 }, lost { 0 };
    static constexpr int kBins = 1 << 14;             // plus d'une minute sans etre lu
    juce::AbstractFifo bins { kBins };
    std::vector<float> lows = std::vector<float> (kBins), highs = std::vector<float> (kBins);
    float low = 0, high = 0;
    int inBin = 0;
};
}

namespace
{
// Entre la carte et le lecteur : note l'heure de chaque bloc
class CardCallback : public juce::AudioIODeviceCallback
{
public:
    explicit CardCallback (juce::AudioSourcePlayer& p) : next (p) {}
    void audioDeviceIOCallbackWithContext (const float* const* in, int ins, float* const* out, int outs, int n, const juce::AudioIODeviceCallbackContext& context) override
    {
        clock = timeOf (context, nowSeconds());
        next.audioDeviceIOCallbackWithContext (in, ins, out, outs, n, context);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { next.audioDeviceAboutToStart (d); }
    void audioDeviceStopped() override { next.audioDeviceStopped(); }
    double clock = 0;                                 // lue par la meme tache

private:
    juce::AudioSourcePlayer& next;
};
// Le chemin entre la carte et la prise. Sur Mac, l'heure donnee compte deja le bloc : on ne l'ajoute pas deux fois
double pathOf (juce::AudioIODevice& d, bool in, bool stamped)
{
    const int n = (in ? d.getInputLatencyInSamples() : d.getOutputLatencyInSamples()) - (stamped ? d.getCurrentBufferSizeSamples() : 0);
    return std::max (0, n) / std::max (1.0, d.getCurrentSampleRate());
}
}

struct Player::Inside
{
    juce::ScopedJuceInitialiser_GUI juce;             // apres QApplication : JUCE se glisse dans la boucle de Qt, sans la remplacer
    juce::OwnedArray<juce::AudioIODeviceType> kinds;
    std::unique_ptr<juce::AudioIODevice> device;
    juce::TimeSliceThread disk { "Sound reader" };
    juce::AudioSourcePlayer card;
    CardCallback timed { card };
    std::optional<double> lead;
    bool along = false, clicking = false;             // along : la prise en cours est jouee par-dessus les pistes
    float clickVolume = 0;
    double counting = 0;                              // secondes de decompte (tests)
    juce::AudioTransportSource transport;
    juce::MixerAudioSource both;                      // le montage, et ce qui s'y ajoute
    ExtraSource extra;
    juce::TimeSliceThread writing { "Take writer" };
    InputCallback ear { extra };
    std::unique_ptr<juce::AudioIODevice> mic;
    Player::Input chosen;
    std::string micOpened, takeFile;
    int firstOut = 0, clickOut = 0;
    int has = 0, opens = 0;                           // ce que la carte a de sorties (0 : pas encore demande), et combien sont ouvertes
    bool elsewhere = false;                           // une autre carte que celle choisie : 1-2
    bool taking = false;
    double tookAt = 0;                                // sans carte (tests)
    edit::Frames peaksGiven = 0;
    std::unique_ptr<MixSource> source;
    std::unique_ptr<Loudness> loud;                   // depuis Play
    float testLevel = 0;
    std::vector<std::pair<float, float>> testLevels, testBuses;
    double lufs = -200, measured = 0;
    std::string wanted, opened;
    double rate = 44100;
    // sans carte (tests)
    double began = 0;
    Frames beganAt = 0, end = 0;
    bool on = false, loop = false;

    void findKinds()
    {
        if (! kinds.isEmpty()) return;
        juce::AudioDeviceManager all;
        all.createAudioDeviceTypes (kinds);
    }
    double speedOf (juce::AudioIODevice& d) const     // la sienne, jamais une autre
    {
        const double speed = d.getCurrentSampleRate();
        const auto speeds = d.getAvailableSampleRates();
        return speed > 0 ? speed : speeds.contains (rate) ? rate : speeds.contains (48000.0) ? 48000.0 : speeds.isEmpty() ? 44100.0 : speeds.getLast();
    }
    // Les canaux d'une carte, sans l'ouvrir
    int channelsOf (const std::string& name, bool wantIn)
    {
        findKinds();
        for (auto* kind : kinds)
        {
            const auto names = kind->getDeviceNames (wantIn);
            if (names.isEmpty()) continue;
            const juce::String asked = juce::String::fromUTF8 (name.c_str()), found = asked.isEmpty() ? names[juce::jlimit (0, names.size() - 1, kind->getDefaultDeviceIndex (wantIn))] : asked;
            if (! names.contains (found)) continue;
            if (std::unique_ptr<juce::AudioIODevice> d { wantIn ? kind->createDevice ({}, found) : kind->createDevice (found, {}) }; d != nullptr)
                return (wantIn ? d->getInputChannelNames() : d->getOutputChannelNames()).size();
        }
        return 0;
    }
    std::string openMic()
    {
        if (mic != nullptr && mic->isOpen() && mic->isPlaying()) return {};
        closeMic();
        findKinds();
        for (auto* kind : kinds)
        {
            kind->scanForDevices();
            const auto names = kind->getDeviceNames (true);
            if (names.isEmpty()) continue;
            const juce::String asked = juce::String::fromUTF8 (chosen.device.c_str());
            if (asked.isNotEmpty() && ! names.contains (asked)) continue;              // jamais une autre entree que celle choisie
            const juce::String name = asked.isNotEmpty() ? asked : names[juce::jlimit (0, names.size() - 1, kind->getDefaultDeviceIndex (true))];
            std::unique_ptr<juce::AudioIODevice> d (kind->createDevice ({}, name));
            if (d == nullptr) continue;
            const int have = d->getInputChannelNames().size();
            if (have < 1) continue;
            const int wide = std::min (chosen.channels, have), first = juce::jlimit (0, have - wide, chosen.first);
            juce::BigInteger ins;
            ins.setRange (first, wide, true);
            if (d->open (ins, {}, speedOf (*d), d->getDefaultBufferSize()).isNotEmpty()) continue;
            mic = std::move (d);
            micOpened = text (name);
            ear.peak = 0;
            mic->start (&ear);
            return {};
        }
        return chosen.device.empty() ? "no sound input could be opened" : "“" + chosen.device + "” is not connected, or cannot be opened";
    }
    void closeMic()
    {
        if (mic != nullptr) { mic->stop(); mic->close(); mic.reset(); }
        micOpened.clear();
    }

    // Combien de sorties il faut : celles du Master, et la plus lointaine qui sert
    int needs (const edit::Song* s) const
    {
        int pairs = firstOut / 2 + 1;
        if (clicking) pairs = std::max (pairs, edit::pairOf (clickOut) + 1);
        if (s != nullptr && s->mixing)
        {
            for (const edit::Track& t : s->tracks) pairs = std::max (pairs, edit::pairOf (t.out) + 1);
            for (const edit::Bus& b : s->buses) pairs = std::max (pairs, edit::pairOf (b.out) + 1);
        }
        return 2 * pairs;
    }
    Outs outs() const { const int have = std::max (1, opens / 2); return { have, ! elsewhere && firstOut / 2 < have ? firstOut / 2 : 0 }; }
    std::string openCard (int need = 0)
    {
        need = std::max (need, needs (nullptr));
        if (device != nullptr && device->isOpen() && device->isPlaying() && opens >= std::min (need, has)) return {};
        close();
        findKinds();
        for (const bool any : { false, true })        // celle choisie est partie : celle du systeme
            for (auto* kind : kinds)
            {
                kind->scanForDevices();
                const auto names = kind->getDeviceNames (false);
                if (names.isEmpty()) continue;
                const juce::String asked = juce::String::fromUTF8 (wanted.c_str());
                if (! any && asked.isNotEmpty() && ! names.contains (asked)) continue;
                const juce::String name = ! any && asked.isNotEmpty() ? asked : names[juce::jlimit (0, names.size() - 1, kind->getDefaultDeviceIndex (false))];
                std::unique_ptr<juce::AudioIODevice> d (kind->createDevice (name, {}));
                if (d == nullptr) continue;
                const double speed = speedOf (*d);
                juce::BigInteger wanting;
                const int have = std::max (1, d->getOutputChannelNames().size()), two = std::min (2, have);
                int wide = std::min (need, have);
                wanting.setRange (0, wide, true);
                if (d->open ({}, wanting, speed, d->getDefaultBufferSize()).isNotEmpty())
                {
                    if (wide == two) continue;
                    wanting.clear();                  // au moins 1-2
                    wanting.setRange (0, wide = two, true);
                    if (d->open ({}, wanting, speed, d->getDefaultBufferSize()).isNotEmpty()) continue;
                }
                device = std::move (d);
                opened = text (name);
                has = have;
                opens = wide;
                elsewhere = any && asked.isNotEmpty();
                extra.first = outs().main * 2;
                device->start (&timed);
                return {};
            }
        return "no sound output could be opened";
    }
    void close()
    {
        if (device != nullptr) { device->stop(); device->close(); device.reset(); }
        opened.clear();
    }
    void clear()
    {
        transport.stop();
        transport.setSource (nullptr);
        source.reset();
    }
};

Player::Player() : in (std::make_unique<Inside>())
{
    in->disk.startThread (juce::Thread::Priority::high);
    in->writing.startThread();
    in->both.addInputSource (&in->transport, false);
    in->both.addInputSource (&in->extra, false);
    in->card.setSource (&in->both);
}
Player::~Player()
{
    if (in->taking) stopRecording();
    in->closeMic();
    in->clear();
    in->close();
    in->card.setSource (nullptr);
    in->both.removeAllInputs();
    in->writing.stopThread (4000);
    in->disk.stopThread (4000);
}
static std::vector<std::string> namesOf (juce::OwnedArray<juce::AudioIODeviceType>& kinds, bool in)
{
    std::vector<std::string> list;
    for (auto* kind : kinds)
    {
        kind->scanForDevices();
        for (const auto& name : kind->getDeviceNames (in)) list.push_back (text (name));
    }
    return list;
}
std::vector<std::string> Player::outputs()
{
    if (silentForTests) return { "Test output" };
    in->findKinds();
    return namesOf (in->kinds, false);
}
std::string Player::output() const { return in->wanted; }
int Player::outputFirst() const { return in->firstOut; }
int Player::outputPairs()
{
    if (silentForTests) return testPairs;
    if (in->has == 0) in->has = std::max (1, in->channelsOf (in->wanted, false));
    return std::max (1, in->has / 2);
}
bool Player::reaches (const edit::Song& s) const { return silentForTests || in->device == nullptr || in->opens >= std::min (in->needs (&s), in->has); }
int Player::outputChannels (const std::string& name) { return silentForTests ? 4 : in->channelsOf (name, false); }
std::string Player::outputInUse() const { return in->opened; }
void Player::setOutput (const std::string& name, int first)
{
    stop();
    in->wanted = name;
    in->firstOut = std::max (0, first);
    in->has = 0;
    in->close();
}
std::string Player::testSound()
{
    if (silentForTests) return {};
    if (const auto error = in->openCard(); ! error.empty()) return error;
    in->extra.ring440();
    return {};
}

// ------------------------------------------------------------------------------------------------ l'entree (AE4a)
std::vector<std::string> Player::inputs()
{
    if (silentForTests) return { "Test input" };
    in->findKinds();
    return namesOf (in->kinds, true);
}
int Player::inputChannels (const std::string& name) { return silentForTests ? 4 : in->channelsOf (name, true); }
void Player::setInput (const Input& i)
{
    const bool open = listening() && ! in->taking;
    if (in->taking) return;
    in->closeMic();
    in->chosen = i;
    in->chosen.channels = std::clamp (i.channels, 1, 2);
    in->chosen.first = std::max (0, i.first);
    if (open) listen();
}
const Player::Input& Player::input() const { return in->chosen; }
std::string Player::inputInUse() const { return in->micOpened; }
double Player::inputRate() const { return silentForTests ? 48000 : in->mic != nullptr ? in->mic->getCurrentSampleRate() : 0; }
std::string Player::listen()
{
    if (silentForTests) { in->micOpened = "Test input"; return {}; }
    return in->openMic();
}
void Player::unlisten() { if (! in->taking) in->closeMic(); }
bool Player::listening() const { return silentForTests ? ! in->micOpened.empty() : in->mic != nullptr && in->mic->isPlaying(); }
float Player::inputPeak() { return silentForTests ? (listening() ? 0.25f : 0.0f) : in->ear.peak.exchange (0); }
bool Player::recording() const { return in->taking; }
Frames Player::recorded() const { return ! in->taking ? 0 : silentForTests ? (Frames) ((nowSeconds() - in->tookAt) * 48000) : (Frames) in->ear.frames.load(); }

static std::unique_ptr<juce::AudioFormatWriter> takeWriter (const std::string& file, double rate, int channels)
{
    const juce::File to = fileOf (file);
    if (! to.getParentDirectory().createDirectory() || to.exists()) return nullptr;   // jamais par-dessus une autre prise
    std::unique_ptr<juce::OutputStream> stream (to.createOutputStream().release());
    if (stream == nullptr) return nullptr;
    return juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (24));
}
std::string Player::record (const std::string& file)
{
    if (in->taking) return "already recording";
    stop();
    if (const auto error = listen(); ! error.empty()) return error;
    const int channels = silentForTests ? in->chosen.channels : in->mic->getActiveInputChannels().countNumberOfSetBits();
    auto writer = takeWriter (file, inputRate(), channels);
    if (writer == nullptr) { in->closeMic(); return "cannot write in the folder of the takes"; }
    in->takeFile = file;
    in->peaksGiven = 0;
    in->ear.frames = in->ear.lost = 0;
    in->ear.firstAt = -1.0;
    in->along = false;
    in->lead.reset();
    in->ear.bins.reset();
    in->ear.low = in->ear.high = 0;
    in->ear.inBin = 0;
    if (silentForTests) { writer.reset(); fileOf (file).deleteFile(); in->tookAt = nowSeconds(); }
    else
    {
        auto threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), in->writing, (int) (inputRate() * 8));
        threaded->setFlushInterval ((int) inputRate());                               // l'en-tete du fichier est a jour chaque seconde
        const juce::SpinLock::ScopedLockType mine (in->ear.lock);
        in->ear.writer = std::move (threaded);
    }
    in->taking = true;
    return {};
}
std::string Player::playAlong (const edit::Song& s, Frames at, Frames count)
{
    if (const auto error = start (s, at, 0, s.length(), false, count, true); ! error.empty()) return error;
    in->along = true;
    in->counting = (double) count / s.rate();
    return {};
}
void Player::setClick (bool on, float volume, int out)
{
    in->clicking = on;
    in->clickVolume = volume;
    in->clickOut = edit::validOut (out);
    if (in->source != nullptr) { in->source->clickOut = in->clickOut; in->source->click = on ? volume : 0.0f; }
}
std::optional<double> Player::takeLead() const
{
    if (! in->along) return 0.0;
    if (silentForTests) return 0.05 + in->counting + align / 1000;
    if (in->lead) return *in->lead + align / 1000;    // connu une fois pour toutes, meme si la carte disparait
    if (in->source == nullptr || in->device == nullptr || in->mic == nullptr || in->source->firstAt < 0 || in->ear.firstAt < 0) return {};
    const bool stamped = in->ear.stamped;
    in->lead = in->source->firstAt + pathOf (*in->device, false, stamped) - (in->ear.firstAt - pathOf (*in->mic, true, stamped));
    return *in->lead + align / 1000;
}
Player::Take Player::stopRecording()
{
    Take t;
    if (! in->taking) return t;
    t.rate = inputRate();
    t.frames = recorded();
    t.lead = takeLead().value_or (0);
    if (silentForTests)
    {
        const int channels = in->chosen.channels;
        auto writer = takeWriter (in->takeFile, 48000, channels);
        juce::AudioBuffer<float> b (channels, (int) t.frames);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.25f * std::sin (0.0576f * (float) i));
        if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples())) t.error = "cannot write the take";
    }
    else
    {
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> last;
        {
            const juce::SpinLock::ScopedLockType mine (in->ear.lock);
            last = std::move (in->ear.writer);
        }
        last.reset();                                 // attend que tout soit sur le disque
        t.frames = in->ear.frames;
        t.lost = in->ear.lost;
        if (t.rate <= 0) t.rate = in->ear.rate;
    }
    in->taking = false;
    in->closeMic();                                   // le micro n'est pas garde ouvert
    return t;
}
void Player::takePeaks (std::vector<float>& low, std::vector<float>& high)
{
    if (silentForTests)
    {
        for (const Frames n = recorded() / edit::Peaks::kBin; in->peaksGiven < n; ++in->peaksGiven) { low.push_back (-0.25f); high.push_back (0.25f); }
        return;
    }
    int s1, n1, s2, n2;
    in->ear.bins.prepareToRead (in->ear.bins.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { low.push_back (in->ear.lows[(size_t) (s1 + i)]); high.push_back (in->ear.highs[(size_t) (s1 + i)]); }
    for (int i = 0; i < n2; ++i) { low.push_back (in->ear.lows[(size_t) (s2 + i)]); high.push_back (in->ear.highs[(size_t) (s2 + i)]); }
    in->ear.bins.finishedRead (n1 + n2);
}
void Player::setMonitor (bool yes)
{
    if (yes && ! silentForTests) in->openCard();
    in->extra.monitor = yes;
}
bool Player::monitor() const { return in->extra.monitor; }
std::string Player::play (const edit::Song& song, Frames at, Frames a, Frames b, bool loop) { return start (song, at, a, b, loop, 0, false); }
std::string Player::start (const edit::Song& song, Frames at, Frames a, Frames b, bool loop, Frames count, bool endless)
{
    in->clear();
    in->rate = song.rate();
    if (! silentForTests) if (const auto error = in->openCard (in->needs (&song)); ! error.empty()) return error;                            // d'abord : on sait alors quelles sorties existent
    in->source = std::make_unique<MixSource> (song, MixSource::Range { a, b, loop, count, endless, ! loop && ! endless && b >= song.length() && edit::hasEffects (song) }, in->disk, silentForTests ? Outs { testPairs, in->firstOut / 2 } : in->outs());
    in->source->clickOut = in->clickOut;
    in->source->click = in->clicking ? in->clickVolume : 0.0f;
    in->loud = std::make_unique<Loudness> (song.rate());
    in->lufs = -200;
    in->beganAt = at;
    in->end = b;
    in->loop = loop;
    if (silentForTests)
    {
        in->began = nowSeconds();
        in->on = true;
        setMix (song);
        return {};
    }
    in->source->clock = &in->timed.clock;
    in->source->setNextReadPosition (at);
    in->transport.setSource (in->source.get(), 0, nullptr, song.rate(), std::max (2, in->opens));
    in->transport.setPosition ((double) at / song.rate());
    in->source->waitReady();                          // le debut est pret avant de partir : l'attaque n'est pas mangee
    in->transport.start();
    in->on = true;
    return {};
}
void Player::setMix (const edit::Song& s)
{
    if (in->source != nullptr) in->source->set (s);
    in->testLevel = 0;
    in->testLevels.clear();
    in->testBuses.assign (edit::kBuses, {});
    for (size_t b = 0; b < edit::kBuses; ++b)
        for (size_t i = 0; i < s.tracks.size(); ++i) { const edit::Sides g = edit::heardLevel (s, i), k = edit::busLevel (s, b); auto& t = in->testBuses[b]; t = { std::max (t.first, 0.25f * g.l * s.tracks[i].sends[b] * k.l), std::max (t.second, 0.25f * g.r * s.tracks[i].sends[b] * k.r) }; }
    for (size_t i = 0; i < s.tracks.size(); ++i) { const edit::Sides g = edit::heardLevel (s, i); in->testLevels.push_back ({ 0.25f * g.l, 0.25f * g.r }); }
    for (size_t i = 0; i < s.tracks.size(); ++i) in->testLevel = std::max (in->testLevel, 0.25f * edit::heardLevel (s, i).l * (float) edit::gainOf (s.master));
}
Player::Meter Player::meter()
{
    if (! in->on || in->source == nullptr) return {};
    if (silentForTests) return { in->testLevel, in->testLevel, -20 };
    in->source->drain (*in->loud);
    if (nowSeconds() - in->measured > 0.4) { in->measured = nowSeconds(); in->lufs = in->loud->lufs(); }
    return { in->source->peak[0].exchange (0), in->source->peak[1].exchange (0), in->lufs };
}
std::vector<std::pair<float, float>> Player::trackMeters()
{
    if (! in->on || in->source == nullptr) return {};
    return silentForTests ? in->testLevels : in->source->tracks();
}
std::vector<std::pair<float, float>> Player::busMeters()
{
    if (! in->on || in->source == nullptr) return {};
    return silentForTests ? in->testBuses : in->source->buses();
}
void Player::stop()
{
    in->on = false;
    in->clear();
}
bool Player::playing() const
{
    if (! in->on) return false;
    if (silentForTests) return in->loop || position() < in->end;
    return in->device != nullptr && in->device->isPlaying() && in->transport.isPlaying() && ! in->source->finished();
}
Frames Player::position() const
{
    if (in->source == nullptr) return in->beganAt;
    const Frames raw = silentForTests ? in->beganAt + (Frames) ((nowSeconds() - in->began) * in->rate)
                                      : (Frames) (in->transport.getCurrentPosition() * in->rate);
    return in->source->placeOf (std::max<Frames> (0, raw));
}
}
