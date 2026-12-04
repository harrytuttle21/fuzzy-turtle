// Fuzzy John DAW Pulses — Note Repeat et arpegiateur (V6o). Licence : GPLv3.
//
// Tant que Note Repeat est en marche, les pads tenus se rejouent a la vitesse choisie (REPEAT),
// ou les notes tenues sont jouees une par une (ARP : sens, octaves). En lecture, les notes
// tombent sur la grille de la mesure ; a l'arret, elles partent du premier pad frappe, au tempo.
// L'arpege passe par 16 pas (ArpStep) : tous allumes pour l'instant ; leur edition (mini
// sequenceur) viendra ensuite. Le calcul tourne dans son propre fil, comme l'horloge.
#pragma once

#include "session.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

class EngineLink;
class Transport;

struct ArpStep
{
    bool on = true;                                  // pas joue (sinon : silence)
    int velocity = 100;                              // % de la force de frappe
    int gate = 80;                                   // % de l'intervalle
    int transpose = 0;                               // demi-tons
    int ratchet = 1;                                 // notes rapides sur le pas (1 a 4)
    int chance = 100;                                // % de chances de jouer
};

class NoteRepeat
{
public:
    struct Source { int group = 0, sound = 1, note = 60, velocity = 100; };
    static constexpr int kRates = 8;
    static constexpr int kDirs = 5;
    static const char* rateName (int rate);          // « 1/16 », « 1/8T »...
    static double rateRows (int rate);               // intervalle en lignes de pattern (1/16 = 1)
    static const char* dirName (int dir);            // Up, Down, Up&Down, Down&Up, Random

    NoteRepeat (Transport& transport, session::State& state, EngineLink& engine);
    ~NoteRepeat();

    std::atomic<bool> on { false };                  // en marche
    std::atomic<bool> lock { false };                // LOCK : reste en marche, menu ferme
    std::atomic<bool> menu { false };                // menu sur l'ecran gauche de la Maschine
    std::atomic<int> rate { 4 };                     // 1/16
    std::atomic<int> mode { 0 };                     // 0 REPEAT, 1 ARP
    std::atomic<int> dir { 0 };                      // Up
    std::atomic<int> octaves { 0 };                  // -3 a +3

    void setSteps (const std::array<ArpStep, 16>& s, int count);
    void press (int key, const std::vector<Source>& notes);   // key : pad 1-16 (ou autre cle unique)
    bool release (int key);                          // true : cette cle etait tenue ici
    void releaseAll();
    bool holding() const;

    // Chaque note jouee (pour l'enregistrement) : la source, sa duree en lignes, accord (merge)
    std::function<void (const Source&, double gateRows, bool merge)> played;

private:
    using Clock = std::chrono::steady_clock;
    struct Held { std::vector<Source> notes; Clock::time_point pressed; };
    struct Pending { Clock::time_point when; Source source; int gateMs; };

    void run();
    void tick (double rowSec, double interval);      // une note de la grille (fil du Note Repeat)
    void playNow (const Source& s, int gateMs, double rowSec, bool merge);

    Transport& transport;
    session::State& state;
    EngineLink& engine;
    mutable std::mutex lockHeld;
    std::condition_variable wake;
    std::map<int, Held> held;
    std::vector<Pending> pending;                    // notes rapides (ratchet)
    std::array<ArpStep, 16> steps {};
    int stepCount = 16;
    bool anchorSet = false;
    bool anchorPlaying = false;
    Clock::time_point anchor;
    long long lastTick = -1;
    int arpIndex = 0, stepIndex = 0;
    std::mt19937 random { 1234 };
    bool quit = false;
    std::thread thread;
};
