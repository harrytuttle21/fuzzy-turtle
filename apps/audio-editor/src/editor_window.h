// Fuzzy Quick Audio Editor — la fenetre (AE1, maquette du 29/12/2026) : outils, reglages, forme d'onde, etat. Licence : GPLv3.
#pragma once
#include "audio.h"
#include "job.h"
#include "project_file.h"
#include "rescue.h"
#include "wave_view.h"
#include "../../daw-pulses/src/system_stats.h"

#include <QElapsedTimer>
#include <QMainWindow>

#include <map>
#include <set>

class ExportDialog;
class QAction;
class QButtonGroup;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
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
    const edit::Sound& sound() const { return history[now].sound; }
    bool unsaved() const { return hasSound() && history[now].id != savedId; }     // ni dans le projet, ni (sans projet) exporte
    const QString& project() const { return projectFolder; }           // "" : pas encore de projet

    void saveProject (std::function<void()> then = {});                 // Cmd + S ; demande ou, la premiere fois
    void saveProjectAs (std::function<void()> then = {});
    void addMarker();
    void insertFiles (const QStringList&, edit::Frames at);              // AE2b : chacun devient une partie a son nom
    void paste();

    enum Panel { none, fadeIn, fadeOut, normalize, volume };
    void openPanel (Panel);
    void closePanel();
    void applyPanel();
    Panel panel() const { return shown; }

    void exportSound (std::function<void()> then = {});
    void exportWith (int part, std::function<void()> then);             // part : elle seule cochee ; -1 : tout le son
    struct Out { QString file; edit::Frames a = 0, b = 0; QString title; int track = 0; };        // titre et piste : une partie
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
    void hearPanel();                                 // Listen : le fondu de fin, 2 s avant qu'il commence
    void stopPlaying();

    // Les questions, remplacees par les tests : rend le numero du bouton (-1 : ferme)
    std::function<int (const QString& title, const QString& text, const QStringList& buttons)> ask;
    std::function<bool (ExportDialog&)> runExport;
    std::function<QString (const QString& title, const QString& now)> askName;          // nul : annule
    std::function<QString (const QString& proposed)> askProject;       // ou enregistrer
    std::function<QString (const QString& lost)> askSound;              // retrouver un son

    struct Actions
    {
        QAction *open, *save, *saveAs, *marker, *exportIt, *undo, *redo, *cut, *copy, *paste, *del, *trim, *split, *duplicate, *silence, *reverse, *fadeIn, *fadeOut, *normalize, *volume, *channels, *mono, *left, *right, *swap, *stereo,
                *play, *record, *monitor, *start, *loop, *all, *none, *zoomIn, *zoomOut, *zoomSelection, *showAll, *apply;
    } act {};
    WaveView* wave = nullptr;
    OverviewBar* overview = nullptr;
    QStackedWidget* pages = nullptr;
    QWidget *strip = nullptr, *banner = nullptr;
    QDoubleSpinBox *seconds = nullptr, *decibels = nullptr, *lufs = nullptr, *gain = nullptr;
    QSlider* pan = nullptr;
    QButtonGroup* ways = nullptr;                     // Normalize : 0 Peak, 1 Loudness
    QButtonGroup* curves = nullptr;
    QLabel *title = nullptr, *details = nullptr, *clock = nullptr, *stripName = nullptr, *measureText = nullptr, *panText = nullptr, *afterText = nullptr, *selectionText = nullptr, *status = nullptr, *load = nullptr;
    QPushButton *listen = nullptr, *applyButton = nullptr, *outputButton = nullptr;
    QProgressBar* bar = nullptr;
    audio::Player player;
    Job job;
    Rescue rescue;

protected:
    void closeEvent (QCloseEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;    // double-clic sur Pan : au centre

private:
    struct State { edit::Sound sound; edit::Frames a = 0, b = 0, cursor = 0; QString label; int id = 0; };
    void build();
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
    void begin (const edit::Sound&, const QString& name, int edits, const QString& project = {});
    void change (const QString& label, const std::function<void (edit::Sound&)>&);       // sans toucher a la selection ni au curseur
    void partMenu (int part, edit::Frames split, QPoint);
    void markerMenu (int marker, QPoint);
    void renamePart (int);
    void renameMarker (int);
    void exportPart (int);

    QString baseName() const;
    void commit (const QString& label, edit::Sound, edit::Frames a, edit::Frames b, edit::Frames cursor);
    void go (size_t);                                 // Undo, Redo
    void refresh();                                   // boutons et textes
    void showSound();
    void selectionChanged();
    void updatePanel();
    void measure();
    bool measures() const { return shown == normalize || shown == volume; }
    void pasteNow (const edit::Pieces&);
    void insertNext (std::shared_ptr<QStringList> files, edit::Frames at, size_t steps);
    void tick();
    void tickTake();
    void addTake (const QString& file, const QString& takeName, double rate, const QString& note);
    QString takesFolder() const;
    void playFrom (edit::Frames at);
    void saveRescue();
    void say (const QString&, int ms = 8000);
    void remember (const QString& file, double seconds);
    const edit::Sound& heard() const { return shown == none ? sound() : preview; }
    std::pair<edit::Frames, edit::Frames> range() const;       // la selection, sinon tout

    std::vector<State> history;
    size_t now = 0;
    int nextId = 1, savedId = 0, editsBefore = 0;
    QString name;
    edit::Pieces clipboard;
    double clipboardRate = 0;
    int clipboardChannels = 2;
    QString projectFolder;
    QJsonObject projectData;                          // le fichier tel que lu : les blocs des autres applis y restent
    std::map<QString, QString> hashes;                // empreinte des sons, calculee une fois
    std::set<QString> originals;                      // tous les sons ouverts : jamais ecrases

    Panel shown = none;
    edit::Sound preview;
    bool known = false;                               // la zone est mesuree
    audio::Level level;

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
    QWidget* takeStrip = nullptr;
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
