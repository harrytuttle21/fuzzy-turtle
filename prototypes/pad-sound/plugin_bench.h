// Fuzzy Turtle - banc d'essai d'un plugin (P1a, 22/12) : fuzzy_pad_sound --test-plugin son.fzplugin
//
// Processus a part, sans carte son : un plugin qui plante n'arrete que son essai. Il passe par le meme code que le
// moteur (PluginRack) : l'ouvrir avec ses reglages, le jouer, changer la frequence, le fermer apres 2, 5, 10 puis 20 s,
// et le remplacer deux fois de suite (comme deux changements de projet rapides). Environ une minute par plugin.
// Dans le terminal (lu par DAW Pulses) : « STEP pour-cent action age » avant chaque action, puis « PASS » ou
// « FAIL raison » ; « OPENED ms » apres la premiere ouverture (P1a2). Pas de derniere ligne : il a plante pendant la derniere action annoncee.
// --test-ages 5,10,20 : seulement ces durees, sans le remplacement rapide (DAW Pulses relance ainsi apres un plantage a 2 s,
// pour savoir a partir de quand le plugin se ferme bien).
#pragma once
#include "plugin_host.h"
#include <functional>
#include <thread>
#include <utility>

struct PluginBench
{
    PluginRack& rack;
    juce::File file;
    std::vector<double> ages { 2, 5, 10, 20 };       // secondes entre l'ouverture et la fermeture
    bool quickReplace = true;
    double scale = 1.0;                              // (tests : plus court)
    std::function<void (const juce::String&)> say = [] (const juce::String&) {};
    std::function<void (int)> pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    static constexpr int kBlock = 96;
    int slot = 0;
    std::atomic<double> rate { 48000.0 };
    std::atomic<bool> playing { false }, quit { false };

    // Le « fil audio » : des blocs de 96 echantillons a l'heure, une note tous les quarts de seconde
    void audio()
    {
        std::array<PluginSlot*, 256> active {};
        std::vector<float> left ((size_t) kBlock), right ((size_t) kBlock);
        juce::Random noise (1);
        auto next = std::chrono::steady_clock::now();
        double sinceNote = 1.0;
        bool rolling = false;
        while (! quit)
        {
            {
                PluginRack::Block block (rack);
                if (const bool on = playing; on != rolling)   // P2 : comme dans un projet : Play a 120, puis Stop
                {
                    rolling = on;
                    if (on) rack.clock.row (120, 0, {});
                    else rack.clock.stopped (120);
                }
                rack.clock.beginBlock (kBlock, rate);
                sinceNote += kBlock / rate.load();
                const bool hit = playing && sinceNote >= 0.25;
                if (hit) sinceNote = 0;
                if (slot < PluginRack::kSounds)
                {
                    static constexpr int notes[] { 60, 64, 67, 48 };
                    if (hit) rack.noteOn (slot, notes[noise.nextInt (4)], 100, (int) (rate.load() * 0.15), 64);
                    rack.process (kBlock, active);
                }
                else
                {
                    for (int i = 0; i < kBlock; ++i)
                        left[(size_t) i] = right[(size_t) i] = playing ? (noise.nextFloat() - 0.5f) * 0.1f : 0.0f;
                    rack.processChain (0, left.data(), right.data(), kBlock);
                }
            }
            next += std::chrono::microseconds ((long long) (kBlock / rate.load() * 1e6));
            const auto now = std::chrono::steady_clock::now();
            if (next < now - std::chrono::milliseconds (200))
                next = now;                          // plugin lent : pas de rattrapage
            std::this_thread::sleep_until (next);
        }
    }

    void wait (double seconds)
    {
        const double until = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0 * scale;
        do
        {
            pump (10);
            rack.freeRetired();
        }
        while (juce::Time::getMillisecondCounterHiRes() < until);
    }

    // Renvoie "" (rien n'a plante) ou l'erreur d'ouverture
    juce::String run()
    {
        if (! file.existsAsFile())
            return "file not found: " + file.getFullPathName();
        double total = 0, done = 0;
        for (double a : ages) total += a + 3;
        if (quickReplace) total += 6;
        const auto step = [&] (const char* what, double age) { say ("STEP " + juce::String ((int) (100.0 * done / total)) + " " + what + " " + juce::String (age)); };
        const auto spend = [&] (double seconds) { wait (seconds); done += seconds; };
        juce::PluginDescription d;
        if (auto xml = juce::XmlDocument::parse (file))
            if (auto* p = xml->getChildByName ("PLUGIN"))
                d.loadFromXml (*p);
        slot = d.isInstrument ? 0 : PluginRack::fxSlot (0, 0);
        rack.retireMs = 50;
        rack.closeDelayMs = 0;                       // ici, c'est le banc qui choisit l'age
        std::thread player ([this] { audio(); });
        const auto finish = [&] (const juce::String& result) { quit = true; player.join(); return result; };
        bool timed = false;
        const auto open = [&] (double age, const char* what)
        {
            step (what, age);
            juce::String name;
            const double start = juce::Time::getMillisecondCounterHiRes();
            const auto error = rack.replace (slot, file, rate, 4096, name);
            if (error.isEmpty() && ! std::exchange (timed, true))
                say ("OPENED " + juce::String ((int) (juce::Time::getMillisecondCounterHiRes() - start)));
            return error;
        };
        const auto closed = [&]                      // le temps de recevoir son silence, puis de se fermer (10 s au plus)
        {
            for (int k = 0; k < 1000 && rack.retiredCount() > 0; ++k)
            {
                pump (10);
                rack.freeRetired();
            }
        };
        for (double age : ages)
        {
            if (const auto error = open (age, "open"); error.isNotEmpty())
                return finish (error);
            step ("play", age);
            playing = true;
            if (age >= 10)                           // changement de frequence, au milieu
            {
                spend (age / 2 - 1);
                step ("rate", age);
                for (double r : { 44100.0, 48000.0 })
                {
                    rate = r;
                    rack.reprepare (r, 4096);
                    spend (1);
                }
                step ("play", age);
                spend (age / 2 - 1);
            }
            else
                spend (age);
            step ("close", age);                     // les notes jouent encore, comme dans un vrai projet
            rack.clear (slot);
            closed();
            step ("after", age);                     // ses taches de fond peuvent encore planter
            spend (3);
        }
        if (! quickReplace)
            return finish ({});
        for (const char* what : { "open", "replace" })   // l'ancien, ouvert depuis 1 s, se ferme juste apres l'arrivee du nouveau
        {
            if (const auto error = open (1, what); error.isNotEmpty())
                return finish (error);
            spend (1);
        }
        closed();
        spend (2);
        step ("close", 3);
        rack.clear (slot);
        closed();
        step ("after", 3);
        spend (2);
        return finish ({});
    }
};
