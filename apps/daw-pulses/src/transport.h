// Fuzzy John DAW Pulses — transport : horloge, sequenceur, metronome.
// L'horloge tourne dans sa propre tache, a l'heure precise : 4 lignes par temps ; elle joue
// les notes des patterns (decalages fins compris) et le metronome. Jamais retardee par
// l'interface. Licence : GPLv3.
#pragma once
#include "session.h"

#include <QObject>

#include <atomic>
#include <mutex>
#include <thread>

class EngineLink;
namespace seq { class Sequencer; }

class Transport : public QObject
{
    Q_OBJECT
public:
    Transport (const EngineLink& engine, seq::Sequencer& sequencer, session::State& state,
               QObject* parent = nullptr);
    ~Transport() override;

    void play();                                 // reprend la ou on s'etait arrete
    void pause();                                // arret, la position est gardee
    void stop();                                 // arret et retour au debut
    void restart();                              // retour au debut et lecture
    void jumpTo (int target);
    int rowIndexNow() const { return rowIndex.load(); }                       // Piano Roll / Tracker : la lecture continue a cette ligne
    bool playing() const { return isPlaying; }

    // T2 (25/12) : pendant la lecture, l'audio du Multi se recale au debut de la mesure suivante, une fois le tempo stable.
    // within : ecart (s) laisse tel quel (horloge MIDI recue : le tempo peut varier sans arret)
    void setBpm (double bpm, double within = 0.012);
    void realignMulti();                         // T2 : meme recalage a la mesure suivante (tempo d'un bloc corrige)
    double bpm() const { return tempo; }
    void setMetronome (bool on) { metro = on; }
    bool metronome() const { return metro; }
    void setMetronomeVolume (int v) { metroVolume = v; }
    int metronomeVolume() const { return metroVolume; }

    // Position de lecture en lignes, avec la fraction (pour l'enregistrement). Sure depuis
    // n'importe quelle tache.
    double position() const;
    // V6o : derniere ligne dont les notes sont parties (le Note Repeat n'enregistre qu'apres elle,
    // sinon la note enregistree serait jouee une 2e fois par le pattern)
    int rowDone() const { return doneRow; }
    double rowSeconds() const { return 60.0 / tempo / 4.0; }

    // V6b : position de la timeline Multi, en secondes. Elle avance tout droit et ne reboucle
    // pas avec les patterns : une longue prise se deroule entiere pendant que le pattern tourne.
    double multiSeconds() const;
    void setMultiSeconds (double seconds);       // deplacement du curseur, a l'arret
    // V6h : en mode Song, la timeline Multi suit le morceau (retour de boucle, saut de bloc) ;
    // « Free run » (false) : elle continue tout droit, comme avant.
    void setMultiFollowsSong (bool on) { multiFollow = on; }
    // V6j : export : la lecture s'arrete toute seule a cette ligne du morceau (-1 : jamais) ;
    // reachedSongEnd : elle s'est arretee seule (fin du morceau ou cette ligne), pas par STOP
    void setStopAtSongRow (int row) { stopSongRow = row; reachedEnd = false; }
    bool reachedSongEnd() const { return reachedEnd; }
    // EX1 : export du Multi Audio seul : les pistes audio jouent, aucune note des patterns ; la lecture s'arrete toute seule a
    // cette heure de la timeline (s). -1 : lecture normale
    // MA2 : turns : sans compter les retours de la boucle audio (export d'un tour : `seconds` = fin de la boucle + ce tour)
    void setAudioOnlyUntil (double seconds, bool turns = false) { audioUntil = seconds; untilTurns = turns; reachedEnd = false; }
    bool multiFollowsSong() const { return multiFollow; }
    // lot 3 (08/12) : boucle du Multi quand il joue seul (pas cale sur la Song) : meme interrupteur
    // Loop et meme zone que la Song (sans zone : toute la Song). Recalculee au Play et a chaque ligne ;
    // l'interface l'appelle aussi apres un changement. from / to en secondes (-1 : pas de boucle).
    void resendMultiLoop() const;                    // ED3 : apres l'ecoute d'un bloc seul
    void updateMultiLoop();
    void multiLoop (double& from, double& to) const { from = loopFrom; to = loopTo; }
    // MA2 : la boucle de l'audio (« Loop This Block »), en secondes, sans arrondi a la mesure ; to <= from : aucune. Elle compte
    // quand Loop est allume et que l'audio ne suit pas la Song ; elle passe alors avant la zone de la Song
    void setAudioLoop (double from, double to);
    bool audioAlone() const;                         // l'audio ne suit pas la Song (PLAY SONG eteint, Song vide ou Free run)

signals:
    void beat (int beatInBar);                   // 0-3, dans la tache de l'interface
    void row (int row);                          // ligne jouee (tete de lecture)
    void playingChanged (bool playing);
    void played (int group, int sound, int note, int gateMs);   // note du pattern (affichage clavier)

private:
    void run();
    double lineAt (long long ns) const;          // T2 : position de la timeline Multi a cette heure (s)

    const EngineLink& engine;
    seq::Sequencer& sequencer;
    session::State& state;
    std::thread clock;
    std::atomic<bool> isPlaying { false }, quit { false };
    std::atomic<double> tempo { 120.0 };
    std::atomic<bool> metro { true };
    std::atomic<int> metroVolume { 90 };
    std::atomic<int> rowIndex { 0 };             // prochaine ligne a jouer
    std::atomic<int> jumpRow { -1 };             // saut demande (lecture en cours)
    std::atomic<int> currentRow { 0 };           // ligne en cours
    std::atomic<int> doneRow { -1 };             // V6o
    std::atomic<double> multiBase { 0 };         // V6b : position de la timeline au dernier depart
    std::atomic<long long> multiStartNs { 0 };   // heure de ce depart (steady_clock)
    std::atomic<bool> multiFollow { true };      // V6h
    // T2 : la timeline est en secondes au tempo `lineSec` (duree d'une ligne). L'horloge la passe au nouveau tempo sur une
    // ligne : elle garde sa place dans les mesures. tempoTurns : nombre de changements ; le moteur se recale pour le dernier.
    std::atomic<double> lineSec { 0.125 };
    std::atomic<int> tempoTurns { 0 };
    std::atomic<long long> tempoNs { 0 };        // heure du dernier changement
    std::atomic<double> tempoWithin { 0.012 };
    std::atomic<double> loopFrom { -1 }, loopTo { -1 };   // lot 3 : boucle du Multi seul (s)
    std::mutex loopLock;                         // lot 3 : updateMultiLoop depuis 2 taches
    std::atomic<int> stopSongRow { -1 };         // V6j
    std::atomic<double> audioUntil { -1 };       // EX1
    std::atomic<bool> untilTurns { false };      // MA2
    std::atomic<double> audioLoopFrom { -1 }, audioLoopTo { -1 };   // MA2
    std::atomic<bool> reachedEnd { false };
    std::atomic<long long> currentRowStartNs { 0 };   // heure de la ligne en cours (steady_clock)
};
