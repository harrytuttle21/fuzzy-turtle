// Fuzzy John DAW Pulses — lien avec le moteur audio (fuzzy_pad_sound --osc, JUCE).
// Le moteur tourne dans son propre programme ; on lui parle en OSC (UDP local) :
// port 57390 pour lui envoyer les notes, port 57391 pour recevoir son etat.
// Licence : GPLv3.
#pragma once
#include "session.h"

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>

#include <array>
#include <vector>
#include <atomic>

class QUdpSocket;

struct AudioState
{
    QString device;
    double rate = 0;
    int buffer = 0;
    double latencyMs = 0;
    int xruns = 0;
    QStringList outputs, inputs;
    QStringList channels;                         // E3 : noms des sorties de la carte en cours (une par canal)
    QList<int> rates, buffers;                    // choix possibles pour la carte en cours
    double cpu = -1;                              // charge du calcul audio (%), -1 = inconnue
    bool valid() const { return rate > 0; }
};

struct MidiState                                  // Settings > MIDI : ports vus par le moteur
{
    QStringList inputs, outputs;
    QString input, output;                        // ports ouverts (RC3 : entrees, une par ligne)
    int inCount = 0, outCount = 0;                // messages recus / envoyes (temoins)
    double clockBpm = 0;                          // tempo de l'horloge recue
};

class EngineLink : public QObject
{
    Q_OBJECT
public:
    static constexpr quint16 kEnginePort = 57390, kReplyPort = 57391;

    explicit EngineLink (QObject* parent = nullptr);
    ~EngineLink() override;

    // Cherche le moteur : variable FUZZY_ENGINE, sinon dans l'application (RC1), sinon
    // prototypes/pad-sound/build/... en remontant depuis l'application. Chaine vide si introuvable.
    static QString findEngine();

    // P3b : lus une seule fois, au lancement de l'appli (un moteur relance garde le meme mode)
    bool separatePlugins = false;
    QStringList keptInside;
    QStringList startArguments (const QString& output) const;
    bool start (const QString& output = {});    // demarre le moteur (s'il n'est pas deja la)
    void stop();
    bool running() const;
    QString error() const { return lastError; }
    const AudioState& state() const { return audio; }

    // Envoi : utilisable depuis n'importe quelle tache (pads lus dans une tache a part).
    void hit (int sound, int velocity, int note, int group, bool adsr, int releaseMs = 150,
              int gateMs = 0, int synth = 0, int pan = 64, int poly = 4) const;   // poly : notes en meme temps du son
    void noteOff (int sound, int note, int group) const;
    void cut (int sound, int group) const;           // couper ce son tout de suite (pads « Cuts »)
    // V6z : parametres d'un plugin ouvert. kind 0 = instrument (a = groupe 0-15, b = son 1-16), 1 = effet (a = chaine, b = 0-3)
    struct PluginParam { QString name, text; float value = 0; int steps = 0; };   // steps 0 = continu
    void getParams (int kind, int a, int b, int first, int count) const;   // reponse : paramsReceived
    void setParam (int kind, int a, int b, int index, float value) const;   // reponse : paramChanged
    void liveStrip (int fx, float x, bool on) const;  // PF1 : effet, place sur le ruban (0-1), doigt pose
    void liveSet (int fx, int knob, float value) const;
    void setPlaceNames (int group, const QStringList& names) const;   // SC1 : le nom du groupe, puis ceux de ses 16 pads (vide : rien)
    void offLive() const;                            // plus rien de tenu : le moteur relache les notes jouees en direct
    void click (bool accent, int volume) const;   // metronome
    void panic() const;
    void setAllMute (bool on, bool midiToo) const;   // Mute general : rien ne sort, la lecture continue ; midiToo : synthes externes
    void stopNotes() const;                          // 03/12 : Stop : les notes du pattern (avec duree) s'arretent
    // V6j : export WAV en temps reel : bits (16, 24, 32 flottant), 33 chemins (mix, 16 groupes,
    // 16 pistes du Multi ; "" = pas de fichier). stop : les fichiers restent ; cancel : effaces.
    void exportStart (int bits, const QStringList& paths, bool normalize = false, bool turn = false) const;   // NOR1 : normalize : crete du mix a -1 dB
    void exportStop() const;
    void exportCancel() const;
    // Sample d'un son (WAV, AIFF, FLAC, Ogg, MP3... lu directement) ; "" = retour au son de synthese
    void setSample (int group, int sound, const QString& path, int rootNote, int maxSeconds = 30) const;
    void setAudioMode (int group, int sound, bool on) const;   // V5f : lecture du fichier entier
    void setSoundMuted (int group, int sound, bool on) const;  // V5i : coupe pendant la lecture
    void setOut (int kind, int index, int pair) const;   // E3 : 0 son, 1 groupe, 2 piste du Multi, 3 metronome ; 0 = Main (1-2), 1 = 3-4... ; son -1 = son groupe
    void setSend (int kind, int index, int bus, int level) const;   // BUS1 : kind 1 = groupe ; level 100 = autant que le son
    void setBus (int bus, bool mute, bool solo, int volume, int pan) const;
    void setSoundVolume (int group, int sound, int permille) const;   // 08/12 : volume d'un son (1000 = tel quel)
    // D1 : longs fichiers audio lus depuis le disque ; cue : les endroits (s) d'ou Play peut partir, a preparer
    struct DiskState { int files = 0; double savedMB = 0; int lateMs = 0; QStringList lost, compressed; QHash<QString, double> packedSamples; };   // compressed : longs, mais gardes en memoire
    void setDisk (bool on) const;
    void convert (int id, const QString& from = {}, const QString& to = {}, int bits = 24, const QString& comment = {}) const;   // D3 : compresse -> WAV (id 0 : arreter)
    void cueClips (const QList<double>& seconds) const;
    const DiskState& diskState() const { return disk; }
    void loadClip (int slot, const QString& file) const;       // V6a : bloc Multi ("" = liberer)
    // V6b : lecture des blocs du Multi. La timeline est en secondes et ne reboucle pas.
    void setClipSpot (int track, int index, int slot, double start, double fileIn = 0, double keep = 0,
                      double fadeIn = 0, double fadeOut = 0, double rate = 1) const;   // T2 : rate = tempo du projet / du bloc ; slot -1 = place vide ; V6e : rognage ; V6f : fondus
    void clearClipSpots (int track) const;
    void setClipTrack (int track, bool mute, bool solo, double volume, int pan = 64) const;   // volume 0-100 ; lot 3 : pan 0-127
    void playClips (double fromSeconds, double within = 0) const;   // T2 : within : ecart (s) laisse tel quel
    void holdClips() const;                          // T2 : les places envoyees apres attendent le prochain playClips
    void stopClips() const;
    void setClipLoop (double from, double to) const;   // lot 3 : boucle du Multi seul (s) ; to <= from : aucune
    // Boucle d'un son (debut et fin en fractions du fichier) ; forme d'onde pour l'editeur
    // ED1 : un WAV avec gain et fondus, fait a partir de from (id 0 : arreter) ; secondes dans le sens du fichier
    void renderSound (int id, const session::SoundEdit& edit = {}, const QString& to = {}, const QString& comment = {}) const;
    void setLoop (int group, int sound, bool on, float start, float end) const;
    void requestPeaks (int group, int sound) const;
    void requestClipWave (int slot, int first) const;   // S2b
    void setReverse (int group, int sound, bool on) const;   // sample a l'envers
    void setOutput (const QString& output) const;
    // Reglages audio complets (vide / 0 = garder la valeur actuelle)
    void setAudio (const QString& output, const QString& input, int rate, int buffer) const;
    // MIDI (Settings > MIDI) : ports, horloge (0 non, 1 envoyer, 2 recevoir), Start / Stop, Thru
    void setMidi (const QString& input, const QString& output, int clock, bool startStop, bool thru, bool noEcho = false) const;
    // P2 : a chaque ligne, juste avant ses notes : tempo, ligne (du morceau, ou depuis Play), et par groupe la signature et
    // la place dans la mesure. Le moteur en fait la position donnee aux plugins (play_clock.h)
    struct GroupBar { int num = 4, den = 4, inBar = 0; };
    void playRow (double bpm, int row, const std::array<GroupBar, 16>& bars) const;
    void setPluginSync (int kind, int a, int b, bool on) const;   // kind 0 : groupe, son ; 1 : chaine, effet
    void setTransport (bool playing, double bpm) const;   // horloge MIDI envoyee
    // Plugins (V5a) : fenetre du plugin, etat enregistre dans son fichier .fzplugin
    void editPlugin (int group, int sound) const;
    // W1 : combien de fenetres de plugins garder cachees (0 : aucune), et les plugins dont la fenetre est toujours detruite
    void setKeptWindows (int count, const QStringList& except) const;
    void askKeptWindows() const;                   // -> keptWindows
    void savePlugin (int group, int sound, const QString& file) const;
    // Effets en insert (V5b) : chaine 0-15 = groupe, 16 = master ; effet 0-3
    void setFx (int chain, int slot, const QString& file) const;   // "" = retirer
    void setFxBypass (int chain, int slot, bool on) const;
    void setFxChainOff (int chain, bool off) const;   // V5d : toute la chaine court-circuitee
    void setFxTails (bool ringOut) const;             // V6u : effet coupe : sa queue sonne (Ring out) ou Cut
    void moveFx (int chain, int from, int to) const;  // V5d : ordre des effets (plugins gardes)
    void editFx (int chain, int slot) const;
    void copyPlugin (int kind, int a, int b, const QString& file) const;   // P3e : copie de ses reglages, sans attendre ; reponse : pluginCopied
    void setKeysInPlugins (bool on) const;         // FX1a : le clavier joue aussi dans les fenetres des autres plugins
    void crashTest (int kind, int a, int b) const;   // P3d : arrete net le processus de ce plugin (0 instrument, 1 effet)
    void saveFx (int chain, int slot, const QString& file) const;
    // Groupe joue par un instrument MIDI externe : canal 1-16 (0 = sons de l'app)
    void setMidiOutChannel (int group, int channel) { if (group >= 0 && group < 16) midiOutCh[(size_t) group] = channel; }
    int midiOutChannel (int group) const { return group >= 0 && group < 16 ? midiOutCh[(size_t) group].load() : 0; }
    // RC3 : groupe envoye en MIDI : ses sons internes jouent aussi (« + App sounds ») ; pads envoyes avec
    // les notes d'un kit de batterie (« Drum notes »)
    void setMidiPlusApp (int group, bool on) { if (group >= 0 && group < 16) midiPlusApp[(size_t) group] = on; }
    bool midiPlusAppOn (int group) const { return group >= 0 && group < 16 && midiPlusApp[(size_t) group]; }
    void setMidiDrums (int group, bool on) { if (group >= 0 && group < 16) midiDrums[(size_t) group] = on; }
    bool midiDrumsOn (int group) const { return group >= 0 && group < 16 && midiDrums[(size_t) group]; }
    // Ce son a un vrai instrument dans l'appli (sans lui, « + App sounds » n'a rien a jouer)
    void setAppSound (int index, bool on) { if (index >= 0 && index < 256) appSound[(size_t) index] = on; }
    // Note de batterie (General MIDI, celles des pads de la MC-101) de chaque son ; Drums 3 : selon les roles du kit
    int drumNote (int group, int sound) const;
    void setDrumNotes (int group, const std::array<int, 16>& notes);
    // Note MIDI envoyee pour ce son
    int midiOutNote (int group, int sound, int note) const { return midiDrumsOn (group) ? drumNote (group, sound) : note >= 0 ? note : 35 + sound; }
    // 31/12 : fin de toutes les notes d'un canal (un groupe qui en change)
    void midiQuiet (int channel) const;
    // RC3 : tant qu'il existe, ce son n'est pas envoye en MIDI depuis cette tache : la note vient de
    // l'appareil de sortie, qui l'a deja jouee
    struct NoMidiOut
    {
        NoMidiOut (int group, int sound, const QString& port = {});   // port vide : vers aucune sortie
        ~NoMidiOut();
    };
    const MidiState& midiState() const { return midi; }

signals:
    void stateChanged();                          // nouvel etat audio recu
    void meters (const std::array<float, 17>& peaks);   // vumetres : groupes 0-15 + master
    void soundMeters (const std::vector<float>& peaks); // vumetres des 256 sons (groupe x 16 + son - 1)
    void busMeters (const std::vector<float>& peaks);   // BUS1 : vumetres des 4 bus
    void multiMainMeter (float peak);                // AV1 : toutes les pistes ensemble
    void multiMeters (const std::vector<float>& peaks); // V6g : vumetres des 16 pistes du Multi
    void exportReady (double sampleRate);                // V6j : le moteur ecrit, on peut jouer
    // V6j : export fini (ok = 0 : annule ou erreur ; files = fichiers ecrits, ou « error: ... »)
    // mixPeak : avant l'arrondi de la sortie, 1 = 0 dB (NOR1)
    void exportDone (bool ok, double mixPeak, int dropped, double seconds, const QStringList& files);
    void exportNormalizing (double progress, double mixGain, double othersGain);   // NOR1 : entre /export/stop et exportDone
    void stopped (const QString& why);
    void sampleError (const QString& path);       // fichier illisible
    void samplePeaks (int group, int sound, double seconds, const QList<float>& peaks);   // 0-1
    void soundEnded (int group, int sound);       // V5f : un son Audio SP est arrive au bout
    // V6a : bloc charge — emplacement, fichier, duree (s), erreur, 256 crêtes
    void clipWave (int slot, const QString& file, int first, int total, const QByteArray& peaks);   // S2b : un morceau de l'onde detaillee
    void diskChanged();                              // D1
    void soundRendered (int id, int stage, double progress, double gain, const QString& error);   // ED1 : 1 en cours, 2 fini, 3 rate
    void converting (int id, int stage, double progress, double peak, const QString& error);   // D3 : 1 en cours, 2 fini, 3 rate
    void clipLoaded (int slot, const QString& file, double seconds, const QString& error, const QVector<float>& peaks);
    void midiStateChanged();
    void midiNote (int channel, int note, int velocity, const QString& from);   // velocite 0 = relachee ; from : appareil
    void midiCc (int channel, int number, int value);
    void midiClock (double bpm);                  // horloge recue
    void midiTransport (bool play);               // Start / Stop recu
    // Instrument SFZ / Decent Sampler charge : zones jouables, Mo, fichiers manquants, erreur
    void instrumentLoaded (int group, int sound, int zones, double megabytes, const QStringList& missing, const QString& error);
    void pluginCopied (const QString& file, bool ok);
    void keptWindows (int count, int engineMB, int pluginsMB);   // W1 : fenetres gardees ; memoire du moteur, des plugins separes
    void pluginWindow (int kind, int a, int b, bool open);   // P3e : fenetre d'un plugin separe ouverte ou fermee
    void pluginCrashed (int kind, int a, int b, const QString& name, bool frozen = false);   // P3b : son processus ; le moteur, lui, continue (frozen, P3d : il ne repondait plus)
    void pluginLoaded (int group, int sound, const QString& name, const QString& error);
    void crashed();                               // le moteur s'est arrete tout seul (plantage, souvent un plugin)
    void pluginSaved (int group, int sound, const QString& file, bool ok);
    void fxLoaded (int chain, int slot, const QString& name, const QString& error);
    void fxSaved (int chain, int slot, const QString& file, bool ok);
    // V6z : total = nombre de parametres (-1 : pas de plugin ouvert) ; first = index du premier de la liste
    void fxBypassAsked (int chain, int slot);        // BYP1 : bouton Bypass de la fenetre d'un effet Fuzzy
    void paramsReceived (int kind, int a, int b, int total, int first, const QList<EngineLink::PluginParam>& params);
    void paramChanged (int kind, int a, int b, int index, float value, const QString& text);
    void keyRelayed (int character, bool down);   // FX1a : touche tapee dans la fenetre d'un plugin
    void paramTouched (int kind, int a, int b, int index, const QString& name, float value, const QString& text);   // fenetre du plugin

private:
    DiskState disk;                                  // D1
    void send (const QByteArray& packet) const;
    void readReplies();

    QProcess process;
    QUdpSocket* replies = nullptr;
    int sendSocket = -1;                          // socket UDP simple : envoi sans verrou
    mutable std::atomic<int> lost { 0 };          // messages perdus malgre les nouveaux essais
    AudioState audio;
    bool stopping = false;                        // arret demande (pas un plantage)
    MidiState midi;
    std::array<std::atomic<int>, 16> midiOutCh {};
    std::array<std::atomic<bool>, 16> midiPlusApp {}, midiDrums {};
    std::array<std::atomic<int>, 256> drumNotes {};   // 0 : note du role fixe
    std::array<std::atomic<bool>, 256> appSound {};
    QString lastError;
};
