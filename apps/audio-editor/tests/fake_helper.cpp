// Fuzzy Quick Audio Editor — fuzzy_plugin_helper, avec les faux plugins des tests. Une fausse recherche aussi. Licence : GPLv3.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

void fakePlugins();
namespace audio { int pluginHelper (int, char**); }

int main (int argc, char** argv)
{
    if (argc > 2 && std::strcmp (argv[1], "--scan-plugins") == 0 && std::getenv ("FUZZY_FAKE_SCAN") != nullptr)      // plante une fois, puis finit
    {
        const std::string out = argv[2], mark = out + ".once";
        std::puts ("SCAN /Library/Audio/Plug-Ins/VST3/Old Flanger.vst3");
        std::fflush (stdout);
        if (! std::ifstream (mark).good()) { std::ofstream (mark) << 1; std::abort(); }
        std::ifstream in (std::getenv ("FUZZY_FAKE_SCAN"));
        std::ofstream (out) << in.rdbuf();
        std::puts ("DONE 3");
        return 0;
    }
    fakePlugins();
    return audio::pluginHelper (argc, argv);
}
