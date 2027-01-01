// Fuzzy John DAW Pulses — fenetre principale (squelette Qt).
// Disposition inspiree de la Maschine : deux "ecrans" en haut, groupes a gauche avec le
// transport en dessous, pads a droite, clavier en bas. Licence : GPLv3.
#pragma once
#include "drum_file.h"
#include "midi_import.h"
#include "plugins.h"
#include "generate_dialog.h"
#include "keyboard_view.h"
#include "crash_report.h"
#include "live_notes.h"
#include "project.h"
#include "sequencer.h"
#include "session.h"
#include "setlist.h"
#include "setlist_view.h"
#include "sound_links.h"
#include "system_stats.h"

#include <QDialog>
#include <QPointer>
#include <QLabel>
#include <QHash>
#include <functional>
#include <QJsonObject>
#include <QMainWindow>
#include <QSet>
#include <QElapsedTimer>
#include <functional>
#include <QTemporaryDir>
#include <QTimer>

#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <random>

class EngineLink;
class ArpView;
class QSpinBox;
class MaschineLink;
namespace fuzzy::control { class Canvas; class Mk3Lights; }          // V6f1 : ecran de la Maschine
class MixerView;
class PatternView;
class QStackedWidget;
class QDockWidget;
class QToolBar;
class QMenu;
class QCheckBox;
class PadGrid;
class PianoKeys;
class Transport;
class QComboBox;
class QToolButton;
class QFrame;
class QLabel;
class QPushButton;
class QMimeData;
class QDialog;
class QSlider;
class QSpinBox;

struct Options
{
    bool maschine = true;        // --no-maschine : ne pas ouvrir la Maschine
    bool engine = true;          // --no-engine : ne pas demarrer le moteur audio
    QString project;             // HUB2 : le projet demande au lancement, au lieu du dernier
};

namespace fzinst { struct Instrument; }

namespace audio { class MainVolumeBar; }
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow (const Options& options, QWidget* parent = nullptr);
    ~MainWindow() override;

signals:
    void pcPadsChanged (bool on);                    // RC4b2 : PC KEYS : Notes / Pads

protected:
    bool eventFilter (QObject* watched, QEvent* event) override;
    void closeEvent (QCloseEvent* event) override;

private:
    QWidget* buildTopBar();
    // R1 (12/12) : les parties du constructeur, appelees dans cet ordre
    void buildLayout();                              // main_window.cpp
    void buildMenus();                               // main_window.cpp
    void openStartProject();                         // mw_project.cpp
    void connectPadsAndKeys();                       // mw_keyboard.cpp
    void connectTransport();                         // main_window.cpp
    void connectEngine();                            // main_window.cpp
    void setupMaschine();                            // mw_maschine.cpp
    QWidget* buildGroupBlock();
    QWidget* buildTransportBar();
    QWidget* buildMixer();
    QWidget* buildSoundMixer();                      // onglet Sounds : les 16 sons du groupe choisi
    MixerView* soundMixer = nullptr;
    std::function<void()> soundMixRefresh;
    QDockWidget* soundMixDock = nullptr;
    QWidget* buildLeftPanel();                   // onglets MIXER / PATTERN
    void showLeftTab (int index);
    void openSettings (int page = 0);
    QWidget* prefGeneral();                          // Settings : pages construites ici
    QWidget* prefLayout();
    QWidget* prefColors();
    QWidget* prefKeys();
    QPushButton* sceneAltBtn = nullptr;
    QWidget* prefMidi();
    QWidget* prefMidiLearn();
    QWidget* prefHardware();

    // --- MIDI (Settings > MIDI) : notes et controles recus par le moteur, MIDI Learn
    struct MidiBinding { QString action; bool cc = false; int channel = 1; int number = 0; };
    QList<MidiBinding> midiMap;                      // MIDI Learn : controle -> commande de l'app
    QString midiLearning;                            // commande qui attend un controle
    std::function<void()> midiLearnDone;             // la page MIDI se met a jour
    QHash<int, int> midiCcLast;                      // derniere valeur de chaque CC (boutons : front montant)
    bool midiDrumKeys = false;                       // Drums 3 : notes de batterie recues -> le pad qui a ce role
    QHash<int, int> midiDrumDown;                    // note tenue -> pad
    int midiPadOf (int note, bool down);             // 0 : aucun
    bool midiPadsMode = true;                        // notes recues : pads (sinon clavier, son choisi)
    int midiPadBase = 36, midiChannel = 0;           // C1 = pad 1 ; canal ecoute (0 = tous)
    bool midiSetupSent = false, sentPlaying = false;
    double sentBpm = 0;
    static QList<QPair<QString, QString>> midiActions();   // id, nom affiche
    static QString midiMessageName (const MidiBinding& b);
    void loadMidi();
    void saveMidiMap();
    void sendMidiSetup();
    void onMidiNote (int channel, int note, int velocity, const QString& from = {});   // from : appareil (RC3)
    void reopenMidi();                               // RC3 : un appareil choisi vient d'arriver : l'ouvrir
    qint64 midiReopened = 0;
    void onMidiCc (int channel, int number, int value);
    void midiLearned (bool cc, int channel, int number);
    void runMidiAction (const QString& id, int value);
    void playFromPatternRow (int localRow);
    int patternCursor = 0;                           // Piano Roll : depart de Play (ligne du pattern)
    void backToPatternCursor();                      // Stop (patterns) : retour au curseur
    void loopDialogPad (int pad, bool down);
    // Instruments SFZ / Decent Sampler : un son melodique, ou un kit sur les 16 pads (choisi a l'import)
    void importInstrument (const QString& path, int pad);
    void importInstrumentDialog();
    qint64 lastInstrumentWarning = 0;
    mutable QHash<QString, QString> instrumentNames;  // SoundFont : nom du preset (lu une fois)
    QString choosePreset (const QString& path);       // SoundFont : quel instrument du fichier
    // RC6a : la fin de importInstrument, sans fenetre (BROWSER de la Maschine) : un son melodique ou un kit (une note par pad)
    void placeInstrument (const QString& path, const fzinst::Instrument& inst, const QString& name, int pad, bool kit, int firstNote);
    // Plugins VST3 / AU (V5a) : un instrument plugin par son
    void loadPluginDialog (int pad);
    QWidget* prefPlugins();
    // P1a (22/12) : essai des plugins dans un processus a part ; arrete par Play
    class PluginTester* pluginTester = nullptr;
    void testPlugin (const QString& key);            // un plugin de la liste, sans reglages
    QSet<int> crashedPlugins;                        // P3b : sons dont le processus a plante (muets, a relancer)
    QSet<int> crashedFx;                             // P3c : pareil pour les effets (voie x 4 + effet) : le son passe sans eux
    void restartFx (int chain, int slot);            // clic droit dans le Mixer > Restart Effect
    void onPluginCrashed (int kind, int a, int b, const QString& name, bool frozen = false);
    // P3d (24/12) : relance automatique. Cle : son 0-255, puis kGroups x 16 + voie x 4 + effet
    struct Revival
    {
        QString path;                                // le fichier relance (autre plugin mis a sa place : ne compte plus)
        bool waiting = false, automatic = false;     // en train de se rouvrir ; de lui-meme
        qint64 backAt = 0;                           // revenu a (ms) : un plantage dans la minute qui suit le laisse coupe
        qint64 copyAt = 0;                           // P3e : heure de la copie reprise ; 0 : dernier enregistrement
    };
    // P3e (24/12) : copie automatique des reglages (choix 1a : seulement les plugins touches ; 2a : jamais pendant la lecture,
    // sauf fenetre fermee). Par FICHIER de reglages : un son ou un effet deplace garde la sienne. Le projet n'est pas touche.
    struct SettingsCopy { QString file; qint64 at = 0; };
    QHash<QString, SettingsCopy> settingsCopies;     // fichier du plugin -> sa copie, plus recente
    QHash<QString, QPair<QString, qint64>> pendingCopies;   // copie demandee -> fichier du plugin, heure
    QSet<QString> touchedPlugins, pluginWindows;     // regles depuis la derniere copie ; fenetre ouverte
    QSet<int> savedPluginKeys;                       // enregistres dans le projet (savePluginStates)
    QTimer copyTimer;
    std::unique_ptr<QTemporaryDir> copyDir;        // les copies (efface en quittant)
    int copyCount = 0;
    void connectCopies();
    bool ownProcess (const QString& path) const;     // ce plugin est dans son propre processus
    QList<int> pluginKeys (const QString& path = {}) const;   // ou il sert ; "" : tous les plugins du projet
    void touchPlugin (const QString& path);          // un reglage a change
    void copySettings (const QString& path);
    void copyTouched();
    QString openFileOf (const QString& path) const;  // ce que le moteur doit ouvrir : la copie, ou le fichier
    void forgetCopy (const QString& path);
    void forgetAllCopies();                          // autre projet
    void copiesAfterSave (const QHash<int, QString>& before);
    static constexpr int kRevivalMs = 60000;
    QHash<int, Revival> revivals;
    QSet<int> crashTests;                            // bouton Crash Test : ce plantage-la ne compte pas dans le Manager
    QString pluginPathAt (int key) const;
    bool restarting (int key) const;
    bool pluginCameBack (int key, const QString& name, const QString& error);   // vrai : c'etait une relance automatique ratee
    void crashPlugin (int key);                      // View > Project Plugins > Crash Test
    bool canCrashPlugin (int key) const;             // il est dans son propre processus, et il tourne
    void restartPlugin (int slot);                   // clic droit > Restart Plugin
    // P3a (mw_process_test.cpp) : mesure « un processus par plugin »
    class QProcess* processTest = nullptr;
    QString processReport, processStatus;
    std::function<void()> processChanged = [] {};
    QStringList projectPluginFiles() const;          // un fichier par plugin ouvert
    void showProcessTest();
    void startProcessTest();
    void stopProcessTest (const QString& why);
    void testProjectPlugins();                       // chacun de ceux du projet, avec ses reglages (le plus gros fichier)
    bool canTestPlugins();                           // faux (et un message) : lecture en cours
    // C4 (23/12) : View > Project Plugins : les plugins du projet et ou ils servent (mw_project_plugins.cpp)
public:
    struct PluginPlace { int slot; QString where, what, status; bool bad; };   // slot : comme enginePlace ; what : nom du pad
    struct PluginUse { plugins::Info info; bool absent; QList<PluginPlace> places; };
private:
    QList<PluginUse> projectPlugins() const;
    QString pluginUseStatus (const PluginUse& use) const;
    QString projectPluginsText() const;              // Copy List
    void goToPluginPlace (int slot);
    void showProjectPlugins();
    // done (erreur) : "" = la recherche est allee au bout
    void scanPlugins (std::function<void (const QString&)> progress, std::function<void (const QString&)> done);
    // RC4b2 : plugins dont les reglages n'ont pas pu etre enregistres : une fenetre avec leur nom, place et raison
    struct UnsavedPlugin { QString name, where, why; };
    QList<UnsavedPlugin> unsavedPlugins;
    QHash<int, QString> pluginErrors, fxErrors;      // son, ou voie x 4 + effet -> raison donnee par le moteur
    // RC4b3 (mw_plugins.cpp) : un plugin ne s'ouvre pas : le meme ailleurs sur cet ordinateur, sinon la raison.
    // Renvoie le fichier a utiliser (le meme : rien de plus a faire)
    QString afterPluginError (const QString& file, const QString& error, const QString& place, const QString& title);
    QHash<QString, QString> triedPlugins;            // fichier essaye a la place -> fichier du projet
    QHash<QString, QString> otherFormat;             // pareil, si le format change : l'ancien fichier est garde
    void retryClosedPlugins();                       // projet (re)ouvert : essayer de nouveau ceux qui ont echoue
    struct PluginFile { QString from; QByteArray data; QString keep, keepFormat; QByteArray keepData; bool sync = true; };
    PluginFile readPluginFile (const QString& file, const QString& target) const;
    QString writePluginFile (const PluginFile& file, const QString& target);   // chemin a garder dans le projet
    void keepOldFormat (const PluginFile& file, const QString& target);
    void addUnsaved (const QString& file, const QString& where, const QString& error, bool answered);
    void showUnsavedPlugins();
    QString fxPlace (int chain, int slot) const;     // « Group A, pad 05, effect 1 »
    bool savePluginStates (const QString& projectFolder);   // etats des plugins -> NOM.fuzzy/plugins
    int pendingPluginWindow = -1;
    // Moteur qui plante (souvent un plugin) : relance automatique ; 2e plantage rapproche : sans plugins
    QList<qint64> engineCrashes;
    bool pluginsSuspended = false;
    void restartAfterCrash();
    // RC5e3 : plugin qui plante le moteur pendant son chargement (fichier du moteur, plugins::loadSuspect).
    // 2 fois le meme fichier de son depuis l'ouverture du projet : lui seul est mis de cote (muet, reglages gardes).
    QHash<QString, int> loadCrashCount;              // fichier .fzplugin -> plantages
    QSet<QString> setAsidePlugins;                   // fichiers .fzplugin mis de cote
    bool pluginOff (const QString& path) const;      // suspendu (tous) ou mis de cote (lui)
    QString enginePlace (int slot) const;            // emplacement du moteur -> « A 05 » ou « Master, effect 2 »
    // 3b (22/12) : apres un plantage dont le coupable est inconnu, le rapport de macOS (.ips) nomme le plugin.
    // Cherche jusqu'a 30 s (une fois par seconde). 2 plantages du meme plugin dans la seance : lui seul mis de cote.
    QTimer* crashWatch = nullptr;
    QDateTime crashWatchFrom;                        // rapports ecrits depuis le plantage
    int crashWatchTries = 0;
    QStringList seenCrashReports;
    QHash<QString, int> playCrashCount;              // nom du plugin -> plantages en jeu (depuis l'ouverture du projet)
    void watchCrashReport();
    bool checkCrashReport();                         // vrai : rapport trouve et traite
    void crashReportMissing();                       // pas de rapport (ou pas de plugin) : regle d'avant (tous coupes)
    void handleCrashReport (const crashreport::Result& r);
    QList<int> pluginSlots (const QString& pluginName) const;   // emplacements du moteur qui l'utilisent
    QString enginePath (int slot) const;             // son ou effet du projet a cet emplacement
    // Plugins dont la fenetre a fait planter le moteur : marques, l'appli previent avant de la rouvrir
    void openPluginWindow (int group, int pad, bool askIfRisky = true);
    // SC1 : les noms des groupes et des pads, pour la liste Side-chain de Fuzzy Compressor (fenetre et page PARAMS)
    QStringList placeNames (int group) const;        // le groupe, puis ses 16 pads ; vide : rien a entendre
    void syncPlaceNames();                           // chaque seconde, et avant d'ouvrir une fenetre : seulement ce qui a change
    std::array<QStringList, session::kGroups> placesSent;
    int nextTrigger (int key, int step) const;       // Maschine : le choix suivant qui a un son
    void sendWindowRules() const;                    // W1 : fenetres gardees pretes (option, exceptions) -> moteur
    QString lastWindowPlugin, lastWindowKey;         // fenetre demandee juste avant un plantage ?
    // Effets en insert (V5b, mixer_fx.cpp) : 4 par groupe et 4 sur le master, dans le Mixer
    void connectFx();                                // signaux du Mixer et du moteur
    void syncFx (bool all = false);                  // envoie au moteur les effets qui ont change
    void applySceneFx (int scene);                   // V6t : boutons FX des voies reglees par la scene
    void editSceneFx (int scene);                    // V6t1 : fenetre « Edit FX... » (effet par effet)
    int sceneFxSeen = 0;                             // V6t : departs de scene deja traites (sceneStartCount)
    void chooseFx (int chain, int slot);             // liste des effets coches (Settings > Plugins)
    void fxMenu (int chain, int slot, const QPoint& where);
    void setFx (int chain, int slot, const QString& file);
    void openFxWindow (int chain, int slot, bool askIfRisky = true);
    bool saveFxStates (const QString& projectFolder);   // etats des effets -> NOM.fuzzy/plugins
    QString fxChainName (int chain) const;           // "A" ... "H2", "MASTER"
    std::array<std::array<QString, session::State::kFxSlots>, session::State::kFxChains> sentFx {};
    std::array<std::array<bool, session::State::kFxSlots>, session::State::kFxChains> sentFxBypass {};
    std::array<std::array<bool, session::State::kFxSlots>, session::State::kFxChains> sentFxSyncOff {};   // P2
    int pendingFxWindow = -1;                        // effet dont la fenetre s'ouvre une fois charge
    // V5d : bouton FX de la voie, ordre des effets, copier / coller
    // Onglet Multi (V6a, multi_tab.cpp) : pistes audio sur une ligne de temps
    static constexpr int kClipSlots = 64;            // autant que le moteur en garde
    static constexpr int kClipSpots = 32;            // blocs par piste que le moteur peut jouer
    void syncMultiTimeline();                        // V6b : la timeline donnee au moteur
    std::array<int, session::State::kMultiFxTracks> sentSpots {};   // places deja remplies, par piste
    // Etape O2 : ce que le moteur a deja recu (pistes et places), pour n'envoyer que ce qui change
    struct SentClipTrack
    {
        bool known = false, mute = false, solo = false;
        double volume = 0;
        int pan = 0;
        bool operator== (const SentClipTrack&) const = default;
    };
    struct SentClipSpot
    {
        int slot = -1;
        double start = 0, fileIn = 0, keep = 0, fadeIn = 0, fadeOut = 0, rate = 1;   // T2 : rate
        bool operator== (const SentClipSpot&) const = default;
    };
    std::array<SentClipTrack, session::State::kMultiFxTracks> sentClipTracks {};
    std::array<std::array<SentClipSpot, kClipSpots>, session::State::kMultiFxTracks> sentClipSpots {};
    QWidget* buildMulti();
    void connectMulti();
    void retimeMulti();                              // T2 : le tempo a change : chaque bloc reste a sa mesure
    void setClipTempo (int track, int index, double bpm);   // T2 : tempo du bloc (clic droit)
    bool tempoFromClock = false;                     // T2 : le changement vient de l'horloge MIDI recue
    // S2a (26/12) : l'audio dans Songs (mw_song_audio.cpp)
    // F2 : Cmd+Z du volume et du pan : begin au debut du geste, end quand la souris est relachee (rien n'a change : pas d'etape ;
    // deux gestes en moins d'une seconde sur le meme reglage, comme un double-clic ou la molette : une seule)
    void mixBegin (int track);
    void mixEnd (const QString& what);
    QString mixLast;
    qint64 mixLastMs = 0;
    void multiChanged();                             // pistes ou blocs changes : les deux vues
    void fillWaves();                                // S2b : l'onde detaillee des blocs qui ne l'ont pas
    class WaveLoader* waves = nullptr;
    void setAudioSnap (int mode);                    // audio::Snap, le meme pour Multi Audio et Songs
    class QComboBox* multiSnap = nullptr;
    void connectSongAudio();
    void songAudioDelete();
    void songAudioDuplicate();
    void songAudioPaste();
    bool songClipAudio = false;                      // la derniere copie faite dans Songs : un bloc audio
    void placeCopy (int track, const session::Clip& like, double start);   // un bloc comme celui-ci (rognage, fondus, tempo)
    void addMultiTrack (bool remember = true);        // V6m : remember = Cmd+Z possible
    void rememberMulti (const QString& label);       // V6m : photo du Multi avant un changement

    // MA2 (mw_song_end.cpp) : le repere END (la song finit avec l'audio) et la boucle de l'audio, sans arrondi a la mesure
    double lastSound (bool* sure = nullptr) const;   // fin du dernier son des 16 pistes (s), coupees ou non
    double scenesSeconds() const;
    double songEndSeconds() const;                   // END (s) ; -1 : pas pose
    void syncSongEnd();                              // END et la boucle suivent les sons, au sequenceur et au transport
    void moveSongEnd (const seq::SongEnd& end);      // une etape de Cmd+Z
    void addRulerItems (QMenu& menu);
    void addBlockLoop (QMenu& menu, int track, int index);
    void loopAudio (int track, int index);           // index -1 : tout l'audio ; track -1 : plus de boucle
    bool audioLoop (double& from, double& to) const;

    // MA1 (mw_tracks.cpp) : plusieurs pistes audio choisies, dans Multi Audio et dans Songs
    void pickTrack (int track, bool add, bool range);   // track -1 : plus aucune
    QList<int> pickedWith (int track) const;
    void addTrackChoices (QMenu& menu, int track);
    void fadeTracksDialog (int track, bool out);
    void fadeTracks (const QList<int>& tracks, double seconds, bool out);
    void copyTrackFx (int track);
    double openPlace (int track, double seconds) const;
    void openAudioFiles (int track, double seconds);
    int trackAnchor = -1;                            // d'ou part un Shift + clic

    void addClip (int track, const QString& file, double start);
    void removeMultiTrack (int track);
    void copyClip (int track, int index, bool cut);
    void pasteClip (int track);
    session::Clip multiClipboard;                    // copier / coller d'un bloc (un « clipboard » existe deja)
    void syncClips (bool all = false);                // blocs du Multi : seulement ceux que le moteur n'a pas (all : tous)
    void sendClip (int slot, const QString& file);    // charger / liberer un bloc, sans recharger ce qu'il a deja
    std::array<QString, kClipSlots> sentClips;        // fichier deja donne au moteur, par emplacement
    int freeClipSlot() const;
    class MultiView* multiView = nullptr;
    QDockWidget* multiDock = nullptr;

    // E3 (24/12) : sorties separees (mw_outputs.cpp). kind : 0 son (0-255), 1 groupe, 2 piste du Multi, 3 metronome
    void connectOutputs();
    void syncOutputs (bool all = false);             // au moteur : seulement ce qui change
    void outputMenu (int kind, int index, const QPoint& at);
    void addOutputs (QMenu* menu, int kind, int index);
    void setOutput (int kind, int index, int pair);
    int outputOf (int kind, int index) const;
    bool outputExists (int pair) const;              // la carte son a ces deux sorties
    QString outputName (int pair) const;             // « Main (1-2) », « 3-4 », « 3-4 Headphones »
    QHash<int, int> sentOutputs;                     // kind x 1000 + numero -> envoye
    static int metronomeOut();                       // reglage de l'ordinateur (choix 3a)
    void updateMixers();                             // les deux vues du Mixer (groupes et sons)
    void toggleFxChain (int chain);
    void toggleFxBypass (int chain, int slot);       // BYP1 : Mixer, et bouton Bypass de la fenetre d'un effet Fuzzy
    void moveFx (int chain, int from, int to, bool rememberIt = true);   // V6x : rememberIt = Ctrl+Z
    void removeFx (int chain, int slot);              // V6x : Remove (annulable)
    void copyFx (int chain, int slot);                // snapshot des reglages du moment
    void pasteFx (int chain, int slot);
    std::array<bool, session::State::kFxChains> sentFxChainOff {};
    QString fxClipFile, fxClipName;                   // presse-papier des effets
    QString fxClipParams;                            // V6z1 : ses liens PARAMS
    bool fxClipBypass = false;
    qint64 lastWindowMs = 0;                    // son dont la fenetre s'ouvre une fois charge          // editeur de sample ouvert : son curseur suit le pad           // Piano Roll / Tracker : clic = la lecture va la

    // Projets .fuzzy (menu File)
    void newProject();
    void openProject();
    bool openProjectFile (const QString& path, bool quiet = false);
    // HUB2 : un projet demande de l'exterieur (le Hub, « Ouvrir avec » du Finder) ; rend la raison s'il est refuse
    QString askedToOpen (const QString& file);
    void openAsked (const QString& file);            // les questions (ca joue, pas enregistre), puis l'ouverture
    void comeToFront();
    class AppLink* appLink = nullptr;
    bool saveProject();
    bool saveProjectAs (bool withSamples = false);   // choix de l'emplacement ; avec ses samples copies
    bool maybeSave();                                // projet modifie : enregistrer ?
    void projectChanged();                           // l'app reprend le projet (patterns, volumes, tempo)
    void updateTitle();

    // Panneaux deplacables (Pads, Groups, Keyboard, Status) et vues enregistrees
    QDockWidget* makeDock (const QString& title, const QString& name, QWidget* content);
    void buildViewMenu (QMenu* menu);
    void applyView (const QString& name);
    void moveTab (QDockWidget* after, QDockWidget* dock);   // RC4b2b : change un onglet de barre (ou de place)
    void saveViewAs();
    QByteArray defaultLayout, factoryLayout;                        // disposition par defaut (vue Default)
    QString projectsDir() const;
    QString saveAsStart() const;                     // RC2 : dossier et nom proposes par Save As
    QString openStartDir() const;                    // RC1 : ou s'ouvre File > Open
    QWidget* buildKeyboardPanel();
    void applyTheme();

    // Jouer (utilisable depuis la tache des pads de la Maschine)
    void playPad (int pad, int velocity, bool down);
    void playNote (int note, int velocity, bool down);

    void selectGroup (int group);
    void selectSound (int sound);
    void setOctave (int octave);
    void refreshAll();                       // ecran de l'ordinateur + Maschine
    void refreshGroups();
    void refreshEngine();
    void refreshMaschine();
    void refreshStats();
    void onMaschineButton (const QString& name, bool down);
    bool handleKey (QKeyEvent* e, bool down);
    void spaceKey();                                 // Espace : lecture / pause
    bool playPcKey (QKeyEvent* e);                   // les touches qui jouent (PC KEYS) : notes, octave, velocite
    void relayedKey (int character, bool down);      // FX1a : une touche tapee dans la fenetre d'un plugin
    void updateKeyLabels();

    Options opts;
    session::State state;
    seq::Sequencer sequencer;
    EngineLink* engine = nullptr;
    Transport* transport = nullptr;
    MaschineLink* maschine = nullptr;
    SystemStats stats;
    QTimer statsTimer;
    // A2 : tete de lecture continue (Piano Roll, Drums) : ~60 images/s pendant la lecture seulement ; la position
    // entre deux lignes vient du temps ecoule depuis la derniere ligne et du tempo. Pages tournees un peu en avance.
    QTimer playFrame;
    QElapsedTimer rowClock;
    int rowLocal = -1;                               // derniere ligne recue (dans le pattern du groupe)
    double playPos() const;                          // ligne + fraction ; -1 : pas de lecture
    void playFrameTick();
    void playFrameAt (double pos);                   // A2 : barre fine et pages en avance pour cette position
    // A2b : Mute / Solo des groupes et des sons au changement de projet : Settings > General (QSettings project/muteSolo) :
    // "reset" (defaut) remis a zero, "keep" gardes (avant l'A2b), "save" enregistres avec le projet (cle « mute_solo »)
    struct MuteSolo
    {
        std::array<bool, session::kGroups> groupMute {}, groupSolo {};
        std::array<bool, session::kGroups * 16> soundMute {}, soundSolo {};
        bool audioMute = false, audioSolo = false;   // AV1
    };
    static QString muteSoloRule();
    // A3 : vues detachees (barre de titre de l'appli, dock_title_bar.h)
    void scheduleDockTitle (QDockWidget* dock);
    void updateDockTitle (QDockWidget* dock);
    void toggleDockMaximized (QDockWidget* dock);
    void dockTitleMenu (QDockWidget* dock, const QPoint& at);
    QHash<QDockWidget*, QRect> dockPrevGeom;         // taille et place d'avant l'agrandissement
    QSet<QDockWidget*> dockMaxed;
    // A2b : Settings > General > « Computer keys octave » : Linked (defaut, comme avant) / Separate (gardee par groupe)
    bool pcOctaveSeparate = false;
    int keysOctave() const { return pcOctaveSeparate ? state.pcOctave.load() : state.octave.load(); }
    void setPcOctave (int octave);
    void setPcOctaveSeparate (bool on);
    MuteSolo muteSoloNow() const;
    void restoreMuteSolo (const MuteSolo& m);
    // A2 : Settings > Layout > Playhead line : 60 (Smooth), 30 (Normal, defaut), 15 (Light) images/s (QSettings view/playheadFps)
    static int playheadFps();
    void setPlayheadFps (int fps);
    static constexpr double kPageLeadSeconds = 0.03; // page tournee 30 ms avant la mesure / la page suivante
    // A2 : FUZZY_CPU_LOG=1 : CPU de l'appli seule, ecrit toutes les 5 s dans le Terminal
    bool cpuLogOn = false;
    double cpuLogLast = -1, cpuLogSince = 0;
    Project project;
    QTimer projectTimer;                             // surveille les modifications (titre « * »)
    QLabel* projectLabel = nullptr;
    QDockWidget* padsDock = nullptr;
    QDockWidget* groupsDock = nullptr;
    QDockWidget* keysDock = nullptr;
    QDockWidget* transportDock = nullptr;
    class QSpinBox* swingBox = nullptr;              // Transport : SWING 0-100 %           // Transport : fenetre a part, sous les groupes
    bool projectModified = false;

    PadGrid* pads = nullptr;
    PianoKeys* piano = nullptr;
    std::array<QPushButton*, 8> groupButtons {};     // 8 boutons, comme la Maschine (A-H ou A2-H2)
    QPushButton* bankButton = nullptr;
    QPushButton* mixBankButton = nullptr;            // la meme bascule, dans le Mixer               // passe a A2-H2 (Shift + groupe sur la Maschine)
    QPushButton* playButton = nullptr;               // lecture / pause
    QPushButton* recButton = nullptr;
    MixerView* mixer = nullptr;
    PatternView* patternView = nullptr;
    // TP1 : Tracker et Pattern, une seule place (0 = Tracker, 1 = Pattern)
    class QStackedWidget* trackerPages = nullptr;
    QList<QPushButton*> trackerSwitch;               // les deux boutons, dans chacune des deux vues
    QWidget* makeTrackerSwitch();
    void setTrackerPage (int page);
    void refreshTrackNames();                        // noms des sons, ou roles (Drums Roles)
    QDockWidget* mixerDock = nullptr;
    QDockWidget* rollDock = nullptr;
    QDockWidget* keysTabDock = nullptr;              // onglet Keyboard (grand clavier, gammes, accords)
    KeyboardView* keyboardView = nullptr;
    QLabel* keyInfo = nullptr;                       // (plus utilise : remplace par les cases ci-dessous)
    QComboBox* rootCombo = nullptr;                  // onglet Keyboard : tonalite (Shift + pad 13 / 14)
    QSpinBox* octaveSpin = nullptr;                  // onglet Keyboard : octave et velocite, comme le BPM
    QSpinBox* velocitySpin = nullptr;
    void showAbout();
    void fixSeparators();                            // macOS : separateurs restes par-dessus un panneau
    void showDisplayDiagnostics();                   // F12 : nommer un trait parasite
    void releaseAllKeys();                           // l'app perd la main : plus aucune note tenue
    void transposePattern (int semitones);           // selection (ou case du curseur) : demi-tons / octaves
    void transposeRoll (int semitones);              // piano roll : selection, sinon la derniere note
    // Copier / deplacer un son (sample, synthe, mode, boucle, reglages) ou un groupe entier
    // V6d : une chaine d'effets qui voyage avec un son ou un groupe (« Copy ... with FX »)
    struct FxChainCopy
    {
        bool valid = false;
        std::array<QString, session::State::kFxSlots> path {};
        std::array<bool, session::State::kFxSlots> bypass {};
        bool off = false;                            // toute la chaine court-circuitee (bouton FX)
        std::array<QString, session::State::kFxSlots> params {};   // V6z1 : liens PARAMS de chaque effet (apres off : { true, {}, {}, false } reste valable)
        bool empty() const
        {
            for (const QString& f : path)
                if (! f.isEmpty())
                    return false;
            return true;
        }
    };
    FxChainCopy takeChain (int chain) const;
    void putChain (int chain, const FxChainCopy& c, bool ownFiles);   // ownFiles : copie des fichiers
    void refreshFxFiles (const std::vector<int>& chains);   // etat des effets ecrit dans leurs fichiers

    struct SoundCopy
    {
        bool valid = false;
        FxChainCopy fx;                              // V6d : les effets du son, si on les emporte
        QString sample;
        int mode = 0, release = 150, synth = -1, volume = 100, pan = 64, pitch = 64, cutoff = 90;
        int out = -1;                                // E3 : sa sortie (suit le son)
        session::BusSends sends {};                  // BUS2 : ses envois vers les bus (suivent le son)
        float loopStart = 0.0f, loopEnd = 1.0f;
        bool reverse = false;
        int poly = session::State::kPoly;
        std::array<std::uint64_t, 4> links {}, cuts {};   // sons lies et coupures (suivent le son)
        QString label;                               // V6r : nom donne au son (suit le son)
        QColor color;                                // V6y13 : couleur donnee au son (suit le son)
        session::SoundArp arp;                       // V6s : arpege du son (suit le son)
        QString params;                              // V6z1 : liens PARAMS (suivent le son)
        int moves = 0, keepBelow = 0;                // T1 : Transpose Notes (suivent le son)
        session::SoundEdit edit;                     // ED1 : son d'origine et reglages (suivent le son)
    };
    void remapSoundRefs (int from, int to, bool swap);   // deplacer / echanger : les liens des autres suivent
    SoundCopy takeSound (int group, int pad) const;
    // V6c : avant de deplacer ou copier un son plugin, son etat en cours est ecrit dans son
    // fichier (sinon le pad d'arrivee recharge les reglages du dernier enregistrement)
    void refreshPluginFiles (const std::vector<std::pair<int, int>>& pads);
    SoundCopy withOwnPlugin (SoundCopy s) const;     // copie : le son recoit son propre fichier
    void putSound (int group, int pad, const SoundCopy& s);
    void emptySound (int group, int pad);            // pad vide (aucun instrument)
    bool soundIsEmpty (int group, int pad) const;
    enum class Transfer { Copy, Move, Swap };
    void transferSound (int fromGroup, int fromPad, int toGroup, int toPad, Transfer how);
    void transferGroup (int from, int to, Transfer how);
    void soundDropMenu (int fromGroup, int fromPad, int toPad, const QPoint& at);   // pad lache sur un pad
    void pickPadDialog (int fromGroup, int fromPad, int toGroup, bool cut = false);   // pad lache sur un groupe
    bool confirmGroup (int from, int to, Transfer how);
    void groupDropped (int buttonIndex, const QMimeData* mime);
    std::vector<std::pair<int, SoundCopy>> soundClips;   // « Copy Sound » : pad d'origine -> son (un ou plusieurs)
    int soundClipGroup = -1;                         // groupe d'origine (« Cut » : sons a vider au collage)
    bool soundClipCut = false;
    bool soundClipFx = false;        // V6d : le presse-papiers des sons emporte leurs effets
    // V6q : « with Notes » : les notes de chaque son (pattern en cours du groupe), ligne par ligne
    bool soundClipNotes = false;
    std::vector<std::vector<seq::Cell>> soundClipCells;   // une liste de cases par son copie
    SoundCopy retuned (SoundCopy s, int fromPad, int toPad) const;   // V6q : meme hauteur sur un autre pad
    static int noteShift (int fromPad, int toPad) { return session::defaultNote (toPad) - session::defaultNote (fromPad); }
    std::vector<int> groupClips;                     // « Copy Group » : un ou plusieurs groupes
    bool groupClipCut = false;
    bool groupClipFx = false;        // V6d : idem pour les groupes (leurs effets et ceux de leurs sons)
    QSet<int> groupChosen;                           // groupes choisis (Shift / Cmd + clic)
    int groupAnchor = -1;
    QList<int> groupTargets (int g) const;           // groupes choisis si g en fait partie, sinon g
    void copySounds (const QList<int>& pads, bool cut, bool withFx = false, bool withNotes = false);
    void pasteSounds (int pad);
    void copyGroups (const QList<int>& groups, bool cut, bool withFx = false);
    void pasteGroups (int group);
    // V6d1 : vider un ou plusieurs groupes (sons, patterns, volume, nom, effets) ; ask = confirmer a l'ecran
    bool deleteGroups (const QList<int>& groups, bool ask);
    // Ou agissent Cmd+C / X / V : la derniere zone cliquee
    enum class Area { Pattern, Pads, Groups, Song, PatternSelect } lastArea = Area::Pattern;   // lot 2b : PatternSelect
    int patternSelTarget = -1;                       // lot 2b : pattern clique dans Pattern select (cible des raccourcis)
    bool patternSelectKeys (QKeyEvent* e);           // lot 2b : Suppr dans Pattern select
    int lastPad = 1;                                 // dernier pad clique (cible de Coller)
    int dupGroup = -1, dupPad = 0;                   // Maschine : DUPLICATE + source + cible
    std::atomic<bool> duplicateHeld { false };
    bool eraseHeld = false;                          // V6d1 : ERASE tenu + groupe (2 fois) = vider le groupe
    int eraseAskGroup = -1;
    qint64 eraseAskUntil = 0;
    QPushButton *groupUnmute = nullptr, *groupUnsolo = nullptr;
    QPoint groupPress { -1, -1 };                    // glisser un bouton de groupe
    int groupPressIndex = -1;
    bool editMode = false;                           // Pattern : Entree / Suppr ajoutent, effacent
    QPushButton* editButton = nullptr;
    // lot 4 : rollEditButton = le cadenas du Piano Roll (Roll, Steps, Track) ; coche = ouvert (Edit)
    QPushButton *rollEditButton = nullptr, *rollSelectButton = nullptr;   // Piano Roll : Edit / Select
    bool rollLocked() const;                          // lot 4 : cadenas du Piano Roll ferme
    bool refuseRollLocked();                          // lot 4 : cadenas ferme : message, vrai
    void setRollLock (bool open);                     // lot 4 : les 3 affichages + reglage
    QPushButton* padModeButton = nullptr;            // sous les pads : Keyboard Mode / Pad Mode
    QCheckBox* reverseBox = nullptr;                 // onglet Sound : sample a l'envers
    std::array<int, session::kGroups * 16> sentReverse {};   // deja envoye au moteur (-1 = jamais)
    std::array<int, session::kGroups * 16> sentAudio {};     // V5f : mode Audio deja envoye
    QString sampleKey (int group, int sound, const QString& path) const;   // V5f : chemin + duree permise
    void syncMutes (bool all = false);               // V5i : sons coupes, pendant la lecture
    std::array<int, session::kGroups * 16> sentMuted {};
    music::KeySettings keySettings;                  // tonique, gamme, et accords des pads (Maschine)
    // C3 (choix 2a) : accords des touches de l'ordinateur, du clavier de l'ecran et du clavier MIDI. Linked : les memes que
    // les pads ; Separate (QSettings keyboard/pcChordsSeparate) : les leurs, par groupe. Tonique et gamme toujours communes.
    music::KeySettings pcChordKeys;
    bool pcChordsSeparate = false;
    bool chordMenuForPads = false;                   // menu ouvert par Shift + CHORDS : celui des pads
    void syncPcKeys();
    void loadPcChords();                             // ceux du groupe choisi
    void setPcChordsSeparate (bool on);
    QHash<int, QList<int>> keyChords;                // touche -> notes jouees (accord compris)
    bool chordMerge = false;                         // enregistrement : ajouter a l'accord de la case
    seq::Sequencer::Written chordFirst;              // C2 : la premiere note de cet accord d'une seule touche
    int viewBefore = -1;                             // Maschine : 2e appui sur une vue = retour
    int currentView() const;                         // 0 Mixer, 1 Pattern, 2 Piano Roll, 3 Keyboard
    void toggleView (int index, const QString& name);
    QWidget* buildKeyboardTab();
    // V6p : arpege, mini sequenceur (motif par groupe, dans le projet)
    QWidget* buildArpTab();
    QDockWidget* arpDock = nullptr;
    ArpView* arpView = nullptr;
    QLabel* arpTitle = nullptr;
    QLabel* arpStateLabel = nullptr;
    QSpinBox* arpCount = nullptr;
    QSpinBox* arpSwing = nullptr;
    QPushButton* arpHoldButton = nullptr;
    // V6p2 / V6s : onglet Repeat : en haut le REPEAT (global), en dessous l'Arp du son choisi
    QComboBox* rptRate = nullptr;                    // vitesse du REPEAT
    QPushButton* rptLock = nullptr;
    QLabel* arpSoundTitle = nullptr;                 // « ARP — SND 05 Lead »
    QPushButton* arpOnButton = nullptr;              // Arp du son choisi : allume / eteint
    QComboBox* arpRate = nullptr;
    QComboBox* rptDir = nullptr;
    QSpinBox* rptOct = nullptr;
    QWidget* arpRow = nullptr;                       // reglages de l'Arp du son, grises quand il est eteint
    int currentSoundIndex() const { return state.index (state.group, state.sound); }
    void setSoundArp (int soundIndex, bool on);      // allumer / eteindre l'Arp d'un son (menu du pad, onglet, Maschine)
    void rememberArp (int soundIndex);               // un pas d'annulation par geste (glisser, tour d'encodeur)
    int arpUndoSound = -1;
    std::array<int, session::kGroups> groupSound {}; // V6y4 : dernier son choisi de chaque groupe (0 = jamais)
    int firstSoundOf (int g) const;                  // V6y4 : 1er pad qui porte un son, sinon 1
    void newProjectKeys();                           // V6y4 : nouveau projet : tonalite actuelle, aucun lien
    QElapsedTimer arpUndoClock;
    QSet<int> arpKeys;                               // touches (clavier, pads en mode clavier) jouees par un Arp
    QHash<int, QList<int>> arpKeyNotes;              // C1 : les notes de chacune (un accord)
    static constexpr int kArpKeyBase = 1000;         // cles des touches pour le Note Repeat (pads : 1-16)
    void arpMenuButton();
    void refreshPadArps();                           // V6s3 : repere « ARP » des pads (sans message au moteur)                            // Shift + NOTE REPEAT : page ARP (sans allumer le REPEAT)
    // V6s2 : Randomize : un nouveau motif au hasard pour l'Arp d'un son (reglages : QSettings arpRandom/*)
    QToolButton* arpRandomButton = nullptr;
    std::mt19937 arpRng { std::random_device {}() };
    void randomizeArp (int soundIndex);
    std::vector<int> arpScaleTransposes() const;     // decalages -12..+12 qui restent dans la gamme (Keyboard)
    void syncArp();                                  // tous les Arps vers le Note Repeat (projet ouvert / nouveau)
    void arpChanged (int soundIndex);                // l'Arp d'un son a change (onglet, Maschine)
    void refreshArpPanel();
    void setArpHold (bool on);
    // V6p : page STEPS du menu Note Repeat sur la Maschine (16 pads = 16 pas)
    bool arpPageOpen() const;                       // V6s1d : page ARP ou STEPS ouverte (menu NOTE REPEAT)
    bool kbShiftHeld = false;                        // V6s1g : touche Shift de l'ordinateur tenue
    QString shiftLabel (int pad) const;              // V6s1g : fonction Shift du pad (vide : aucune, ou Shift relache)
    void refreshShiftLabels();                       // V6s1g : etiquettes sur les pads de l'ecran et la Maschine
    int nrPage = 0;                                  // V6s : menu NOTE REPEAT : 0 REPEAT, 1 ARP (son choisi), 2 STEPS
    int nrStep = 0;                                  // pas choisi (0-15)
    int nrStepHeld = -1;                             // pad tenu (pas), -1 aucun
    bool nrStepTurned = false;                       // un encodeur a tourne pendant qu'il etait tenu
    std::atomic<bool> nrPickHeld { false };          // bouton 1 (STEPS) tenu sur la page STEPS : les pads sont les 16 pas (C1)
    // C1 (22/12) : page STEPS : les pads jouent (KEYBOARD / CHORDS). Ni l'un ni l'autre en l'ouvrant : KEYBOARD le temps
    // de la page (stepsKeys), sans l'enregistrer comme mode du groupe
    bool arpStepsOpen() const;                       // page STEPS ouverte (menu NOTE REPEAT)
    void syncStepsPage();                            // la page vient de s'ouvrir / de se fermer
    bool stepsPageWas = false, stepsKeys = false;
    std::array<int, 8> nrStepAcc {};
    void nrStepsKnob (int index, int delta);
    void nrStepPad (int pad, bool down);
    // 22/12 : page STEPS : 4D et < > choisissent le pas (boucle 16 -> 1), clic de la 4D = pas allume / eteint
    void nrStepMove (int d);
    void nrStepToggle (int step);
    // lot 4 (08/12) : mode STEP de la Maschine (bouton STEP)
    std::atomic<bool> stepMode { false };
    int stepManualPage = -1;                         // < > : page choisie (-1 : suit la lecture / le curseur)
    int stepPlayRow = -1;                            // ligne qui joue dans le pattern du groupe (-1 : arret)
    static int stepOfPad (int pad);                  // pad 13 = pas 1 (en haut a gauche)
    int stepPage() const;
    QList<int> stepNotes() const;                    // note (ou accord) posee par un pad
    void setStepMode (bool on);
    // lot 6 (09/12) : decalage des notes des pads du groupe choisi (bouton « Notes » des Pads, < > Maschine)
    QPushButton* padNotesButton = nullptr;
    void shiftPadNotes (int delta);                  // en demi-tons (12 = une octave)
    void setPadShift (int semitones);
    void refreshPadNotesButton();
    // lot 6b (09/12) : tonalite par groupe et groupes lies (LINK) ; case « Pads » de l'onglet Keyboard
    QPushButton* keyLinkButton = nullptr;
    QSpinBox* padsSpin = nullptr;
    bool loadingKey = false;
    void storeGroupPads();                           // RC4b2c : mode des pads + accords -> le groupe choisi
    void applyGroupPads();                           // le groupe choisi -> mode des pads + accords
    void storeGroupKey();                            // la tonalite affichee -> le groupe (et les groupes lies)
    void loadGroupKey();                             // le groupe choisi -> la tonalite affichee
    void applyProjectKeys();                         // apres lecture / nouveau projet
    void setKeyLinked (int g, bool on);
    void refreshKeyLinkButton();
    void refreshPadsSpin();
    void stepPad (int pad, int velocity);
    void paintStepScreen (fuzzy::control::Canvas& left, const QColor& acc) const;
    bool nrScreenButton (const QString& name);
    void paintArpSteps (fuzzy::control::Canvas& left) const;
    void paintArpPage (fuzzy::control::Canvas& left) const;   // V6s : page ARP du son choisi
    std::array<int, 8> nrArpAcc {};
    // Onglet Sound : reglages du son choisi (source, lecture, volume, pan, pitch, cutoff)
    QDockWidget* soundDock = nullptr;
    QWidget* buildSoundTab();
    void refreshSoundPanel();
    void soundKnob (int index, int delta);           // encodeurs de la Maschine (1-8, comme le pilote)
    // Pads : PAD MODE (16 sons) ou KEYBOARD (le son choisi sur 16 notes, gamme et accords)
    std::atomic<bool> padKeyboard { false };
    std::atomic<bool> padChords { false };           // mode CHORDS : chaque pad joue un accord (menu Chords)
    int padChordKey (int pad) const;                 // touche jouee par un pad en mode CHORDS (-1 = aucun accord)
    QString padChordLabel (int pad) const;           // nom de l'accord du pad
    void paintKeyboardScreen (fuzzy::control::Canvas& left, const QColor& acc) const;   // V6f1 : ecran gauche KEYBOARD / CHORDS
    void chordPadMenu (int pad, const QPoint& at);   // mode Chords, clic droit sur un pad : accords User
    void chordDropMenu (int fromPad, int toPad, const QPoint& at);   // set User : pad lache sur un pad
    std::vector<int> chordClip;                      // Copy / Paste d'un accord User
    bool chordClipFull = false;
    QString padLabel (int pad) const;                // texte d'un pad selon le mode (son, note, accord)
    void setPadChords (bool on);
    void leaveChords();                              // V5e : quitter CHORDS (PAD MODE / KEYBOARD)
    void refreshPadModeButtons();
    QPushButton* chordsModeButton = nullptr;
    QPushButton* padsOnlyButton = nullptr;           // sous les pads : Pad Mode         // sous les pads : Chords Mode / Pad Mode
    QPushButton* chordMenuButton = nullptr;          // onglet Keyboard : menu des accords
    std::function<void()> saveKeySettings;           // enregistre gamme / accords et rafraichit
    std::array<std::atomic<bool>, 17> padHeld {};     // pads tenus (souris ou Maschine)
    bool rollKeyHeld = false;                        // clavier du Piano Roll tenu
    void liveCheck();                                // plus rien de tenu : filet de securite du moteur
    std::array<std::atomic<int>, 17> padKey {};      // note jouee par chaque pad en mode KEYBOARD
    // V6o : Note Repeat / arpegiateur
    std::unique_ptr<class NoteRepeat> noteRepeat;
    std::array<std::atomic<bool>, 17> padRepeat {};  // ce pad est tenu par le Note Repeat
    class QToolButton* repeatButton = nullptr;
    std::array<int, 4> nrKnobAcc {};
    void setNoteRepeat (bool on);                    // marche / arret (ecran, Maschine)
    void noteRepeatButton();                         // Maschine : NOTE REPEAT
    void noteRepeatLock();                           // Maschine : LOCK
    void nrKnob (int index, int delta);              // encodeurs 1-4 du menu
    void refreshRepeatButton();
    void saveRepeatSettings();
    void paintNoteRepeat (fuzzy::control::Canvas& left, fuzzy::control::Canvas& right) const;
    std::function<void (fuzzy::control::Canvas&, fuzzy::control::Canvas&)> mainScreenPainter;
    std::array<std::atomic<bool>, 17> padSelectOnly {};   // V6f1 : SELECT + pad (Keyboard / Chords) : ni note ni fin de note
    int padNote (int pad) const;                     // note d'un pad en mode KEYBOARD
    void setPadKeyboard (bool on);
    struct SoundWidgets
    {
        QLabel* title = nullptr;
        QComboBox* synth = nullptr;
        QLabel* sample = nullptr;
        QPushButton* removeSample = nullptr;
        QComboBox* mode = nullptr;
        QPushButton* editSound = nullptr;
        QSpinBox* release = nullptr;
        std::array<QSlider*, 4> sliders {};          // Volume, Pan, Pitch, Cutoff
        std::array<QLabel*, 4> values {};
    } soundUi;
    void playKey (int key, int velocity, bool down, bool chords = true, bool fromPads = false);   // touche de clavier : note ou accord
    std::atomic<bool> selectHeld { false };          // SELECT tenu (vue Song : SELECT + pad = ajouter la scene)
    std::atomic<bool> maschineShift { false };       // Shift tenu sur la Maschine (lu par la tache des pads)
    void shiftPad (int pad);                         // Shift + pad : fonctions de la serigraphie
    void switchBank();                               // A-H <-> A2-H2
    void patternMenu (int row, int track, const QPoint& at);   // clic droit dans la grille
    // 03/12 : Quantize partout (menu Edit, clic droit, Shift + pad 5 / 6). amount 1 = sur la ligne,
    // 0.5 = a mi-chemin. Cible : la selection de la vue, sinon toute la piste. Renvoie les notes deplacees.
    int quantizeNotes (double amount, bool roll, int track = -1);
    void quantize (double amount);                   // la vue ou l'on travaille (Piano Roll ou Pattern / Tracker / Step)
    bool lastNoteViewRoll = false;                   // derniere vue de notes cliquee : le Piano Roll ?
    // V6g : volume des pistes du Multi sur les encodeurs (Multi a l'ecran) et decompte avant REC
    bool multiShown() const;
    void multiKnob (int index, int delta);           // encodeur 0-7 (+8 avec Shift)
    int multiKnobTrack = -1;                         // derniere piste tournee (surlignee sur l'ecran droit)
    class QCheckBox* countInBox = nullptr;           // « Count-in » a cote de REC
    // V6i : solo commun (case dans l'onglet Multi, gardee dans le projet) et temoin SOLO du transport
    class QCheckBox* soloAllBox = nullptr;
    QPushButton* soloLamp = nullptr;
    QString soloSignature;                           // ce qui etait en solo au dernier rafraichissement
    QString soloSignatureNow() const;
    void refreshSoloLamp();
    void clearAllSolos();
    QTimer countInTimer;
    int countInBeat = -1;                            // -1 : pas de decompte ; sinon : temps deja battus
    int countInTotal = 4;                            // Song 2 : une mesure de la signature (deux si elle n'a que 2 temps)
    void startCountIn();                             // 4 temps de metronome, puis REC + lecture
    bool cancelCountIn();                            // PLAY / STOP pendant le decompte : renvoie true s'il tournait
    void noteOptions (int row, int track);           // vue avancee d'une note
    void fillFrame (int every);                      // la zone tracee : la note du son choisi
    void moveCells (const QList<QPoint>& cells, int dr, int dt, bool copy);
    qint64 lastShiftPadMs = 0;
    int lastShiftPad = 0;
    class PianoRollView* pianoRoll = nullptr;
    QLabel* rollTitle = nullptr;
    QWidget* buildPianoRoll();
    QWidget* buildTracker();                         // vue TRACKER (onglet a cote de Pattern)
    bool trackerKey (QKeyEvent* e);                  // touches de la vue Tracker
    void trackerWrite (int row, int track, int note);
    bool trackerShown() const;
    void placeTracker();                             // ajoute le Tracker aux dispositions d'avant
    // A1b : mise en place des panneaux au depart, seulement une fois la fenetre affichee (plantage du Mac M2)
    std::function<void()> initialLayout;
    int initialLayoutTries = 0;
    bool initialLayoutDone = false;
    void runInitialLayout();
    class TrackerView* tracker = nullptr;
    class PatternBar* patternBar = nullptr;          // barre PATTERNS / SCENES
    class SceneView* sceneView = nullptr;            // onglet Scenes
    class SceneGridView* sceneGrid = nullptr;        // onglet Scenes, bouton Grid (facon Maschine)
    QPushButton* sceneLockBtn = nullptr;             // Scenes : Lock (allume = ecriture verrouillee, lecture libre)
    bool scenesLocked() const;
    int gridScene = 0;                               // Scene Grid : la derniere scene choisie
    std::atomic<bool> gridOnScreen { false };         // pour la tache des pads (lu sans toucher aux widgets)
    bool gridShown() const;                          // la Scene Grid est a l'ecran
    void gridChooseScene (int scene, bool fromMaschine = false);
    void gridToggle (int group, int pattern, bool fromMaschine = false);   // entre / sort de la scene
    QDockWidget* sceneDock = nullptr;
    QWidget* buildScenes();
    class SongView* songView = nullptr;              // onglet Song (morceau)
    QPushButton *songTimelineBtn = nullptr, *songColumnsBtn = nullptr;   // C5 : les deux vues du morceau
    std::function<void (bool)> songShowColumns;      // C5 : true = Columns
    QDockWidget* songDock = nullptr;
    QWidget* buildSong();
    // Colonne des groupes, a gauche des onglets (toutes les vues sauf le Mixer) : M / S / nom,
    // puis les 16 patterns de la banque du groupe choisi
    QWidget* buildGroupColumn();
    QDockWidget* groupColDock = nullptr;
    QDockWidget* patternSelDock = nullptr;           // les 16 cases de patterns (sous la colonne, detachable)
    QWidget* patternSelPanel = nullptr;
    // L1 (25/12, 5a) : Pattern select et Pads en liste, au choix : bouton dans la barre de titre, ou menu View
    class PatternList* patternList = nullptr;
    class ListToggle* patternListToggle = nullptr;
    class ListToggle* padsListToggle = nullptr;
    std::function<void (bool)> showPatternList;
    void buildListToggles();
    std::pair<int, int> patternListSeen { -1, -1 };  // (groupe, pattern) deja montre dans la liste
    std::array<int, 4> patternSelShown { -1, -1, -1, -1 };   // ce que montre Pattern select : groupe, pattern, attente, eteint
    void updateColumnFor();
    // ^ colonne selon la vue de devant (Mixer / Scenes / Song)
    int counterRow = 0;
    std::function<void()> groupColRefresh;
    QPushButton *colUnmute = nullptr, *colUnsolo = nullptr;
    QToolBar* transportTool = nullptr;               // le Transport : barre en haut (detachable, flottante)
    QLabel* counterLabel = nullptr;                  // compteur de lecture
    int counterRoom() const;                         // Song 2a : place de son texte (0 : pas encore affiche)
    void refreshCounter (int row);
    void stopPressed();
    void rememberRecent (const QString& file);       // File > Open Recent (10 derniers)
    void fillRecentMenu (QMenu* menu);
    void hookTabBars();                              // onglets des panneaux : glisser vers l'autre barre
    bool tabDrag (QTabBar* bar, QEvent* event);
    QDockWidget* tabDragDock = nullptr;
    QPoint tabDragFrom;
    bool tabDragging = false;                              // Song : pause (reprise au meme endroit) ; sinon arret
    void restartPressed();
    void stopSpLoops();                              // Loop SP : tout arreter
    void refreshSpLoops();
    // V6y11 : boucles qui continuent apres l'ouverture d'un projet (Settings > Audio : Keep playing) :
    // elles n'ont plus de pad dans le nouveau projet ; STOP, PANIC ou Shift + MUTE les arretent
    struct KeptLoop { int sound = 0, note = -1, group = 0; };   // note -1 : son lie (coupe)
    std::vector<KeptLoop> keptLoops;
    void loopsBeforeProject();                       // avant de remplacer le projet : couper ou garder
    void stopKeptLoops();
    void maschineUnplugged();                        // RC2 : boutons tenus oublies ; la musique continue
    void cutAllSounds();                             // Shift + MUTE de la Maschine
    void connectDisk();                              // D1 : longs fichiers depuis le disque
    void applyDiskStream();                          // le reglage -> moteur ; en lecture : au prochain Stop
    void cueDisk();                                  // d'ou Play partirait : le moteur le prepare
    bool diskWaits = false;
    // D3 (mw_convert.cpp) : longs fichiers compresses -> WAV
    void openConvert (QWidget* parent);
    // Une place du projet (track -1 : le pad `index` ; sinon le bloc `index` de la piste) qui passe d'un fichier a un autre
    struct FileSwap { int track = -1, index = 0; QString from, to; FileSwap back() const { return { track, index, to, from }; } };
    QList<FileSwap> swapsFor (const QList<QPair<QString, QString>>& files) const;
    void swapFiles (const QList<FileSwap>& swaps);
    static QString freeWavName (const QString& folder, const QString& source, const QStringList& taken);
    // D3a : un WAV converti dit de quel fichier il vient (empreinte du contenu, pas du nom ni du dossier)
    struct Converted { QString path; int bits = 0; };
    static QString fileMark (const QString& file);
    static QList<Converted> convertedIn (const QString& folder, const QString& mark, double samples);
    int convertId = 0;
    // SWS1 (mw_save_copies.cpp) : fichiers son copies dans le dossier du projet
    struct SampleCopies
    {
        struct One { QString from, to; qint64 size = 0; bool ready = false; };   // ready : une copie identique est deja la
        QList<One> files;
        qint64 bytes = 0;
        QStringList missing, instruments;
    };
    SampleCopies copiesFor (const QString& folder, const QString& onlyIn) const;
    bool copyIntoProject (const QString& folder, bool withSamples, SampleCopies& copies, QStringList& failed);
    bool runCopies (SampleCopies& copies, QStringList& failed);
    static void dropCopies (const SampleCopies& copies, const QStringList& errors = {});
    void useCopies (const SampleCopies& copies, bool back);
    void reloadCopies();
    void tellCopies (const SampleCopies& copies, const QStringList& failed);
    QSet<int> clipsToReload;                         // emplacements a relire au Stop
    qint64 convertPatience = 15000;                  // sans nouvelle du moteur (ms)
    QList<double> diskCue;
    QTimer diskTimer;
    int diskLateSeen = 0, diskLateFrom = 0;
    qint64 diskLateMs = 0, diskAlertUntil = 0;
    void setAllMute (bool on);                       // Mute general : MUTE a cote de PANIC, M sous MASTER
    void syncAllMute (bool all = false);             // -> moteur (et synthes MIDI externes, reglage « midi/muteAll »)
    void panicPressed();                             // V6y10 : bouton PANIC
    std::array<char, 16> padLoopKinds() const;       // V6y9 : LOOP / SP sur les pads                           // pads en boucle : clignotement
    QTimer* spBlink = nullptr;
    qint64 lastStopMs = 0;
    std::array<std::vector<links::Held>, 17> padLinkHeld;   // sons lies tenus, par pad (fin au relachement)
    std::mutex linkLock;
    bool spPhase = false;                           // Song : depuis le debut du morceau
    // Ligne d'aide (en bas de la fenetre) : l'aide de la vue sous la souris
    struct HelpEntry { QPointer<QLabel> label; QString view; };
    std::vector<HelpEntry> helps;
    QLabel* helpLine = nullptr;
    void registerHint (QLabel* hint, const QString& view);
    void showHelpFor (QWidget* w);
    void showShortcuts();                            // Help > Keyboard shortcuts
    std::function<void()> songsRefresh;              // la liste des songs suit (annuler, ouvrir...)
    QPushButton* songButton = nullptr;               // SONG (vue Song) et son reflet dans le Transport
    QPushButton* songTransportButton = nullptr;
    QPushButton* loopButton = nullptr;
    QPushButton* multiLoopButton = nullptr;            // lot 3 : Loop du Multi (meme interrupteur)
    QPushButton* loopTransportButton = nullptr;        // Song 2 : le meme, dans la barre du haut (choix 1a : une icone)
    static QIcon loopIcon();
    void loopMenu (QMenu& menu);                       // Song 2 : son clic droit : boucler les blocs choisis, ou tout le morceau
    void setLoopOn (bool on);                          // lot 3 : Song + Multi + moteur
    void songLengthMenu (QMenu& menu, int entry);     // repetitions, longueur fixe / auto
    void songEdit (const QString& label, const std::function<void (std::vector<seq::SongEntry>&)>& change);
    void setSongMode (bool on);
    void addSongScene (int scene, int before);      // -1 : apres l'entree choisie
    void songSceneMenu (const QPoint& at, const std::function<void (int)>& picked);   // liste des scenes
    void songCellMenu (int entry, int group, const QPoint& at);   // case groupe x bloc : pattern de la scene
    void songDuplicateBlocks();                      // blocs choisis : dupliques juste apres
    void songDeleteBlocks();
    void songCopyBlocks (bool cut);                  // Cmd+C / X dans la Song
    void songPasteBlocks();                          // Cmd+V : apres le bloc choisi
    bool songKey (QKeyEvent* e);                     // Del, fleches, Entree (la Song a la main)
    std::vector<seq::SongEntry> songClip;            // blocs copies
    void sceneColorMenu (QMenu* menu, int scene);    // couleur d'une scene (12 teintes + automatique)
    class QListWidget* songSceneList = nullptr;      // liste des scenes a gauche de la Song (a glisser)
    std::function<void()> songSceneListRefresh;
    int freeScene() const;                           // premiere case de scene libre (-1 : aucune)
    int newScene (bool fromPlaying);                 // nouvelle scene vide (ou ce qui joue), -1 si plein
    std::atomic<bool> arrangerMode { false };        // Maschine : vue Song montree (pads = ajouter la scene)
    std::array<int, 4> songKnobAcc {};               // encodeurs 6, 7, 8 et 5 en mode ARRANGER (pas a pas)
    bool songHalf = false;                           // ARRANGER : repetitions / longueur par demi
    bool arrangerButton (const QString& name);       // boutons de la Maschine quand la vue Song est montree
    void arrangerKnob (int index, int delta);
    void patternsChanged();                          // pattern / scene change : les vues suivent
    void exportGroup();                              // File > Export Group (.fzgroup)
    // V6l : deplacer une piste du Multi (blocs, reglages et effets suivent) ; remember = pour Cmd+Z
    bool moveMultiTrack (int from, int to, bool remember = true);
    // V6j : File > Export Audio : le morceau joue en temps reel, le moteur l'ecrit en WAV
    struct ExportRun
    {
        int phase = 0;                               // 0 rien, 1 attend le moteur, 2 lecture, 3 queue, 4 fermeture
        int id = 0;                                  // OPT1 : numero de cet export
        bool cancelled = false;
        QString folder;
        double songSeconds = 0;                      // duree du morceau exporte (sans la queue)
        int tailMs = 2000, bits = 24, startRow = 0;
        bool metro = true, songMode = false, songLoop = true, follow = true;
        bool turn = false;                           // MA2 : un tour de la boucle audio
        seq::SongEnd end {};                         // MA2 : END avant l'export
        std::chrono::steady_clock::time_point started, news;   // news : dernier signe du moteur pendant la fermeture
        bool normalize = false;                      // NOR1
        double normalizing = 0, mixGain = 1, othersGain = 1;
        QStringList previous;                        // EXN1 : fichiers remplaces, gardes en « .previous » jusqu'a la fin
        class QProgressDialog* dialog = nullptr;
        QTimer* ticker = nullptr;
    } exportRun;
    int exportCount = 0;
    void exportAudio();                              // la fenetre de reglages, puis le depart
    void startExport (bool loopOnly, bool groups, bool tracks, int tailMs, int bits, bool buses = false, bool audioOnly = false, bool normalize = false,
                      double toEnd = 0, bool audioTurn = false);   // BUS2 : un fichier par bus ; EX1 : les pistes audio seules ; NOR1 ; MA2 : la song jusqu'a cette heure (s), un tour de la boucle audio
    bool askOverwrite (QStringList& paths, QStringList& old);   // EXN1 : faux = Cancel
    QString exportBase() const;                      // le dossier qui recoit les exports
    static double exportSpace (double seconds, double rate, int files, int bits);   // NOR1 : octets pris au plus fort, avec Normalize
    double audioEnd() const;                         // EX1 : fin du dernier bloc audio qu'on entend (s), 0 : aucun
    void cancelExport();
    void finishExport (bool ok, double peak, int dropped, double seconds, const QStringList& files);
    double exportProgress() const;                   // 0-1
    void connectExport();
    void importGroup();                              // File > Import Group : remplace le groupe choisi
    void renameGroup (int g);
    void groupContextMenu (int g, const QPoint& at);   // clic droit sur un groupe (bloc ou colonne)                        // nom du groupe (la lettre reste)
    bool exportGroupTo (const QString& path, bool copySamples);
    void importGroupFrom (const QString& path, const QJsonObject& doc);
    QToolBar* patternsToolBar = nullptr;
    std::atomic<bool> patternHeld { false }, sceneHeld { false };   // Maschine : PATTERN / SCENE tenus
    bool holdUsed = false;                           // un pad a ete tape pendant l'appui
    // RC4b : fichiers introuvables du projet (mw_missing.cpp)
    struct MissingFile
    {
        QString path;                                // l'ancien chemin
        QStringList where;                           // qui s'en sert (« A 01 », « Multi Audio: Voice »...)
        QString found;                               // le nouveau (vide : toujours introuvable)
        bool several = false;                        // d'autres fichiers ont le meme nom : a verifier
    };
    QList<MissingFile> missingFiles() const;
    static int sameEnd (const QString& a, const QString& b);
    static int searchMissing (QList<MissingFile>& list, const QString& folder, const std::function<bool (int files)>& keepGoing = {});
    static void locateMissing (QList<MissingFile>& list, int index, const QString& file);
    int applyFound (const QList<MissingFile>& list);
    void offerMissingFiles (bool asked);             // asked : demande par le menu (le dit si rien ne manque)
    QPointer<QDialog> missingDialog;
    // RC4a : modes PATTERN et SCENE de la Maschine (mw_maschine_modes.cpp)
    enum MaschineMode { ModeNone, ModePattern, ModeScene, ModeFile, ModeNotes, ModeMixer, ModeTracker, ModeBrowser, ModePlugin, ModeParams, ModeDrums, ModeSettings };
    std::atomic<int> maschineMode { ModeNone };      // lu aussi par la tache des pads
    bool padMode() const { return maschineMode == ModePattern || maschineMode == ModeScene; }   // les pads sont des patterns / scenes
    void setMaschineMode (int mode, bool keepView = false);
    // RC4b2e : mode FILE de la Maschine (mw_maschine_file.cpp) : choisir et ouvrir un projet, dans tous les dossiers
    enum FileKind { FileProject, FileFolder, FilePlace };
    struct FileItem { FileKind kind = FileProject; QString label, path, info; };   // projet : path = son dossier .fuzzy
    static QStringList mountedDisks();
    std::function<QStringList()> diskList = &MainWindow::mountedDisks;   // les tests mettent un faux disque
    QString fileDir, fileError, fileAsk;             // dossier montre (vide : les lieux), erreur, projet a ouvrir apres la question
    QList<FileItem> fileItems;
    int fileSel = 0, fileKnobAcc = 0;
    // SL2 (1/01, mw_maschine_setlist.cpp) : deux pages au bouton FILE : SETLIST (bouton 1) et FILES (bouton 2)
    bool filesPage = true, filesWanted = false;      // page montree ; derniere page choisie (sans setlist : toujours FILES)
    int titlesSel = -1, fileAskTitle = -1;              // titre surligne (-1 : le titre ouvert) ; titre a ouvrir apres la question
    QElapsedTimer titlesHold;                           // NEXT tenu, pendant la lecture
    QTimer titlesHoldTimer;
    bool titlesPage() const { return maschineMode == ModeFile && ! filesPage; }
    void titlesShow (bool files);
    void titlesMove (int n);
    void titlesOpen (int i, bool asked = false);
    void titlesButton (const QString& name);
    void titlesRelease();                           // NEXT relache
    void paintSetLeft (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintSetRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintSetLights (fuzzy::control::Mk3Lights& l) const;
    qint64 fileLoadedMs = 0;                         // RC4b2g : un double clic 4D n'ajoute pas de note au projet ouvert
    QList<FileItem> filePlaces() const;
    // RC6a : mode BROWSER de la Maschine (mw_maschine_browser.cpp), comme le pilote : samples et instruments
    // sur le son vise (le son choisi), pre-ecoute par essai sur ce son, favoris (PIN). Reglages : QSettings browser/...
    struct BrItem { QString label, path, kind; bool folder = false; };   // kind des racines : samples, pinned, project, disk, kits, music
    struct BrPreset { int bank = 0, program = 0; QString name; };
    QString brDir, brError, brPresetFile;            // dossier montre (vide : racines) ; SoundFont dont on montre les instruments
    QList<BrItem> brItems;
    QList<BrPreset> brPresets;
    QStringList brAskPins;                           // favoris du pilote a reprendre ? (question une seule fois, choix 2a)
    int brSel = 0, brPresetSel = 0, brKnobAcc = 0, brVolAcc = 0;
    std::pair<int, int> brTarget { 0, 1 };           // (groupe, son) vise
    static constexpr int kNotDrums = -2;
    int brDrums = kNotDrums;                         // C2 : ouvert depuis DRUMS : la vue d'avant DRUMS (viewBefore)
    QMap<int, QString> brTrial;                      // son (index) -> sample d'avant l'essai
    QString brDuePath;
    qint64 brDueMs = 0, brPlayMs = 0;
    int brSounding = -1;                             // son de la pre-ecoute qui joue encore (a couper)
    QTimer* brTimer = nullptr;
    static QString browserDriverSettings();          // fuzzy_settings.json du pilote (FUZZY_DRIVER_SETTINGS : autre)
    bool prehearOn() const;
    int prehearVolume() const;
    QStringList browserPins() const;
    QList<BrItem> browserRoots() const;
    void browserList (const QString& select = {});
    void browserPressed();
    void browserClose();                             // appele par setMaschineMode en quittant le mode
    void browserCut();
    void browserUndoTrial();
    void browserSchedule();
    void browserMove (int n);
    void browserEnter();
    void browserBack (bool roots);
    void browserLoad (bool kit);
    void browserInstrument (const QString& path, bool kit);
    bool browserPinTarget (QString* folder, bool* pinned) const;
    void browserPin();
    void browserTick (qint64 now);
    bool browserModeButton (const QString& name);
    bool browserKnob (int index, int delta);
    void paintBrowserLights (fuzzy::control::Mk3Lights& l) const;
    void paintBrowserLeft (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintBrowserRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    // RC6b : mode PLUG-IN de la Maschine (mw_maschine_plugin.cpp), comme le pilote : 5 PLUGIN, 6 KIT, 8 SYNTH (liste,
    // 2e appui ou clic = LOAD), 7 EDIT / CANCEL. Sons : la selection orange (SELECT + pad, choix 1a), sinon le son choisi.
    // Encodeurs (choix 2b) : 1-4 Volume, Pan, Pitch, Cutoff ; 5 Mode (ou choisir dans la liste), 6 Release, 7 Poly.
    enum PluginList { PlNone, PlPlugin, PlKit, PlSynth };
    int plList = PlNone, plSel = 0;
    std::array<int, 8> plAcc {};
    QList<plugins::Info> plItems;                    // plugins instruments de la liste PLUGIN
    QStringList plKits;                              // dossiers de la liste KIT
    QList<int> pluginTargets() const;
    void pluginPressed();
    void pluginSelectPad (int pad);                  // SELECT + pad en PLUG-IN : ajouter / retirer de la selection
    void pluginOpenList (int list);
    void pluginMove (int n);
    void pluginLoad();
    bool pluginModeButton (const QString& name);
    bool pluginKnob (int index, int delta);
    void paintPluginLights (fuzzy::control::Mk3Lights& l) const;
    void paintPluginLeft (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintPluginRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    // V6z1 : page PARAMS de la Maschine (mw_maschine_params.cpp) : les parametres d'un plugin sous les encodeurs.
    // Pages USER (liens choisis, gardes dans le projet avec le son / l'effet) puis AUTO (tous, 8 par page).
    // 5 LEARN tenu + encodeur, 6 EDIT (fenetre), 7 CLEAR tenu + encodeur, 8 BACK ; < > ou 4D : pages.
    struct ParamLink { int pos = 0, index = 0; QString name; };
    struct ParamValue { QString name, text; float value = 0; int steps = 0; };
    int prmKind = 0, prmA = 0, prmB = 0;             // plugin vise : 0 = instrument (groupe, son), 1 = effet (chaine, case)
    int prmBack = ModeNone;                          // mode d'ou l'on vient (8 BACK y revient)
    int prmPage = 0, prmTotal = -2;                  // -2 : pas encore de reponse ; -1 : plugin pas ouvert
    QString prmPlugin;                               // nom du plugin (les liens d'un autre plugin ne comptent pas)
    QHash<int, ParamValue> prmCache;                 // index -> nom, valeur, texte, crans
    std::array<int, 8> prmAcc {};
    bool prmLearn = false, prmClear = false;         // 5 LEARN, 7 CLEAR tenus
    int prmTouched = -1;                             // parametre touche dans la fenetre du plugin
    QString prmTouchedName;
    qint64 prmTouchedMs = 0;
    bool prmConnected = false;
    QString paramLinksJson() const;                  // le JSON du son / de l'effet vise
    void setParamLinksJson (const QString& json);
    QList<ParamLink> paramLinks() const;             // liens du plugin en place
    void setParamLinks (const QList<ParamLink>& links);
    int paramUserPages() const;
    int paramPages() const;
    int paramIndexAt (int knob) const;               // parametre sous l'encodeur 0-7 de la page (-1 : aucun)
    void paramsOpen (int kind, int a, int b);
    QString paramsFile() const;
    void paramsRequest();
    void paramsHeld (const QString& name, bool down);
    bool paramsModeButton (const QString& name);
    bool paramsKnob (int index, int delta);
    // A5a (22/12) : reglages sur la Maschine (mw_maschine_settings.cpp) : SETTINGS ; onglets 1-4 AUDIO, MIDI, HARDWARE,
    // COLOR ; 7 APPLY (AUDIO), 8 BACK ; Shift + SETTINGS : la fenetre de l'ordinateur
    enum SetPage { SetAudio, SetMidi, SetHardware, SetColor };
    struct AudioWait { bool on = false; QString output, input; int rate = 0, buffer = 0; };   // AUDIO en attente de 7 APPLY
    int setPage = SetAudio, setBack = ModeNone, setLast = 0;
    AudioWait setAudioWait;
    bool setAsk = false;                             // « Apply? » 7 YES / 8 NO en fermant
    // A5b : MIDI page 1 (ports) / 2 (groupes) ; curseur des entrees ; groupe touche (5 +APP, 6 DRUMS) ; COLOR A-H / A2-H2
    int setMidiPage = 0, setMidiInSel = 0, setMidiOutSel = 0, setMidiGroup = 0, setColorBank = 0, setColorGroup = 0;
    QStringList settingsMidiPorts (bool out) const;
    void settingsTogglePort (bool out);
    int settingsGroupOf (int knob) const;
    void settingsColorsChanged();
    static QColor settingsNiColor (int i);           // les 16 couleurs de la Maschine
    QString settingsValue (int knob) const;
    void midiChannelPressed();                       // A5b : MIDI CHANNEL : la page MIDI (2e appui : fermer)
    static bool settingsTabReady (int page);
    void settingsPressed();
    void settingsClose (bool force = false);
    QString settingsOutput() const;
    QString settingsInput() const;
    int settingsRate() const;
    int settingsBuffer() const;
    void settingsApplyAudio();
    QStringList settingsChoices (int knob, int* current) const;
    QString settingsLabel (int knob) const;
    QString settingsHint (int knob) const;
    void settingsStep (int knob, int steps);
    bool settingsKnob (int knob, int delta);
    void settingsTurn (int d);
    bool settingsModeButton (const QString& name);
    void paintSettingsLights (fuzzy::control::Mk3Lights& l) const;
    void paintSettingsHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    // A4 (21/12) : KEYBOARD / CHORDS : tonalite et accords sur l'ecran droit, encodeurs 5-8 (mw_maschine_keys.cpp)
    bool keysPageOn() const;
    int keyStepCounts();                             // crans bruts par pas (~1/16 de tour en Normal)
    std::vector<int> chordTypes() const;
    QStringList chordChoices() const;
    int chordChoice() const;
    void keyStep (int index, int steps);
    bool keysKnob (int index, int delta);
    void paintKeysRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    int keysLast = 4;                                // dernier encodeur touche (4 a 7) : sa liste a l'ecran
    // C1 (22/12) : le clavier dessine sur l'ecran droit (KEYBOARD / CHORDS, pages ARP et STEPS)
    static constexpr int kKeysListMs = 2000;         // la liste d'un reglage reste 2 s apres l'encodeur
    qint64 keysListUntil = 0;
    bool rightKeysOn() const;                        // l'ecran droit est au clavier (ou a sa liste)
    struct KeyLight { int force = 0; bool sounding = false; };   // force 0 : eteinte ; sounding : elle sonne (sinon tenue, l'Arp la joue)
    std::array<KeyLight, 128> keyLights (QList<int>* named = nullptr) const;   // named : notes a nommer au-dessus
    int keysLow() const;                             // do grave du clavier dessine
    void keysTick();                                 // redessine si les touches ou la liste ont change
    void paintKeysBoard (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintKeysBand (fuzzy::control::Canvas& c, const QColor& acc) const;
    QString keysTickKey() const;
    QString keysShown;
    int keysRefreshes = 0;                           // (tests)
    std::array<std::atomic<int>, 128> keyForce {};   // derniere force de chaque note jouee
    std::array<std::atomic<int>, 128> arpForce {};   // notes jouees par l'Arp / le REPEAT : force et fin (ms)
    std::array<std::atomic<qint64>, 128> arpUntil {};
    void paintParamsLights (fuzzy::control::Mk3Lights& l) const;
    void paintParamsHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    void fileRefresh (const QString& select = {});
    void fileMove (int n);
    void fileEnter();
    void fileBack (bool places);
    void filePressed();
    bool fileSave();
    void fileLoad (const QString& folder);
    bool fileModeButton (const QString& name);
    bool fileKnob (int index, int delta);
    void paintFileLights (fuzzy::control::Mk3Lights& l) const;
    void paintFileLeft (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintFileRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    // RC4b4 (mw_notes.cpp) : fiche du projet (onglet Notes) et memo de jeu des scenes et patterns ; bouton NOTES
    QWidget* buildNotesTab();
    QDockWidget* notesDock = nullptr;
    std::function<void (bool)> notesRefresh;         // onglet Notes (true : tout relire)
    int notesSheet = 0;                              // onglet : 0 projet, 1 scene, 2 pattern
    void refreshNotesTab() { if (notesRefresh) notesRefresh (false); }
    QString notesKeyText() const;                    // « A Minor » : tonalite du groupe choisi
    static int notesShowOn();                        // Settings > General : 0 Maschine, 1 App, 2 les deux
    void notesPressed();
    int notesPart = 0, notesSource = 0, notesKnobAcc = 0, notesScroll = 0;   // partie ; 0 auto, 1 projet, 2 scene, 3 pattern ; 1re ligne des notes
    struct NotesMemo { QString where, important, notes; };
    NotesMemo notesMemo() const { return notesMemoFor (sequencer.currentScene(), sequencer.currentPattern (state.group), notesSource); }   // ce que montre l'ecran droit (choix b3 en auto)
    NotesMemo notesMemoFor (int scene, int pattern, int source) const;
    // N1 : Live Notes (live_notes.h) : les memes notes en tres gros, qui avancent avec le morceau ; ferme au depart (menu View)
    QDockWidget* liveNotesDock = nullptr;
    class LiveNotes* notesView = nullptr;
    class LiveFx* liveFx = nullptr;                  // PF1 : effets de jeu a la fin du master
    QDockWidget* liveFxDock = nullptr;
    void buildLiveFx();
    void showLiveFx();
    void showLowDock (QDockWidget* dock);            // Live Notes, Live FX : se range avec les onglets du bas
    void buildLiveNotes();
    void showLiveNotes();
    void refreshLiveNotes();
    LiveNotes::Now liveNotesNow() const;
    // SL1 (31/12, mw_setlist.cpp) : la setlist d'un concert : liste des titres, NEXT / PREV, changements de scene gardes a part
    QDockWidget* setlistDock = nullptr;
    class SetlistView* setlistView = nullptr;
    Setlist setlist;
    struct SetlistCheck                              // « Check all titles » : ce qui manque
    {
        QStringList samples, plugins;
        bool isEmpty() const { return samples.isEmpty() && plugins.isEmpty(); }
        QString shortText() const;
    };
    struct SetlistRun
    {
        bool busy = false, opening = false;          // un titre s'ouvre : ni question ni fenetre
        bool onStage = false;                        // le projet ouvert vient de la setlist : aucune fenetre d'erreur
        bool fresh = true;                           // ouvert, pas encore joue
        bool dirty = true;                           // relire le disque (titres, durees, changements)
        qint64 scannedMs = 0, messageUntil = 0;
        QSet<int> waiting;                           // plugins attendus : son 0-255, puis kGroups x 16 + voie x 4 + effet
        int plugins = 0, next = -1, previous = -1, untimed = 0;
        double total = 0;
        QString file, message;
        QStringList trouble;
        QHash<QString, std::pair<QDateTime, Project::Summary>> summaries;
        QHash<QString, SetlistCheck> checked;
        std::vector<TitleList::Row> rows;
    } setlistRun;
    QTimer setlistTimer;
    QSet<QString> stagePlugins;                      // plugins regles, ou fenetre ouverte, depuis l'ouverture (ou l'enregistrement)
    void buildSetlist();
    void showSetlist();
    void refreshSetlist (const LiveNotes::Now* live = nullptr);
    std::vector<TitleList::Row> setlistRows (bool editing) const;   // SL2 : les lignes, pour la vue et pour la Maschine
    const Project::Summary& setlistSummary (const QString& file);
    void setlistSay (const QString& text, int ms = 4000);
    void setlistNext();
    void setlistPrevious();
    bool setlistOpen (int i, bool asked = false);   // asked : la question « enregistrer ? » a deja sa reponse (Maschine)
    void setlistPluginDone (int key, const QString& name, const QString& error);
    void setlistReady();
    bool setlistQuiet (const QString& text);
    enum class Kept { Nothing, Yes, Failed };
    Kept setlistKeepChanges();
    void setlistChanged();                           // liste modifiee : enregistree tout de suite
    bool setlistLoad (const QString& file);
    bool setlistCreate (const QString& name);
    bool setlistRename (const QString& name, bool copy);
    void setlistAskName (bool create, bool copy = false);
    void setlistMenu();
    void setlistAddDialog();
    void setlistCheck();
    void setlistRowButton (int i, int button);
    // NOM1 (31/12, mw_rename.cpp) : un titre change de nom : son dossier, les setlists, les recents, et les projets qui utilisent ses fichiers
    void renameTitleDialog (const QString& folder);
    bool renameTitle (const QString& folder, const QString& wanted);
    QStringList projectsUsing (const QString& folder) const;   // project.json (et stage) des autres projets qui lisent ses fichiers
    static QStringList titlesOf (const QStringList& jsons);
    QStringList titleMoved (const QString& from, const QString& to, const QStringList& users);   // setlists, recents, voisins ; erreurs
    // NOM1a (1/1/2027, choix 1a) : dossier du projet ouvert renomme dans le Finder : reconnu par son numero sur le disque
    struct FolderSeen { QString path; quint64 disk = 0, number = 0; qint64 size = -1, time = -1; } folderSeen;
    static FolderSeen lookAtFolder (const QString& folder);
    void noteFolder() { folderSeen = project.file.isEmpty() ? FolderSeen {} : lookAtFolder (QFileInfo (project.file).absolutePath()); }
    enum class Followed { Same, Moved, Gone };
    Followed followFolder();                         // Gone : plus la, et pas retrouve
    void followFolderSoon();                         // retour dans l'appli, ou Stop : si rien ne joue et qu'aucune fenetre n'attend
    void movePaths (const QString& from, const QString& to);   // tout ce que l'appli retient ; rien n'est recharge en lecture
    bool padsToReload = false;                       // au Stop : les samples, relus a leur nouvelle place
    static bool pluginAbsent (const plugins::Info& p, const QList<plugins::Info>& known);   // pas sur cet ordinateur
    class LiveNotes* liveKeysFor = nullptr;          // SL1 : Live Notes, ou les notes de la vue Setlist
    bool liveKeys = false;                           // vue ouverte, ou dernier clic dans cette vue : les fleches font defiler
    bool liveKeysOn() const;
    void liveKeysPress (QWidget* w, const QPoint& at);   // N1a : un clic : les fleches restent, viennent ou s'en vont
    bool notesModeButton (const QString& name);
    bool notesKnob (int index, int delta);
    void notesMove (int d);
    void paintNotesLights (fuzzy::control::Mk3Lights& l) const;
    void paintNotesRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    // RC5t (mw_maschine_tracker.cpp) : vue TRACKER sur les ecrans de la Maschine (bouton 3)
    std::array<int, 4> trkKnobAcc {};
    qint64 trkEditMs = 0, trkLastClick = 0;
    QPoint trkEditCell, trkLastCell;
    struct TrkPress { bool down = false, drag = false, copy = false; qint64 t0 = 0; int row = 0, track = 0; seq::Cell cell; QList<seq::Cell> column; };
    TrkPress trkPress;                               // appui sur le 4D (glisser une note, double appui)
    bool trackerFull() const;
    void trackerPressed();
    void trackerSyncCursor();
    void trackerMoveLine (int n);
    void trackerMoveTrack (int n);
    void trackerEdit (bool note, int delta);
    bool trackerKnob (int index, int delta);
    bool trackerModeButton (const QString& name);
    void trackerTurn (int d);
    void trackerClick (bool down);
    void paintTrackerLights (fuzzy::control::Mk3Lights& l) const;
    void trackerLegend (fuzzy::control::Canvas& c, const QColor& acc, bool on, const QString& right) const;
    void paintTrackerPage (fuzzy::control::Canvas& c, const QColor& acc, int first, bool leftScreen) const;
    // RC4c (mw_maschine_grid.cpp) : SCENE GRID sur les ecrans de la Maschine (bouton 7 en mode SCENE)
    bool gridOn = false;                             // la grille est montree en modes PATTERN / SCENE
    int gridLevel = 0, gridCur = 0;                  // cadre : 0 scenes, 1 patterns ; scene sous le cadre
    std::array<int, session::kGroups> gridSlot {};   // pattern sous le cadre, par groupe (-1 : aucun)
    std::array<int, 8> gridKnobAcc {};
    bool gridActive() const;
    void gridOnOff();
    int gridBankStart() const;
    QList<int> gridPats (int g) const;
    int gridSlotOf (int g) const;
    void gridMoveScene (int n);
    void gridMovePattern (int n);
    void gridTurn (int n);
    void gridEnter();
    bool gridNavButton (const QString& name);
    bool gridKnob (int index, int delta);
    bool gridPad (int pad);
    void paintGridLights (fuzzy::control::Mk3Lights& l) const;
    void paintGridHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    // RC5d1 : un seul Follow (Tracker et Song, ordinateur et Maschine), bouton FOLLOW de la Maschine ;
    // le master agit aussi sur les pistes du Multi (multiMasterSent : dernier master envoye avec elles)
    bool viewFollow = true;
    // C3 (choix 1a) : FOLLOW : les pages de Pattern Select et des scenes suivent ce qui joue, quand il change ; une page
    // choisie a la main sur la Maschine reste tant que le mode PATTERN / SCENE est ouvert
    void followPages();
    std::pair<int, int> pageSeen { -1, -1 };         // (groupe, pattern) deja suivi
    int pageSceneSeen = -1;
    bool pageByHand = false, scenePageByHand = false;
    // Drums 1b (V2 a) : un seul bouton FOLLOW, dans la barre du haut (avant : un dans le Tracker, un dans les Songs)
    class QPushButton* followButton = nullptr;
    int multiMasterSent = -1;
    // AV1 : volume general des pistes audio (audio_main.h, mw_buses.cpp)
    int audioMainSent = -1;
    void setAudioMain (int volume, bool done);
    void setAudioMuteSolo (bool solo);
    audio::MainVolumeBar* audioMainBar = nullptr;
    // RC5e : reglage « Computer view follows the Maschine » (Settings > General, Shift + ARRANGER) ; avec No,
    // la Maschine change ses ecrans mais plus l'onglet de l'ordinateur, et ARRANGER a son propre etat
    static bool viewFollowsMaschine();
    void setViewFollowsMaschine (bool on);
    void maschineShowTab (int index);                // showLeftTab, seulement si l'ordinateur suit
    bool arrangerOn = false;                         // mode ARRANGER de la Maschine (reglage No)
    // RC5e2 : 4D en mode PATTERN : tourner = le cadre passe d'un pattern a l'autre, clic = le choisir
    int patFrame = -1;                               // pattern sous le cadre (0-63) ; -1 : pas encore de cadre
    void patternTurn (int delta);
    // RC5e1 : voyant ARRANGER : vif = mode ARRANGER ; PLAY SONG active ailleurs = il clignote (comme le pilote)
    class QTimer* arrangerBlink = nullptr;
    bool arrangerPhase = false;
    class QComboBox* viewFollowsCombo = nullptr;
    // RC5d2 : Shift + MUTE tenu : Multi Audio en Mute ; MUTE relache : chaque piste retrouve son Mute d'avant
    bool multiKillHeld = false;
    QList<bool> multiMuteBefore;
    void multiKill (bool on);
    static bool followSetting();
    void setViewFollow (bool on);
    int trackerCenter (bool playing) const;
    // RC5d : volume master a la Maschine : MIXER > 5 MASTER (encodeur 5), 4D en MIXER, VOLUME tenu + 4D
    bool mixMaster = false;                          // MIXER : l'encodeur 5 regle le master
    void masterTurn (int delta);
    // RC5c (mw_maschine_scenefx.cpp) : page SCENE FX (mode SCENE, bouton 6), comme le pilote
    bool sfxOn = false;
    int sfxRow = 0, sfxCol = 0;                      // voie (parmi celles qui ont des effets), case (0 = bouton FX)
    qint64 sfxEditMs = 0;                            // un seul Cmd+Z par suite de crans
    QPoint sfxEditCell { -1, -1 };
    bool sfxActive() const;
    QList<int> sfxVoices() const;
    void sfxOnOff();
    void sfxChange (const std::function<void (seq::Scene&)>& change, const QString& label, bool oneUndo);
    void sfxTurn (int delta);
    void sfxTake();
    bool sfxButton (const QString& name);
    void paintSceneFx (fuzzy::control::Canvas& c, const QColor& acc) const;
    // RC5b (mw_maschine_fx.cpp) : MIXER > FX sur la Maschine
    bool mixFx = false, mixFxList = false;           // vue FX du mixeur ; liste des effets ouverte
    QPoint fxSel { -1, 0 }, fxRemoveAt;              // effet choisi (x = chaine, y = case)
    qint64 fxRemoveMs = 0;                           // REMOVE : 1er appui
    QList<plugins::Info> fxItems;
    int fxListSel = 0;
    std::array<int, 8> fxKnobAcc {};
    int fxChainOf (int channel) const;
    QString fxSlotName (int chain, int slot) const;
    QString fxChainLabel (int chain) const;
    void fxSetView (bool on);
    void fxListOpen();
    void fxListLoad();
    bool fxModeButton (const QString& name);
    bool fxKnob (int index, int delta);
    bool fxShiftPad (int pad);
    void paintFxLights (fuzzy::control::Mk3Lights& l) const;
    void paintFxHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    // RC5a (mw_maschine_mixer.cpp) : mode MIXER de la Maschine, comme le pilote
    int mixShowGroups = -1, mixPage = 0;             // -1 : comme le mode des pads ; 0 sons, 1 groupes ; page 0 / 1
    bool mixPan = false;                             // 4 PAN : les encodeurs reglent le pan
    bool mixerGroups() const;
    void mixerPressed();
    void mixerShowView();
    std::atomic<int>* mixerValue (int channel);
    bool mixerKnob (int index, int delta);
    bool mixerModeButton (const QString& name);
    void paintMixerLights (fuzzy::control::Mk3Lights& l) const;
    void paintMixerHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    // RC5f : vumetres des ecrans MIXER (mw_maschine_meters.cpp). Niveau affiche = dB au-dessus de -60 (0 = rien) ;
    // source 0-15 = groupes, 16 = master, 17 + groupe x 16 + son - 1 = sons. 12 cases ; l'ecran n'est renvoye
    // que si une case change (bande fine aux memes lignes : seulement ces lignes partent a la Maschine).
    static constexpr int kMeterSources = 17 + 256, kMeterBlocks = 12;
    std::array<float, kMeterSources> meterLevel {};
    std::array<qint64, kMeterSources> meterClipUntil {};   // saturation : derniere case rouge jusqu'a cette heure
    QTimer* meterTimer = nullptr;
    qint64 meterLastMs = 0;
    QString meterShown;                              // cases affichees au dernier dessin
    int meterRefreshes = 0;                          // (tests) ecrans redessines par les vumetres
    void setupMeters();
    void meterPeaks (const float* peaks, int first, int count);
    void meterTick (qint64 now);
    int meterSource (int ch) const;                  // voie 0-7 de l'ecran MIXER -> source (-1 : aucune)
    int meterBlocksOf (int source, bool* clip = nullptr) const;
    QString meterKey() const;                        // ce que montrent les vumetres (vide : pas d'ecran MIXER)
    void paintMeter (fuzzy::control::Canvas& c, int x, int y, int h, int step, int source) const;
    void maschinePad (int pad, int velocity, bool down);   // tache des pads : le mode, sinon playPad
    bool modeTakesPads() const;
    std::array<std::atomic<bool>, 17> modePadDown {}, modePadSkip {};   // pads pris par le mode (son relachement, l'interface)
    void modePad (int pad);
    void modePatternPad (int index);
    void modeScenePad (int index);
    bool modeBlinks() const;                         // RC4a2 : le pad de ce qui joue (ou sera copie) clignote
    void startModeBlink();
    bool modeBlink = false;                          // vrai : blanc ; faux : sa couleur
    QTimer* modeBlinkTimer = nullptr;
    void modeChanged();                              // pattern / scene change : toutes les vues et la Maschine
    bool sceneReadOnly (int index);                  // scene verrouillee (ou Lock) : message, et vrai
    void sceneFreeToggle (int group);                // SELECT + groupe
    void patternFunction (int pad);                  // Shift + pad
    void sceneFunction (int pad);
    QString modeShiftLabel (int pad) const;
    bool modeButton (const QString& name);
    enum NameEdit { NameNone, NamePattern, NameScene, NameGroup };
    NameEdit nameEdit = NameNone;                    // boutons 7 / 8 : nom regle avec les encodeurs 5-7
    int nameGroup = 0, nameIndex = 0, namePos = 0;
    bool nameRemembered = false;
    std::array<int, 4> nameKnobAcc {};
    QString editedName() const;
    int nameLength() const;                          // RC4b2c : 8 (groupe) ou 16
    void saveEditedName (const QString& text);
    bool nameKnob (int index, int delta);
    void paintModeLights (fuzzy::control::Mk3Lights& l, bool padsToo) const;
    void paintModeLeft (fuzzy::control::Canvas& c, const QColor& acc) const;
    void paintModeRight (fuzzy::control::Canvas& c, const QColor& acc) const;
    QDialog* openLoopDialog = nullptr;
    QSpinBox* polyBox = nullptr;                     // onglet Sound : polyphonie               // openLoopDialog : fenetre Edit Sound ouverte (SAMPLING la ferme)
    class ChordField* trackerChord = nullptr;        // K1 : « Chord: Dm », Tracker et Piano Roll
    class ChordField* rollChord = nullptr;
    QString maschineChord (const seq::Pattern& p) const;   // K1 : page TRACKER : l'accord de la ligne en cours
    class TrackerView* rollTracker = nullptr;        // Piano Roll, affichage Tracker (une piste)
    class StepView* stepView = nullptr;              // Piano Roll, affichage Steps
    // Drums 1 (19/12) : onglet Drums (mw_drums.cpp, drums_view.cpp) et ecran DRUMS de la Maschine (bouton MACRO)
    class DrumsView* drumsView = nullptr;
    QDockWidget* drumsDock = nullptr;
    QSpinBox *drumsTempo = nullptr, *drumsSwing = nullptr, *drumsVolume = nullptr, *drumsLength = nullptr;
    QComboBox* drumsKit = nullptr;
    QPushButton* drumsAll = nullptr;
    QList<QPushButton*> drumsBarButtons;
    struct DrumsClipCell { int pad = 0, step = 0; seq::Cell cell; };
    QList<DrumsClipCell> drumsClip;                  // copie : cases relatives au coin haut-gauche
    QWidget* buildDrums();
    void drumsRefresh();                             // groupe, pattern, longueur, volume, mesures
    void drumsBars();                                // les boutons des mesures
    void drumsToggle (int pad, int step, bool accent);
    void drumsCopy();
    void drumsPaste();
    void drumsDelete();
    void drumsSetBar (int bar);
    void drumsHear (int pad, int velocity);
    void drumsEdited();                              // les autres vues de la grille se redessinent
    void drumsPressed();                             // MACRO
    // Drums 1a : ecrans DRUMS : 32 pas (8 sons, 2 mesures sur les 2 ecrans, choix A) ou 16 sons x 16 pas (Drums 1)
    bool drumsWide = true;                           // QSettings drums/wide
    int drumsKnobAcc = 0;
    bool drumsKnob (int index, int delta);           // encodeur 1 : sons 1-8 / 9-16 (choix A1a)
    QString drumsRowName (int pad, bool shortName) const;   // role ou nom du son (bouton Roles, choix B1a)
    // Drums 1a (E1c) : groupe vide (aucun son sur ses 16 pads, aucune note) : gris transparent dans la colonne
    // Groups et le bloc Groups, demi-lumiere blanche sur la Maschine. Verifie aussi toutes les 500 ms.
    bool groupEmpty (int g) const;
    QString groupButtonText (int g) const;           // bloc Groups : lettre, M / S, MIDI, nom
    // 31/12 : MIDI OUT d'un groupe : le reglage general (tous les projets), ou celui du projet (mw_midi_groups.cpp)
    static session::State::GroupMidi generalMidi (int g);
    session::State::GroupMidi shownMidi (int g) const;   // celui qui compte maintenant
    void applyGroupMidi();
    void changeMidi (int g, const session::State::GroupMidi& m);   // la ou il est regle (projet, sinon general)
    void setGroupMidi (const QList<int>& groups, const session::State::GroupMidi& m);   // dans ce projet ; canal -1 : general
    static QString midiChoiceText (const session::State::GroupMidi& m);
    void fillMidiMenu (class QMenu* menu, const QList<int>& groups);
    QString emptyGroupsKey;                          // 16 groupes vides ou non (0-15), puis 16 envoyes au MIDI OUT ou non
    // Drums 1b (K1a, K2a) : l'encodeur donne ~1000 crans par tour ; Volume, Pan, Cutoff (0-127) : un tour = toute la plage
    // (8 crans par unite, Shift : 24) ; Pitch : 20 crans par demi-ton (Shift : 40). Ecran normal, PLUG-IN, MIXER.
    std::array<int, 8> knobAcc {};
    int knobUnits (int index, int delta, int counts);   // crans -> unites (le reste est garde pour le tour suivant)
    // A1 / A1b : son (ecran normal, PLUG-IN) : Normal ~4 tours pour toute la plage (25 crans par unite, ~800 crans par
    // tour), Shift 4 fois plus fin ; Pitch 67 crans par demi-ton ; Encoder speed Slow / Normal / Fast (voir valueKnobUnits).
    // MIXER : vitesse de la Drums 1b (choix du 20/12).
    int valueKnobUnits (int index, int delta, bool pitch);
    int mixerKnobUnits (int index, int delta) { return knobUnits (index, delta, 8 * (maschineShift ? 3 : 1)); }
    // A1 : Settings > Hardware > Encoder speed : 0 Slow, 1 Normal, 2 Fast (QSettings maschine/soundEncoderSpeed, editEncoderSpeed)
    std::array<int, 2> encSpeed { -1, -1 };          // 0 : son, 1 : Edit / PARAMS ; -1 : pas encore lu
    int encoderSpeed (int which);
    void setEncoderSpeed (int which, int speed);
    float paramsStep();                              // A1 : part de la plage par cran brut (Edit / PARAMS continus)
    bool knobCountOn = false;                        // A1 : FUZZY_KNOB_COUNT=1 : mesure des crans par tour (encodeur 1)
    int knobCount = 0;
    QPushButton* drumsRolesButton = nullptr;
    // Drums 1b : cadenas de l'onglet Drums (souris seulement, choix V1a ; QSettings drums/edit) et clic droit
    QPushButton* drumsEditButton = nullptr;
    bool drumsLocked() const;
    bool drumsRefuseLocked();                        // message si ferme
    void drumsMenu (int pad, int step, const QPoint& at);
    void drumsFill (int pad, int every, int fromStep = -1);   // la mesure affichee (R1a) ; every 0 = vider ;
                                                     // A4b : au rythme du pas clique (-1 : 1er pas affiche)
    void drumsAccent (bool on);                      // la selection
    // C2 (23/12, mw_drum_sounds.cpp) : agir sur le son d'une ligne
    void connectDrumSounds();
    void drumsSoundMenu (int pad, const QPoint& at);
    bool drumsSoundButton (const QString& name);     // Maschine : Shift + 2 LOAD, 3 RESET, 4 EMPTY
    bool drumsHasNotes (int pad) const;
    void drumsClearNotes (int pad);                  // tout le pattern
    void resetSound (int group, int pad);            // reglages de depart (ceux du kit s'il en a), annulable
    QJsonObject kitSound (const QString& file, QString& kit);
    void emptyPads (int group, const QList<int>& list, bool empty);
    void dropFilesOnPad (int pad, const QStringList& files);
    static QIcon lockIcon (bool open);               // le cadenas dessine (Roll, Drums)
    // Drums 2d (22/12) : signature du pattern
    QComboBox* drumsMeterBox = nullptr;
    int drumsPage = 0;                               // Maschine, mesure de plus de 16 pas : pads = pas 1-16 (0) ou la suite (1)
    int drumsPageNow() const;
    void drumsSetMeter (int meter);
    void drumsFollow (int row);                      // FOLLOW : mesure (et page) de cette ligne du pattern
    struct MeterSeries { int group = -1, slot = -1; seq::Pattern before, after; };
    std::unique_ptr<MeterSeries> meterSeries;        // signatures essayees de suite : toujours depuis les notes d'origine
    void drumsPad (int pad);                         // mode DRUMS : pad = pas de la ligne choisie (choix D2a)
    void drumsMove (int n);                          // 4D : la ligne (liste des styles ouverte : le style)
    // Drums 2a (22/12, mw_drum_styles.cpp) : 22 styles A / B / Fill (drum_styles.h)
    QComboBox* drumsStyle = nullptr;
    QList<QPushButton*> drumsVariantButtons;
    QLabel* drumsBpmHint = nullptr;
    struct DrumTrial { std::string base; std::array<int, 3> places { -1, -1, -1 }; std::array<seq::Pattern, 3> patterns; };
    std::vector<DrumTrial> drumTrials { std::vector<DrumTrial> ((size_t) session::kGroups) };   // dernier style charge, par groupe (1a)
    struct DrumTrash { int group, slot; std::string name; seq::Pattern pattern; int next; std::string nextName; };
    std::vector<DrumTrash> drumTrash;                // essais a retirer quand le nouveau style est parti
    int drumsShownKey = -1;
    bool drumsStyleList = false;                     // Maschine : 8 STYLE, la liste est a l'ecran droit
    int drumsStyleSel = 0;
    QWidget* buildDrumStyles();
    void drumsStylesRefresh();
    void drumsStylesTick();
    void drumsForgetTrials();                        // autre projet
    int drumsShownPattern() const;
    std::string drumsBase (int* variant = nullptr) const;
    int drumsVariantSlot (const std::string& base, int variant) const;   // -1 : absent
    void drumsChoose (int slot);
    void drumsVariant (int variant, bool loop = false);   // 0 A, 1 B, 2 Fill (en lecture : une fois ; loop : Shift, en boucle)
    bool drumsOnce() const;                          // Drums 2b : un Fill joue une fois dans ce groupe
    bool drumTrialIntact (int g, int k) const;
    void drumsLoadStyle (int index);
    // Drums 3 (mw_drum_files.cpp) : les rythmes .fzdrum du dossier Drum Patterns, dans la liste apres les styles
    std::vector<drumfile::Rhythm> ownDrums;
    struct StyleInfo { std::string name; int bpm = 120, meter = 0, bars = 1; bool swung = false, own = false; };
    int drumsStyleCount() const;
    StyleInfo drumsStyleInfo (int index) const;
    int drumsFindStyle (const std::string& base) const;   // -1 : ni un style, ni un rythme du dossier
    void drumsReadOwn();                             // relit le dossier
    seq::Pattern drumsMakeStyle (int index, int variant, QStringList* absent) const;   // length 0 : pas cette partie
    void exportDrumPattern();
    QString exportDrumPatternTo (const QString& path);   // "" : fait ; sinon l'erreur
    void importDrumPattern();
    bool importDrumPatternFrom (const QString& path);
    void exportDrumMidi();
    QStringList exportDrumMidiTo (const QString& path, bool all, QString& error);   // fichiers ecrits
    void importDrumMidi (const midi::File& file, const QString& name);
    QStringList drumsLineNames() const;              // role, sinon nom du son
    static QString kitsDir();                        // Settings > General > Kits Folder (Music/Fuzzy Kits)
    static QString drumsDir();                       // Drum Patterns Folder (Music/Fuzzy Drums)
    static QString folderShown (const QString& folder);
    bool folderReady (const QString& folder, const QString& title);   // cree, ou previent (disque absent)
    QString groupStartDir() const;                   // Groups Folder, puis le dernier utilise
    QString sessionGroupDir;
    void drumsEmptyTrash();
    bool drumsStyleButton (const QString& name);
    // Drums 2c1 (22/12, mw_drum_roles.cpp) : roles.txt du kit (« 13 Shaker ») ; gardes dans le projet, par groupe
    static QStringList drumsReadRoles (const QString& folder);   // vide : pas de fichier (roles fixes)
    QString drumsRole (int pad) const;               // role du pad dans le groupe choisi (vide : le kit n'en dit rien)
    QStringList drumsRoles (int group) const;        // Drums 3 : les 16 roles du groupe
    static QStringList fixedRoles();
    void syncDrumNotes();                            // roles -> notes MIDI de batterie (EngineLink)
    std::array<QStringList, session::kGroups> drumNotesOf;
    bool drumNotesKnown = false;
    int drumsPadOf (int role) const;                 // le pad qui tient ce role fixe (1 Kick...) ; 0 : aucun
    QString drumsKitFolder (int group) const;        // dossier d'ou viennent les sons du groupe
    void drumsEditRoles();                           // ouvre (ou cree) roles.txt
    void drumsRolesChanged();                        // fichier enregistre : tous les groupes de ce kit suivent
    class QFileSystemWatcher* rolesWatcher = nullptr;
    // Drums 2c2 (mw_drum_kits.cpp) : le groupe choisi devient un kit : sons numerotes, roles.txt, kit.json (reglages)
    void exportKit();
    void deleteKit();                                // 22/12 : un kit de Music/Fuzzy Kits a la corbeille (confirmation)
    static QStringList ownKits();                    // les kits de Music/Fuzzy Kits seulement
    static QString kitSettingsError (const QString& folder);   // kit.json illisible : ou (vide : bon, ou absent)
    class QSplitter* songSplit = nullptr;            // vue Song : liste des scenes | timeline
    static QString kitName (const QString& text);    // nom de dossier permis partout
    QString exportKitTo (const QString& base, const QString& name, QStringList& skipped, QString& error, bool drumRoles = false);   // drumRoles (T1) : les roles, meme si Drums Roles est eteint   // dossier cree, "" si echec
    static QJsonObject kitSettings (const QString& folder);   // pad (« 1 ») -> reglages ; vide : kit sans kit.json
    void applyKitSettings (int group, const QJsonObject& now, const QJsonObject& before);
    QString rolesFolder;
    void paintDrumStyles (fuzzy::control::Canvas& c, const QColor& acc) const;
    bool drumsModeButton (const QString& name);
    void paintDrumsLights (fuzzy::control::Mk3Lights& l) const;
    void paintDrumsHalf (fuzzy::control::Canvas& c, const QColor& acc, int half) const;
    class QStackedWidget* rollStack = nullptr;       // Roll / Steps / Tracker
    TrackerView* activeTracker() const;              // Tracker visible (onglet ou Piano Roll)
    bool stepsKey (QKeyEvent* e);
    QDockWidget* trackerDock = nullptr;
    QPushButton* trackerEditButton = nullptr;
    QSpinBox* trackerStep = nullptr;
    QSpinBox* trackerLength = nullptr;
    QSpinBox* rollLength = nullptr;                  // Piano Roll : longueur du pattern               // Tracker : longueur (relie a celle de Pattern)
    QString typedDigits;                             // chiffres tapes (velocite / longueur)
    int lastTrackerNote = -1;
    bool patternShown() const;                       // le panneau Pattern est-il visible ?
    bool rollShown() const;                          // et le Piano Roll ?
    QSpinBox* lengthBox = nullptr;
    QPushButton* metroButton = nullptr;
    QPushButton* keysButton = nullptr;               // jeu au clavier de l'ordinateur : marche / arret
    QSpinBox* bpmBox = nullptr;
    QSlider* metroVolume = nullptr;
    QLabel* beatLabel = nullptr;
    // lot 5 (09/12) : vue Status supprimee ; etat du moteur dans Preferences > Audio, etat de la
    // Maschine dans Preferences > Hardware (labels vivants seulement quand la boite est ouverte)
    QPointer<QLabel> engineLabel, maschineLabel;
    QPointer<QPushButton> maschineButton;
    QString engineText, maschineText;
    void setEngineText (const QString& text);
    void setMaschineText (const QString& text);
    void refreshMaschineButton();
    QLabel* statsLabel = nullptr;
    int exportLate = 0;                              // D1 : retard du disque au debut de l'export
    QPushButton* allMuteButton = nullptr;
    std::pair<bool, bool> sentAllMute { false, false };   // allume, MIDI externe compris
    QPushButton* panicButton = nullptr;              // V6y10
    QComboBox* layoutBox = nullptr;
    QLabel* octaveLabel = nullptr;

    std::array<std::atomic<int>, 17> padGroup {};    // groupe de la frappe : la fin de note y va
    std::array<std::atomic<int>, 17> padSent {};     // note envoyee au moteur (pitch compris)
    struct LiveNote { int sound, sent, group; };
    QHash<int, LiveNote> liveNotes;                  // clavier : note jouee -> ce qui a ete envoye
    QMap<int, LiveNote> spKeys;                      // Loop SP au clavier : (son x 128 + note) -> note en boucle
    QHash<int, int> keyNotes;                        // touche tenue -> note (clavier de l'ordinateur)
    // Enregistrement en cours (REC + lecture) : la duree est donnee au relachement
    struct RecNote { seq::Sequencer::Written where; std::chrono::steady_clock::time_point start; bool active = false; };
    std::atomic<bool> recArmed { false };
    std::atomic<bool> recReplace { false };          // C2 : une note jouee remplace celles d'avant ; false : elle s'ajoute (choix 1a)
    static constexpr int kSameChordMs = 35;          // C2 : deux touches plus proches que cela : le meme accord
    seq::Sequencer::Written repeatWrote;             // derniere note enregistree par le Repeat (sous recLock)
    void recMenu (QMenu& menu);                      // clic droit sur REC
    void chordFull();                                // « CHORD FULL » (depuis n'importe quelle tache)
    std::mutex recLock;                              // pads (tache de la Maschine) et interface
    std::array<RecNote, 17> padRec {};
    QHash<int, RecNote> noteRec;                     // note du clavier -> case ecrite
    void recordStart (RecNote& slot, int track, int note, int velocity);

    // Annuler / refaire : le pattern d'un groupe tel qu'il etait avant chaque modification
    // Un pas d'annulation : un pattern, et / ou des sons (copier, deplacer, charger...) et des groupes
    struct GroupSave { int group; seq::GroupPatterns patterns; int volume; QString label; session::State::GroupPads pads;
                       std::array<int, session::State::kBuses> sends {}; };   // tous ses patterns ; BUS1 : ses envois
    struct UndoStep
    {
        int group = -1;                              // pattern d'un groupe (-1 = aucun)
        int patternIndex = 0;                        // lequel de ses patterns
        seq::Pattern pattern;
        std::vector<std::pair<int, SoundCopy>> sounds;   // index groupe * 16 + pad - 1
        std::vector<GroupSave> groups;               // groupes entiers (pattern + volume)
        bool hasScenes = false;                      // les 64 scenes (gestionnaire de patterns)
        std::vector<seq::Scene> scenes;
        std::vector<seq::SongSlot> songs;            // les songs (avec les scenes)
        int songIndex = 0;
        // V6e : un bloc du Multi (rognage) : piste, place, fichier (pour verifier), debut, entree, duree
        struct ClipPlace { int track = -1, index = -1; QString file; double start = 0, fileIn = 0, keep = 0, fadeIn = 0, fadeOut = 0;
                           double bpm = 0, tempo = 0; };   // T2 : tempo du bloc ; tempo du projet quand start a ete pris
        ClipPlace clip;
        std::vector<ClipPlace> clips;                // MA1 : le meme fondu sur plusieurs pistes
        std::vector<std::pair<int, FxChainCopy>> fxRows;   // MA1 : les effets de plusieurs pistes
        int trackFrom = -1, trackTo = -1;            // V6l : piste du Multi deplacee de from a to
        // F2 : volume et pan d'une piste audio
        struct TrackMix { int track = -1, volume = 100, pan = 64; session::BusSends sends {}; };   // BUS2 : + envois
        TrackMix mix;
        // BUS1 : tous les envois, et le volume, le pan et le nom des 4 bus (sans M et S)
        struct BusMix
        {
            bool has = false;
            std::array<QString, session::State::kBuses> name {};
            std::array<int, session::State::kBuses> volume {}, pan {};
            int audio = 100;                         // AV1 : volume general des pistes audio
            std::array<std::array<int, session::State::kBuses>, session::kGroups> sends {};
            std::array<session::BusSends, session::kGroups * 16> soundSends {};   // BUS2
            bool operator== (const BusMix&) const = default;
        };
        BusMix bus;
        // V6m : tout le Multi (pistes, blocs, et effets des 16 premieres pistes) avant un ajout de piste
        // ou un depot de fichiers : l'annulation remet cette photo
        bool hasMulti = false;
        double multiBpm = 120;                       // T2 : tempo du projet a ce moment-la
        QVector<session::MultiTrack> multi;
        std::vector<std::array<QString, session::State::kFxSlots>> multiFxPath;
        std::vector<std::array<QString, session::State::kFxSlots>> multiFxParams;   // B1 : liens PARAMS
        std::vector<std::array<bool, session::State::kFxSlots>> multiFxBypass;
        std::vector<bool> multiFxOff;
        // V6x : les effets d'une voie du mixeur (Add, Replace, Remove, Paste) ; ou un deplacement
        // (fxMoveFrom -> fxMoveTo, refait a l'envers sans recharger le plugin)
        int fxChain = -1;
        std::array<QString, session::State::kFxSlots> fxPath;
        std::array<bool, session::State::kFxSlots> fxBypass {};
        std::array<QString, session::State::kFxSlots> fxParams {};   // V6z1
        bool fxOff = false;
        int fxMoveFrom = -1, fxMoveTo = -1;
        // T1 : Transpose Notes : le decalage a faire pour revenir, et la tonalite des groupes
        seq::NoteShift shift;
        std::array<session::State::GroupKey, session::kGroups> keys {};
        QList<FileSwap> files;                       // D3 : fichiers a rendre a chaque bloc et a chaque pad
        QString label;
    };
    // BUS1 (mw_buses.cpp)
    void connectBuses();
    void syncBuses (bool all = false);               // au moteur : seulement ce qui change
    void renameBus (int bus);
    UndoStep::BusMix busMixNow() const;
    void busBegin();                                 // debut d'un geste (Cmd+Z) ; busEnd : une etape s'il a change quelque chose
    void busEnd (const QString& what);
    UndoStep::BusMix busBefore;
    std::array<std::array<int, session::State::kBuses>, session::kGroups> sentSends {};
    std::array<session::BusSends, session::kGroups * 16> sentSoundSends {};   // BUS2
    std::array<session::BusSends, session::State::kMultiFxTracks> sentTrackSends {};
    void openTrackSends (int track, const QPoint& at);   // petite fenetre : les 4 envois d'une piste audio
    QPointer<class SendPanel> sendPanel;
    QPushButton* soundBusesButton = nullptr;         // BUS2a : « Buses » dans Mix Sounds ; busesAction : dans le menu View
    QPointer<QAction> busesAction;
    std::array<std::array<int, 4>, session::State::kBuses> sentBuses { { { 0, 0, 100, 64 }, { 0, 0, 100, 64 }, { 0, 0, 100, 64 }, { 0, 0, 100, 64 } } };   // mute, solo, volume, pan
    UndoStep::TrackMix mixBefore;                    // F2 : avant le geste en cours
    void rememberFx (int chain, const QString& label, int moveFrom = -1, int moveTo = -1);   // V6x
    void rememberClip (int track, int index, const QString& label);   // V6e : avant de rogner un bloc
    void restoreMulti (const UndoStep& step);        // V6m : remet une photo du Multi
    void rememberPatterns (int group, const QString& label);   // tous les patterns du groupe + les scenes
    // T1 (25/12, mw_transpose.cpp) : Transpose Notes : tous les patterns des groupes choisis
    void openTranspose (const QList<int>& groups);
    int transposeGroups (const struct TransposePlan& plan);   // nombre de notes (0 : impossible, rien n'a change)
    void notesShifted();
    void openPatternManager();                       // Pattern > List : la liste du groupe
    void openSceneList();                            // Scenes > List : les scenes et leurs patterns
    class PaletteView* palette = nullptr;            // Scenes > Palette : carres a glisser
    QDialog* sceneListDialog = nullptr;
    std::function<void()> sceneListRefresh;
    std::function<void()> patternManagerRefresh;     // la fenetre ouverte suit les changements
    QDialog* patternManagerDialog = nullptr;
    void rememberSounds (const std::vector<std::pair<int, int>>& pads, const std::vector<int>& groups = {}, const QString& label = {});
    UndoStep capture (const UndoStep& like) const;   // l'etat actuel des memes elements (pour refaire)
    std::mutex undoLock;                             // l'enregistrement vient aussi de la Maschine
    std::vector<UndoStep> undoStack, redoStack;
    std::array<std::atomic<bool>, 16> takeSaved {};  // une prise REC = une seule annulation par groupe
    void remember (int group);
    void undo (bool redoIt);
    void clearHistory();
    // Copier / coller : notes relatives a la premiere ligne copiee
    struct Clip { int row, track; seq::Cell cell; };
    std::vector<Clip> clipboard;
    // V6q : notes copiees dans le Piano Roll (ligne depuis la 1re, note, et la case : duree, force, decalage)
    struct RollNote { int row, pitch; seq::Cell cell; };
    std::vector<RollNote> rollClipboard;
    QPushButton* rollSnapButton = nullptr;           // V6q1 : bouton Snap du Piano Roll
    bool rollClipLast = false;                       // la derniere copie vient du Piano Roll
    bool copyRollNotes (bool cut);
    void pasteRollNotes();
    void copySelection (bool cut, bool withFx = false);   // V6d : withFx = les effets suivent
    void paste();
    void selectAll();
    // V6y10 : pads au clavier : seulement apres un clic sur un pad (un clic ailleurs rend les fleches
    // et Ctrl / Cmd + A aux autres vues) ; pas en KEYBOARD / CHORDS (les pads y sont des notes)
    bool padKeys = false;
    bool padKeysOn() const;
    bool padsKey (QKeyEvent* e);
    // RC4b2 : PC KEYS « Notes / Pads » : les 16 pads avec le clavier de l'ordinateur (mw_pc_pads.cpp)
    bool pcPads = false;
    std::array<bool, 17> pcPadDown {};               // pads tenus par une touche
    bool pcPadsOn() const;
    int padOfPcKey (const QKeyEvent* e) const;       // 0 = pas un pad
    void pcPad (int pad, bool down);
    void releasePcPads();
    void setPcPads (bool on);
    void updatePcPadLabels();                        // lettres sur les pads de l'ecran
    QComboBox* makePcModeBox();
    double bpmWheel = 0, swingWheel = 0;             // RC4b2 : Cmd + molette (reste du touchpad)
    QString fxFileName (int chain) const;            // RC4b2 : « A-05 », « MULTI-01 » (fichiers FX-...)
    QString howToText() const;                       // Help > How To (mw_help.cpp)
    void showHowTo();
    // V6w3 : Select All d'une vue precise : Patterns / Tracker (toutes les pistes), Steps / Track
    // (le son choisi), Roll ; Auto = la vue affichee (Ctrl / Cmd + A)
    enum class SelectIn { Auto, Grid, Sound, Roll };
    void selectAllIn (SelectIn where);
    bool rollGridShown() const;                      // V6w3 : Piano Roll en Steps ou Track, visible
    bool noteGridShown() const;                      // V6w3 : Patterns, Tracker, Steps ou Track visible
    QPushButton* makeSelectAllButton (SelectIn where);   // V6w3 : le bouton « Select All » d'une barre
    // V6w3 : Length : les changements qui se suivent = une seule annulation
    qint64 lengthUndoAt = 0;
    int lengthUndoGroup = -1, lengthUndoPattern = -1;
    size_t lengthUndoDepth = 0;
    int lengthUndoMs = 1500;
    QAction* undoAction = nullptr;                   // V6w3 : Ctrl + Z meme dans une case Length
    QAction* redoAction = nullptr;
    bool lengthBoxFocused() const;
    void doublePattern();
    void showPatternState();                         // longueur et vue apres un changement

    // Mute / solo (groupes et sons) ; MUTE / SOLO tenus sur la Maschine
    std::atomic<bool> muteHeld { false }, soloHeld { false };
    void toggleGroup (int group, bool solo);
    void toggleSound (int group, int sound, bool solo);
    void refreshMuteSolo();                          // pads, pattern, mixeur, groupes, Maschine
    QString sampleStartDir (const char* lastKey) const;   // lot 2b : dossier de depart de la boite des samples
    QString sessionSampleDir;                        // lot 2b : dernier dossier de samples de cette session
    bool nothingToPlay() const;                      // lot 2b : rien a jouer (pattern, Song, Multi) et Record coupe
    // E1 (24/12) : vue Song, PLAY SONG eteint : Play joue en boucle la scene du bloc choisi (choix 1a : un clic pendant la
    // lecture ne change rien, il compte pour le prochain Play)
    bool songBlockPicked = false;                    // un bloc choisi depuis le dernier pattern ou la derniere scene
    bool songCursorPlaced = false;                   // curseur pose sans PLAY SONG : il servira quand on l'allumera
    void playPickedBlock();
    bool refusePlay();                               // lot 2b : message « Select something to play » ; vrai = refuse
    void syncSoundVolumes();                         // 08/12 : volume des sons -> moteur (option B)
    std::array<int, 256> sentSoundVolume = [] { std::array<int, 256> a {}; a.fill (1000); return a; }();   // 16 groupes x 16 sons
    bool soundVolumeEngineUp = false;
    void repaintDockSoon();                          // 08/12 : trait noir apres un panneau redimensionne
    bool dockRepaintQueued = false;

    QPushButton* padsUnmute = nullptr;               // « Unmute all » / « Unsolo all »
    QPushButton* padsUnsolo = nullptr;
    class QCheckBox* multiFreeRun = nullptr;         // F1 : aussi sur la ligne AUDIO de Songs
    // AH1 : hauteur de toutes les pistes audio
    void fitTrackHeights (int height);
    QPushButton* multiShortest = nullptr;
    QPushButton* multiTallest = nullptr;
    QList<int> heightsBefore;                        // celles qu'il avait reglees
    QString heightsProject;
    QPushButton* multiUnmute = nullptr;              // V6i1 : A/M et A/S des pistes du Multi
    QPushButton* multiUnsolo = nullptr;
    void clearMultiMuteSolo (bool solo);             // V6i1 : toutes les pistes du Multi (mute ou solo)
    QPushButton* mixUnmute = nullptr;
    QPushButton* mixUnsolo = nullptr;
    QWidget* muteSoloRow (QPushButton*& unmute, QPushButton*& unsolo, bool groups, bool vertical = false,
                          QWidget* above = nullptr);
    // Bouton « Plugin » : ouvre la fenetre du plugin charge sur le son choisi (vues Pads, Sound, Keyboard)
    std::array<QPushButton*, 3> pluginButtons {};
    QPushButton* pluginSyncButton = nullptr;         // P2 : bouton Sync (panneau du son)
    QPushButton* makeSyncButton();
    void setPluginSync (const QStringList& files, bool on);
    QPushButton* makePluginButton (int slot, bool compact);
    void refreshPluginButtons();

    // Samples des pads (envoyes au moteur ; ce qui a deja ete envoye, pour n'envoyer que les changements)
    std::array<QString, session::kGroups * 16> sentSamples;
    std::array<bool, session::kGroups * 16> sentSyncOff {};   // P2
    std::array<QString, session::kGroups * 16> sentLoops;   // « mode;debut;fin » deja envoye
    void editSound (int pad);                        // ED1 (mw_sound_edit.cpp), avant : editLoop
    // ED3 : un bloc audio. OK pendant la lecture : le bloc change au prochain Stop
    void editClip (int track, int index);
    std::function<QString()> trialNames();
    struct ClipEdit { int track = -1, index = -1; QString from; session::SoundEdit edit; bool others = false; QString project; int batch = 0; };   // meme batch (ED3b) : un seul Cmd+Z. edit.file : le nouveau fichier
    std::vector<ClipEdit> clipEdits;
    void applyClipEdits();
    void addStretchAll (QMenu& menu);
    void openStretchAll();                           // ED3b (mw_stretch_all.cpp) : tous les blocs au tempo du projet
    bool playClipAlone (int track, int slot, const session::Clip& like);   // a l'arret : ce son, sur sa piste (slot -1 : fini)
    int clipAlone = -1;                              // la piste ecoutee
    QString keepRendered (const QString& rendered, const QString& original, bool* wrote = nullptr);   // le WAV d'essai va dans le dossier du projet ("" : rate)
    static bool sameContent (const QString& a, const QString& b);
    bool soundEditPlace (QWidget* parent);           // projet jamais enregistre : le demander d'abord
    std::unique_ptr<QTemporaryDir> soundEditTrials;  // les WAV d'essai de la derniere fenetre
    void openGenerate();                             // remplissage aleatoire du son choisi
    void openHumanize();                             // V6y2 : HUMANIZE (fenetre, puis humanizeVelocity)
    int humanizeVelocity (int amount, int timing = 0);   // V6y2 : velocite +- amount ; E2c : decalage +- timing (1/24 de ligne) ; renvoie le nombre de notes
    std::mt19937 humanizeRng { std::random_device {}() };
    void importMidi (const QString& path, int sound);   // fichier .mid -> pattern du groupe
    void addNoteAtCursor (bool advance = true);      // Entree / appui molette : la note du son choisi (lot 2a : clic, sans avancer)
    void quickVariation();                           // VARIATION : nouveau tirage, derniers reglages
    void cyclePlayMode();                            // SAMPLING : One-shot -> Gate -> Loop
    void toast (const QString& text);                // message 2 s (ecran droit de la Maschine + barre d'etat)
    QString toastText;
    qint64 toastUntil = 0;
    std::optional<GenerateSettings> lastGenerate;   // derniers reglages de Generate
    void setPadSample (int group, int sound, const QString& path, bool undoable = true);
    void syncSamples (bool all = false);
    void refreshInstruments();                       // V6s1b : hasInstrument (instrument ou MIDI OUT)
    void loadSampleDialog (int pad);
    // V6y11 : kits du pilote (un dossier = jusqu'a 16 fichiers audio, par ordre de nom)
    static QStringList kitFiles (const QString& folder);
    static QStringList kitOrder (const QString& folder);   // Drums 3 : « pads » de kit.json, 16 noms de fichiers ; vide : absent
    void movePads (int group, const std::array<int, 16>& to);   // sons et notes de tous les patterns : pad p -> to[p - 1]
    static QStringList kitPads (const QString& folder);   // Drums 2c1 : le fichier de chaque pad (« 04 Open HH » : pad 4)
    static QString bundledKitsDir();                 // RC1 : kits ranges dans l'appli
    static QString stableKit (const QString& folder);
    static QStringList listKits();                   // dossiers : prototypes/kits, puis ~/Music/Fuzzy Kits
    // V6y13 : couleur des pads (clic droit > Pad Color) ; couleur non valide = celle du groupe
    void fillColorMenu (QMenu* menu, const QList<int>& targets);
    void setPadColors (int group, const QList<int>& targets, const QColor& c);
    void fillKitMenu (QMenu* menu);
    void loadKit (const QString& folder);            // sur les 16 pads du groupe choisi
    QString padName (int group, int sound) const;
    static constexpr int kSoundLabelMax = 16;        // V6r
    void renameSound (int group, int pad);           // V6r : « Rename Sound... »    // nom du fichier, sinon nom du son
    void recordEnd (RecNote& slot);

    int beatShown = -1;
    bool tapTurned = false;
};
