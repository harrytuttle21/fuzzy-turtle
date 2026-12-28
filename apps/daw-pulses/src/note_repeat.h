// Fuzzy John DAW Pulses — Note Repeat et arpegiateur (V6o, V6s). Licence : GPLv3.
//
// REPEAT (global) : tant qu'il est en marche, les pads tenus se rejouent a la vitesse choisie.
// ARP (V6s, par son) : un son dont l'Arp est allume joue ses notes tenues une par une, avec ses
// reglages a lui (vitesse, sens, octaves, 16 pas : force, duree, transposition, ratchet, chance,
// nombre de pas, swing). Chaque son a son arpege (plusieurs a la fois) ; un son avec Arp n'est
// pas repete par le REPEAT. En lecture, les notes tombent sur la grille de la mesure ; a
// l'arret, elles partent de la premiere note frappee, au tempo. HOLD (global) : les notes des
// arpeges (V6s1f : et le REPEAT) continuent apres le relachement, jusqu'au prochain accord. Le calcul tourne dans son
// propre fil, comme l'horloge. Les notes du pattern ne passent jamais par ici.
#pragma once

#include "session.h"

#include <QString>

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
using session::SoundArp;

class NoteRepeat
{
public:
    struct Source { int group = 0, sound = 1, note = 60, velocity = 100; bool arp = false; };   // arp : note d'un arpege
    static constexpr int kRates = 9;                 // V6s3 : 1/2, 1/4 ... 1/32T
    static constexpr int kRate16 = 5;                // 1/16 (par defaut)
    static int rateFromName (const QString& name, int fallback);
    static int rateFromOldIndex (int oldIndex);      // numero d'avant la V6s3
    static constexpr int kDirs = 5;
    static const char* rateName (int rate);          // « 1/16 », « 1/8T »...
    static double rateRows (int rate);               // intervalle en lignes de pattern (1/16 = 1)
    static const char* dirName (int dir);            // Up, Down, Up&Down, Down&Up, Random

    NoteRepeat (Transport& transport, session::State& state, EngineLink& engine);
    ~NoteRepeat();

    std::atomic<bool> on { false };                  // REPEAT en marche
    std::atomic<bool> lock { false };                // LOCK : reste en marche, menu ferme
    std::atomic<bool> menu { false };                // menu sur l'ecran gauche de la Maschine
    std::atomic<int> rate { kRate16 };               // vitesse du REPEAT (1/16)
    std::atomic<bool> hold { false };                // ARP : les notes restent apres le relachement

    static constexpr int kMinRatchetMs = 25;         // notes de ratchet au moins a 25 ms d'ecart
    void setArp (int soundIndex, const session::SoundArp& a);   // reglages d'un son (copie pour le fil)
    bool arpOn (int soundIndex) const;
    int shownStep (int soundIndex) const;            // dernier pas joue par l'arpege de ce son (-1 : aucun)
    void setHold (bool on);                          // eteint : les notes gardees s'arretent

    void press (int key, const std::vector<Source>& notes);      // REPEAT ; key : pad 1-16 (ou autre cle unique)
    void pressArp (int key, const std::vector<Source>& notes);   // ARP du son de ces notes
    bool release (int key);                          // true : cette cle etait tenue ici
    void releaseAll();
    void releaseRepeat();                            // V6s : seulement le REPEAT (les arpeges continuent)
    bool holding() const;

    // Chaque note jouee (pour l'enregistrement) : la source, sa duree en lignes, accord (merge)
    std::function<void (const Source&, double gateRows, bool merge)> played;

private:
    using Clock = std::chrono::steady_clock;
    struct Held { std::vector<Source> notes; Clock::time_point pressed; bool down = true; };
    struct Pending { Clock::time_point when; Source source; int gateMs; };
    // Un « coureur » : le REPEAT (soundIndex -1), ou l'arpege d'un son
    struct Runner
    {
        int soundIndex = -1;
        std::map<int, Held> held;
        std::vector<Pending> pending;                // notes rapides (ratchet, swing)
        bool anchorSet = false, anchorPlaying = false;
        Clock::time_point anchor;
        long long lastTick = -1;
        int arpIndex = 0, stepIndex = 0;
        int shown = -1;
    };
    double intervalOf (const Runner& r) const;
    void playOrLater (Runner& r, const Source& s, int gateMs, double rowSec, double delayMs, Clock::time_point now);
    void serve (Runner& r, double rowSec, Clock::time_point now, double& waitSec);
    void tickRepeat (Runner& r, double rowSec, double interval);
    void tickArp (Runner& r, double rowSec, double interval);
    void startRunner (Runner& r, bool repeatFirstHit);

    void run();
    void playNow (const Source& s, int gateMs, double rowSec, bool merge);

    Transport& transport;
    session::State& state;
    EngineLink& engine;
    mutable std::mutex lockHeld;
    std::condition_variable wake;
    Runner repeat;                                   // le REPEAT global
    std::map<int, Runner> arps;                      // un arpege par son qui a des notes tenues
    std::vector<session::SoundArp> arpCfg;           // reglages de chaque son (16 groupes x 16)
    std::mt19937 random { 1234 };
    bool quit = false;
    std::thread thread;
};
