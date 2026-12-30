// Fuzzy Quick Audio Editor — la fenetre (AE1, maquette du 29/12/2026) : outils, reglages, forme d'onde, etat. Licence : GPLv3.
#pragma once
#include "audio.h"
#include "job.h"
#include "rescue.h"
#include "wave_view.h"
#include "../../daw-pulses/src/system_stats.h"

#include <QElapsedTimer>
#include <QMainWindow>

#include <set>

class ExportDialog;
class QAction;
class QButtonGroup;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;

class EditorWindow : public QMainWindow
{
    Q_OBJECT
public:
    EditorWindow();
    ~EditorWindow() override;

    void openFile (const QString&);                   // demande d'abord, si des modifications ne sont pas exportees
    bool hasSound() const { return ! history.empty(); }
    const edit::Sound& sound() const { return history[now].sound; }
    bool unsaved() const { return hasSound() && history[now].id != savedId; }

    enum Panel { none, fadeIn, fadeOut, normalize };
    void openPanel (Panel);
    void closePanel();
    void applyPanel();
    Panel panel() const { return shown; }

    void exportSound (std::function<void()> then = {});
    void startExport (const QString& file, audio::Format, bool selectionOnly, std::function<void()> then = {});
    void restore (const QString& folder);
    void togglePlay();
    void hearPanel();                                 // Listen : le fondu de fin, 2 s avant qu'il commence
    void stopPlaying();

    // Les questions, remplacees par les tests : rend le numero du bouton (-1 : ferme)
    std::function<int (const QString& title, const QString& text, const QStringList& buttons)> ask;
    std::function<bool (ExportDialog&)> runExport;

    struct Actions
    {
        QAction *open, *exportIt, *undo, *redo, *cut, *copy, *paste, *del, *trim, *split, *duplicate, *silence, *reverse, *fadeIn, *fadeOut, *normalize,
                *play, *start, *loop, *all, *none, *zoomIn, *zoomOut, *zoomSelection, *showAll, *apply;
    } act {};
    WaveView* wave = nullptr;
    OverviewBar* overview = nullptr;
    QStackedWidget* pages = nullptr;
    QWidget *strip = nullptr, *banner = nullptr;
    QDoubleSpinBox *seconds = nullptr, *decibels = nullptr;
    QButtonGroup* curves = nullptr;
    QLabel *title = nullptr, *details = nullptr, *clock = nullptr, *stripName = nullptr, *measureText = nullptr, *selectionText = nullptr, *status = nullptr, *load = nullptr;
    QPushButton *listen = nullptr, *applyButton = nullptr, *outputButton = nullptr;
    QProgressBar* bar = nullptr;
    audio::Player player;
    Job job;
    Rescue rescue;

protected:
    void closeEvent (QCloseEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dropEvent (QDropEvent*) override;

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

    void leave (std::function<void()> then);          // des modifications pas exportees ? exporter, abandonner, ou rester
    void load_ (const QString&);
    void begin (const edit::Sound&, const QString& name, int edits);
    void commit (const QString& label, edit::Sound, edit::Frames a, edit::Frames b, edit::Frames cursor);
    void go (size_t);                                 // Undo, Redo
    void refresh();                                   // boutons et textes
    void showSound();
    void selectionChanged();
    void updatePanel();
    void measure();
    void tick();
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
    std::set<QString> originals;                      // tous les sons ouverts : jamais ecrases

    Panel shown = none;
    edit::Sound preview;
    float measured = -1;                              // crete de la zone ; -1 : pas encore

    bool on = false;                                  // la lecture tourne
    edit::Frames startedAt = 0, playEnd = 0;
    QTimer *timer = nullptr, *rescueTimer = nullptr;
    QString message;
    QElapsedTimer messageAge, statsAge;
    int messageTime = 0;
    SystemStats stats;
    bool closing = false;
    QHBoxLayout* recentRow = nullptr;
    QLabel* bannerText = nullptr;
    QLabel* bannerDetails = nullptr;
    QString bannerFolder;
    QWidget *fadeBox = nullptr, *normalBox = nullptr, *recentBox = nullptr;
    QLabel* busyText = nullptr;
};
