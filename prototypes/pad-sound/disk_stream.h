// Fuzzy pad sound — lecture des longs fichiers depuis le disque (D1, 26/12). Licence : GPLv3.
//
// Un fichier long n'est plus garde entier en memoire : seulement des morceaux d'un tiers de seconde environ (kChunk images).
//   - DiskFile : un fichier ouvert et ses morceaux charges. Le fil audio les copie sans jamais attendre (atomiques seulement) ; un
//     morceau pas encore la : `copy` dit non, et le moteur se tait en fondu.
//   - DiskReader : une tache a part, la seule qui lit le disque. Elle garde environ 3 secondes d'avance sur chaque lecture, et le
//     debut des passages qui vont venir (blocs proches, curseur du morceau, debut de la boucle).
// Un morceau en cours de copie est « epingle » (pins) : la tache ne le remplace pas. Elle l'enleve d'abord de la table (`where`),
// puis regarde s'il est epingle ; le fil audio epingle d'abord, puis verifie la table. L'un des deux voit donc toujours l'autre.
//
// WAV et AIFF seulement : dans un fichier compresse (MP3, AAC, FLAC, Ogg...), on ne peut pas aller vite a un endroit precis.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

class DiskFile
{
public:
    static constexpr int kChunk = 16384, kMaxEntries = 48, kTracks = 16, kPeaks = 256;
    static constexpr double kAhead = 3.0;            // secondes d'avance

    static bool canStream (const juce::AudioFormatReader& r)
    {
        const auto name = r.getFormatName();
        return name.startsWithIgnoreCase ("WAV") || name.startsWithIgnoreCase ("AIFF");
    }

    // Lit tout le fichier une fois (par morceaux) pour ses crêtes ; ensuite, il n'en reste rien en memoire
    DiskFile (std::unique_ptr<juce::AudioFormatReader> r, const juce::File& f, int length, int waveRate)
        : frames (length), channels ((int) std::min (2u, r->numChannels)), rate (r->sampleRate), file (f), reader (std::move (r)),
          chunks ((length + kChunk - 1) / kChunk), where (new std::atomic<int>[(size_t) std::max (1, chunks)])
    {
        for (int c = 0; c < chunks; ++c)
            where[c].store (-1);
        const int len = frames + 1;                  // comme en memoire : une image de silence a la fin
        wave.setSize ((size_t) std::ceil (len / rate * waveRate), true);
        const int bins = (int) wave.getSize();
        juce::AudioBuffer<float> part (channels, kChunk);
        int bin = 0, binEnd = std::min (len, (int) (rate / waveRate));
        float top = 0;
        const auto close = [&]
        {
            if (bin < bins)
                wave[(size_t) bin] = (char) (unsigned char) juce::jlimit (0, 255, (int) std::ceil (top * 255.0f));
            top = 0;
            ++bin;
            binEnd = std::min (len, (int) ((bin + 1) * rate / waveRate));
        };
        for (int at = 0; at < frames; at += kChunk)
        {
            const int n = std::min (kChunk, frames - at);
            readInto (part, at, n);
            for (int i = 0; i < n; ++i)
            {
                float v = std::abs (part.getSample (0, i));
                if (channels > 1)
                    v = std::max (v, std::abs (part.getSample (1, i)));
                auto& p = peaks[(size_t) std::min (kPeaks - 1, (int) ((juce::int64) (at + i) * kPeaks / len))];
                p = std::max (p, v);
                while (at + i >= binEnd && bin < bins)
                    close();
                top = std::max (top, v);
            }
        }
        while (bin < bins)
            close();
    }

    const int frames, channels;
    const double rate;
    const juce::File file;
    std::array<float, kPeaks> peaks {};
    juce::MemoryBlock wave;                          // une crête par milliseconde (S2b)

    // ------------------------------------------------------------------ fil audio
    bool ready (int from, int to) const              // les images from (compris) a to (non compris) sont-elles la ?
    {
        from = std::max (0, from);
        to = std::min (frames, to);
        for (int c = from / kChunk; from < to && c <= (to - 1) / kChunk; ++c)
            if (where[c].load() < 0)
                return false;
        return true;
    }
    // Copie n images a partir de from (silence avant le debut et apres la fin) ; faux : il en manque
    bool copy (int from, int n, float* left, float* right)
    {
        int done = 0;
        while (done < n)
        {
            const int at = from + done;
            if (at < 0 || at >= frames)
            {
                const int len = at < 0 ? std::min (n - done, -at) : n - done;
                std::fill (left + done, left + done + len, 0.0f);
                std::fill (right + done, right + done + len, 0.0f);
                done += len;
                continue;
            }
            const int c = at / kChunk, in = at - c * kChunk, len = std::min (n - done, std::min (kChunk - in, frames - at));
            const int e = where[c].load();
            if (e < 0)
                return false;
            Entry& entry = entries[(size_t) e];
            entry.pins.fetch_add (1);
            const bool ours = where[c].load() == e;
            if (ours)
            {
                const float* l = entry.data.getReadPointer (0, in);
                const float* r = entry.data.getReadPointer (channels > 1 ? 1 : 0, in);
                std::copy (l, l + len, left + done);
                std::copy (r, r + len, right + done);
            }
            entry.pins.fetch_sub (1);
            if (! ours)
                return false;
            done += len;
        }
        return true;
    }
    // Ou en est cette piste (ou cette voix), et a quelle vitesse (images du fichier par image du fichier a sa hauteur : 2 = une octave
    // plus haut) : la tache du disque garde de l'avance dessus
    void reading (int track, int frame, float speed = 1)
    {
        heads[(size_t) track].speed.store (speed, std::memory_order_relaxed);
        heads[(size_t) track].frame.store (frame, std::memory_order_relaxed);
        heads[(size_t) track].count.fetch_add (1, std::memory_order_release);
    }
    // Volume en fondu, par piste (silence si le disque est en retard, puis retour)
    struct Fade { unsigned long long block = 0; float from = 1, gain = 1; };
    std::array<Fade, kTracks> fades {};

    // ------------------------------------------------------------------ tache du disque
    struct Want { int chunk = 0; double due = 0; };  // due : dans combien de secondes on en aura besoin
    void wantHeads (std::vector<Want>& out)
    {
        const auto now = juce::Time::getMillisecondCounter();
        const double each = kChunk / rate;
        for (auto& h : heads)
        {
            if (const auto count = h.count.load (std::memory_order_acquire); count != h.seen)
            {
                h.seen = count;
                h.when = now;
            }
            if (h.seen == 0 || now - h.when > 500)
                continue;
            const int c = h.frame.load (std::memory_order_relaxed) / kChunk;
            const double pace = each / std::max (0.1f, h.speed.load (std::memory_order_relaxed));   // D2 : un pad joue plus haut lit plus vite
            for (int k = 0; k * pace < kAhead && k < kMaxEntries - 8; ++k)
                if (c + k < chunks)
                    out.push_back ({ c + k, k * pace });
        }
    }
    void wantAt (double seconds, double due, std::vector<Want>& out) const   // le debut d'un passage : 1 seconde
    {
        const double each = kChunk / rate;
        const int c = (int) (std::max (0.0, seconds) * rate) / kChunk;
        for (int k = 0; (k - 1) * each < 1.0; ++k)
            if (c + k < chunks)
                out.push_back ({ c + k, due + k * each });
    }
    bool has (int chunk) const { return where[chunk].load() >= 0; }
    void touch (int chunk) { if (const int e = where[chunk].load(); e >= 0) entries[(size_t) e].wanted = pass; }
    void newPass() { ++pass; }
    // Lit un morceau ; faux : rien n'a pu etre lu (disque debranche, ou plus de place)
    bool load (int chunk)
    {
        if (chunk < 0 || chunk >= chunks || has (chunk))
            return true;
        if (! file.existsAsFile())
        {
            lost.store (true);
            return false;
        }
        const int e = freeEntry();
        if (e < 0)
            return false;
        Entry& entry = entries[(size_t) e];
        if (entry.data.getNumSamples() == 0)
            entry.data.setSize (channels, kChunk);
        const int at = chunk * kChunk;
        if (! readInto (entry.data, at, std::min (kChunk, frames - at)))
        {
            lost.store (true);
            return false;
        }
        lost.store (false);
        entry.chunk = chunk;
        entry.wanted = pass;
        where[chunk].store (e);
        return true;
    }
    double bytesHeld() const { return held.load() * (double) kChunk * channels * sizeof (float); }
    double bytesWhole() const { return (double) (frames + 1) * channels * sizeof (float); }
    std::atomic<bool> lost { false };                // fichier introuvable, ou illisible
    std::atomic<int> lateUs { 0 };                   // temps passe sans son, faute de l'avoir lu a temps (microsecondes)

private:
    struct Entry
    {
        juce::AudioBuffer<float> data;
        std::atomic<int> pins { 0 };
        int chunk = -1;                              // tache du disque seulement
        unsigned long long wanted = 0;
    };
    struct Head
    {
        std::atomic<int> frame { 0 };
        std::atomic<float> speed { 1 };
        std::atomic<unsigned> count { 0 };
        unsigned seen = 0;                           // tache du disque
        juce::uint32 when = 0;
    };

    bool readInto (juce::AudioBuffer<float>& to, int at, int n)
    {
        if (n < to.getNumSamples())
            to.clear();
        return reader->read (&to, 0, n, at, true, channels > 1);
    }
    // Une place : jamais servie, ou le morceau dont on n'a plus besoin depuis le plus longtemps
    int freeEntry()
    {
        int best = -1;
        for (int e = 0; e < used; ++e)
        {
            Entry& x = entries[(size_t) e];
            if (x.chunk < 0)
                return e;
            if (x.wanted != pass && (best < 0 || x.wanted < entries[(size_t) best].wanted))
                best = e;
        }
        if (used < kMaxEntries && (best < 0 || used < 12))
        {
            held.store (used + 1);
            return used++;
        }
        if (best < 0)
            return -1;
        Entry& x = entries[(size_t) best];
        where[x.chunk].store (-1);
        if (x.pins.load() != 0)                      // en train d'etre copie : on le laisse, on reessaiera
        {
            where[x.chunk].store (best);
            return -1;
        }
        x.chunk = -1;
        return best;
    }

    std::unique_ptr<juce::AudioFormatReader> reader;
    const int chunks;
    std::unique_ptr<std::atomic<int>[]> where;       // morceau -> place (-1 : pas en memoire)
    std::array<Entry, kMaxEntries> entries;
    std::array<Head, kTracks> heads;
    unsigned long long pass = 1;
    int used = 0;
    std::atomic<int> held { 0 };
};

class DiskReader : private juce::Thread
{
public:
    struct Start { int slot = -1; double at = 0, due = 0; };   // un passage a venir : fichier, secondes dans le fichier, dans combien de temps

    DiskReader() : juce::Thread ("Fuzzy disk") {}
    ~DiskReader() override { stopThread (4000); }
    std::function<void (std::vector<Start>&)> upcoming;   // (pose avant le premier fichier)

    void set (int slot, std::shared_ptr<DiskFile> f)
    {
        const bool any = f != nullptr;
        {
            const std::lock_guard<std::mutex> g (lock);
            if (any)
                files[slot] = std::move (f);
            else
                files.erase (slot);
        }
        if (any && ! isThreadRunning())
            startThread (juce::Thread::Priority::high);
        notify();
    }
    void stop() { stopThread (4000); }               // avant de detruire ce que `upcoming` regarde
    struct Totals { int files = 0, lateMs = 0; double saved = 0; juce::StringArray lost; };
    Totals totals() const
    {
        Totals t;
        const std::lock_guard<std::mutex> g (lock);
        for (const auto& [slot, f] : files)
        {
            ++t.files;
            t.lateMs += f->lateUs.load() / 1000;
            t.saved += std::max (0.0, f->bytesWhole() - f->bytesHeld());
            if (f->lost.load())
                t.lost.addIfNotAlreadyThere (f->file.getFileName());
        }
        return t;
    }

private:
    void run() override
    {
        std::vector<Start> starts;
        std::vector<DiskFile::Want> wants;
        struct Job { DiskFile* file; int chunk; double due; };
        std::vector<Job> jobs;
        while (! threadShouldExit())
        {
            std::map<int, std::shared_ptr<DiskFile>> now;   // gardes en vie le temps de lire
            {
                const std::lock_guard<std::mutex> g (lock);
                now = files;
            }
            starts.clear();
            if (upcoming && ! now.empty())
                upcoming (starts);
            jobs.clear();
            for (auto& [slot, f] : now)
            {
                wants.clear();
                f->newPass();
                f->wantHeads (wants);
                for (const Start& s : starts)
                    if (s.slot == slot)
                        f->wantAt (s.at, s.due, wants);
                for (const auto& w : wants)
                    f->touch (w.chunk);
                for (const auto& w : wants)
                    if (! f->has (w.chunk))
                        jobs.push_back ({ f.get(), w.chunk, w.due });
            }
            std::stable_sort (jobs.begin(), jobs.end(), [] (const Job& a, const Job& b) { return a.due < b.due; });   // le plus presse d'abord
            bool ok = true;
            for (size_t k = 0; k < jobs.size() && k < 8 && ! threadShouldExit(); ++k)   // puis on regarde de nouveau
                ok = jobs[k].file->load (jobs[k].chunk) && ok;
            if (jobs.size() <= 8 || ! ok)
                wait (ok ? 10 : 100);
        }
    }

    mutable std::mutex lock;
    std::map<int, std::shared_ptr<DiskFile>> files;
};
