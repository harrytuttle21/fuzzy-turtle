// P3a (23/12) : assistants (un processus par plugin) : echange d'un bloc, assistant bloque ou tue pendant le jeu, moteur
// disparu, plugin qui ne s'ouvre pas ou qui plante en s'ouvrant, compte rendu de la mesure. process_link_tests
// Le programme de test est aussi l'assistant (--plugin-host), comme le moteur.
#include <cstdio>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../process_bench.h"

static int bad = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toRawUTF8());
    std::fflush (stdout);
    bad += ok ? 0 : 1;
}
static bool exists (pid_t p) { return kill (p, 0) == 0; }
static bool waitReady (fzproc::Helper& h)
{
    for (int k = 0; k < 1000 && h.alive() && h.region.data->state.load() != fzproc::Ready; ++k)
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    return h.region.data->state.load() == fzproc::Ready;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 3 && juce::String (argv[1]) == "--plugin-host")
    {
        juce::StringArray files;
        for (int i = 3; i < argc; ++i) files.add (argv[i]);
        if (files.joinIntoString (" ").contains ("crash"))   // un plugin qui plante en s'ouvrant
            raise (SIGSEGV);
        if (files.joinIntoString (" ").contains ("frozen"))  // un plugin qui ne finit jamais de s'ouvrir
            std::this_thread::sleep_for (std::chrono::seconds (60));
        runHelper (argv[2], files);
    }
    const auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    if (argc >= 2 && juce::String (argv[1]) == "--orphan")   // lance un assistant, dit son numero, puis « plante »
    {
        fzproc::Helper h;
        if (! h.start (self, {}, 48000, 128) || ! waitReady (h)) return 1;
        std::printf ("%d\n", (int) h.pid);
        std::fflush (stdout);
        std::_Exit (0);
    }

    std::puts ("process_link_tests\n-- 1. Echange");
    {
        fzproc::Word w { 5 };
        const double t = fzproc::nowMs();
        check (! fzproc::waitChange (w, 5, 30) && fzproc::nowMs() - t >= 29 && fzproc::nowMs() - t < 200, juce::String ("attente finie apres 30 ms (") + fzproc::waitMethod() + ")");
        std::thread other ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (20)); w.store (6); fzproc::wake (w); });
        check (fzproc::waitChange (w, 5, 2000), "reveille par un autre fil");
        other.join();
    }
    fzproc::Helper h;
    check (h.start (self, {}, 44100, 128) && waitReady (h), "l'assistant demarre");
    int answers = 0;
    for (int k = 0; k < 500; ++k)
        answers += h.ask (128) && h.answered (500) ? 1 : 0;
    check (answers == 500, "500 blocs demandes, 500 reponses");
    check (h.region.data->memory.load() > 0, "sa memoire : " + ProcessBench::mb (h.region.data->memory.load()));

    std::puts ("-- 2. Assistant bloque, puis tue");
    kill (h.pid, SIGSTOP);
    std::this_thread::sleep_for (std::chrono::milliseconds (50));   // le temps qu'il s'arrete vraiment
    double t = fzproc::nowMs();
    const bool asked = h.ask (128), late = ! h.answered (20);
    check (asked && late && fzproc::nowMs() - t < 200, "bloque : on n'attend que 20 ms");
    t = fzproc::nowMs();
    check (! h.ask (128) && fzproc::nowMs() - t < 5, "bloc suivant : saute tout de suite, sans attendre");
    check (h.alive(), "il est toujours la");
    kill (h.pid, SIGCONT);
    for (int k = 0; k < 200 && ! h.ask (128); ++k)
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    check (h.answered (500), "debloque : il repond de nouveau");
    kill (h.pid, SIGKILL);
    std::this_thread::sleep_for (std::chrono::milliseconds (50));
    h.ask (128);
    check (! h.answered (20) && ! h.alive() && WIFSIGNALED (h.ended) && WTERMSIG (h.ended) == SIGKILL, "tue : plus de reponse, et on le sait");

    std::puts ("-- 3. Le moteur disparait : l'assistant s'en va aussi");
    juce::ChildProcess orphan;
    check (orphan.start (juce::StringArray { self, "--orphan" }), "moteur d'essai lance");
    const int pid = orphan.readAllProcessOutput().getIntValue();
    bool left = false;
    for (int k = 0; k < 100 && ! left; ++k)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (30));
        left = ! exists (pid) || juce::File ("/proc/" + juce::String (pid) + "/stat").loadFileAsString().contains (") Z ");
    }
    check (pid > 0 && left, "assistant " + juce::String (pid) + " parti");
    {
        fzproc::Helper g;
        g.start (self, {}, 48000, 128);
        waitReady (g);
        const pid_t p = g.pid;
        g.stop();
        check (! exists (p), "stop() : parti, rien ne reste");
    }

    std::puts ("-- 4. La mesure");
    const auto dir = juce::File::createTempFile ("p3a");
    dir.createDirectory();
    const auto put = [&] (const char* name, const char* title)
    {
        const auto f = dir.getChildFile (juce::String (name) + ".fzplugin");
        f.replaceWithText ("<FUZZYPLUGIN name=\"" + juce::String (title) + "\"><PLUGIN name=\"" + title + "\" format=\"VST3\" file=\"/x/none.vst3\" isInstrument=\"1\"/></FUZZYPLUGIN>");
        return f.getFullPathName();
    };
    ProcessBench bench;
    bench.program = self;
    bench.seconds = 0.6;
    bench.openLimit = 1.5;
    bench.counts = { 1, 3 };
    bench.frames = 256;
    juce::StringArray lines, steps;
    bench.say = [&] (const juce::String& t2) { (t2.startsWith ("LINE") ? lines : steps).add (t2.substring (5)); };
    check (bench.run() && lines.joinIntoString ("\n").contains ("3 processes: average") && lines[lines.size() - 1].startsWith ("RESULT"), "sans plugin : 1 et 3 assistants mesures");
    check (steps[0].startsWith ("0 ") && steps.size() >= 3, "l'avancement est annonce");
    lines.clear();
    bench.files = { put ("absent", "Absent"), put ("crash", "Crasher"), put ("frozen", "Frozen") };
    check (bench.run(), "3 plugins qui ne vont pas : l'essai va au bout");
    const auto all = lines.joinIntoString ("\n");
    check (all.contains ("Not opened: Absent"), "pas ouvert : nomme");
    check (all.contains ("Crashed while opening: Crasher"), "plante en s'ouvrant : nomme");
    check (all.contains ("No answer while opening: Frozen"), "ne repond pas : nomme, et arrete");
    dir.deleteRecursively();
    std::printf ("process_link_tests : %d echec(s)\n", bad);
    return bad == 0 ? 0 : 1;
}
