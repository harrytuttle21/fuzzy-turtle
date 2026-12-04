// Fuzzy John DAW Pulses — Note Repeat et arpegiateur (V6o). Licence : GPLv3.
//
// Tant que Note Repeat est en marche, les pads tenus se rejouent a la vitesse choisie (REPEAT),
// ou les notes tenues sont jouees une par une (ARP : sens, octaves). En lecture, les notes
// tombent sur la grille de la mesure ; a l'arret, elles partent du premier pad frappe, au tempo.
// L'arpege suit le motif (session::ArpPattern) du groupe des pads tenus : pas allumes / eteints,
// force, duree, transposition, ratchet, chance, nombre de pas et swing (V6p). HOLD : les notes
// continuent apres avoir lache les pads, jusqu'au prochain accord. Le calcul tourne dans son
// propre fil, comme l'horloge.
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

using session::ArpStep;
using session::ArpPattern;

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
    std::atomic<bool> hold { false };                // V6p : ARP : les notes restent apres le relachement
    std::atomic<int> shownStep { -1 };               // V6p : dernier pas joue (affichage), -1 = aucun
    std::atomic<int> shownGroup { -1 };              // V6p : groupe du motif en cours

    static constexpr int kMinRatchetMs = 25;         // V6p : notes de ratchet au moins a 25 ms d'ecart
    void setPattern (int group, const ArpPattern& p); // V6p : motif d'un groupe (copie pour le fil)
    void setHold (bool on);                          // eteint : les notes gardees s'arretent
    void press (int key, const std::vector<Source>& notes);   // key : pad 1-16 (ou autre cle unique)
    bool release (int key);                          // true : cette cle etait tenue ici
    void releaseAll();
    bool holding() const;

    // Chaque note jouee (pour l'enregistrement) : la source, sa duree en lignes, accord (merge)
    std::function<void (const Source&, double gateRows, bool merge)> played;

private:
    using Clock = std::chrono::steady_clock;
    struct Held { std::vector<Source> notes; Clock::time_point pressed; bool down = true; };
    struct Pending { Clock::time_point when; Source source; int gateMs; };
    void playOrLater (const Source& s, int gateMs, double rowSec, double delayMs, Clock::time_point now);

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
    std::array<ArpPattern, session::kGroups> patterns {};
    int arpGroup = 0;                                // groupe du dernier pad frappe (son motif)
    bool anchorSet = false;
    bool anchorPlaying = false;
    Clock::time_point anchor;
    long long lastTick = -1;
    int arpIndex = 0, stepIndex = 0;
    std::mt19937 random { 1234 };
    bool quit = false;
    std::thread thread;
};
