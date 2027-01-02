// Fuzzy Quick Audio Editor — la fenetre (AE1, maquette du 29/12/2026) : outils, reglages, forme d'onde, etat. Licence : GPLv3.
#pragma once
#include "audio.h"
#include "job.h"
#include "project_file.h"
#include "rescue.h"
#include "mixer_view.h"
#include "fx_panel.h"
#include "plugin_dock.h"
#include "plugin_panel.h"
#include "tempo_panel.h"
#include "wave_view.h"
#include "../../daw-pulses/src/system_stats.h"

#include <fuzzy/look.h>

#include <QElapsedTimer>
#include <QMainWindow>

#include <map>
#include <set>

class ExportDialog;
class QAction;
class QActionGroup;
class QButtonGroup;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QMenu;
class QProgressBar;
class QPushButton;
class QSlider;
class QScrollBar;
class QStackedWidget;
class QTimer;

class EditorWindow : public QMainWindow
{
    Q_OBJECT
public:
    EditorWindow();
    ~EditorWindow() override;

    void openFile (const QString&);                   // un son ou un projet ; demande d'abord, si des modifications ne sont pas a l'abri
    bool hasSound() const { return ! history.empty(); }
    const edit::Song& song() const { return history[now].song; }
    const edit::Sound& sound() const { return song().tracks[(size_t) active].sound; }                  // celui de la piste choisie
    // AE4b1 : les pistes
    int track() const { return active; }
    void chooseTrack (int);                           // elle est parmi celles choisies ensemble : elles le restent ; sinon, elle seule
    void pickTrack (int, Qt::KeyboardModifiers);      // AE5b : un clic sur un nom ; Cmd : ajoute ou retire ; Shift : jusque-la
    bool several() const { return hasSound() && song().mixing && ! everywhere() && picked.size() > 1; }
    std::vector<size_t> targets() const;              // les pistes sur lesquelles agit un outil
    void copyEffects();                               // ceux de la piste choisie, sur les autres choisies ; 6a : ils remplacent les leurs
    // AE6a : les plugins
    PluginPicker* picker = nullptr;
    void addPlugin (const plugins::Info&);
    void pluginSettings();
    void pluginTick();
    void freshen();                                   // leurs reglages du moment, dans le montage ; une etape d'Undo si on y a touche (AE6b)
    void useTwin (int effect);                        // l'autre format
    void withPlugins (std::function<void()> then);    // avant un export : attend ceux qui s'ouvrent, previent pour les absents
    std::function<bool (PluginDialog&)> runPlugins;   // (remplace par les tests)
    void addTrack();
    void removeTrack();
    void aim (bool tracks);                           // AE7a1 : Backspace supprime les pistes choisies, et non le son choisi
    bool aimsAtTracks() const { return aimed; }
    void eraseTracks();                               // demande d'abord, s'il y a du son dessus (2b)
    QMenu* recentMenu = nullptr;                      // File > Open Recent
    void fillRecent();
    QPushButton* mixerButton = nullptr;               // a cote de « + Track » et « All Tracks »
    void renameTrack();
    void copyTrack();
    void moveTrack (int by);
    bool everywhere() const;                          // « All Tracks »
    // AE4c : les effets, le tempo
    enum Fx { noFx, trackFx, masterFx, busFx };
    void showFx (Fx, int bus = 0);
    int fxChain() const { return fxOpen == noFx ? -2 : fxOpen == masterFx ? -1 : fxOpen == busFx ? -10 - fxBus : active; }                 // comme FxPanel::show_
    // AE7b : les bus et les sorties
    void tellMixer();                                 // ce que les voies montrent
    void renameBus (int);
    void outMenu (QMenu&, int now, const std::function<void (int)>& set);                // Master, 3-4 only, Master + 3-4...
    void mainOutMenu (QMenu&);
    void setMainOut (int first);
    MixerPanel::OutName outName (int out, bool master);
    QString lostOutputs();                            // des pistes vont vers des sorties que la carte n'a pas
    Fx fxShown() const { return fxOpen; }
    // AE7a : la vue Mixer, a la place des ondes ou dans sa fenetre
    MixerPanel* mixer = nullptr;
    QWidget *mixerWindow = nullptr, *waves = nullptr, *tools = nullptr;
    void showMixer (bool);
    void detachMixer (bool);                          // retenu pour la prochaine fois
    bool mixerShown() const { return mixerOn && hasSound() && song().mixing; }
    double tempo() const { return hasSound() ? song().tempo : blankTempo; }
    int time() const { return hasSound() ? song().time : blankTime; }
    void setTempo (double bpm, int time);
    const ClickSettings& clickSettings() const { return clickOf; }
    void setClick (const ClickSettings&);
    QLabel* countText() const { return countLabel; }
    void arm (int track, bool);
    int armedTrack() const { return armed; }
    void setMix (const QString& label, const std::function<void (edit::Song&)>&);       // volume, pan, Mute, Solo : sans couper la lecture
    bool unsaved() const { return hasSound() && (history[now].id != savedId || pluginsTurned); }     // ni dans le projet, ni (sans projet) exporte
    const QString& project() const { return projectFolder; }           // "" : pas encore de projet

    void saveProject (std::function<void()> then = {});                 // Cmd + S ; demande ou, la premiere fois
    void saveProjectAs (std::function<void()> then = {});
    void addMarker();
    void insertFiles (const QStringList&, edit::Frames at, int track = -1);              // AE2b : chacun devient une partie a son nom
    void openFiles (const QStringList&);              // AE5b : Open avec plusieurs fichiers
    void openHere (int lane, edit::Frames at);        // choisir un son, et le poser la
    void insertTracks (QStringList files, edit::Frames at, int onto = -1, bool fresh = false);              // AE4f : chacun sa piste, neuve ; ouvre un montage si rien n'est ouvert
    void paste();

    enum Panel { none, fadeIn, fadeOut, normalize, volume };
    void openPanel (Panel);
    void closePanel();
    void applyPanel();
    Panel panel() const { return shown; }

    void exportSound (std::function<void()> then = {});
    void exportWith (int part, std::function<void()> then);             // part : elle seule cochee ; -1 : tout le son
    struct Out { QString file; edit::Frames a = 0, b = 0; QString title; int track = 0; int only = -1; bool tail = false; int bus = -1; };        // titre et piste : une partie
    void startExport (std::vector<Out>, audio::Format, bool everything, std::function<void()> then = {});
    void restore (const QString& folder);
    void togglePlay();
    // AE4a : une prise, ecrite au curseur, qui devient la partie « Take N »
    void toggleRecord();
    void startRecording();
    void finishRecording (const QString& why = {});
    bool recording() const { return player.recording(); }
    const QString& messageNow() const { return message; }
    void audioSettings();
    fuzzy::theme::Choice themeChoice() const { return theme; }
    void setTheme (fuzzy::theme::Choice);             // View > Theme : tout de suite, et retenu
    void hearPanel();                                 // Listen : le fondu de fin, 2 s avant qu'il commence
    void stopPlaying();

    // Les questions, remplacees par les tests : rend le numero du bouton (-1 : ferme)
    std::function<int (const QString& title, const QString& text, const QStringList& buttons)> ask;
    std::function<bool (ExportDialog&)> runExport;
    std::function<QString (const QString& title, const QString& now)> askName;          // nul : annule
    std::function<QStringList (const QString& title, bool projects)> askSounds;             // ouvrir, un ou plusieurs
    std::function<QString (const QString& proposed)> askProject;       // ou enregistrer
    std::function<QString (const QString& lost)> askSound;              // retrouver un son

    struct Actions
    {
        QAction *open, *save, *saveAs, *marker, *exportIt, *undo, *redo, *cut, *copy, *paste, *del, *trim, *split, *duplicate, *silence, *reverse, *fadeIn, *fadeOut, *normalize, *volume, *channels, *mono, *left, *right, *swap, *stereo,
                *play, *record, *monitor, *start, *loop, *all, *none, *zoomIn, *zoomOut, *zoomSelection, *showAll, *apply, *move, *range, *shortTracks, *tallTracks,
                *addTrack, *importTrack, *removeTrack, *renameTrack, *copyTrack, *trackUp, *trackDown, *allTracks, *fx, *click, *copyFx, *plugins, *mixer;
    } act {};
    WaveView* wave = nullptr;
    OverviewBar* overview = nullptr;
    QStackedWidget* pages = nullptr;
    TrackHeads* heads = nullptr;
    MasterStrip* master = nullptr;
    FxPanel* fxPanel = nullptr;
    TempoPanel* tempoPanel = nullptr;
    QPushButton *tempoButton = nullptr, *fxButton = nullptr;
    QActionGroup* themeActions = nullptr;
    QSlider *zoomH = nullptr, *zoomV = nullptr;       // AE5a : largeur, hauteur des pistes
    QWidget *heightBox = nullptr, *acrossRow = nullptr;
    QScrollBar* across = nullptr;                     // le temps, sous les pistes
    void setMouse (WaveView::Mode);
    QScrollBar* down = nullptr;                       // trop de pistes pour la fenetre
    QWidget *strip = nullptr, *banner = nullptr;
    QDoubleSpinBox *seconds = nullptr, *decibels = nullptr, *lufs = nullptr, *gain = nullptr;
    QSlider* pan = nullptr;
    QButtonGroup* ways = nullptr;                     // Normalize : 0 Peak, 1 Loudness
    QButtonGroup* curves = nullptr;
    QLabel *title = nullptr, *details = nullptr, *clock = nullptr, *stripName = nullptr, *measureText = nullptr, *fadeWhere = nullptr, *panText = nullptr, *afterText = nullptr, *selectionText = nullptr, *status = nullptr, *load = nullptr;
    QPushButton *listen = nullptr, *applyButton = nullptr, *outputButton = nullptr, *newTrack = nullptr;
    QProgressBar* bar = nullptr;
    audio::Player player;
    Job job;
    Rescue rescue;

signals:
    void themeChanged();                              // pour ce qui est dessine d'avance : les icones

protected:
    void closeEvent (QCloseEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;    // double-clic sur Pan : au centre

private:
    plugins::Search pluginSearch;
    bool pluginsTurned = false;                       // un reglage a bouge dans un plugin, pas encore dans l'historique
    QTimer* turnTimer = nullptr;                      // 1a : une seconde sans bouger
    QElapsedTimer turning;
    void pluginTurned();
    void bringBack (size_t to);                       // leurs reglages suivent l'historique
    void pluginRules();
    void addEffect (const QString& label, const std::function<edit::Effect (int id)>&);
    std::string windowTitle_ (int effect) const;
    struct State { edit::Song song; int track = 0, cut = 0;             // cut : change avec les sons, pas avec les volumes
                   edit::Frames a = 0, b = 0, cursor = 0; QString label; int id = 0;
                   std::set<int> turned; };           // AE6b : les plugins dont cette etape a change les reglages
    void build();
    void wearTheme();
    fuzzy::theme::Choice theme = fuzzy::theme::Choice::dark;
    void buildActions();
    QWidget* buildTop();
    QWidget* buildTools();
    QWidget* buildStrip();
    QWidget* buildEmpty();
    QWidget* buildSound();
    QWidget* buildStatus();
    QPushButton* button (QAction*, const QString& text = {});
    void fillEmpty();

    void leave (std::function<void()> then);          // des modifications pas a l'abri ? enregistrer, exporter, abandonner, ou rester
    void load_ (const QString&);
    void loadProject (const QString& folder);
    void writeProject (const QString& folder, bool fresh, std::function<void()> then);
    void begin (const edit::Song&, const QString& name, int edits, const QString& project = {});
    void changeSong (const QString& label, const std::function<void (edit::Song&)>&);
    void change (const QString& label, const std::function<void (edit::Sound&)>&);       // sans toucher a la selection ni au curseur
    void partMenu (int part, edit::Frames split, QPoint);
    void markerMenu (int marker, QPoint);
    void renamePart (int);
    void renameMarker (int);
    void exportPart (int);

    QString baseName() const;
    void commit (const QString& label, edit::Song, edit::Frames a, edit::Frames b, edit::Frames cursor);
    void commit (const QString& label, edit::Sound, edit::Frames a, edit::Frames b, edit::Frames cursor);       // la piste choisie
    void trackMenu (QPoint);
    void linkHead (TrackHead*, int);
    void go (size_t);                                 // Undo, Redo
    void refresh();                                   // boutons et textes
    void showSound();
    void selectionChanged();
    void updatePanel();
    void measure();
    bool measures() const { return shown == normalize || shown == volume; }
    void pasteNow();
    struct Loaded;
    void loadSounds (const QStringList& files, int room, std::function<void (const Loaded&)> done, bool fresh = false);
    bool aimed = false;
    std::set<int> picked;                             // par numero (id) ; vide, ou deux au moins
    int pickAnchor = 0;
    std::pair<edit::Frames, edit::Frames> rangeOf (size_t track) const;
    void changeEach (const QString& label, const std::function<void (edit::Sound&)>&);                // chaque piste choisie
    void emptyMenu (int lane, edit::Frames at, QPoint where);
    void sayLoaded (const Loaded&);
    void tick();
    void tickTake();
    void addTake (const QString& file, const QString& takeName, double rate, const QString& note, double skip);
    QString takesFolder() const;
    void playFrom (edit::Frames at);
    void saveRescue();
    void say (const QString&, int ms = 8000);
    void remember (const QString& file, double seconds);
    const edit::Song& heard() const { return shown == none ? song() : preview; }
    std::pair<edit::Frames, edit::Frames> range() const;       // pour les outils : la selection, sinon toute la piste
    std::pair<edit::Frames, edit::Frames> playRange() const;   // la selection, sinon tout
    int active = 0;
    int nextCut = 1;
    int armed = 0;                                    // AE4b2 : la piste ou vont les prises (son id) ; 0 : celle choisie
    Fx fxOpen = noFx;
    int fxBus = 0;
    QString toldOutputs;
    void restartHere();                               // la lecture reprend au meme endroit
    void linkBus (MixerStrip*, int);
    bool mixerOn = false, mixerAway = false;
    enum Place { nowhere, inside, away } mixerPlace = nowhere;
    void placeMixer();
    void linkStrip (MixerStrip*, int index);
    template <typename Head> void linkTrack (Head*, int index);        // ce qu'une tete de piste et une voie ont en commun
    void openSlot (int track, int slot, QWidget* near);                // track -1 : le Master
    std::vector<edit::Effect>& effects (edit::Song& s) const { return fxOpen == masterFx ? s.masterFx : fxOpen == busFx ? s.buses[(size_t) fxBus].fx : s.tracks[(size_t) active].fx; }
    double blankTempo = 120;                          // sans rien d'ouvert : pour la premiere prise
    int blankTime = 0;
    ClickSettings clickOf;
    void syncClick (bool taking);
    double takeCount = 0;                             // secondes de decompte
    QLabel* countLabel = nullptr;
    bool takeAlong = false, takeCut = false;          // takeCut : le debut du dessin, joue avant l'heure, est retire

    std::vector<State> history;
    size_t now = 0;
    int nextId = 1, savedId = 0, editsBefore = 0;
    QString name;
    std::vector<edit::Copied> clipboard;
    double clipboardRate = 0;
    QString projectFolder;
    QJsonObject projectData;                          // le fichier tel que lu : les blocs des autres applis y restent
    std::map<QString, QString> hashes;                // empreinte des sons, calculee une fois
    std::set<QString> originals;                      // tous les sons ouverts : jamais ecrases

    Panel shown = none;
    edit::Song preview;
    QString stripTitle;
    bool known = false;                               // la zone est mesuree
    audio::Level level;                               // de la piste choisie
    std::map<size_t, audio::Level> levels;            // de chaque piste visee

    bool on = false;                                  // la lecture tourne
    edit::Frames startedAt = 0, playEnd = 0;
    QTimer *timer = nullptr, *rescueTimer = nullptr;
    QString message;
    QElapsedTimer messageAge, statsAge;
    int messageTime = 0;
    SystemStats stats;
    bool closing = false;
    QString takeFile, takeName;                       // la prise en cours
    std::vector<float> takeLow, takeHigh;
    edit::Frames takeAt = 0;
    double takeHeld = 0;
    int takeSilent = 0;
    QElapsedTimer spaceAge;
    QWidget *takeStrip = nullptr, *foot = nullptr;
    QLabel *takeTitle = nullptr, *takeTime = nullptr, *takeFrom = nullptr, *takeDb = nullptr;
    QProgressBar* takeLevel = nullptr;
    QWidget* buildTake();
    QHBoxLayout* recentRow = nullptr;
    QLabel* bannerText = nullptr;
    QLabel* bannerDetails = nullptr;
    QString bannerFolder;
    QWidget *fadeBox = nullptr, *normalBox = nullptr, *volumeBox = nullptr, *recentBox = nullptr;
    QLabel* busyText = nullptr;
};
