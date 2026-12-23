// Fuzzy Turtle - P3a (23/12) : mesure « un processus par plugin » : fuzzy_pad_sound --test-processes
//     [--buffer 128] [--rate 48000] [--files a.fzplugin b.fzplugin ...]
//
// Ne change rien au jeu : c'est un essai a part, sans carte son. Il repond a deux questions, sur ce Mac :
//  1. combien de temps prend l'echange avec 1, 10 et 20 assistants vides, a chaque bloc de son ;
//  2. les plugins du projet, tous ensemble dans un processus (comme aujourd'hui), puis chacun dans le sien : temps de
//     calcul, blocs en retard, memoire, duree d'ouverture.
// Dans le terminal (lu par DAW Pulses) : « STEP pour-cent texte », « LINE texte » (le compte rendu), puis « PASS » ou « FAIL ».
#pragma once
#include "plugin_host.h"
#include "process_link.h"
#include <functional>
#include <memory>
#include <thread>

// ------------------------------------------------------------ l'assistant (--plugin-host nom [fichiers...])
class HelperAudio : public juce::Thread
{
public:
    HelperAudio (fzproc::Shared& s, PluginRack& r) : juce::Thread ("Fuzzy helper audio"), shared (s), rack (r) {}
    std::array<bool, PluginRack::kFxChains> chains {};   // chaines d'effets a calculer (posees avant `chainCount`)
    std::atomic<int> chainCount { 0 }, sounds { 0 };

    void run() override
    {
        std::array<PluginSlot*, 256> active {};
        juce::Random noise (1);
        double sinceNote = 1;
        auto last = shared.request.load();
        while (! threadShouldExit())
        {
            if (! fzproc::waitChange (shared.request, last, 250))
                continue;                            // personne : regarder s'il faut s'arreter
            last = shared.request.load (std::memory_order_acquire);
            const double start = fzproc::nowMs();
            const int n = (int) shared.frames.load (std::memory_order_relaxed);
            const double rate = shared.rate.load();
            const bool play = shared.playing.load() != 0;
            for (int c = 0; c < 2; ++c)
                juce::FloatVectorOperations::clear (shared.audio[c], n);
            const int chainsNow = chainCount.load (std::memory_order_acquire);
            if (sounds.load() > 0 || chainsNow > 0)
            {
                const PluginRack::Block block (rack);
                rack.clock.beginBlock (n, rate);
                sinceNote += n / rate;
                if (play && sinceNote >= 0.25)       // un accord sur chaque instrument, 4 fois par seconde
                {
                    sinceNote = 0;
                    for (int i = 0; i < sounds.load(); ++i)
                        for (int note : { 48, 60, 64, 67 })
                            rack.noteOn (i, note, 100, (int) (rate * 0.2), 64);
                }
                const int count = rack.process (n, active);
                for (int k = 0; k < count; ++k)
                    for (int c = 0; c < 2; ++c)
                        juce::FloatVectorOperations::add (shared.audio[c], active[(size_t) k]->buffer.getReadPointer (
                            std::min (c, active[(size_t) k]->buffer.getNumChannels() - 1)), std::min (n, active[(size_t) k]->buffer.getNumSamples()));
                for (int c = 0; c < chainsNow; ++c)
                {
                    for (int i = 0; i < n; ++i)
                        left[(size_t) i] = right[(size_t) i] = play ? (noise.nextFloat() - 0.5f) * 0.1f : 0.0f;
                    rack.processChain (c, left.data(), right.data(), n);
                    juce::FloatVectorOperations::add (shared.audio[0], left.data(), n);
                    juce::FloatVectorOperations::add (shared.audio[1], right.data(), n);
                }
            }
            shared.workMs.store (fzproc::nowMs() - start, std::memory_order_relaxed);
            shared.reply.store (last, std::memory_order_release);
            fzproc::wake (shared.reply);
        }
    }

private:
    fzproc::Shared& shared;
    PluginRack& rack;
    std::array<float, fzproc::kMaxFrames> left {}, right {};
};

inline void startAudioThread (juce::Thread& t, int frames, double rate)
{
    // Priorite « temps reel » comme le vrai fil audio ; refusee (Linux sans droits) : la plus haute possible
    const auto options = juce::Thread::RealtimeOptions {}.withApproximateAudioProcessingTime (frames, rate);
    if (! t.startRealtimeThread (options))
        t.startThread (juce::Thread::Priority::highest);
}

// Ne revient pas : le processus se termine sans fermer ses plugins (un plugin qui plante en se fermant ne gene personne)
[[noreturn]] inline void runHelper (const juce::String& name, const juce::StringArray& files)
{
    const pid_t parent = getppid();
    fzproc::Region region;
    if (! region.open (name.toStdString()))
        std::_Exit (3);
    fzproc::Shared& s = *region.data;
    auto* rack = new PluginRack;
    auto* audio = new HelperAudio (s, *rack);
    const double rate = s.rate.load();
    const int frames = (int) std::max (32u, s.frames.load());
    startAudioThread (*audio, frames, rate);
    rack->clock.row (120, 0, {});
    int instruments = 0, effects = 0;
    const double start = fzproc::nowMs();
    for (int i = 0; i < files.size(); ++i)
    {
        s.opening.store ((std::uint32_t) i + 1);
        const juce::File file (files[i]);
        juce::PluginDescription d;
        if (auto xml = juce::XmlDocument::parse (file))
            if (auto* p = xml->getChildByName ("PLUGIN"))
                d.loadFromXml (*p);
        const int slot = d.isInstrument ? instruments : PluginRack::fxSlot (effects / PluginRack::kFxPerChain, effects % PluginRack::kFxPerChain);
        juce::String title;
        const auto error = rack->load (slot, file, rate, 4096, title);
        if (error.isNotEmpty())
        {
            (d.name + ": " + error).copyToUTF8 (s.error, sizeof (s.error));
            s.failed.fetch_add (1);
            continue;
        }
        d.isInstrument ? ++instruments : ++effects;
        audio->sounds.store (instruments);
        audio->chainCount.store ((effects + PluginRack::kFxPerChain - 1) / PluginRack::kFxPerChain, std::memory_order_release);
        s.opened.fetch_add (1);
    }
    s.openMs.store (fzproc::nowMs() - start);
    s.memory.store (fzproc::ownMemory());
    std::uint32_t expected = fzproc::Starting;
    s.state.compare_exchange_strong (expected, fzproc::Ready);
    for (double next = 0; s.state.load() != fzproc::Quit && getppid() == parent;)   // le moteur a disparu : lui aussi
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        if (const double now = fzproc::nowMs(); now >= next)
        {
            next = now + 500;
            s.memory.store (fzproc::ownMemory());
            s.cpuSeconds.store (fzproc::ownCpuSeconds());
        }
    }
    std::_Exit (0);
}

// ------------------------------------------------------------ la mesure
struct ProcessBench
{
    juce::String program = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    juce::StringArray files;
    int frames = 128;
    double rate = 48000;
    double seconds = 10;                             // par mesure (tests : plus court)
    double openLimit = 120;                          // secondes sans fin d'ouverture : « no answer »
    std::vector<int> counts { 1, 10, 20 };
    std::function<void (const juce::String&)> say = [] (const juce::String&) {};

    struct Result
    {
        double average = 0, high = 0, worst = 0;     // ms ; high : 999 blocs sur 1000 sont en dessous
        int blocks = 0, late = 0, lost = 0;          // late : blocs avec au moins une reponse en retard ; lost : assistants plantes
        double cpu = 0;                              // coeurs occupes par les assistants
    };
    using Helpers = std::vector<std::unique_ptr<fzproc::Helper>>;
    double blockMs() const { return 1000.0 * frames / rate; }

    // Le « fil audio » : un bloc a l'heure, tous les assistants lances ensemble, puis attendus (70 % du bloc au plus)
    struct Player : juce::Thread
    {
        Player (ProcessBench& b, Helpers& h, double spinMs) : juce::Thread ("Fuzzy bench audio"), bench (b), helpers (h), spin (spinMs)
        {
            times.reserve ((size_t) (bench.seconds * 1000 / bench.blockMs()) + 16);
        }
        void run() override
        {
            const double block = bench.blockMs(), limit = block * 0.7;
            const int total = (int) (bench.seconds * 1000 / block), warm = std::min (300, total / 10);
            std::vector<char> asked (helpers.size(), 0);
            auto next = std::chrono::steady_clock::now();
            for (int k = -warm; k < total && ! threadShouldExit(); ++k)
            {
                const double start = fzproc::nowMs();
                bool late = false;
                for (size_t i = 0; i < helpers.size(); ++i)
                    if (asked[i] = helpers[i]->ask (bench.frames) ? 1 : 0; asked[i] == 0)
                        late = true;
                for (size_t i = 0; i < helpers.size(); ++i)
                    if (asked[i] != 0 && ! helpers[i]->answered (std::max (0.0, start + limit - fzproc::nowMs()), spin))
                        late = true;
                const double took = fzproc::nowMs() - start;
                if (k >= 0)
                {
                    times.push_back (took);
                    lateBlocks += late ? 1 : 0;
                }
                next += std::chrono::nanoseconds ((long long) (block * 1.0e6));
                if (const auto now = std::chrono::steady_clock::now(); next < now)
                    next = now;
                std::this_thread::sleep_until (next);
            }
        }
        ProcessBench& bench;
        Helpers& helpers;
        const double spin;
        std::vector<double> times;
        int lateBlocks = 0;
    };

    Result measure (Helpers& helpers, bool notes, double spinMs = 0)
    {
        const auto cpu = [&] { double t = 0; for (auto& h : helpers) t += h->region.data->cpuSeconds.load(); return t; };
        for (auto& h : helpers)
            h->region.data->playing.store (notes ? 1 : 0);
        std::this_thread::sleep_for (std::chrono::milliseconds (600));   // le temps CPU est a jour
        const double cpuBefore = cpu(), start = fzproc::nowMs();
        Player player (*this, helpers, spinMs);
        startAudioThread (player, frames, rate);
        player.waitForThreadToExit (-1);
        std::this_thread::sleep_for (std::chrono::milliseconds (600));
        Result r;
        r.cpu = (cpu() - cpuBefore) / std::max (0.001, (fzproc::nowMs() - start - 600) / 1000.0);
        auto& t = player.times;
        r.blocks = (int) t.size();
        r.late = player.lateBlocks;
        if (! t.empty())
        {
            for (double v : t) r.average += v;
            r.average /= (double) t.size();
            std::sort (t.begin(), t.end());
            r.high = t[std::min (t.size() - 1, (size_t) ((double) t.size() * 0.999))];
            r.worst = t.back();
        }
        for (auto& h : helpers)
        {
            r.lost += h->alive() ? 0 : 1;
            h->region.data->playing.store (0);
        }
        return r;
    }

    static juce::String ms (double v) { return juce::String (v, v < 10 ? 2 : 1) + " ms"; }
    static juce::String mb (std::int64_t bytes) { return juce::String ((juce::int64) std::llround ((double) bytes / 1048576.0)) + " MB"; }
    juce::String text (const Result& r) const
    {
        return "average " + ms (r.average) + ", 999 of 1000 under " + ms (r.high) + ", worst " + ms (r.worst) + ", late "
               + juce::String (r.late) + " of " + juce::String (r.blocks) + (r.cpu > 0.005 ? ", CPU " + juce::String (r.cpu, 2) + " cores" : juce::String())
               + (r.lost > 0 ? ", " + juce::String (r.lost) + " CRASHED" : juce::String());
    }

    // Lance un assistant par liste de fichiers, `together` a la fois, et attend qu'ils soient prets. Ceux qui ne le sont
    // pas (plante en ouvrant, pas de reponse) sont retires, avec une ligne dans le compte rendu
    Helpers open (const std::vector<juce::StringArray>& lists, int together, const std::function<void (int)>& progress)
    {
        struct One { std::unique_ptr<fzproc::Helper> h; double since = 0; juce::String names; };
        std::vector<One> busy;
        Helpers ready;
        size_t next = 0;
        double told = fzproc::nowMs();
        while (next < lists.size() || ! busy.empty())
        {
            while (next < lists.size() && (int) busy.size() < together)
            {
                One o { std::make_unique<fzproc::Helper>(), fzproc::nowMs(), {} };
                for (const auto& f : lists[next])
                    o.names << (o.names.isEmpty() ? "" : ", ") << nameOf (f);
                if (o.h->start (program, lists[next], rate, frames))
                    busy.push_back (std::move (o));
                else
                    say ("LINE A process could not start");
                ++next;
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
            for (size_t i = 0; i < busy.size();)
            {
                auto& s = *busy[i].h->region.data;
                const bool done = s.state.load() == fzproc::Ready, gone = ! done && ! busy[i].h->alive(),
                           slow = ! done && fzproc::nowMs() - busy[i].since > openLimit * 1000 * std::max (1u, s.opening.load());
                if (! done && ! gone && ! slow) { ++i; continue; }
                if (s.failed.load() > 0)
                    say ("LINE Not opened: " + juce::String::fromUTF8 (s.error).replaceCharacters ("\r\n", "  "));
                if (done && s.opening.load() > 0 && s.opened.load() == 0)
                    busy[i].h->stop();               // aucun plugin ouvert : rien a mesurer
                else if (done)
                {
                    busy[i].h->label = busy[i].names;
                    ready.push_back (std::move (busy[i].h));
                }
                else
                    say ("LINE " + juce::String (gone ? "Crashed while opening: " : "No answer while opening: ") + busy[i].names);
                busy.erase (busy.begin() + (long) i);
                if (progress) progress ((int) ready.size());
                told = fzproc::nowMs();
            }
            if (fzproc::nowMs() - told > 5000)       // DAW Pulses sait que l'essai avance
            {
                if (progress) progress ((int) ready.size());
                told = fzproc::nowMs();
            }
        }
        return ready;
    }

    static juce::String nameOf (const juce::String& path)
    {
        if (auto xml = juce::XmlDocument::parse (juce::File (path)))
            if (auto* p = xml->getChildByName ("PLUGIN"))
                return p->getStringAttribute ("name");
        return juce::File (path).getFileNameWithoutExtension();
    }

    // Vrai : l'essai est alle au bout
    bool run()
    {
        const auto step = [this] (int percent, const juce::String& what) { say ("STEP " + juce::String (percent) + " " + what); };
        const auto line = [this] (const juce::String& what) { say ("LINE " + what); };
        line ("Computer: " + juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getCpuModel().trim() + ", "
              + juce::String (juce::SystemStats::getNumCpus()) + " cores, " + juce::String (juce::roundToInt (juce::SystemStats::getMemorySizeInMegabytes() / 1024.0)) + " GB");
        line ("Audio block: " + juce::String (frames) + " samples at " + juce::String (rate / 1000.0, 1) + " kHz = " + ms (blockMs()) + " (" + fzproc::waitMethod() + ")");
        line ({});
        line ("1. EXCHANGE ONLY (empty processes)");
        bool good = true;                            // aucun retard, et l'echange prend moins d'un quart du bloc
        const auto judge = [&] (const Result& r) { good = good && r.late == 0 && r.lost == 0 && r.high < blockMs() * 0.25; };
        std::int64_t empty = 0;
        const int parts = (int) counts.size() + 1 + (files.isEmpty() ? 0 : 6);
        int part = 0;
        const auto percent = [&] { return 100 * part / parts; };
        for (int n : counts)
        {
            step (percent(), "empty processes: " + juce::String (n));
            auto helpers = open (std::vector<juce::StringArray> ((size_t) n), 8, {});
            if ((int) helpers.size() != n)
            {
                line ("Only " + juce::String ((int) helpers.size()) + " of " + juce::String (n) + " processes started");
                return false;
            }
            const auto r = measure (helpers, false);
            line (juce::String (n) + (n > 1 ? " processes: " : " process: ") + text (r));
            judge (r);
            ++part;
            if (n == counts.back())
            {
                step (percent(), "empty processes: " + juce::String (n) + ", busy wait");
                line (juce::String (n) + ", busy wait: " + text (measure (helpers, false, blockMs())));
                for (auto& h : helpers)
                    empty += h->region.data->memory.load();
                empty /= n;
                ++part;
            }
        }
        line ("Memory of one empty process: " + mb (empty));
        if (! files.isEmpty())
        {
            line ({});
            line ("2. PLUGINS OF THE PROJECT (" + juce::String (files.size()) + ")");
            std::int64_t memoryOne = 0, memoryEach = 0;
            Result one, each;
            {
                step (percent(), "opening all the plugins in one process");
                auto helpers = open ({ files }, 1, [&] (int) { step (percent(), "opening all the plugins in one process"); });
                part += 2;
                if (! helpers.empty())
                {
                    step (percent(), "playing, one process");
                    one = measure (helpers, true);
                    memoryOne = helpers[0]->region.data->memory.load();
                    line ("One process for all (as today): " + text (one));
                    line ("   memory " + mb (memoryOne) + ", opened in " + juce::String (helpers[0]->region.data->openMs.load() / 1000, 1) + " s");
                }
                ++part;
            }
            {
                std::vector<juce::StringArray> lists;
                for (const auto& f : files)
                    lists.push_back (juce::StringArray (f));
                const double start = fzproc::nowMs();
                const auto told = [&] (int n) { step (percent(), "opening one process per plugin: " + juce::String (n) + " of " + juce::String (files.size())); };
                told (0);
                auto helpers = open (lists, 4, told);
                const double opened = (fzproc::nowMs() - start) / 1000;
                part += 2;
                if (! helpers.empty())
                {
                    step (percent(), "playing, one process per plugin");
                    each = measure (helpers, true);
                    for (auto& h : helpers)
                        memoryEach += h->region.data->memory.load();
                    line ("One process per plugin: " + text (each));
                    line ("   memory " + mb (memoryEach) + ", opened in " + juce::String (opened, 1) + " s (4 at a time)");
                    std::sort (helpers.begin(), helpers.end(), [] (const auto& a, const auto& b)
                               { return a->region.data->memory.load() > b->region.data->memory.load(); });
                    juce::StringArray biggest;       // les plus gros en memoire
                    for (size_t i = 0; i < std::min (helpers.size(), (size_t) 12); ++i)
                        biggest.add (helpers[i]->label + " " + mb (helpers[i]->region.data->memory.load()));
                    line ("   " + biggest.joinIntoString (", "));
                    judge ({ 0, 0, 0, each.blocks, each.late, each.lost, 0 });
                }
                ++part;
            }
            if (memoryOne > 0 && memoryEach > 0)
                line ("Extra memory with one process per plugin: " + mb (memoryEach - memoryOne));
        }
        line ({});
        line (good ? "RESULT: OK, no late block" : "RESULT: TO CHECK (late blocks, crash, or slow exchange)");
        return true;
    }
};
