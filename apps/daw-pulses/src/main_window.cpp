// Fuzzy John DAW Pulses — fenetre principale (squelette Qt). Licence : GPLv3.
#include "main_window.h"
#include "note_repeat.h"

#include <QToolButton>

#include "engine_link.h"
#include "maschine_link.h"
#include "mixer_view.h"
#include "multi_view.h"
#include "pattern_view.h"
#include "tracker_view.h"
#include "step_view.h"
#include "pattern_bar.h"
#include "scene_view.h"
#include "scene_grid_view.h"
#include "sound_links.h"
#include "palette_view.h"
#include "song_view.h"
#include "loop_dialog.h"
#include "piano_roll.h"
#include "generate_dialog.h"
#include "midi_import.h"
#include "keyboard_view.h"
#include "arp_view.h"
#include "music_tables.h"
#include "note_dialog.h"
#include "scale_menu.h"
#include "settings_dialog.h"
#include "pad_grid.h"
#include "piano_keys.h"
#include "transport.h"
#include "fuzzy/instrument_format.h"     // libs/fuzzy-core (copie unique, O1)
#include "plugins.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QDockWidget>
#include <QToolBar>
#include <QMenu>
#include <QCheckBox>
#include <QClipboard>
#include <QPixmap>
#include <QPainter>
#include <QUrl>
#include <QDesktopServices>
#include <QScrollBar>
#include <QScreen>
#include <QGuiApplication>
#include <QTextDocument>
#include <QRandomGenerator>
#include <QDateTime>
#include <QPointer>
#include <QEventLoop>
#include <QProcess>
#include <set>
#include <QRadioButton>
#include <QTimer>
#include <QSignalBlocker>
#include <QGroupBox>
#include <QFormLayout>
#include <QTreeWidget>
#include <QColorDialog>
#include <QActionGroup>
#include <QWidgetAction>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QFileInfo>
#include <QMessageBox>
#include <QDir>
#include <QDrag>
#include <QShortcut>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QButtonGroup>
#include <QTabBar>
#include <QAbstractButton>
#include <QMimeData>
#include <QDialog>
#include <QScrollArea>
#include <QTableWidget>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QStackedWidget>
#include <QGraphicsOpacityEffect>
#include <QStatusBar>
#include <QVBoxLayout>

#include <cstring>

using namespace session;
namespace fc = fuzzy::control;

namespace {
constexpr int kLayoutVersion = 12;                  // disposition des panneaux (2 : Pattern et Mixer en panneaux)

// Clavier musical de l'ordinateur : rangee du milieu = touches blanches, rangee du haut = noires.
struct KeyLayout { const char* notes; char octDown, octUp, velDown, velUp; };
const KeyLayout kAzerty { "qzsedftgyhujkolpm", 'w', 'x', 'c', 'v' };
const KeyLayout kQwerty { "awsedftgyhujkolp;", 'z', 'x', 'c', 'v' };

QString css (const QColor& c) { return c.name(); }

fc::Rgb rgb (const QColor& c) { return { (uint8_t) c.red(), (uint8_t) c.green(), (uint8_t) c.blue() }; }

} // namespace

MainWindow::MainWindow (const Options& options, QWidget* parent) : QMainWindow (parent), opts (options)
{
    setWindowTitle ("Fuzzy John DAW Pulses");
    sentReverse.fill (-1);                           // rien encore envoye au moteur
    sentAudio.fill (-1);
    sentMuted.fill (-1);
    for (auto& g : padGroup)
        g = 0;

    QSettings settings;
    for (int g = 0; g < kGroups; ++g)                // Settings > Colors : couleurs des groupes
        if (const QString c = settings.value (QString ("colors/group%1").arg (g)).toString(); ! c.isEmpty())
            customGroupColors()[(size_t) g] = QColor (c);
    engine = new EngineLink (this);
    transport = new Transport (*engine, sequencer, state, this);
    noteRepeat = std::make_unique<NoteRepeat> (*transport, state, *engine);   // V6o
    {
        QSettings s;
        noteRepeat->rate = s.contains ("noteRepeat/rateName")   // V6s3 : par nom ; avant : un numero (sans 1/2)
            ? NoteRepeat::rateFromName (s.value ("noteRepeat/rateName").toString(), NoteRepeat::kRate16)
            : s.contains ("noteRepeat/rate") ? NoteRepeat::rateFromOldIndex (s.value ("noteRepeat/rate").toInt()) : NoteRepeat::kRate16;
        noteRepeat->setHold (s.value ("noteRepeat/hold", false).toBool());   // V6p : HOLD (global)
    }
    // REC en lecture : les notes jouees par le Note Repeat s'enregistrent (fil du Note Repeat)
    noteRepeat->played = [this] (const NoteRepeat::Source& s, double gateRows, bool merge)
    {
        if (! recArmed || ! transport->playing() || s.group != state.group)
            return;
        std::lock_guard<std::mutex> lk (recLock);
        if (! takeSaved[(size_t) s.group].exchange (true))
            remember (s.group);
        const auto w = sequencer.record (s.group, s.sound - 1, s.note, s.velocity, transport->position(), merge);
        sequencer.setLength (w, gateRows);
        QMetaObject::invokeMethod (this, [this] { patternView->update(); }, Qt::QueuedConnection);
    };
    transport->setBpm (settings.value ("bpm", 120).toDouble());
    transport->setMetronome (settings.value ("metronome", true).toBool());
    transport->setMetronomeVolume (settings.value ("metronomeVolume", 90).toInt());
    state.octave = settings.value ("octave", 3).toInt();
    for (int g = 0; g < kGroups; ++g)
        state.groupVolume[(size_t) g] = settings.value (QString ("volume/%1").arg (groupName (g)), 100).toInt();
    state.masterVolume = settings.value ("volume/master", 100).toInt();

    // --- mise en page : au centre PATTERN / MIXER ; autour, des panneaux qu'on deplace,
    //     detache, masque ou redimensionne (vue par defaut proche de la Maschine :
    //     pads a droite, groupes en bas a gauche, clavier en bas, transport tout en bas)
    auto* top = new QToolBar (tr ("Top bar"));
    top->setObjectName ("topBarTool");
    top->setMovable (false);
    top->toggleViewAction()->setVisible (false);
    top->addWidget (buildTopBar());
    addToolBar (Qt::TopToolBarArea, top);
    // Transport : tout en haut, sur une ligne (barre detachable : elle peut flotter)
    addToolBarBreak (Qt::TopToolBarArea);
    transportTool = new QToolBar (tr ("Transport"));
    transportTool->setObjectName ("transportTool2");
    transportTool->setMovable (true);
    transportTool->setFloatable (true);
    transportTool->addWidget (buildTransportBar());
    addToolBar (Qt::TopToolBarArea, transportTool);
    // Barre PATTERNS / SCENES (masquee par defaut : la colonne des groupes a les patterns)
    addToolBarBreak (Qt::TopToolBarArea);
    patternsToolBar = new QToolBar (tr ("Patterns / Scenes"));
    patternsToolBar->setObjectName ("patternsBar");
    patternsToolBar->setMovable (false);
    patternBar = new PatternBar (sequencer, state);
    patternBar->isPlaying = [this] { return transport && transport->playing(); };
    patternsToolBar->addWidget (patternBar);
    addToolBar (Qt::TopToolBarArea, patternsToolBar);
    connect (patternBar, &PatternBar::message, this, [this] (const QString& t) { toast (t); });
    connect (patternBar, &PatternBar::aboutToChange, this, [this] (int g) { remember (g); });
    connect (patternBar, &PatternBar::beforeEdit, this, [this] (int g, const QString& label) { rememberPatterns (g, label); });
    patternBar->startAudition = [this] (int g)       // Play d'un pattern : ce groupe seul
    {
        state.audition = g;
        if (! transport->playing())
            transport->play();
        if (patternManagerRefresh)
            patternManagerRefresh();
    };
    patternBar->stopPlayback = [this] { transport->stop(); };
    patternBar->undoAction = [this] { undo (false); };   // lot 2b : « Undo » dans le menu d'un pattern
    patternBar->endAudition = [this] { state.audition = -1; };
    patternBar->patternClicked = [this] { if (sequencer.songMode()) setSongMode (false); };   // Play : ce pattern
    connect (patternBar, &PatternBar::changed, this, &MainWindow::patternsChanged);

    // Tout est en panneaux (pas de zone centrale fixe) : Pattern et Mixer en onglets
    // Sans animation des panneaux : sur macOS, les separateurs animes laissaient un trait fin noir
    setDockOptions (AllowNestedDocks | AllowTabbedDocks);
    setTabPosition (Qt::AllDockWidgetAreas, QTabWidget::North);
    // Un seul clavier : l'onglet Keyboard. L'ancien panneau garde ses reglages (PC KEYS,
    // AZERTY / QWERTY), invisible ; il est cree avant l'onglet qui les reprend.
    auto* oldKeys = buildKeyboardPanel();
    oldKeys->setParent (this);
    oldKeys->hide();
    // Vue par defaut : en haut, Pattern / Piano Roll / Mixer en onglets sur toute la largeur ;
    // en bas, Groups | Keyboard | Pads cote a cote
    patternDock = makeDock (tr ("Patterns"), "patternDock", buildLeftPanel());
    mixerDock = makeDock (tr ("Mixer"), "mixerDock", buildMixer());
    trackerDock = makeDock (tr ("Tracker"), "trackerDock", buildTracker());   // avant le Piano Roll (Edit / Step partages)
    rollDock = makeDock (tr ("Piano Roll"), "pianoRollDock", buildPianoRoll());
    addDockWidget (Qt::TopDockWidgetArea, rollDock);
    tabifyDockWidget (rollDock, patternDock);       // V6s2 : onglets : Piano Roll, Pattern, Tracker, Mixer
    tabifyDockWidget (patternDock, trackerDock);
    tabifyDockWidget (trackerDock, mixerDock);
    soundMixDock = makeDock (tr ("Mix Sounds"), "soundMixerDock", buildSoundMixer());
    tabifyDockWidget (mixerDock, soundMixDock);     // onglet Sounds (mixeur des sons), apres le Mixer
    sceneDock = makeDock (tr ("Scenes"), "scenesDock", buildScenes());
    tabifyDockWidget (soundMixDock, sceneDock);     // onglet Scenes, apres Sounds
    songDock = makeDock (tr ("Songs"), "songDock", buildSong());
    tabifyDockWidget (sceneDock, songDock);         // onglet Song, apres Scenes
    multiDock = makeDock (tr ("Multi"), "multiDock", buildMulti());   // V6a : pistes audio
    tabifyDockWidget (songDock, multiDock);         // onglet Multi, apres Songs
    // Les grandes vues dans une zone qui defile si le panneau est trop petit : n'importe quel onglet
    // peut aller dans la barre du bas (ou du haut) sans que Qt le refuse pour sa taille minimale
    for (auto* d : { patternDock, rollDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
    {
        auto* area = new QScrollArea;
        area->setFrameShape (QFrame::NoFrame);
        area->setWidgetResizable (true);
        area->setWidget (d->widget());
        area->setMinimumSize (200, 120);
        d->setWidget (area);
    }
    groupsDock = makeDock (tr ("Groups (Maschine layout)"), "groupsDock", buildGroupBlock());
    keysTabDock = makeDock (tr ("Keyboard"), "keyboardTabDock", buildKeyboardTab());
    soundDock = makeDock (tr ("Sound"), "soundDock", buildSoundTab());
    arpDock = makeDock (tr ("Repeat"), "arpDock", buildArpTab());   // V6p2 : onglet Repeat (tous les reglages + pas de l'arpege)
    for (auto* d : { keysTabDock, soundDock, arpDock })
    {
        auto* area = new QScrollArea;
        area->setFrameShape (QFrame::NoFrame);
        area->setWidgetResizable (true);
        area->setWidget (d->widget());
        area->setMinimumSize (200, 120);
        d->setWidget (area);
    }
    pads = new PadGrid;
    auto* padsPanel = new QWidget;                   // pads, et dessous : tout reactiver
    auto* padsCol = new QVBoxLayout (padsPanel);
    padsCol->setContentsMargins (4, 2, 4, 2);
    padsCol->addWidget (pads, 1);
    {
        // En bas des pads : modes des pads, puis Unmute all / Unsolo all
        auto* row = new QHBoxLayout;
        row->setContentsMargins (0, 0, 0, 0);
        // Trois boutons, comme PAD MODE / KEYBOARD / CHORDS de la Maschine : le mode actif est orange
        padsOnlyButton = new QPushButton (tr ("Pad mode"));
        padModeButton = new QPushButton (tr ("Keyboard mode"));
        chordsModeButton = new QPushButton (tr ("Chords mode"));
        padsOnlyButton->setToolTip (tr ("Pads play their 16 sounds (Maschine: PAD MODE)"));
        padModeButton->setToolTip (tr ("Pads play the chosen sound on 16 notes of the scale (Maschine: KEYBOARD)"));
        chordsModeButton->setToolTip (tr ("Each pad plays a chord of the Chords menu (Maschine: CHORDS)"));
        connect (padsOnlyButton, &QPushButton::clicked, this, [this] { setPadKeyboard (false); });
        connect (padModeButton, &QPushButton::clicked, this, [this] { setPadKeyboard (true); });
        connect (chordsModeButton, &QPushButton::clicked, this, [this] { setPadChords (true); });
        int widest = 0;
        for (auto* b : { padsOnlyButton, padModeButton, chordsModeButton })
        {
            b->setFocusPolicy (Qt::NoFocus);
            b->setObjectName ("keys");
            b->setCheckable (true);
            b->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
            widest = std::max (widest, b->fontMetrics().horizontalAdvance (b->text()));
            row->addWidget (b);
        }
        Q_UNUSED (widest);
        QTimer::singleShot (0, this, [this]           // meme taille, mesuree avec le style de l'app
        {
            int w = 0;
            for (auto* b : { padsOnlyButton, padModeButton, chordsModeButton })
            {
                b->ensurePolished();
                w = std::max (w, b->sizeHint().width());
            }
            for (auto* b : { padsOnlyButton, padModeButton, chordsModeButton })
                b->setFixedWidth (w + 4);
        });
        padsOnlyButton->setChecked (true);
        row->insertStretch (0, 1);                   // les 3 boutons au centre
        // lot 6 : le bouton « Notes » est retire des Pads (retour 09/12 14 h 58) ; decalage : < > Maschine
        row->addStretch (1);
        row->addWidget (muteSoloRow (padsUnmute, padsUnsolo, false, true,
                                     makePluginButton (0, true)));   // Plugin, puis A/M sur A/S, a droite
        padsCol->addLayout (row);
    }
    padsDock = makeDock (tr ("Pads"), "padsDock", padsPanel);
    addDockWidget (Qt::BottomDockWidgetArea, groupsDock);
    addDockWidget (Qt::BottomDockWidgetArea, keysTabDock);
    splitDockWidget (groupsDock, keysTabDock, Qt::Horizontal);
    groupsDock->hide();                              // bloc Groups (Maschine) : ferme des le depart (pas d'apparition)
    // Ligne d'aide, tout en bas : l'aide de la vue sous la souris (les barres gardent leur place)
    {
        auto* helpBar = new QToolBar (tr ("Help line"));
        helpBar->setObjectName ("helpLine");
        helpBar->setMovable (false);
        helpBar->setFloatable (false);
        // (taille demandee petite : un long texte n'elargit jamais la fenetre)
        struct HelpLabel : QLabel
        {
            using QLabel::QLabel;
            QSize sizeHint() const override { return { 200, QLabel::sizeHint().height() }; }
            QSize minimumSizeHint() const override { return { 0, QLabel::sizeHint().height() }; }
        };
        helpLine = new HelpLabel (tr ("<span style='color:#b8b8c4'>Move the mouse over a view to see its help here</span>"));
        helpLine->setTextFormat (Qt::RichText);
        helpLine->setStyleSheet ("QLabel { color: #b8b8c4; background: #1c1c22; padding: 3px 10px; font-size: 12px; }");
        helpLine->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Preferred);
        helpLine->setMinimumWidth (0);
        helpBar->addWidget (helpLine);
        helpBar->setStyleSheet ("QToolBar { background: #1c1c22; border: none; border-top: 1px solid #6a6a76; margin-top: 6px; spacing: 0; padding: 0; }");   // de l'air, puis un trait
        addToolBar (Qt::BottomToolBarArea, helpBar);
    }
    // Colonne des groupes : a gauche, sur toute la hauteur (les coins de gauche sont a elle),
    // et sous elle les cases des patterns (panneau a part, detachable)
    groupColDock = makeDock (tr ("Groups"), "groupColumnDock", buildGroupColumn());
    patternSelDock = makeDock (tr ("Pattern select"), "patternSelectDock", patternSelPanel);
    // Zone centrale vide (0 x 0) : sans elle, Qt elargit la colonne de gauche de quelques pixels
    // a chaque remise en page (la fenetre « glissait » toute seule, chaque seconde)
    {
        auto* centre = new QWidget;
        centre->setMaximumHeight (0);            // largeur libre : la place en plus va aux onglets, pas a la colonne
        setCentralWidget (centre);
    }
    setAnimated (false);                             // pas d'animation : les largeurs restent stables
    setCorner (Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner (Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    addDockWidget (Qt::LeftDockWidgetArea, groupColDock);
    splitDockWidget (groupColDock, patternSelDock, Qt::Vertical);
    // Vue de devant : Mixer = colonne et cases cachees ; Scenes / Song = groupes caches (deja en lignes)
    for (auto* d : { patternDock, rollDock, trackerDock, mixerDock, sceneDock, songDock, multiDock })
        connect (d, &QDockWidget::visibilityChanged, this, [this, d] (bool shown)
        {
            d->setProperty ("front", shown);
            QTimer::singleShot (0, this, [this] { updateColumnFor(); });
        });
    addDockWidget (Qt::BottomDockWidgetArea, padsDock);
    splitDockWidget (keysTabDock, padsDock, Qt::Horizontal);
    tabifyDockWidget (keysTabDock, soundDock);       // Keyboard et Sound en onglets (apres les pads)
    tabifyDockWidget (soundDock, arpDock);           // V6p : puis Repeat
    keysTabDock->raise();


    // Transport : sous les groupes (panneau Groups), plus de barre en bas de la fenetre
    applyTheme();
    if (auto* screen = QGuiApplication::primaryScreen())   // grande fenetre au premier lancement
        resize (screen->availableGeometry().size() * 0.92);
    else
        resize (1280, 900);
    rollDock->raise();                               // V6s2 : le Piano Roll devant au depart

    // --- menu (Mac : Fuzzy DAW Pulses > Settings..., Cmd + ,)
    auto* settingsAction = new QAction (tr ("Settings..."), this);
    settingsAction->setMenuRole (QAction::PreferencesRole);
    settingsAction->setShortcut (QKeySequence::Preferences);
    connect (settingsAction, &QAction::triggered, this, [this] { openSettings (-1); });   // General
    auto* fileMenu = menuBar()->addMenu (tr ("&File"));
    auto addFile = [this, fileMenu] (const QString& text, QKeySequence key, auto slot)
    {
        auto* a = fileMenu->addAction (text);
        a->setShortcut (key);
        connect (a, &QAction::triggered, this, slot);
    };
    addFile (tr ("New Project"), QKeySequence::New, [this] { newProject(); });
    addFile (tr ("Open Project..."), QKeySequence::Open, [this] { openProject(); });
    {
        auto* recent = fileMenu->addMenu (tr ("Open Recent"));   // les 10 derniers projets
        connect (recent, &QMenu::aboutToShow, this, [this, recent] { fillRecentMenu (recent); });
        fillRecentMenu (recent);
    }
    addFile (tr ("Save"), QKeySequence::Save, [this] { saveProject(); });
    addFile (tr ("Save As..."), QKeySequence::SaveAs, [this] { saveProjectAs(); });
    fileMenu->addAction (tr ("Save With Samples..."), this, [this] { saveProjectAs (true); });
    fileMenu->addSeparator();
    fileMenu->addAction (tr ("Export Group..."), this, [this] { exportGroup(); });   // un groupe entier dans un fichier
    fileMenu->addAction (tr ("Export Audio..."), this, [this] { exportAudio(); });   // V6j : le morceau en WAV
    fileMenu->addAction (tr ("Import Group..."), this, [this] { importGroup(); });
    fileMenu->addSeparator();
    fileMenu->addSeparator();
    fileMenu->addAction (tr ("Import Instrument (SFZ, Decent Sampler, SoundFont)..."), this, [this] { importInstrumentDialog(); });
    fileMenu->addAction (tr ("Import MIDI..."), this, [this]
    {
        QSettings settings;
        const QString path = QFileDialog::getOpenFileName (this, tr ("Import MIDI"), settings.value ("midiDir").toString(),
                                                           tr ("MIDI files (*.mid *.midi)"));
        if (path.isEmpty())
            return;
        settings.setValue ("midiDir", QFileInfo (path).absolutePath());
        importMidi (path, state.sound);
    });
    fileMenu->addAction (settingsAction);            // Mac : range dans le menu de l'app (Cmd + ,)

    // Menu Help : a propos (lien GitHub), raccourcis
    auto* aboutMenu = menuBar()->addMenu (tr ("&Help"));
    auto* aboutAction = aboutMenu->addAction (tr ("About Fuzzy John DAW Pulses..."), this, [this] { showAbout(); });
    aboutMenu->addAction (tr ("Keyboard shortcuts..."), this, [this] { showShortcuts(); });
    aboutMenu->addAction (tr ("Fuzzy Turtle on GitHub"), this, []
    {
        QDesktopServices::openUrl (QUrl ("https://github.com/harrytuttle21/fuzzy-turtle"));
    });
    aboutAction->setMenuRole (QAction::NoRole);      // reste dans ce menu sur Mac
    auto* appAbout = new QAction (tr ("About Fuzzy John DAW Pulses"), this);   // et dans le menu de l'app (Mac)
    appAbout->setMenuRole (QAction::AboutRole);
    connect (appAbout, &QAction::triggered, this, [this] { showAbout(); });
    aboutMenu->addAction (appAbout);

    // Menu Edit : raccourcis habituels (Cmd sur Mac, Ctrl ailleurs ; Ctrl marche aussi sur Mac)
    auto* editMenu = menuBar()->addMenu (tr ("&Edit"));
    auto addEdit = [this, editMenu] (const QString& text, QKeySequence::StandardKey std, const char* macCtrl, auto slot)
    {
        auto* a = editMenu->addAction (text);
        QList<QKeySequence> keys { QKeySequence (std) };
#ifdef Q_OS_MACOS
        if (macCtrl)
            keys << QKeySequence (macCtrl);           // touche Ctrl physique du Mac
#else
        Q_UNUSED (macCtrl);
#endif
        a->setShortcuts (keys);
        connect (a, &QAction::triggered, this, slot);
    };
    addEdit (tr ("Undo"), QKeySequence::Undo, "Meta+Z", [this] { undo (false); });
    addEdit (tr ("Redo"), QKeySequence::Redo, "Meta+Shift+Z", [this] { undo (true); });
    editMenu->addSeparator();
    addEdit (tr ("Cut"), QKeySequence::Cut, "Meta+X", [this] { copySelection (true); });
    addEdit (tr ("Copy"), QKeySequence::Copy, "Meta+C", [this] { copySelection (false); });
    {   // V6d : copier un son ou un groupe avec ses effets (pas de raccourci standard pour cela)
        auto* a = editMenu->addAction (tr ("Copy with FX"));
        QList<QKeySequence> keys { QKeySequence ("Ctrl+Shift+C") };
#ifdef Q_OS_MACOS
        keys << QKeySequence ("Meta+Shift+C");       // touche Ctrl physique du Mac
#endif
        a->setShortcuts (keys);
        connect (a, &QAction::triggered, this, [this] { copySelection (false, true); });
    }
    addEdit (tr ("Paste"), QKeySequence::Paste, "Meta+V", [this] { paste(); });
    addEdit (tr ("Select All"), QKeySequence::SelectAll, "Meta+A", [this] { selectAll(); });
    editMenu->addSeparator();
    auto* dbl = editMenu->addAction (tr ("Double Pattern / Duplicate Song blocks"), this, [this]
    {
        if (lastArea == Area::Song && songView && ! songView->visibleRegion().isEmpty())
            songDuplicateBlocks();                   // Song : Cmd+D duplique les blocs choisis
        else
            doublePattern();
    });
    dbl->setShortcut (QKeySequence ("Ctrl+D"));
    auto* genAction = editMenu->addAction (tr ("Generate Notes..."), this, [this] { openGenerate(); });
    genAction->setShortcut (QKeySequence ("Ctrl+G"));
    editMenu->addSeparator();                        // 03/12 : Quantize (Cmd+U est deja pris par la vue Sound)
    editMenu->addAction (tr ("Quantize"), this, [this] { quantize (1.0); })->setShortcut (QKeySequence ("Ctrl+J"));
    editMenu->addAction (tr ("Quantize 50 %"), this, [this] { quantize (0.5); })->setShortcut (QKeySequence ("Ctrl+Shift+J"));

    // Menu View : panneaux a montrer / cacher, vues (Default, Live, Mix, et les siennes)
    auto* viewMenu = menuBar()->addMenu (tr ("&View"));
    connect (viewMenu, &QMenu::aboutToShow, this, [this, viewMenu] { buildViewMenu (viewMenu); });
    buildViewMenu (viewMenu);                        // raccourcis actifs des le depart
    if (settings.contains ("windowGeometry"))
        restoreGeometry (settings.value ("windowGeometry").toByteArray());
    // Tailles par defaut une fois la fenetre affichee (avant, Qt ne connait pas la place),
    // puis la disposition de la derniere fois si elle existe
    QTimer::singleShot (0, this, [this]
    {
        resizeDocks ({ groupsDock, keysTabDock, padsDock }, { width() * 25 / 100, width() * 50 / 100, width() * 25 / 100 }, Qt::Horizontal);
        resizeDocks ({ patternDock, padsDock }, { height() * 57 / 100, height() * 43 / 100 }, Qt::Vertical);   // vue d'usine (mesuree sur la capture de reference)
        resizeDocks ({ groupColDock, patternSelDock }, { height() * 60 / 100, height() * 40 / 100 }, Qt::Vertical);
        resizeDocks ({ keysTabDock, padsDock }, { width() * 66 / 100, width() * 34 / 100 }, Qt::Horizontal);
        for (auto* d : { groupColDock, patternSelDock })
            d->setFixedWidth (210);                  // colonne de gauche : 210 px au depart (puis libre)
        groupsDock->hide();                          // bloc 2 x 4 (Maschine) : en option, ferme
        groupsDock->setFloating (true);
        groupsDock->resize (410, 250);
        groupsDock->hide();
        patternsToolBar->hide();                     // barre PATTERNS / SCENES : en option
        // Pattern select tout en bas, juste la hauteur de ses 16 cases ; les groupes prennent le reste
        layout()->activate();
        {
            const int top = groupColDock->geometry().top();
            const int sep = style()->pixelMetric (QStyle::PM_DockWidgetSeparatorExtent, nullptr, this);
            const int total = patternSelDock->geometry().bottom() - top + 1 - sep;
            const int lower = 255;                   // titre + PATTERNS < 1/4 > + 4 rangees de cases
            if (total - lower > 200)
                resizeDocks ({ groupColDock, patternSelDock }, { total - lower, lower }, Qt::Vertical);
        }
        // Pads : panneau resserre a droite, juste la largeur des 16 carres + la colonne des modes
        {
            const int both = keysTabDock->width() + padsDock->width();
            // carres (hauteur = largeur) ; au moins la largeur des 3 boutons de mode + A/M A/S dessous
            const int padsW = std::max (pads->height() * 135 / 100, padsOnlyButton->width() * 3 + 90) + 16;
            if (both - padsW > 400)
                resizeDocks ({ keysTabDock, padsDock }, { both - padsW, padsW }, Qt::Horizontal);
        }
        QTimer::singleShot (150, this, [this]
        {
            resizeDocks ({ groupColDock }, { 210 }, Qt::Horizontal);   // Qt garde 210 en memoire
            for (auto* d : { groupColDock, patternSelDock })
            {
                d->setMinimumWidth (120);
                d->setMaximumWidth (QWIDGETSIZE_MAX);
            }
        });
        defaultLayout = factoryLayout = saveState (kLayoutVersion);   // vue Default (d'usine)
        if (QSettings().contains ("layout/default"))  // « Save as Default » : la sienne
            defaultLayout = QSettings().value ("layout/default").toByteArray();
        QSettings s;
        // Settings > Layout : au demarrage, la derniere disposition, ma vue par defaut, ou celle d'usine
        const QString startWith = s.value ("layout/startWith", "last").toString();
        if (startWith == "default")
            restoreState (defaultLayout, kLayoutVersion);
        else if (startWith == "factory")
            restoreState (factoryLayout, kLayoutVersion);
        else if (s.contains ("windowState"))
            restoreState (s.value ("windowState").toByteArray(), kLayoutVersion);
        if (! s.value ("layout/groupsBlockOpen", false).toBool())
            groupsDock->hide();                      // tout de suite : pas d'apparition avant l'interface
        placeTracker();                              // disposition d'avant le Tracker : on l'ajoute
        // et une 2e fois quand les onglets sont dessines (sur Mac, ils arrivent un peu apres)
        QTimer::singleShot (250, this, [this]
        {
            placeTracker();
            hookTabBars();                           // onglets : glisser vers l'autre barre
            // Bloc Groups (Maschine layout) : ferme au demarrage, sauf s'il etait ouvert en quittant
            if (! QSettings().value ("layout/groupsBlockOpen", false).toBool())
                groupsDock->hide();
        });
    });

    // Menu Settings bien visible, une entree par page
    auto* settingsMenu = menuBar()->addMenu (tr ("&Settings"));
    // Help en dernier, a sa place habituelle (il etait range juste apres File, on ne le trouvait pas)
    menuBar()->removeAction (aboutMenu->menuAction());
    menuBar()->addAction (aboutMenu->menuAction());
    settingsMenu->addAction (tr ("General..."), this, [this] { openSettings (-1); })->setMenuRole (QAction::NoRole);
    const QStringList pages { tr ("Audio..."), tr ("MIDI..."), tr ("Colors..."), tr ("Keys..."), tr ("Hardware..."), tr ("Plugins...") };
    for (int i = 0; i < pages.size(); ++i)
    {
        auto* a = settingsMenu->addAction (pages[i]);
        a->setMenuRole (QAction::NoRole);            // reste dans ce menu sur Mac
        connect (a, &QAction::triggered, this, [this, i] { openSettings (i); });
    }

    // --- projet : le dernier ouvert revient au demarrage ; « * » dans le titre si modifie
    // (Settings > General : on peut demander de partir d'un projet vide)
    const QString last = settings.value ("general/reopenLast", true).toBool() ? settings.value ("lastProject").toString() : QString();
    if (last.isEmpty() || ! openProjectFile (last, true))
    {
        applyProjectKeys();                          // lot 6b : tous les groupes, la tonalite actuelle
        project.fromApp (sequencer, state, bpmBox->value());
        project.markSaved();
    }
    projectTimer.setInterval (500);
    connect (&projectTimer, &QTimer::timeout, this, [this]
    {
        const bool m = project.modified (sequencer, state, bpmBox->value());
        if (m != projectModified)
        {
            projectModified = m;
            updateTitle();
        }
    });
    projectTimer.start();
    updateTitle();

    // --- traits parasites (macOS) : nettoyage au demarrage, F12 = diagnostic
    QTimer::singleShot (300, this, [this] { fixSeparators(); update(); });
    QTimer::singleShot (1500, this, [this] { fixSeparators(); update(); });
    // 08/12 : un panneau ancre qui change de taille (nom de groupe long, bord glisse...) : macOS
    // laisse parfois l'ancien trait du separateur a l'ecran ; on redessine tout le panneau
    // (les changements de taille arrivent deja par le filtre de l'application : voir eventFilter)
    auto* diag = new QShortcut (QKeySequence (Qt::Key_F12), this);
    connect (diag, &QShortcut::activated, this, &MainWindow::showDisplayDiagnostics);

    // --- charge de l'ordinateur (barre du haut), une fois par seconde
    statsTimer.setInterval (1000);
    connect (&statsTimer, &QTimer::timeout, this, &MainWindow::refreshStats);
    statsTimer.start();
    refreshStats();

    // --- pads et clavier de l'ecran
    connect (pads, &PadGrid::pressed, this, [this] (int pad, int vel)
    {
        lastPad = pad;
        playPad (pad, vel, true);
        loopDialogPad (pad, true);
        pads->flash (pad, true);
        if (! padKeyboard)                           // KEYBOARD / CHORDS : le son joue reste le meme
            selectSound (pad);
    });
    connect (pads, &PadGrid::released, this, [this] (int pad)
    {
        playPad (pad, 0, false);
        loopDialogPad (pad, false);
        pads->flash (pad, false);
    });
    connect (pads, &PadGrid::menuRequested, this, [this] (int pad, const QPoint& at)
    {
        if (padChords)                               // mode Chords : le menu des accords (User)
        {
            chordPadMenu (pad, at);
            return;
        }
        lastPad = pad;
        lastArea = Area::Pads;
        // Clic droit sur un pad : Mute (rouge), Solo (jaune), puis le sample.
        // Pads choisis (Shift / Cmd + clic) et pad clique parmi eux : le menu vaut pour tous.
        const size_t i = (size_t) (state.group * 16 + pad - 1);
        const int g = state.group;
        QList<int> targets = pads->selection();
        if (! targets.contains (pad))
            targets = { pad };
        const bool many = targets.size() > 1;
        auto padList = [&targets]
        {
            QStringList l;
            for (int p : targets)
                l << QString ("%1").arg (p, 2, 10, QChar ('0'));
            return l.join (" ");
        };
        QMenu menu (this);
        if (many)
        {
            auto* title = menu.addAction (tr ("%1 pads: %2").arg (targets.size()).arg (padList()));
            title->setEnabled (false);
            menu.addSeparator();
        }
        auto item = [&menu] (const QString& text, const QString& color, bool on)
        {
            auto* button = new QPushButton ((on ? QStringLiteral ("✓ ") : QStringLiteral ("   ")) + text);
            button->setFlat (true);
            button->setStyleSheet (QString ("QPushButton { color: %1; text-align: left; padding: 5px 14px; border: none; font-weight: bold; }"
                                            "QPushButton:hover { background: #2c2c36; }").arg (color));
            auto* action = new QWidgetAction (&menu);
            action->setDefaultWidget (button);
            menu.addAction (action);
            connect (button, &QPushButton::clicked, &menu, [&menu, action] { menu.setActiveAction (action); action->trigger(); menu.close(); });
            return action;
        };
        const QString num = many ? tr ("%1 pads").arg (targets.size()) : QString ("%1").arg (pad, 2, 10, QChar ('0'));
        auto* mute = item ("Mute " + num, "#6088d2", state.soundMute[i]);   // V6d1 : muet = bleu
        auto* solo = item ("Solo " + num, "#e8c040", state.soundSolo[i]);
        menu.addSeparator();
        // Lecture du son : One-shot / Gate / Loop (la boucle demande un sample)
        auto* playGroup = new QActionGroup (&menu);
        QList<QAction*> modeActions;
        const QStringList modeNames { tr ("One-shot"), tr ("Gate"), tr ("Loop"), tr ("Loop SP (press = on / off)"),
                                      tr ("Audio (whole file)"), tr ("Audio SP (press = on / off)") };
        for (int m = 0; m < session::State::kPlayModes; ++m)
        {
            auto* a = menu.addAction (modeNames[m]);
            a->setCheckable (true);
            a->setChecked (state.playMode[i] == m);
            a->setEnabled (m < session::State::Loop || ! state.samples[i].isEmpty());
            playGroup->addAction (a);
            modeActions << a;
        }
        // Sons lies (jouer aussi, tous groupes) et coupures (couper) : un sous-menu par groupe
        auto maskMenu = [this, &menu, g, targets] (const QString& title, bool cuts)
        {
            auto* sub = menu.addMenu (title);
            const auto& first = (cuts ? state.cutMask : state.linkMask)[(size_t) state.index (g, targets.first())];
            int count = 0;
            for (int tg = 0; tg < kGroups; ++tg)
            {
                auto* gm = sub->addMenu (groupTitle (state, tg));
                int inGroup = 0;
                for (int tp = 1; tp <= 16; ++tp)
                {
                    const int j = state.index (tg, tp);
                    const bool on = session::State::hasBit (first, j);
                    inGroup += on;
                    auto* a = gm->addAction (QString ("%1  %2").arg (tp, 2, 10, QChar ('0')).arg (padName (tg, tp)));
                    a->setCheckable (true);
                    a->setChecked (on);
                    a->setEnabled (! (tg == g && targets.contains (tp)));   // pas lui-meme
                    connect (a, &QAction::toggled, this, [this, g, targets, j, cuts] (bool v)
                    {
                        for (int p : targets)
                            session::State::setBit ((cuts ? state.cutMask : state.linkMask)[(size_t) state.index (g, p)], j, v);
                        projectModified = true;
                        updateTitle();
                        refreshAll();
                    });
                }
                if (inGroup)
                    gm->setTitle (QString ("%1  (%2)").arg (groupTitle (state, tg)).arg (inGroup));
                count += inGroup;
            }
            sub->addSeparator();
            sub->addAction (tr ("Clear"), this, [this, g, targets, cuts]
            {
                for (int p : targets)
                    session::State::clearMask ((cuts ? state.cutMask : state.linkMask)[(size_t) state.index (g, p)]);
                projectModified = true;
                updateTitle();
                refreshAll();
            });
            if (count)
                sub->setTitle (QString ("%1 (%2)").arg (title).arg (count));
        };
        menu.addSeparator();
        maskMenu (tr ("Link with (plays too)"), false);
        maskMenu (tr ("Cuts (stops)"), true);
        menu.addSeparator();
        // V6s : l'Arp du son (seulement le jeu en direct, jamais les notes du pattern)
        {
            const int si = state.index (g, pad);
            auto* arpAction = menu.addAction (tr ("Arp"));
            arpAction->setCheckable (true);
            arpAction->setChecked (state.soundArp[(size_t) si].on);
            arpAction->setEnabled (! many);
            connect (arpAction, &QAction::toggled, this, [this, si] (bool on) { setSoundArp (si, on); });
            auto* arpSettings = menu.addAction (tr ("Arp Settings..."));
            arpSettings->setEnabled (! many);
            connect (arpSettings, &QAction::triggered, this, [this, g, pad]
            {
                state.group = g;
                selectSound (pad);
                arpDock->show();
                arpDock->raise();
            });
        }
        // V6r : renommer le son (16 lettres ; vide = nom automatique)
        auto* renameAction = menu.addAction (tr ("Rename Sound..."));
        renameAction->setEnabled (! many);
        connect (renameAction, &QAction::triggered, this, [this, g, pad] { renameSound (g, pad); });
        auto* editLoopAction = menu.addAction (tr ("Edit Loop..."));
        editLoopAction->setEnabled (! state.samples[i].isEmpty() && ! many);
        menu.addSeparator();
        auto* load = menu.addAction (tr ("Load Sample..."));
        load->setEnabled (! many);
        auto* loadPlugin = menu.addAction (tr ("Load Instrument Plugin..."));   // VST3 / AU
        loadPlugin->setEnabled (! many);
        auto* pluginWindow = menu.addAction (tr ("Open Plugin Window"));
        pluginWindow->setEnabled (! many && plugins::isPluginSound (state.samples[i]));
        // Copier / couper / coller les sons (aussi vers un autre groupe)
        menu.addSeparator();
        auto* copySound = menu.addAction (many ? tr ("Copy %1 Sounds").arg (targets.size()) : tr ("Copy Sound"));
        auto* cutSound = menu.addAction (many ? tr ("Cut %1 Sounds (move)").arg (targets.size()) : tr ("Cut Sound (move)"));
        // V6d : le son part avec ses effets (leurs reglages du moment, et chacun son fichier)
        auto* copySoundFx = menu.addAction (many ? tr ("Copy %1 Sounds with FX").arg (targets.size())
                                                 : tr ("Copy Sound with FX"));
        // V6q : le son et ses notes (pattern en cours) ; Paste les pose dans le pattern en cours d'arrivee
        auto* copySoundNotes = menu.addAction (many ? tr ("Copy %1 Sounds with Notes").arg (targets.size())
                                                    : tr ("Copy Sound with Notes"));
        auto* cutSoundNotes = menu.addAction (many ? tr ("Cut %1 Sounds with Notes (move)").arg (targets.size())
                                                   : tr ("Cut Sound with Notes (move)"));
        const int clipFirst = soundClips.empty() ? 0 : soundClips.front().first;
        auto* pasteSound = menu.addAction (soundClips.empty() ? tr ("Paste Sound")
                                           : soundClips.size() > 1 ? tr ("Paste %1 Sounds (from pad %2)").arg (soundClips.size()).arg (pad, 2, 10, QChar ('0'))
                                           : tr ("Paste Sound (%1 %2)").arg (groupName (soundClipGroup)).arg (clipFirst, 2, 10, QChar ('0')));
        pasteSound->setEnabled (! soundClips.empty() && ! (soundClipGroup == g && soundClips.size() == 1 && clipFirst == pad));
        // Remise a zero : tout en bas, dans un sous-menu (loin de Load Sample : pas de clic par erreur)
        menu.addSeparator();
        auto* reset = menu.addMenu (tr ("Remove / Reset Pad"));
        bool anySample = false;
        for (int p : targets)
            anySample |= ! state.samples[(size_t) state.index (g, p)].isEmpty();
        QAction* remove = anySample ? reset->addAction (many ? tr ("Remove Samples") : tr ("Remove Sample (%1)").arg (padName (g, pad))) : nullptr;
        if (remove)
            reset->addSeparator();
        auto* emptyPad = reset->addAction (many ? tr ("Empty Pads (no sound)") : tr ("Empty Pad (no sound)"));
        auto* defaultSound = reset->addAction (many ? tr ("Default Sounds") : tr ("Default Sound (%1)").arg (g >= 8 ? tr ("empty in A2-H2") : soundName (pad)));
        if (! many)
        {
            emptyPad->setEnabled (! (state.samples[i].isEmpty() && state.effSynth (g, pad) == 0));
            defaultSound->setEnabled (state.synth[i] != -1 || ! state.samples[i].isEmpty());
        }
        QAction* chosen = nullptr;
        for (auto* a : { mute, solo })
            connect (a, &QAction::triggered, &menu, [&chosen, a] { chosen = a; });
        if (auto* picked = menu.exec (at))
            chosen = picked;
        std::vector<std::pair<int, int>> undoPads;
        for (int p : targets)
            undoPads.push_back ({ g, p });
        if (chosen == mute || chosen == solo)
        {
            // Tous comme le pad clique (pas une bascule pad par pad)
            const bool on = ! (chosen == solo ? state.soundSolo[i].load() : state.soundMute[i].load());
            for (int p : targets)
                (chosen == solo ? state.soundSolo : state.soundMute)[(size_t) state.index (g, p)] = on;
            refreshMuteSolo();
        }
        else if (chosen == copySound || chosen == cutSound)
            copySounds (targets, chosen == cutSound);
        else if (chosen == copySoundFx)
            copySounds (targets, false, true);
        else if (chosen == copySoundNotes || chosen == cutSoundNotes)   // V6q
            copySounds (targets, chosen == cutSoundNotes, false, true);
        else if (chosen == pasteSound)
            pasteSounds (pad);
        else if (modeActions.contains (chosen))
        {
            const int m = (int) modeActions.indexOf (chosen);
            for (int p : targets)                        // Loop : seulement les pads avec un sample
                if (m < session::State::Loop || ! state.samples[(size_t) state.index (g, p)].isEmpty())
                    state.playMode[(size_t) state.index (g, p)] = m;
            syncSamples();
            refreshAll();
            refreshSpLoops();                        // plus en Loop SP : sa boucle s'arrete
        }
        else if (chosen == editLoopAction)
            editLoop (pad);
        else if (chosen == load)
            loadSampleDialog (pad);
        else if (chosen == loadPlugin)
            loadPluginDialog (pad);
        else if (chosen == pluginWindow)
            openPluginWindow (g, pad);
        else if (chosen && chosen == remove)
        {
            rememberSounds (undoPads, {}, "Remove sample");
            for (int p : targets)
                state.samples[(size_t) state.index (g, p)].clear();
            syncSamples();
            refreshAll();
        }
        else if (chosen == emptyPad || chosen == defaultSound)
        {
            rememberSounds (undoPads, {}, chosen == emptyPad ? QString ("Empty pad") : QString ("Default sound"));
            for (int p : targets)
            {
                const size_t k = (size_t) state.index (g, p);
                state.synth[k] = chosen == emptyPad ? 0 : -1;   // 0 = aucun instrument (« None » du pilote)
                state.samples[k].clear();
                state.soundLabel[k].clear();             // V6r : nom automatique
                state.soundArp[k] = {};                  // V6s : pas d'Arp
                noteRepeat->setArp ((int) k, {});
            }
            syncSamples();
            refreshAll();
        }
    });
    connect (pads, &PadGrid::midiDropped, this, &MainWindow::importMidi);
    connect (pads, &PadGrid::soundDropped, this, &MainWindow::soundDropMenu);
    connect (pads, &PadGrid::filesDropped, this, [this] (int pad, const QStringList& files)
    {
        if (session::isInstrumentPath (files.first()))   // instrument SFZ / Decent Sampler
            return importInstrument (files.first(), pad);
        // Un fichier = ce pad ; plusieurs = ce pad et les suivants (par ordre de nom)
        for (int k = 0; k < files.size() && pad + k <= 16; ++k)
            setPadSample (state.group, pad + k, files[k]);
        selectSound (pad);
    });
    connect (piano, &PianoKeys::noteOn, this, [this] (int n, int v) { playKey (n, v, true); piano->setHeld (n, true); });
    connect (piano, &PianoKeys::noteOff, this, [this] (int n) { playKey (n, 0, false); piano->setHeld (n, false); });

    // --- transport
    connect (transport, &Transport::beat, this, [this] (int b)
    {
        beatShown = b;
        QString dots;
        for (int i = 0; i < 4; ++i)
            dots += i == b ? QStringLiteral ("● ") : QStringLiteral ("○ ");
        beatLabel->setText (dots.trimmed());
        if (maschine)
            maschine->updateScreens();
    });
    connect (transport, &Transport::played, this, [this] (int g, int snd, int note, int gateMs)
    {
        if (auto* d = qobject_cast<LoopDialog*> (openLoopDialog); d && d->groupIndex() == g && d->soundIndex() == snd)
            d->notePlayedFor (std::max (10, gateMs));   // editeur de sample : curseur de lecture
        if (g == state.group && snd == state.sound)  // le son choisi : ses notes s'allument
            keyboardView->flash (note, gateMs);
    });
    connect (transport, &Transport::row, this, [this] (int r)
    {
        refreshCounter (r);                          // compteur de lecture
        const int local = sequencer.localRow (state.group, r);   // ligne dans le pattern du groupe
        patternView->setPlayRow (local);
        pianoRoll->setPlayRow (local);
        tracker->setPlayRow (local);
        rollTracker->setPlayRow (local);
        stepView->setPlayRow (local);
        stepPlayRow = local;                         // lot 4 : mode STEP de la Maschine
        if (stepMode && maschine)
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
        if (patternBar)
            patternBar->refresh();                   // pattern en attente : il vient de commencer ?
    });
    connect (transport, &Transport::playingChanged, this, [this] (bool on)
    {
        if (! on)
        {
            state.audition = -1;                     // fin de l'ecoute : tous les groupes rejouent
            if (! ((exportRun.phase == 2 || exportRun.phase == 3) && transport->reachedSongEnd()))   // V6j : export : la queue sonne
                engine->stopNotes();                 // 03/12 : les notes longues du pattern s'arretent aussi
            if (keyboardView)
                keyboardView->clearFlashes();        // et le clavier de l'ecran s'eteint
        }
        QTimer::singleShot (0, this, [this]          // Play / Stop des listes
        {
            if (patternManagerRefresh)
                patternManagerRefresh();
            if (sceneListRefresh)
                sceneListRefresh();
        });
        patternView->setPlaying (on);
        pianoRoll->setPlaying (on);
        tracker->setPlaying (on);
        rollTracker->setPlaying (on);
        stepView->setPlaying (on);
        for (auto& t : takeSaved)                     // nouvelle prise a chaque lecture
            t = false;
        playButton->setChecked (on);
        playButton->setText (on ? QStringLiteral ("\u275A\u275A") : QStringLiteral ("\u25B6"));   // pause / lecture
        if (! on)
            beatLabel->setText (QStringLiteral ("○ ○ ○ ○"));
        refreshMaschine();
    });

    // --- moteur audio
    connect (engine, &EngineLink::stateChanged, this, &MainWindow::refreshEngine);
    connect (engine, &EngineLink::stateChanged, this, [this] { syncSamples(); syncMutes(); });   // moteur pret
    connect (engine, &EngineLink::sampleError, this, [this] (const QString& path)
    {
        statusBar()->showMessage (tr ("Unreadable sample: %1").arg (QFileInfo (path).fileName()), 4000);
    });
    connect (engine, &EngineLink::meters, mixer, &MixerView::setLevels);
    connect (engine, &EngineLink::soundMeters, soundMixer, &MixerView::setSoundLevels);
    connect (engine, &EngineLink::stopped, this, [this] (const QString& why)
    {
        setEngineText (why);
        sentSamples = {};                              // un moteur relance ne connait plus rien
        sentLoops = {};
        sentReverse.fill (-1);
        sentAudio.fill (-1);
        sentMuted.fill (-1);
        sentClips = {};                                // blocs du Multi : a redonner au moteur relance
        sentSpots = {};
        sentClipTracks = {};                           // O2 : pistes et places du Multi, tout a renvoyer
        sentClipSpots = {};
    });
    connect (engine, &EngineLink::soundEnded, this, [this] (int g, int snd)
    {   // V5f : un son Audio SP est arrive au bout du fichier — son pad s'eteint
        const size_t i = (size_t) session::State::index (g, snd);
        if (state.spLatched[i].exchange (false))
            refreshSpLoops();
    });
    connect (engine, &EngineLink::crashed, this, &MainWindow::restartAfterCrash);
    connectFx();                                     // effets en insert dans le Mixer (V5b)
    if (opts.engine && ! engine->start (settings.value ("output").toString()))
        setEngineText (engine->error());

    // --- MIDI : ports et horloge envoyes au moteur des qu'il repond ; notes et controles recus
    loadMidi();
    connect (engine, &EngineLink::stateChanged, this, [this] { if (! midiSetupSent) sendMidiSetup(); });
    connect (engine, &EngineLink::stopped, this, [this] { midiSetupSent = false; });
    connect (engine, &EngineLink::midiNote, this, &MainWindow::onMidiNote);
    connect (engine, &EngineLink::pluginLoaded, this, [this] (int g, int snd, const QString& name, const QString& error)
    {
        const int slot = g * 16 + snd - 1;
        if (! error.isEmpty())
        {
            QMessageBox::warning (this, tr ("Plugin"), tr ("%1 (%2 %3) could not be opened:\n%4")
                                      .arg (name.isEmpty() ? tr ("The plugin") : name, groupName (g)).arg (snd, 2, 10, QChar ('0')).arg (error));
            pendingPluginWindow = -1;
            return;
        }
        statusBar()->showMessage (tr ("Plugin %1 loaded on %2 %3").arg (name, groupName (g)).arg (snd, 2, 10, QChar ('0')), 3000);
        if (slot == pendingPluginWindow)             // nouveau plugin : sa fenetre s'ouvre (sauf s'il est marque)
        {
            pendingPluginWindow = -1;
            openPluginWindow (g, snd, false);
        }
    });
    connect (engine, &EngineLink::instrumentLoaded, this, [this] (int g, int snd, int zones, double mb, const QStringList& missing, const QString& error)
    {
        const QString name = padName (g, snd);
        if (zones > 0 && missing.isEmpty() && error.isEmpty())
        {
            statusBar()->showMessage (tr ("%1: %2 samples, %3 MB").arg (name).arg (zones).arg (mb, 0, 'f', 0), 4000);
            return;
        }
        // Un kit envoie 16 pads : un seul message
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - lastInstrumentWarning < 3000)
            return;
        lastInstrumentWarning = now;
        QString text = zones > 0 ? tr ("%1 is loaded, but some samples are missing.").arg (name)
                                 : tr ("%1 could not be loaded.").arg (name);
        if (! missing.isEmpty())
            text += "\n\n" + tr ("Missing files (they must be next to the instrument file):") + "\n" + missing.mid (0, 8).join ("\n")
                    + (missing.size() > 8 ? "\n..." : "");
        if (! error.isEmpty())
            text += "\n\n" + error;
        QMessageBox::warning (this, tr ("Instrument"), text);
    });
    connect (engine, &EngineLink::midiCc, this, &MainWindow::onMidiCc);
    connect (engine, &EngineLink::midiClock, this, [this] (double bpm)
    {
        if (QSettings().value ("midi/clock", 0).toInt() == 2 && bpm >= 40 && bpm <= 300)
            bpmBox->setValue (qRound (bpm));         // horloge recue : le tempo suit
    });
    connect (engine, &EngineLink::midiTransport, this, [this] (bool play)
    {
        if (QSettings().value ("midi/clock", 0).toInt() != 2 || ! QSettings().value ("midi/startStop", true).toBool())
            return;
        if (play && ! transport->playing())
            transport->play();
        else if (! play && transport->playing())
            stopPressed();
    });
    // 08/12 : volume des sons -> moteur (seulement ce qui change ; tout au (re)demarrage du moteur)
    auto* soundVolumeTimer = new QTimer (this);
    connect (soundVolumeTimer, &QTimer::timeout, this, [this] { syncSoundVolumes(); });
    soundVolumeTimer->start (40);
    auto* clockTimer = new QTimer (this);            // lecture / tempo -> horloge MIDI envoyee
    connect (clockTimer, &QTimer::timeout, this, [this]
    {
        const bool playing = transport->playing();
        const double bpm = bpmBox->value();
        if (playing != sentPlaying || bpm != sentBpm)
        {
            sentPlaying = playing;
            sentBpm = bpm;
            engine->setTransport (playing, bpm);
        }
    });
    clockTimer->start (20);

    // --- Maschine
    maschine = new MaschineLink (this);
    maschine->setPadHandler ([this] (int pad, int vel, bool down) { playPad (pad, vel, down); });
    connect (maschine, &MaschineLink::pad, this, [this] (int pad, int, bool down)
    {
        if (stepMode && ! patternHeld && ! sceneHeld)   // lot 4 : STEP : le pad est un pas (pas un son)
        {
            maschine->updateLights();
            return;
        }
        loopDialogPad (pad, down);
        pads->flash (pad, down);
        if (down && ! padKeyboard)                   // KEYBOARD / CHORDS : le son joue reste le meme
            selectSound (pad);
        maschine->updateLights();
    });
    connect (maschine, &MaschineLink::button, this, &MainWindow::onMaschineButton);
    connect (maschine, &MaschineLink::knob, this, &MainWindow::soundKnob);
    connect (maschine, &MaschineLink::jog, this, [this] (int d)
    {
        if (maschine->property ("tempoHeld").toBool())
            bpmBox->setValue (bpmBox->value() + d);
        else if (maschine->property ("swingHeld").toBool())   // SWING tenu + molette : swing
        {
            swingBox->setValue (swingBox->value() + d);
            toast (QString ("SWING %1 %").arg (swingBox->value()));
        }
        else if (maschine->property ("tapHeld").toBool())
        {
            metroVolume->setValue (metroVolume->value() + 4 * d);
            tapTurned = true;
        }
        else
            selectSound (qBound (1, state.sound + d, 16));
    });
    connect (maschine, &MaschineLink::statusChanged, this, [this] { setMaschineText (maschine->status()); refreshMaschineButton(); });
    maschine->setLightPainter ([this] (fc::Mk3Lights& l)
    {
        const int g = state.group, hue = groupHue (g);
        const bool gridPads = (patternHeld || sceneHeld) && gridOnScreen;   // Scene Grid : scenes / patterns
        const seq::Scene gs = sequencer.scene (gridScene);
        for (int p = 1; p <= 16 && gridPads; ++p)
        {
            if (sceneHeld)                            // la scene choisie vive, les pleines douces
            {
                const int i = patternBar->sceneBank * seq::kSlotsPerBank + p - 1;
                const seq::Scene s = sequencer.scene (i);
                l.setPad (p, seq::sceneColor (i, s.color).hsvHue(), i == gridScene ? fc::Shade::Bright : s.used ? fc::Shade::Dim : fc::Shade::Off);
            }
            else                                      // patterns du groupe : dans la scene = vif
            {
                const int i = patternBar->patternBank * seq::kSlotsPerBank + p - 1;
                l.setPad (p, hue, gs.used && gs.pattern[(size_t) g] == i ? fc::Shade::Bright
                                  : sequencer.hasPattern (g, i) ? fc::Shade::Dim : fc::Shade::Off);
            }
        }
        const bool stepPads = noteRepeat->menu && nrPage == 2 && ! gridPads;   // V6p : page STEPS : les pas
        if (stepPads)
        {
            const session::ArpPattern& ap = state.soundArp[(size_t) currentSoundIndex()].pattern;   // V6s : le son choisi
            const int playing = noteRepeat->shownStep (currentSoundIndex());
            for (int p = 1; p <= 16; ++p)
            {
                const bool inside = p <= ap.count, on = inside && ap.steps[(size_t) (p - 1)].on;
                l.setPad (p, hue, p - 1 == playing || p - 1 == nrStep ? fc::Shade::Bright : on ? fc::Shade::Dim : fc::Shade::Off);
            }
        }
        const bool seqPads = stepMode && ! gridPads && ! stepPads && ! selectHeld;   // lot 4 : mode STEP
        if (seqPads)
        {
            const seq::Pattern pat = sequencer.pattern (g);
            const int page = stepPage() * 16, t = state.sound - 1;
            for (int p = 1; p <= 16; ++p)
            {
                const int r = page + stepOfPad (p);
                if (r >= pat.length)
                    l.setPad (p, hue, fc::Shade::Off);
                else if (transport->playing() && r == stepPlayRow)
                    l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
                else
                    l.setPad (p, hue, pat.rows[(size_t) r][(size_t) t].empty() ? fc::Shade::Off : fc::Shade::Bright);
            }
        }
        for (int p = 1; p <= 16 && ! gridPads && ! stepPads && ! seqPads; ++p)   // son coupe : eteint ; solo : vif
        {
            const char tag = state.soundTag (g, p);
            if (padChords)                            // mode CHORDS : pads avec accord doux, le 1er vif
            {
                l.setPad (p, hue, padChordKey (p) < 1 ? fc::Shade::Off : p == 1 ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            if (padKeyboard)                          // mode KEYBOARD : toniques vives, autres notes douces
            {
                const bool playable = state.hasInstrument[(size_t) state.index (g, state.sound)];
                l.setPad (p, hue, ! playable ? fc::Shade::Off
                                  : (padNote (p) - keySettings.root) % 12 == 0 ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            if (state.spLatched[(size_t) state.index (g, p)])   // Loop SP en marche : le pad clignote
            {
                l.setPad (p, hue, spPhase ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            l.setPad (p, hue, tag == 'M' || tag == 'm' || ! state.hasInstrument[(size_t) state.index (g, p)] ? fc::Shade::Off
                              : p == state.sound || tag == 'S' ? fc::Shade::Bright : fc::Shade::Dim);
        }
        const int bank = g / 8 * 8;
        for (int i = 0; i < 8; ++i)
            l.setGroup (i, groupHue (bank + i), ! state.groupAudible (bank + i) ? fc::Shade::Off
                                               : bank + i == g || state.groupSolo[(size_t) (bank + i)] ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("mute", muteHeld ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("solo", soloHeld ? fc::Shade::Bright : fc::Shade::Dim);
        // Vues de l'app et nouveautes : vif = la vue affichee
        auto shown = [] (QWidget* w) { return w && ! w->visibleRegion().isEmpty(); };
        l.setButton ("pattern", patternHeld || shown (patternView) ? fc::Shade::Bright : fc::Shade::Dim);
        {
            bool anyScene = false;                   // SCENE : vif tenu ou scene en cours, doux s'il y en a
            for (int i = 0; i < seq::kPatternSlots && ! anyScene; ++i)
                anyScene = sequencer.scene (i).used;
            l.setButton ("scene", sceneHeld || shown (sceneView) || sequencer.currentScene() >= 0 ? fc::Shade::Bright
                                  : anyScene ? fc::Shade::Dim : fc::Shade::Off);
        }
        l.setButton ("swing", state.swing.load() > 0 ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("arranger", shown (songView) || sequencer.songMode() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("events", shown (pianoRoll) ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("mixer", shown (mixer) ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("keyboard", padKeyboard && ! padChords ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("chords", padChords ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("pad_mode", padKeyboard ? fc::Shade::Dim : fc::Shade::Bright);
        l.setButton ("plug_in", shown (soundUi.title) ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("variation", fc::Shade::Dim);
        l.setButton ("sampling", fc::Shade::Dim);
        l.setButton ("play", transport->playing() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("stop", fc::Shade::Dim);
        l.setButton ("restart", fc::Shade::Dim);
        l.setButton ("rec", recButton->isChecked() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("tap", transport->metronome() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("tempo", fc::Shade::Dim);
        l.setButton ("shift", fc::Shade::Dim);
        l.setButton ("step", stepMode ? fc::Shade::Bright : fc::Shade::Dim);   // lot 4
        // lot 7 (09/12) : SELECT eclaire quand SELECT + pad a une fonction (Keyboard, Chords, STEP,
        // vue Song) ; vif quand il est tenu
        l.setButton ("select", selectHeld ? fc::Shade::Bright
                               : padKeyboard || stepMode || shown (songView) ? fc::Shade::Dim : fc::Shade::Off);
        if (stepMode)
        {
            l.setButton ("nav_prev", fc::Shade::Dim);
            l.setButton ("nav_next", fc::Shade::Dim);
        }
    });
    mainScreenPainter = [this] (fc::Canvas& left, fc::Canvas& right)
    {
        const QColor acc = groupColor (state.group);
        // V6f1 : modes KEYBOARD et CHORDS : l'ecran gauche montre la note ou l'accord de chaque pad,
        // allume tant qu'on le joue (meme disposition que les pads : 13-16 en haut)
        if (stepMode && ! selectHeld)                // lot 4 : mode STEP : les 16 pas de la page
            paintStepScreen (left, acc);
        else if (padKeyboard)
            paintKeyboardScreen (left, acc);
        else
        {
        // Ecran gauche : les 16 sons du groupe, comme les pads
        left.fill (fc::kBlack);
        left.fillRect (0, 0, 480, 26, rgb (acc));
        left.text (8, 5, "FUZZY JOHN  DAW PULSES", fc::kBlack);
        const std::string groupText = ("Group " + groupTitle (state, state.group)).toStdString();
        left.text (480 - 8 - fc::Canvas::textWidth (groupText), 5, groupText, fc::kBlack);
        for (int p = 1; p <= 16; ++p)
        {
            const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 58;
            const bool chosen = p == state.sound;
            left.fillRect (x, y, 110, 50, chosen ? rgb (acc) : fc::Rgb { 26, 26, 34 });
            left.frameRect (x, y, 110, 50, rgb (acc.darker (150)));
            // Numero du pad petit, en haut a gauche (gris) ; nom du sample centre, sur 2 lignes s'il le faut
            const fc::Rgb ink = chosen ? fc::kBlack : fc::kWhite;
            left.text (x + 3, y + 2, QString ("%1").arg (p, 2, 10, QChar ('0')).toStdString(),
                       chosen ? fc::Rgb { 40, 40, 40 } : fc::Rgb { 120, 120, 130 });
            if (state.soundArp[(size_t) state.index (state.group, p)].on)   // V6s : repere ARP, en haut a droite
                left.text (x + 110 - 3 - fc::Canvas::textWidth ("ARP"), y + 2, "ARP",
                           chosen ? fc::Rgb { 20, 20, 20 } : fc::Rgb { 140, 200, 255 });
            const int perLine = 13;                      // 13 caracteres de 8 px dans 110 px
            QString name = padLabel (p).simplified();
            QStringList lines;
            if (name.size() <= perLine)
                lines << name;
            else
            {
                int cut = (int) name.left (perLine + 1).lastIndexOf (' ');   // couper a un espace si possible
                if (cut <= 0)
                    cut = perLine;
                lines << name.left (cut).trimmed() << name.mid (cut).trimmed().left (perLine);
            }
            const int top = lines.size() == 1 ? y + 21 : y + 15;
            for (int k = 0; k < lines.size(); ++k)
            {
                const std::string t = lines[k].toStdString();
                left.text (x + (110 - fc::Canvas::textWidth (t)) / 2, top + k * 14, t, ink);
            }
        }
        }
        // Ecran droit, PATTERN ou SCENE tenu : les 16 noms de la banque, places comme les pads
        if (patternHeld || sceneHeld)
        {
            const bool scenes = sceneHeld;
            const int bank = scenes ? patternBar->sceneBank : patternBar->patternBank;
            const int g = state.group;
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            const bool grid = gridOnScreen;          // Scene Grid : la scene choisie et son contenu
            const seq::Scene gs = sequencer.scene (gridScene);
            const std::string head = grid ? (scenes ? QString ("SCENE GRID  S%1  bank %2/4").arg (gridScene + 1).arg (bank + 1)
                                                    : QString ("S%1 + PATTERNS %2  bank %3/4").arg (gridScene + 1).arg (groupTitle (state, g)).arg (bank + 1)).toStdString()
                                          : scenes ? QString ("SCENES  bank %1/4").arg (bank + 1).toStdString()
                                                   : QString ("PATTERNS %1  bank %2/4").arg (groupTitle (state, g)).arg (bank + 1).toStdString();
            right.text (8, 5, head, fc::kBlack);
            const int nowIndex = grid ? (scenes ? gridScene : gs.used ? gs.pattern[(size_t) g] : -1)
                                      : scenes ? sequencer.currentScene() : (sequencer.groupOff (g) ? -1 : sequencer.currentPattern (g));
            const int queued = scenes || grid ? -1 : sequencer.queuedPattern (g);
            for (int k = 0; k < 16; ++k)
            {
                const int pad = 13 + k % 4 - 4 * (k / 4);   // pad 13 en haut a gauche
                const int i = bank * 16 + pad - 1;
                const int x = 4 + (k % 4) * 119, y = 32 + (k / 4) * 60;
                const bool used = scenes ? sequencer.scene (i).used : sequencer.hasPattern (g, i);
                const bool now = i == nowIndex;
                right.fillRect (x, y, 112, 54, now ? rgb (acc) : used ? fc::Rgb { 44, 44, 54 } : fc::Rgb { 18, 18, 22 });
                if (i == queued)                     // en attente : cadre blanc
                {
                    right.fillRect (x, y, 112, 2, fc::kWhite);
                    right.fillRect (x, y + 52, 112, 2, fc::kWhite);
                    right.fillRect (x, y, 2, 54, fc::kWhite);
                    right.fillRect (x + 110, y, 2, 54, fc::kWhite);
                }
                const fc::Rgb ink = now ? fc::kBlack : used ? fc::kWhite : fc::Rgb { 90, 90, 100 };
                const std::string num = (scenes ? QString ("S%1").arg (i + 1) : QString::number (i + 1)).toStdString();
                right.text (x + 4, y + 4, num, ink);
                if (used)
                {
                    QString name = scenes ? QString::fromStdString (sequencer.scene (i).name) : QString::fromStdString (sequencer.patternName (g, i));
                    if (name.isEmpty() && ! scenes)
                        name = QString ("Pat%1").arg (i + 1);
                    if (scenes && sequencer.scene (i).locked)
                        right.text (x + 112 - 4 - fc::Canvas::textWidth ("LOCK"), y + 4, "LOCK", ink);
                    const std::string t = name.left (13).toStdString();
                    right.text (x + (112 - fc::Canvas::textWidth (t)) / 2, y + 26, t, ink);
                }
            }
            return;
        }
        // Ecran droit, vue Song montree (ARRANGER) : le morceau, comme le pilote
        if (arrangerMode)
        {
            const auto song = sequencer.song();
            int total = 0;
            for (const auto& e : song)
                total += sequencer.entryRows (e);
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, QString ("ARRANGER  %1 bars").arg (total / double (seq::kRowsPerBar)).toStdString(), fc::kBlack);
            right.text (8, 34, ((sequencer.songMode() ? QString ("SONG ON   ") : QString ("SONG off  "))
                                   + (sequencer.songLoop() ? "LOOP" : "no loop") + (songHalf ? "   HALF" : "")).toStdString(), fc::kWhite);
            if (song.empty())
                right.text (8, 70, "Empty song: SELECT + pad = add a scene", fc::kWhite);
            int playEntry = -1, playRow = 0;
            if (transport->playing() && sequencer.songMode())
                sequencer.songPosition (playEntry, playRow);
            const int sel = std::clamp (songView->selected, 0, std::max (0, (int) song.size() - 1));
            const int first = std::clamp (sel - 3, 0, std::max (0, (int) song.size() - 8));
            for (int k = 0; k < 8 && first + k < (int) song.size(); ++k)
            {
                const int i = first + k;
                const auto& e = song[(size_t) i];
                const int y = 56 + k * 26;
                if (i == sel)
                    right.fillRect (0, y - 3, 480, 24, fc::Rgb { 60, 60, 72 });
                const QString name = QString::fromStdString (sequencer.scene (e.scene).name);
                const QString len = e.bars > 0 ? QString ("%1 bars").arg (e.bars) : QString ("x%1").arg (e.repeats);
                right.text (8, y, QString ("%1%2  S%3 %4   %5").arg (i == playEntry ? "> " : "  ").arg (i + 1, 2)
                                      .arg (e.scene + 1).arg (name).arg (len).toStdString(),
                            i == playEntry ? rgb (acc) : fc::kWhite);
            }
            return;
        }
        // V6j : export en cours : pourcentage en grand, STOP annule
        if (exportRun.phase > 0)
        {
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, "EXPORT AUDIO", fc::kBlack);
            const std::string n = std::to_string ((int) std::lround (exportProgress() * 100)) + " %";
            right.text (240 - fc::Canvas::textWidth (n, 6) / 2, 70, n, fc::kWhite, 6);
            right.fillRect (40, 150, 400, 10, fc::Rgb { 40, 40, 48 });
            right.fillRect (40, 150, (int) (400 * exportProgress()), 10, rgb (acc));
            right.text (240 - fc::Canvas::textWidth ("STOP = CANCEL", 2) / 2, 210, "STOP = CANCEL", fc::Rgb { 230, 60, 60 }, 2);
            return;
        }
        // V6g : decompte avant REC : 4 3 2 1 en grand
        if (countInBeat >= 0)
        {
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, "COUNT-IN", fc::kBlack);
            const std::string n = std::to_string (std::max (1, 5 - countInBeat));
            right.text (240 - fc::Canvas::textWidth (n, 8) / 2, 60, n, fc::kWhite, 8);
            right.text (240 - fc::Canvas::textWidth ("REC", 2) / 2, 210, "REC", fc::Rgb { 230, 60, 60 }, 2);
            return;
        }
        // V6g : onglet Multi a l'ecran : les volumes des 8 pistes que reglent les encodeurs
        if (multiShown())
        {
            const int first = maschineShift ? 8 : 0;
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, QString ("MULTI  tracks %1-%2  (Shift: %3-%4)").arg (first + 1).arg (first + 8)
                                  .arg (first == 0 ? 9 : 1).arg (first == 0 ? 16 : 8).toStdString(), fc::kBlack);
            if (state.anyPadSolo() || state.multiSolo)   // V6i : temoin SOLO
            {
                right.fillRect (276, 3, 44, 20, fc::kBlack);
                right.text (282, 5, "SOLO", fc::Rgb { 232, 192, 64 });
            }
            // V6h : mode Song : la scene qui joue (a l'arret : celle du curseur), a droite du titre
            if (const std::vector<seq::SongEntry> song = sequencer.song(); sequencer.songMode() && ! song.empty())
            {
                int entry = sequencer.songFrom(), row = 0;
                if (transport->playing())
                    sequencer.songPosition (entry, row);
                if (entry >= 0 && entry < (int) song.size())
                {
                    const int sc = song[(size_t) entry].scene;
                    std::string name = QString ("S%1 %2").arg (sc + 1)
                                           .arg (QString::fromStdString (sequencer.scene (sc).name).left (10)).trimmed().toStdString();
                    const int w = fc::Canvas::textWidth (name, 1);
                    right.fillRect (472 - w - 6, 3, w + 6, 20, fc::kBlack);
                    right.text (472 - w - 3, 5, name, rgb (acc));
                }
            }
            for (int k = 0; k < 8; ++k)
            {
                const int t = first + k;
                const int y = 32 + k * 30;
                if (t >= state.multi.size())
                {
                    right.text (8, y + 6, QString ("%1  -").arg (t + 1, 2).toStdString(), fc::Rgb { 70, 70, 80 });
                    continue;
                }
                const session::MultiTrack& tr = state.multi[t];
                const bool hot = t == multiKnobTrack;
                if (hot)
                    right.fillRect (0, y, 480, 28, fc::Rgb { 44, 44, 56 });
                right.text (8, y + 6, QString ("%1 %2").arg (t + 1, 2).arg (tr.name.left (12)).toStdString(),
                            tr.mute ? fc::Rgb { 96, 136, 210 } : fc::kWhite);
                const int bx = 150, bw = 180;
                right.fillRect (bx, y + 10, bw, 8, fc::Rgb { 40, 40, 48 });
                right.fillRect (bx, y + 10, bw * tr.volume / 127, 8, hot ? rgb (acc) : fc::Rgb { 150, 150, 165 });
                right.fillRect (bx + bw * 100 / 127, y + 6, 1, 16, fc::Rgb { 120, 120, 130 });   // repere 100
                right.text (bx + bw + 10, y + 6, MultiView::volumeText (tr.volume).toStdString(), hot ? rgb (acc) : fc::kWhite);
            }
            return;
        }
        // Ecran droit : transport
        right.fill (fc::kBlack);
        right.fillRect (0, 0, 480, 26, rgb (acc));
        right.text (8, 5, "TRANSPORT", fc::kBlack);
        if (state.anyPadSolo() || state.multiSolo)       // V6i : temoin SOLO
        {
            right.fillRect (422, 3, 44, 20, fc::kBlack);
            right.text (428, 5, "SOLO", fc::Rgb { 232, 192, 64 });
        }
        right.text (8, 50, QString ("%1 BPM").arg (transport->bpm(), 0, 'f', 0).toStdString(), fc::kWhite, 3);
        right.text (8, 120, transport->playing() ? "PLAY" : "STOP", transport->playing() ? rgb (acc) : fc::kWhite, 2);
        for (int i = 0; i < 4; ++i)
            right.fillRect (200 + i * 40, 122, 28, 28, transport->playing() && i == beatShown ? rgb (acc) : fc::Rgb { 40, 40, 48 });
        {
            // Scene en cours et pattern du groupe choisi (noms)
            const int sc = sequencer.currentScene();
            const QString sceneText = sc < 0 ? QString ("-")
                                    : QString ("S%1 %2").arg (sc + 1).arg (QString::fromStdString (sequencer.scene (sc).name));
            right.text (8, 92, ("SCENE   " + sceneText.trimmed()).toStdString(), fc::kWhite);
            const int g = state.group;
            const int pi = sequencer.currentPattern (g);
            QString pn = QString::fromStdString (sequencer.patternName (g, pi));
            if (pn.isEmpty())
                pn = QString ("Pat%1").arg (pi + 1);
            const QString patText = sequencer.groupOff (g) ? QString ("off") : QString ("%1 %2").arg (pi + 1).arg (pn);
            right.text (8, 160, QString ("PATTERN %1 : %2").arg (groupTitle (state, g), patText).toStdString(), fc::kWhite);
        }
        right.text (8, 180, QString ("Metronome %1  vol %2").arg (transport->metronome() ? "ON" : "OFF")
                                .arg (transport->metronomeVolume()).toStdString(), fc::kWhite);
        right.text (8, 204, QString ("Keyboard : sound %1, octave %2").arg (state.sound.load())
                                .arg (state.octave.load()).toStdString(), fc::Rgb { 170, 170, 170 });
        // Bas : message de 2 s, sinon le mode du son choisi
        const bool showToast = QDateTime::currentMSecsSinceEpoch() < toastUntil;
        const QString bottom = showToast ? toastText
                             : QString ("Sound %1 : %2").arg (state.sound.load(), 2, 10, QChar ('0'))
                                   .arg (QStringList { "ONE-SHOT", "GATE", "LOOP", "LOOP SP" }.value (state.mode (state.group, state.sound), "GATE"));
        right.text (8, 244, bottom.toStdString(), showToast ? rgb (acc) : fc::Rgb { 140, 140, 140 }, showToast ? 2 : 1);
    };
    maschine->setScreenPainter ([this] (fc::Canvas& left, fc::Canvas& right)   // V6o : + Note Repeat
    {
        mainScreenPainter (left, right);
        paintNoteRepeat (left, right);
    });
    if (opts.maschine)
        maschine->open();
    setMaschineText (opts.maschine ? maschine->status() : tr ("Maschine: not opened (--no-maschine)"));

    // lot 5 (09/12) : la barre d'etat existe des le depart ; avant, elle naissait au 1er message
    // (chargement d'un titre, un toast...) et toute la fenetre se tassait d'environ 22 px
    statusBar()->setSizeGripEnabled (false);
    qApp->installEventFilter (this);                 // clavier de l'ordinateur, ou que soit le focus
    pads->setFocusPolicy (Qt::StrongFocus);
    pads->setFocus();
    selectGroup (settings.value ("group", 0).toInt());
    selectSound (state.sound);
    updateKeyLabels();
    refreshEngine();
}

bool MainWindow::multiShown() const
{
    // isVisible : son onglet est le courant et son panneau est montre (un onglet cache = invisible)
    return multiView && multiView->isVisible() && multiView->width() > 0;
}

void MainWindow::multiKnob (int index, int delta)
{
    // V6g : onglet Multi a l'ecran : encodeurs 1-8 = volume des pistes 1-8 (Shift : 9-16)
    const int t = index + (maschineShift ? 8 : 0);
    if (t < 0 || t >= state.multi.size())
    {
        toast (QString ("MULTI : no track %1").arg (t + 1));
        return;
    }
    session::MultiTrack& tr = state.multi[t];
    const int v = std::clamp (tr.volume + delta, 0, 127);
    multiKnobTrack = t;
    if (v != tr.volume)
    {
        tr.volume = v;
        syncMultiTimeline();
        multiView->update();
    }
    toast (QString ("%1 : %2").arg (tr.name, MultiView::volumeText (tr.volume)));
    statusBar()->showMessage (tr.name + " : volume " + MultiView::volumeText (tr.volume), 2000);
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::startCountIn()
{
    // V6g : decompte du metronome : 4 temps (le 1er accentue), puis l'enregistrement et la lecture
    // demarrent ensemble. Pendant la lecture, REC arme directement (pas de decompte).
    if (transport->playing())
    {
        recButton->setChecked (true);
        return;
    }
    if (countInBeat >= 0)
        return;                                       // deja en cours
    {
        const QSignalBlocker b (recButton);           // REC arme sans relancer le decompte
        recButton->setChecked (true);
    }
    recArmed = true;
    for (auto& t : takeSaved)
        t = false;
    countInBeat = 0;
    countInTimer.setTimerType (Qt::PreciseTimer);
    countInTimer.setInterval ((int) std::lround (60000.0 / std::max (20.0, transport->bpm())));
    auto beat = [this]
    {
        if (countInBeat >= 4)
        {
            countInTimer.stop();
            countInBeat = -1;
            transport->play();                        // fin du 4e temps : REC + lecture
            refreshMaschine();
            return;
        }
        engine->click (countInBeat == 0, std::max (60, transport->metronomeVolume()));
        const int shown = 4 - countInBeat;
        statusBar()->showMessage (tr ("Count-in %1...").arg (shown), 1500);
        toast (QString ("COUNT-IN %1").arg (shown));
        ++countInBeat;
        refreshMaschine();
    };
    countInTimer.disconnect();
    connect (&countInTimer, &QTimer::timeout, this, beat);
    beat();                                           // 1er temps tout de suite
    countInTimer.start();
}

bool MainWindow::cancelCountIn()
{
    if (countInBeat < 0)
        return false;
    countInTimer.stop();
    countInBeat = -1;
    statusBar()->showMessage (tr ("Count-in cancelled"), 1500);
    toast ("COUNT-IN CANCELLED");
    refreshMaschine();
    return true;
}

void MainWindow::paintKeyboardScreen (fc::Canvas& left, const QColor& acc) const
{
    // V6f1 : ecran gauche de la Maschine en mode KEYBOARD (notes) ou CHORDS (accords)
    static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const bool chords = padChords;
    const int g = state.group;
    const bool playable = state.hasInstrument[(size_t) state.index (g, state.sound)];
    left.fill (fc::kBlack);
    left.fillRect (0, 0, 480, 26, rgb (acc));
    const QString what = chords ? "CHORDS  " + music::chordLabel (keySettings)
                                : QString ("KEYBOARD  %1 %2").arg (roots[((keySettings.root % 12) + 12) % 12])
                                      .arg (music::scaleLabel (keySettings.scale).section (':', -1).trimmed());
    const std::string head = what.left (36).toStdString();
    left.text (8, 5, head, fc::kBlack);
    const std::string snd = QString ("%1").arg (state.sound.load(), 2, 10, QChar ('0')).toStdString();
    left.text (480 - 8 - fc::Canvas::textWidth (snd), 5, snd, fc::kBlack);
    for (int p = 1; p <= 16; ++p)
    {
        const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 58;
        QString label;
        bool tonic = false;
        if (chords)
        {
            if (padChordKey (p) >= 1)
                label = padChordLabel (p);
        }
        else
        {
            const int note = padNote (p);
            label = noteName (note);
            tonic = ((note - keySettings.root) % 12 + 12) % 12 == 0;
        }
        const bool empty = label.isEmpty() || label == "-" || ! playable;
        const bool lit = padKey[(size_t) p] > 0;     // pad tenu : sa note / son accord sonne
        left.fillRect (x, y, 110, 50, lit ? rgb (acc) : empty ? fc::Rgb { 16, 16, 20 } : fc::Rgb { 26, 26, 34 });
        left.frameRect (x, y, 110, 50, tonic && ! lit ? rgb (acc) : rgb (acc.darker (150)));
        if (tonic && ! lit)                          // tonique : cadre double, comme les pads vifs
            left.frameRect (x + 1, y + 1, 108, 48, rgb (acc));
        left.text (x + 3, y + 2, QString ("%1").arg (p, 2, 10, QChar ('0')).toStdString(),   // numero du pad, petit
                   lit ? fc::Rgb { 40, 40, 40 } : fc::Rgb { 100, 100, 110 });
        if (label.isEmpty())
            label = "-";
        const std::string t = label.left (13).toStdString();
        const int scale = fc::Canvas::textWidth (t, 2) <= 104 ? 2 : 1;   // gros si ca tient
        const fc::Rgb ink = lit ? fc::kBlack : empty ? fc::Rgb { 80, 80, 90 } : tonic ? rgb (acc.lighter (130)) : fc::kWhite;
        left.text (x + (110 - fc::Canvas::textWidth (t, scale)) / 2, y + (50 - 16 * scale) / 2, t, ink, scale);   // centre dans la case
    }
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter (this);
    // V6c : le moteur, le transport et la Maschine sont des enfants de la fenetre : ils sont
    // detruits APRES nos membres. Le moteur, en s'arretant, emet « stopped », et le code qui
    // ecoute ce signal touchait alors des donnees deja detruites (trouve au detecteur memoire :
    // ecriture dans une zone liberee, a chaque fermeture de l'app moteur allume). On coupe donc
    // d'abord toutes leurs liaisons vers cette fenetre.
    for (QObject* o : { (QObject*) engine, (QObject*) transport, (QObject*) maschine })
        if (o != nullptr)
            o->disconnect (this);
    patternManagerRefresh = nullptr;
    sceneListRefresh = nullptr;
    delete patternManagerDialog;                     // avant nos membres (sa fermeture les touche)
    delete sceneListDialog;
}

// ---------------------------------------------------------------------------------------- UI

QWidget* MainWindow::buildTopBar()
{
    auto* bar = new QFrame;
    bar->setObjectName ("topBar");
    auto* row = new QHBoxLayout (bar);
    row->setContentsMargins (12, 6, 12, 6);
    auto* title = new QLabel ("<b>FUZZY JOHN</b> &nbsp;DAW Pulses");
    title->setObjectName ("title");
    statsLabel = new QLabel;
    statsLabel->setObjectName ("stats");
    statsLabel->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    statsLabel->setToolTip (tr ("Computer CPU and memory, audio engine load, memory of this app"));
    projectLabel = new QLabel;
    projectLabel->setObjectName ("projectName");
    projectLabel->setToolTip (tr ("Project (File > Save, Cmd+S)"));
    row->addWidget (title);
    row->addSpacing (18);
    row->addWidget (projectLabel);
    row->addStretch();
    row->addWidget (statsLabel);
    return bar;
}

QWidget* MainWindow::buildGroupBlock()
{
    // 8 boutons de groupe en 2 rangees de 4 (comme la Maschine) + la banque A2-H2
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel (tr ("GROUPS"));
    title->setObjectName ("section");
    bankButton = new QPushButton (tr ("A2 - H2"));
    bankButton->setCheckable (true);
    bankButton->setFocusPolicy (Qt::NoFocus);
    bankButton->setToolTip (tr ("Second bank of groups (Maschine: Shift + group)"));
    connect (bankButton, &QPushButton::clicked, this, [this] (bool bank2)
    {
        selectGroup (state.group % 8 + (bank2 ? 8 : 0));
    });
    head->addWidget (title);
    head->addStretch();
    col->addLayout (head);
    auto* grid = new QGridLayout;
    grid->setSpacing (8);
    for (int i = 0; i < 8; ++i)
    {
        auto* b = new QPushButton;
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (58);                      // toujours la place de 2 lignes (lettre + nom) : rien ne bouge
        b->setAcceptDrops (true);                    // pad ou groupe lache dessus
        b->installEventFilter (this);                // glisser le groupe (copier / deplacer)
        b->setProperty ("groupIndex", i);
        connect (b, &QPushButton::clicked, this, [this, i] { selectGroup (i + (state.group >= 8 ? 8 : 0)); });
        b->setContextMenuPolicy (Qt::CustomContextMenu);   // clic droit : Mute (bleu), Solo (jaune)
        connect (b, &QPushButton::customContextMenuRequested, this, [this, i, b] (const QPoint& p)
        {
            groupContextMenu (i + (state.group >= 8 ? 8 : 0), b->mapToGlobal (p));
        });
        grid->addWidget (b, i / 4, i % 4);
        groupButtons[(size_t) i] = b;
    }
    col->addLayout (grid);
    // Sous les groupes, au centre : tout reactiver et la 2e banque
    auto* tools = new QHBoxLayout;
    tools->addStretch();
    tools->addWidget (muteSoloRow (groupUnmute, groupUnsolo, true));
    tools->addWidget (bankButton);
    tools->addStretch();
    col->addLayout (tools);
    col->addStretch (1);                             // le bloc reste en haut, la barre colle aux groupes
    return panel;
}

QWidget* MainWindow::buildMixer()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    auto* hint = new QLabel (tr ("drag the white line = volume \u00B7 double-click = 100 \u00B7 M = mute \u00B7 S = solo \u00B7 drag the L / R bar = pan (sticks at the center) \u00B7 double-click or Option + click = center \u00B7 FX button = bypass the whole chain \u00B7 FX slot: click = add / open, dot = bypass, drag = reorder, right-click = copy / paste / menu"));
    hint->setObjectName ("hint");
    registerHint (hint, "MIXER");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);   // peut retrecir
    hint->setMinimumWidth (0);
    head->addWidget (muteSoloRow (mixUnmute, mixUnsolo, true));
    mixBankButton = new QPushButton (tr ("A2 - H2"));   // comme le bouton des groupes
    mixBankButton->setCheckable (true);
    mixBankButton->setFocusPolicy (Qt::NoFocus);
    mixBankButton->setToolTip (tr ("Second bank of groups (Cmd+B ; Maschine: Shift + group)"));
    connect (mixBankButton, &QPushButton::clicked, this, [this] { switchBank(); });
    head->addWidget (mixBankButton);
    head->addStretch();
    head->addWidget (hint);
    mixer = new MixerView (state);
    connect (mixer, &MixerView::muteSoloChanged, this, [this] { refreshMuteSolo(); });
    connect (mixer, &MixerView::volumeChanged, this, [this]
    {
        QSettings s;
        for (int g = 0; g < kGroups; ++g)
            s.setValue (QString ("volume/%1").arg (groupName (g)), state.groupVolume[(size_t) g].load());
        s.setValue ("volume/master", state.masterVolume.load());
    });
    col->addLayout (head);
    col->addWidget (mixer, 1);
    return panel;
}

QWidget* MainWindow::buildSoundMixer()
{
    // Onglet Sounds : volume, pan, M / S et vumetre de chacun des 16 sons du groupe choisi
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    col->setContentsMargins (10, 6, 10, 6);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel;
    title->setObjectName ("hint");
    auto* hint = new QLabel (tr ("click a name = play it on the keyboard \u00B7 drag = volume \u00B7 double-click = 100"));
    hint->setObjectName ("hint");
    head->addWidget (title);
    head->addStretch();
    head->addWidget (hint);
    col->addLayout (head);
    soundMixer = new MixerView (state, true);
    soundMixer->soundName = [this] (int pad) { return padName (state.group, pad); };
    soundMixer->soundClicked = [this] (int pad) { selectSound (pad); soundMixer->update(); };
    // V5g : sous le nom, ce qui est charge sur la voie (le nom du plugin est deja au-dessus)
    soundMixer->soundSource = [this] (int pad)
    {
        const QString& path = state.samples[(size_t) session::State::index (state.group, pad)];
        if (path.isEmpty())
            return state.effSynth (state.group, pad) != 0 ? tr ("synth") : QString();
        if (plugins::isPluginSound (path))
            return tr ("plugin");
        return QFileInfo (session::instrumentFile (path)).suffix().toUpper();
    };
    connect (soundMixer, &MixerView::muteSoloChanged, this, [this] { refreshMuteSolo(); });
    connect (soundMixer, &MixerView::volumeChanged, this, [this] { refreshSoundPanel(); });   // fiche Sound a jour
    col->addWidget (soundMixer, 1);
    soundMixRefresh = [this, title]
    {
        title->setText (tr ("SOUNDS OF GROUP %1").arg (groupTitle (state, state.group)));
        title->setStyleSheet (QString ("color: %1; font-weight: bold;").arg (css (groupColor (state.group))));
        soundMixer->update();
    };
    QTimer::singleShot (0, this, [this] { soundMixRefresh(); });
    return panel;
}

QWidget* MainWindow::buildLeftPanel()
{
    // Panneau Pattern : commandes en haut, grille dessous
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;

    // Commandes du pattern
    auto* patternTools = new QWidget;
    auto* tools = new QHBoxLayout (patternTools);
    tools->setContentsMargins (0, 0, 0, 0);
    auto* lenLabel = new QLabel (tr ("Length"));
    lenLabel->setObjectName ("hint");
    lengthBox = new QSpinBox;
    lengthBox->setRange (1, seq::kMaxRows);
    lengthBox->setFocusPolicy (Qt::ClickFocus);
    lengthBox->setToolTip (tr ("Pattern length in lines (4 lines = 1 beat)"));
    connect (lengthBox, &QSpinBox::editingFinished, lengthBox, [this] { lengthBox->clearFocus(); });
    connect (lengthBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        remember (state.group);
        sequencer.setPatternLength (state.group, v);
        patternView->update();
    });
    auto* clear = new QPushButton (tr ("Clear"));
    clear->setFocusPolicy (Qt::NoFocus);
    clear->setToolTip (tr ("Erase the whole pattern of this group"));
    connect (clear, &QPushButton::clicked, this, [this]
    {
        remember (state.group);
        sequencer.clear (state.group);
        patternView->clearSelection();
    });
    auto* twice = new QPushButton (QStringLiteral ("\u00D72"));
    twice->setFocusPolicy (Qt::NoFocus);
    twice->setToolTip (tr ("Double: length x 2, notes copied into the new half"));
    connect (twice, &QPushButton::clicked, this, [this] { doublePattern(); });
    auto* hint = new QLabel (tr ("\u25CF + \u25B6 rec  \u00B7  drag = move (%1 copy)  \u00B7  Shift + click / frame = select  \u00B7  Del = erase")
                                 .arg (PatternView::copyKey()));
    hint->setObjectName ("hint");
    registerHint (hint, "PATTERN");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);   // peut retrecir
    hint->setMinimumWidth (0);
    hint->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    // Ordre : Edit by "Enter", Length, x2, Generate, Clear, transposition ; aide a droite
    editButton = new QPushButton (tr ("Edit: Click or Enter"));   // lot 2a (08/12)
    editButton->setCheckable (true);
    editButton->setFocusPolicy (Qt::NoFocus);
    editButton->setObjectName ("keys");              // orange quand actif
    editButton->setToolTip (tr ("Edit mode: a click in an empty cell adds a note; Enter adds / erases the note of the chosen sound; Del erases"));
    editMode = QSettings().value ("pattern/edit", false).toBool();
    editButton->setChecked (editMode);
    connect (editButton, &QPushButton::toggled, this, [this] (bool on)
    {
        editMode = on;
        QSettings().setValue ("pattern/edit", on);
    });
    auto* gen = new QPushButton (QStringLiteral ("\U0001F3B2 ") + tr ("Generate"));
    gen->setFocusPolicy (Qt::NoFocus);
    gen->setToolTip (tr ("Random notes for the chosen sound (Cmd+G)"));
    connect (gen, &QPushButton::clicked, this, [this] { openGenerate(); });
    tools->addWidget (editButton);
    tools->addSpacing (8);
    tools->addWidget (lenLabel);
    tools->addWidget (lengthBox);
    tools->addWidget (twice);
    tools->addWidget (gen);
    auto* manager = new QPushButton (tr ("List"));    // en premier sur la ligne
    manager->setFocusPolicy (Qt::NoFocus);
    manager->setToolTip (tr ("List of the patterns of this group: play, rename, copy, paste, duplicate, delete, scenes"));
    connect (manager, &QPushButton::clicked, this, [this] { openPatternManager(); });
    tools->insertWidget (0, manager);
    tools->insertSpacing (1, 8);
    tools->addWidget (clear);
    tools->addSpacing (8);
    for (const int step : { -1, 1, -12, 12 })        // transposition : selection, sinon case du curseur
    {
        auto* t = new QPushButton (step == -12 ? tr ("OCT -") : step == -1 ? tr ("SEMI -") : step == 1 ? tr ("SEMI +") : tr ("OCT +"));
        t->setFocusPolicy (Qt::NoFocus);
        t->setToolTip (tr ("Transpose the selected notes (or the note at the cursor)"));
        connect (t, &QPushButton::clicked, this, [this, step] { transposePattern (step); });
        tools->addWidget (t);
    }
    tools->addSpacing (10);
    tools->addWidget (hint, 1);
    tools->addStretch (1);                        // V6q2 : l'aide est cachee (ligne d'aide) : la place libre va a droite
    head->addWidget (patternTools);
    patternTools->setObjectName ("patternTools");

    patternView = new PatternView (sequencer, state);
    connect (patternView, &PatternView::midiDropped, this, &MainWindow::importMidi);
    connect (patternView, &PatternView::cellClicked, this, [this] (int track)
    {
        if (track + 1 != state.sound)               // la piste = le son : on le choisit
            selectSound (track + 1);
    });
    connect (patternView, &PatternView::emptyCellClicked, this, [this] (int row, int track)   // lot 2a (08/12)
    {
        if (! editMode)
            return;
        if (track + 1 != state.sound)
            selectSound (track + 1);
        patternView->setCurrentCell (row, track);
        addNoteAtCursor (false);                     // une note, le curseur reste sur la case
    });
    connect (patternView, &PatternView::cellMenu, this, &MainWindow::patternMenu);
    connect (patternView, &PatternView::cellDoubleClicked, this, &MainWindow::noteOptions);
    connect (patternView, &PatternView::trackClicked, this, [this] (int track, bool solo)
    {
        toggleSound (state.group, track + 1, solo);
    });
    // Glisser une note (Option = copier) ; deposer un pad = sa note, dans sa piste
    connect (patternView, &PatternView::cellsMoved, this, [this] (const QList<QPoint>& cells, int dr, int dt, bool copy)
    {
        // On lit tout, on efface les anciennes places (sauf copie), puis on ecrit les nouvelles
        const seq::Pattern p = sequencer.pattern (state.group);
        remember (state.group);
        if (! copy)
            for (const QPoint& c : cells)
                sequencer.setCell (state.group, c.y(), c.x(), {});
        for (const QPoint& c : cells)
            sequencer.setCell (state.group, c.y() + dr, c.x() + dt, p.rows[(size_t) c.y()][(size_t) c.x()]);
        patternView->update();
    });
    connect (patternView, &PatternView::padDropped, this, [this] (int pad, int row)
    {
        remember (state.group);
        sequencer.setCell (state.group, row, pad - 1, { state.padNote (state.group, pad), state.velocity.load(), 1, 0 });
        selectSound (pad);
        patternView->update();
    });
    col->addLayout (head);
    col->addWidget (patternView, 1);
    return panel;
}

void MainWindow::showLeftTab (int index)
{
    // 0 = Mixer, 1 = Pattern : le panneau s'affiche et passe devant
    QDockWidget* dock = index == 0 ? mixerDock : index == 2 ? rollDock : index == 3 ? keysTabDock
                      : index == 4 ? soundDock : index == 5 ? trackerDock : index == 6 ? sceneDock
                      : index == 7 ? songDock : patternDock;
    dock->show();
    dock->raise();
    QTimer::singleShot (0, this, [this] { refreshMaschine(); });
}

bool MainWindow::rollShown() const
{
    return rollDock->isVisible() && ! pianoRoll->visibleRegion().isEmpty();
}

bool MainWindow::trackerShown() const
{
    return trackerDock->isVisible() && ! tracker->visibleRegion().isEmpty();
}

void MainWindow::placeTracker()
{
    // Une disposition enregistree avant le Tracker ne le connait pas : il rejoint les onglets.
    // Ordre des onglets du haut (V6s2) : Piano Roll, Pattern, Tracker, Mixer.
    if (! trackerDock->isVisible() && ! trackerDock->isFloating())
    {
        tabifyDockWidget (patternDock, trackerDock);
        trackerDock->show();
    }
    if (! sceneDock->isVisible() && ! sceneDock->isFloating())   // disposition d'avant l'onglet Scenes
    {
        tabifyDockWidget (mixerDock, sceneDock);
        sceneDock->show();
    }
    if (! songDock->isVisible() && ! songDock->isFloating())     // disposition d'avant l'onglet Song
    {
        tabifyDockWidget (sceneDock, songDock);
        songDock->show();
    }
    for (auto* bar : findChildren<QTabBar*>())
    {
        QStringList titles;
        for (int k = 0; k < bar->count(); ++k)
            titles << bar->tabText (k);
        if (! titles.contains (patternDock->windowTitle()) || ! titles.contains (trackerDock->windowTitle())
            || ! titles.contains (rollDock->windowTitle()) || ! titles.contains (mixerDock->windowTitle()))
            continue;
        const int roll = (int) titles.indexOf (rollDock->windowTitle()), pat = (int) titles.indexOf (patternDock->windowTitle()),
                  trk = (int) titles.indexOf (trackerDock->windowTitle()), mix = (int) titles.indexOf (mixerDock->windowTitle());
        if (pat == roll + 1 && trk == pat + 1 && mix == trk + 1)
        {
            QSettings().setValue ("layout/rollFirst", true);
            break;                                   // deja dans le bon ordre
        }
        // V6s2 : Piano Roll en premier ; la 1re fois, il passe aussi devant
        QString front = bar->tabText (bar->currentIndex());
        if (! QSettings().value ("layout/rollFirst", false).toBool())
            front = rollDock->windowTitle();
        // tous les onglets de cette barre, dans l'ordre, derriere le Piano Roll (ceux qu'on a mis
        // dans l'autre barre y restent)
        std::vector<QDockWidget*> order;
        for (auto* d : { patternDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
            if (d && titles.contains (d->windowTitle()))
                order.push_back (d);
        for (auto* d : order)
            removeDockWidget (d);
        QDockWidget* prev = rollDock;
        for (auto* d : order)
        {
            tabifyDockWidget (prev, d);
            d->show();
            prev = d;
        }
        for (auto* d : { patternDock, rollDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
            if (d && d->windowTitle() == front)
                d->raise();
        QSettings().setValue ("layout/rollFirst", true);
        break;
    }
    // Onglet Mix Sounds : juste apres le Mixer (une disposition d'avant ne le connait pas)
    if (soundMixDock && ! soundMixDock->isFloating() && ! mixerDock->isFloating())
    {
        bool placed = false;
        QString front;
        for (auto* bar : findChildren<QTabBar*>())
        {
            QStringList titles;
            for (int k = 0; k < bar->count(); ++k)
                titles << bar->tabText (k);
            const int mix = (int) titles.indexOf (mixerDock->windowTitle()), snd = (int) titles.indexOf (soundMixDock->windowTitle());
            if (mix >= 0 && snd == mix + 1)
                placed = true;
            if (mix >= 0)
                front = bar->tabText (bar->currentIndex());
        }
        if (! placed && (soundMixDock->isVisible() || ! soundMixDock->property ("closedByUser").toBool()))
        {
            removeDockWidget (soundMixDock);
            tabifyDockWidget (mixerDock, soundMixDock);
            soundMixDock->show();
            for (auto* d : { patternDock, rollDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
                if (d->windowTitle() == front)
                    d->raise();
        }
    }
}

bool MainWindow::patternShown() const
{
    return patternDock->isVisible() && ! patternView->visibleRegion().isEmpty();
}

QWidget* MainWindow::buildTransportBar()
{
    // Sous les groupes, compact sur 2 lignes : en haut les temps, METRO et son volume ;
    // en bas ⏮ ▶ ■ ● et le tempo
    auto* bar = new QFrame;
    bar->setObjectName ("transport");
    auto* rows = new QHBoxLayout (bar);              // une seule ligne (barre du haut)
    rows->setContentsMargins (8, 2, 8, 2);
    rows->setSpacing (8);                            // V6q2 : 14 -> 8 (la fenetre doit tenir sur l'ecran)
    auto* top = new QHBoxLayout;
    auto* row = new QHBoxLayout;
    top->setSpacing (8);
    row->setSpacing (6);

    auto* restart = new QPushButton (QStringLiteral ("⏮"));                  // retour au debut
    restart->setToolTip (tr ("Restart from the beginning (Maschine: RESTART)"));
    connect (restart, &QPushButton::clicked, this, [this] { restartPressed(); });
    playButton = new QPushButton (QStringLiteral ("▶"));                    // lecture / pause
    playButton->setCheckable (true);
    playButton->setToolTip (tr ("Play / pause (space bar, Maschine: PLAY)"));
    connect (playButton, &QPushButton::clicked, this, [this] (bool on)
    {
        if (cancelCountIn())                          // V6g : PLAY pendant le decompte : on l'annule
        {
            playButton->setChecked (false);
            return;
        }
        if (on && refusePlay())                       // lot 2b : rien a jouer
        {
            playButton->setChecked (false);
            return;
        }
        on ? transport->play() : transport->pause();
    });
    auto* stop = new QPushButton (QStringLiteral ("■"));                     // arret
    stop->setToolTip (tr ("Stop and back to the beginning (Maschine: STOP)"));
    connect (stop, &QPushButton::clicked, this, [this] { if (! cancelCountIn()) stopPressed(); });
    recButton = new QPushButton (QStringLiteral ("●"));                      // enregistrement
    recButton->setCheckable (true);
    recButton->setObjectName ("rec");
    recButton->setToolTip (tr ("Record (arms recording, used by the sequencer coming next)"));
    connect (recButton, &QPushButton::clicked, this, [this] (bool on)   // V6g : clic sur REC, case Count-in cochee
    {
        if (on && countInBox && countInBox->isChecked() && ! transport->playing())
            startCountIn();
        else if (! on)
            cancelCountIn();
    });
    connect (recButton, &QPushButton::toggled, this, [this] (bool on)
    {
        recArmed = on;
        for (auto& t : takeSaved)                     // nouvelle prise
            t = false;
        refreshMaschine();
    });
    for (auto* b : { restart, playButton, stop, recButton })
    {
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedSize (40, 30);                    // compacts : la fenetre Transport reste etroite
    }
    for (auto* b : { restart, playButton, stop, recButton })
        row->addWidget (b);
    row->addSpacing (8);                            // V6o1 : un peu d'air entre les sections
    countInBox = new QCheckBox (tr ("Count-in"));    // V6g : decompte de 4 temps avant d'enregistrer
    countInBox->setFocusPolicy (Qt::NoFocus);
    countInBox->setChecked (QSettings().value ("countIn", false).toBool());
    countInBox->setToolTip (tr ("REC while stopped: 4 metronome beats (4 3 2 1), then recording and playback start together. "
                                "Maschine: hold REC + press TAP. PLAY or STOP cancels."));
    connect (countInBox, &QCheckBox::toggled, this, [] (bool on) { QSettings().setValue ("countIn", on); });
    row->addWidget (countInBox);
    row->addSpacing (8);
    // V6o : Note Repeat : clic = marche / arret ; la fleche (V6p2) : Repeat / Arpeggiator, onglet Repeat
    repeatButton = new QToolButton;
    repeatButton->setObjectName ("repeat");
    repeatButton->setCheckable (true);
    repeatButton->setFocusPolicy (Qt::NoFocus);
    repeatButton->setPopupMode (QToolButton::MenuButtonPopup);
    // V6q2 : largeur fixe, juste celle du texte le plus long (« Repeat 1/32T L ») + la fleche du menu
    repeatButton->setFixedSize (repeatButton->fontMetrics().horizontalAdvance ("Repeat 1/32T L") + 42, 30);   // V6s : plus de mode Arp
    repeatButton->setStyleSheet ("QToolButton#repeat { padding-left: 8px; }"
                                 "QToolButton#repeat:checked { background: #8cc8ff; color: #0b1724; font-weight: bold;"
                                 " border: 1px solid #b8ddff; border-radius: 4px; }");   // allume : bleu clair
    repeatButton->setToolTip (tr ("Note Repeat: held pads repeat at the chosen rate (Maschine: NOTE REPEAT, LOCK). The arpeggio is a setting of each sound (pad menu > Arp)."));
    connect (repeatButton, &QToolButton::clicked, this, [this] (bool on) { setNoteRepeat (on); });
    {
        auto* m = new QMenu (repeatButton);
        connect (m, &QMenu::aboutToShow, this, [this, m]
        {
            m->clear();
            // V6s : l'Arp est un reglage du son ; tous les reglages sont dans l'onglet Repeat
            m->addAction (tr ("Open Repeat tab"), this, [this]
            {
                arpDock->show();
                arpDock->raise();
            });
        });
        repeatButton->setMenu (m);
    }
    refreshRepeatButton();
    row->addWidget (repeatButton);
    row->addSpacing (8);
    // V6i : temoin SOLO : jaune des qu'un solo existe (pads ou Multi) ; un clic les eteint tous
    soloLamp = new QPushButton (tr ("SOLO"));
    soloLamp->setObjectName ("soloLamp");
    soloLamp->setFocusPolicy (Qt::NoFocus);
    soloLamp->setFixedHeight (30);
    connect (soloLamp, &QPushButton::clicked, this, [this] { clearAllSolos(); });
    row->addWidget (soloLamp);
    {   // un solo change de partout (souris, Maschine, menus) : on le voit ici en moins de 0,2 s
        auto* watch = new QTimer (this);
        watch->setInterval (150);
        connect (watch, &QTimer::timeout, this, [this]
        {
            if (soloSignatureNow() != soloSignature)
                refreshMuteSolo();
        });
        watch->start();
    }
    row->addSpacing (10);

    bpmBox = new QSpinBox;
    bpmBox->setRange (30, 300);
    bpmBox->setValue ((int) transport->bpm());
    bpmBox->setSuffix (" BPM");
    bpmBox->setToolTip (tr ("Tempo (Maschine: hold TEMPO + turn the 4D wheel)"));
    bpmBox->setFocusPolicy (Qt::ClickFocus);         // le clavier reste au clavier musical
    connect (bpmBox, &QSpinBox::editingFinished, bpmBox, [this] { bpmBox->clearFocus(); });
    connect (bpmBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        transport->setBpm (v);
        QSettings().setValue ("bpm", v);
        refreshMaschine();
    });
    beatLabel = new QLabel (QStringLiteral ("○ ○ ○ ○"));
    beatLabel->setObjectName ("beats");
    row->addWidget (bpmBox);
    row->addSpacing (6);
    swingBox = new QSpinBox;                         // SWING : une double-croche sur deux plus tard
    swingBox->setRange (0, 100);
    swingBox->setPrefix (tr ("Swing "));
    swingBox->setSuffix (" %");
    swingBox->setValue (state.swing.load());
    swingBox->setMinimumWidth (100);
    swingBox->setToolTip (tr ("Swing for patterns and the song (0 % = straight). Maschine: SWING held + jog wheel"));
    connect (swingBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        state.swing = v;
        refreshMaschine();
    });
    row->addWidget (swingBox);

    metroButton = new QPushButton (QStringLiteral ("♩  ") + tr ("METRO"));
    metroButton->setCheckable (true);
    metroButton->setChecked (transport->metronome());
    metroButton->setFocusPolicy (Qt::NoFocus);
    metroButton->setToolTip (tr ("Metronome (Maschine: TAP)"));
    metroButton->setFixedSize (104, 30);
    connect (metroButton, &QPushButton::toggled, this, [this] (bool on)
    {
        transport->setMetronome (on);
        QSettings().setValue ("metronome", on);
        refreshMaschine();
    });
    metroVolume = new QSlider (Qt::Horizontal);
    metroVolume->setRange (0, 127);
    metroVolume->setValue (transport->metronomeVolume());
    metroVolume->setFocusPolicy (Qt::NoFocus);
    metroVolume->setFixedWidth (80);
    metroVolume->setToolTip (tr ("Metronome volume (Maschine: hold TAP + turn the 4D wheel)"));
    connect (metroVolume, &QSlider::valueChanged, this, [this] (int v)
    {
        transport->setMetronomeVolume (v);
        QSettings().setValue ("metronomeVolume", v);
        refreshMaschine();
    });
    // Metronome : bouton, les 4 temps et le volume, dans un meme bloc
    auto* metroBox = new QFrame;
    metroBox->setObjectName ("metroBox");
    metroBox->setStyleSheet ("QFrame#metroBox { border: 1px solid #34343e; border-radius: 6px; background: #141418; }");
    auto* mb = new QHBoxLayout (metroBox);
    mb->setContentsMargins (3, 2, 8, 2);
    mb->setSpacing (8);
    mb->addWidget (metroButton);
    mb->addWidget (beatLabel);
    mb->addWidget (metroVolume);
    metroBox->setSizePolicy (QSizePolicy::Maximum, QSizePolicy::Preferred);
    beatLabel->setSizePolicy (QSizePolicy::Maximum, QSizePolicy::Preferred);
    top->addWidget (metroBox);
    top->addSpacing (8);                            // V6o1
    songTransportButton = new QPushButton (tr ("PLAY SONG"));   // la lecture suit le morceau (vue Song)
    songTransportButton->setCheckable (true);
    songTransportButton->setObjectName ("keys");
    songTransportButton->setFocusPolicy (Qt::NoFocus);
    songTransportButton->setToolTip (tr ("Song mode: PLAY follows the song (Song view)"));
    songTransportButton->setChecked (sequencer.songMode());
    connect (songTransportButton, &QPushButton::clicked, this, [this] (bool on) { setSongMode (on); });
    top->addWidget (songTransportButton);
    rows->addLayout (row);
    rows->addSpacing (8);
    rows->addLayout (top);
    rows->addSpacing (8);
    // Compteur : mesure.temps et temps ecoule ; en Song : temps dans le morceau / duree, bloc
    counterLabel = new QLabel;
    counterLabel->setTextFormat (Qt::RichText);
    counterLabel->setCursor (Qt::PointingHandCursor);
    counterLabel->setToolTip (tr ("Playback position (bar.beat) and time; in Song mode: time in the song / length and block"));
    counterLabel->setStyleSheet ("QLabel { background: #0c0c10; border: 1px solid #2c2c34; border-radius: 4px; padding: 1px 10px;"
                                 " font-family: Menlo, Monaco, monospace; font-size: 15px; color: #f0f0f5; }");
    rows->addWidget (counterLabel);
    rows->addStretch();
    refreshCounter (0);
    bar->setToolTip (tr ("Space bar: play / pause"));
    bar->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Maximum);   // juste sa hauteur
    return bar;
}

void MainWindow::openSettings (int page)
{
    // Settings : General, Audio, Layout, Colors, Keys (puis MIDI et Hardware a venir)
    SettingsDialog dialog (*engine, this);
    engineLabel = dialog.engineStatus;               // lot 5 : l'etat du moteur, en haut de la page Audio
    engineLabel->setText (engineText);
    dialog.addPage (prefGeneral(), tr ("General"), 0);
    dialog.addPage (prefLayout(), tr ("Layout"), 2);
    dialog.addPage (prefColors(), tr ("Colors"), 3);
    dialog.addPage (prefKeys(), tr ("Keys"), 4);
    dialog.addPage (prefMidi(), tr ("MIDI"));
    dialog.addPage (prefMidiLearn(), tr ("MIDI Learn"));
    dialog.addPage (prefHardware(), tr ("Hardware"));
    dialog.addPage (prefPlugins(), tr ("Plugins"));
    dialog.resize (880, 560);
    // Menu Settings : Audio..., MIDI..., Colors..., Keys...
    dialog.showPage (QStringList { tr ("Audio"), tr ("MIDI"), tr ("Colors"), tr ("Keys"), tr ("Hardware"), tr ("Plugins") }.value (page, tr ("General")));
    if (page < 0)
        dialog.showPage (tr ("General"));
    dialog.exec();
}

QWidget* MainWindow::prefGeneral()
{
    auto* page = new QWidget;
    auto* form = new QFormLayout (page);
    // Dossier des projets
    auto* dirRow = new QHBoxLayout;
    auto* dir = new QLineEdit (projectsDir());
    dir->setReadOnly (true);
    auto* browse = new QPushButton (tr ("Choose..."));
    dirRow->addWidget (dir, 1);
    dirRow->addWidget (browse);
    connect (browse, &QPushButton::clicked, page, [this, dir, page]
    {
        const QString d = QFileDialog::getExistingDirectory (page, tr ("Projects folder"), projectsDir());
        if (d.isEmpty())
            return;
        QSettings().setValue ("projectsDir", d);
        dir->setText (d);
    });
    form->addRow (tr ("Projects folder"), dirRow);
    // lot 2b (08/12) : dossiers par defaut des samples et des exports (vide = comme avant)
    const auto folderRow = [page, form] (const QString& label, const char* key, const QString& empty)
    {
        auto* row = new QHBoxLayout;
        auto* edit = new QLineEdit (QSettings().value (key).toString());
        edit->setReadOnly (true);
        edit->setPlaceholderText (empty);
        auto* choose = new QPushButton (tr ("Choose..."));
        auto* clear = new QPushButton (tr ("Clear"));
        row->addWidget (edit, 1);
        row->addWidget (choose);
        row->addWidget (clear);
        connect (choose, &QPushButton::clicked, page, [page, edit, key, label]
        {
            const QString d = QFileDialog::getExistingDirectory (page, label, edit->text().isEmpty() ? QDir::homePath() : edit->text());
            if (d.isEmpty())
                return;
            QSettings().setValue (key, d);
            edit->setText (d);
        });
        connect (clear, &QPushButton::clicked, page, [edit, key]
        {
            QSettings().remove (key);
            edit->clear();
        });
        form->addRow (label, row);
    };
    folderRow (tr ("Samples Folder"), "general/samplesDir", tr ("Last folder used"));
    folderRow (tr ("Exports Folder"), "general/exportsDir", tr ("The project's Exports folder"));
    auto* reopen = new QCheckBox (tr ("Open the last project at start"));
    reopen->setChecked (QSettings().value ("general/reopenLast", true).toBool());
    connect (reopen, &QCheckBox::toggled, page, [] (bool on) { QSettings().setValue ("general/reopenLast", on); });
    form->addRow (QString(), reopen);
    // Nouveau projet
    auto* bpm = new QSpinBox;
    bpm->setRange (40, 300);
    bpm->setSuffix (" BPM");
    bpm->setValue (QSettings().value ("general/newBpm", 120).toInt());
    connect (bpm, &QSpinBox::valueChanged, page, [] (int v) { QSettings().setValue ("general/newBpm", v); });
    form->addRow (tr ("New project: tempo"), bpm);
    auto* len = new QComboBox;
    for (int l : { 16, 32, 48, 64 })
        len->addItem (tr ("%1 steps (%2 bar%3)").arg (l).arg (l / 16).arg (l > 16 ? "s" : ""), l);
    len->setCurrentIndex (std::max (0, len->findData (QSettings().value ("general/newLength", 16).toInt())));
    connect (len, &QComboBox::activated, page, [len] { QSettings().setValue ("general/newLength", len->currentData().toInt()); });
    form->addRow (tr ("New project: pattern length"), len);
    // Vue Scenes par defaut
    auto* scenes = new QComboBox;
    scenes->addItems ({ tr ("Grid (Maschine style)"), tr ("Alternative View (table)") });
    scenes->setCurrentIndex (QSettings().value ("scenes/alternative", false).toBool() ? 1 : 0);
    connect (scenes, &QComboBox::activated, page, [this, scenes]
    {
        QSettings().setValue ("scenes/alternative", scenes->currentIndex() == 1);
        if (sceneAltBtn)
            sceneAltBtn->setChecked (scenes->currentIndex() == 1);
    });
    form->addRow (tr ("Scenes view"), scenes);
    return page;
}

QWidget* MainWindow::prefLayout()
{
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    auto* form = new QFormLayout;
    auto* start = new QComboBox;
    start->addItems ({ tr ("The layout of the last session"), tr ("My default view"), tr ("The factory view") });
    const QString mode = QSettings().value ("layout/startWith", "last").toString();
    start->setCurrentIndex (mode == "default" ? 1 : mode == "factory" ? 2 : 0);
    connect (start, &QComboBox::activated, page, [start]
    {
        QSettings().setValue ("layout/startWith", QStringList { "last", "default", "factory" }[start->currentIndex()]);
    });
    form->addRow (tr ("At start, show"), start);
    col->addLayout (form);
    auto* info = new QLabel;
    info->setObjectName ("hint");
    info->setWordWrap (true);
    auto refresh = [info]
    {
        info->setText (QSettings().contains ("layout/default")
                           ? tr ("Your own default view is saved (View menu > Default).")
                           : tr ("No default view of your own yet: the default view is the factory one."));
    };
    refresh();
    auto* save = new QPushButton (tr ("Save the current layout as my default view"));
    auto* apply = new QPushButton (tr ("Show my default view now"));
    auto* factory = new QPushButton (tr ("Reset my default view to the factory one"));
    connect (save, &QPushButton::clicked, page, [this, refresh]
    {
        defaultLayout = saveState (kLayoutVersion);
        QSettings().setValue ("layout/default", defaultLayout);
        toast ("THIS LAYOUT IS NOW THE DEFAULT VIEW");
        refresh();
    });
    connect (apply, &QPushButton::clicked, page, [this] { applyView ("Default"); });
    connect (factory, &QPushButton::clicked, page, [this, refresh]
    {
        QSettings().remove ("layout/default");
        defaultLayout = factoryLayout;
        applyView ("Default");
        toast ("DEFAULT VIEW: FACTORY LAYOUT");
        refresh();
    });
    for (auto* b : { save, apply, factory })
        col->addWidget (b);
    col->addWidget (info);
    col->addStretch (1);
    return page;
}

QWidget* MainWindow::prefColors()
{
    // Couleur de chaque groupe : partout dans l'appli, sur la Maschine et dans le projet (pilote)
    auto* page = new QWidget;
    auto* grid = new QGridLayout (page);
    auto buttons = std::make_shared<std::array<QPushButton*, 16>>();
    auto paint = [this, buttons]
    {
        for (int g = 0; g < kGroups; ++g)
        {
            const QColor c = groupColor (g);
            (*buttons)[(size_t) g]->setText (groupTitle (state, g));
            (*buttons)[(size_t) g]->setStyleSheet (QString ("QPushButton { background: %1; color: %2; font-weight: bold; border: 1px solid #222; padding: 6px; }")
                                                       .arg (c.name(), c.lightness() > 140 ? "#111" : "#fff"));
        }
    };
    auto changed = [this, paint]
    {
        QSettings s;
        for (int g = 0; g < kGroups; ++g)
        {
            const QColor c = customGroupColors()[(size_t) g];
            c.isValid() ? s.setValue (QString ("colors/group%1").arg (g), c.name()) : s.remove (QString ("colors/group%1").arg (g));
        }
        paint();
        refreshAll();
        refreshMuteSolo();
        refreshMaschine();
        for (auto* w : findChildren<QWidget*>())
            w->update();
    };
    for (int g = 0; g < kGroups; ++g)
    {
        auto* b = new QPushButton;
        (*buttons)[(size_t) g] = b;
        b->setToolTip (tr ("Click = choose a color"));
        connect (b, &QPushButton::clicked, page, [g, page, changed]
        {
            const QColor c = QColorDialog::getColor (groupColor (g), page, groupName (g));
            if (! c.isValid())
                return;
            customGroupColors()[(size_t) g] = c;
            changed();
        });
        auto* reset = new QPushButton (tr ("Reset"));
        connect (reset, &QPushButton::clicked, page, [g, changed] { customGroupColors()[(size_t) g] = QColor(); changed(); });
        const int row = g % 8, col = g < 8 ? 0 : 2;
        grid->addWidget (b, row, col);
        grid->addWidget (reset, row, col + 1);
    }
    auto* all = new QPushButton (tr ("Reset all colors (factory)"));
    connect (all, &QPushButton::clicked, page, [changed] { customGroupColors().fill (QColor()); changed(); });
    grid->addWidget (all, 8, 0, 1, 4);
    auto* hint = new QLabel (tr ("The Maschine lights take the closest of its 16 colors."));
    hint->setObjectName ("hint");
    grid->addWidget (hint, 9, 0, 1, 4);
    paint();
    return page;
}

QWidget* MainWindow::prefKeys()
{
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    auto* form = new QFormLayout;
    auto* lay = new QComboBox;
    lay->addItems ({ "AZERTY", "QWERTY" });
    lay->setCurrentText (layoutBox ? layoutBox->currentText() : QSettings().value ("layout", "AZERTY").toString());
    connect (lay, &QComboBox::activated, page, [this, lay]
    {
        if (layoutBox)
            layoutBox->setCurrentText (lay->currentText());   // comme le choix de l'onglet Keyboard
        QSettings().setValue ("layout", lay->currentText());
    });
    form->addRow (tr ("Computer keyboard (to play notes)"), lay);
    col->addLayout (form);
    // Tous les raccourcis des menus (lecture seule pour l'instant)
    auto* list = new QTreeWidget;
    list->setHeaderLabels ({ tr ("Menu / action"), tr ("Shortcut") });
    list->setRootIsDecorated (false);
    std::function<void (QMenu*, const QString&)> walk = [&walk, list] (QMenu* m, const QString& path)
    {
        emit m->aboutToShow();                       // menus remplis a l'ouverture
        for (QAction* a : m->actions())
        {
            if (a->menu())
                walk (a->menu(), path + " > " + a->menu()->title().remove ('&'));
            else if (! a->shortcut().isEmpty())
                list->addTopLevelItem (new QTreeWidgetItem ({ path + " > " + a->text().remove ('&').trimmed(),
                                                              a->shortcut().toString (QKeySequence::NativeText) }));
        }
    };
    for (QAction* a : menuBar()->actions())
        if (a->menu())
            walk (a->menu(), a->menu()->title().remove ('&'));
    list->resizeColumnToContents (0);
    col->addWidget (list, 1);
    auto* hint = new QLabel (tr ("Changing the shortcuts will come later. Space = play / stop, Delete = erase."));
    hint->setObjectName ("hint");
    col->addWidget (hint);
    return page;
}

QWidget* MainWindow::buildKeyboardPanel()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* row = new QHBoxLayout;
    auto* title = new QLabel (tr ("KEYBOARD"));
    title->setObjectName ("section");
    layoutBox = new QComboBox;
    layoutBox->addItems ({ "AZERTY", "QWERTY" });
    layoutBox->setCurrentText (QSettings().value ("layout", "AZERTY").toString());
    connect (layoutBox, &QComboBox::currentTextChanged, this, [this] (const QString& t)
    {
        QSettings().setValue ("layout", t);
        updateKeyLabels();
    });
    keysButton = new QPushButton (QStringLiteral ("\u2328  PC KEYS"));
    keysButton->setCheckable (true);
    keysButton->setChecked (QSettings().value ("pcKeys", true).toBool());
    keysButton->setFocusPolicy (Qt::NoFocus);
    keysButton->setToolTip (tr ("Play with the computer keyboard (on / off)"));
    connect (keysButton, &QPushButton::toggled, this, [this] (bool on)
    {
        QSettings().setValue ("pcKeys", on);
        updateKeyLabels();                           // lettres sur les touches seulement si actif
        if (! on)                                    // couper : relacher les notes tenues
            for (auto it = keyNotes.begin(); it != keyNotes.end(); it = keyNotes.erase (it))
            {
                playKey (it.value(), 0, false);
                piano->setHeld (it.value(), false);
            }
        statusBar()->showMessage (on ? tr ("Computer keys ON") : tr ("Computer keys OFF"), 1500);
    });
    octaveLabel = new QLabel;
    auto* help = new QLabel;
    help->setObjectName ("hint");
    help->setWordWrap (false);                       // une seule ligne, selon AZERTY / QWERTY
    auto helpText = [this, help]
    {
        const QString oct = layoutBox->currentText() == "QWERTY" ? "Z / X" : "W / X";
        help->setText (tr ("Octave %1   Velocity C / V").arg (oct));
    };
    helpText();
    connect (layoutBox, &QComboBox::currentTextChanged, help, helpText);
    row->addWidget (title);
    row->addWidget (keysButton);
    row->addWidget (layoutBox);
    row->addWidget (octaveLabel);
    row->addWidget (help, 1);
    piano = new PianoKeys;
    col->addLayout (row);
    col->addWidget (piano);
    return panel;
}

void MainWindow::applyTheme()
{
    const QString accent = css (kAccent);
    qApp->setStyleSheet (QString (R"(
        QWidget { background: #101014; color: #e6e6e6; font-size: 13px; }
        QToolTip { color: #f0f0f5; background: #202028; border: 1px solid #555; padding: 3px; }
        #topBar, #panel { background: #17171c; border: 1px solid #26262e; border-radius: 8px; }
        QDockWidget { color: #8a8a92; font-size: 11px; }
        QDockWidget::title { background: #121216; padding: 3px 8px; text-align: left; }
        QToolBar { background: #0e0e11; border: none; spacing: 0; padding: 2px 6px; }
        QMainWindow::separator { background: #1c1c22; width: 5px; height: 5px; }
        QMainWindow::separator:hover { background: %1; }
        #screen { background: #0b0b0e; border: 1px solid #2a2a33; border-top: 3px solid %1; border-radius: 6px; }
        #stats { color: #9a9aa4; font-family: Menlo, Monaco, monospace; background: transparent; }
        #transport { background: #17171c; border: 1px solid #26262e; border-radius: 8px; }
        #transport QPushButton { font-size: 15px; padding: 0; }
        QPushButton#tab { background: transparent; border: none; color: #8a8a92; font-weight: bold; padding: 2px 8px; }
        QPushButton#tab:checked { color: %1; border-bottom: 2px solid %1; border-radius: 0; }
        QPushButton#rec { color: #e04040; }
        QPushButton#rec:checked { background: #e04040; color: #111; }
        #title { font-size: 18px; color: %1; background: transparent; }
        #projectName { font-size: 15px; font-weight: bold; color: #e8e8ec; background: transparent; }
        #section { color: %1; font-weight: bold; letter-spacing: 1px; background: transparent; }
        #hint { color: #8a8a92; background: transparent; }
        #beats { font-size: 18px; color: %1; background: transparent; }
        QLabel { background: transparent; }
        QPushButton { background: #22222a; border: 1px solid #34343e; border-radius: 6px; padding: 6px 12px; }
        QPushButton:hover { border-color: %1; }
        QPushButton:checked { background: %1; color: #111; }
        QComboBox, QSpinBox { background: #22222a; border: 1px solid #34343e; border-radius: 6px; padding: 4px 8px; }
        QScrollBar:horizontal { background: #15151a; height: 12px; margin: 0; border: none; }
        QScrollBar:vertical { background: #15151a; width: 12px; margin: 0; border: none; }
        QScrollBar::handle { background: #3a3a46; border-radius: 5px; min-width: 24px; min-height: 24px; }
        QScrollBar::handle:hover { background: #50505e; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: none; }
        QSpinBox { padding-right: 22px; }
        QSpinBox::up-button, QSpinBox::down-button { width: 20px; border: none; background: #30303a; }
        QSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; border-top-right-radius: 6px; border-bottom: 1px solid #22222a; }
        QSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; border-bottom-right-radius: 6px; }
        QSpinBox::up-button:hover, QSpinBox::down-button:hover { background: #44444f; }
        QSpinBox::up-arrow { image: url(:/arrow_up.png); width: 10px; height: 6px; }
        QSpinBox::down-arrow { image: url(:/arrow_down.png); width: 10px; height: 6px; }
        QPushButton#unmute, QPushButton#unsolo { font-size: 11px; font-weight: bold; padding: 2px 8px; min-width: 30px; }
        QPushButton#pluginSmall { font-size: 11px; font-weight: bold; padding: 2px 8px; min-width: 30px; }
        QPushButton#pluginSmall:disabled, QPushButton#pluginBtn:disabled { background: #17171c; color: #55555e; }
        QPushButton#unmute:enabled { background: #2a4c8c; color: #e8eef8; border-color: #2a4c8c; }
        QPushButton#unsolo:enabled { background: #e8c040; color: #111; border-color: #e8c040; }
        QPushButton#unmute:disabled, QPushButton#unsolo:disabled { background: #17171c; color: #55555e; }
        QMenu { background: #1c1c22; border: 1px solid #34343e; padding: 4px; }
        QMenu::item { padding: 5px 24px 5px 24px; border-radius: 4px; }
        QMenu::item:selected { background: #f5c9a0; color: #111; }
        QMenu::item:checked { color: %1; font-weight: bold; }
        QMenu::item:checked:selected { background: #f5c9a0; color: #111; }
        QMenu::item:disabled { color: #66666e; }
        QMenu::separator { height: 1px; background: #34343e; margin: 4px 8px; }
        QComboBox QAbstractItemView { background: #1c1c22; border: 1px solid #34343e; outline: 0;
                                      selection-background-color: #f5c9a0; selection-color: #111; }
        QComboBox QAbstractItemView::item { padding: 4px 8px; }
        QComboBox QAbstractItemView::item:selected { background: #f5c9a0; color: #111; }
        QTableWidget, QListWidget { background: #15151a; alternate-background-color: #1a1a20;
                                    selection-background-color: #f5c9a0; selection-color: #111; gridline-color: #26262e; }
        QSlider::groove:horizontal { height: 4px; background: #34343e; border-radius: 2px; }
        QSlider::handle:horizontal { width: 12px; margin: -5px 0; background: %1; border-radius: 6px; }
        QStatusBar { color: #8a8a92; }
    )").arg (accent));
}

// ------------------------------------------------------------------------------------ jouer

void MainWindow::playPad (int pad, int velocity, bool down)
{
    if (pad < 1 || pad > 16)
        return;
    // V6p : page STEPS du menu Note Repeat : les pads choisissent / allument les pas (le relachement
    // d'un pad frappe avant d'ouvrir la page reste un relachement de note)
    static std::array<bool, 17> stepPadDown {};
    if ((down && noteRepeat->menu && nrPage == 2) || (! down && stepPadDown[(size_t) pad]))
    {
        stepPadDown[(size_t) pad] = down;
        QMetaObject::invokeMethod (this, [this, pad, down] { nrStepPad (pad, down); }, Qt::QueuedConnection);
        return;
    }
    // lot 4 : mode STEP : un pad = un pas (le relachement d'un pad frappe avant reste une fin de note)
    static std::array<bool, 17> seqPadDown {};
    if ((down && stepMode && ! patternHeld && ! sceneHeld && ! duplicateHeld) || (! down && seqPadDown[(size_t) pad]))
    {
        seqPadDown[(size_t) pad] = down;
        if (down)
            QMetaObject::invokeMethod (this, [this, pad, velocity] { stepPad (pad, velocity); }, Qt::QueuedConnection);
        return;
    }
    padHeld[(size_t) pad] = down;
    if (down)
    {
        const int g = state.group;
        padGroup[(size_t) pad] = g;                  // la fin de note ira a ce groupe
        if (maschineShift)                            // Shift + pad : fonctions de la serigraphie
        {
            QMetaObject::invokeMethod (this, [this, pad] { shiftPad (pad); }, Qt::QueuedConnection);
            return;
        }
        if ((patternHeld || sceneHeld) && gridOnScreen)   // Scene Grid : SCENE + pad = choisir la scene,
        {                                             // PATTERN + pad = ce pattern entre / sort de la scene
            holdUsed = true;
            const bool scene = sceneHeld;
            QMetaObject::invokeMethod (this, [this, pad, scene, g]
            {
                scene ? gridChooseScene (patternBar->sceneBank * seq::kSlotsPerBank + pad - 1, true)
                      : gridToggle (g, patternBar->patternBank * seq::kSlotsPerBank + pad - 1, true);
            }, Qt::QueuedConnection);
            return;
        }
        if (patternHeld || sceneHeld)                // PATTERN / SCENE + pad : pattern ou scene de la banque
        {
            holdUsed = true;
            const bool scene = sceneHeld;
            QMetaObject::invokeMethod (this, [this, pad, scene]
            {
                scene ? patternBar->chooseScene (patternBar->sceneBank * seq::kSlotsPerBank + pad - 1)
                      : patternBar->choosePattern (patternBar->patternBank * seq::kSlotsPerBank + pad - 1);
            }, Qt::QueuedConnection);
            return;
        }
        if (duplicateHeld)                           // DUPLICATE + pad + pad : copie du son
        {
            QMetaObject::invokeMethod (this, [this, g, pad]
            {
                if (dupPad == 0)
                {
                    dupGroup = g;
                    dupPad = pad;
                    toast (QString ("COPY %1 %2 TO ?").arg (groupName (g)).arg (pad, 2, 10, QChar ('0')));
                }
                else if (! (dupGroup == g && dupPad == pad))
                {
                    transferSound (dupGroup, dupPad, g, pad, Transfer::Copy);
                    dupPad = 0;
                }
            }, Qt::QueuedConnection);
            return;
        }
        if (arrangerMode && selectHeld)              // vue Song (ARRANGER) : SELECT + pad = ajouter la scene
        {
            QMetaObject::invokeMethod (this, [this, pad]
            {
                addSongScene (patternBar->sceneBank * seq::kSlotsPerBank + pad - 1, -1);
            }, Qt::QueuedConnection);
            return;
        }
        if (padKeyboard && selectHeld && ! arrangerMode)   // V6f1 : SELECT + pad = choisir le son du pad, sans jouer
        {
            padSelectOnly[(size_t) pad] = true;      // son relachement ne joue rien non plus
            QMetaObject::invokeMethod (this, [this, pad]
            {
                selectSound (pad);
                toast (QString ("SOUND %1 : %2").arg (pad, 2, 10, QChar ('0')).arg (padLabel (pad)));
                if (maschine)
                    maschine->updateScreens();
            }, Qt::QueuedConnection);
            return;
        }
        if (padKeyboard && ! muteHeld && ! soloHeld)  // KEYBOARD : une note ; CHORDS : un accord
        {
            const bool chords = padChords;
            const int note = chords ? padChordKey (pad) : padNote (pad);
            if (note < 1)                            // pad sans accord (Chord Set : pads 13-16)
                return;
            if (noteRepeat->on && ! noteRepeat->arpOn (state.index (g, state.sound)))   // V6o : Note Repeat (V6s : un son avec Arp n'est pas repete)
            {
                padRepeat[(size_t) pad] = true;
                const int snd = state.sound;
                QMetaObject::invokeMethod (this, [this, pad, note, velocity, chords, g, snd]
                {
                    std::vector<NoteRepeat::Source> src;
                    for (int n : chords ? music::chordFor (note, keySettings) : QList<int> { note })
                        src.push_back ({ g, snd, n, velocity });
                    if (padRepeat[(size_t) pad])         // pas deja relache
                        noteRepeat->press (pad, src);
                }, Qt::QueuedConnection);
                return;
            }
            padKey[(size_t) pad] = note;
            QMetaObject::invokeMethod (this, [this, note, velocity, chords]
            {
                playKey (note, velocity, true, chords);
                if (maschine)
                    maschine->updateScreens();       // V6f1 : la case du pad s'allume sur l'ecran gauche
            }, Qt::QueuedConnection);
            return;
        }
        if (muteHeld || soloHeld)                   // MUTE / SOLO + pad : couper / solo ce son
        {
            toggleSound (g, pad, soloHeld);
            return;
        }
        if (noteRepeat->arpOn (state.index (g, pad)) && ! state.latchedMode (g, pad))   // V6s : l'Arp du son (il gagne sur le REPEAT)
        {
            padRepeat[(size_t) pad] = true;
            noteRepeat->pressArp (pad, { { g, pad, state.padNote (g, pad), velocity } });
            return;
        }
        if (noteRepeat->on && ! state.latchedMode (g, pad))   // V6o : Note Repeat : le pad se repete
        {
            padRepeat[(size_t) pad] = true;
            noteRepeat->press (pad, { { g, pad, state.padNote (g, pad), velocity } });
            return;
        }
        const int v = state.outVelocity (g, pad, velocity);   // volume du son, du groupe et master
        if (state.latchedMode (g, pad))                  // Loop SP et Audio SP : appui = marche / arret
        {
            const size_t si = (size_t) state.index (g, pad);
            if (state.spLatched[si].exchange (false))
            {
                engine->noteOff (pad, state.spNote[si], g);
                for (int j = 0; j < session::kGroups * 16; ++j)   // ses sons lies s'arretent avec elle
                    if (session::State::hasBit (state.linkMask[si], j))
                        engine->cut (j % 16 + 1, j / 16);
                QMetaObject::invokeMethod (this, [this] { refreshSpLoops(); }, Qt::QueuedConnection);
                return;
            }
            if (v > 0 && state.audible (g, pad) && state.hasInstrument[si])
            {
                state.spNote[si] = state.pitched (g, pad, state.padNote (g, pad));
                links::applyCuts (*engine, state, g, pad);
                state.spLatched[si] = true;
                engine->hit (pad, v, state.spNote[si], g, true, state.releaseMs[si],
                             -1, state.effSynth (g, pad), state.pan (g, pad), state.poly (g, pad));   // -1 : Loop SP
                links::playLinks (*engine, state, g, pad, velocity, state.padNote (g, pad), -1);   // lies : en boucle aussi
                QMetaObject::invokeMethod (this, [this] { refreshSpLoops(); }, Qt::QueuedConnection);
            }
            std::lock_guard<std::mutex> lk (recLock);
            recordStart (padRec[(size_t) pad], pad - 1, state.padNote (g, pad), velocity);
            return;
        }
        padSent[(size_t) pad] = state.pitched (g, pad, state.padNote (g, pad));   // la fin de note coupera celle-ci
        if (v > 0 && state.audible (g, pad) && state.hasInstrument[(size_t) state.index (g, pad)])
        {
            if (links::applyCuts (*engine, state, g, pad))   // ce pad coupe ses « Cuts »
                QMetaObject::invokeMethod (this, [this] { refreshSpLoops(); }, Qt::QueuedConnection);
            engine->hit (pad, v, padSent[(size_t) pad], g, state.held (g, pad), state.releaseMs[(size_t) state.index (g, pad)],
                         0, state.effSynth (g, pad), state.pan (g, pad), state.poly (g, pad));
            bool spChanged = false;
            auto held = links::playLinks (*engine, state, g, pad, velocity, state.padNote (g, pad), 0, true, &spChanged);   // sons lies
            if (spChanged)
                QMetaObject::invokeMethod (this, [this] { refreshSpLoops(); }, Qt::QueuedConnection);
            std::lock_guard<std::mutex> lk (linkLock);
            padLinkHeld[(size_t) pad] = std::move (held);
        }
        std::lock_guard<std::mutex> lk (recLock);
        recordStart (padRec[(size_t) pad], pad - 1, state.padNote (g, pad), velocity);
    }
    else
    {
        if (padSelectOnly[(size_t) pad].exchange (false))   // V6f1 : fin d'un SELECT + pad : rien a arreter
            return;
        if (padRepeat[(size_t) pad].exchange (false))   // V6o : fin d'un pad du Note Repeat
        {
            QMetaObject::invokeMethod (this, [this, pad] { noteRepeat->release (pad); liveCheck(); }, Qt::QueuedConnection);
            noteRepeat->release (pad);
            return;
        }
        if (padKey[(size_t) pad] > 0)                 // mode KEYBOARD : fin de la note de ce pad
        {
            const int note = padKey[(size_t) pad].exchange (0);
            QMetaObject::invokeMethod (this, [this, note]
            {
                playKey (note, 0, false);             // puis liveCheck
                if (maschine)
                    maschine->updateScreens();       // V6f1 : la case s'eteint
            }, Qt::QueuedConnection);
            return;
        }
        if (state.held (padGroup[(size_t) pad], pad)
            && ! state.latchedMode (padGroup[(size_t) pad], pad))   // Loop SP / Audio SP : ils continuent
            engine->noteOff (pad, padSent[(size_t) pad], padGroup[(size_t) pad]);
        {
            std::lock_guard<std::mutex> lk (linkLock);   // sons lies tenus : fin de note aussi
            for (const auto& h : padLinkHeld[(size_t) pad])
                engine->noteOff (h.sound, h.note, h.group);
            padLinkHeld[(size_t) pad].clear();
        }
        {
            std::lock_guard<std::mutex> lk (recLock);
            recordEnd (padRec[(size_t) pad]);
        }
        QMetaObject::invokeMethod (this, [this] { liveCheck(); }, Qt::QueuedConnection);
    }
}

void MainWindow::playNote (int note, int velocity, bool down)
{
    const int snd = state.sound;
    const int v = state.outVelocity (state.group, snd, velocity);
    // Loop SP au clavier : chaque note se lance en boucle a l'appui, et s'arrete au 2e appui
    if (state.latchedMode (state.group, snd))
    {
        const int si = state.index (state.group, snd);
        const int key = si * 128 + note;
        if (! down)
        {
            if (keyboardView)
                keyboardView->setActive (note, spKeys.contains (key));
            std::lock_guard<std::mutex> lk (recLock);
            if (noteRec.contains (note))
                recordEnd (noteRec[note]);
            return;
        }
        if (spKeys.contains (key))
        {
            const LiveNote live = spKeys.take (key);
            engine->noteOff (live.sound, live.sent, live.group);
            bool other = false;                       // ce son tourne encore (autre note, ou pad) ?
            for (auto it = spKeys.cbegin(); it != spKeys.cend(); ++it)
                other |= it.key() / 128 == si;
            if (! other)
                state.spLatched[(size_t) si] = false;
            if (keyboardView)
                keyboardView->setActive (note, false);
        }
        else if (v > 0 && state.audible (state.group, snd) && state.hasInstrument[(size_t) si])
        {
            const LiveNote live { snd, state.pitched (state.group, snd, note), state.group };
            spKeys.insert (key, live);
            state.spLatched[(size_t) si] = true;
            engine->hit (snd, v, live.sent, state.group, true, state.releaseMs[(size_t) si],
                         -1, state.effSynth (state.group, snd), state.pan (state.group, snd), state.poly (state.group, snd));
            if (keyboardView)
                keyboardView->setActive (note, true);
            std::lock_guard<std::mutex> lk (recLock);
            recordStart (noteRec[note], snd - 1, note, velocity);
        }
        refreshSpLoops();
        return;
    }
    if (down)
    {
        const LiveNote live { snd, state.pitched (state.group, snd, note), state.group };
        liveNotes.insert (note, live);                // le relachement coupera exactement cette note
        if (v > 0 && state.audible (state.group, snd) && state.hasInstrument[(size_t) state.index (state.group, snd)])
            engine->hit (snd, v, live.sent, state.group, state.held (state.group, snd), state.releaseMs[(size_t) state.index (state.group, snd)],
                         0, state.effSynth (state.group, snd), state.pan (state.group, snd), state.poly (state.group, snd));
        if (keyboardView)
            keyboardView->setActive (note, true);
        std::lock_guard<std::mutex> lk (recLock);
        recordStart (noteRec[note], snd - 1, note, velocity);
        return;
    }
    if (keyboardView)
        keyboardView->setActive (note, false);
    {
        std::lock_guard<std::mutex> lk (recLock);
        if (noteRec.contains (note))
            recordEnd (noteRec[note]);
    }
    const LiveNote live = liveNotes.contains (note) ? liveNotes.take (note) : LiveNote { snd, note, state.group };
    engine->noteOff (live.sound, live.sent, live.group);
}

void MainWindow::recordStart (RecNote& slot, int track, int note, int velocity)
{
    // REC arme et lecture en cours : la note va dans le pattern du groupe, a sa place exacte
    slot.active = false;
    if (! recArmed || ! transport->playing())
        return;
    if (! takeSaved[(size_t) state.group].exchange (true))
        remember (state.group);                       // avant la 1re note de la prise
    slot.where = sequencer.record (state.group, track, note, velocity, transport->position(), chordMerge);
    slot.start = std::chrono::steady_clock::now();
    slot.active = true;
    QMetaObject::invokeMethod (this, [this] { patternView->update(); }, Qt::QueuedConnection);
}

void MainWindow::recordEnd (RecNote& slot)
{
    if (! slot.active)
        return;
    slot.active = false;
    const double held = std::chrono::duration<double> (std::chrono::steady_clock::now() - slot.start).count();
    sequencer.setLength (slot.where, held / transport->rowSeconds());   // duree = temps d'appui
    QMetaObject::invokeMethod (this, [this] { patternView->update(); }, Qt::QueuedConnection);
}

// ------------------------------------------------------------------------------- selections

void MainWindow::selectGroup (int group)
{
    QTimer::singleShot (0, this, [this] { if (patternManagerRefresh) patternManagerRefresh(); if (palette) palette->update(); if (soundMixRefresh) soundMixRefresh(); if (songView) songView->update(); });   // la liste suit le groupe
    state.group = qBound (0, group, kGroups - 1);
    if (patternBar)
        patternBar->refresh();
    QSettings().setValue ("group", state.group.load());
    loadGroupKey();                                  // lot 6b : la tonalite du groupe
    refreshGroups();
    refreshAll();
}

void MainWindow::selectSound (int sound)
{
    if (soundMixer)
        QTimer::singleShot (0, soundMixer, [this] { soundMixer->update(); });   // nom du son joue en blanc
    state.sound = qBound (1, sound, 16);
    refreshAll();
}

void MainWindow::setOctave (int octave)
{
    // Les notes tenues gardent leur hauteur : leur fin de note est deja memorisee.
    state.octave = qBound (0, octave, 7);
    storeGroupKey();                                 // lot 6b : octave du groupe (et des groupes lies)
    QSettings().setValue ("octave", state.octave.load());
    refreshAll();
    statusBar()->showMessage (tr ("Octave %1").arg (state.octave.load()), 800);
}

void MainWindow::refreshAll()
{
    refreshArpPanel();                               // V6p : le motif du groupe choisi
    if (patternBar)
        patternBar->refresh();                       // patterns / scenes du groupe
    refreshSoundPanel();
    refreshPluginButtons();                          // V6a3 : actif seulement si le son a un plugin
    if (rollTitle)                                   // Piano Roll : le son choisi
        {
            const QString full = tr ("SND %1 — %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (state.group, state.sound));   // V6q2 : SND
            rollTitle->setText (rollTitle->fontMetrics().elidedText (full, Qt::ElideRight, rollTitle->width() - 4));
            rollTitle->setToolTip (full);
        }
    const QColor c = groupColor (state.group);
    pads->setColor (c);
    pads->setGroup (state.group);
    if (tracker)                                     // en-tete du Tracker : noms des sons
    {
        QStringList names;
        for (int p = 1; p <= 16; ++p)
            names << padName (state.group, p);
        tracker->setTrackNames (names);
        if (rollTracker)
            rollTracker->setTrackNames (names);
    }
    pads->setSelected (state.sound);
    for (int p = 1; p <= 16; ++p)
    {
        pads->setLabel (p, padLabel (p));
        const size_t li = (size_t) state.index (state.group, p);   // sons lies / coupures
        QStringList mk;
        if (session::State::anyBit (state.linkMask[li]))
            mk << "LINK";
        if (session::State::anyBit (state.cutMask[li]))
            mk << "CUT";
        pads->setMarks (p, mk.join (" "));
    }
    {
        std::array<bool, 16> empty {};
        for (int p = 1; p <= 16; ++p)
            empty[(size_t) p - 1] = padChords ? padChordKey (p) < 1
                                              : ! state.hasInstrument[(size_t) state.index (state.group, p)];
        pads->setEmpty (empty);
    }
    piano->setColor (c);
    piano->setBaseNote (12 * (state.octave + 1));
    octaveLabel->setText (tr ("Octave %1   Velocity %2").arg (state.octave.load()).arg (state.velocity.load()));
    if (octaveSpin)
    {
        const QSignalBlocker b1 (octaveSpin), b2 (velocitySpin);
        octaveSpin->setValue (state.octave);
        velocitySpin->setValue (state.velocity);
    }
    updateKeyLabels();                               // les lettres suivent l'octave
    refreshMaschine();
}

void MainWindow::refreshGroups()
{
    // Les 8 boutons montrent la banque du groupe choisi (A-H ou A2-H2), dans leurs couleurs
    const int bank = state.group >= 8 ? 8 : 0;
    bankButton->setChecked (bank == 8);
    if (mixBankButton)
        mixBankButton->setChecked (bank == 8);
    for (int i = 0; i < 8; ++i)
    {
        auto* b = groupButtons[(size_t) i];
        const int g = bank + i;
        const QString tag = state.groupMute[(size_t) g] ? " M" : state.groupSolo[(size_t) g] ? " S" : "";
        b->setText (state.groupLabel[(size_t) g].isEmpty() ? groupName (g) + tag : groupName (g) + tag + "\n" + state.groupLabel[(size_t) g]);
        b->setChecked (g == state.group);
        const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);   // muet : gris
        b->setStyleSheet (QString ("QPushButton { color: %1; border: 2px solid %1; background: #17171c; font-size: 16px; font-weight: bold; }"
                                   "QPushButton:checked { color: #111; background: %1; }").arg (css (c)));
    }
    if (mixer)
        mixer->update();
    if (soundMixer)
        soundMixer->update();
    if (patternView)
    {
        patternView->clearSelection();               // autre groupe : autre pattern
        const QSignalBlocker block (lengthBox);
        refreshPadNotesButton();                     // lot 6 : decalage du groupe
        lengthBox->setValue (sequencer.patternLength (state.group));
        patternView->update();
    }
    if (pads && patternView && mixer)
        refreshMuteSolo();                           // M / S du nouveau groupe
}

void MainWindow::refreshStats()
{
    stats.update();
    // Code couleur : vert < 80 %, orange de 80 a 95 %, rouge au-dela
    const auto colored = [] (const QString& text, double percent)
    {
        const char* c = percent > 95 ? "#ff4040" : percent >= 80 ? "#ffa020" : "#3ccf6e";
        return QString ("<span style='color:%1'>%2</span>").arg (c, text);
    };
    QStringList parts;
    if (stats.valid())
    {
        parts << colored (tr ("CPU %1 %").arg (stats.cpuPercent(), 3, 'f', 0, QChar (0xA0)), stats.cpuPercent())
              << colored (tr ("RAM %1 / %2 GB").arg (stats.memUsedGB(), 0, 'f', 1).arg (stats.memTotalGB(), 0, 'f', 0),
                          100.0 * stats.memUsedGB() / stats.memTotalGB());
    }
    if (engine->state().cpu >= 0)
        parts << colored (tr ("Audio %1 %").arg (engine->state().cpu, 3, 'f', 0, QChar (0xA0)), engine->state().cpu);
    parts << tr ("App %1 MB").arg (stats.appMB(), 5, 'f', 0, QChar (0xA0));
    statsLabel->setText (parts.join ("<span style='color:#55555e'> &nbsp;|&nbsp; </span>"));
    // Largeur fixe : chiffres sur une largeur constante, et la zone ne retrecit jamais (pas de saut)
    {
        // mesure sur le texte seul (sizeHint grandirait avec la largeur minimale : la fenetre glissait)
        QTextDocument doc;
        doc.setHtml (statsLabel->text());
        const int w = statsLabel->fontMetrics().horizontalAdvance (doc.toPlainText()) + 12;
        if (w > statsLabel->minimumWidth() && w < 900)
            statsLabel->setMinimumWidth (w);
    }
}

void MainWindow::refreshMaschine()
{
    arrangerMode = songView && ! songView->visibleRegion().isEmpty();   // la vue Song est devant
    gridOnScreen = gridShown();                      // Scene Grid devant : PATTERN / SCENE + pad la modifient
    if (! maschine)
        return;
    maschine->updateLights();
    maschine->updateScreens();
}

// lot 5 (09/12) : textes d'etat gardes ; affiches dans Preferences quand la boite est ouverte
void MainWindow::setEngineText (const QString& text)
{
    engineText = text;
    if (engineLabel)
        engineLabel->setText (text);
}

void MainWindow::setMaschineText (const QString& text)
{
    maschineText = text;
    if (maschineLabel)
        maschineLabel->setText (text);
}

void MainWindow::refreshMaschineButton()
{
    if (maschineButton)
        maschineButton->setText (maschine && maschine->isOpen() ? tr ("Give back to NI") : tr ("Connect"));
}

void MainWindow::refreshEngine()
{
    const AudioState& a = engine->state();
    if (! a.valid())
    {
        if (engine->running())
            setEngineText (tr ("Audio engine: starting..."));
        else if (! opts.engine)
            setEngineText (tr ("Audio engine: not started (--no-engine)"));
        return;
    }
    setEngineText (tr ("Audio engine: running \u2014 %1, %2 Hz, buffer %3, latency %4 ms%5")
                              .arg (a.device).arg (a.rate, 0, 'f', 0).arg (a.buffer)
                              .arg (a.latencyMs, 0, 'f', 1)
                              .arg (a.xruns > 0 ? tr (", %1 dropouts").arg (a.xruns) : QString()));

}

// --------------------------------------------------------------------- Maschine : boutons

void MainWindow::onMaschineButton (const QString& name, bool down)
{
    if (name == "tempo")
        maschine->setProperty ("tempoHeld", down);
    if (name == "swing")                             // tenu + molette : swing
    {
        maschine->setProperty ("swingHeld", down);
        if (down)
            toast (QString ("SWING %1 % (turn the jog wheel)").arg (state.swing.load()));
        return;
    }
    // V6i1 : onglet Multi a l'ecran : Shift + SOLO = A/S des pistes, MUTE tenu + SOLO = A/M
    if (name == "solo" && down && multiShown() && (maschine->property ("shiftHeld").toBool() || muteHeld))
    {
        const bool solo = ! muteHeld;
        clearMultiMuteSolo (solo);
        toast (solo ? "MULTI : ALL SOLO OFF" : "MULTI : ALL UNMUTED");
        return;
    }
    if (name == "mute" && down && maschine->property ("shiftHeld").toBool())   // Shift + MUTE : panique
    {
        releaseAllKeys();
        noteRepeat->releaseAll();                    // V6s4 : le Repeat et les arpeges s'arretent aussi
        for (auto& r : padRepeat)                    //        (notes gardees par Hold comprises)
            r = false;
        arpKeys.clear();
        engine->panic();                             // tous les sons se coupent
        for (auto& l : state.spLatched)              // boucles SP comprises
            l = false;
        refreshSpLoops();
        toast ("ALL SOUNDS OFF");
        return;
    }
    if (name == "note_repeat" && down)               // V6o : Note Repeat (menu sur l'ecran gauche)
    {
        if (maschineShift)                           // V6s : Shift + NOTE REPEAT : page ARP du son choisi
        {
            QMetaObject::invokeMethod (this, [this] { arpMenuButton(); }, Qt::QueuedConnection);
            return;
        }
        QMetaObject::invokeMethod (this, [this] { noteRepeatButton(); }, Qt::QueuedConnection);
        return;
    }
    if (name == "lock" && down)                      // V6o : LOCK : il reste en marche, le menu se ferme
    {
        QMetaObject::invokeMethod (this, [this] { noteRepeatLock(); }, Qt::QueuedConnection);
        return;
    }
    if (down && noteRepeat->menu && name.startsWith ("screen_"))   // V6s : boutons du menu (ARP ON, pages, HOLD)
    {
        QMetaObject::invokeMethod (this, [this, name] { nrScreenButton (name); }, Qt::QueuedConnection);
        return;
    }
    if (name == "erase")                             // V6d1 : tenu, pour SHIFT + ERASE + groupe
        eraseHeld = down;
    if (name == "arranger")                          // ARRANGER : vue Song (2e appui : retour)
    {
        if (down)
            toggleView (7, "SONG");
        return;
    }
    if (down && arrangerMode && arrangerButton (name))   // vue Song : ERASE, DUPLICATE, ecrans 3/5/6/7...
        return;
    if (name == "mute" || name == "solo")           // tenus : + groupe ou + pad
    {
        (name == "mute" ? muteHeld : soloHeld) = down;
        refreshMaschine();
        return;
    }
    if (name == "pattern" || name == "scene")        // tenus + pad : choisir un pattern / une scene
    {
        std::atomic<bool>& held = name == "pattern" ? patternHeld : sceneHeld;
        held = down;
        if (down)
        {
            holdUsed = false;
            toast (name == "pattern" ? QString ("PATTERN + pad (bank %1)").arg (patternBar->patternBank + 1)
                                     : QString ("SCENE + pad (bank %1)").arg (patternBar->sceneBank + 1));
        }
        else if (! holdUsed && name == "pattern")    // PATTERN seul : vue Pattern (comme avant)
            toggleView (1, "PATTERN");
        else if (! holdUsed)                         // SCENE seul : vue Scenes (2e appui : retour)
            toggleView (6, "SCENES");
        refreshMaschine();                           // lumieres PATTERN / SCENE
        return;
    }
    if (name == "duplicate")                         // DUPLICATE tenu + source + cible (pad ou groupe)
    {
        duplicateHeld = down;
        dupGroup = -1;
        dupPad = 0;
        if (down)
            toast ("DUPLICATE: source, then target");
        return;
    }
    if (name == "rec")                               // V6g : tenu, pour REC + TAP (decompte)
        maschine->setProperty ("recHeld", down);
    if (name == "tap")
    {
        maschine->setProperty ("tapHeld", down);
        if (down && maschine->property ("recHeld").toBool())   // V6g : REC tenu + TAP : decompte 4 3 2 1
        {
            tapTurned = true;                         // le relache de TAP ne touche pas au metronome
            startCountIn();
            return;
        }
        if (down)
            tapTurned = false;
        else if (! tapTurned)                         // TAP seul : metronome marche / arret
            metroButton->toggle();
        return;
    }
    if (name == "select")                            // tenu : SELECT + pad (vue Song)
    {
        selectHeld = down;
        if (stepMode)                                // lot 4 : STEP + SELECT : les 16 sons
            refreshMaschine();
        else if (maschine)
            maschine->updateLights();                // lot 7 : SELECT vif quand il est tenu
        return;
    }
    if (name == "shift")                             // tenu / relache (avant : restait « tenu »)
    {
        maschine->setProperty ("shiftHeld", down);
        maschineShift = down;
        return;
    }
    if (! down)
        return;
    const bool shift = maschine->property ("shiftHeld").toBool();
    if (name == "step")                              // lot 4 : STEP marche / arret
    {
        setStepMode (! stepMode);
        return;
    }
    if (stepMode && (name == "keyboard" || name == "chords" || name == "pad_mode"))
    {                                                // lot 4 : comme le pilote : un autre mode quitte STEP
        stepMode = false;
        stepManualPage = -1;
    }
    if (! stepMode && ! padKeyboard && ! noteRepeat->menu && (name == "nav_prev" || name == "nav_next"))
    {                                                // lot 6 : Pad mode : < > = demi-ton, Shift + < > = octave
        shiftPadNotes ((name == "nav_next" ? 1 : -1) * (shift ? 12 : 1));
        return;
    }
    if (stepMode && (name == "nav_prev" || name == "nav_next"))   // lot 4 : < > : page de 16 pas
    {
        const int pages = (std::max (1, sequencer.patternLength (state.group)) + 15) / 16;
        stepManualPage = std::clamp (stepPage() + (name == "nav_next" ? 1 : -1), 0, pages - 1);
        if (! transport->playing())
            patternView->setCurrentCell (stepManualPage * 16 + patternView->selectedRow() % 16, patternView->selectedTrack());
        toast (QString ("STEP PAGE %1/%2").arg (stepManualPage + 1).arg (pages));
        refreshMaschine();
        return;
    }
    if (false)
        ;
    else if (name == "play")
    {
        if (! cancelCountIn())                        // V6g : PLAY pendant le decompte : annule
        {
            if (transport->playing())
                transport->pause();
            else if (! refusePlay())                  // lot 2b : rien a jouer
                transport->play();
        }
    }
    else if (name == "restart")
        restartPressed();
    else if (name == "rec")
    {
        if (countInBeat >= 0)                         // REC pendant le decompte : on l'arrete, REC desarme
        {
            cancelCountIn();
            recButton->setChecked (false);
        }
        else if (! recButton->isChecked() && countInBox && countInBox->isChecked() && ! transport->playing())
            startCountIn();                           // V6g : case Count-in cochee : decompte
        else
            recButton->toggle();
    }
    else if (name == "stop")
    {
        if (! cancelCountIn())                        // V6g : STOP pendant le decompte : annule
            stopPressed();                           // Song : pause
    }
    else if (name.startsWith ("group_") && name.size() == 7)
    {
        const int i = name.at (6).toLatin1() - 'a';                // A-H ; Shift = A2-H2
        const bool bank2 = shift ? state.group < 8 : state.group >= 8;
        if (duplicateHeld)                           // DUPLICATE + groupe + groupe : copie du groupe
        {
            const int g = i + (bank2 ? 8 : 0);
            if (dupGroup < 0 || dupPad != 0)
            {
                dupGroup = g;
                dupPad = 0;
                toast (QString ("COPY GROUP %1 TO ?").arg (groupName (g)));
            }
            else if (dupGroup != g)
            {
                transferGroup (dupGroup, g, Transfer::Copy);
                dupGroup = -1;
            }
        }
        else if (eraseHeld && ! arrangerMode)         // V6d1 : SHIFT + ERASE + groupe, deux fois : vider le groupe
        {
            const int g = i + (state.group >= 8 ? 8 : 0);   // Shift ne change pas de banque ici
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (! shift)                              // ERASE seul : trop pres de PLAY / REC, on ne fait rien
                toast ("SHIFT + ERASE + GROUP TO DELETE IT");
            else if (eraseAskGroup != g || now > eraseAskUntil)
            {
                eraseAskGroup = g;
                eraseAskUntil = now + 3000;
                toast (QString ("DELETE GROUP %1? PRESS %1 AGAIN").arg (groupName (g)));
            }
            else
            {
                eraseAskGroup = -1;
                deleteGroups ({ g }, false);        // la confirmation, c'est le 2e appui
            }
        }
        else if (muteHeld || soloHeld)                    // MUTE / SOLO + groupe
            toggleGroup (i + (state.group >= 8 ? 8 : 0), soloHeld);
        else
            selectGroup (i + (bank2 ? 8 : 0));
    }
    else if (name == "nav_up" || name == "nav_down")
        setOctave (state.octave + (name == "nav_up" ? 1 : -1));
    // Vues de l'app (comme PATTERN / EVENTS / MIXER du prototype)
    else if (name == "events")
        toggleView (2, "PIANO ROLL");
    else if (name == "keyboard")                     // pads : le son choisi sur 16 notes (bascule)
        setPadKeyboard (! (padKeyboard && ! padChords));
    else if (name == "chords")                       // pads : les accords du menu Chords (bascule) ; Shift = le menu
    {
        if (shift)
        {
            showLeftTab (3);
            if (chordMenuButton)
                chordMenuButton->showMenu();
        }
        else
        {
            setPadChords (! padChords);
            if (padChords)
                showLeftTab (3);                     // onglet Keyboard : le menu Chords est la
        }
    }
    else if (name == "pad_mode")                     // pads : les 16 sons
        setPadKeyboard (false);
    else if (name == "plug_in")                      // PLUG-IN : reglages du son choisi ; Shift = sa fenetre
    {
        if (! shift)
            toggleView (4, "SOUND");
        else if (plugins::isPluginSound (state.samples[(size_t) state.index (state.group, state.sound)]))
        {
            toast ("PLUGIN WINDOW");                  // V6a3 : comme le bouton « Plugin » des vues
            openPluginWindow (state.group, state.sound);
        }
        else
            toast ("NO PLUGIN ON THIS SOUND");
    }
    else if (name == "mixer")
        toggleView (0, "MIXER");
    else if (name == "variation")                    // nouveau tirage ; Shift = la fenetre Generate
        shift ? openGenerate() : quickVariation();
    else if (name == "sampling")                     // mode du son ; Shift = Edit Loop
    {
        if (openLoopDialog)                          // fenetre Edit Loop ouverte : SAMPLING la ferme (reglages gardes)
        {
            openLoopDialog->accept();
            toast ("EDIT LOOP closed");
        }
        else
            shift ? editLoop (state.sound) : cyclePlayMode();
    }
    else if (name == "nav_left" || name == "nav_right")   // case du pattern : ligne (Shift = piste)
    {
        const int step = name == "nav_right" ? 1 : -1;
        showLeftTab (1);
        shift ? patternView->moveCursor (0, step) : patternView->moveCursor (step, 0);
    }
    else if (name == "nav_click")                    // appui molette : la note du son choisi (mode EDIT)
    {
        showLeftTab (1);
        if (editMode)
            addNoteAtCursor();
        else
            toast ("Edit is off");
    }
}

// ------------------------------------------------------------ clavier de l'ordinateur

bool MainWindow::eventFilter (QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize)
        if (auto* dock = qobject_cast<QDockWidget*> (watched); dock && dock->parentWidget() == this)
            repaintDockSoon();
    if (watched == soundUi.title && event->type() == QEvent::MouseButtonDblClick)   // V6r : renommer le son
    {
        QMetaObject::invokeMethod (this, [this] { renameSound (state.group, state.sound); }, Qt::QueuedConnection);
        return true;
    }
    if (auto* bar = qobject_cast<QTabBar*> (watched); bar && bar->property ("dockTabs").toBool())
        if (tabDrag (bar, event))
            return true;
    if (event->type() == QEvent::Enter && helpLine && watched->isWidgetType())   // aide de la vue survolee
        showHelpFor (static_cast<QWidget*> (watched));
    if (event->type() == QEvent::MouseButtonPress)    // zone cliquee : la cible de Cmd+C / X / V
    {
        for (auto* w = qobject_cast<QWidget*> (watched); w; w = w->parentWidget())
        {
            if (w == pads)
            {
                lastArea = Area::Pads;
                break;
            }
            if (w == patternView || w == pianoRoll || w == tracker || w == rollTracker || w == stepView)
            {
                lastArea = Area::Pattern;
                lastNoteViewRoll = w == pianoRoll;   // 03/12 : Quantize vise la vue cliquee
                break;
            }
            if (w == songView || w == songSceneList)
            {
                lastArea = Area::Song;
                break;
            }
            if (w->property ("patternSlot").isValid())   // lot 2b : une case de Pattern select
            {
                lastArea = Area::PatternSelect;
                patternSelTarget = patternBar->patternBank * 16 + w->property ("patternSlot").toInt();
                break;
            }
        }
    }
    if (auto* b = qobject_cast<QPushButton*> (watched); b && b->property ("groupIndex").isValid())
    {
        // Bouton de groupe : le glisser (copier / deplacer le groupe) ; y lacher un pad ou un groupe
        const int i = b->property ("groupIndex").toInt();
        switch (event->type())
        {
            case QEvent::MouseButtonPress:
            {
                auto* m = static_cast<QMouseEvent*> (event);
                lastArea = Area::Groups;
                const int g = b->property ("groupAbs").isValid() ? b->property ("groupAbs").toInt() : i + (state.group >= 8 ? 8 : 0);
                if (m->button() == Qt::LeftButton && (m->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)))
                {
                    // Choisir des groupes sans changer de groupe : Cmd + clic = celui-ci, Shift + clic = de .. a
                    if (groupChosen.isEmpty())
                        groupChosen.insert (state.group);
                    if (m->modifiers() & Qt::ControlModifier)
                        groupChosen.contains (g) ? (void) groupChosen.remove (g) : (void) groupChosen.insert (g);
                    else
                    {
                        const int from = groupAnchor >= 0 ? groupAnchor : state.group.load();
                        for (int k = std::min (from, g); k <= std::max (from, g); ++k)
                            groupChosen.insert (k);
                    }
                    groupAnchor = g;
                    refreshMuteSolo();
                    return true;                     // pas de changement de groupe
                }
                if (m->button() == Qt::LeftButton)
                {
                    if (! groupChosen.isEmpty())     // clic simple : fin de la selection
                    {
                        groupChosen.clear();
                        refreshMuteSolo();
                    }
                    groupAnchor = g;
                    groupPress = m->position().toPoint();
                    groupPressIndex = i;
                }
                break;
            }
            case QEvent::MouseMove:
            {
                auto* m = static_cast<QMouseEvent*> (event);
                if (groupPressIndex == i && (m->buttons() & Qt::LeftButton)
                    && (m->position().toPoint() - groupPress).manhattanLength() >= QApplication::startDragDistance() * 2)
                {
                    groupPressIndex = -1;
                    const int g = b->property ("groupAbs").isValid() ? b->property ("groupAbs").toInt() : i + (state.group >= 8 ? 8 : 0);
                    auto* mime = new QMimeData;
                    mime->setData (kGroupMime, QByteArray::number (g));
                    auto* drag = new QDrag (b);
                    drag->setMimeData (mime);
                    drag->setPixmap (b->grab().scaled (b->size() * 0.7, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    drag->exec (Qt::CopyAction | Qt::MoveAction);
                    b->setDown (false);
                    return true;
                }
                break;
            }
            case QEvent::MouseButtonRelease:
                groupPressIndex = -1;
                break;
            case QEvent::DragEnter:
            case QEvent::DragMove:
            {
                auto* d = static_cast<QDropEvent*> (event);
                const bool ok = d->mimeData()->hasFormat (kSoundMime) || d->mimeData()->hasFormat (kGroupMime);
                ok ? d->acceptProposedAction() : d->ignore();
                return true;
            }
            case QEvent::Drop:
            {
                auto* d = static_cast<QDropEvent*> (event);
                d->acceptProposedAction();
                // copie des donnees : la fenetre s'ouvre apres la fin du glisser
                auto* copy = new QMimeData;
                for (const char* f : { kSoundMime, kGroupMime })
                    if (d->mimeData()->hasFormat (f))
                        copy->setData (f, d->mimeData()->data (f));
                const int tg = b->property ("groupAbs").isValid() ? b->property ("groupAbs").toInt() : i + (state.group >= 8 ? 8 : 0);
                QMetaObject::invokeMethod (this, [this, tg, copy] { groupDropped (tg, copy); delete copy; }, Qt::QueuedConnection);
                return true;
            }
            default:
                break;
        }
    }
    if (event->type() == QEvent::KeyRelease && maschine && static_cast<QKeyEvent*> (event)->key() == Qt::Key_Shift)
        maschine->setProperty ("shiftHeld", false);
    if (event->type() == QEvent::KeyRelease)
    {
        // Une touche qui joue une note : son relachement passe toujours (Cmd, Alt, menu ouvert,
        // champ de saisie...), sinon la note resterait tenue jusqu'a la securite du moteur (30 s)
        auto* k = static_cast<QKeyEvent*> (event);
        if (! k->isAutoRepeat() && keyNotes.contains (k->key()))
        {
            const int note = keyNotes.take (k->key());
            playKey (note, 0, false);
            piano->setHeld (note, false);
            return true;
        }
    }
    if (event->type() == QEvent::ApplicationDeactivate)
        releaseAllKeys();                            // on change d'app en tenant une touche
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
    {
        // Pas de notes quand on tape dans un champ (tempo...)
        QWidget* focus = QApplication::focusWidget();
        const bool typing = qobject_cast<QLineEdit*> (focus) || qobject_cast<QAbstractSpinBox*> (focus)
                         || QApplication::activePopupWidget() || QApplication::activeModalWidget();   // menu, dialogue
        if (! typing && handleKey (static_cast<QKeyEvent*> (event), event->type() == QEvent::KeyPress))
            return true;
    }
    return QMainWindow::eventFilter (watched, event);
}

bool MainWindow::handleKey (QKeyEvent* e, bool down)
{
    if (e->isAutoRepeat())
        return keyNotes.contains (e->key()) || e->key() == Qt::Key_Space;   // touche tenue : on ignore
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier))
        return false;                                // raccourcis du systeme
    if (! down)
    {
        if (! keyNotes.contains (e->key()))
            return false;
        const int note = keyNotes.take (e->key());   // la note jouee a l'appui, meme si l'octave a change
        playKey (note, 0, false);
        piano->setHeld (note, false);
        return true;
    }
    if (e->key() == Qt::Key_Space)
    {
        if (! cancelCountIn())                        // V6g : pendant le decompte, espace l'annule
        {
            if (transport->playing())
                transport->pause();
            else if (! refusePlay())                  // lot 2b : rien a jouer
                transport->play();
        }
        return true;
    }
    if (activeTracker() && trackerKey (e))
        return true;
    if (lastArea == Area::Song && songView && ! songView->visibleRegion().isEmpty() && songKey (e))
        return true;
    if (stepView && ! stepView->visibleRegion().isEmpty() && stepsKey (e))
        return true;
    if (patternSelectKeys (e))                       // lot 2b : Suppr sur le pattern clique
        return true;
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && rollShown())
    {
        if (refuseRollLocked())                      // lot 4
            return true;
        if (const int n = pianoRoll->deleteSelection())
            statusBar()->showMessage (tr ("%1 note(s) erased").arg (n), 1200);
        return true;
    }
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && patternShown() && ! editMode)
    {
        statusBar()->showMessage (tr ("Turn \"Edit: Click or Enter\" on to erase notes with Del"), 1500);
        return true;
    }
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && patternShown())
    {
        const QList<QPoint> sel = patternView->selection();     // les notes choisies, sinon la case
        remember (state.group);
        if (sel.isEmpty())
            sequencer.setCell (state.group, patternView->selectedRow(), patternView->selectedTrack(), {});
        for (const QPoint& c : sel)
            sequencer.setCell (state.group, c.y(), c.x(), {});
        patternView->clearSelection();
        return true;
    }
    if (patternShown())
    {
        // Fleches : deplacer la case choisie ; Entree : la note du son choisi (vue Pads)
        const int dr = e->key() == Qt::Key_Up ? -1 : e->key() == Qt::Key_Down ? 1 : 0;
        const int dt = e->key() == Qt::Key_Left ? -1 : e->key() == Qt::Key_Right ? 1 : 0;
        if (dr || dt)
        {
            patternView->moveCursor (dr, dt);
            return true;
        }
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        {
            if (editMode)
                addNoteAtCursor();
            else
                statusBar()->showMessage (tr ("Turn \"Edit: Click or Enter\" on to add / erase notes with Enter"), 1500);
            return true;
        }
    }
    if (! keysButton->isChecked())                   // jeu au clavier coupe (bouton PC KEYS)
        return false;
    char c = 0;
    if (e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z)
        c = char ('a' + (e->key() - Qt::Key_A));
    else if (e->key() == Qt::Key_Semicolon)
        c = ';';
    else if (e->text().size() == 1)
        c = e->text().at (0).toLower().toLatin1();
    if (! c)
        return false;
    const KeyLayout& lay = layoutBox->currentText() == "QWERTY" ? kQwerty : kAzerty;
    if (c == lay.octDown || c == lay.octUp)
    {
        setOctave (state.octave + (c == lay.octUp ? 1 : -1));
        return true;
    }
    if (c == lay.velDown || c == lay.velUp)
    {
        state.velocity = qBound (1, state.velocity + (c == lay.velUp ? 16 : -16), 127);
        refreshAll();
        return true;
    }
    const char* pos = c ? std::strchr (lay.notes, c) : nullptr;
    if (! pos)
        return false;
    const int note = qBound (0, 12 * (state.octave + 1) + int (pos - lay.notes), 127);
    keyNotes.insert (e->key(), note);
    playKey (note, state.velocity, true);
    piano->setHeld (note, true);
    return true;
}

void MainWindow::updateKeyLabels()
{
    const KeyLayout& lay = layoutBox->currentText() == "QWERTY" ? kQwerty : kAzerty;
    QMap<int, QString> labels;
    for (int i = 0; keysButton->isChecked() && lay.notes[i]; ++i)
        labels.insert (i, QString (QChar (lay.notes[i])).toUpper());
    piano->setKeyLabels (labels);
    if (keyboardView)                                // les lettres sur le grand clavier aussi
    {
        QMap<int, QString> byNote;
        for (auto it = labels.begin(); it != labels.end(); ++it)
            byNote.insert (12 * (state.octave + 1) + it.key(), it.value());
        keyboardView->setKeyLabels (byNote);
    }
}

void MainWindow::closeEvent (QCloseEvent* event)
{
    if (! maybeSave())
    {
        event->ignore();                              // Cancel : on reste
        return;
    }
    {
        QSettings s;                                  // disposition des panneaux, pour la prochaine fois
        s.setValue ("windowState", saveState (kLayoutVersion));
        s.setValue ("windowGeometry", saveGeometry());
        s.setValue ("layout/groupsBlockOpen", groupsDock->isVisible());   // bloc Groups (Maschine) : ouvert ?
    }
    transport->stop();
    maschine->close();                               // la Maschine revient au logiciel NI
    engine->stop();
    QMainWindow::closeEvent (event);
}

// ------------------------------------------------------------------------------- projets .fuzzy

QString MainWindow::projectsDir() const
{
    return QSettings().value ("projectsDir", Project::defaultDir()).toString();
}

void MainWindow::updateTitle()
{
    setWindowTitle (QString ("%1%2 — Fuzzy John DAW Pulses").arg (project.name, projectModified ? " *" : ""));
    if (projectLabel)
        projectLabel->setText (QString ("%1%2").arg (project.name, projectModified ? " *" : ""));
}

void MainWindow::projectChanged()
{
    // Tempo, volumes et patterns viennent d'etre remplaces : l'affichage suit
    if (mixer)
        mixer->update();
    if (soundMixer)
        soundMixer->update();
    {
        const QSignalBlocker block (lengthBox);
        lengthBox->setValue (sequencer.patternLength (state.group));
    }
    patternView->update();
    refreshGroups();
    syncArp();                                       // V6p : les motifs d'arpege du projet
    refreshArpPanel();
    refreshMaschine();
    projectModified = false;
    updateTitle();
}

void MainWindow::newProject()
{
    if (! maybeSave())
        return;
    transport->stop();
    project.reset();
    sequencer.reset();                               // patterns, scenes : tout repart de zero
    if (songsRefresh)
        songsRefresh();
    state.swing = 0;                                 // nouveau projet : sans swing
    if (swingBox)
    {
        const QSignalBlocker block (swingBox);
        swingBox->setValue (0);
    }
    for (auto* sb : { songButton, songTransportButton })   // SONG : celui du projet
        if (sb)
        {
            const QSignalBlocker block (sb);
            sb->setChecked (sequencer.songMode());
        }
    for (int g = 0; g < kGroups; ++g)
    {
        state.groupVolume[(size_t) g] = 100;
        state.groupPan[(size_t) g] = 64;
        state.padShift[(size_t) g] = 0;              // lot 6
        state.groupLabel[(size_t) g].clear();
    }
    state.resetSounds();
    state.clearFx();                                 // nouveau projet : sans effets (V5b)
    state.multi.clear();                             // V6j1 : nouveau projet : pas de pistes dans le Multi
    state.soloAll = false;                           // V6j1 : ni « Solo affects all »
    syncSamples();
    syncClips (true);                                // V6j1 : le moteur libere les blocs de l'ancien projet
    if (multiView)
        multiView->update();
    refreshMuteSolo();
    state.masterVolume = 100;
    bpmBox->setValue (QSettings().value ("general/newBpm", 120).toInt());   // Settings > General
    if (const int len = QSettings().value ("general/newLength", 16).toInt(); len != sequencer.patternLength (0))
        for (int g = 0; g < kGroups; ++g)
            sequencer.setPatternLength (g, len);
    state.keysInProject = false;                     // lot 6b : la tonalite actuelle, tous groupes lies
    applyProjectKeys();
    for (auto& v : state.padShift)
        v = 0;
    refreshPadsSpin();
    project.fromApp (sequencer, state, bpmBox->value());
    project.markSaved();
    clearHistory();
    QSettings().remove ("lastProject");
    projectChanged();
}

void MainWindow::openProject()
{
    if (! maybeSave())
        return;
    // Un projet = un dossier NOM.fuzzy ; on choisit le project.json qu'il contient
    QDir().mkpath (projectsDir());
    const QString path = QFileDialog::getOpenFileName (this, tr ("Open Project (choose project.json in a .fuzzy folder)"),
                                                       projectsDir(), tr ("Fuzzy project (project.json)"));
    if (! path.isEmpty())
        openProjectFile (path);
}

bool MainWindow::openProjectFile (const QString& path, bool quiet)
{
    pluginsSuspended = false;                        // projet (re)ouvert : les plugins rejouent
    engineCrashes.clear();
    Project loaded;
    QString error;
    if (! loaded.load (path, error))
    {
        if (! quiet)
            QMessageBox::warning (this, tr ("Open Project"), error);
        return false;
    }
    transport->stop();
    project = loaded;
    int bpm = 120;
    project.toApp (sequencer, state, bpm);
    applyProjectKeys();                              // lot 6b : tonalite des groupes (ou l'actuelle)
    bpmBox->setValue (bpm);
    project.fromApp (sequencer, state, bpm);          // reference pour savoir s'il est modifie
    syncSamples();
    syncClips (true);                                // onglet Multi (V6a) : les blocs du projet (tous recharges)
    if (multiView)
        multiView->update();
    if (songsRefresh)
        songsRefresh();                              // la liste des songs du projet
    if (swingBox)                                    // SWING du projet
    {
        const QSignalBlocker block (swingBox);
        swingBox->setValue (state.swing.load());
    }
    for (auto* sb : { songButton, songTransportButton })   // SONG : celui du projet
        if (sb)
        {
            const QSignalBlocker block (sb);
            sb->setChecked (sequencer.songMode());
        }
    clearHistory();
    project.markSaved();
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    if (projectLabel)
        projectChanged();
    return true;
}

bool MainWindow::saveProject()
{
    if (project.file.isEmpty())
        return saveProjectAs();
    savePluginStates (QFileInfo (project.file).absolutePath());   // reglages des plugins (avant le projet)
    project.fromApp (sequencer, state, bpmBox->value());
    QString error;
    // Enregistre dans le dossier du projet ouvert (meme s'il n'est pas dans le dossier par defaut)
    const QString dir = QFileInfo (QFileInfo (project.file).absolutePath()).absolutePath();
    if (! project.save (dir, error))
    {
        QMessageBox::warning (this, tr ("Save Project"), error);
        return false;
    }
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    projectModified = false;
    updateTitle();
    statusBar()->showMessage (tr ("Saved %1").arg (project.file), 3000);
    return true;
}

bool MainWindow::saveProjectAs (bool withSamples)
{
    // Emplacement et nom au choix ; le projet est un dossier NOM.fuzzy
    // 08/12 : on part toujours du dossier des projets (Preferences > General > Projects folder)
    const QString startDir = projectsDir();
    QDir().mkpath (startDir);
    const QString path = QFileDialog::getSaveFileName (this, withSamples ? tr ("Save Project With Samples") : tr ("Save Project As"),
                                                       QDir (startDir).filePath (project.name + ".fuzzy"),
                                                       tr ("Fuzzy project (*.fuzzy)"), nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty())
        return false;
    QString base = QFileInfo (path).fileName();
    if (base.endsWith (".fuzzy", Qt::CaseInsensitive))
        base.chop (6);
    const QString name = Project::cleanName (base);
    const QString dir = QFileInfo (path).absolutePath();
    // 08/12 : pas de projet DANS un autre projet (il ne pourrait plus etre deplace)
    for (QDir up (dir); ; )
    {
        if (up.dirName().endsWith (".fuzzy", Qt::CaseInsensitive))
        {
            QMessageBox::warning (this, withSamples ? tr ("Save Project With Samples") : tr ("Save Project As"),
                                  tr ("A project cannot be saved inside another project (%1).\nChoose another folder, for example the Projects folder.")
                                      .arg (up.dirName()));
            return false;
        }
        if (! up.cdUp())
            break;
    }
    const QString folder = Project::folderFor (dir, name);
    const QString target = folder + "/project.json";
    if (QFile::exists (target) && QFileInfo (target).absoluteFilePath() != project.file
        && QMessageBox::question (this, tr ("Save Project As"),
                                  tr ("A project named %1 already exists here. Replace it?").arg (name))
               != QMessageBox::Yes)
        return false;
    QDir().mkpath (folder);

    if (withSamples)
    {
        // Les samples utilises sont copies dans NOM.fuzzy/samples, le projet pointe sur les copies
        QDir().mkpath (folder + "/samples");
        QHash<QString, QString> copied;               // fichier d'origine -> copie
        int count = 0, failed = 0;
        for (QString& sample : state.samples)
        {
            if (sample.isEmpty() || QFileInfo (sample).absolutePath() == QDir (folder + "/samples").absolutePath())
                continue;
            if (session::isInstrumentPath (sample) || plugins::isPluginSound (sample))   // instrument / plugin : a part
                continue;
            if (! copied.contains (sample))
            {
                const QFileInfo src (sample);
                QString dest = folder + "/samples/" + src.fileName();
                for (int k = 2; QFile::exists (dest); ++k)   // meme nom, autre fichier : numero
                    dest = folder + "/samples/" + src.completeBaseName() + QString (" (%1).").arg (k) + src.suffix();
                if (! QFile::copy (sample, dest))
                {
                    ++failed;
                    continue;
                }
                copied.insert (sample, dest);
                ++count;
            }
            sample = copied.value (sample);
        }
        syncSamples();
        refreshAll();
        if (failed)
            QMessageBox::warning (this, tr ("Save With Samples"), tr ("%1 sample(s) could not be copied (missing file?).").arg (failed));
        statusBar()->showMessage (tr ("%1 sample(s) copied into %2").arg (count).arg (folder + "/samples"), 4000);
    }
    const QString oldName = project.name;
    project.name = name;
    savePluginStates (folder);                       // reglages des plugins (avant le projet)
    project.fromApp (sequencer, state, bpmBox->value());
    QString error;
    if (! project.save (dir, error))
    {
        project.name = oldName;
        QMessageBox::warning (this, tr ("Save Project"), error);
        return false;
    }
    // 08/12 : le dossier des projets ne change plus tout seul (seulement dans Preferences > General)
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    projectModified = false;
    updateTitle();
    if (! withSamples)
        statusBar()->showMessage (tr ("Saved %1").arg (project.file), 3000);
    return true;
}

bool MainWindow::maybeSave()
{
    if (! project.modified (sequencer, state, bpmBox->value()))
        return true;
    // Don't Save / Cancel / Save : 1re lettre en gras soulignee = sa touche (D, C, S, avec ou sans Cmd).
    // Cancel est choisi par defaut (Entree ne perd rien).
    QDialog box (this);
    box.setWindowTitle (tr ("Unsaved changes"));
    auto* col = new QVBoxLayout (&box);
    auto* text = new QLabel (tr ("Save the changes to project <b>%1</b>?").arg (project.name.toHtmlEscaped()));
    text->setContentsMargins (6, 6, 6, 10);
    col->addWidget (text);
    auto* row = new QHBoxLayout;
    int answer = 0;                                  // 0 = Cancel, 1 = Don't Save, 2 = Save
    auto button = [&] (const QString& word, int value)
    {
        auto* b = new QPushButton;
        auto* inner = new QHBoxLayout (b);
        inner->setContentsMargins (14, 0, 14, 0);
        auto* l = new QLabel (QString ("<b><u>%1</u></b>%2").arg (word.left (1).toHtmlEscaped(), word.mid (1).toHtmlEscaped()));
        l->setAttribute (Qt::WA_TransparentForMouseEvents);
        l->setStyleSheet ("background: transparent;");
        l->setAlignment (Qt::AlignCenter);
        inner->addWidget (l);
        b->setMinimumSize (l->sizeHint().width() + 34, 30);
        connect (b, &QPushButton::clicked, &box, [&box, &answer, value] { answer = value; box.accept(); });
        for (const QString& key : { word.left (1), "Ctrl+" + word.left (1) })   // Ctrl = Cmd sur Mac
            connect (new QShortcut (QKeySequence (key), &box), &QShortcut::activated, b, &QPushButton::click);
        row->addWidget (b);
        return b;
    };
    button (tr ("Don't Save"), 1);
    row->addStretch();
    auto* cancel = button (tr ("Cancel"), 0);
    auto* save = button (tr ("Save"), 2);
    save->setObjectName ("accent");
    col->addLayout (row);
    cancel->setDefault (true);
    cancel->setFocus();
    box.exec();
    if (answer == 2)
        return saveProject();
    return answer == 1;
}

// ------------------------------------------------------------------------------- panneaux et vues

QDockWidget* MainWindow::makeDock (const QString& title, const QString& name, QWidget* content)
{
    auto* dock = new QDockWidget (title, this);
    dock->setObjectName (name);                      // necessaire pour retrouver la disposition
    dock->setWidget (content);
    dock->setFeatures (QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable
                       | QDockWidget::DockWidgetClosable);
    // Panneau deplace, detache ou redimensionne : toute la fenetre est repeinte (sans trait oublie)
    auto repaintAll = [this] { QTimer::singleShot (0, this, [this] { fixSeparators(); hookTabBars(); repaint(); for (auto* w : findChildren<QWidget*>()) w->update(); }); };
    connect (dock, &QDockWidget::dockLocationChanged, this, repaintAll);
    connect (dock, &QDockWidget::topLevelChanged, this, repaintAll);
    connect (dock, &QDockWidget::visibilityChanged, this, repaintAll);
    return dock;
}

namespace {
const QStringList kBuiltInViews { "Default", "Live", "Mix" };
}

void MainWindow::buildViewMenu (QMenu* menu)
{
    menu->clear();
    // Panneaux : coche = visible
    struct Item { QDockWidget* dock; QKeySequence key; };
    for (const auto& item : { Item { padsDock, QKeySequence ("Ctrl+1") }, Item { groupsDock, QKeySequence ("Ctrl+2") },
                              Item { groupColDock, QKeySequence ("Ctrl+Shift+G") }, Item { patternSelDock, QKeySequence ("Ctrl+Shift+P") } })
    {
        auto* a = item.dock->toggleViewAction();
        a->setShortcut (item.key);
        menu->addAction (a);
    }
    menu->addSeparator();
    transportTool->toggleViewAction()->setShortcut (QKeySequence ("Ctrl+Shift+T"));
    menu->addAction (transportTool->toggleViewAction());     // barre Transport
    menu->addAction (patternsToolBar->toggleViewAction());   // barre Patterns / Scenes
    menu->addAction (tr ("Display Diagnostics (F12)"), this, [this] { showDisplayDiagnostics(); });
    menu->addSeparator();
    auto* mixerAction = menu->addAction (tr ("Mixer"), this, [this] { showLeftTab (0); });
    mixerAction->setShortcut (QKeySequence ("Ctrl+M"));
    auto* patternAction = menu->addAction (tr ("Patterns"), this, [this] { showLeftTab (1); });
    patternAction->setShortcut (QKeySequence ("Ctrl+P"));
    auto* scenesAction = menu->addAction (tr ("Scenes"), this, [this] { showLeftTab (6); });
    scenesAction->setShortcut (QKeySequence ("Ctrl+Shift+S"));
    menu->addAction (tr ("Multi"), this, [this]       // lot 2a (08/12) ; raccourci : Go to Tab (Cmd+Option+8)
    {
        multiDock->show();
        multiDock->raise();
        QTimer::singleShot (0, this, [this] { refreshMaschine(); });
    });
    auto* trackerAction = menu->addAction (tr ("Tracker"), this, [this] { showLeftTab (5); });
    trackerAction->setShortcut (QKeySequence ("Ctrl+T"));
    auto* rollAction = menu->addAction (tr ("Piano Roll"), this, [this] { showLeftTab (2); });
    rollAction->setShortcut (QKeySequence ("Ctrl+R"));
    auto* keysAction = menu->addAction (tr ("Keyboard"), this, [this] { showLeftTab (3); });
    keysAction->setShortcut (QKeySequence ("Ctrl+K"));
    auto* soundAction = menu->addAction (tr ("Sound"), this, [this] { showLeftTab (4); });
    soundAction->setShortcut (QKeySequence ("Ctrl+U"));
    // Les onglets du haut dans l'ordre : Cmd+Option+1 a 7
    {
        auto* tabs = menu->addMenu (tr ("Go to Tab"));
        const std::vector<std::pair<QDockWidget*, QString>> order {
            { patternDock, tr ("Patterns") }, { rollDock, tr ("Piano Roll") }, { trackerDock, tr ("Tracker") },
            { mixerDock, tr ("Mixer") }, { soundMixDock, tr ("Mix Sounds") }, { sceneDock, tr ("Scenes") },
            { songDock, tr ("Songs") }, { multiDock, tr ("Multi") } };
        for (size_t k = 0; k < order.size(); ++k)
        {
            QDockWidget* d = order[k].first;
            auto* a = tabs->addAction (order[k].second, this, [this, d]
            {
                d->show();
                d->raise();
                toast (d->windowTitle().toUpper());
            });
            a->setShortcut (QKeySequence (QString ("Ctrl+Alt+%1").arg (k + 1)));
        }
    }
    auto* bankAction = menu->addAction (tr ("Switch Group Bank (A-H / A2-H2)"), this, [this] { switchBank(); });
    bankAction->setShortcut (QKeySequence ("Ctrl+B"));

    // Vues : toutes faites, puis celles qu'on a enregistrees
    menu->addSeparator();
    auto* title = menu->addAction (tr ("Views"));
    title->setEnabled (false);
    int n = 0;
    QSettings s;
    s.beginGroup ("views");
    const QStringList own = s.childGroups();
    s.endGroup();
    for (const QString& name : kBuiltInViews + own)
    {
        auto* a = menu->addAction ("   " + name, this, [this, name] { applyView (name); });
        if (n < 9)
            a->setShortcut (QKeySequence (QString ("Ctrl+Alt+%1").arg (++n)));
    }
    menu->addAction (tr ("Save View As..."), this, [this] { saveViewAs(); });
    menu->addAction (tr ("Save as Default"), this, [this]  // la disposition actuelle devient « Default »
    {
        defaultLayout = saveState (kLayoutVersion);
        QSettings().setValue ("layout/default", defaultLayout);
        toast ("THIS LAYOUT IS NOW THE DEFAULT VIEW");
    });
    if (QSettings().contains ("layout/default"))
        menu->addAction (tr ("Reset Default (factory)"), this, [this]
        {
            QSettings().remove ("layout/default");
            defaultLayout = factoryLayout;
            applyView ("Default");
            toast ("DEFAULT VIEW: FACTORY LAYOUT");
        });
    if (! own.isEmpty())
    {
        auto* del = menu->addMenu (tr ("Delete View"));
        for (const QString& name : own)
            del->addAction (name, this, [name]
            {
                QSettings settings;
                settings.remove ("views/" + name);
            });
    }
}

void MainWindow::applyView (const QString& name)
{
    if (kBuiltInViews.contains (name))
    {
        restoreState (defaultLayout, kLayoutVersion);
        placeTracker();
        QTimer::singleShot (50, this, [this] { fixSeparators(); });
        if (name == "Live")                          // jouer : pattern, pads, groupes (sans clavier)
        {
            keysTabDock->hide();
            showLeftTab (1);
        }
        else if (name == "Mix")                      // mixer : mixeur en grand, groupes
        {
            padsDock->hide();
            keysTabDock->hide();
            showLeftTab (0);
        }
        else
            showLeftTab (1);
    }
    else
    {
        QSettings s;
        restoreState (s.value ("views/" + name + "/state").toByteArray(), kLayoutVersion);
        placeTracker();
        QTimer::singleShot (50, this, [this] { fixSeparators(); });
        showLeftTab (s.value ("views/" + name + "/tab", 1).toInt());
    }
    statusBar()->showMessage (tr ("View: %1").arg (name), 1500);
}

void MainWindow::saveViewAs()
{
    bool ok = false;
    const QString typed = QInputDialog::getText (this, tr ("Save View As"),
                                                 tr ("Name of this view (panels, places, sizes):"),
                                                 QLineEdit::Normal, tr ("My view"), &ok).trimmed();
    if (! ok || typed.isEmpty())
        return;
    QString name = typed;
    name.replace ('/', '-');
    if (kBuiltInViews.contains (name, Qt::CaseInsensitive))
        name += " 2";                                // les vues fournies ne s'ecrasent pas
    QSettings s;
    s.setValue ("views/" + name + "/state", saveState (kLayoutVersion));
    s.setValue ("views/" + name + "/tab", patternShown() ? 1 : 0);
    statusBar()->showMessage (tr ("View saved: %1").arg (name), 1500);
}

// ------------------------------------------------------------------------------- annuler, copier, coller

void MainWindow::remember (int group)
{
    std::lock_guard<std::mutex> lk (undoLock);
    UndoStep step;
    step.group = group;
    step.patternIndex = sequencer.currentPattern (group);
    step.pattern = sequencer.pattern (group);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)                       // 100 pas en arriere (patterns de 256 lignes)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

MainWindow::UndoStep MainWindow::capture (const UndoStep& like) const
{
    UndoStep now;
    now.label = like.label;
    now.group = like.group;
    now.trackFrom = like.trackTo;                    // V6l : l'inverse du deplacement
    now.trackTo = like.trackFrom;
    if (like.hasMulti)                               // V6m : le Multi tel qu'il est maintenant
    {
        now.hasMulti = true;
        now.multi = state.multi;
        for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        {
            const int c = session::State::multiFxChain (t);
            now.multiFxPath.push_back (state.fxPath[(size_t) c]);
            now.multiFxBypass.push_back (state.fxBypass[(size_t) c]);
            now.multiFxOff.push_back (state.fxChainOff[(size_t) c]);
        }
    }
    if (like.group >= 0)
        now.pattern = sequencer.patternAt (like.group, like.patternIndex);
    for (const auto& gs : like.groups)
        now.groups.push_back ({ gs.group, sequencer.groupPatterns (gs.group), state.groupVolume[(size_t) gs.group].load(), state.groupLabel[(size_t) gs.group] });
    for (const auto& entry : like.sounds)
        now.sounds.push_back ({ entry.first, takeSound (entry.first / 16, entry.first % 16 + 1) });
    if (like.clip.track >= 0)                         // V6e : le bloc tel qu'il est maintenant
    {
        now.clip = like.clip;
        if (like.clip.track < state.multi.size() && like.clip.index < state.multi[like.clip.track].clips.size())
        {
            const session::Clip& c = state.multi[like.clip.track].clips[like.clip.index];
            now.clip.start = c.start;
            now.clip.fileIn = c.fileIn;
            now.clip.keep = c.keep;
            now.clip.fadeIn = c.fadeIn;               // V6f
            now.clip.fadeOut = c.fadeOut;
        }
    }
    if (like.hasScenes)
    {
        now.hasScenes = true;
        for (int i = 0; i < seq::kPatternSlots; ++i)
            now.scenes.push_back (sequencer.scene (i));
        now.songs = sequencer.allSongs();
        now.songIndex = sequencer.currentSong();
    }
    return now;
}

void MainWindow::rememberPatterns (int g, const QString& label)
{
    // Avant une action du gestionnaire de patterns : Cmd+Z remet les patterns du groupe et les scenes
    UndoStep step;
    step.label = label;
    if (g >= 0)                                      // -1 : les scenes seulement
        step.groups.push_back ({ g, sequencer.groupPatterns (g), state.groupVolume[(size_t) g].load(), state.groupLabel[(size_t) g] });
    step.hasScenes = true;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        step.scenes.push_back (sequencer.scene (i));
    step.songs = sequencer.allSongs();
    step.songIndex = sequencer.currentSong();
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::rememberSounds (const std::vector<std::pair<int, int>>& pads, const std::vector<int>& groups, const QString& label)
{
    // Avant de changer des sons (et des groupes entiers) : Cmd+Z les remet
    UndoStep step;
    step.label = label;
    for (const auto& [g, p] : pads)
        step.sounds.push_back ({ state.index (g, p), takeSound (g, p) });
    for (int g : groups)
    {
        step.groups.push_back ({ g, sequencer.groupPatterns (g), state.groupVolume[(size_t) g].load(), state.groupLabel[(size_t) g] });
        for (int p = 1; p <= 16; ++p)
            step.sounds.push_back ({ state.index (g, p), takeSound (g, p) });
    }
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::rememberClip (int track, int index, const QString& label)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
        return;
    const session::Clip& c = state.multi[track].clips[index];
    UndoStep step;
    step.label = label;
    step.clip = { track, index, c.file, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut };
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::clearHistory()
{
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.clear();
    redoStack.clear();
}

void MainWindow::undo (bool redoIt)
{
    UndoStep step;
    {
        std::lock_guard<std::mutex> lk (undoLock);
        auto& from = redoIt ? redoStack : undoStack;
        auto& to = redoIt ? undoStack : redoStack;
        if (from.empty())
        {
            statusBar()->showMessage (redoIt ? tr ("Nothing to redo") : tr ("Nothing to undo"), 1200);
            return;
        }
        step = from.back();
        from.pop_back();
        to.push_back (capture (step));
    }
    if (step.group >= 0)
    {
        // Le pattern ou la modification a eu lieu (il peut ne plus etre celui qui joue)
        sequencer.setPatternAt (step.group, step.patternIndex, step.pattern);
        if (sequencer.currentPattern (step.group) != step.patternIndex && ! transport->playing())
            sequencer.selectPattern (step.group, step.patternIndex, false);
    }
    for (const auto& gs : step.groups)
    {
        sequencer.setGroupPatterns (gs.group, gs.patterns);
        state.groupVolume[(size_t) gs.group] = gs.volume;
        state.groupLabel[(size_t) gs.group] = gs.label;
    }
    if (step.hasScenes)
    {
        for (int i = 0; i < (int) step.scenes.size(); ++i)
            sequencer.setScene (i, step.scenes[(size_t) i]);
        if (! step.songs.empty())
        {
            const bool mode = sequencer.songMode();
            sequencer.setAllSongs (step.songs, step.songIndex);
            sequencer.setSongMode (mode);
        }
        if (songView)
            songView->update();
        if (songsRefresh)
            songsRefresh();
    }
    if (step.hasMulti)                                // V6m : ajout de piste, depot de fichiers
    {
        restoreMulti (step);
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.trackFrom >= 0)                          // V6l : piste du Multi deplacee : on la remet
    {
        moveMultiTrack (step.trackTo, step.trackFrom, false);
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.clip.track >= 0)                         // V6e : rognage d'un bloc du Multi
    {
        const auto& cp = step.clip;
        if (cp.track < state.multi.size() && cp.index < state.multi[cp.track].clips.size()
            && state.multi[cp.track].clips[cp.index].file == cp.file)
        {
            session::Clip& c = state.multi[cp.track].clips[cp.index];
            c.start = cp.start;
            c.fileIn = cp.fileIn;
            c.keep = cp.keep;
            c.fadeIn = cp.fadeIn;                     // V6f
            c.fadeOut = cp.fadeOut;
            syncMultiTimeline();
            if (multiView)
                multiView->update();
        }
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;                                       // rien d'autre dans ce pas
    }
    for (const auto& [i, s] : step.sounds)
        putSound (i / 16, i % 16 + 1, s);
    if (! step.sounds.empty() || ! step.groups.empty())
    {
        syncSamples();
        refreshAll();
        refreshPadArps();                            // V6s : repere « ARP » des pads
        arpUndoSound = -1;                           // le geste suivant : un nouveau pas d'annulation
    }
    const int shown = step.group >= 0 ? step.group : ! step.groups.empty() ? step.groups.back().group
                    : ! step.sounds.empty() ? step.sounds.back().first / 16 : state.group.load();
    if (shown != state.group)                         // on montre le groupe concerne
        selectGroup (shown);
    showPatternState();
    patternBar->refresh (true);
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    if (patternManagerRefresh)
        patternManagerRefresh();
    if (sceneListRefresh)
        sceneListRefresh();
    if (palette)
        palette->update();
    statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"),
                                                       step.label.isEmpty() ? groupName (shown) : step.label), 1500);
}

void MainWindow::showPatternState()
{
    {
        const QSignalBlocker block (lengthBox);
        lengthBox->setValue (sequencer.patternLength (state.group));
    }
    patternView->clearSelection();
}

void MainWindow::copySelection (bool cut, bool withFx)
{
    if (lastArea == Area::PatternSelect && patternSelTarget >= 0)   // lot 2b : le pattern clique
    {
        if (patternBar->copyPattern (state.group, patternSelTarget) && cut)
            patternBar->erasePattern (state.group, patternSelTarget, true);
        return;
    }
    // V6q : Piano Roll clique en dernier : ses notes choisies (vers un autre son ou un autre groupe)
    if (lastArea == Area::Pattern && lastNoteViewRoll && pianoRoll && pianoRoll->isVisible() && copyRollNotes (cut))
        return;
    rollClipLast = false;
    if (lastArea == Area::Song && songView && ! songView->visibleRegion().isEmpty())
    {
        songCopyBlocks (cut);
        return;
    }
    if (lastArea == Area::Pads)                      // pads choisis (sinon le dernier pad clique)
    {
        QList<int> sel = pads->selection();
        copySounds (sel.isEmpty() ? QList<int> { lastPad } : sel, cut, withFx);
        return;
    }
    if (lastArea == Area::Groups)
    {
        copyGroups (groupTargets (state.group), cut, withFx);
        return;
    }
    if (! patternShown())
        return;
    QList<QPoint> sel = patternView->selection();
    if (sel.isEmpty())                                // rien de choisi : la case du curseur
        sel = { QPoint (patternView->selectedTrack(), patternView->selectedRow()) };
    const seq::Pattern p = sequencer.pattern (state.group);
    int first = seq::kMaxRows;
    for (const QPoint& c : sel)
        first = std::min (first, c.y());
    std::vector<Clip> clip;
    for (const QPoint& c : sel)
        if (! p.rows[(size_t) c.y()][(size_t) c.x()].empty())
            clip.push_back ({ c.y() - first, c.x(), p.rows[(size_t) c.y()][(size_t) c.x()] });
    if (clip.empty())
        return;
    clipboard = clip;
    if (cut)
    {
        remember (state.group);
        for (const Clip& c : clip)
            sequencer.setCell (state.group, c.row + first, c.track, {});
        patternView->clearSelection();
    }
    statusBar()->showMessage (tr ("%1 note(s) %2").arg (clip.size()).arg (cut ? tr ("cut") : tr ("copied")), 1200);
}

void MainWindow::paste()
{
    if (lastArea == Area::PatternSelect && patternSelTarget >= 0)   // lot 2b : sur le pattern clique
    {
        if (! patternBar->pastePattern (state.group, patternSelTarget))
            toast ("COPY A PATTERN FIRST");
        return;
    }
    // V6q : la derniere copie vient du Piano Roll : les notes vont au son choisi, au curseur du Piano Roll
    // (meme si on vient de cliquer un pad pour choisir le son d'arrivee)
    if (rollClipLast && ! rollClipboard.empty() && pianoRoll && pianoRoll->isVisible() && lastArea != Area::Song)
    {
        pasteRollNotes();
        return;
    }
    if (lastArea == Area::Song && songView && ! songView->visibleRegion().isEmpty())
    {
        songPasteBlocks();
        return;
    }
    if (lastArea == Area::Pads)
    {
        const QList<int> sel = pads->selection();
        pasteSounds (sel.isEmpty() ? lastPad : sel.first());
        return;
    }
    if (lastArea == Area::Groups)
    {
        pasteGroups (state.group);
        return;
    }
    // Colle a partir de la ligne du curseur, chaque note dans sa piste
    if (! patternShown() || clipboard.empty())
        return;
    remember (state.group);
    const int base = patternView->selectedRow(), length = sequencer.patternLength (state.group);
    QList<QPoint> pasted;
    for (const Clip& c : clipboard)
        if (base + c.row < length)
        {
            sequencer.setCell (state.group, base + c.row, c.track, c.cell);
            pasted.append (QPoint (c.track, base + c.row));
        }
    patternView->setSelection (pasted);
    statusBar()->showMessage (tr ("%1 note(s) pasted").arg (pasted.size()), 1200);
}

void MainWindow::selectAll()
{
    if (rollShown())
    {
        pianoRoll->selectAll();
        return;
    }
    if (! patternShown())
        return;
    const seq::Pattern p = sequencer.pattern (state.group);
    QList<QPoint> all;
    for (int r = 0; r < p.length; ++r)
        for (int t = 0; t < seq::kTracks; ++t)
            if (! p.rows[(size_t) r][(size_t) t].empty())
                all.append (QPoint (t, r));
    patternView->setSelection (all);
}

void MainWindow::doublePattern()
{
    // Longueur x 2 et les notes recopiees dans la nouvelle moitie (DOUBLE de la Maschine)
    const seq::Pattern p = sequencer.pattern (state.group);
    if (p.length * 2 > seq::kMaxRows)
    {
        statusBar()->showMessage (tr ("Pattern already %1 lines (max %2)").arg (p.length).arg (seq::kMaxRows), 1500);
        return;
    }
    remember (state.group);
    seq::Pattern d = p;
    for (int r = 0; r < p.length; ++r)
        d.rows[(size_t) (r + p.length)] = p.rows[(size_t) r];
    d.length = p.length * 2;
    sequencer.setPattern (state.group, d);
    showPatternState();
    statusBar()->showMessage (tr ("Pattern doubled: %1 lines").arg (d.length), 1200);
}

// ------------------------------------------------------------------------------- mute / solo

void MainWindow::toggleGroup (int group, bool solo)
{
    auto& flag = solo ? state.groupSolo[(size_t) group] : state.groupMute[(size_t) group];
    flag = ! flag;
    QMetaObject::invokeMethod (this, [this] { refreshMuteSolo(); }, Qt::QueuedConnection);
}

void MainWindow::toggleSound (int group, int sound, bool solo)
{
    const size_t i = (size_t) (group * 16 + sound - 1);
    auto& flag = solo ? state.soundSolo[i] : state.soundMute[i];
    flag = ! flag;
    QMetaObject::invokeMethod (this, [this] { refreshMuteSolo(); }, Qt::QueuedConnection);
}

// 08/12 (option B) : volume de chaque son (son x groupe x master) envoye au moteur, qui l'applique
// au son produit. Appele toutes les 40 ms : n'envoie que ce qui a change ; tout, au (re)demarrage
// du moteur (seulement les sons qui ne sont pas a 1000 : le moteur demarre a 1000).
void MainWindow::syncSoundVolumes()
{
    const bool running = engine->running();
    if (! running || ! soundVolumeEngineUp)
        sentSoundVolume.fill (1000);
    soundVolumeEngineUp = running;
    if (! running)
        return;
    for (int g = 0; g < kGroups; ++g)
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) session::State::index (g, s);
            const int v = state.soundOutVolume (g, s);
            if (v != sentSoundVolume[i])
            {
                engine->setSoundVolume (g, s, v);
                sentSoundVolume[i] = v;
            }
        }
}

void MainWindow::refreshMuteSolo()
{
    // V6i : solo commun : une piste du Multi en solo compte pour les pads, et l'inverse
    state.multiSolo = std::any_of (state.multi.cbegin(), state.multi.cend(), [] (const session::MultiTrack& t) { return t.solo; });
    soloSignature = soloSignatureNow();
    if (soloAllBox && soloAllBox->isChecked() != state.soloAll.load())
    {
        const QSignalBlocker block (soloAllBox);
        soloAllBox->setChecked (state.soloAll);
    }
    syncMultiTimeline();                             // les pistes du Multi (muettes ou non)
    if (multiView)
        multiView->update();
    refreshSoloLamp();
    if (multiUnmute)                                 // V6i1 : A/M et A/S du Multi
    {
        multiUnmute->setEnabled (std::any_of (state.multi.cbegin(), state.multi.cend(), [] (const session::MultiTrack& t) { return t.mute; }));
        multiUnsolo->setEnabled (state.multiSolo);
    }
    syncMutes();                                     // V5i : le moteur coupe aussi ce qui joue deja
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();                         // vue Scenes : groupes muets en gris
    // « Unmute all » / « Unsolo all » : actifs seulement s'il y a quelque chose a reactiver
    bool anyMute = false, anySolo = false, anyGMute = false, anyGSolo = false;
    for (int s = 0; s < 16; ++s)
    {
        anyMute |= state.soundMute[(size_t) (state.group * 16 + s)].load();
        anySolo |= state.soundSolo[(size_t) (state.group * 16 + s)].load();
    }
    for (int g = 0; g < kGroups; ++g)
    {
        anyGMute |= state.groupMute[(size_t) g].load();
        anyGSolo |= state.groupSolo[(size_t) g].load();
    }
    padsUnmute->setEnabled (anyMute);
    padsUnsolo->setEnabled (anySolo);
    mixUnmute->setEnabled (anyGMute);
    mixUnsolo->setEnabled (anyGSolo);
    groupUnmute->setEnabled (anyGMute);
    groupUnsolo->setEnabled (anyGSolo);
    if (colUnmute)
    {
        colUnmute->setEnabled (anyGMute);
        colUnsolo->setEnabled (anyGSolo);
    }
    if (groupColRefresh)
        groupColRefresh();                           // colonne des groupes : M / S, noms, patterns
    refreshCounter (counterRow);                     // scene / song en cours
    std::array<char, 16> tags {};
    for (int p = 1; p <= 16; ++p)
        tags[(size_t) p - 1] = state.soundTag (state.group, p);
    pads->setTags (tags);
    refreshPadArps();
    patternView->update();
    mixer->update();
    if (soundMixer) soundMixer->update();
    // Boutons de groupes (sans toucher au reste de l'affichage du groupe)
    const int bank = state.group >= 8 ? 8 : 0;
    for (int i = 0; i < 8; ++i)
    {
        const int g = bank + i;
        const QString tag = state.groupMute[(size_t) g] ? " M" : state.groupSolo[(size_t) g] ? " S" : "";
        groupButtons[(size_t) i]->setText (state.groupLabel[(size_t) g].isEmpty() ? groupName (g) + tag : groupName (g) + tag + "\n" + state.groupLabel[(size_t) g]);
        const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);
        const QString frame = groupChosen.contains (g) ? QString ("3px dashed #fc8c28") : QString ("2px solid %1").arg (css (c));
        groupButtons[(size_t) i]->setStyleSheet (QString ("QPushButton { color: %1; border: %2; background: #17171c; font-size: 16px; font-weight: bold; }"
                                                          "QPushButton:checked { color: #111; background: %1; }").arg (css (c), frame));
    }
    refreshMaschine();
}

// V6i : temoin SOLO --------------------------------------------------------------------
QString MainWindow::soloSignatureNow() const
{
    QString sig = state.soloAll ? "A" : "-";
    for (int i = 0; i < kGroups; ++i)
        sig += state.groupSolo[(size_t) i] ? '1' : '0';
    for (int i = 0; i < kGroups * 16; ++i)
        sig += state.soundSolo[(size_t) i] ? '1' : '0';
    for (const session::MultiTrack& t : state.multi)
        sig += t.solo ? '1' : '0';
    return sig;
}

void MainWindow::refreshSoloLamp()
{
    if (! soloLamp)
        return;
    const bool pads = state.anyPadSolo(), multi = state.multiSolo;
    const QString where = pads && multi ? tr ("SOLO Pads + Multi") : pads ? tr ("SOLO Pads") : multi ? tr ("SOLO Multi") : tr ("SOLO");
    soloLamp->setText (where);
    soloLamp->setEnabled (pads || multi);
    soloLamp->setStyleSheet (pads || multi ? "QPushButton#soloLamp { background: #e8c040; color: #111; font-weight: bold; padding: 0 8px; }"
                                           : "QPushButton#soloLamp { color: #55555e; padding: 0 8px; }");
    soloLamp->setToolTip (pads || multi ? tr ("Something is solo (%1). Click to clear every solo, pads and Multi.").arg (where.mid (5))
                                        : tr ("Lights up when a group, a sound or a Multi track is solo"));
}

void MainWindow::clearAllSolos()
{
    for (auto& s : state.groupSolo) s = false;
    for (auto& s : state.soundSolo) s = false;
    for (session::MultiTrack& t : state.multi) t.solo = false;
    refreshMuteSolo();
    statusBar()->showMessage (tr ("Every solo cleared (pads and Multi)"), 2500);
}

QWidget* MainWindow::muteSoloRow (QPushButton*& unmute, QPushButton*& unsolo, bool groups, bool vertical,
                                  QWidget* above)
{
    // Deux petits boutons : tout reactiver d'un coup (sons du groupe, ou groupes du mixeur) ;
    // vertical : l'un au-dessus de l'autre (panneau Pads, gagne une ligne)
    auto* row = new QWidget;
    QBoxLayout* h = vertical ? (QBoxLayout*) new QVBoxLayout (row) : (QBoxLayout*) new QHBoxLayout (row);
    h->setContentsMargins (0, 0, 0, 0);
    h->setSpacing (vertical ? 3 : 6);
    unmute = new QPushButton (tr ("A/M"));           // norme de l'app : A/M = tout dé-muter
    unsolo = new QPushButton (tr ("A/S"));           //                   A/S = tout dé-soloer
    unmute->setObjectName ("unmute");
    unsolo->setObjectName ("unsolo");
    for (auto* b : { unmute, unsolo })
    {
        b->setFocusPolicy (Qt::NoFocus);
        b->setEnabled (false);
    }
    unmute->setToolTip (groups ? tr ("A/M: turn every muted group back on (blue = something is muted)")
                               : tr ("A/M: turn every muted sound of this group back on (blue = something is muted)"));
    unsolo->setToolTip (groups ? tr ("A/S: clear the solo of every group (yellow = something is solo)")
                               : tr ("A/S: clear the solo of every sound of this group (yellow = something is solo)"));
    connect (unmute, &QPushButton::clicked, this, [this, groups]
    {
        for (int i = 0; i < (groups ? kGroups : 16); ++i)
            (groups ? state.groupMute[(size_t) i] : state.soundMute[(size_t) (state.group * 16 + i)]) = false;
        refreshMuteSolo();
    });
    connect (unsolo, &QPushButton::clicked, this, [this, groups]
    {
        for (int i = 0; i < (groups ? kGroups : 16); ++i)
            (groups ? state.groupSolo[(size_t) i] : state.soundSolo[(size_t) (state.group * 16 + i)]) = false;
        refreshMuteSolo();
    });
    if (! groups)
        h->addStretch();
    if (above)                                       // V6a3 : le bouton « Plugin », juste au-dessus
        h->addWidget (above);
    h->addWidget (unmute);
    h->addWidget (unsolo);
    return row;
}

// V6a3 : bouton « Plugin » des vues Pads, Sound et Keyboard.
// Il ouvre la fenetre du plugin charge sur le son choisi (openPluginWindow fait tous les controles) ;
// il reste grise quand le son n'a pas de plugin, et son info-bulle le dit.
QPushButton* MainWindow::makePluginButton (int slot, bool compact)
{
    auto* b = new QPushButton (tr ("Plugin"));
    b->setObjectName (compact ? "pluginSmall" : "pluginBtn");
    b->setFocusPolicy (Qt::NoFocus);
    b->setEnabled (false);
    connect (b, &QPushButton::clicked, this, [this] { openPluginWindow (state.group, state.sound); });
    pluginButtons[(size_t) slot] = b;
    return b;
}

void MainWindow::refreshPluginButtons()
{
    const QString path = state.samples[(size_t) session::State::index (state.group, state.sound)];
    const bool on = plugins::isPluginSound (path);
    const QString name = on ? plugins::nameOf (path) : QString();
    const QString tip = on ? tr ("Plugin: open the window of %1 (sound %2)")
                                 .arg (name.isEmpty() ? tr ("the plugin") : name).arg (state.sound.load(), 2, 10, QChar ('0'))
                           : tr ("Plugin: no plugin on this sound (load one with Load plugin..., right-click on the pad)");
    for (QPushButton* b : pluginButtons)
        if (b)
        {
            b->setEnabled (on);
            b->setToolTip (tip);
        }
}

// ------------------------------------------------------------------------------- samples des pads

QString MainWindow::padName (int group, int sound) const
{
    const QString& label = state.soundLabel[(size_t) (group * 16 + sound - 1)];
    if (! label.isEmpty())                            // V6r : nom donne au son
        return label;
    const QString& path = state.samples[(size_t) (group * 16 + sound - 1)];
    if (plugins::isPluginSound (path))                // plugin VST3 / AU
    {
        const QString name = plugins::nameOf (path);
        return name.isEmpty() ? tr ("Plugin") : name;
    }
    if (session::isInstrumentPath (path))             // instrument (kit : + la note)
    {
        const int key = fzinst::instrumentKey (path.toStdString());
        QString name = QFileInfo (session::instrumentFile (path)).completeBaseName();
        if (path.contains ("#preset="))               // SoundFont : le nom du preset
        {
            const QString file = path.section ("#key=", 0, 0);
            if (! instrumentNames.contains (file))
                instrumentNames.insert (file, QString::fromStdString (fzinst::load (file.toStdString()).name));
            if (! instrumentNames.value (file).isEmpty())
                name = instrumentNames.value (file);
        }
        return key >= 0 ? QString ("%1 %2").arg (session::noteName (key), name) : name;
    }
    if (! path.isEmpty())
        return QFileInfo (path).completeBaseName();
    static const char* synths[] { "", "Kick", "Snare", "Closed HH", "Open HH", "" };
    const int syn = state.effSynth (group, sound);
    if (syn == 0)
        return tr ("(empty)");                        // son vide
    if (state.synth[(size_t) state.index (group, sound)] >= 1 && syn <= 4)
        return synths[syn];                          // synthe choisi
    if (syn == 5)                                    // V6q : synthe Tone : sa note reelle, sur n'importe quel pad
        return "Note " + session::noteName (state.pitched (group, sound, defaultNote (sound)));
    return soundName (sound);
}

void MainWindow::setPadSample (int group, int sound, const QString& path, bool undoable)
{
    if (undoable)
        rememberSounds ({ { group, sound } }, {}, path.isEmpty() ? QString ("Remove sample") : QString ("Load sample"));
    state.samples[(size_t) (group * 16 + sound - 1)] = path;
    syncSamples();
    refreshAll();
    if (! path.isEmpty())
        statusBar()->showMessage (tr ("Pad %1: %2").arg (sound, 2, 10, QChar ('0')).arg (QFileInfo (path).fileName()), 2000);
}

void MainWindow::syncMutes (bool all)
{
    // V5i : Mute et Solo etaient seulement regardes au depart du son. Un fichier long ne pouvait
    // donc plus etre coupe une fois parti. Le moteur sait maintenant quels sons sont coupes, et
    // il les coupe pendant la lecture : le fichier continue d'avancer, on ne l'entend plus.
    if (! engine->running())
        return;
    for (int g = 0; g < session::kGroups; ++g)
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) session::State::index (g, s);
            const int off = state.audible (g, s) ? 0 : 1;
            if (all || sentMuted[i] != off)
            {
                engine->setSoundMuted (g, s, off != 0);
                sentMuted[i] = off;
            }
        }
}

QString MainWindow::sampleKey (int group, int sound, const QString& path) const
{
    // V5f : ce qu'on a envoye au moteur, c'est le fichier ET la duree permise. En mode Audio elle
    // change, donc le son doit etre recharge.
    if (path.isEmpty())
        return path;
    return path + QString ("|%1").arg (state.isAudio (group, sound) ? session::State::kAudioMaxSeconds : 30);
}

void MainWindow::syncSamples (bool all)
{
    refreshPadArps();                                // V6s4 : repere ARP (coller, deplacer, importer...)
    // Qui a un instrument (sample ou synthe) : la lecture et les pads s'en servent
    for (int i = 0; i < kGroups * 16; ++i)
        state.hasInstrument[(size_t) i] = ! state.samples[(size_t) i].isEmpty() || state.effSynth (i / 16, i % 16 + 1) != 0;
    // Envoie au moteur les samples qui ont change ("" = retour au son de synthese)
    if (! engine->running())
        return;
    for (int g = 0; g < kGroups; ++g)
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) (g * 16 + s - 1);
            // (plugins suspendus apres des plantages : le son reste dans le projet, mais muet)
            const QString send = pluginsSuspended && plugins::isPluginSound (state.samples[i]) ? QString() : state.samples[i];
            // V5f : en mode Audio / Audio SP le fichier est lu en entier (sinon 30 s au plus).
            // La duree permise fait partie de ce qu'on a envoye : changer de mode recharge le son.
            const bool audio = state.isAudio (g, s);
            const int maxSec = audio ? session::State::kAudioMaxSeconds : 30;
            const QString sendKey = sampleKey (g, s, send);
            if (all || sentSamples[i] != sendKey)
            {
                engine->setSample (g, s, send, defaultNote (s), maxSec);
                sentSamples[i] = sendKey;
            }
            if (all || sentAudio[i] != (audio ? 1 : 0))
            {
                engine->setAudioMode (g, s, audio);
                sentAudio[i] = audio ? 1 : 0;
            }
            // A l'envers (Reverse)
            const int rev = state.soundReverse[i] ? 1 : 0;
            if (all || sentReverse[i] != rev)
            {
                engine->setReverse (g, s, rev != 0);
                sentReverse[i] = rev;
            }
            // Boucle (envoyee apres le sample : le moteur garde l'ordre)
            const bool loop = state.playMode[i] == session::State::Loop || state.playMode[i] == session::State::LoopSP;
            const QString key = QString ("%1;%2;%3").arg (loop).arg (state.loopStart[i].load()).arg (state.loopEnd[i].load());
            if (all || sentLoops[i] != key)
            {
                engine->setLoop (g, s, loop, state.loopStart[i], state.loopEnd[i]);
                sentLoops[i] = key;
            }
        }
    syncFx (all);                                    // effets en insert (V5b)
}

// lot 2b (08/12) : la boite des samples s'ouvre dans « Samples Folder » (Preferences > General) la
// premiere fois, puis dans le dernier dossier utilise pendant la session ; sans reglage : comme avant
QString MainWindow::sampleStartDir (const char* lastKey) const
{
    if (! sessionSampleDir.isEmpty())
        return sessionSampleDir;
    const QString chosen = QSettings().value ("general/samplesDir").toString();
    if (! chosen.isEmpty() && QDir (chosen).exists())
        return chosen;
    return QSettings().value (lastKey, QSettings().value ("sampleDir")).toString();
}

void MainWindow::loadSampleDialog (int pad)
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Load Sample on pad %1").arg (pad, 2, 10, QChar ('0')),
                                                       sampleStartDir ("sampleDir"),
                                                       tr ("Audio files and instruments (*.wav *.aif *.aiff *.flac *.ogg *.mp3 *.m4a *.aac *.caf *.sfz *.dspreset *.sf2 *.sf3)"));
    if (path.isEmpty())
        return;
    settings.setValue ("sampleDir", QFileInfo (path).absolutePath());
    sessionSampleDir = QFileInfo (path).absolutePath();   // lot 2b
    if (session::isInstrumentPath (path))
        return importInstrument (path, pad);
    setPadSample (state.group, pad, path);
    selectSound (pad);
}

void MainWindow::editLoop (int pad)
{
    LoopDialog dialog (*engine, state, state.group, pad, padName (state.group, pad), groupColor (state.group), this);
    openLoopDialog = &dialog;                        // SAMPLING (Maschine) la ferme
    dialog.exec();
    openLoopDialog = nullptr;
    // Ce que la fenetre a envoye au moteur est maintenant la reference
    const size_t i = (size_t) session::State::index (state.group, pad);
    sentLoops[i] = QString ("%1;%2;%3").arg (state.playMode[i] == session::State::Loop || state.playMode[i] == session::State::LoopSP)
                       .arg (state.loopStart[i].load()).arg (state.loopEnd[i].load());
    refreshAll();
}

// ------------------------------------------------------------------------------- piano roll

QWidget* MainWindow::buildPianoRoll()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    rollTitle = new QLabel;
    rollTitle->setObjectName ("section");
    rollTitle->setFixedWidth (150);                  // V6q2 : « SND » au lieu de « SOUND »                  // largeur fixe : la barre ne bouge plus (nom raccourci)
    auto* hint = new QLabel (tr ("click = note \u00B7 drag in empty space = select \u00B7 drag a note = move (%1 copy) \u00B7 double-click = erase \u00B7 bottom bars = velocity")
                                 .arg (PatternView::copyKey()));
    hint->setObjectName ("hint");
    registerHint (hint, "PIANO ROLL");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);   // peut retrecir
    hint->setMinimumWidth (0);
    head->addWidget (rollTitle);
    head->addStretch();
    head->addWidget (hint);
    auto* gen = new QPushButton (QStringLiteral ("\U0001F3B2 ") + tr ("Generate"));
    gen->setFocusPolicy (Qt::NoFocus);
    gen->setToolTip (tr ("Random notes for this sound (Cmd+G)"));
    connect (gen, &QPushButton::clicked, this, [this] { if (! refuseRollLocked()) openGenerate(); });   // lot 4
    // Edit : ajouter / effacer a la souris ; Select : choisir des notes (cadre, Shift + clic)
    rollEditButton = new QPushButton (tr ("Edit"));   // lot 4 : le cadenas (Roll, Steps, Track)
    rollSelectButton = new QPushButton (tr ("Select"));
    for (auto* b : { rollEditButton, rollSelectButton })
    {
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setObjectName ("keys");                   // orange quand actif
    }
    rollEditButton->setToolTip (tr ("Lock open (Edit): Roll, Steps and Track can be changed (mouse, keys, Maschine STEP pads).\n"
                                    "Lock closed: notes can be chosen, copied and heard, nothing can be added, erased or moved."));
    rollEditButton->setIconSize (QSize (14, 14));
    rollSelectButton->setToolTip (tr ("Select mode: drag a frame or Shift + click to choose notes"));
    head->addWidget (rollSelectButton);
    head->addWidget (gen);
    // V6q : Snap : eteint, les notes glissees bougent hors de la grille (1/24 de ligne) ; Cmd tenu = pareil
    // V6q1 : un bouton (bleu clair quand actif) au lieu d'une case, plus visible
    auto* rollSnap = new QPushButton (tr ("Snap"));
    rollSnap->setObjectName ("snap");
    rollSnap->setCheckable (true);
    rollSnap->setFocusPolicy (Qt::NoFocus);
    rollSnap->setStyleSheet ("QPushButton#snap:checked { background: #8cc8ff; color: #0b1724; font-weight: bold;"
                             " border: 1px solid #b8ddff; border-radius: 4px; }");
    rollSnap->setChecked (QSettings().value ("rollSnap", true).toBool());
    rollSnap->setToolTip (tr ("Snap on: dragged notes land on the grid. Snap off (or hold Cmd while dragging): fine moves, 1/24 of a step."));
    connect (rollSnap, &QPushButton::toggled, this, [this] (bool on) { pianoRoll->setSnap (on); QSettings().setValue ("rollSnap", on); });
    rollSnapButton = rollSnap;                       // place dans la barre plus bas (barre commune)
    QList<QPushButton*> transposes;
    for (const int step : { -1, 1, -12, 12 })        // transposition : selection, sinon la derniere note
    {
        auto* t = new QPushButton (step == -12 ? tr ("OCT -") : step == -1 ? tr ("SEMI -") : step == 1 ? tr ("SEMI +") : tr ("OCT +"));
        t->setFocusPolicy (Qt::NoFocus);
        t->setToolTip (tr ("Transpose the selected notes (or the last note touched)"));
        connect (t, &QPushButton::clicked, this, [this, step] { transposeRoll (step); });
        head->addWidget (t);
        transposes << t;
    }
    col->addLayout (head);
    pianoRoll = new PianoRollView (sequencer, state);
    pianoRoll->setSnap (QSettings().value ("rollSnap", true).toBool());   // V6q
    connect (pianoRoll, &PianoRollView::cursorAt, this, &MainWindow::playFromPatternRow);
    {
        QSettings s;
        rollEditButton->setChecked (s.value ("roll/edit", true).toBool());
        rollSelectButton->setChecked (true);         // Select : toujours actif au demarrage (avec Edit)
        pianoRoll->setSelectMode (rollSelectButton->isChecked());
    }
    connect (rollEditButton, &QPushButton::toggled, this, [this] (bool on) { setRollLock (on); });   // lot 4
    connect (rollSelectButton, &QPushButton::toggled, this, [this] (bool on)
    {
        pianoRoll->setSelectMode (on);
        QSettings().setValue ("roll/select", on);
    });
    connect (pianoRoll, &PianoRollView::midiDropped, this, &MainWindow::importMidi);
    connect (pianoRoll, &PianoRollView::aboutToEdit, this, [this] { remember (state.group); });
    connect (pianoRoll, &PianoRollView::edited, this, [this] { patternView->update(); });
    connect (pianoRoll, &PianoRollView::keyPressed, this, [this] (int pitch) { rollKeyHeld = true; playNote (pitch, state.velocity, true); });
    connect (pianoRoll, &PianoRollView::menuRequested, this, [this] (const QPoint& at, int row, int pitch)   // clic droit
    {
        lastNoteViewRoll = true;
        // lot 2a (08/12) : Copy / Cut / Paste here / Delete en premier (comme la vue Steps), puis Quantize.
        // Sans selection, Copy / Cut / Delete agissent sur la note sous la souris.
        const bool picked = pianoRoll->selection().isEmpty() && pitch >= 0;
        if (picked)
            pianoRoll->setSelection ({ QPoint (row, pitch) });
        QMenu menu (this);
        const bool sel = ! pianoRoll->selection().isEmpty();
        auto* copy = menu.addAction (tr ("Copy"));
        auto* cut = menu.addAction (tr ("Cut"));
        auto* paste = menu.addAction (tr ("Paste here"));
        auto* erase = menu.addAction (tr ("Delete"));
        copy->setEnabled (sel);
        cut->setEnabled (sel && ! rollLocked());     // lot 4 : cadenas ferme : Copy seulement
        erase->setEnabled (sel && ! rollLocked());
        paste->setEnabled (! rollClipboard.empty() && ! rollLocked());
        menu.addSeparator();
        auto* quant = menu.addAction (sel ? tr ("Quantize selection") : tr ("Quantize track"));
        auto* quant50 = menu.addAction (sel ? tr ("Quantize selection 50 %") : tr ("Quantize track 50 %"));
        quant->setEnabled (! rollLocked());
        quant50->setEnabled (! rollLocked());
        QAction* chosen = menu.exec (at);
        if (chosen == nullptr && picked)
            pianoRoll->clearSelection();                 // menu ferme sans choix : rien ne change
        if (chosen == copy || chosen == cut)
            copyRollNotes (chosen == cut);
        else if (chosen == paste)
        {
            pianoRoll->setCursorRow (row);
            pasteRollNotes();
        }
        else if (chosen == erase)
        {
            if (const int n = pianoRoll->deleteSelection())
                statusBar()->showMessage (tr ("%1 note(s) erased").arg (n), 1200);
        }
        else if (chosen == quant || chosen == quant50)
            quantizeNotes (chosen == quant ? 1.0 : 0.5, true);
    });
    connect (pianoRoll, &PianoRollView::keyReleased, this, [this] (int pitch) { playNote (pitch, 0, false); rollKeyHeld = false; liveCheck(); });
    // Barres de defilement et zoom (H = temps, V = hauteur des notes)
    auto* hBar = new QScrollBar (Qt::Horizontal);
    auto* vBar = new QScrollBar (Qt::Vertical);
    auto* zoomH = new QSlider (Qt::Horizontal);
    auto* zoomV = new QSlider (Qt::Horizontal);
    zoomH->setRange (100, 1600);
    zoomV->setRange (3, 30);
    for (auto* z : { zoomH, zoomV })
    {
        z->setMinimumWidth (40);                     // V6q2 : 40 a 90, se reduit si la fenetre est etroite
        z->setMaximumWidth (90);
        z->setFocusPolicy (Qt::NoFocus);
    }
    zoomH->setToolTip (tr ("Horizontal zoom: time (Cmd + wheel)"));
    zoomV->setToolTip (tr ("Vertical zoom: note height (%1 + wheel)").arg (PatternView::copyKey()));
    auto* zoomLabel = new QLabel (tr ("Zoom  H"));
    zoomLabel->setObjectName ("hint");
    auto* vLabel = new QLabel (tr ("V"));
    vLabel->setObjectName ("hint");
    auto* zoomBox = new QWidget;                     // les 2 zooms ensemble, serres (rien ne s'etire entre eux)
    auto* zoomRow = new QHBoxLayout (zoomBox);
    zoomRow->setContentsMargins (0, 0, 0, 0);
    zoomRow->setSpacing (6);
    zoomRow->addWidget (zoomLabel);
    zoomRow->addWidget (zoomH);
    zoomRow->addSpacing (8);
    zoomRow->addWidget (vLabel);
    zoomRow->addWidget (zoomV);
    zoomBox->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Preferred);   // V6q2 : peut se reduire
    head->insertWidget (2, zoomBox);
    auto syncBars = [this, hBar, vBar, zoomH, zoomV]
    {
        const QSignalBlocker b1 (hBar), b2 (vBar), b3 (zoomH), b4 (zoomV);
        const int length = sequencer.patternLength (state.group);
        hBar->setRange (0, std::max (0, length - pianoRoll->visibleRows()));
        hBar->setPageStep (pianoRoll->visibleRows());
        hBar->setValue (pianoRoll->scrollX());
        const int visible = pianoRoll->visiblePitches();
        vBar->setRange (0, std::max (0, 128 - visible));
        vBar->setPageStep (visible);
        vBar->setValue (127 - pianoRoll->topPitchShown());
        zoomH->setValue (pianoRoll->zoomX());
        zoomV->setValue (pianoRoll->rowHeight());
    };
    connect (pianoRoll, &PianoRollView::viewChanged, this, syncBars);
    connect (hBar, &QScrollBar::valueChanged, pianoRoll, &PianoRollView::setScrollX);
    connect (vBar, &QScrollBar::valueChanged, this, [this] (int v) { pianoRoll->setTopPitch (127 - v); });
    connect (zoomH, &QSlider::valueChanged, pianoRoll, &PianoRollView::setZoomX);
    connect (zoomV, &QSlider::valueChanged, pianoRoll, &PianoRollView::setRowHeight);
    auto* rollPage = new QWidget;
    auto* grid = new QGridLayout (rollPage);
    grid->setContentsMargins (0, 0, 0, 0);
    grid->setSpacing (0);
    grid->addWidget (pianoRoll, 0, 0);
    grid->addWidget (vBar, 0, 1);
    grid->addWidget (hBar, 1, 0);
    syncBars();

    // Trois affichages de la piste du son choisi : Roll (notes), Steps (pas, comme la Maschine),
    // Tracker (colonnes NOTE / VEL / LONG). Le reste de la barre suit l'affichage.
    stepView = new StepView (sequencer, state, *patternView);
    rollTracker = new TrackerView (sequencer, state, *patternView);
    connect (rollTracker, &TrackerView::cursorAt, this, &MainWindow::playFromPatternRow);
    rollTracker->setSingleTrack (true);
    rollStack = new QStackedWidget;
    rollStack->addWidget (rollPage);
    rollStack->addWidget (stepView);
    rollStack->addWidget (rollTracker);
    col->addWidget (rollStack, 1);
    auto* modes = new QButtonGroup (panel);
    int k = 0;
    for (const QString& name : { tr ("Roll"), tr ("Steps"), tr ("Track") })
    {
        auto* b = new QPushButton (name);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setObjectName ("keys");
        b->setToolTip (k == 0 ? tr ("Piano roll of the chosen sound")
                     : k == 1 ? tr ("The chosen sound in steps, 16 per line (like the Maschine step mode)")
                              : tr ("The chosen sound as a tracker column (NOTE / VEL / LENGTH)"));
        modes->addButton (b, k);
        head->insertWidget (1 + k, b);
        ++k;
    }
    // Barre commune aux 3 affichages, toujours dans le meme ordre (comme la vue Pattern) :
    // titre, Roll / Steps / Track, Length, x2, Generate, Clear, SEMI / OCT, puis les reglages
    // propres a l'affichage, l'aide a droite.
    auto* lenLabel = new QLabel (tr ("Length"));
    lenLabel->setObjectName ("hint");
    rollLength = new QSpinBox;
    rollLength->setRange (1, seq::kMaxRows);
    rollLength->setFixedWidth (72);                  // V6q2 : 82 -> 72 (3 chiffres + fleches)
    rollLength->setFocusPolicy (Qt::ClickFocus);
    rollLength->setToolTip (tr ("Pattern length in lines (4 lines = 1 beat)"));
    rollLength->setValue (sequencer.patternLength (state.group));
    connect (rollLength, &QSpinBox::editingFinished, rollLength, [this] { rollLength->clearFocus(); });
    connect (rollLength, &QSpinBox::valueChanged, this, [this] (int v) { lengthBox->setValue (v); pianoRoll->update(); });
    auto* twice = new QPushButton (QStringLiteral ("\u00D72"));
    twice->setFocusPolicy (Qt::NoFocus);
    twice->setToolTip (tr ("Double: length x 2, notes copied into the new half"));
    connect (twice, &QPushButton::clicked, this, [this] { if (! refuseRollLocked()) doublePattern(); });   // lot 4
    auto* clear = new QPushButton (tr ("Clear"));
    clear->setFocusPolicy (Qt::NoFocus);
    clear->setToolTip (tr ("Erase the notes of this sound"));
    connect (clear, &QPushButton::clicked, this, [this]
    {
        if (refuseRollLocked())                      // lot 4
            return;
        remember (state.group);                      // seulement la piste du son choisi
        for (int r = 0; r < sequencer.patternLength (state.group); ++r)
            sequencer.setCell (state.group, r, state.sound - 1, {});
        patternView->update();
        pianoRoll->update();
    });
    // Track : Step, le meme que l'onglet Tracker (lot 4 : son Edit = le cadenas du Piano Roll ;
    // l'onglet Tracker garde le sien, « KB Edit »)
    auto* stepLabel = new QLabel (tr ("Step"));
    stepLabel->setObjectName ("hint");
    auto* trackStep = new QSpinBox;
    trackStep->setRange (0, 16);
    trackStep->setFocusPolicy (Qt::ClickFocus);
    trackStep->setValue (trackerStep->value());
    connect (trackStep, &QSpinBox::valueChanged, trackerStep, &QSpinBox::setValue);
    connect (trackerStep, &QSpinBox::valueChanged, trackStep, &QSpinBox::setValue);
    while (auto* item = head->takeAt (0))            // on range tout dans le meme ordre
        delete item;                                 // (les boutons restent : seule la place part)
    head->addWidget (rollTitle);
    for (auto* b : modes->buttons())
        head->addWidget (b);
    head->addSpacing (8);
    // V6q1 : les boutons propres a l'affichage juste apres Roll / Steps / Track (plus a gauche) :
    // Roll = Edit, Select, Snap ; Track = Edit, Step. Une boite de largeur fixe : Length et les
    // boutons suivants ne bougent pas quand on change d'affichage.
    // V6q2 : une pile (une page par affichage) : sa largeur = la plus large des pages, calculee par Qt
    // avec la vraie police du Mac (la largeur fixe calculee trop tot coupait « Select »)
    auto* modeBox = new QStackedWidget;
    modeBox->setObjectName ("modeBox");
    modeBox->setStyleSheet ("QStackedWidget#modeBox, QStackedWidget#modeBox > QWidget { background: transparent; }");
    modeBox->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Preferred);
    // lot 4 (08/12) : le cadenas (Edit) est commun aux 3 affichages, avant la pile
    head->addWidget (rollEditButton);
    for (const auto& list : { std::vector<QWidget*> { rollSelectButton, rollSnapButton },
                              std::vector<QWidget*> {},
                              std::vector<QWidget*> { stepLabel, trackStep } })
    {
        auto* page = new QWidget;
        auto* pageRow = new QHBoxLayout (page);
        pageRow->setContentsMargins (0, 0, 0, 0);
        pageRow->setSpacing (6);
        for (auto* w : list)
            pageRow->addWidget (w);
        pageRow->addStretch();
        modeBox->addWidget (page);
    }
    head->addWidget (modeBox);
    head->addSpacing (8);
    head->addWidget (lenLabel);
    head->addWidget (rollLength);
    head->addWidget (twice);
    head->addWidget (gen);
    head->addWidget (clear);
    head->addSpacing (8);
    for (auto* t : transposes)
        head->addWidget (t);
    head->addSpacing (8);
    const QList<QWidget*> rollOnly { zoomBox };       // V6q2 : Edit / Select / Snap et Edit / Step : la pile modeBox
    const QList<QWidget*> trackOnly {};
    head->addWidget (zoomBox);
    head->addWidget (hint, 1);
    head->addStretch (1);                            // V6q1 : aide cachee (ligne d'aide) : la place libre va a droite
    hint->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    hint->setMinimumWidth (0);                       // l'aide cede la place, pas les boutons
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    // Roll / Steps / Track et les boutons communs : la meme taille dans les 3 affichages
    for (auto* b : modes->buttons())
        b->setFixedWidth (70);                       // V6q2 : 78 -> 70, de la marge au bout de la barre
    for (QWidget* w : std::initializer_list<QWidget*> { twice, gen, clear })
        w->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
    for (auto* t : transposes)
        t->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto showMode = [this, rollOnly, trackOnly, hint, modeBox] (int id)
    {
        rollStack->setCurrentIndex (id);
        modeBox->setCurrentIndex (id);
        for (auto* w : rollOnly)
            w->setVisible (id == 0);
        for (auto* w : trackOnly)
            w->setVisible (id == 2);
        hint->setText (rollLocked() ? tr ("Locked: click = choose \u00B7 drag = frame \u00B7 right-click = Copy \u00B7 open the lock (Edit) to change notes")
                     : id == 0 ? tr ("click = note \u00B7 drag in empty space = select \u00B7 drag a note = move (%1 copy) \u00B7 double-click = erase \u00B7 bottom bars = velocity").arg (PatternView::copyKey())
                     : id == 1 ? tr ("click an empty step = add \u00B7 click a step = remove \u00B7 drag in empty space = frame \u00B7 Cmd + click = choose \u00B7 wheel = velocity \u00B7 Del = erase")
                               : tr ("keys = notes \u00B7 digits = velocity / length \u00B7 Del = erase \u00B7 %1 + wheel = value").arg (PatternView::copyKey()));
    };
    connect (modes, &QButtonGroup::idClicked, this, [showMode] (int id)
    {
        showMode (id);
        QSettings().setValue ("roll/mode", id);
    });
    const int mode = std::clamp (QSettings().value ("roll/mode", 0).toInt(), 0, 2);
    modes->button (mode)->setChecked (true);
    showMode (mode);
    connect (rollEditButton, &QPushButton::toggled, this, [this, showMode] { showMode (rollStack->currentIndex()); });   // l'aide suit
    setRollLock (rollEditButton->isChecked());       // lot 4 : etat de depart des 3 affichages
    connect (stepView, &StepView::removeRequested, this, [this] (int row)   // lot 3 : mode Edit
    {
        remember (state.group);
        sequencer.setCell (state.group, row, state.sound - 1, {});
        patternView->update();
        stepView->update();
    });
    connect (stepView, &StepView::addRequested, this, [this] (int row)
    {
        const int snd = state.sound, note = defaultNote (snd);
        remember (state.group);
        sequencer.setCell (state.group, row, snd - 1, { note, state.velocity.load(), 1, 0 });
        patternView->update();
        stepView->update();
        playNote (note, state.velocity, true);       // on l'entend, brievement
        QTimer::singleShot (150, this, [this, note] { playNote (note, 0, false); });
    });
    connect (stepView, &StepView::cellMenu, this, &MainWindow::patternMenu);
    connect (stepView, &StepView::cellsMoved, this, [this] (const QList<QPoint>& cells, int dr, int dt, bool copy)
    {
        moveCells (cells, dr, dt, copy);             // comme dans la vue Pattern (annulable)
        stepView->update();
    });
    connect (stepView, &StepView::selectionShown, this, [this] (int n)
    {
        if (n > 1)
            statusBar()->showMessage (tr ("%1 notes selected").arg (n), 2000);
        else if (n == 1)
            statusBar()->showMessage (tr ("1 note selected"), 2000);
    });
    connect (stepView, &StepView::cellDoubleClicked, this, &MainWindow::noteOptions);
    connect (stepView, &StepView::valueWheel, this, [this] (int row, int steps)
    {
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) (state.sound - 1)];
        remember (state.group);
        c.velocity = std::clamp (c.velocity + steps * 4, 1, 127);
        sequencer.setCell (state.group, row, state.sound - 1, c);
        stepView->update();
    });
    connect (rollTracker, &TrackerView::cellMenu, this, &MainWindow::patternMenu);
    connect (rollTracker, &TrackerView::cellDoubleClicked, this, [this] (int row, int track, int)
    {
        if (refuseRollLocked())                      // lot 4
            return;
        if (sequencer.pattern (state.group).rows[(size_t) row][(size_t) track].empty())
            trackerWrite (row, track, lastTrackerNote >= 0 ? lastTrackerNote : defaultNote (track + 1));
        else
            noteOptions (row, track);
    });
    return panel;
}

void MainWindow::openGenerate()
{
    remember (state.group);                          // un seul pas d'annulation pour tout le tirage
    GenerateDialog dialog (sequencer, state, state.group, state.sound, this);
    connect (&dialog, &GenerateDialog::playToggle, this, [this]
    {
        transport->playing() ? transport->pause() : transport->play();
    });
    if (dialog.exec() == QDialog::Accepted)
        lastGenerate = dialog.settings();             // VARIATION (Maschine) reprend ces reglages
    else
    {
        std::lock_guard<std::mutex> lk (undoLock);   // Cancel : rien n'a change, pas de pas inutile
        if (! undoStack.empty())
            undoStack.pop_back();
    }
    showPatternState();
    patternView->update();
}

void MainWindow::importMidi (const QString& path, int sound)
{
    const midi::File file = midi::read (path);
    if (! file.error.isEmpty())
    {
        QMessageBox::warning (this, tr ("Import MIDI"), tr ("%1: %2").arg (QFileInfo (path).fileName(), file.error));
        return;
    }
    MidiImportDialog dialog (file, QFileInfo (path).fileName(), sound, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    remember (state.group);                          // annulable en une fois
    seq::Pattern p = sequencer.pattern (state.group);
    const midi::Placed placed = midi::apply (file, p, dialog.target(), dialog.firstSound(), dialog.replace());
    sequencer.setPattern (state.group, p);
    if (dialog.useTempo())
        bpmBox->setValue ((int) std::lround (file.bpm));
    showPatternState();
    patternView->update();
    statusBar()->showMessage (placed.skipped ? tr ("MIDI: %1 note(s) imported, %2 left out (beyond 256 lines or 16 sounds)")
                                                   .arg (placed.notes).arg (placed.skipped)
                                             : tr ("MIDI: %1 note(s) imported on %2 lines").arg (placed.notes).arg (placed.length), 5000);
}

// ------------------------------------------------------------------------------- Maschine : nouveautes

void MainWindow::toast (const QString& text)
{
    toastText = text;
    toastUntil = QDateTime::currentMSecsSinceEpoch() + 2000;
    statusBar()->showMessage (text, 2000);
    refreshMaschine();
    QTimer::singleShot (2050, this, [this] { refreshMaschine(); });
}

void MainWindow::addNoteAtCursor (bool advance)
{
    // La note du son choisi (vue Pads) dans la case du curseur, puis ligne suivante (tracker)
    // Case deja occupee : Entree l'efface
    const int row = patternView->selectedRow(), snd = state.sound;
    remember (state.group);
    const bool full = ! sequencer.pattern (state.group).rows[(size_t) row][(size_t) (snd - 1)].empty();
    sequencer.setCell (state.group, row, snd - 1, full ? seq::Cell {} : seq::Cell { state.padNote (state.group, snd), state.velocity.load(), 1, 0 });
    patternView->setCurrentCell (row, snd - 1);
    if (advance)
        patternView->moveCursor (1, 0);
}

void MainWindow::quickVariation()
{
    const GenerateSettings s = lastGenerate ? *lastGenerate : GenerateDialog::defaults (state.sound);
    remember (state.group);
    const seq::Pattern p = GenerateDialog::generate (sequencer.pattern (state.group), state.sound - 1, state.sound,
                                                     s, QRandomGenerator::global()->generate());
    sequencer.setPattern (state.group, p);
    int count = 0;
    for (int r = 0; r < p.length; ++r)
        count += ! p.rows[(size_t) r][(size_t) (state.sound - 1)].empty();
    showPatternState();
    patternView->update();
    toast (QString ("VARIATION  sound %1 : %2 notes").arg (state.sound.load(), 2, 10, QChar ('0')).arg (count));
}

void MainWindow::cyclePlayMode()
{
    const size_t i = (size_t) session::State::index (state.group, state.sound);
    int m = (state.playMode[i] + 1) % session::State::kPlayModes;
    if (m >= session::State::Loop && state.samples[i].isEmpty())   // boucles : samples seulement
        m = session::State::OneShot;
    state.playMode[i] = m;
    syncSamples();
    refreshAll();
    refreshSpLoops();
    toast (QString ("Sound %1 : %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (QStringList { "ONE-SHOT", "GATE", "LOOP", "LOOP SP", "AUDIO", "AUDIO SP" }.value (m)));
}

// ------------------------------------------------------------------------------- vues, clavier

int MainWindow::currentView() const
{
    auto shown = [] (QWidget* w) { return w && ! w->visibleRegion().isEmpty(); };
    return shown (songView) ? 7 : shown (sceneView) ? 6 : shown (tracker) ? 5 : shown (pianoRoll) || shown (stepView) || shown (rollTracker) ? 2
         : shown (mixer) ? 0 : shown (patternView) ? 1 : shown (keyboardView) ? 3 : 1;
}

void MainWindow::toggleView (int index, const QString& name)
{
    // 1er appui : la vue ; 2e appui : retour a celle d'avant
    const int now = currentView();
    if (now == index && viewBefore >= 0 && viewBefore != index)
    {
        const int back = viewBefore;
        viewBefore = -1;
        showLeftTab (back);
        toast (QStringList { "MIXER", "PATTERN", "PIANO ROLL", "KEYBOARD", "SOUND", "TRACKER", "SCENES", "SONG" }.value (back));
        return;
    }
    if (now != index)
        viewBefore = now;
    showLeftTab (index);
    toast (name);
}

void MainWindow::releaseAllKeys()
{
    for (auto it = keyNotes.begin(); it != keyNotes.end(); ++it)
    {
        playKey (it.value(), 0, false);
        piano->setHeld (it.value(), false);
    }
    keyNotes.clear();
    const auto left = liveNotes;                     // et ce qui resterait (souris, Maschine...)
    for (auto it = left.begin(); it != left.end(); ++it)
        engine->noteOff (it->sound, it->sent, it->group);
    liveNotes.clear();
    keyChords.clear();
}

void MainWindow::playKey (int key, int velocity, bool down, bool chords)
{
    // Une touche joue une note, ou un accord (Harmonizer, Chord Set) ; on garde les notes
    // jouees pour les relacher toutes, meme si les reglages changent entre-temps
    // V6s : son avec Arp : les notes vont a son arpege (qui les joue et les enregistre)
    if (down && noteRepeat->arpOn (currentSoundIndex()))
    {
        if (arpKeys.contains (key))
            noteRepeat->release (kArpKeyBase + key);
        std::vector<NoteRepeat::Source> src;
        for (int n : chords ? music::chordFor (key, keySettings) : QList<int> { key })
            src.push_back ({ state.group, state.sound, n, velocity });
        arpKeys.insert (key);
        noteRepeat->pressArp (kArpKeyBase + key, src);
        return;
    }
    if (! down && arpKeys.remove (key))
    {
        noteRepeat->release (kArpKeyBase + key);
        liveCheck();
        return;
    }
    if (down)
    {
        if (keyChords.contains (key))                 // la meme touche encore : son accord d'avant s'arrete
            playKey (key, 0, false);
        const QList<int> notes = chords ? music::chordFor (key, keySettings) : QList<int> { key };
        keyChords[key] = notes;
        for (int i = 0; i < notes.size(); ++i)
        {
            chordMerge = i > 0;                       // un accord s'enregistre dans une seule case
            playNote (notes[i], velocity, true);
        }
        chordMerge = false;
        return;
    }
    const QList<int> notes = keyChords.contains (key) ? keyChords.take (key) : QList<int> { key };
    for (int n : notes)
        playNote (n, 0, false);
    liveCheck();
}

void MainWindow::liveCheck()
{
    // Plus aucune touche, aucun pad, aucune note du Piano Roll tenus : le moteur relache toute
    // note jouee en direct encore tenue (filet de securite, comme le pilote : une fin de note
    // perdue ne laisse plus une note de 30 s). Les notes du pattern ont leur duree : pas touchees.
    for (int p = 1; p <= 16; ++p)
        if (padHeld[(size_t) p])
            return;
    if (! keyChords.isEmpty() || ! keyNotes.isEmpty() || rollKeyHeld)
        return;
    liveNotes.clear();
    engine->offLive();
}

QWidget* MainWindow::buildKeyboardTab()
{
    // Onglet Keyboard : reglages (octave, gamme, accords, clavier de l'ordinateur) + grand clavier
    QSettings settings;
    keySettings.root = settings.value ("keys/root", 0).toInt();
    music::loadCustom();                             // gammes et accords personnalises
    keySettings.scale = std::clamp (settings.value ("keys/scale", 0).toInt(), -(int) music::customScales().size(),
                                    (int) music::scales().size() - 1);
    music::loadUserChords();                         // accords User 1-10 (fichier du pilote Maschine)
    keySettings.chordMode = std::clamp (settings.value ("keys/chordMode", 0).toInt(), 0, 4);
    keySettings.userBank = std::clamp (settings.value ("keys/userBank", 0).toInt(), 0, music::kUserBanks - 1);
    keySettings.customChord = std::clamp (settings.value ("keys/customChord", 0).toInt(), 0, std::max (0, (int) music::customChords().size() - 1));
    if (keySettings.chordMode == 3 && music::customChords().empty())
        keySettings.chordMode = 0;
    keySettings.harmony = std::clamp (settings.value ("keys/harmony", 2).toInt(), 0, (int) music::harmonies().size() - 1);
    keySettings.chordSet = std::clamp (settings.value ("keys/chordSet", 0).toInt(), 0, (int) music::chordSets().size() - 1);

    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* row = new QHBoxLayout;
    auto button = [] (const QString& text, const QString& tip)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        return b;
    };
    // Octave et velocite : chiffres et petites fleches, comme le BPM (touches W / X et C / V)
    auto spinBox = [] (int lo, int hi, int value, const QString& prefix, const QString& tip)
    {
        auto* b = new QSpinBox;
        b->setRange (lo, hi);
        b->setValue (value);
        b->setPrefix (prefix);
        b->setFocusPolicy (Qt::ClickFocus);
        b->setToolTip (tip);
        b->setKeyboardTracking (false);
        return b;
    };
    octaveSpin = spinBox (0, 7, state.octave, tr ("Octave "), tr ("Octave of the keyboard (computer keys W / X, QWERTY: Z / X)"));
    velocitySpin = spinBox (1, 127, state.velocity, tr ("Velocity "), tr ("Velocity of the notes played (computer keys C / V)"));
    connect (octaveSpin, &QSpinBox::valueChanged, this, [this] (int v) { if (v != state.octave) setOctave (v); keyboardView->update(); });
    connect (velocitySpin, &QSpinBox::valueChanged, this, [this] (int v) { state.velocity = v; refreshAll(); });
    for (auto* b : { octaveSpin, velocitySpin })
        connect (b, &QSpinBox::editingFinished, b, [b] { b->clearFocus(); });
    auto keyHint = [] (const QString& t)
    {
        auto* l = new QLabel (t);
        l->setObjectName ("hint");
        return l;
    };
    auto combo = [] (const QStringList& items, int current)
    {
        auto* c = new QComboBox;
        c->addItems (items);
        c->setCurrentIndex (current);
        c->setFocusPolicy (Qt::ClickFocus);
        return c;
    };
    auto* rootBox = combo ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, keySettings.root);
    rootCombo = rootBox;
    rootBox->setToolTip (tr ("Root note of the scale"));
    {   // retour 09/12 : sur le Mac la case et sa liste etaient trop etroites (« C# » montrait « C »)
        const int w = rootBox->fontMetrics().horizontalAdvance ("C#") ;
        rootBox->setMinimumContentsLength (3);
        rootBox->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
        rootBox->setMinimumWidth (w + 48);           // texte + fleche + marges
        rootBox->view()->setMinimumWidth (w + 56);   // la liste deroulante : « C# » en entier
    }
    // Gamme et accords : menus en arborescence (categorie, puis gamme), personnalises compris
    auto* scaleButton = new QPushButton;
    scaleButton->setFocusPolicy (Qt::NoFocus);
    scaleButton->setToolTip (tr ("Scale: categories of the Maschine driver, then Custom (your own scales)"));
    auto* scaleMenu = new QMenu (scaleButton);
    scaleButton->setMenu (scaleMenu);
    auto* chordButton = new QPushButton;
    chordMenuButton = chordButton;
    chordButton->setFocusPolicy (Qt::NoFocus);
    chordButton->setToolTip (tr ("Harmonizer: each key plays a chord built on the scale. Chord Set: the 12 keys of an octave "
                                 "play 12 chords. Custom: your own chords"));
    auto* chordMenu = new QMenu (chordButton);
    chordButton->setMenu (chordMenu);
    auto save = [this, scaleButton, chordButton]
    {
        storeGroupKey();                             // lot 6b : root / gamme du groupe (et des groupes lies)
        QSettings s;
        s.setValue ("keys/root", keySettings.root);
        s.setValue ("keys/scale", keySettings.scale);
        s.setValue ("keys/chordMode", keySettings.chordMode);
        s.setValue ("keys/harmony", keySettings.harmony);
        s.setValue ("keys/chordSet", keySettings.chordSet);
        s.setValue ("keys/customChord", keySettings.customChord);
        s.setValue ("keys/userBank", keySettings.userBank);
        if (keySettings.chordMode != 0)
            s.setValue ("keys/lastChordMode", keySettings.chordMode);   // repris par le mode CHORDS
        scaleButton->setText (music::scaleLabel (keySettings.scale));
        chordButton->setText (music::chordLabel (keySettings));
        keyboardView->update();
        refreshAll();                                // pads en mode KEYBOARD : leurs notes
    };
    saveKeySettings = save;
    connect (scaleMenu, &QMenu::aboutToShow, this, [this, scaleMenu, save]
    {
        music::fillScaleMenu (scaleMenu, keySettings.scale, [this, save] (int sc) { keySettings.scale = sc; save(); }, this);
    });
    connect (chordMenu, &QMenu::aboutToShow, this, [this, chordMenu, save]
    {
        music::fillChordMenu (chordMenu, keySettings, [this, save] (int mode, int idx)
        {
            keySettings.chordMode = mode;
            if (mode == 1)
                keySettings.harmony = idx;
            else if (mode == 2)
                keySettings.chordSet = idx;
            else if (mode == 3)
                keySettings.customChord = idx;
            else if (mode == 4)
                keySettings.userBank = idx;
            save();
        }, this);
    });
    scaleButton->setText (music::scaleLabel (keySettings.scale));
    chordButton->setText (music::chordLabel (keySettings));
    connect (rootBox, &QComboBox::currentIndexChanged, this, [this, save] (int i) { keySettings.root = i; save(); });
    // Clavier de l'ordinateur : le meme reglage que le panneau PC Keyboard
    auto* pcKeys = button (QStringLiteral ("\u2328 ") + tr ("PC KEYS"), tr ("Play with the computer keyboard (on / off)"));
    pcKeys->setCheckable (true);
    pcKeys->setChecked (keysButton->isChecked());
    pcKeys->setObjectName ("keys");
    connect (pcKeys, &QPushButton::toggled, keysButton, &QPushButton::setChecked);
    connect (keysButton, &QPushButton::toggled, pcKeys, &QPushButton::setChecked);
    auto* layout2 = combo ({}, 0);
    for (int i = 0; i < layoutBox->count(); ++i)
        layout2->addItem (layoutBox->itemText (i));
    layout2->setCurrentIndex (layoutBox->currentIndex());
    connect (layout2, &QComboBox::currentIndexChanged, layoutBox, &QComboBox::setCurrentIndex);
    connect (layoutBox, &QComboBox::currentIndexChanged, layout2, &QComboBox::setCurrentIndex);

    // Deux lignes (le panneau reste etroit possible) : octave et clavier de l'ordinateur,
    // puis gamme et accords
    for (auto* b : { scaleButton, chordButton })
    {
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);   // panneau etroit possible
        b->setMinimumWidth (90);
        b->setStyleSheet ("text-align: left; padding-left: 10px;");
    }
    {   // retour 09/12 : la root sur la 1re ligne, juste a gauche de l'octave, avec sa legende
        auto* rootLabel = new QLabel (tr ("Root :"));
        row->addWidget (rootLabel);
        row->addWidget (rootBox);
        row->addSpacing (8);
    }
    row->addWidget (octaveSpin);
    row->addWidget (keyHint ("W / X"));
    row->addSpacing (10);
    row->addWidget (velocitySpin);
    row->addWidget (keyHint ("C / V"));
    row->addSpacing (10);
    row->addWidget (makePluginButton (2, false));     // V6a3 : apres « C / V »
    row->addStretch (1);
    row->addWidget (pcKeys);
    row->addWidget (layout2);
    col->addLayout (row);
    auto* row2 = new QHBoxLayout;
    {   // lot 6b (09/12) : groupes lies (LINK) : cases a cocher
        keyLinkButton = new QPushButton;
        keyLinkButton->setFocusPolicy (Qt::NoFocus);
        auto* linkMenu = new QMenu (keyLinkButton);
        keyLinkButton->setMenu (linkMenu);
        connect (linkMenu, &QMenu::aboutToShow, this, [this, linkMenu]
        {
            linkMenu->clear();
            const int cur = state.group;
            int n = 0;
            for (bool b : state.keyLinked)
                n += b ? 1 : 0;
            auto* all = linkMenu->addAction (tr ("All groups"));
            all->setCheckable (true);
            all->setChecked (n == kGroups);
            connect (all, &QAction::triggered, this, [this] (bool on)
            {
                for (int g = 0; g < kGroups; ++g)
                    if (g != state.group)
                        setKeyLinked (g, on);
            });
            linkMenu->addSeparator();
            for (int g = 0; g < kGroups; ++g)
            {
                auto* a = linkMenu->addAction (groupName (g) + (g == cur ? tr (" (this group)") : QString()));
                a->setCheckable (true);
                a->setChecked (g == cur || (state.keyLinked[(size_t) cur] && state.keyLinked[(size_t) g]));
                a->setEnabled (g != cur);
                connect (a, &QAction::triggered, this, [this, g] (bool on) { setKeyLinked (g, on); });
            }
        });
        keyLinkButton->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        keyLinkButton->setMinimumWidth (90);
        keyLinkButton->setStyleSheet ("text-align: left; padding-left: 10px;");
        row2->addWidget (keyLinkButton, 2);
        row2->addSpacing (12);
    }
    // Color : les notes de la gamme en couleur ; sinon touches noires et blanches classiques
    auto* colorButton = new QPushButton (tr ("Color"));
    colorButton->setCheckable (true);
    colorButton->setFocusPolicy (Qt::NoFocus);
    colorButton->setObjectName ("keys");
    colorButton->setToolTip (tr ("On: the notes of the scale in color. Off: classic black and white keys (scale shown by dots)"));
    colorButton->setChecked (QSettings().value ("keys/color", true).toBool());
    connect (colorButton, &QPushButton::toggled, this, [this] (bool on)
    {
        QSettings().setValue ("keys/color", on);
        keyboardView->setColorScale (on);
    });
    row2->addWidget (scaleButton, 3);
    row2->addSpacing (12);
    row2->addWidget (chordButton, 2);
    row2->addWidget (colorButton);
    {   // lot 6b (09/12) : decalage des notes des pads du groupe (Pad mode ; Maschine : < >)
        padsSpin = new QSpinBox;
        padsSpin->setRange (-48, 48);
        padsSpin->setPrefix (tr ("Pads "));
        padsSpin->setSuffix (tr (" st"));
        padsSpin->setFocusPolicy (Qt::ClickFocus);
        padsSpin->setKeyboardTracking (false);
        padsSpin->setToolTip (tr ("Shift the notes of the pads of this group, in semitones (Pad mode): plugins, instruments, synth.\n"
                                  "Simple samples and the synth drums keep their pitch. Maschine (Pad mode): < > = semitone, Shift + < > = octave"));
        padsSpin->setValue (state.padShift[(size_t) state.group].load());
        connect (padsSpin, &QSpinBox::valueChanged, this, [this] (int v) { if (v != state.padShift[(size_t) state.group].load()) setPadShift (v); });
        connect (padsSpin, &QSpinBox::editingFinished, padsSpin, [this] { padsSpin->clearFocus(); });
        row2->addSpacing (12);
        row2->addWidget (padsSpin);
    }
    col->addLayout (row2);
    keyboardView = new KeyboardView (state, keySettings);
    keyboardView->setColorScale (QSettings().value ("keys/color", true).toBool());
    connect (keyboardView, &KeyboardView::keyPressed, this, [this] (int n) { playKey (n, state.velocity, true); });
    connect (keyboardView, &KeyboardView::keyReleased, this, [this] (int n) { playKey (n, 0, false); });
    col->addWidget (keyboardView, 1);
    QTimer::singleShot (0, this, [this] { updateKeyLabels(); });
    return panel;
}

// ------------------------------------------------------------------------------- pattern : souris, Maschine

void MainWindow::switchBank()
{
    selectGroup (state.group % 8 + (state.group >= 8 ? 0 : 8));
    toast (state.group >= 8 ? "GROUPS A2 - H2" : "GROUPS A - H");
}

void MainWindow::moveCells (const QList<QPoint>& cells, int dr, int dt, bool copy)
{
    const seq::Pattern p = sequencer.pattern (state.group);
    for (const QPoint& c : cells)                    // tout reste dans le pattern ?
        if (c.y() + dr < 0 || c.y() + dr >= p.length || c.x() + dt < 0 || c.x() + dt >= seq::kTracks)
            return;
    remember (state.group);
    if (! copy)
        for (const QPoint& c : cells)
            sequencer.setCell (state.group, c.y(), c.x(), {});
    QList<QPoint> moved;
    for (const QPoint& c : cells)
    {
        sequencer.setCell (state.group, c.y() + dr, c.x() + dt, p.rows[(size_t) c.y()][(size_t) c.x()]);
        moved << QPoint (c.x() + dt, c.y() + dr);
    }
    patternView->setSelection (moved);
}

void MainWindow::patternMenu (int row, int track, const QPoint& at)
{
    QMenu menu (this);
    const bool full = ! sequencer.pattern (state.group).rows[(size_t) row][(size_t) track].empty();
    auto* copy = menu.addAction (tr ("Copy"));
    auto* cut = menu.addAction (tr ("Cut"));
    auto* pasteAction = menu.addAction (tr ("Paste here"));
    pasteAction->setEnabled (! clipboard.empty());
    auto* erase = menu.addAction (tr ("Delete"));
    menu.addSeparator();
    // Zone tracee a la souris : y mettre le son choisi (celui de la vue Pads)
    const QRect f = patternView->frame();
    QList<QAction*> fills;
    const QString soundText = QString ("%1 %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (state.group, state.sound));
    for (const int every : { 1, 2, 4 })
    {
        auto* a = menu.addAction (f.isNull() ? tr ("Fill frame with %1 (draw a frame first)").arg (soundText)
                                  : every == 1 ? tr ("Fill frame with %1, every line").arg (soundText)
                                               : tr ("Fill frame with %1, every %2 lines").arg (soundText).arg (every));
        a->setEnabled (! f.isNull());
        a->setData (every);
        fills << a;
        if (f.isNull())
            break;
    }
    menu.addSeparator();
    // 03/12 : Quantize (la selection, sinon toute cette piste)
    auto* quant = menu.addAction (tr ("Quantize"));
    auto* quant50 = menu.addAction (tr ("Quantize 50 %"));
    menu.addSeparator();
    auto* options = menu.addAction (tr ("Note Options..."));
    options->setEnabled (full);
    // lot 4 : depuis Steps ou Track (Piano Roll) cadenas ferme : Copy seulement
    if (rollLocked() && sender() && (sender() == stepView || sender() == rollTracker))
        for (QAction* a : menu.actions())
            if (a != copy)
                a->setEnabled (false);
    QAction* chosen = menu.exec (at);
    if (! chosen)
        return;
    if (chosen == quant || chosen == quant50)
    {
        quantizeNotes (chosen == quant ? 1.0 : 0.5, false, track);
        return;
    }
    if (chosen == cut || chosen == copy)
        copySelection (chosen == cut);
    else if (chosen == pasteAction)
        paste();
    else if (chosen == erase)
    {
        QList<QPoint> sel = patternView->selection();
        if (sel.isEmpty())
            sel = { QPoint (track, row) };
        remember (state.group);
        for (const QPoint& c : sel)
            sequencer.setCell (state.group, c.y(), c.x(), {});
        patternView->clearSelection();
    }
    else if (fills.contains (chosen))
        fillFrame (chosen->data().toInt());
    else if (chosen == options)
        noteOptions (row, track);
}

int MainWindow::quantizeNotes (double amount, bool roll, int track)
{
    // Le decalage fin d'une note (en 1/24 de ligne, de -12 a +12) est ramene vers sa ligne :
    // a 0 (100 %), ou a moitie (50 %). Un accord bouge d'un bloc (une case).
    const int g = state.group;
    const seq::Pattern p = sequencer.pattern (g);
    QList<QPoint> cells;                              // x = piste, y = ligne
    QString scope;
    if (roll)
    {
        const int t = state.sound - 1;
        QSet<int> rows;
        for (const QPoint& n : pianoRoll->selection())   // x = ligne, y = note
            rows.insert (n.x());
        scope = rows.isEmpty() ? QString ("track %1").arg (state.sound.load(), 2, 10, QChar ('0'))
                               : QString ("%1 selected").arg (rows.size());
        for (int r = 0; r < p.length; ++r)
            if (rows.isEmpty() || rows.contains (r))
                cells << QPoint (t, r);
    }
    else
    {
        cells = patternView->selection();
        if (cells.isEmpty())
        {
            const int t = track >= 0 ? track : patternView->selectedTrack();
            scope = QString ("track %1").arg (t + 1, 2, 10, QChar ('0'));
            for (int r = 0; r < p.length; ++r)
                cells << QPoint (t, r);
        }
        else
            scope = QString ("%1 selected").arg (cells.size());
    }
    int moved = 0;
    bool remembered = false;
    for (const QPoint& c : cells)
    {
        if (c.y() < 0 || c.y() >= p.length || c.x() < 0 || c.x() >= seq::kTracks)
            continue;
        seq::Cell cell = p.rows[(size_t) c.y()][(size_t) c.x()];
        if (cell.empty() || cell.offset == 0)
            continue;
        if (! remembered)                             // Cmd+Z : avant la premiere note deplacee
        {
            remember (g);
            remembered = true;
        }
        cell.offset = amount >= 1.0 ? 0 : (int) (cell.offset * (1.0 - amount));
        sequencer.setCell (g, c.y(), c.x(), cell);
        ++moved;
    }
    const QString pct = amount >= 1.0 ? "QUANTIZE" : "QUANTIZE 50%";
    toast (moved > 0 ? QString ("%1 : %2 note(s), %3").arg (pct).arg (moved).arg (scope)
                     : QString ("%1 : already on the grid (%2)").arg (pct, scope));
    statusBar()->showMessage (moved > 0 ? tr ("Quantize %1 %: %2 note(s) moved (%3)").arg (amount >= 1.0 ? 100 : 50).arg (moved).arg (scope)
                                        : tr ("Quantize: notes already on the grid (%1)").arg (scope), 3000);
    if (moved > 0)
    {
        patternView->update();
        pianoRoll->update();
        if (tracker)
            tracker->update();
        if (rollTracker)
            rollTracker->update();
        if (stepView)
            stepView->update();
    }
    return moved;
}

void MainWindow::quantize (double amount)
{
    // Le Piano Roll s'il est a l'ecran et que c'est la derniere vue de notes cliquee (ou la seule visible)
    const bool roll = rollShown() && (lastNoteViewRoll || ! (patternShown() || trackerShown()));
    if (roll && refuseRollLocked())                  // lot 4
        return;
    quantizeNotes (amount, roll);
}

void MainWindow::fillFrame (int every)
{
    // Lignes de la zone tracee, dans la piste du son choisi (une piste = un son)
    const QRect f = patternView->frame();
    if (f.isNull())
        return;
    const int snd = state.sound, length = sequencer.patternLength (state.group);
    remember (state.group);
    QList<QPoint> added;
    for (int r = f.top(); r <= f.bottom() && r < length; r += every)
    {
        sequencer.setCell (state.group, r, snd - 1, { state.padNote (state.group, snd), state.velocity.load(), 1, 0 });
        added << QPoint (snd - 1, r);
    }
    patternView->setSelection (added);
    toast (tr ("%1 note(s) of sound %2").arg (added.size()).arg (snd, 2, 10, QChar ('0')));
}

void MainWindow::noteOptions (int row, int track)
{
    const seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track];
    const int length = sequencer.patternLength (state.group);
    NoteDialog dialog (c.empty() ? seq::Cell { defaultNote (track + 1), state.velocity.load(), 1, 0 } : c,
                       row, track, length - row, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    remember (state.group);
    sequencer.setCell (state.group, row, track, dialog.cell());
    patternView->update();
}

// ------------------------------------------------------------ lot 4 (08/12) : mode STEP de la Maschine
// Comme le pilote : les 16 pads = 16 pas du son choisi (pads 13-16 = pas 1-4, en haut), < > = page,
// SELECT + pad = choisir le son, Shift + pad 1-4 = Undo / Redo, Shift + pad 5-16 = choisir le son.
// Cadenas du Piano Roll ouvert : un pad ajoute / enleve le pas ; ferme : on ecoute seulement.

int MainWindow::stepOfPad (int pad)
{
    return (3 - (pad - 1) / 4) * 4 + (pad - 1) % 4;
}

int MainWindow::stepPage() const
{
    const int length = std::max (1, sequencer.patternLength (state.group));
    const int pages = (length + 15) / 16;
    if (stepManualPage >= 0)
        return std::min (stepManualPage, pages - 1);
    const int row = transport->playing() && stepPlayRow >= 0 ? stepPlayRow : patternView->selectedRow();
    return std::clamp (row / 16, 0, pages - 1);
}

QList<int> MainWindow::stepNotes() const
{
    if (padChords)                                   // CHORDS : l'accord du pad 1
    {
        const int key = padChordKey (1);
        return key < 0 ? QList<int> { defaultNote (state.sound) } : music::chordFor (key, keySettings);
    }
    if (padKeyboard)                                 // KEYBOARD : la tonique (pad 1)
        return { padNote (1) };
    return { state.padNote (state.group, state.sound) };   // PAD MODE : la note du pad (lot 6 : decalage du groupe)
}

void MainWindow::setStepMode (bool on)
{
    stepMode = on;
    stepManualPage = -1;
    toast (on ? (rollLocked() ? "STEP (LOCKED: LISTEN ONLY)" : "STEP") : "STEP OFF");
    refreshMaschine();
}

void MainWindow::stepPad (int pad, int velocity)
{
    if (selectHeld || (maschineShift && pad > 4))    // SELECT + pad, Shift + pad 5-16 : le son du pad
    {
        selectSound (pad);
        toast (QString ("SOUND %1 : %2").arg (pad, 2, 10, QChar ('0')).arg (padLabel (pad)));
        refreshMaschine();
        return;
    }
    if (maschineShift)                               // Shift + pad 1-4 : Undo / Redo
    {
        shiftPad (pad);
        refreshMaschine();
        return;
    }
    const int g = state.group, t = state.sound - 1;
    const int row = stepPage() * 16 + stepOfPad (pad);
    if (row >= sequencer.patternLength (g))
        return;                                      // au-dela de la longueur du pattern
    const QList<int> notes = stepNotes();
    const bool had = ! sequencer.pattern (g).rows[(size_t) row][(size_t) t].empty();
    if (! rollLocked())
    {
        remember (g);
        if (had)
            sequencer.setCell (g, row, t, {});
        else
        {
            seq::Cell c { notes.first(), std::clamp (velocity, 1, 127), 1, 0 };
            sequencer.setCell (g, row, t, PianoRollView::withNotes (c, notes));
        }
        patternView->update();
        pianoRoll->update();
        stepView->update();
        tracker->update();
        rollTracker->update();
    }
    if (rollLocked() || ! had)                       // ferme : on ecoute ; ouvert : on entend le pas pose
    {
        const int v = std::clamp (velocity, 1, 127);
        for (int n : notes)
            playNote (n, v, true);
        QTimer::singleShot (150, this, [this, notes] { for (int n : notes) playNote (n, 0, false); });
    }
    refreshMaschine();
}

void MainWindow::paintStepScreen (fuzzy::control::Canvas& left, const QColor& acc) const
{
    namespace fc = fuzzy::control;
    const int g = state.group, t = state.sound - 1;
    const seq::Pattern pat = sequencer.pattern (g);
    const int page = stepPage(), pages = (std::max (1, pat.length) + 15) / 16;
    left.fill (fc::kBlack);
    left.fillRect (0, 0, 480, 26, rgb (acc));
    const std::string head = QString ("STEP %1/%2  %3 %4").arg (page + 1).arg (pages)
                                 .arg (state.sound.load(), 2, 10, QChar ('0')).arg (padLabel (state.sound)).left (40).toStdString();
    left.text (8, 5, head, fc::kBlack);
    const std::string lockText = rollLocked() ? "LOCKED" : "EDIT";
    left.text (480 - 8 - fc::Canvas::textWidth (lockText), 5, lockText, fc::kBlack);
    for (int k = 0; k < 16; ++k)                     // 4 x 4, pas 1 en haut a gauche (comme les pads)
    {
        const int row = page * 16 + k;
        const int x = 8 + (k % 4) * 118, y = 34 + (k / 4) * 58;
        const bool inside = row < pat.length;
        const bool on = inside && ! pat.rows[(size_t) row][(size_t) t].empty();
        const bool now = inside && transport->playing() && row == stepPlayRow;
        left.fillRect (x, y, 110, 50, ! inside ? fc::Rgb { 10, 10, 12 } : on ? rgb (acc) : fc::Rgb { 26, 26, 34 });
        left.frameRect (x, y, 110, 50, now ? fc::kWhite : rgb (acc.darker (150)));
        if (now)
            left.frameRect (x + 1, y + 1, 108, 48, fc::kWhite);
        if (! inside)
            continue;
        const std::string num = QString::number (row + 1).toStdString();
        left.text (x + (110 - fc::Canvas::textWidth (num)) / 2, y + 18, num, on ? fc::kBlack : fc::Rgb { 140, 140, 150 });
    }
}

// ------------------------------------------------------------ lot 6 (09/12) : notes des pads
// ------------------------------------------------------------ lot 6b (09/12) : tonalite par groupe, LINK
// La tonalite affichee (keySettings.root / scale, state.octave) est celle du groupe choisi ; la changer
// la change aussi dans tous les groupes lies (si le groupe choisi est lie), comme le pilote.

void MainWindow::storeGroupKey()
{
    if (loadingKey)
        return;
    const session::State::GroupKey k { keySettings.root, keySettings.scale, state.octave.load() };
    const int g = state.group;
    for (int i = 0; i < kGroups; ++i)
        if (i == g || (state.keyLinked[(size_t) g] && state.keyLinked[(size_t) i]))
            state.groupKey[(size_t) i] = k;
}

void MainWindow::loadGroupKey()
{
    const session::State::GroupKey k = state.groupKey[(size_t) state.group];
    loadingKey = true;
    keySettings.root = k.root;
    keySettings.scale = k.scale;
    state.octave = k.octave;
    if (rootCombo)
    {
        const QSignalBlocker block (rootCombo);
        rootCombo->setCurrentIndex (k.root);
    }
    if (octaveSpin)
    {
        const QSignalBlocker block (octaveSpin);
        octaveSpin->setValue (k.octave);
    }
    if (saveKeySettings)
        saveKeySettings();                           // texte de la gamme, clavier, pads (sans rien stocker)
    loadingKey = false;
    refreshKeyLinkButton();
    refreshPadsSpin();
}

void MainWindow::applyProjectKeys()
{
    if (! state.keysInProject)                       // ancien projet, nouveau projet : la tonalite actuelle
    {                                                // pour tous les groupes, tous lies (rien ne change a l'ecoute)
        const session::State::GroupKey k { keySettings.root, keySettings.scale, state.octave.load() };
        state.groupKey.fill (k);
        state.keyLinked.fill (true);
    }
    loadGroupKey();
}

void MainWindow::setKeyLinked (int g, bool on)
{
    const int cur = state.group;
    if (g == cur)
        return;
    if (on)
    {
        state.keyLinked[(size_t) cur] = true;
        state.keyLinked[(size_t) g] = true;
        state.groupKey[(size_t) g] = state.groupKey[(size_t) cur];   // il prend la tonalite du groupe choisi
    }
    else
        state.keyLinked[(size_t) g] = false;
    int n = 0;
    for (bool b : state.keyLinked)
        n += b ? 1 : 0;
    if (n == 1)                                      // seul : plus de lien
        state.keyLinked.fill (false);
    refreshKeyLinkButton();
    refreshMaschine();
}

void MainWindow::refreshKeyLinkButton()
{
    if (! keyLinkButton)
        return;
    QStringList names;
    for (int g = 0; g < kGroups; ++g)
        if (state.keyLinked[(size_t) g] && state.keyLinked[(size_t) state.group])
            names << groupName (g);
    const bool all = names.size() == kGroups;
    keyLinkButton->setText (! state.keyLinked[(size_t) state.group] ? tr ("Groups: %1").arg (groupName (state.group))
                            : all ? tr ("Groups: all") : tr ("Groups: %1").arg (names.join (' ')));
    keyLinkButton->setToolTip (tr ("Groups sharing the same Root, Scale and Octave (LINK, like the Maschine driver).\n"
                                   "Changing the key of a linked group changes all the linked groups."));
}

void MainWindow::refreshPadsSpin()
{
    if (! padsSpin)
        return;
    const QSignalBlocker block (padsSpin);
    padsSpin->setValue (state.padShift[(size_t) state.group].load());
}

void MainWindow::shiftPadNotes (int delta)
{
    setPadShift (state.padShift[(size_t) state.group].load() + delta);
}

void MainWindow::setPadShift (int semitones)
{
    const int v = std::clamp (semitones, -48, 48);
    const int g = state.group;
    state.padShift[(size_t) g] = v;                  // le projet voit le changement (comparaison du texte)
    refreshPadNotesButton();
    refreshPadsSpin();                               // lot 6b : la case « Pads » de l'onglet Keyboard
    const int oct = v / 12, semi = v % 12;
    toast (QString ("PAD NOTES %1%2").arg (v > 0 ? "+" : "").arg (v)
           + (oct != 0 ? QString (" (%1 OCT %2%3)").arg (oct > 0 ? "+" : "").arg (oct).arg (semi != 0 ? QString (" %1%2").arg (semi > 0 ? "+" : "").arg (semi) : QString()) : QString()));
    statusBar()->showMessage (tr ("Group %1: pad notes shifted by %2 semitones (plugins, instruments, MIDI; samples keep their pitch)")
                                  .arg (groupName (g)).arg (v), 3000);
}

void MainWindow::refreshPadNotesButton()
{
    if (! padNotesButton)
        return;
    const int v = state.padShift[(size_t) state.group].load();
    padNotesButton->setText (tr ("Notes %1").arg (v > 0 ? QString ("+%1").arg (v) : QString::number (v)));
    padNotesButton->setObjectName (v != 0 ? "keys" : "");   // orange quand un decalage est actif
    padNotesButton->setChecked (false);
    padNotesButton->setCheckable (v != 0);
    padNotesButton->setChecked (v != 0);
    padNotesButton->style()->unpolish (padNotesButton);
    padNotesButton->style()->polish (padNotesButton);
}

void MainWindow::shiftPad (int pad)
{
    // Shift + pad, comme la serigraphie de la Maschine (et le pilote) :
    // 1/3 Undo, 2/4 Redo, 5 Quantize, 6 Quantize 50 %, 7/8 Nudge, 9 Clear, 11 Copy, 12 Paste,
    // 13/14 demi-ton, 15/16 octave. Cible : la selection, sinon la case du curseur ;
    // 2e appui rapide : toute la piste du curseur.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool twice = pad == lastShiftPad && now - lastShiftPadMs < 500;
    lastShiftPad = pad;
    lastShiftPadMs = now;
    if (pad == 5 || pad == 6)                         // 03/12 : Quantize 100 % / 50 % : la selection de la
    {                                                 // vue de notes a l'ecran, sinon toute la piste
        quantize (pad == 5 ? 1.0 : 0.5);
        return;
    }
    if (pad == 1 || pad == 3 || pad == 2 || pad == 4)
    {
        undo (pad == 2 || pad == 4);
        toast (pad == 2 || pad == 4 ? "REDO" : "UNDO");
        return;
    }
    if (pad == 10)
    {
        toast ("CLEAR AUTO : no automation yet");
        return;
    }
    if (padKeyboard && pad >= 13)
    {
        // KEYBOARD / CHORDS (comme le pilote) : 13 / 14 = tonalite -/+ 1 demi-ton, 15 / 16 = octave -/+.
        // Les notes et accords des pads sont recalcules (C -> C# : l'accord de base devient C#...).
        if (pad <= 14)
        {
            const int root = ((keySettings.root + (pad == 13 ? -1 : 1)) % 12 + 12) % 12;
            if (rootCombo)
                rootCombo->setCurrentIndex (root);   // met a jour l'onglet Keyboard, enregistre, recalcule
            else
            {
                keySettings.root = root;
                if (saveKeySettings)
                    saveKeySettings();
            }
            static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            toast (QString ("ROOT %1").arg (names[root]));
        }
        else
        {
            const int octave = qBound (0, state.octave + (pad == 15 ? -1 : 1), 7);
            if (octaveSpin)
                octaveSpin->setValue (octave);
            else
                setOctave (octave);
            refreshAll();
            toast (QString ("OCTAVE %1").arg (octave));
        }
        refreshMaschine();
        return;
    }
    showLeftTab (1);
    const seq::Pattern p = sequencer.pattern (state.group);
    QList<QPoint> targets = patternView->selection();
    if (twice || targets.isEmpty())
    {
        targets.clear();
        const int t = patternView->selectedTrack();
        if (twice)
        {
            for (int r = 0; r < p.length; ++r)
                if (! p.rows[(size_t) r][(size_t) t].empty())
                    targets << QPoint (t, r);
        }
        else
            targets << QPoint (t, patternView->selectedRow());
    }
    const QString scope = twice ? " (track)" : "";
    switch (pad)
    {
        case 5: case 6:                               // Quantize (03/12 : comme le menu Edit, dans la vue a l'ecran)
            break;                                    // (traite plus haut)
        case 7: case 8:
            moveCells (targets, pad == 7 ? -1 : 1, 0, false);
            toast ((pad == 7 ? "NUDGE <" : "NUDGE >") + scope);
            break;
        case 9:
            remember (state.group);
            for (const QPoint& c : targets)
                sequencer.setCell (state.group, c.y(), c.x(), {});
            patternView->clearSelection();
            toast ("CLEAR" + scope);
            break;
        case 11:
        {
            // V6d : sur les pads ou les groupes, un 2e appui rapide copie aussi les effets
            const bool withFx = twice && (lastArea == Area::Pads || lastArea == Area::Groups);
            patternView->setSelection (targets);
            copySelection (false, withFx);
            toast (withFx ? QString ("COPY + FX") : "COPY" + scope);
            break;
        }
        case 12:
            paste();
            toast ("PASTE");
            break;
        case 13: case 14: case 15: case 16:           // demi-ton / octave, accord compris
        {
            const int step = pad == 13 ? -1 : pad == 14 ? 1 : pad == 15 ? -12 : 12;
            remember (state.group);
            for (const QPoint& c : targets)
            {
                seq::Cell cell = p.rows[(size_t) c.y()][(size_t) c.x()];
                if (cell.empty())
                    continue;
                QList<int> notes = PianoRollView::notesOf (cell);
                bool fits = true;
                for (int& n : notes)
                    fits &= (n += step) >= 0 && n <= 127;
                if (fits)
                    sequencer.setCell (state.group, c.y(), c.x(), PianoRollView::withNotes (cell, notes));
            }
            toast (QString ("NOTE %1%2").arg (std::abs (step) == 12 ? (step > 0 ? "OCT +1" : "OCT -1")
                                                                   : (step > 0 ? "+1" : "-1")).arg (scope));
            break;
        }
        default:
            break;
    }
    patternView->update();
}

// ------------------------------------------------------------------------------- onglet Sound

QWidget* MainWindow::buildSoundTab()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto button = [] (const QString& text, const QString& tip)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        return b;
    };
    // Titre et ecoute
    auto* head = new QHBoxLayout;
    soundUi.title = new QLabel;
    soundUi.title->setObjectName ("section");
    soundUi.title->setToolTip (tr ("Double-click: rename the sound"));   // V6r
    soundUi.title->installEventFilter (this);
    auto* preview = button (tr ("Hold to preview"), tr ("Plays the chosen sound while the button is held"));
    connect (preview, &QPushButton::pressed, this, [this] { playPad (state.sound, 110, true); pads->flash (state.sound, true); });
    connect (preview, &QPushButton::released, this, [this] { playPad (state.sound, 0, false); pads->flash (state.sound, false); });
    head->addWidget (soundUi.title, 1);
    head->addWidget (makePluginButton (1, false));   // V6a3 : a gauche de « Hold to preview »
    head->addWidget (preview);
    col->addLayout (head);

    auto* form = new QGridLayout;
    form->setHorizontalSpacing (10);
    int row = 0;
    auto label = [] (const QString& text)
    {
        auto* l = new QLabel (text);
        l->setObjectName ("hint");
        return l;
    };
    // Source : synthe (comme le pilote) ou sample
    soundUi.synth = new QComboBox;
    soundUi.synth->addItems ({ tr ("Default"), "Kick", "Snare", "Closed HH", "Open HH", "Tone", tr ("None (empty)") });
    soundUi.synth->setFocusPolicy (Qt::ClickFocus);
    soundUi.synth->setToolTip (tr ("Built-in sound (used when there is no sample)"));
    connect (soundUi.synth, &QComboBox::currentIndexChanged, this, [this] (int idx)
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        state.synth[i] = idx == 0 ? -1 : idx == 6 ? 0 : idx;   // Default / Kick..Tone / None
        syncSamples();
        refreshAll();
    });
    soundUi.sample = new QLabel;
    soundUi.sample->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* load = button (tr ("Load..."), tr ("Load a sample (WAV, AIFF, FLAC, Ogg, MP3...)"));
    soundUi.removeSample = button (tr ("Remove"), tr ("Remove the sample (back to the built-in sound)"));
    connect (load, &QPushButton::clicked, this, [this] { loadSampleDialog (state.sound); });
    connect (soundUi.removeSample, &QPushButton::clicked, this, [this] { setPadSample (state.group, state.sound, {}); });
    auto* source = new QHBoxLayout;
    source->addWidget (soundUi.synth);
    source->addWidget (soundUi.sample, 1);
    source->addWidget (load);
    source->addWidget (soundUi.removeSample);
    form->addWidget (label (tr ("Source")), row, 0);
    form->addLayout (source, row++, 1, 1, 2);

    // Lecture : One-shot / Gate / Loop, boucle, release
    soundUi.mode = new QComboBox;
    soundUi.mode->addItems ({ tr ("One-shot"), tr ("Gate"), tr ("Loop"), tr ("Loop SP"),
                              tr ("Audio"), tr ("Audio SP") });
    soundUi.mode->setItemData (3, tr ("Like a SP-404: press = the loop plays on, press again = stop"), Qt::ToolTipRole);
    soundUi.mode->setItemData (4, tr ("Long file played whole, up to 10 minutes (a track, a stem)"), Qt::ToolTipRole);
    soundUi.mode->setItemData (5, tr ("Long file: press = it plays on, press again = stop"), Qt::ToolTipRole);
    soundUi.mode->setFocusPolicy (Qt::ClickFocus);
    connect (soundUi.mode, &QComboBox::currentIndexChanged, this, [this] (int m)
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        if (m >= session::State::Loop && state.samples[i].isEmpty())
            m = session::State::Gate;                // boucle : samples seulement
        state.playMode[i] = m;
        syncSamples();
        refreshAll();
        refreshSpLoops();
    });
    soundUi.editLoop = button (tr ("Edit Loop..."), tr ("Loop start and end, on the waveform"));
    reverseBox = new QCheckBox (tr ("Reverse"));
    reverseBox->setFocusPolicy (Qt::NoFocus);
    reverseBox->setToolTip (tr ("Play the sample backwards"));
    connect (reverseBox, &QCheckBox::toggled, this, [this] (bool on)
    {
        state.soundReverse[(size_t) state.index (state.group, state.sound)] = on;
        syncSamples();
    });
    connect (soundUi.editLoop, &QPushButton::clicked, this, [this] { editLoop (state.sound); });
    soundUi.release = new QSpinBox;
    soundUi.release->setRange (5, 5000);
    soundUi.release->setSuffix (" ms");
    soundUi.release->setFocusPolicy (Qt::ClickFocus);
    soundUi.release->setToolTip (tr ("Fade-out after the release (Gate and Loop)"));
    connect (soundUi.release, &QSpinBox::valueChanged, this, [this] (int ms)
    {
        state.releaseMs[(size_t) state.index (state.group, state.sound)] = ms;
    });
    connect (soundUi.release, &QSpinBox::editingFinished, soundUi.release, [this] { soundUi.release->clearFocus(); });
    auto* play = new QHBoxLayout;
    play->addWidget (soundUi.mode);
    play->addWidget (soundUi.editLoop);
    play->addWidget (reverseBox);
    play->addSpacing (10);
    play->addWidget (label (tr ("Release")));
    play->addWidget (soundUi.release);
    play->addSpacing (10);
    // Polyphonie (comme Polyphony de Maschine) : le meme son joue plusieurs fois en meme temps
    polyBox = new QSpinBox;
    polyBox->setRange (1, 16);
    polyBox->setFocusPolicy (Qt::ClickFocus);
    polyBox->setToolTip (tr ("Polyphony: notes of this sound at the same time (1 = mono: a new note stops the previous one)"));
    connect (polyBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        state.soundPoly[(size_t) state.index (state.group, state.sound)] = v;
    });
    connect (polyBox, &QSpinBox::editingFinished, polyBox, [this] { polyBox->clearFocus(); });
    play->addWidget (label (tr ("Polyphony")));
    play->addWidget (polyBox);
    play->addStretch();
    form->addWidget (label (tr ("Play")), row, 0);
    form->addLayout (play, row++, 1, 1, 2);

    // Volume, Pan, Pitch, Cutoff (encodeurs 1 a 4 de la Maschine)
    const QStringList names { tr ("Volume"), tr ("Pan"), tr ("Pitch"), tr ("Cutoff") };
    for (int k = 0; k < 4; ++k)
    {
        auto* slider = new QSlider (Qt::Horizontal);
        slider->setRange (k == 2 ? 40 : 0, k == 2 ? 88 : 127);   // pitch : +/- 24 demi-tons
        slider->setFocusPolicy (Qt::NoFocus);
        auto* value = new QLabel;
        value->setMinimumWidth (56);
        soundUi.sliders[(size_t) k] = slider;
        soundUi.values[(size_t) k] = value;
        form->addWidget (label (names[k] + QString ("  (%1)").arg (k + 1)), row, 0);
        form->addWidget (slider, row, 1);
        form->addWidget (value, row++, 2);
        connect (slider, &QSlider::valueChanged, this, [this, k] (int v)
        {
            const size_t i = (size_t) state.index (state.group, state.sound);
            auto& target = k == 0 ? state.soundVolume[i] : k == 1 ? state.soundPan[i] : k == 2 ? state.soundPitch[i] : state.soundCutoff[i];
            target = v;
            refreshSoundPanel();
        });
        // double-clic sur la valeur : retour au reglage d'origine
    }
    soundUi.sliders[3]->setEnabled (false);
    soundUi.sliders[3]->setToolTip (tr ("Kept in the project; the engine filter comes later"));
    form->setColumnStretch (1, 1);
    col->addLayout (form);
    auto* reset = button (tr ("Reset Volume / Pan / Pitch"), tr ("Back to 100 / center / original pitch"));
    connect (reset, &QPushButton::clicked, this, [this]
    {
        const size_t i = (size_t) state.index (state.group, state.sound);
        state.soundVolume[i] = 100;
        state.soundPan[i] = 64;
        state.soundPitch[i] = 64;
        refreshSoundPanel();
    });
    auto* foot = new QHBoxLayout;
    auto* hint = label (tr ("Maschine: PLUG-IN = this tab, knobs 1-4 = Volume, Pan, Pitch, Cutoff"));
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    foot->addWidget (hint, 1);
    foot->addWidget (reset);
    col->addLayout (foot);
    col->addStretch();
    return panel;
}

void MainWindow::refreshSoundPanel()
{
    if (! soundUi.title)
        return;
    const int g = state.group, snd = state.sound;
    const size_t i = (size_t) state.index (g, snd);
    soundUi.title->setText (tr ("SND %1 — %2   (group %3)").arg (snd, 2, 10, QChar ('0')).arg (padName (g, snd), groupTitle (state, g)));
    {
        const QSignalBlocker b (soundUi.synth);
        const int syn = state.synth[i];
        soundUi.synth->setCurrentIndex (syn < 0 ? 0 : syn == 0 ? 6 : syn);
    }
    const QString path = state.samples[i];
    soundUi.sample->setText (path.isEmpty() ? tr ("no sample") : QFileInfo (path).fileName());
    soundUi.sample->setToolTip (path);
    soundUi.removeSample->setEnabled (! path.isEmpty());
    {
        const QSignalBlocker b (soundUi.mode);
        soundUi.mode->setCurrentIndex (state.playMode[i]);
    }
    soundUi.editLoop->setEnabled (! path.isEmpty());
    {
        const QSignalBlocker b (reverseBox);
        reverseBox->setChecked (state.soundReverse[i]);
        const QSignalBlocker bp (polyBox);
        polyBox->setValue (state.poly (state.group, state.sound));
        reverseBox->setEnabled (! path.isEmpty());   // a l'envers : samples seulement
    }
    {
        const QSignalBlocker b (soundUi.release);
        soundUi.release->setValue (state.releaseMs[i]);
    }
    const std::array<int, 4> vals { state.soundVolume[i].load(), state.soundPan[i].load(),
                                    state.soundPitch[i].load(), state.soundCutoff[i].load() };
    for (int k = 0; k < 4; ++k)
    {
        const QSignalBlocker b (soundUi.sliders[(size_t) k]);
        soundUi.sliders[(size_t) k]->setValue (vals[(size_t) k]);
    }
    const int pan = vals[1] - 64, semis = std::clamp (vals[2] - 64, -24, 24);
    soundUi.values[0]->setText (QString::number (vals[0]));
    soundUi.values[1]->setText (pan == 0 ? "C" : pan < 0 ? QString ("L%1").arg (-pan) : QString ("R%1").arg (pan));
    soundUi.values[2]->setText (semis == 0 ? "0 st" : QString ("%1%2 st").arg (semis > 0 ? "+" : "").arg (semis));
    soundUi.values[3]->setText (QString::number (vals[3]));
}

void MainWindow::soundKnob (int index, int delta)
{
    // Encodeurs de la Maschine, comme le pilote : 1-4 reglages du son choisi,
    // 5 ligne du curseur, 6 note de la case, 7 velocite de la case, 8 longueur du pattern
    // (Shift + 5 : gamme, Shift + 6 : tonique, pour le clavier)
    index -= 1;                                      // la bibliotheque numerote les encodeurs de 1 a 8
    if (noteRepeat->menu && nrPage >= 1 && index >= 0 && index < 8)   // V6s : pages ARP et STEPS (son choisi)
    {
        nrStepsKnob (index, delta);
        return;
    }
    if (noteRepeat->menu && index == 0)              // V6o : menu Note Repeat : vitesse du REPEAT
    {
        nrKnob (index, delta);
        return;
    }
    if (arrangerMode && index >= 0 && index < 4)     // vue Song : entree, scene, repetitions, longueur
    {
        arrangerKnob (index, delta);
        return;
    }
    if (! arrangerMode && index >= 0 && index < 8 && multiShown())   // V6g : Multi a l'ecran : volumes des pistes
    {
        multiKnob (index, delta);
        return;
    }
    const int g = state.group, snd = state.sound;
    const size_t i = (size_t) state.index (g, snd);
    if (index < 0 || index > 7)
        return;
    if (index < 4)
    {
        static const char* names[] { "VOLUME", "PAN", "PITCH", "CUTOFF" };
        auto& target = index == 0 ? state.soundVolume[i] : index == 1 ? state.soundPan[i] : index == 2 ? state.soundPitch[i] : state.soundCutoff[i];
        target = std::clamp (target + delta, index == 2 ? 40 : 0, index == 2 ? 88 : 127);
        refreshSoundPanel();
        toast (QString ("%1  sound %2 : %3").arg (names[index]).arg (snd, 2, 10, QChar ('0')).arg (soundUi.values[(size_t) index]->text()));
        return;
    }
    if (maschineShift && (index == 4 || index == 5))
    {
        if (index == 4)
            keySettings.scale = std::clamp (std::max (0, keySettings.scale) + delta, 0, (int) music::scales().size() - 1);
        else
            keySettings.root = ((keySettings.root + delta) % 12 + 12) % 12;
        keyboardView->update();
        static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        toast (QString ("%1 %2").arg (roots[keySettings.root]).arg (music::scaleLabel (keySettings.scale)));
        return;
    }
    if (index == 4)
    {
        patternView->moveCursor (delta, 0);
        return;
    }
    if (index == 7)
    {
        lengthBox->setValue (std::clamp (lengthBox->value() + delta, 1, seq::kMaxRows));
        toast (QString ("LENGTH %1").arg (lengthBox->value()));
        return;
    }
    // 6 : note, 7 : velocite de la case du curseur (accord compris)
    const int row = patternView->selectedRow(), track = patternView->selectedTrack();
    seq::Cell c = sequencer.pattern (g).rows[(size_t) row][(size_t) track];
    if (c.empty())
        return;
    remember (g);
    if (index == 5)
    {
        QList<int> notes = PianoRollView::notesOf (c);
        for (int& n : notes)
            n = std::clamp (n + delta, 0, 127);
        c = PianoRollView::withNotes (c, notes);
        toast (QString ("NOTE %1").arg (session::noteName (c.note)));
    }
    else
    {
        c.velocity = std::clamp (c.velocity + delta, 1, 127);
        toast (QString ("VELOCITY %1").arg (c.velocity));
    }
    sequencer.setCell (g, row, track, c);
    patternView->update();
}

// ------------------------------------------------------------------------------- pads : mode KEYBOARD

int MainWindow::padNote (int pad) const
{
    // Pad 1 = la tonique de l'octave choisie ; gamme chromatique : demi-ton par demi-ton,
    // sinon les notes de la gamme (comme le mode KEYBOARD du pilote)
    const int base = 12 * (state.octave + 1) + keySettings.root;
    const std::vector<int>& steps = music::scaleSteps (keySettings.scale);
    if (keySettings.scale == 0 || steps.empty())
        return std::clamp (base + pad - 1, 0, 127);
    const int n = (int) steps.size(), k = pad - 1;
    return std::clamp (base + steps[(size_t) (k % n)] + 12 * (k / n), 0, 127);
}

void MainWindow::refreshPadModeButtons()
{
    // Chaque bouton propose le mode suivant ; meme largeur pour les deux
    if (! padModeButton || ! chordsModeButton || ! padsOnlyButton)
        return;
    padsOnlyButton->setChecked (! padKeyboard);
    padModeButton->setChecked (padKeyboard && ! padChords);
    chordsModeButton->setChecked (padChords);
}

void MainWindow::leaveChords()
{
    // V5e : on quitte le mode CHORDS (PAD MODE, KEYBOARD, ou 2e appui sur CHORDS). Le menu Chords
    // repasse sur Off — sinon le clavier de l'ecran et les touches de l'ordinateur continuaient
    // de jouer des accords. Le reglage est garde : il revient au prochain appui sur CHORDS.
    if (keySettings.chordMode == 0)
        return;
    QSettings().setValue ("keys/lastChordMode", keySettings.chordMode);
    keySettings.chordMode = 0;
    if (saveKeySettings)
        saveKeySettings();                           // etiquette du menu, clavier, pads
}

void MainWindow::setPadChords (bool on)
{
    if (! on)
        leaveChords();
    if (on && keySettings.chordMode == 0)
    {
        // Pas d'accord choisi : le dernier reglage d'accords, sinon Harmonizer « Oct +1 »
        QSettings s;
        const int last = s.value ("keys/lastChordMode", 0).toInt();
        if (last >= 1 && last <= 4 && ! (last == 3 && music::customChords().empty()))
            keySettings.chordMode = last;
        else
        {
            keySettings.chordMode = 1;
            for (int i = 0; i < (int) music::harmonies().size(); ++i)
                if (QString (music::harmonies()[(size_t) i].name) == "Oct +1")
                    keySettings.harmony = i;
        }
        if (saveKeySettings)
            saveKeySettings();
    }
    padChords = on;
    padKeyboard = on;                                // lot 7 : le son choisi reste choisi
    refreshPadModeButtons();
    refreshAll();
    refreshMaschine();
    toast (on ? QString ("CHORDS : %1").arg (music::chordLabel (keySettings)) : QString ("PAD MODE"));
}

int MainWindow::padChordKey (int pad) const
{
    // Chord Set : les 12 accords sur les pads 1-12 (touches C a B de l'octave) ;
    // Harmonizer et Custom : un accord sur chaque note de la gamme (comme les notes du mode KEYBOARD)
    if (keySettings.chordMode == 2 || keySettings.chordMode == 4)   // Chord Set et User : pads 1-12
        return pad <= 12 ? std::clamp (12 * (state.octave + 1) + keySettings.root + pad - 1, 1, 127) : -1;
    return padNote (pad);
}

namespace {
// Nom d'accord ecrit en C (« Am/E ») transpose de `shift` demi-tons (« Bm/F# » pour D)
QString transposeChordName (const QString& name, int shift)
{
    static const QStringList sharps { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const QStringList flats { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    auto note = [&] (const QString& s, int& used)
    {
        static const QString letters = "C D EF G A B";
        used = 0;
        if (s.isEmpty() || letters.indexOf (s[0]) < 0 || s[0] == ' ')
            return QString();
        int pc = (int) letters.indexOf (s[0]);
        used = 1;
        bool flat = false;
        if (s.size() > 1 && (s[1] == '#' || s[1] == 'b'))
        {
            flat = s[1] == 'b';
            pc += flat ? -1 : 1;
            used = 2;
        }
        pc = ((pc + shift) % 12 + 12) % 12;
        return (flat ? flats : sharps)[pc];
    };
    if (shift % 12 == 0)
        return name;
    int used = 0;
    const QString root = note (name, used);
    if (root.isEmpty())
        return name;
    QString out = root + name.mid (used);
    const int slash = (int) out.lastIndexOf ('/');
    if (slash > 0)
    {
        int bassUsed = 0;
        const QString bass = note (out.mid (slash + 1), bassUsed);
        if (! bass.isEmpty())
            out = out.left (slash + 1) + bass + out.mid (slash + 1 + bassUsed);
    }
    return out;
}
}

QString MainWindow::padChordLabel (int pad) const
{
    const int key = padChordKey (pad);
    if (key < 1)
        return {};
    if (keySettings.chordMode == 2)                  // Chord Set : le nom du jeu d'accords, dans la tonalite
    {
        const auto& set = music::chordSets()[(size_t) std::clamp (keySettings.chordSet, 0, (int) music::chordSets().size() - 1)];
        return transposeChordName (set.chords[(size_t) pad - 1].name, keySettings.root);
    }
    const QList<int> notes = music::chordFor (key, keySettings);
    if (keySettings.chordMode == 4 && notes.isEmpty())
        return QStringLiteral ("-");                 // User : case vide
    if (keySettings.chordMode == 1)                  // Oct +1... : la note et l'octave ajoutee
    {
        const auto& h = music::harmonies()[(size_t) std::clamp (keySettings.harmony, 0, (int) music::harmonies().size() - 1)];
        if (h.degrees.empty())
            return session::noteName (notes.isEmpty() ? key : notes.first()) + " " + QString (h.name).remove (' ');
    }
    const QString name = music::chordName (notes);
    if (name.isEmpty() || name.contains (' '))       // accord sans nom connu : sa note et son nombre de notes
        return session::noteName (notes.isEmpty() ? key : *std::min_element (notes.begin(), notes.end()))
               + QString (" (%1)").arg (notes.size());
    return name;
}

QString MainWindow::padLabel (int pad) const
{
    if (padChords)
        return padChordLabel (pad);
    if (padKeyboard)
        return session::noteName (padNote (pad));
    return padName (state.group, pad);
}

void MainWindow::setPadKeyboard (bool on)
{
    if (padChords)                                   // V5e : PAD MODE / KEYBOARD coupent les accords
        leaveChords();
    padKeyboard = on;
    padChords = false;                               // lot 7 : le son choisi reste choisi (meme une batterie de synthese)
    refreshPadModeButtons();
    refreshAll();
    refreshMaschine();
    toast (on ? QString ("KEYBOARD : sound %1 %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (state.group, state.sound))
              : QString ("PAD MODE"));
}

// ------------------------------------------------------------------------------- About

void MainWindow::showAbout()
{
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("About Fuzzy John DAW Pulses"));
    auto* col = new QVBoxLayout (&dialog);
    col->setSpacing (10);
    auto* logo = new QLabel;
    logo->setAlignment (Qt::AlignCenter);
#ifdef FUZZY_HAS_LOGO
    logo->setPixmap (QPixmap (":/logo.png").scaled (220, 220, Qt::KeepAspectRatio, Qt::SmoothTransformation));
#else
    logo->setText (QString ("<span style='font-size:28px; font-weight:bold; color:%1'>FUZZY JOHN</span>"
                            "<span style='font-size:28px; color:%1'> DAW Pulses</span>").arg (css (kAccent)));
#endif
    col->addWidget (logo);
    auto* text = new QLabel (tr ("<p align='center'><b>Fuzzy John DAW Pulses</b><br>Version %1</p>"
                                 "<p align='center'>Fuzzy Turtle Software<br>Free software, GPLv3 license</p>"
                                 "<p align='center' style='color:#8a8a92'>Qt %2 &middot; JUCE engine &middot; Maschine MK3 / Maschine+</p>")
                                 .arg (QString (FUZZY_VERSION), qVersion()));
    text->setTextFormat (Qt::RichText);
    col->addWidget (text);
    // Contact : l'adresse a lire (selectionnable a la souris ; pas de lien mailto)
    const QString address = "fuzzyturtlesoftware@gmail.com";
    auto* contact = new QLabel (tr ("<p align='center'>Contact<br><b>%1</b></p>").arg (address));
    contact->setTextFormat (Qt::RichText);
    contact->setTextInteractionFlags (Qt::TextSelectableByMouse);
    col->addWidget (contact);
    auto* github = new QLabel (QString ("<p align='center'>Source code<br><a style='color:%1' href='https://github.com/harrytuttle21/fuzzy-turtle'>"
                                        "github.com/harrytuttle21/fuzzy-turtle</a></p>").arg (css (kAccent)));
    github->setTextFormat (Qt::RichText);
    github->setOpenExternalLinks (true);             // clic : le navigateur s'ouvre
    col->addWidget (github);
    auto* close = new QPushButton (tr ("Close"));
    connect (close, &QPushButton::clicked, &dialog, &QDialog::accept);
    col->addWidget (close);
    dialog.exec();
}

void MainWindow::transposePattern (int step)
{
    // Demi-tons ou octaves, accords compris ; la selection, sinon la case du curseur
    const seq::Pattern p = sequencer.pattern (state.group);
    QList<QPoint> targets = patternView->selection();
    if (targets.isEmpty())
        targets << QPoint (patternView->selectedTrack(), patternView->selectedRow());
    remember (state.group);
    int moved = 0;
    for (const QPoint& c : targets)
    {
        seq::Cell cell = p.rows[(size_t) c.y()][(size_t) c.x()];
        if (cell.empty())
            continue;
        QList<int> notes = PianoRollView::notesOf (cell);
        bool fits = true;
        for (int& n : notes)
            fits &= (n += step) >= 0 && n <= 127;
        if (fits)
        {
            sequencer.setCell (state.group, c.y(), c.x(), PianoRollView::withNotes (cell, notes));
            ++moved;
        }
    }
    patternView->update();
    toast (QString ("%1 %2%3 : %4 note(s)").arg (std::abs (step) == 12 ? "OCT" : "SEMI").arg (step > 0 ? "+" : "-")
               .arg (std::abs (step) == 12 ? 1 : std::abs (step)).arg (moved));
}

// lot 4 (08/12) : cadenas du Piano Roll (Roll, Steps, Track, et pads en mode STEP de la Maschine)
void MainWindow::setRollLock (bool open)
{
    if (rollEditButton && rollEditButton->isChecked() != open)
    {
        rollEditButton->setChecked (open);           // repasse ici par toggled
        return;
    }
    if (rollEditButton)
    {
        QPixmap pm (28, 28);                         // le cadenas, dessine (pas de police d'emoji)
        pm.fill (Qt::transparent);
        QPainter g (&pm);
        g.setRenderHint (QPainter::Antialiasing);
        const QColor c = open ? QColor (20, 20, 24) : QColor (225, 228, 236);
        g.setPen (QPen (c, 3, Qt::SolidLine, Qt::RoundCap));
        g.setBrush (Qt::NoBrush);
        if (open)                                    // anse ouverte : decalee a droite
        {
            g.drawArc (QRectF (13, 2, 12, 14), 0, 180 * 16);
            g.drawLine (QPointF (25, 9), QPointF (25, 12));
        }
        else
        {
            g.drawArc (QRectF (8, 3, 12, 14), 0, 180 * 16);
            g.drawLine (QPointF (8, 10), QPointF (8, 14));
            g.drawLine (QPointF (20, 10), QPointF (20, 14));
        }
        g.setPen (Qt::NoPen);
        g.setBrush (c);
        g.drawRoundedRect (QRectF (4, 13, 20, 13), 3, 3);
        g.end();
        rollEditButton->setIcon (QIcon (pm));        // le texte reste « Edit » (la barre ne bouge pas)
    }
    if (pianoRoll)
    {
        pianoRoll->setEditMode (open);
        pianoRoll->setLocked (! open);
    }
    if (stepView)
    {
        stepView->setEditMode (open);
        stepView->setLocked (! open);
    }
    if (rollTracker)
        rollTracker->setEditMode (open);
    QSettings().setValue ("roll/edit", open);
    QTimer::singleShot (0, this, [this] { refreshMaschine(); });   // lot 4 : mode STEP de la Maschine
}

bool MainWindow::rollLocked() const
{
    return rollEditButton && ! rollEditButton->isChecked();
}

bool MainWindow::refuseRollLocked()
{
    if (! rollLocked())
        return false;
    toast ("PIANO ROLL LOCKED");
    statusBar()->showMessage (tr ("Piano Roll locked: open the lock (Edit) to change notes"), 2500);
    return true;
}

void MainWindow::transposeRoll (int step)
{
    if (refuseRollLocked())                          // lot 4
        return;
    showLeftTab (2);
    if (rollStack && rollStack->currentIndex() != 0)   // Steps / Tracker : selection, sinon la case
    {
        transposePattern (step);
        return;
    }
    const int n = pianoRoll->transpose (step);
    toast (n ? QString ("%1 %2 : %3 note(s)").arg (std::abs (step) == 12 ? "OCT" : "SEMI").arg (step > 0 ? "+" : "-").arg (n)
             : QString ("Select notes first"));
}

// ------------------------------------------------------------ copier / deplacer sons et groupes

// V6d : la chaine d'effets d'un son ou d'un groupe, pour la copier avec lui.
MainWindow::FxChainCopy MainWindow::takeChain (int chain) const
{
    FxChainCopy c;
    if (chain < 0 || chain >= session::State::kFxChains)
        return c;
    c.valid = true;
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        c.path[(size_t) k] = state.fxPath[(size_t) chain][(size_t) k];
        c.bypass[(size_t) k] = state.fxBypass[(size_t) chain][(size_t) k];
    }
    c.off = state.fxChainOff[(size_t) chain];
    return c;
}

// ownFiles : chaque effet recoit son propre fichier (copie) ; sinon il garde le sien (deplacement)
void MainWindow::putChain (int chain, const FxChainCopy& c, bool ownFiles)
{
    if (! c.valid || chain < 0 || chain >= session::State::kFxChains)
        return;
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        state.fxPath[(size_t) chain][(size_t) k] = ownFiles ? plugins::copySound (c.path[(size_t) k])
                                                            : c.path[(size_t) k];
        state.fxBypass[(size_t) chain][(size_t) k] = c.bypass[(size_t) k];
    }
    state.fxChainOff[(size_t) chain] = c.off;
}

// Comme pour les instruments : l'etat du moment de chaque effet est ecrit dans son fichier
// avant qu'on le copie, sinon la copie repartirait des reglages du dernier enregistrement.
void MainWindow::refreshFxFiles (const std::vector<int>& chains)
{
    if (! engine->running())
        return;
    QSet<QString> waiting;
    for (int c : chains)
    {
        if (c < 0 || c >= session::State::kFxChains)
            continue;
        for (int k = 0; k < session::State::kFxSlots; ++k)
        {
            const QString& path = state.fxPath[(size_t) c][(size_t) k];
            if (path.isEmpty() || sentFx[(size_t) c][(size_t) k].isEmpty() || waiting.contains (path))
                continue;                            // vide, ou pas charge dans le moteur
            waiting.insert (path);
            engine->saveFx (c, k, path);
        }
    }
    if (waiting.isEmpty())
        return;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::fxSaved, &loop, [&] (int, int, const QString& file, bool)
    {
        waiting.remove (file);
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (2000);
    loop.exec();
    disconnect (conn);
}

// V6c : les reglages d'un plugin (preset choisi, boutons tournes) vivent dans le plugin charge
// en memoire ; son fichier .fzplugin n'est reecrit qu'a l'enregistrement du projet. Avant de
// deplacer ou copier un son, on demande donc au moteur d'ecrire son etat du moment dans son
// propre fichier : le pad d'arrivee repart alors des bons reglages.
void MainWindow::refreshPluginFiles (const std::vector<std::pair<int, int>>& pads)
{
    if (! engine->running())
        return;
    QSet<QString> waiting;
    for (const auto& [g, p] : pads)
    {
        if (g < 0 || g >= kGroups || p < 1 || p > 16)
            continue;
        const QString& path = state.samples[(size_t) session::State::index (g, p)];
        if (plugins::isPluginSound (path) && ! waiting.contains (path))
        {
            waiting.insert (path);
            engine->savePlugin (g, p, path);
        }
    }
    if (waiting.isEmpty())
        return;                                      // aucun plugin la-dedans : rien a attendre
    QEventLoop loop;                                 // comme a l'enregistrement du projet
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto conn = connect (engine, &EngineLink::pluginSaved, &loop, [&] (int, int, const QString& file, bool)
    {
        waiting.remove (file);
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (2000);                            // le moteur ne repond pas : on continue sans
    loop.exec();
    disconnect (conn);
}

MainWindow::SoundCopy MainWindow::withOwnPlugin (SoundCopy s) const
{
    s.sample = plugins::copySound (s.sample);        // un plugin copie recoit son propre fichier
    return s;
}

MainWindow::SoundCopy MainWindow::takeSound (int g, int p) const
{
    const size_t i = (size_t) state.index (g, p);
    SoundCopy s;
    s.valid = true;
    s.sample = state.samples[i];
    s.mode = state.playMode[i];
    s.release = state.releaseMs[i];
    // le synthe « du pad » depend du pad et du groupe : on garde le synthe reel
    s.synth = state.effSynth (g, p);
    s.volume = state.soundVolume[i];
    s.pan = state.soundPan[i];
    s.pitch = state.soundPitch[i];
    s.cutoff = state.soundCutoff[i];
    s.loopStart = state.loopStart[i];
    s.loopEnd = state.loopEnd[i];
    s.reverse = state.soundReverse[i];
    s.poly = state.poly (g, p);
    for (size_t w = 0; w < 4; ++w)
    {
        s.links[w] = state.linkMask[i][w];
        s.cuts[w] = state.cutMask[i][w];
    }
    s.label = state.soundLabel[i];                   // V6r
    s.arp = state.soundArp[i];                       // V6s
    return s;
}

void MainWindow::putSound (int g, int p, const SoundCopy& s)
{
    const size_t i = (size_t) state.index (g, p);
    state.samples[i] = s.sample;
    state.playMode[i] = s.mode;
    state.releaseMs[i] = s.release;
    // meme synthe que le pad par defaut : on garde « -1 » (comme le pilote)
    const int padDefault = g >= 8 ? 0 : session::State::defaultSynth (p);
    state.synth[i] = s.synth == padDefault ? -1 : s.synth;
    state.soundVolume[i] = s.volume;
    state.soundPan[i] = s.pan;
    state.soundPitch[i] = s.pitch;
    state.soundCutoff[i] = s.cutoff;
    state.loopStart[i] = s.loopStart;
    state.loopEnd[i] = s.loopEnd;
    state.soundReverse[i] = s.reverse;
    state.soundPoly[i] = s.poly;
    for (size_t w = 0; w < 4; ++w)
    {
        state.linkMask[i][w] = s.links[w];
        state.cutMask[i][w] = s.cuts[w];
    }
    state.soundLabel[i] = s.label;                   // V6r
    state.soundArp[i] = s.arp;                       // V6s : l'Arp suit le son
    noteRepeat->setArp ((int) i, s.arp);
}

void MainWindow::remapSoundRefs (int from, int to, bool swap)
{
    // Un son deplace (ou echange) : les liens et coupures des autres sons le suivent
    for (int i = 0; i < kGroups * 16; ++i)
        for (auto* m : { &state.linkMask[(size_t) i], &state.cutMask[(size_t) i] })
        {
            const bool a = session::State::hasBit (*m, from), b = session::State::hasBit (*m, to);
            session::State::setBit (*m, to, a);      // deplacer : l'ancien son de la destination disparait
            session::State::setBit (*m, from, swap && b);
        }
}

void MainWindow::emptySound (int g, int p)
{
    const size_t i = (size_t) state.index (g, p);
    state.samples[i].clear();
    state.synth[i] = g >= 8 ? -1 : 0;                // A2-H2 : vide par defaut ; A-H : « None »
    state.playMode[i] = session::State::defaultMode (p);
    state.loopStart[i] = 0.0f;
    state.loopEnd[i] = 1.0f;
    state.releaseMs[i] = 150;
    state.resetSoundSettings (i);
    noteRepeat->setArp ((int) i, {});                 // V6s : plus d'Arp
    session::State::clearMask (state.linkMask[i]);   // ni liens ni coupures
    session::State::clearMask (state.cutMask[i]);
}

bool MainWindow::soundIsEmpty (int g, int p) const
{
    return state.samples[(size_t) state.index (g, p)].isEmpty() && state.effSynth (g, p) == 0;
}

void MainWindow::transferSound (int fg, int fp, int tg, int tp, Transfer how)
{
    if (fg == tg && fp == tp)
        return;
    rememberSounds ({ { fg, fp }, { tg, tp } }, {}, how == Transfer::Copy ? "Copy sound" : how == Transfer::Move ? "Move sound" : "Swap sounds");
    refreshPluginFiles ({ { fg, fp }, { tg, tp } });  // V6c : les reglages des plugins suivent
    const SoundCopy from = retuned (takeSound (fg, fp), fp, tp), to = retuned (takeSound (tg, tp), tp, fp);   // V6q : meme hauteur
    putSound (tg, tp, how == Transfer::Copy ? withOwnPlugin (from) : from);
    if (how == Transfer::Move)
        emptySound (fg, fp);
    else if (how == Transfer::Swap)
        putSound (fg, fp, to);
    if (how != Transfer::Copy)                       // les liens des autres sons suivent
        remapSoundRefs (state.index (fg, fp), state.index (tg, tp), how == Transfer::Swap);
    syncSamples();
    refreshAll();
    const QString a = QString ("%1 %2").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0'));
    const QString b = QString ("%1 %2").arg (groupName (tg)).arg (tp, 2, 10, QChar ('0'));
    toast (QString ("%1 %2 %3 %4").arg (how == Transfer::Copy ? "COPY" : how == Transfer::Move ? "MOVE" : "SWAP")
               .arg (a).arg (how == Transfer::Swap ? "<>" : ">").arg (b));
}

void MainWindow::transferGroup (int from, int to, Transfer how)
{
    // Tout le groupe : ses 16 sons, tous ses patterns, son volume (mute / solo non)
    if (from == to || from < 0 || to < 0)
        return;
    std::array<SoundCopy, 16> a, b;
    {
        std::vector<std::pair<int, int>> pads;        // V6c : les reglages des plugins suivent
        for (int p = 1; p <= 16; ++p)
        {
            pads.push_back ({ from, p });
            pads.push_back ({ to, p });
        }
        refreshPluginFiles (pads);
    }
    for (int p = 1; p <= 16; ++p)
    {
        a[(size_t) p - 1] = takeSound (from, p);
        b[(size_t) p - 1] = takeSound (to, p);
    }
    const seq::GroupPatterns pa = sequencer.groupPatterns (from), pb = sequencer.groupPatterns (to);   // tous les patterns
    const int va = state.groupVolume[(size_t) from], vb = state.groupVolume[(size_t) to];
    const QString la = state.groupLabel[(size_t) from], lb = state.groupLabel[(size_t) to];   // noms des groupes
    rememberSounds ({}, how == Transfer::Copy ? std::vector<int> { to } : std::vector<int> { from, to },
                    how == Transfer::Copy ? "Copy group" : how == Transfer::Move ? "Move group" : "Swap groups");
    for (int p = 1; p <= 16; ++p)
        putSound (to, p, how == Transfer::Copy ? withOwnPlugin (a[(size_t) p - 1]) : a[(size_t) p - 1]);
    sequencer.setGroupPatterns (to, pa);
    state.groupVolume[(size_t) to] = va;
    state.groupLabel[(size_t) to] = la;
    if (how != Transfer::Copy)
    {
        for (int p = 1; p <= 16; ++p)
            how == Transfer::Swap ? putSound (from, p, b[(size_t) p - 1]) : emptySound (from, p);
        if (how == Transfer::Swap)
            sequencer.setGroupPatterns (from, pb);
        else
            sequencer.clearGroupPatterns (from, sequencer.patternLength (from));
        state.groupVolume[(size_t) from] = how == Transfer::Swap ? vb : 100;
        state.groupLabel[(size_t) from] = how == Transfer::Swap ? lb : QString();
    }
    // Liens et coupures : un son du groupe copie qui visait son propre groupe vise le nouveau
    // (B1 joue B5, comme A1 jouait A5) ; deplacer / echanger : ceux des autres sons suivent
    auto inGroup = [this] (int g, int src, int dst)
    {
        for (int p = 1; p <= 16; ++p)
            for (auto* m : { &state.linkMask[(size_t) state.index (g, p)], &state.cutMask[(size_t) state.index (g, p)] })
            {
                std::array<bool, 16> bits {};
                for (int k = 0; k < 16; ++k)
                    bits[(size_t) k] = session::State::hasBit (*m, src * 16 + k);
                for (int k = 0; k < 16; ++k)
                {
                    session::State::setBit (*m, src * 16 + k, false);
                    if (bits[(size_t) k])
                        session::State::setBit (*m, dst * 16 + k, true);
                }
            }
    };
    if (how == Transfer::Swap)
    {
        for (int k = 0; k < 16; ++k)
            remapSoundRefs (from * 16 + k, to * 16 + k, true);
    }
    else
    {
        if (how == Transfer::Move)
            for (int k = 0; k < 16; ++k)
                remapSoundRefs (from * 16 + k, to * 16 + k, false);
        else
            inGroup (to, from, to);
    }
    syncSamples();
    refreshAll();
    showPatternState();
    toast (QString ("%1 GROUP %2 > %3").arg (how == Transfer::Copy ? "COPY" : how == Transfer::Move ? "MOVE" : "SWAP")
               .arg (groupName (from)).arg (groupName (to)));
}

bool MainWindow::confirmGroup (int from, int to, Transfer how)
{
    QMessageBox box (QMessageBox::Question, tr ("Group %1 > %2").arg (groupName (from)).arg (groupName (to)),
                     tr ("%1 group %2 to group %3?\nIts 16 sounds, all its patterns and its volume replace those of group %3.%4")
                         .arg (how == Transfer::Move ? tr ("Move") : tr ("Copy"))
                         .arg (groupName (from)).arg (groupName (to))
                         .arg (how == Transfer::Move ? tr ("\nGroup %1 becomes empty.").arg (groupName (from)) : QString()),
                     QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setDefaultButton (QMessageBox::Cancel);
    return box.exec() == QMessageBox::Yes;
}

void MainWindow::soundDropMenu (int fg, int fp, int tp, const QPoint& at)
{
    if (padKeyboard)                                 // Keyboard / Chords : les pads ne deplacent pas les sons
    {
        if (padChords && keySettings.chordMode == 4 && fg == state.group)
            chordDropMenu (fp, tp, at);              // set User : ranger les accords
        else
            toast (padChords ? "Chords mode: sounds don't move (User sets: drag = chords)" : "Keyboard mode: sounds don't move");
        return;
    }
    // Pad lache sur un autre pad : Copy / Move / Swap (le menu sert de confirmation)
    const int tg = state.group;
    QMenu menu (this);
    const QString from = QString ("%1 %2 (%3)").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0')).arg (padName (fg, fp));
    const QString to = QString ("%1 %2").arg (groupName (tg)).arg (tp, 2, 10, QChar ('0'));
    auto* title = menu.addAction (from + "  >  " + to + (soundIsEmpty (tg, tp) ? QString() : tr ("  (replaces %1)").arg (padName (tg, tp))));
    title->setEnabled (false);
    menu.addSeparator();
    auto* copy = menu.addAction (tr ("Copy here"));
    auto* move = menu.addAction (tr ("Move here"));
    auto* swap = menu.addAction (tr ("Swap"));
    menu.addAction (tr ("Cancel"));
    auto* picked = menu.exec (at);
    if (picked == copy || picked == move || picked == swap)
        transferSound (fg, fp, tg, tp, picked == copy ? Transfer::Copy : picked == move ? Transfer::Move : Transfer::Swap);
}

void MainWindow::groupDropped (int tg, const QMimeData* mime)
{
    if (mime->hasFormat (kGroupMime))                // groupe lache sur un groupe
    {
        const int fg = mime->data (kGroupMime).toInt();
        if (fg == tg)
            return;
        QMenu menu (this);
        auto* title = menu.addAction (tr ("Group %1  >  group %2").arg (groupName (fg)).arg (groupName (tg)));
        title->setEnabled (false);
        menu.addSeparator();
        auto* copy = menu.addAction (tr ("Copy group here..."));
        auto* move = menu.addAction (tr ("Move group here..."));
        menu.addAction (tr ("Cancel"));
        auto* picked = menu.exec (QCursor::pos());
        if ((picked == copy || picked == move) && confirmGroup (fg, tg, picked == move ? Transfer::Move : Transfer::Copy))
            transferGroup (fg, tg, picked == move ? Transfer::Move : Transfer::Copy);
        return;
    }
    const QStringList from = QString::fromLatin1 (mime->data (kSoundMime)).split (':');
    if (from.size() == 2)                            // pad lache sur un groupe : choisir le pad
        pickPadDialog (from[0].toInt(), from[1].toInt(), tg);
}

void MainWindow::pickPadDialog (int fg, int fp, int tg, bool)
{
    // Les 16 pads du groupe vise (comme la Maschine : 1 en bas a gauche) ; choisir puis Copy / Move
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("%1 %2  >  group %3").arg (groupName (fg)).arg (fp, 2, 10, QChar ('0')).arg (groupName (tg)));
    auto* col = new QVBoxLayout (&dialog);
    auto* info = new QLabel (tr ("Choose the pad of group %1 for %2:").arg (groupName (tg)).arg (padName (fg, fp)));
    col->addWidget (info);
    auto* grid = new QGridLayout;
    grid->setSpacing (6);
    const QColor c = groupColor (tg);
    int chosen = 0;
    QList<QPushButton*> buttons;
    auto* warn = new QLabel;
    warn->setObjectName ("hint");
    for (int p = 1; p <= 16; ++p)
    {
        auto* b = new QPushButton (QString ("%1\n%2").arg (p, 2, 10, QChar ('0')).arg (padName (tg, p).left (12)));
        b->setCheckable (true);
        b->setMinimumSize (92, 56);
        const bool empty = soundIsEmpty (tg, p);
        b->setStyleSheet (QString ("QPushButton { color: %1; border: 2px solid %2; background: #17171c; }"
                                   "QPushButton:checked { color: #111; background: %2; }")
                              .arg (empty ? "#777" : css (c)).arg (css (empty ? QColor (70, 70, 78) : c)));
        grid->addWidget (b, 3 - (p - 1) / 4, (p - 1) % 4);
        buttons << b;
        connect (b, &QPushButton::clicked, &dialog, [&, p]
        {
            chosen = p;
            for (int k = 0; k < 16; ++k)
                buttons[k]->setChecked (k == p - 1);
            warn->setText (soundIsEmpty (tg, p) ? tr ("Pad %1 is empty.").arg (p, 2, 10, QChar ('0'))
                                                 : tr ("Replaces %1 on pad %2.").arg (padName (tg, p)).arg (p, 2, 10, QChar ('0')));
        });
    }
    col->addLayout (grid);
    col->addWidget (warn);
    auto* box = new QDialogButtonBox;
    auto* copy = box->addButton (tr ("Copy"), QDialogButtonBox::AcceptRole);
    auto* move = box->addButton (tr ("Move"), QDialogButtonBox::AcceptRole);
    box->addButton (QDialogButtonBox::Cancel);
    copy->setEnabled (false);
    move->setEnabled (false);
    for (auto* b : buttons)
        connect (b, &QPushButton::clicked, &dialog, [&] { copy->setEnabled (! (tg == fg && chosen == fp)); move->setEnabled (copy->isEnabled()); });
    QPushButton* clicked = nullptr;
    connect (box, &QDialogButtonBox::clicked, &dialog, [&] (QAbstractButton* b)
    {
        clicked = qobject_cast<QPushButton*> (b);
        b == copy || b == move ? dialog.accept() : dialog.reject();
    });
    col->addWidget (box);
    if (dialog.exec() == QDialog::Accepted && chosen && (clicked == copy || clicked == move))
        transferSound (fg, fp, tg, chosen, clicked == copy ? Transfer::Copy : Transfer::Move);
}

// ------------------------------------------------------------ affichage : traits parasites (macOS)

// 08/12 : apres un changement de taille d'un panneau ancre : separateurs ranges, puis tout redessine
// (le panneau, son contenu et la fenetre), une seule fois au tour suivant de la boucle
void MainWindow::repaintDockSoon()
{
    if (dockRepaintQueued)
        return;
    dockRepaintQueued = true;
    QTimer::singleShot (0, this, [this]
    {
        dockRepaintQueued = false;
        fixSeparators();
        update();
        for (auto* d : findChildren<QDockWidget*> (QString(), Qt::FindDirectChildrenOnly))
            if (d->isVisible() && ! d->isFloating())
            {
                d->update();
                for (auto* w : d->findChildren<QWidget*>())
                    if (w->isVisible())
                        w->update();
            }
    });
}

void MainWindow::fixSeparators()
{
    // Sur macOS, les separateurs entre panneaux sont de petits widgets. Apres un changement de
    // disposition (onglets, vue Default), certains restent a une ancienne place, par-dessus un
    // panneau : c'est le trait fin noir. Un vrai separateur est ENTRE deux panneaux, jamais dedans.
    QList<QRect> inside;
    for (auto* d : findChildren<QDockWidget*> (QString(), Qt::FindDirectChildrenOnly))
        if (d->isVisible() && ! d->isFloating() && ! d->visibleRegion().isEmpty())
            inside << d->geometry().adjusted (3, 3, -3, -3);
    for (auto* w : findChildren<QWidget*> ("qt_qmainwindow_extended_splitter", Qt::FindDirectChildrenOnly))
    {
        bool stray = ! rect().contains (w->geometry());
        for (const QRect& r : inside)
            stray |= r.intersects (w->geometry());
        if (stray)
            w->hide();
    }
}

void MainWindow::showDisplayDiagnostics()
{
    // Pour trouver un trait parasite : ce qui est sous la souris, et les widgets tres fins
    QString text;
    if (auto* under = QApplication::widgetAt (QCursor::pos()))
    {
        text += "Under the mouse: ";
        for (QWidget* w = under; w && w != this; w = w->parentWidget())
            text += QString ("%1 '%2' > ").arg (w->metaObject()->className(), w->objectName());
        text += "\n\n";
    }
    text += "Thin widgets (6 px or less):\n";
    for (auto* w : findChildren<QWidget*>())
        if (w->isVisible() && w->width() > 0 && w->height() > 0 && (w->width() <= 6 || w->height() <= 6))
        {
            const QPoint p = w->mapTo (this, QPoint());
            text += QString ("%1 '%2'  x %3, y %4, %5 x %6  (in %7)\n").arg (w->metaObject()->className(), w->objectName())
                        .arg (p.x()).arg (p.y()).arg (w->width()).arg (w->height())
                        .arg (w->parentWidget() ? w->parentWidget()->metaObject()->className() : "-");
        }
    printf ("%s\n", qPrintable (text));
    fflush (stdout);
    QMessageBox box (QMessageBox::Information, tr ("Display diagnostics"),
                     tr ("Put the mouse on the thin line and press F12 (or fn + F12) to name it.\n"
                         "Copy this text (Show Details) and send it."), QMessageBox::Ok, this);
    box.setDetailedText (text);
    auto* hide = box.addButton (tr ("Hide thin widgets (test)"), QMessageBox::ActionRole);
    box.exec();
    if (box.clickedButton() == hide)
        for (auto* w : findChildren<QWidget*>())
            if (w->isVisible() && w->width() > 0 && w->height() > 0 && (w->width() <= 6 || w->height() <= 6)
                && ! qobject_cast<QAbstractButton*> (w))
                w->hide();
}

// ------------------------------------------------------------ copier / coller : sons et groupes

void MainWindow::copySounds (const QList<int>& list, bool cut, bool withFx, bool withNotes)
{
    soundClips.clear();
    rollClipLast = false;                            // V6q : la derniere copie est un son
    soundClipCells.clear();                          // V6q : les notes du pattern en cours, si demande
    soundClipNotes = withNotes;
    if (withNotes)
    {
        const seq::Pattern pat = sequencer.pattern (state.group);
        for (int p : list)
        {
            std::vector<seq::Cell> cells;
            for (int r = 0; r < pat.length; ++r)
                cells.push_back (pat.rows[(size_t) r][(size_t) (p - 1)]);
            soundClipCells.push_back (cells);
        }
    }
    QStringList names;
    {
        std::vector<std::pair<int, int>> pads;       // V6c : etat des plugins ecrit avant la copie
        for (int p : list)
            pads.push_back ({ state.group, p });
        refreshPluginFiles (pads);
    }
    if (withFx)                                      // V6d : idem pour les effets de chaque son
    {
        std::vector<int> chains;
        for (int p : list)
            chains.push_back (session::State::soundFxChain (state.group, p));
        refreshFxFiles (chains);
    }
    soundClipFx = withFx;
    for (int p : list)
    {
        SoundCopy s = takeSound (state.group, p);
        if (withFx)
            s.fx = takeChain (session::State::soundFxChain (state.group, p));
        soundClips.push_back ({ p, s });
        names << QString ("%1").arg (p, 2, 10, QChar ('0'));
    }
    soundClipGroup = state.group;
    soundClipCut = cut;
    toast (QString ("%1%2 %3 %4").arg (cut ? "CUT" : "COPY").arg (withFx ? " + FX" : withNotes ? " + NOTES" : "")
               .arg (groupName (state.group)).arg (names.join (" ")));
}

void MainWindow::pasteSounds (int pad)
{
    // Les sons gardent leur ecart : le 1er va sur ce pad, les autres a cote (hors 1-16 : ignores)
    if (soundClips.empty())
    {
        toast ("Nothing to paste (Copy Sound first)");
        return;
    }
    const int g = state.group, first = soundClips.front().first;
    std::vector<std::pair<int, SoundCopy>> place;
    QStringList replaced;
    std::vector<std::pair<int, int>> moves;          // V6q : pad d'origine -> pad d'arrivee (hauteur, notes)
    std::vector<size_t> clipIndex;
    for (size_t ci = 0; ci < soundClips.size(); ++ci)
    {
        const auto& [p, s] = soundClips[ci];
        const int to = pad + p - first;
        if (to < 1 || to > 16 || (g == soundClipGroup && to == p && ! soundClipCut))
            continue;
        place.push_back ({ to, retuned (s, p, to) });    // meme hauteur sur le pad d'arrivee
        moves.push_back ({ p, to });
        clipIndex.push_back (ci);
        if (! soundIsEmpty (g, to))
            replaced << QString ("%1 %2").arg (to, 2, 10, QChar ('0')).arg (padName (g, to));
    }
    const Transfer how = soundClipCut ? Transfer::Move : Transfer::Copy;
    if (place.empty() || (! replaced.isEmpty()
        && QMessageBox::question (this, tr ("Paste Sound"), tr ("%1 %2 sound(s)%3 to group %4?\nIt replaces: %5.")
                                      .arg (how == Transfer::Move ? tr ("Move") : tr ("Copy")).arg (place.size())
                                      .arg (soundClipFx ? tr (" with their effects") : QString())
                                      .arg (groupName (g)).arg (replaced.join (", "))) != QMessageBox::Yes))
        return;
    std::vector<std::pair<int, int>> touched;
    for (const auto& [to, s] : place)
        touched.push_back ({ g, to });
    if (how == Transfer::Move)
        for (const auto& [p, s] : soundClips)
            touched.push_back ({ soundClipGroup, p });
    std::vector<int> undoGroups;                     // V6q : avec les notes, les patterns aussi (un seul Cmd+Z)
    if (soundClipNotes)
    {
        undoGroups.push_back (g);
        if (how == Transfer::Move && soundClipGroup != g)
            undoGroups.push_back (soundClipGroup);
    }
    rememberSounds (touched, undoGroups, soundClipNotes ? "Paste sound with notes" : "Paste sound");
    if (how == Transfer::Move)                       // d'abord vider l'origine (les pads peuvent se chevaucher)
        for (const auto& [p, s] : soundClips)
        {
            emptySound (soundClipGroup, p);
            if (s.fx.valid)                          // V6d : deplacement, les effets quittent le depart
                putChain (session::State::soundFxChain (soundClipGroup, p), FxChainCopy { true, {}, {}, false }, false);
        }
    for (const auto& [to, s] : place)
    {
        putSound (g, to, how == Transfer::Copy ? withOwnPlugin (s) : s);
        if (s.fx.valid)                              // V6d : la chaine d'effets suit le son
            putChain (session::State::soundFxChain (g, to), s.fx, how == Transfer::Copy);
    }
    // V6q : les notes suivent (pattern en cours -> pattern en cours du groupe d'arrivee), decalees
    // de l'ecart entre les notes des deux pads : elles sonnent a la meme hauteur
    int lost = 0;
    if (soundClipNotes && soundClipCells.size() == soundClips.size())
    {
        if (how == Transfer::Move)                   // d'abord vider les notes du depart
            for (const auto& [p, s] : soundClips)
                for (int r = 0; r < sequencer.patternLength (soundClipGroup); ++r)
                    sequencer.setCell (soundClipGroup, r, p - 1, {});
        const int len = sequencer.patternLength (g);
        for (size_t k = 0; k < moves.size(); ++k)
        {
            const auto& [p, to] = moves[k];
            const auto& cells = soundClipCells[clipIndex[k]];
            const int shift = noteShift (p, to);
            for (int r = 0; r < len; ++r)
                sequencer.setCell (g, r, to - 1, {});
            for (int r = 0; r < (int) cells.size(); ++r)
            {
                seq::Cell c = cells[(size_t) r];
                if (c.empty())
                    continue;
                if (r >= len)
                {
                    ++lost;
                    continue;
                }
                c.note = std::clamp (c.note + shift, 0, 127);
                for (int& e : c.extra)
                    if (e >= 0)
                        e = std::clamp (e + shift, 0, 127);
                sequencer.setCell (g, r, to - 1, c);
            }
        }
        if (patternView)
            patternView->update();
        if (pianoRoll)
            pianoRoll->update();
    }
    if (how == Transfer::Move)
        soundClips.clear();
    syncSamples();
    if (soundClipFx)
    {
        syncFx();
        updateMixers();
    }
    refreshAll();
    toast (QString ("PASTE %1 sound(s)%2 > %3 %4").arg (place.size()).arg (soundClipNotes ? " + NOTES" : "")
               .arg (groupName (g)).arg (pad, 2, 10, QChar ('0')));
    if (lost > 0)
        statusBar()->showMessage (tr ("%n note(s) not pasted: the pattern of group %1 is shorter", "", lost).arg (groupName (g)), 6000);
}

QList<int> MainWindow::groupTargets (int g) const
{
    if (! groupChosen.contains (g))
        return { g };
    QList<int> out (groupChosen.begin(), groupChosen.end());
    std::sort (out.begin(), out.end());
    return out;
}

void MainWindow::copyGroups (const QList<int>& list, bool cut, bool withFx)
{
    groupClips.assign (list.begin(), list.end());
    groupClipCut = cut;
    groupClipFx = withFx;                            // V6d : les effets du groupe et de ses sons
    QStringList names;
    for (int g : list)
        names << groupName (g);
    toast (QString ("%1%2 GROUP %3").arg (cut ? "CUT" : "COPY").arg (withFx ? " + FX" : "").arg (names.join (" ")));
}

bool MainWindow::deleteGroups (const QList<int>& list, bool ask)
{
    // V6d1 : le groupe redevient vide : 16 sons, tous les patterns, volume, nom, effets du groupe et de ses sons
    std::vector<int> groups;
    for (int g : list)
        if (g >= 0 && g < kGroups)
            groups.push_back (g);
    std::sort (groups.begin(), groups.end());
    groups.erase (std::unique (groups.begin(), groups.end()), groups.end());
    if (groups.empty())
        return false;
    QStringList names;
    for (int g : groups)
        names << groupName (g);
    if (ask)
    {
        QMessageBox box (QMessageBox::Question, tr ("Delete Group"),
                         tr ("Delete %1 %2?\nThe 16 sounds, all the patterns, the volume, the name and the effects are removed.\n"
                             "Undo brings back the sounds and the patterns, not the effects.")
                             .arg (groups.size() > 1 ? tr ("groups") : tr ("group")).arg (names.join (", ")),
                         QMessageBox::Yes | QMessageBox::Cancel, this);
        box.setDefaultButton (QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Yes)
            return false;
    }
    rememberSounds ({}, groups, groups.size() > 1 ? "Delete groups" : "Delete group");
    const FxChainCopy none { true, {}, {}, false };
    for (int g : groups)
    {
        for (int p = 1; p <= 16; ++p)
        {
            emptySound (g, p);
            putChain (session::State::soundFxChain (g, p), none, false);
        }
        putChain (g, none, false);
        sequencer.clearGroupPatterns (g, sequencer.patternLength (g));
        state.groupVolume[(size_t) g] = 100;
        state.groupLabel[(size_t) g].clear();
        state.groupMute[(size_t) g] = false;
        state.groupSolo[(size_t) g] = false;
    }
    groupChosen.clear();
    syncFx();
    updateMixers();
    syncSamples();
    refreshAll();
    refreshMuteSolo();
    toast (QString ("DELETED GROUP %1").arg (names.join (" ")));
    return true;
}

void MainWindow::pasteGroups (int target)
{
    // Les groupes gardent leur ecart (A, C colles sur E -> E, G) ; tout est lu avant d'ecrire
    if (groupClips.empty())
    {
        toast ("Nothing to paste (Copy Group first)");
        return;
    }
    const int first = groupClips.front();
    {
        std::vector<std::pair<int, int>> pads;        // V6c : les reglages des plugins suivent
        for (int from : groupClips)
            for (int p = 1; p <= 16; ++p)
                pads.push_back ({ from, p });
        refreshPluginFiles (pads);
    }
    if (groupClipFx)                                 // V6d : etat des effets ecrit avant la copie
    {
        std::vector<int> chains;
        for (int from : groupClips)
        {
            chains.push_back (from);                 // la chaine du groupe lui-meme
            for (int p = 1; p <= 16; ++p)
                chains.push_back (session::State::soundFxChain (from, p));
        }
        refreshFxFiles (chains);
    }
    struct Save { int from, to; std::array<SoundCopy, 16> sounds; seq::GroupPatterns patterns; int volume; QString label;
                  FxChainCopy fx; };
    std::vector<Save> saves;
    QStringList what;
    for (int from : groupClips)
    {
        const int to = target + from - first;
        if (to < 0 || to >= kGroups || (to == from && ! groupClipCut))
            continue;
        Save s { from, to, {}, sequencer.groupPatterns (from), state.groupVolume[(size_t) from].load(),
                 state.groupLabel[(size_t) from], groupClipFx ? takeChain (from) : FxChainCopy {} };
        for (int p = 1; p <= 16; ++p)
        {
            s.sounds[(size_t) p - 1] = takeSound (from, p);
            if (groupClipFx)
                s.sounds[(size_t) p - 1].fx = takeChain (session::State::soundFxChain (from, p));
        }
        saves.push_back (s);
        what << groupName (from) + " > " + groupName (to);
    }
    if (saves.empty())
        return;
    QMessageBox box (QMessageBox::Question, tr ("Paste Group"),
                     tr ("%1: %2?\nThe 16 sounds, all the patterns and the volume replace those of the target group(s).%3")
                         .arg (groupClipCut ? tr ("Move") : tr ("Copy")).arg (what.join (", "))
                         .arg (groupClipCut ? tr ("\nThe moved groups become empty.") : QString()),
                     QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setDefaultButton (QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
        return;
    std::vector<int> involved;
    for (const auto& s : saves)
    {
        involved.push_back (s.to);
        if (groupClipCut)
            involved.push_back (s.from);
    }
    std::sort (involved.begin(), involved.end());
    involved.erase (std::unique (involved.begin(), involved.end()), involved.end());
    rememberSounds ({}, involved, groupClipCut ? "Move group" : "Copy group");
    if (groupClipCut)
        for (const auto& s : saves)
        {
            for (int p = 1; p <= 16; ++p)
                emptySound (s.from, p);
            sequencer.clearGroupPatterns (s.from, sequencer.patternLength (s.from));
            state.groupVolume[(size_t) s.from] = 100;
            state.groupLabel[(size_t) s.from].clear();
        }
    for (const auto& s : saves)
    {
        for (int p = 1; p <= 16; ++p)
        {
            putSound (s.to, p, groupClipCut ? s.sounds[(size_t) p - 1]
                                            : withOwnPlugin (s.sounds[(size_t) p - 1]));
            if (s.sounds[(size_t) p - 1].fx.valid)   // V6d : les effets de chaque son suivent
                putChain (session::State::soundFxChain (s.to, p), s.sounds[(size_t) p - 1].fx, ! groupClipCut);
        }
        if (s.fx.valid)                              // V6d : les effets du groupe lui-meme
            putChain (s.to, s.fx, ! groupClipCut);
        sequencer.setGroupPatterns (s.to, s.patterns);
        state.groupVolume[(size_t) s.to] = s.volume;
        state.groupLabel[(size_t) s.to] = s.label;
    }
    if (groupClipFx)
    {
        if (groupClipCut)                            // deplacement : le depart perd ses effets
            for (const auto& s : saves)
            {
                putChain (s.from, FxChainCopy { true, {}, {}, false }, false);
                for (int p = 1; p <= 16; ++p)
                    putChain (session::State::soundFxChain (s.from, p), FxChainCopy { true, {}, {}, false }, false);
            }
        syncFx();
        updateMixers();
    }
    if (groupClipCut)
        groupClips.clear();
    groupChosen.clear();
    syncSamples();
    refreshAll();
    refreshMuteSolo();
    showPatternState();
    toast (QString ("PASTE GROUP %1").arg (what.join (", ")));
}

// ------------------------------------------------------------ vue TRACKER

QWidget* MainWindow::buildTracker()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel (tr ("TRACKER"));
    title->setObjectName ("section");
    head->addWidget (title);
    // Edit : le clavier ecrit (ligne rouge) ; sinon il joue seulement
    trackerEditButton = new QPushButton (tr ("KB Edit"));   // lot 4 : renomme (le Piano Roll a son cadenas)
    trackerEditButton->setCheckable (true);
    trackerEditButton->setFocusPolicy (Qt::NoFocus);
    trackerEditButton->setObjectName ("keys");
    trackerEditButton->setToolTip (tr ("Edit: the computer keys write notes at the cursor (red line)"));
    head->addWidget (trackerEditButton);
    head->addSpacing (8);
    // Memes outils que la vue Pattern : Length, x2, Generate, Clear
    auto* lenLabel = new QLabel (tr ("Length"));
    lenLabel->setObjectName ("hint");
    trackerLength = new QSpinBox;
    trackerLength->setRange (1, seq::kMaxRows);
    trackerLength->setFocusPolicy (Qt::ClickFocus);
    trackerLength->setToolTip (tr ("Pattern length in lines (4 lines = 1 beat)"));
    trackerLength->setValue (sequencer.patternLength (state.group));
    connect (trackerLength, &QSpinBox::editingFinished, trackerLength, [this] { trackerLength->clearFocus(); });
    connect (trackerLength, &QSpinBox::valueChanged, this, [this] (int v) { lengthBox->setValue (v); tracker->update(); });
    auto* twice = new QPushButton (QStringLiteral ("\u00D72"));
    twice->setFocusPolicy (Qt::NoFocus);
    twice->setToolTip (tr ("Double: length x 2, notes copied into the new half"));
    connect (twice, &QPushButton::clicked, this, [this] { doublePattern(); });
    auto* gen = new QPushButton (QStringLiteral ("\U0001F3B2 ") + tr ("Generate"));
    gen->setFocusPolicy (Qt::NoFocus);
    gen->setToolTip (tr ("Random notes for the chosen sound (Cmd+G)"));
    connect (gen, &QPushButton::clicked, this, [this] { openGenerate(); });
    auto* clear = new QPushButton (tr ("Clear"));
    clear->setFocusPolicy (Qt::NoFocus);
    clear->setToolTip (tr ("Erase the whole pattern of this group"));
    connect (clear, &QPushButton::clicked, this, [this]
    {
        remember (state.group);
        sequencer.clear (state.group);
        patternView->clearSelection();
        tracker->update();
    });
    head->addWidget (lenLabel);
    head->addWidget (trackerLength);
    head->addWidget (twice);
    head->addWidget (gen);
    head->addWidget (clear);
    head->addSpacing (8);
    for (const int step : { -1, 1, -12, 12 })        // transposition : selection, sinon la case
    {
        auto* t = new QPushButton (step == -12 ? tr ("OCT -") : step == -1 ? tr ("SEMI -") : step == 1 ? tr ("SEMI +") : tr ("OCT +"));
        t->setFocusPolicy (Qt::NoFocus);
        connect (t, &QPushButton::clicked, this, [this, step] { transposePattern (step); showLeftTab (5); });
        head->addWidget (t);
    }
    head->addSpacing (8);
    auto* stepLabel = new QLabel (tr ("Step"));
    trackerStep = new QSpinBox;
    trackerStep->setRange (0, 16);
    trackerStep->setFocusPolicy (Qt::ClickFocus);
    trackerStep->setToolTip (tr ("Lines the cursor goes down after each note (0 = stays)"));
    head->addWidget (stepLabel);
    head->addWidget (trackerStep);
    auto* followButton = new QPushButton (tr ("Follow"));
    followButton->setCheckable (true);
    followButton->setFocusPolicy (Qt::NoFocus);
    followButton->setObjectName ("keys");
    followButton->setToolTip (tr ("While playing, the view follows the play line"));
    head->addWidget (followButton);
    auto* hint = new QLabel (tr ("keys = notes · digits = velocity / length · Del = erase · arrows, Tab · double-click = note · %1 + wheel = value")
                                 .arg (PatternView::copyKey()));
    hint->setObjectName ("hint");
    registerHint (hint, "TRACKER");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setMinimumWidth (0);
    hint->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    head->addWidget (hint, 1);
    head->addStretch (1);                         // V6q2 : l'aide est cachee (ligne d'aide) : la place libre va a droite
    col->addLayout (head);
    tracker = new TrackerView (sequencer, state, *patternView);
    connect (tracker, &TrackerView::cursorAt, this, &MainWindow::playFromPatternRow);
    col->addWidget (tracker, 1);

    QSettings s;
    trackerEditButton->setChecked (s.value ("tracker/edit", true).toBool());
    trackerStep->setValue (s.value ("tracker/step", 1).toInt());
    followButton->setChecked (s.value ("tracker/follow", true).toBool());
    tracker->setEditMode (trackerEditButton->isChecked());
    tracker->setFollow (followButton->isChecked());
    connect (trackerEditButton, &QPushButton::toggled, this, [this] (bool on)
    {
        tracker->setEditMode (on);
        QSettings().setValue ("tracker/edit", on);
    });
    connect (trackerStep, &QSpinBox::valueChanged, this, [] (int v) { QSettings().setValue ("tracker/step", v); });
    connect (followButton, &QPushButton::toggled, this, [this] (bool on)
    {
        tracker->setFollow (on);
        QSettings().setValue ("tracker/follow", on);
    });
    connect (tracker, &TrackerView::cellMenu, this, &MainWindow::patternMenu);
    connect (tracker, &TrackerView::trackClicked, this, [this] (int track, bool solo) { toggleSound (state.group, track + 1, solo); });
    connect (tracker, &TrackerView::cellClicked, this, [this] (int track)
    {
        typedDigits.clear();
        tracker->setTyping ({});
        if (track + 1 != state.sound)
            selectSound (track + 1);
    });
    connect (tracker, &TrackerView::cellDoubleClicked, this, [this] (int row, int track, int)
    {
        // Double-clic : case vide = une note (la derniere ecrite) ; note = ses options
        if (sequencer.pattern (state.group).rows[(size_t) row][(size_t) track].empty())
            trackerWrite (row, track, lastTrackerNote >= 0 ? lastTrackerNote : defaultNote (track + 1));
        else
            noteOptions (row, track);
    });
    connect (tracker, &TrackerView::valueWheel, this, [this] (int row, int track, int field, int steps)
    {
        // Option + molette : note (demi-tons), velocite (de 4 en 4), longueur (en lignes)
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track];
        if (c.empty())
            return;
        remember (state.group);
        if (field == TrackerView::Note)
        {
            QList<int> notes = PianoRollView::notesOf (c);
            bool fits = true;
            for (int& n : notes)
                fits &= (n += steps) >= 0 && n <= 127;
            if (! fits)
                return;
            c = PianoRollView::withNotes (c, notes);
        }
        else if (field == TrackerView::Velocity)
            c.velocity = std::clamp (c.velocity + steps * 4, 1, 127);
        else
            c.length = std::clamp (c.length + steps, 1, sequencer.pattern (state.group).length);
        sequencer.setCell (state.group, row, track, c);
        patternView->update();
        tracker->update();
    });
    // Le Tracker suit les changements (enregistrement, Maschine, autres vues)
    auto* timer = new QTimer (tracker);
    connect (timer, &QTimer::timeout, this, [this]
    {
        for (QWidget* v : { (QWidget*) rollTracker, (QWidget*) stepView, (QWidget*) sceneView })   // Piano Roll, Scenes
            if (v && ! v->visibleRegion().isEmpty())
                v->update();
        if (rollLength && ! rollLength->hasFocus() && rollLength->value() != sequencer.patternLength (state.group))
        {
            const QSignalBlocker block (rollLength);  // longueur changee ailleurs
            rollLength->setValue (sequencer.patternLength (state.group));
        }
        if (trackerShown())
        {
            tracker->update();
            if (! trackerLength->hasFocus() && trackerLength->value() != sequencer.patternLength (state.group))
            {
                const QSignalBlocker block (trackerLength);   // longueur changee ailleurs (Pattern, Maschine)
                trackerLength->setValue (sequencer.patternLength (state.group));
            }
        }
    });
    timer->start (66);
    return panel;
}

TrackerView* MainWindow::activeTracker() const
{
    if (trackerShown())
        return tracker;
    if (rollTracker && rollDock->isVisible() && ! rollTracker->visibleRegion().isEmpty())
        return rollTracker;
    return nullptr;
}

bool MainWindow::stepsKey (QKeyEvent* e)
{
    // Affichage Steps : fleches = pas (gauche / droite) et mesures (haut / bas), Suppr = effacer
    const int key = e->key(), t = state.sound - 1;
    const int length = sequencer.patternLength (state.group);
    int row = patternView->selectedRow();
    const int d = key == Qt::Key_Left ? -1 : key == Qt::Key_Right ? 1 : key == Qt::Key_Up ? -16 : key == Qt::Key_Down ? 16 : 0;
    if (d)
    {
        patternView->setCurrentCell (((row + d) % length + length) % length, t);
        stepView->update();
        return true;
    }
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace)
    {
        if (refuseRollLocked())                      // lot 4
            return true;
        remember (state.group);
        const QList<QPoint> sel = patternView->selection();
        if (sel.isEmpty())
            sequencer.setCell (state.group, row, t, {});
        for (const QPoint& c : sel)
            sequencer.setCell (state.group, c.y(), c.x(), {});
        patternView->clearSelection();
        stepView->update();
        return true;
    }
    return false;
}

void MainWindow::trackerWrite (int row, int track, int note)
{
    // Ecrit une note (ou l'accord du menu Chords) dans la case ; garde la longueur deja la
    const seq::Cell old = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track];
    QList<int> notes = keySettings.chordMode ? music::chordFor (note, keySettings) : QList<int> { note };
    seq::Cell c { notes.isEmpty() ? note : notes.first(), state.velocity.load(), old.empty() ? 1 : old.length, 0 };
    c = PianoRollView::withNotes (c, notes);
    remember (state.group);
    sequencer.setCell (state.group, row, track, c);
    lastTrackerNote = note;
    patternView->update();
    tracker->update();
    if (rollTracker)
        rollTracker->update();
}

bool MainWindow::trackerKey (QKeyEvent* e)
{
    // Touches de la vue Tracker (sans Cmd / Ctrl / Option : ceux-la sont des raccourcis)
    TrackerView* tracker = activeTracker();          // l'onglet Tracker, ou celui du Piano Roll
    if (! tracker)
        return false;
    if (tracker->singleTrack() && patternView->selectedTrack() != state.sound - 1)
        patternView->setCurrentCell (patternView->selectedRow(), state.sound - 1);
    const int key = e->key();
    const int length = sequencer.pattern (state.group).length;
    auto follow = [this, tracker]                             // la piste du curseur = le son choisi
    {
        typedDigits.clear();
        tracker->setTyping ({});
        if (patternView->selectedTrack() + 1 != state.sound)
            selectSound (patternView->selectedTrack() + 1);
        tracker->update();
    };
    auto advance = [this, tracker]
    {
        if (trackerStep->value())
            tracker->moveCursor (trackerStep->value(), 0);
    };
    // Deplacements
    if (key == Qt::Key_Up || key == Qt::Key_Down)
    {
        tracker->moveCursor (key == Qt::Key_Up ? -1 : 1, 0);
        follow();
        return true;
    }
    if (key == Qt::Key_Left || key == Qt::Key_Right)
    {
        tracker->moveCursor (0, key == Qt::Key_Left ? -1 : 1);
        follow();
        return true;
    }
    if ((key == Qt::Key_Tab || key == Qt::Key_Backtab) && tracker->singleTrack())
        return true;                                 // une seule piste
    if (key == Qt::Key_Tab || key == Qt::Key_Backtab)  // piste suivante / precedente
    {
        const int t = std::clamp (patternView->selectedTrack() + (key == Qt::Key_Tab ? 1 : -1), 0, seq::kTracks - 1);
        patternView->setCurrentCell (patternView->selectedRow(), t);
        tracker->setField (TrackerView::Note);
        follow();
        return true;
    }
    if (key == Qt::Key_PageUp || key == Qt::Key_PageDown)
    {
        tracker->moveCursor (key == Qt::Key_PageUp ? -16 : 16, 0);
        follow();
        return true;
    }
    if (key == Qt::Key_Home || key == Qt::Key_End)
    {
        patternView->setCurrentCell (key == Qt::Key_Home ? 0 : length - 1, patternView->selectedTrack());
        follow();
        return true;
    }
    const int row = patternView->selectedRow(), track = patternView->selectedTrack();
    // Effacer : la selection, sinon la case (puis le curseur descend)
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace)
    {
        if (! tracker->editMode())                   // lot 4 : KB Edit (onglet) ou cadenas (Piano Roll)
        {
            tracker == rollTracker ? (void) refuseRollLocked() : toast ("Tracker: turn KB Edit on to erase");
            return true;
        }
        remember (state.group);
        const QList<QPoint> sel = patternView->selection();
        if (sel.isEmpty())
        {
            sequencer.setCell (state.group, row, track, {});
            advance();
        }
        for (const QPoint& c : sel)
            sequencer.setCell (state.group, c.y(), c.x(), {});
        patternView->clearSelection();
        patternView->update();
        tracker->update();
        return true;
    }
    // Chiffres (aussi la rangee du haut d'un clavier AZERTY, sans Maj) : velocite ou longueur
    if (tracker->field() != TrackerView::Note)
    {
        static const QString azerty = QString::fromUtf8 ("à&é\"'(-è_ç");   // 0 a 9
        const QString t = e->text();
        int digit = -1;
        if (t.size() == 1 && t[0].isDigit())
            digit = t[0].digitValue();
        else if (t.size() == 1 && azerty.contains (t[0]))
            digit = (int) azerty.indexOf (t[0]);
        if (digit < 0)
            return false;
        if (! tracker->editMode())
        {
            tracker == rollTracker ? (void) refuseRollLocked() : toast ("Tracker: turn KB Edit on to type values");
            return true;
        }
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track];
        if (c.empty())
        {
            toast ("No note here");
            return true;
        }
        const bool vel = tracker->field() == TrackerView::Velocity;
        if (typedDigits.isEmpty())
            remember (state.group);
        typedDigits += QString::number (digit);
        const int value = typedDigits.toInt();
        if (vel)
            c.velocity = std::clamp (value, 1, 127);
        else
            c.length = std::clamp (value, 1, length);
        sequencer.setCell (state.group, row, track, c);
        tracker->setTyping (typedDigits);
        if (typedDigits.size() >= (vel ? 3 : 2))       // valeur complete : ligne suivante
        {
            typedDigits.clear();
            tracker->setTyping ({});
            advance();
        }
        patternView->update();
        return true;
    }
    // Champ NOTE en mode Edit : les touches piano ecrivent la note (et la jouent)
    if (! tracker->editMode())
        return false;                                // Edit coupe : jeu normal des touches
    char ch = 0;
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        ch = char ('a' + (key - Qt::Key_A));
    else if (key == Qt::Key_Semicolon)
        ch = ';';
    else if (e->text().size() == 1)
        ch = e->text().at (0).toLower().toLatin1();
    const KeyLayout& lay = layoutBox->currentText() == "QWERTY" ? kQwerty : kAzerty;
    const char* pos = ch ? std::strchr (lay.notes, ch) : nullptr;
    if (! pos || ch == lay.octDown || ch == lay.octUp || ch == lay.velDown || ch == lay.velUp)
        return false;                                // octave, velocite... : comme d'habitude
    const int note = qBound (0, 12 * (state.octave + 1) + int (pos - lay.notes), 127);
    trackerWrite (row, track, note);
    keyNotes.insert (key, note);                     // on l'entend tant que la touche est tenue
    playKey (note, state.velocity, true);
    piano->setHeld (note, true);
    advance();
    return true;
}

// ------------------------------------------------------------ vue SCENES

void MainWindow::patternsChanged()
{
    if (songSceneListRefresh)
        songSceneListRefresh();                      // les scenes de la vue Song
    if (palette)
        palette->update();
    if (sceneGrid)
        sceneGrid->update();
    if (sceneListRefresh)
        sceneListRefresh();
    if (patternManagerRefresh)
        patternManagerRefresh();                     // la liste des patterns suit
    // Un pattern ou une scene a change : toutes les vues suivent
    showPatternState();                              // longueur, selection
    refreshAll();
    patternView->update();
    pianoRoll->update();
    tracker->update();
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
}

QWidget* MainWindow::buildScenes()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel (tr ("SCENES"));
    title->setObjectName ("section");
    title->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Preferred);   // les boutons juste apres le titre
    head->addWidget (title);
    auto* store = new QPushButton (tr ("Store playing as new scene"));
    store->setFocusPolicy (Qt::NoFocus);
    store->setToolTip (tr ("The patterns playing now go into the next empty scene"));
    connect (store, &QPushButton::clicked, this, [this]
    {
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (! sequencer.scene (i).used)
            {
                patternBar->storeScene (i);          // la prochaine scene vide : ce qui joue
                return;
            }
        toast ("No empty scene");
    });
    head->addWidget (store);
    auto* rotate = new QPushButton (tr ("Rotate"));
    rotate->setCheckable (true);
    rotate->setFocusPolicy (Qt::NoFocus);
    rotate->setObjectName ("keys");
    rotate->setToolTip (tr ("Scenes in columns, groups in rows (or back)"));
    head->addWidget (rotate);
    // Modes : Play (defaut) = cliquer joue ; Edit = cliquer modifie ; les deux ; aucun = protege
    // Lock (allume par defaut) : les scenes ne s'ecrivent plus, mais on joue et on essaie en live
    auto* lockBtn = new QPushButton (QStringLiteral ("\U0001F512 ") + tr ("Lock"));
    lockBtn->setCheckable (true);
    lockBtn->setFocusPolicy (Qt::NoFocus);
    lockBtn->setObjectName ("keys");
    head->insertWidget (1, lockBtn);                 // en premier, a gauche
    auto* listBtn = new QPushButton (tr ("List"));
    listBtn->setFocusPolicy (Qt::NoFocus);
    listBtn->setToolTip (tr ("List of the scenes and their patterns (S1 - AP1, BP3...)"));
    connect (listBtn, &QPushButton::clicked, this, [this] { openSceneList(); });
    head->insertWidget (1, listBtn);
    // Vue par defaut : Scene Grid (facon Maschine) ; l'ancienne vue = Alternative View
    auto* altBtn = new QPushButton (tr ("Alternative View"));
    sceneAltBtn = altBtn;
    altBtn->setCheckable (true);
    altBtn->setFocusPolicy (Qt::NoFocus);
    altBtn->setObjectName ("keys");
    altBtn->setToolTip (tr ("The table of scenes (one column per group); Rotate, List and Palette work there"));
    head->insertWidget (2, altBtn);
    auto* paletteBtn = new QPushButton (tr ("Palette"));
    paletteBtn->setCheckable (true);
    paletteBtn->setFocusPolicy (Qt::NoFocus);
    paletteBtn->setObjectName ("keys");
    paletteBtn->setToolTip (tr ("16 pattern squares of the chosen group: drag one into a scene cell (Edit on)"));
    head->addWidget (paletteBtn);
    lockBtn->setToolTip (tr ("Lock on: scenes can't be changed, but clicks still play (live tries, nothing saved). Off: clicks change the scenes"));
    auto* hint = new QLabel;
    hint->setObjectName ("hint");
    registerHint (hint, "SCENES");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setMinimumWidth (0);
    hint->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    head->addWidget (hint, 1);
    head->addStretch (1);                         // V6q2 : l'aide est cachee (ligne d'aide) : la place libre va a droite
    col->addLayout (head);
    sceneLockBtn = lockBtn;
    sceneView = new SceneView (sequencer, state);
    sceneGrid = new SceneGridView (sequencer, state);
    gridScene = std::max (0, sequencer.currentScene());
    sceneGrid->setScene (gridScene);
    sceneGrid->globalLock = [this] { return scenesLocked(); };
    sceneView->isPlaying = [this] { return transport && transport->playing(); };
    rotate->setChecked (QSettings().value ("scenes/rotated", false).toBool());
    // Ordre : Lock, List, Store, Alternative View, puis Rotate et Palette (Alternative View seulement).
    // Largeur fixe ; Rotate et Palette gardent leur place cachee (rien ne bouge quand ils apparaissent)
    {
        int at = 1;
        for (QPushButton* w : { lockBtn, listBtn, store, altBtn, rotate, paletteBtn })
        {
            head->removeWidget (w);
            head->insertWidget (at++, w);
            w->setFixedWidth (w == store ? 215 : 140);
            QSizePolicy sp = w->sizePolicy();
            sp.setRetainSizeWhenHidden (true);
            w->setSizePolicy (sp);
        }
        head->insertStretch (at, 1);                 // le reste de la place : apres les boutons
    }
    lockBtn->setChecked (QSettings().value ("scenes/lock", true).toBool());
    auto modes = [this, lockBtn, hint]
    {
        const bool locked = lockBtn->isChecked();
        sceneView->setModes (! locked, true);        // ancienne vue : Lock = Play seul ; sans Lock = Edit + Play
        QSettings().setValue ("scenes/lock", locked);
        hint->setText (locked ? tr ("LOCK: click a scene = play it \u00B7 click a pattern = try it live (the scene doesn't change)")
                              : tr ("scene: click = play \u00B7 pattern: lit = out of the scene, grey = in (and plays) \u00B7 padlock = lock a scene \u00B7 double-click = rename"));
        if (sceneGrid)
            sceneGrid->update();
    };
    connect (lockBtn, &QPushButton::toggled, this, modes);
    sceneView->setRotated (rotate->isChecked());
    connect (rotate, &QPushButton::toggled, this, [this] (bool on)
    {
        sceneView->setRotated (on);
        QSettings().setValue ("scenes/rotated", on);
    });
    palette = new PaletteView (sequencer, state);
    auto* area = new QBoxLayout (QBoxLayout::LeftToRight);   // la palette a gauche de la grille
    area->addWidget (palette, 0, Qt::AlignTop);
    area->addWidget (sceneView, 1);
    area->addWidget (sceneGrid, 1);
    col->addLayout (area, 1);
    auto placeGrid = [this, altBtn, rotate, paletteBtn, listBtn]
    {
        const bool grid = ! altBtn->isChecked();
        sceneGrid->setVisible (grid);
        sceneView->setVisible (! grid);
        palette->setVisible (! grid && paletteBtn->isChecked());
        rotate->setVisible (! grid);                 // Rotate et Palette : seulement dans l'Alternative View
        paletteBtn->setVisible (! grid);
        listBtn->setEnabled (! grid);
        QSettings().setValue ("scenes/alternative", ! grid);
        refreshMaschine();
    };
    altBtn->setChecked (QSettings().value ("scenes/alternative", false).toBool());
    connect (altBtn, &QPushButton::toggled, this, placeGrid);
    QTimer::singleShot (0, this, placeGrid);
    connect (sceneGrid, &SceneGridView::sceneClicked, this, [this] (int i) { gridChooseScene (i); });
    connect (patternBar, &PatternBar::changed, sceneGrid, [this] { sceneGrid->update(); });
    connect (transport, &Transport::row, sceneGrid, [this] { if (gridOnScreen) sceneGrid->update(); });   // ce qui joue
    connect (sceneGrid, &SceneGridView::sceneMenu, this, [this] (int i, const QPoint& at)
    {
        // lot 2a (08/12) : aussi sur une scene vide (Paste here, New empty scene, Store...)
        patternBar->sceneMenu (i, at);
        sceneGrid->update();
    });
    connect (sceneGrid, &SceneGridView::lockClicked, this, [this] (int i)
    {
        // Cadenas d'une scene : seulement sans Lock (Lock = rien ne s'ecrit)
        if (scenesLocked())
        {
            toast ("Turn Lock off to lock / unlock a scene");
            return;
        }
        rememberPatterns (-1, QString ("Lock S%1").arg (i + 1));
        seq::Scene s = sequencer.scene (i);
        s.locked = ! s.locked;
        sequencer.setScene (i, s);
        toast (QString ("S%1 %2").arg (i + 1).arg (s.locked ? "locked" : "unlocked"));
        patternBar->refresh (true);
        patternsChanged();
    });
    connect (sceneGrid, &SceneGridView::renameScene, this, [this] (int i) { patternBar->renameScene (i); sceneGrid->update(); });
    connect (sceneGrid, &SceneGridView::patternToggled, this, [this] (int g, int i) { gridToggle (g, i); });
    connect (sceneGrid, &SceneGridView::patternMenu, this, [this] (int g, int i, const QPoint& at)
    {
        if (g != state.group)
            selectGroup (g);
        patternBar->patternMenu (i, at);
        sceneGrid->update();
    });
    connect (sceneGrid, &SceneGridView::groupClicked, this, [this] (int g) { if (g != state.group) selectGroup (g); sceneGrid->update(); });
    connect (sceneGrid, &SceneGridView::groupMenu, this, [this] (int g, const QPoint& at) { groupContextMenu (g, at); });
    auto placePalette = [this, area, rotate, paletteBtn]
    {
        // Toujours a gauche : en bas, elle prenait trop de hauteur aux groupes (Rotate)
        area->setDirection (QBoxLayout::LeftToRight);
        area->setAlignment (palette, Qt::AlignTop);
        palette->setVisible (paletteBtn->isChecked());
        Q_UNUSED (rotate);
    };
    paletteBtn->setChecked (QSettings().value ("scenes/palette", false).toBool());
    connect (paletteBtn, &QPushButton::toggled, this, [placePalette] (bool on) { QSettings().setValue ("scenes/palette", on); placePalette(); });
    connect (rotate, &QPushButton::toggled, this, [placePalette] { placePalette(); });
    placePalette();
    connect (palette, &PaletteView::squareMenu, this, [this] (int i, const QPoint& at)
    {
        // Edit : Copy, Paste here, Duplicate, Delete (confirmation)... le menu de la barre du haut
        if (scenesLocked())
        {
            toast ("Turn Lock off to copy, duplicate or delete patterns");
            return;
        }
        patternBar->patternMenu (i, at);
        palette->update();
    });
    connect (palette, &PaletteView::playRequested, this, [this] (int g, int i)
    {
        patternBar->playPattern (g, i);
    });
    connect (sceneView, &SceneView::muteSoloClicked, this, [this] (int g, bool solo)
    {
        auto& flag = solo ? state.groupSolo[(size_t) g] : state.groupMute[(size_t) g];
        flag = ! flag;
        refreshMuteSolo();
    });
    connect (sceneView, &SceneView::allOff, this, [this] (bool solo)
    {
        for (int g = 0; g < kGroups; ++g)
            (solo ? state.groupSolo : state.groupMute)[(size_t) g] = false;
        refreshMuteSolo();
    });
    connect (sceneView, &SceneView::beforeEdit, this, [this] (const QString& label) { rememberPatterns (-1, label); });
    modes();
    connect (sceneView, &SceneView::message, this, [this] (const QString& t) { toast (t); });
    connect (sceneView, &SceneView::groupMenu, this, [this] (int g, const QPoint& at)
    {
        // Clic droit sur un groupe (vue Scenes) : Mute / Solo, renommer
        QMenu menu (this);
        auto* mute = menu.addAction (state.groupMute[(size_t) g] ? tr ("Unmute %1").arg (groupTitle (state, g)) : tr ("Mute %1").arg (groupTitle (state, g)));
        auto* solo = menu.addAction (state.groupSolo[(size_t) g] ? tr ("Unsolo %1").arg (groupTitle (state, g)) : tr ("Solo %1").arg (groupTitle (state, g)));
        menu.addSeparator();
        auto* rename = menu.addAction (tr ("Rename Group %1...").arg (groupName (g)));
        auto* picked = menu.exec (at);
        if (picked == mute)
            state.groupMute[(size_t) g] = ! state.groupMute[(size_t) g];
        else if (picked == solo)
            state.groupSolo[(size_t) g] = ! state.groupSolo[(size_t) g];
        else if (picked == rename)
            renameGroup (g);
        if (picked == mute || picked == solo)
        {
            refreshMuteSolo();
            sceneView->update(); if (sceneGrid) sceneGrid->update();
        }
    });
    connect (sceneView, &SceneView::sceneClicked, this, [this] (int i) { patternBar->chooseScene (i); });
    connect (sceneView, &SceneView::sceneMenu, this, [this] (int i, const QPoint& at) { patternBar->sceneMenu (i, at); });
    connect (sceneView, &SceneView::changed, this, [this] { patternBar->refresh (true); patternsChanged(); });
    connect (sceneView, &SceneView::groupChosen, this, [this] (int g) { if (g != state.group) selectGroup (g); });
    connect (sceneView, &SceneView::renameScene, this, [this] (int i) { patternBar->renameScene (i); });
    connect (sceneView, &SceneView::renamePattern, this, [this] (int g, int i) { patternBar->renamePattern (g, i); });
    return panel;
}

// ------------------------------------------------------------ groupe entier : exporter / importer

void MainWindow::renameGroup (int g)
{
    // La lettre reste (A, B... A2) ; on ajoute un nom court, lisible sur l'ecran de la Maschine
    bool ok = false;
    const QString text = QInputDialog::getText (this, tr ("Group name"),
                                                tr ("Name of group %1 (8 characters: A-Z, 0-9, -, space; empty = letter only):").arg (groupName (g)),
                                                QLineEdit::Normal, state.groupLabel[(size_t) g], &ok);
    if (! ok)
        return;
    QString clean;
    for (const QChar c : text.toUpper())             // les memes lettres que l'editeur de la Maschine
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ' ')
            clean += c;
    clean = clean.simplified().left (8).trimmed();
    if (clean == state.groupLabel[(size_t) g])
        return;
    rememberSounds ({}, { g }, tr ("Rename group"));
    state.groupLabel[(size_t) g] = clean;
    refreshAll();
    refreshMuteSolo();
    if (patternBar)
        patternBar->refresh (true);
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    maschine->updateScreens();
    toast (QString ("GROUP %1").arg (groupTitle (state, g)));
}

// V6r : renommer un son. 16 lettres (celles de l'ecran de la Maschine) ; vide = nom automatique
// (fichier du sample, synthe...). Le nom reste quand on charge un autre sample ; il suit le son
// (copie, deplacement) ; « Empty Pad » / « Default Sound » le retirent. Cmd+Z l'annule.
void MainWindow::renameSound (int g, int p)
{
    const size_t i = (size_t) state.index (g, p);
    QInputDialog dialog (this);
    dialog.setWindowTitle (tr ("Sound name"));
    dialog.setLabelText (tr ("Name of sound %1 %2 (%3 characters max; empty = automatic name: %4):")
                             .arg (groupName (g)).arg (p, 2, 10, QChar ('0')).arg (kSoundLabelMax)
                             .arg ([&] { const QString keep = state.soundLabel[i]; state.soundLabel[i].clear();
                                         const QString autoName = padName (g, p); state.soundLabel[i] = keep; return autoName; }()));
    dialog.setTextValue (state.soundLabel[i].isEmpty() ? padName (g, p) : state.soundLabel[i]);
    if (auto* edit = dialog.findChild<QLineEdit*>())
        edit->setMaxLength (kSoundLabelMax);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QString clean;
    for (const QChar c : dialog.textValue())         // lettres lisibles sur l'ecran de la Maschine
        clean += c.unicode() >= 32 && c.unicode() < 127 ? c : QChar ('?');
    clean = clean.simplified().left (kSoundLabelMax).trimmed();
    {
        const QString keep = state.soundLabel[i];    // le nom automatique tel quel : pas de nom donne
        state.soundLabel[i].clear();
        if (clean == padName (g, p))
            clean.clear();
        state.soundLabel[i] = keep;
    }
    if (clean == state.soundLabel[i])
        return;
    rememberSounds ({ { g, p } }, {}, tr ("Rename sound"));
    state.soundLabel[i] = clean;
    projectModified = true;
    updateTitle();
    refreshAll();
    refreshMuteSolo();
    maschine->updateScreens();
    toast (QString ("SND %1 %2").arg (p, 2, 10, QChar ('0')).arg (padName (g, p).toUpper()));
}

void MainWindow::exportGroup()
{
    // Fichier .fzgroup (JSON) : les 16 sons (samples, synthes, reglages), tous les patterns, le volume
    const int g = state.group;
    QSettings settings;
    const QString start = settings.value ("groupDir", Project::defaultDir()).toString() + "/Group_" + groupName (g) + "_.fzgroup";
    QString path = QFileDialog::getSaveFileName (this, tr ("Export Group %1").arg (groupName (g)), start, tr ("Fuzzy group (*.fzgroup)"));
    if (path.isEmpty())
        return;
    if (! path.endsWith (".fzgroup"))
        path += ".fzgroup";
    settings.setValue ("groupDir", QFileInfo (path).absolutePath());
    bool hasSamples = false;
    for (int p = 1; p <= 16; ++p)
        hasSamples |= ! state.samples[(size_t) state.index (g, p)].isEmpty();
    // Samples copies a cote du fichier (dossier « NOM samples ») : le groupe voyage complet
    const bool copy = hasSamples && QMessageBox::question (this, tr ("Export Group"),
        tr ("Copy the samples next to the file (folder \"%1 samples\")?\nThen the group can go to another computer.")
            .arg (QFileInfo (path).completeBaseName())) == QMessageBox::Yes;
    exportGroupTo (path, copy);
}

bool MainWindow::exportGroupTo (const QString& path, bool copy)
{
    const int g = state.group;
    const QString sampleDir = QFileInfo (path).completeBaseName() + " samples";
    QJsonObject sounds;
    int failed = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const SoundCopy s = takeSound (g, p);
        QJsonObject sd { { "mode", s.mode }, { "release", s.release }, { "synth", s.synth }, { "volume", s.volume },
                         { "pan", s.pan }, { "pitch", s.pitch }, { "cutoff", s.cutoff }, { "reverse", s.reverse }, { "polyphony", s.poly },
                         { "loop", QJsonObject { { "start", s.loopStart }, { "end", s.loopEnd } } },
                         { "name", padName (g, p) } };
        if (s.arp != session::SoundArp {})           // V6s4 : l'Arp du son suit le groupe
            sd["arp"] = soundArpToJson (s.arp);
        if (! s.sample.isEmpty())
        {
            QString where = s.sample;
            if (copy && ! session::isInstrumentPath (s.sample))   // instrument : chemin d'origine
            {
                const QString dir = QFileInfo (path).absolutePath() + "/" + sampleDir;
                QDir().mkpath (dir);
                const QString target = dir + "/" + QString ("%1-").arg (p, 2, 10, QChar ('0')) + QFileInfo (s.sample).fileName();
                QFile::remove (target);
                if (QFile::copy (s.sample, target))
                    where = sampleDir + "/" + QFileInfo (target).fileName();   // chemin relatif au fichier
                else
                    ++failed;
            }
            sd["sample"] = where;
        }
        sounds[QString::number (p)] = sd;
    }
    QJsonArray patterns;
    for (int idx = 0; idx < seq::kPatternSlots; ++idx)
    {
        if (! sequencer.hasPattern (g, idx))
            continue;
        const seq::Pattern pat = sequencer.patternAt (g, idx);
        QJsonArray cells;
        for (int r = 0; r < seq::kMaxRows; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                if (! pat.rows[(size_t) r][(size_t) t].empty())
                    cells.append (Project::cellToJson (r, t, pat.rows[(size_t) r][(size_t) t]));
        patterns.append (QJsonObject { { "index", idx }, { "name", QString::fromStdString (sequencer.patternName (g, idx)) },
                                       { "length", pat.length }, { "cells", cells } });
    }
    const QJsonObject doc { { "format", "fuzzy-group" }, { "version", 1 }, { "group", groupName (g) }, { "name", state.groupLabel[(size_t) g] },
                            { "volume", state.groupVolume[(size_t) g].load() }, { "current", sequencer.currentPattern (g) },
                            { "sounds", sounds }, { "patterns", patterns } };
    QSaveFile out (path);
    if (! out.open (QIODevice::WriteOnly) || out.write (QJsonDocument (doc).toJson (QJsonDocument::Indented)) < 0 || ! out.commit())
    {
        QMessageBox::warning (this, tr ("Export Group"), tr ("Cannot write %1").arg (path));
        return false;
    }
    if (failed)
        QMessageBox::warning (this, tr ("Export Group"), tr ("%1 sample(s) could not be copied (missing file?).").arg (failed));
    toast (QString ("GROUP %1 exported").arg (groupName (g)));
    return true;
}

void MainWindow::importGroup()
{
    // Remplace le groupe choisi par celui du fichier (sons, patterns, volume) ; Cmd+Z annule les sons
    const int g = state.group;
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Import Group into %1").arg (groupName (g)),
                                                       settings.value ("groupDir", Project::defaultDir()).toString(),
                                                       tr ("Fuzzy group (*.fzgroup)"));
    if (path.isEmpty())
        return;
    settings.setValue ("groupDir", QFileInfo (path).absolutePath());
    QFile f (path);
    const QJsonObject doc = f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
    if (doc["format"].toString() != "fuzzy-group")
    {
        QMessageBox::warning (this, tr ("Import Group"), tr ("%1 is not a Fuzzy group file.").arg (QFileInfo (path).fileName()));
        return;
    }
    if (QMessageBox::question (this, tr ("Import Group"),
            tr ("Replace group %1 with \"%2\"?\nIts 16 sounds, all its patterns and its volume are replaced.")
                .arg (groupName (g), QFileInfo (path).completeBaseName())) != QMessageBox::Yes)
        return;
    importGroupFrom (path, doc);
}

void MainWindow::importGroupFrom (const QString& path, const QJsonObject& doc)
{
    const int g = state.group;
    rememberSounds ({}, { g }, "Import group");
    const QDir base = QFileInfo (path).absoluteDir();
    const QJsonObject sounds = doc["sounds"].toObject();
    int missing = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const QJsonObject sd = sounds[QString::number (p)].toObject();
        SoundCopy s;
        s.valid = true;
        s.mode = std::clamp (sd["mode"].toInt (session::State::defaultMode (p)), 0, 2);
        s.release = std::clamp (sd["release"].toInt (150), 5, 5000);
        s.synth = std::clamp (sd["synth"].toInt (-1), -1, 5);
        s.volume = std::clamp (sd["volume"].toInt (100), 0, 127);
        s.pan = std::clamp (sd["pan"].toInt (64), 0, 127);
        s.pitch = std::clamp (sd["pitch"].toInt (64), 0, 127);
        s.cutoff = std::clamp (sd["cutoff"].toInt (90), 0, 127);
        s.reverse = sd["reverse"].toBool();
        s.poly = std::clamp (sd["polyphony"].toInt (4), 1, 16);
        s.loopStart = (float) std::clamp (sd["loop"].toObject()["start"].toDouble (0), 0.0, 1.0);
        s.loopEnd = (float) std::clamp (sd["loop"].toObject()["end"].toDouble (1), 0.0, 1.0);
        QString sample = sd["sample"].toString();
        if (! sample.isEmpty() && QFileInfo (sample).isRelative())
            sample = base.filePath (sample);          // samples copies a cote du fichier
        if (! sample.isEmpty() && ! QFileInfo::exists (session::instrumentFile (sample)))
            ++missing;
        s.sample = sample;
        if (sd.contains ("arp"))                     // V6s4 : l'Arp du son (ancien fichier : pas d'Arp)
            s.arp = soundArpFromJson (sd["arp"].toObject());
        putSound (g, p, s);
    }
    // Patterns : ceux du fichier remplacent tous ceux du groupe
    seq::GroupPatterns gp;
    gp.current = std::clamp (doc["current"].toInt (0), 0, seq::kPatternSlots - 1);
    gp.off = sequencer.groupOff (g);
    for (const auto& pv : doc["patterns"].toArray())
    {
        const QJsonObject pd = pv.toObject();
        const int idx = pd["index"].toInt (-1);
        if (idx < 0 || idx >= seq::kPatternSlots)
            continue;
        seq::Pattern pat;
        pat.length = std::clamp (pd["length"].toInt (16), 1, seq::kMaxRows);
        for (const auto& cv : pd["cells"].toArray())
        {
            int row = 0, track = 0;
            seq::Cell c;
            if (Project::cellFromJson (cv.toArray(), row, track, c))
                pat.rows[(size_t) row][(size_t) track] = c;
        }
        gp.patterns.push_back ({ idx, pat });
        if (! pd["name"].toString().isEmpty())
            gp.names.push_back ({ idx, pd["name"].toString().toStdString() });
    }
    sequencer.setGroupPatterns (g, gp);
    state.groupVolume[(size_t) g] = std::clamp (doc["volume"].toInt (100), 0, 127);
    state.groupLabel[(size_t) g] = doc["name"].toString().trimmed().left (8).toUpper();
    syncSamples();
    patternsChanged();
    refreshMuteSolo();
    if (missing)
        QMessageBox::warning (this, tr ("Import Group"), tr ("%1 sample(s) not found: those pads stay without sample.").arg (missing));
    toast (QString ("GROUP %1 imported").arg (groupName (g)));
}

// ------------------------------------------------------------ gestionnaire de patterns (groupe choisi)

void MainWindow::openPatternManager()
{
    // Une fenetre (non bloquante) : les 64 cases de patterns du groupe choisi, et des actions
    if (patternManagerDialog)
    {
        patternManagerDialog->show();
        patternManagerDialog->raise();
        patternManagerDialog->activateWindow();
        return;
    }
    auto* box = new QDialog (this);
    patternManagerDialog = box;
    box->setAttribute (Qt::WA_DeleteOnClose);
    box->resize (720, 520);
    auto* col = new QVBoxLayout (box);
    auto* title = new QLabel;
    title->setObjectName ("section");
    col->addWidget (title);
    auto* table = new QTableWidget (seq::kPatternSlots, 6);
    table->setHorizontalHeaderLabels ({ tr ("#"), tr ("Name"), tr ("Lines"), tr ("Notes"), tr ("In scenes"), tr ("Now") });
    table->verticalHeader()->hide();
    table->setSelectionBehavior (QAbstractItemView::SelectRows);
    table->setSelectionMode (QAbstractItemView::SingleSelection);
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode (QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode (4, QHeaderView::Stretch);
    col->addWidget (table, 1);
    auto* row = new QHBoxLayout;
    auto button = [&] (const QString& text, const QString& tip)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        row->addWidget (b);
        return b;
    };
    auto* play = button (tr ("Play"), tr ("Play this pattern (at the end of the bar if playing)"));
    auto* rename = button (tr ("Rename"), tr ("Short name (8 characters, as on the Maschine)"));
    auto* copy = button (tr ("Copy"), tr ("Copy this pattern"));
    auto* paste = button (tr ("Paste"), tr ("Paste the copied pattern into this slot"));
    auto* dup = button (tr ("Duplicate"), tr ("Copy into the first free slot"));
    auto* twice = button (tr ("Double length"), tr ("Length x 2, notes copied into the new half"));
    auto* erase = button (tr ("Delete"), tr ("Delete this pattern (the playing one is only cleared)"));
    auto* scenes = button (tr ("Scenes..."), tr ("Tick the scenes that play this pattern for this group"));
    col->addLayout (row);
    auto* hint = new QLabel (tr ("Group chosen in the app · double-click = play · Cmd+Z undoes every change"));
    hint->setObjectName ("hint");
    col->addWidget (hint);

    auto chosen = [table] { return table->currentRow(); };
    auto usedIn = [this] (int g, int idx)            // les scenes ou ce pattern joue pour ce groupe
    {
        QStringList out;
        for (int i = 0; i < seq::kPatternSlots; ++i)
        {
            const seq::Scene sc = sequencer.scene (i);
            if (sc.used && sc.pattern[(size_t) g] == idx)
                out << QString ("S%1").arg (i + 1) + (sc.name.empty() ? QString() : " " + QString::fromStdString (sc.name));
        }
        return out;
    };
    auto refresh = [this, box, title, table, play, rename, copy, paste, dup, twice, erase, scenes, chosen, usedIn]
    {
        const int g = state.group;
        box->setWindowTitle (tr ("Patterns of group %1").arg (groupTitle (state, g)));
        title->setText (tr ("PATTERNS  %1").arg (groupTitle (state, g)));
        title->setStyleSheet (QString ("QLabel { color: %1; }").arg (css (groupColor (g))));
        const int cur = sequencer.currentPattern (g);
        for (int i = 0; i < seq::kPatternSlots; ++i)
        {
            const bool exists = sequencer.hasPattern (g, i);
            const seq::Pattern pat = sequencer.patternAt (g, i);
            int notes = 0;
            for (int r = 0; exists && r < pat.length; ++r)
                for (const auto& c : pat.rows[(size_t) r])
                    notes += c.empty() ? 0 : 1;
            QString name = QString::fromStdString (sequencer.patternName (g, i));
            if (exists && name.isEmpty())
                name = QString ("Pat%1").arg (i + 1);
            const QStringList cells { QString::number (i + 1), exists ? name : tr ("(empty)"),
                                      exists ? QString::number (pat.length) : QString(), exists ? QString::number (notes) : QString(),
                                      exists ? usedIn (g, i).join (", ") : QString(),
                                      exists && i == cur ? (sequencer.groupOff (g) ? tr ("chosen (off)") : QStringLiteral ("▶")) : QString() };
            for (int c = 0; c < cells.size(); ++c)
            {
                auto* item = table->item (i, c);
                if (! item)
                    table->setItem (i, c, item = new QTableWidgetItem);
                item->setText (cells[c]);
                if (exists)                          // couleur par defaut : lisible aussi quand la ligne est choisie
                    item->setData (Qt::ForegroundRole, QVariant());
                else
                    item->setForeground (QColor (90, 90, 100));
            }
        }
        const int i = chosen();
        const bool exists = i >= 0 && sequencer.hasPattern (g, i);
        for (auto* b : { play, rename, copy, dup, twice, erase, scenes })
            b->setEnabled (exists);
        const bool listening = transport->playing() && state.audition.load() == g;
        play->setText (listening ? tr ("Stop") : tr ("Play"));
        play->setEnabled (exists || listening);
        paste->setEnabled (i >= 0 && patternBar->clipPatternFull);
    };
    patternManagerRefresh = refresh;
    connect (box, &QObject::destroyed, this, [this] { patternManagerRefresh = nullptr; patternManagerDialog = nullptr; });
    connect (table, &QTableWidget::currentCellChanged, box, [refresh] { refresh(); });
    auto done = [this] (const QString& msg)          // apres une action : toutes les vues suivent
    {
        patternBar->refresh (true);
        patternsChanged();
        if (! msg.isEmpty())
            toast (msg);
    };
    auto playIt = [this, chosen, done]
    {
        const int g = state.group, i = chosen();
        if (transport->playing() && state.audition.load() == g)   // en ecoute : Stop
        {
            transport->stop();
            return;
        }
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        patternBar->playPattern (g, i);              // allume + lance la lecture si arretee
        done ({});
    };
    connect (play, &QPushButton::clicked, box, playIt);
    connect (table, &QTableWidget::cellDoubleClicked, box, playIt);
    connect (rename, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int i = chosen();
        if (i >= 0)
            patternBar->renamePattern (state.group, i);
        done ({});
    });
    connect (copy, &QPushButton::clicked, box, [this, chosen, refresh]
    {
        const int g = state.group, i = chosen();
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        patternBar->clipPattern = sequencer.patternAt (g, i);
        patternBar->clipPatternName = sequencer.patternName (g, i);
        patternBar->clipPatternFull = true;
        toast (QString ("PATTERN %1 copied").arg (i + 1));
        refresh();
    });
    connect (paste, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int g = state.group, i = chosen();
        if (i < 0 || ! patternBar->clipPatternFull)
            return;
        rememberPatterns (g, tr ("Paste pattern"));
        sequencer.setPatternAt (g, i, patternBar->clipPattern);
        sequencer.setPatternName (g, i, patternBar->clipPatternName);
        done (QString ("PASTE > PATTERN %1").arg (i + 1));
    });
    connect (dup, &QPushButton::clicked, box, [this, chosen, done, table]
    {
        const int g = state.group, i = chosen();
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        int to = -1;
        for (int k = 1; k < seq::kPatternSlots && to < 0; ++k)
            if (! sequencer.hasPattern (g, (i + k) % seq::kPatternSlots))
                to = (i + k) % seq::kPatternSlots;
        if (to < 0)
        {
            toast ("No free pattern slot");
            return;
        }
        rememberPatterns (g, tr ("Duplicate pattern"));
        sequencer.setPatternAt (g, to, sequencer.patternAt (g, i));
        sequencer.setPatternName (g, to, sequencer.patternName (g, i));
        done (QString ("PATTERN %1 > %2").arg (i + 1).arg (to + 1));
        table->setCurrentCell (to, 0);
    });
    connect (twice, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int g = state.group, i = chosen();
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        const seq::Pattern p = sequencer.patternAt (g, i);
        if (p.length * 2 > seq::kMaxRows)
        {
            toast (QString ("Too long (max %1 lines)").arg (seq::kMaxRows));
            return;
        }
        rememberPatterns (g, tr ("Double pattern"));
        seq::Pattern d = p;
        for (int r = 0; r < p.length; ++r)
            d.rows[(size_t) (r + p.length)] = p.rows[(size_t) r];
        d.length = p.length * 2;
        sequencer.setPatternAt (g, i, d);
        done (QString ("PATTERN %1: %2 lines").arg (i + 1).arg (d.length));
    });
    connect (erase, &QPushButton::clicked, box, [this, box, chosen, done, usedIn]
    {
        const int g = state.group, i = chosen();
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        for (int k = 0; k < seq::kPatternSlots; ++k)   // une scene verrouillee le joue : on le garde
        {
            const seq::Scene sc = sequencer.scene (k);
            if (sc.used && sc.locked && sc.pattern[(size_t) g] == i)
            {
                toast (QString ("Pattern %1 is used by locked scene S%2").arg (i + 1).arg (k + 1));
                return;
            }
        }
        const QStringList in = usedIn (g, i);
        if (! in.isEmpty() && QMessageBox::question (box, tr ("Delete pattern"),
                                                     tr ("Pattern %1 is used in %2.\nDelete it anyway? (those scenes will play nothing for this group)")
                                                         .arg (i + 1).arg (in.join (", "))) != QMessageBox::Yes)
            return;
        rememberPatterns (g, tr ("Delete pattern"));
        for (int k = 0; k < seq::kPatternSlots; ++k)   // les scenes qui le jouaient : groupe eteint
        {
            seq::Scene sc = sequencer.scene (k);
            if (sc.used && sc.pattern[(size_t) g] == i && ! sc.locked)
            {
                sc.pattern[(size_t) g] = seq::kOff;
                sequencer.setScene (k, sc);
            }
        }
        sequencer.removePattern (g, i);
        done (QString ("PATTERN %1 deleted").arg (i + 1));
    });
    connect (scenes, &QPushButton::clicked, box, [this, box, chosen, done]
    {
        // Les scenes ou ce pattern joue (pour ce groupe) : tout cocher d'un coup, puis OK
        const int g = state.group, i = chosen();
        if (i < 0 || ! sequencer.hasPattern (g, i))
            return;
        QDialog pick (box);
        pick.setWindowTitle (tr ("Pattern %1 in scenes").arg (i + 1));
        auto* v = new QVBoxLayout (&pick);
        v->addWidget (new QLabel (tr ("Group %1, pattern %2: tick the scenes that play it\n(untick = the group plays nothing in that scene)")
                                      .arg (groupTitle (state, g)).arg (PatternBar::patternName (sequencer, g, i))));
        auto* list = new QListWidget;
        for (int k = 0; k < seq::kPatternSlots; ++k)
        {
            const seq::Scene sc = sequencer.scene (k);
            if (! sc.used)
                continue;
            auto* item = new QListWidgetItem (QString ("S%1 %2%3").arg (k + 1).arg (QString::fromStdString (sc.name))
                                                  .arg (sc.locked ? QString ("  (locked)") : QString()));
            item->setData (Qt::UserRole, k);
            item->setFlags (sc.locked ? Qt::ItemIsUserCheckable : Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
            item->setCheckState (sc.pattern[(size_t) g] == i ? Qt::Checked : Qt::Unchecked);
            list->addItem (item);
        }
        if (list->count() == 0)
        {
            toast ("No scene yet");
            return;
        }
        v->addWidget (list, 1);
        auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect (buttons, &QDialogButtonBox::accepted, &pick, &QDialog::accept);
        connect (buttons, &QDialogButtonBox::rejected, &pick, &QDialog::reject);
        v->addWidget (buttons);
        pick.resize (360, 420);
        if (pick.exec() != QDialog::Accepted)
            return;
        rememberPatterns (g, tr ("Pattern in scenes"));
        int changedCount = 0;
        for (int r = 0; r < list->count(); ++r)
        {
            const int k = list->item (r)->data (Qt::UserRole).toInt();
            seq::Scene sc = sequencer.scene (k);
            if (sc.locked)
                continue;
            const bool on = list->item (r)->checkState() == Qt::Checked;
            const int want = on ? i : (sc.pattern[(size_t) g] == i ? (int) seq::kOff : sc.pattern[(size_t) g]);
            if (want != sc.pattern[(size_t) g])
            {
                sc.pattern[(size_t) g] = want;
                sequencer.setScene (k, sc);
                ++changedCount;
            }
        }
        done (QString ("PATTERN %1: %2 scene(s) changed").arg (i + 1).arg (changedCount));
    });
    table->setCurrentCell (std::max (0, sequencer.currentPattern (state.group)), 0);
    refresh();
    box->show();
}

// ------------------------------------------------------------ liste des scenes (vue Scenes > List)

void MainWindow::openSceneList()
{
    // L'inverse de la liste des patterns : chaque scene et ses patterns (S1 - AP1, BP3, CP1...)
    if (sceneListDialog)
    {
        sceneListDialog->show();
        sceneListDialog->raise();
        sceneListDialog->activateWindow();
        return;
    }
    auto* box = new QDialog (this);
    sceneListDialog = box;
    box->setAttribute (Qt::WA_DeleteOnClose);
    box->setWindowTitle (tr ("Scenes"));
    box->resize (760, 520);
    auto* col = new QVBoxLayout (box);
    auto* title = new QLabel (tr ("SCENES"));
    title->setObjectName ("section");
    col->addWidget (title);
    auto* table = new QTableWidget (seq::kPatternSlots, 4);
    table->setHorizontalHeaderLabels ({ tr ("Scene"), tr ("Name"), tr ("Patterns (group + pattern)"), tr ("Lock") });
    table->verticalHeader()->hide();
    table->setSelectionBehavior (QAbstractItemView::SelectRows);
    table->setSelectionMode (QAbstractItemView::SingleSelection);
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode (QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode (2, QHeaderView::Stretch);
    col->addWidget (table, 1);
    auto* row = new QHBoxLayout;
    auto button = [&] (const QString& text, const QString& tip)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        row->addWidget (b);
        return b;
    };
    auto* launch = button (tr ("Launch"), tr ("Launch this scene (at the end of the bar if playing)"));
    auto* rename = button (tr ("Rename"), tr ("Short name (8 characters)"));
    auto* copy = button (tr ("Copy"), tr ("Copy this scene"));
    auto* paste = button (tr ("Paste"), tr ("Paste the copied scene into this slot"));
    auto* lock = button (tr ("Lock"), tr ("Lock / unlock: a locked scene launches but no longer changes"));
    auto* erase = button (tr ("Delete"), tr ("Delete this scene"));
    col->addLayout (row);
    auto* hint = new QLabel (tr ("AP1 = group A, pattern 1 · A~ = group A free (keeps its pattern) · double-click = launch · Cmd+Z undoes"));
    hint->setObjectName ("hint");
    col->addWidget (hint);

    auto chosen = [table] { return table->currentRow(); };
    auto refresh = [this, table, launch, rename, copy, paste, lock, erase, chosen]
    {
        const int now = sequencer.currentScene();
        for (int i = 0; i < seq::kPatternSlots; ++i)
        {
            const seq::Scene sc = sequencer.scene (i);
            QStringList parts;
            for (int g = 0; sc.used && g < kGroups; ++g)
            {
                const int v = sc.pattern[(size_t) g];
                if (v >= 0)
                    parts << groupName (g) + QString ("P%1").arg (v + 1);
                else if (v == seq::kFree)
                    parts << groupName (g) + "~";
            }
            const QStringList cells { QString ("S%1").arg (i + 1) + (i == now ? QStringLiteral (" ▶") : QString()),
                                      sc.used ? QString::fromStdString (sc.name) : tr ("(empty)"),
                                      sc.used ? (parts.isEmpty() ? tr ("(nothing plays)") : parts.join (", ")) : QString(),
                                      sc.used && sc.locked ? tr ("locked") : QString() };
            for (int c = 0; c < cells.size(); ++c)
            {
                auto* item = table->item (i, c);
                if (! item)
                    table->setItem (i, c, item = new QTableWidgetItem);
                item->setText (cells[c]);
                if (sc.used)
                    item->setData (Qt::ForegroundRole, QVariant());   // lisible aussi sur la ligne choisie
                else
                    item->setForeground (QColor (90, 90, 100));
            }
        }
        const int i = chosen();
        const seq::Scene sc = i >= 0 ? sequencer.scene (i) : seq::Scene();
        launch->setText (transport->playing() ? tr ("Stop") : tr ("Launch"));
        launch->setEnabled (sc.used || transport->playing());
        copy->setEnabled (sc.used);
        lock->setEnabled (sc.used);
        lock->setText (sc.locked ? tr ("Unlock") : tr ("Lock"));
        rename->setEnabled (sc.used && ! sc.locked);
        erase->setEnabled (sc.used && ! sc.locked);
        paste->setEnabled (i >= 0 && patternBar->clipSceneFull && ! sc.locked);
    };
    sceneListRefresh = refresh;
    connect (box, &QObject::destroyed, this, [this] { sceneListRefresh = nullptr; sceneListDialog = nullptr; });
    connect (table, &QTableWidget::currentCellChanged, box, [refresh] { refresh(); });
    auto done = [this] (const QString& msg)
    {
        patternBar->refresh (true);
        patternsChanged();
        if (! msg.isEmpty())
            toast (msg);
    };
    auto launchIt = [this, chosen, done]
    {
        if (transport->playing())                    // en lecture : Stop
        {
            transport->stop();
            return;
        }
        const int i = chosen();
        if (i < 0 || ! sequencer.scene (i).used)
            return;
        patternBar->chooseScene (i);
        if (! transport->playing())
            transport->play();
        done ({});
    };
    connect (launch, &QPushButton::clicked, box, launchIt);
    connect (table, &QTableWidget::cellDoubleClicked, box, launchIt);
    connect (rename, &QPushButton::clicked, box, [this, chosen, done]
    {
        if (chosen() >= 0)
            patternBar->renameScene (chosen());
        done ({});
    });
    connect (copy, &QPushButton::clicked, box, [this, chosen, refresh]
    {
        const int i = chosen();
        if (i < 0 || ! sequencer.scene (i).used)
            return;
        patternBar->clipScene = sequencer.scene (i);
        patternBar->clipScene.locked = false;
        patternBar->clipSceneFull = true;
        toast (QString ("SCENE %1 copied").arg (i + 1));
        refresh();
    });
    connect (paste, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int i = chosen();
        if (i < 0 || ! patternBar->clipSceneFull || sequencer.scene (i).locked)
            return;
        rememberPatterns (-1, tr ("Paste scene"));
        sequencer.setScene (i, patternBar->clipScene);
        done (QString ("PASTE > SCENE %1").arg (i + 1));
    });
    connect (lock, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int i = chosen();
        seq::Scene sc = i >= 0 ? sequencer.scene (i) : seq::Scene();
        if (! sc.used)
            return;
        rememberPatterns (-1, tr ("Lock scene"));
        sc.locked = ! sc.locked;
        sequencer.setScene (i, sc);
        done (QString ("SCENE %1 %2").arg (i + 1).arg (sc.locked ? "LOCKED" : "UNLOCKED"));
    });
    connect (erase, &QPushButton::clicked, box, [this, chosen, done]
    {
        const int i = chosen();
        if (i < 0 || ! sequencer.scene (i).used || sequencer.scene (i).locked)
            return;
        rememberPatterns (-1, tr ("Delete scene"));
        sequencer.setScene (i, seq::Scene());
        if (sequencer.currentScene() == i)
            sequencer.setCurrentScene (-1);
        done (QString ("SCENE %1 deleted").arg (i + 1));
    });
    table->setCurrentCell (std::max (0, sequencer.currentScene()), 0);
    refresh();
    box->show();
}

// ------------------------------------------------------------ accords User (mode Chords)

void MainWindow::chordPadMenu (int pad, const QPoint& at)
{
    // Clic droit sur un pad en mode Chords : mettre cet accord dans un set User ;
    // dans un set User : copier, coller, effacer l'accord du pad
    const int key = padChordKey (pad);
    const QList<int> notes = key > 0 ? music::chordFor (key, keySettings) : QList<int>();
    const int base = 12 * (state.octave + 1) + keySettings.root;   // comme le pilote
    QMenu menu (this);
    auto* title = menu.addAction (tr ("Pad %1: %2").arg (pad).arg (notes.isEmpty() ? QString ("-") : padChordLabel (pad)));
    title->setEnabled (false);
    menu.addSeparator();
    auto* add = menu.addMenu (tr ("Add this chord to User..."));
    add->setEnabled (! notes.isEmpty());
    for (int b = 0; b < music::kUserBanks; ++b)
    {
        auto* bank = add->addMenu (QString ("User %1").arg (b + 1));
        for (int c = 0; c < 12; ++c)
        {
            const auto& existing = music::userChords()[(size_t) b][(size_t) c];
            QList<int> ex;
            for (int i : existing)
                ex << base + i;
            auto* a = bank->addAction (QString ("Pad %1  %2").arg (c + 1).arg (existing.empty() ? tr ("(empty)") : music::chordName (ex)));
            connect (a, &QAction::triggered, this, [this, b, c, notes, base]
            {
                std::vector<int> intervals;
                for (int n : notes)
                    intervals.push_back (n - base);
                std::sort (intervals.begin(), intervals.end());
                music::userChords()[(size_t) b][(size_t) c] = intervals;
                music::saveUserChords();
                toast (QString ("USER %1 PAD %2 = %3").arg (b + 1).arg (c + 1).arg (music::chordName (QList<int> (notes.begin(), notes.end()))));
                refreshAll();
            });
        }
    }
    const bool user = keySettings.chordMode == 4 && pad <= 12;
    QAction *copy = nullptr, *paste = nullptr, *erase = nullptr;
    if (user)
    {
        menu.addSeparator();
        auto& slot = music::userChords()[(size_t) keySettings.userBank][(size_t) pad - 1];
        copy = menu.addAction (tr ("Copy chord"));
        copy->setEnabled (! slot.empty());
        paste = menu.addAction (tr ("Paste chord here"));
        paste->setEnabled (chordClipFull);
        erase = menu.addAction (tr ("Delete chord"));
        erase->setEnabled (! slot.empty());
    }
    auto* picked = menu.exec (at);
    if (! picked || ! user)
        return;
    auto& slot = music::userChords()[(size_t) keySettings.userBank][(size_t) pad - 1];
    if (picked == copy)
    {
        chordClip = slot;
        chordClipFull = true;
        toast (QString ("CHORD %1 copied").arg (pad));
        return;
    }
    if (picked == paste)
        slot = chordClip;
    else if (picked == erase)
        slot.clear();
    else
        return;
    music::saveUserChords();
    refreshAll();
}

void MainWindow::chordDropMenu (int fp, int tp, const QPoint& at)
{
    // Set User : pad lache sur un pad = Copy / Move / Swap des ACCORDS (jamais des sons)
    if (fp > 12 || tp > 12 || fp == tp)
        return;
    auto& bank = music::userChords()[(size_t) keySettings.userBank];
    QMenu menu (this);
    auto* title = menu.addAction (tr ("User %1: chord %2 > %3").arg (keySettings.userBank + 1).arg (fp).arg (tp));
    title->setEnabled (false);
    menu.addSeparator();
    auto* copy = menu.addAction (tr ("Copy chord here"));
    auto* move = menu.addAction (tr ("Move chord here"));
    auto* swap = menu.addAction (tr ("Swap chords"));
    auto* picked = menu.exec (at);
    auto& a = bank[(size_t) fp - 1];
    auto& b = bank[(size_t) tp - 1];
    if (picked == copy)
        b = a;
    else if (picked == move)
    {
        b = a;
        a.clear();
    }
    else if (picked == swap)
        std::swap (a, b);
    else
        return;
    music::saveUserChords();
    toast (QString ("CHORD %1 %2 %3").arg (fp).arg (picked == swap ? "<>" : ">").arg (tp));
    refreshAll();
}

// ------------------------------------------------------------ vue Song (morceau)

QWidget* MainWindow::buildSong()
{
    // Le morceau : des scenes jouees dans l'ordre (comme le mode ARRANGER du pilote)
    auto* panel = new QWidget;
    auto* col = new QVBoxLayout (panel);
    col->setContentsMargins (6, 4, 6, 4);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel (tr ("SONGS"));
    title->setObjectName ("section");
    head->addWidget (title);
    auto button = [&] (const QString& text, const QString& tip, bool checkable = false)
    {
        auto* b = new QPushButton (text);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        b->setCheckable (checkable);
        if (checkable)
            b->setObjectName ("keys");
        head->addWidget (b);
        return b;
    };
    // Plusieurs songs (versions) : la liste + son menu
    auto* songList = new QComboBox;
    songList->setFocusPolicy (Qt::NoFocus);
    songList->setMinimumWidth (130);
    songList->setToolTip (tr ("The song that plays (and that the Maschine sees)"));
    head->addWidget (songList);
    auto* songsMenuBtn = button (tr ("Song version \u25BE"), tr ("New, duplicate (alternative version), rename, delete a song"));
    songButton = button (tr ("PLAY SONG"), tr ("Song mode: PLAY follows the song (off = patterns and scenes by hand)"), true);
    loopButton = button (tr ("Loop"), tr ("At the end of the song, start again (off = stop)"), true);
    auto* from = button (tr ("▶ From here"), tr ("Play the song from the chosen block"));
    from->hide();                                    // remplace par le curseur libre (clic sur la regle)
    auto* add = button (tr ("+ Scene"), tr ("Add a scene after the chosen block (or drag a scene name from the Scenes view)"));
    auto* dup = button (tr ("Duplicate"), tr ("Copy the chosen block just after it"));
    auto* del = button (tr ("Delete"), tr ("Remove the chosen block from the song"));
    auto* stepBox = new QComboBox;
    stepBox->addItems ({ tr ("Step 1 bar"), tr ("Step 1/2"), tr ("Step 1/3"), tr ("Step 1/4") });
    stepBox->setToolTip (tr ("Length step when dragging the right edge of a block (1/3 bar is rounded to 5 or 6 lines)"));
    stepBox->setFocusPolicy (Qt::NoFocus);
    head->addWidget (stepBox);
    auto* followBtn = button (tr ("Follow"), tr ("The view follows the playhead"), true);
    head->addStretch();
    auto* foot = new QHBoxLayout;                    // en bas : l'aide, puis les zooms
    // Zoom H / V : un curseur chacun, comme dans le Piano Roll
    QSlider *zoomH = nullptr, *zoomV = nullptr;
    auto addZooms = [&]
    {
        auto* box = new QWidget;
        auto* zr = new QHBoxLayout (box);
        zr->setContentsMargins (0, 0, 0, 0);
        zr->setSpacing (6);
        auto* zl = new QLabel (tr ("Zoom  H"));
        zl->setObjectName ("hint");
        auto* vl = new QLabel (tr ("V"));
        vl->setObjectName ("hint");
        zoomH = new QSlider (Qt::Horizontal);
        zoomV = new QSlider (Qt::Horizontal);
        zoomH->setRange (16, 320);
        zoomV->setRange (16, 64);
        for (auto* z : { zoomH, zoomV })
        {
            z->setFixedWidth (110);
            z->setFocusPolicy (Qt::NoFocus);
        }
        zoomH->setToolTip (tr ("Horizontal zoom: bar width (Cmd + wheel)"));
        zoomV->setToolTip (tr ("Vertical zoom: height of the group rows"));
        zr->addWidget (zl);
        zr->addWidget (zoomH);
        zr->addSpacing (8);
        zr->addWidget (vl);
        zr->addWidget (zoomV);
        box->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Preferred);
        foot->addWidget (box);
    };
    col->addLayout (head);
    songView = new SongView (sequencer, state);
    songView->isPlaying = [this] { return transport->playing(); };
    // Liste des scenes, a gauche : on les glisse dans la timeline (double-clic = ajouter)
    struct SceneDragList : QListWidget
    {
        using QListWidget::QListWidget;
        QMimeData* mimeData (const QList<QListWidgetItem*>& items) const override
        {
            auto* m = new QMimeData;
            if (! items.isEmpty())
                m->setData ("application/x-fuzzy-scene", QByteArray::number (items.first()->data (Qt::UserRole).toInt()));
            return m;
        }
        QStringList mimeTypes() const override { return { "application/x-fuzzy-scene" }; }
    };
    songSceneList = new SceneDragList;
    songSceneList->setDragEnabled (true);
    songSceneList->setDragDropMode (QAbstractItemView::DragOnly);
    songSceneList->setFixedWidth (150);
    songSceneList->setToolTip (tr ("Drag a scene into the song (double-click = add after the chosen block)"));
    songSceneListRefresh = [this]
    {
        songSceneList->clear();
        for (int i = 0; i < seq::kPatternSlots; ++i)
        {
            const seq::Scene sc = sequencer.scene (i);
            if (! sc.used)
                continue;
            QPixmap swatch (10, 18);
            swatch.fill (seq::sceneColor (i, sc.color));
            auto* item = new QListWidgetItem (QIcon (swatch), QString ("S%1 %2").arg (i + 1).arg (QString::fromStdString (sc.name)));
            item->setData (Qt::UserRole, i);
            songSceneList->addItem (item);
        }
        if (songSceneList->count() == 0)
        {
            auto* item = new QListWidgetItem (tr ("(no scene yet)"));
            item->setFlags (Qt::NoItemFlags);
            songSceneList->addItem (item);
        }
    };
    songSceneListRefresh();
    connect (songSceneList, &QListWidget::itemDoubleClicked, this, [this] (QListWidgetItem* item)
    {
        if (item->data (Qt::UserRole).isValid())
            addSongScene (item->data (Qt::UserRole).toInt(), -1);
    });
    auto* songScroll = new QScrollArea;              // les lignes des groupes defilent en hauteur
    songScroll->setWidget (songView);
    songScroll->setWidgetResizable (true);
    songScroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);   // en largeur : la molette
    songScroll->setFrameShape (QFrame::NoFrame);
    auto* songArea = new QHBoxLayout;                // la liste des scenes, puis la timeline
    songArea->addWidget (songSceneList);
    songArea->addWidget (songScroll, 1);
    col->addLayout (songArea, 1);
    auto* hint = new QLabel (tr ("click a group cell = its pattern in the scene \u00B7 drag on the ruler = loop zone \u00B7 drag a block = move · drag its right edge = length · double-click = scene · "
                                 "right-click = repeats, length, duplicate, delete · click the ruler = song cursor on a step (Shift = on a beat; Play starts there, Stop = pause) · 1 bar = 16 lines"));
    hint->setObjectName ("hint");
    registerHint (hint, "SONG");
    hint->setWordWrap (true);
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);   // peut retrecir
    hint->setMinimumWidth (0);
    foot->addWidget (hint, 1);
    foot->addStretch (1);                            // l'aide est dans la ligne du bas : zooms a droite
    addZooms();
    col->addLayout (foot);

    songButton->setChecked (sequencer.songMode());
    loopButton->setChecked (sequencer.songLoop());
    connect (songButton, &QPushButton::clicked, this, [this] (bool on) { setSongMode (on); });
    connect (loopButton, &QPushButton::clicked, this, [this] (bool on) { setLoopOn (on); });   // lot 3
    connect (stepBox, &QComboBox::currentIndexChanged, this, [this] (int i)
    {
        songView->step = i == 0 ? 1.0 : i == 1 ? 0.5 : i == 2 ? 1.0 / 3.0 : 0.25;
    });
    followBtn->setChecked (QSettings().value ("song/follow", false).toBool());
    songView->follow = followBtn->isChecked();
    connect (followBtn, &QPushButton::toggled, this, [this] (bool on)
    {
        songView->follow = on;
        QSettings().setValue ("song/follow", on);
    });
    connect (songView, &SongView::loopRegion, this, [this] (int a, int b)
    {
        sequencer.setSongLoopRange (a, b);
        transport->updateMultiLoop();                // lot 3
        if (a >= 0)
            toast (QString ("LOOP BLOCKS %1 - %2%3").arg (a + 1).arg (b + 1).arg (sequencer.songLoop() ? "" : " (turn Loop on)"));
        songView->update();
    });
    connect (songView, &SongView::cellClicked, this, &MainWindow::songCellMenu);
    zoomH->setValue (songView->barWidth());
    zoomV->setValue (songView->laneHeight());
    connect (zoomH, &QSlider::valueChanged, this, [this] (int v) { songView->setBarWidth (v); });
    connect (zoomV, &QSlider::valueChanged, this, [this] (int v) { songView->setLaneHeight (v); });
    connect (songView, &SongView::zoomChanged, this, [this, zoomH]
    {
        const QSignalBlocker block (zoomH);
        zoomH->setValue (songView->barWidth());
    });
    // Songs : liste a jour, choisir, menu
    songsRefresh = [this, songList]
    {
        const QSignalBlocker block (songList);
        songList->clear();
        const auto all = sequencer.allSongs();
        for (const auto& sl : all)
            songList->addItem (QString::fromStdString (sl.name));
        songList->setCurrentIndex (sequencer.currentSong());
        if (loopButton)
            loopButton->setChecked (sequencer.songLoop());
        if (multiLoopButton)
            multiLoopButton->setChecked (sequencer.songLoop());   // lot 3
        songView->selectOnly (0);
    };
    connect (songList, &QComboBox::currentIndexChanged, this, [this] (int i)
    {
        if (i < 0 || i == sequencer.currentSong())
            return;
        rememberPatterns (-1, tr ("Choose song"));
        sequencer.switchSong (i);
        songsRefresh();
        toast (QString ("SONG: %1").arg (QString::fromStdString (sequencer.allSongs()[(size_t) i].name)));
        refreshMaschine();
    });
    connect (songsMenuBtn, &QPushButton::clicked, this, [this, songsMenuBtn]
    {
        auto all = sequencer.allSongs();
        const int cur = sequencer.currentSong();
        QMenu menu (this);
        auto* fresh = menu.addAction (tr ("New song (empty)"));
        auto* dupS = menu.addAction (tr ("Duplicate this song (alternative version)"));
        auto* ren = menu.addAction (tr ("Rename this song..."));
        menu.addSeparator();
        auto* delS = menu.addAction (tr ("Delete this song..."));
        fresh->setEnabled ((int) all.size() < seq::kSongsMax);
        dupS->setEnabled ((int) all.size() < seq::kSongsMax);
        delS->setEnabled (all.size() > 1);
        auto* picked = menu.exec (songsMenuBtn->mapToGlobal (QPoint (0, songsMenuBtn->height())));
        if (! picked)
            return;
        auto askName = [this] (const QString& title, const QString& start, QString& out)
        {
            bool ok = false;
            out = QInputDialog::getText (this, title, tr ("Song name:"), QLineEdit::Normal, start, &ok).trimmed().left (24);
            return ok && ! out.isEmpty();
        };
        QString name;
        if (picked == fresh || picked == dupS)
        {
            if (! askName (picked == fresh ? tr ("New song") : tr ("Duplicate song"),
                           picked == fresh ? QString ("Song %1").arg (all.size() + 1)
                                           : QString::fromStdString (all[(size_t) cur].name) + " B", name))
                return;
            rememberPatterns (-1, tr ("New song"));
            seq::SongSlot sl = picked == dupS ? all[(size_t) cur] : seq::SongSlot();
            sl.name = name.toStdString();
            all.push_back (sl);
            const bool mode = sequencer.songMode();
            sequencer.setAllSongs (all, (int) all.size() - 1);
            sequencer.setSongMode (mode);
        }
        else if (picked == ren)
        {
            if (! askName (tr ("Rename song"), QString::fromStdString (all[(size_t) cur].name), name))
                return;
            rememberPatterns (-1, tr ("Rename song"));
            all[(size_t) cur].name = name.toStdString();
            const bool mode = sequencer.songMode();
            sequencer.setAllSongs (all, cur);
            sequencer.setSongMode (mode);
        }
        else if (picked == delS)
        {
            QMessageBox box (QMessageBox::Question, tr ("Delete song"),
                             tr ("Delete the song \"%1\"?").arg (QString::fromStdString (all[(size_t) cur].name)),
                             QMessageBox::Yes | QMessageBox::Cancel, this);
            box.setDefaultButton (QMessageBox::Cancel);
            if (box.exec() != QMessageBox::Yes)
                return;
            rememberPatterns (-1, tr ("Delete song"));
            all.erase (all.begin() + cur);
            const bool mode = sequencer.songMode();
            sequencer.setAllSongs (all, std::max (0, cur - 1));
            sequencer.setSongMode (mode);
        }
        songsRefresh();
        refreshMaschine();
    });
    songsRefresh();
    connect (songView, &SongView::rulerMenu, this, [this] (const QPoint& at)
    {
        QMenu menu (this);
        int la = -1, lb = -1;
        sequencer.songLoopRange (la, lb);
        auto* clear = menu.addAction (tr ("Clear loop zone"));
        clear->setEnabled (la >= 0);
        if (menu.exec (at) == clear)
        {
            sequencer.setSongLoopRange (-1, -1);
            songView->update();
            toast ("LOOP ZONE CLEARED");
        }
    });
    connect (from, &QPushButton::clicked, this, [this]
    {
        if (sequencer.song().empty())
            return;
        sequencer.songStartFrom (songView->selected);
        setSongMode (true);
        if (! transport->playing())
            transport->play();
    });
    connect (add, &QPushButton::clicked, this, [this, add]
    {
        songSceneMenu (add->mapToGlobal (QPoint (0, add->height())), [this] (int scene) { addSongScene (scene, -1); });
    });
    connect (dup, &QPushButton::clicked, this, [this] { songDuplicateBlocks(); });
    connect (del, &QPushButton::clicked, this, [this] { songDeleteBlocks(); });
    connect (songView, &SongView::cursorAt, this, [this] (int row)
    {
        // Curseur libre : lecture en cours = saut a la fin de la mesure ; sinon Play part d'ici
        if (! sequencer.songMode())                  // le curseur du morceau : le mode SONG s'allume
            setSongMode (true);
        const bool playing = transport->playing() && sequencer.songMode();
        sequencer.songSeekRow (row, playing);
        const int bar = row / seq::kRowsPerBar + 1, beat = row % seq::kRowsPerBar / 4 + 1;
        toast (QString ("SONG CURSOR %1.%2%3").arg (bar).arg (beat).arg (playing ? " (next bar)" : ""));
        refreshCounter (counterRow);
        songView->update();
    });
    connect (songView, &SongView::startFrom, this, [this] (int i)
    {
        songView->selectOnly (i);
        const bool playing = transport->playing() && sequencer.songMode();
        sequencer.songStartFrom (i, playing);        // en lecture : a la fin de la mesure, sans a-coup
        toast (QString ("SONG FROM BLOCK %1%2").arg (i + 1).arg (playing ? " (next bar)" : ""));
    });
    connect (songView, &SongView::moveEntries, this, [this] (const QList<int>& list, int before, bool copy)
    {
        // Deplacer (ou copier, Option) plusieurs blocs : ils arrivent ensemble, dans leur ordre
        if (list.isEmpty())
            return;
        int at = before;
        songEdit (copy ? tr ("Copy blocks") : tr ("Move blocks"), [list, &at, copy] (std::vector<seq::SongEntry>& s)
        {
            std::vector<seq::SongEntry> moved;
            for (int i : list)
                moved.push_back (s[(size_t) i]);
            if (! copy)
            {
                for (int k = (int) list.size() - 1; k >= 0; --k)
                {
                    if (list[k] < at)
                        --at;
                    s.erase (s.begin() + list[k]);
                }
            }
            at = std::clamp (at, 0, (int) s.size());
            if ((int) (s.size() + moved.size()) > seq::kSongMax)
                moved.resize ((size_t) std::max (0, seq::kSongMax - (int) s.size()));
            s.insert (s.begin() + at, moved.begin(), moved.end());
        });
        songView->chosen.clear();
        for (int k = 0; k < list.size(); ++k)
            songView->chosen.insert (at + k);
        songView->selected = at;
        songView->update();
    });
    connect (songView, &SongView::laneSelected, this, [this] (int g) { selectGroup (g); songView->update(); });   // clic sur le nom
    connect (songView, &SongView::laneMuteSolo, this, [this] (int g, bool solo)
    {
        auto& flag = solo ? state.groupSolo[(size_t) g] : state.groupMute[(size_t) g];
        flag = ! flag;
        refreshMuteSolo();
        songView->update();
    });
    songView->bpm = [this] { return bpmBox ? (double) bpmBox->value() : 120.0; };
    connect (songView, &SongView::lengthChanged, this, [this] (int i, double bars)
    {
        songEdit (tr ("Block length"), [i, bars] (std::vector<seq::SongEntry>& s)
        {
            if (i >= 0 && i < (int) s.size())
                s[(size_t) i].bars = bars;           // longueur fixe, en mesures
        });
        toast (QString ("BLOCK %1: %2 BARS").arg (i + 1).arg (bars));
    });
    connect (songView, &SongView::insertScene, this, [this] (int scene, int before) { addSongScene (scene, before); });
    connect (songView, &SongView::chooseScene, this, [this] (int i, const QPoint& at)
    {
        songSceneMenu (at, [this, i] (int scene)
        {
            songEdit (tr ("Block scene"), [i, scene] (std::vector<seq::SongEntry>& s)
            {
                if (i >= 0 && i < (int) s.size())
                    s[(size_t) i].scene = scene;
            });
        });
    });
    connect (songView, &SongView::emptyMenu, this, [this] (const QPoint& at)
    {
        songSceneMenu (at, [this] (int scene) { addSongScene (scene, (int) sequencer.song().size()); });
    });
    connect (songView, &SongView::entryMenu, this, [this] (int i, const QPoint& at)
    {
        const auto song = sequencer.song();
        if (i < 0 || i >= (int) song.size())
            return;
        const seq::SongEntry e = song[(size_t) i];
        QMenu menu (this);
        auto* t = menu.addAction (QString ("Block %1: S%2").arg (i + 1).arg (e.scene + 1));
        t->setEnabled (false);
        menu.addSeparator();
        auto* reps = menu.addMenu (tr ("Repeats (length follows the scene)"));
        for (double r : { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0 })
        {
            auto* a = reps->addAction (QString::fromUtf8 ("×%1").arg (r));
            a->setCheckable (true);
            a->setChecked (e.bars <= 0 && e.repeats == r);
            connect (a, &QAction::triggered, this, [this, i, r]
            {
                songEdit (tr ("Block repeats"), [i, r] (std::vector<seq::SongEntry>& s)
                {
                    s[(size_t) i].repeats = r;
                    s[(size_t) i].bars = 0;          // longueur automatique
                });
            });
        }
        auto* lengths = menu.addMenu (tr ("Fixed length (bars)"));
        for (double b : { 0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0, 32.0 })
        {
            auto* a = lengths->addAction (QString ("%1").arg (b));
            a->setCheckable (true);
            a->setChecked (e.bars == b);
            connect (a, &QAction::triggered, this, [this, i, b]
            {
                songEdit (tr ("Block length"), [i, b] (std::vector<seq::SongEntry>& s) { s[(size_t) i].bars = b; });
            });
        }
        auto* autoLen = menu.addAction (tr ("Length auto (scene x repeats)"));
        autoLen->setEnabled (e.bars > 0);
        menu.addSeparator();
        auto* change = menu.addAction (tr ("Change scene..."));
        auto* copyScene = menu.addAction (tr ("New scene from this one (copy)"));
        auto* renameScene = menu.addAction (tr ("Rename scene S%1...").arg (e.scene + 1));
        sceneColorMenu (menu.addMenu (tr ("Scene S%1 color").arg (e.scene + 1)), e.scene);
        auto* before = menu.addAction (tr ("Insert a scene before..."));
        auto* dupA = menu.addAction (tr ("Duplicate"));
        auto* play = menu.addAction (tr ("Play from here"));
        menu.addSeparator();
        auto* delA = menu.addAction (tr ("Delete"));
        auto* picked = menu.exec (at);
        if (picked == autoLen)
            songEdit (tr ("Block length"), [i] (std::vector<seq::SongEntry>& s) { s[(size_t) i].bars = 0; });
        else if (picked == change)
            emit songView->chooseScene (i, at);
        else if (picked == renameScene)
        {
            patternBar->renameScene (e.scene);       // verrouillee : refuse
            patternsChanged();
            songView->update();
        }
        else if (picked == copyScene)
        {
            const int to = freeScene();
            if (to < 0)
            {
                toast ("No free scene slot");
                return;
            }
            rememberPatterns (-1, tr ("New scene"));
            seq::Scene sc = sequencer.scene (e.scene);
            sc.locked = false;
            sequencer.setScene (to, sc);
            std::vector<seq::SongEntry> s = sequencer.song();
            s[(size_t) i].scene = to;
            sequencer.setSong (s);
            patternBar->refresh (true);
            patternsChanged();
            songView->update();
            toast (QString ("BLOCK %1 = NEW SCENE S%2 (copy of S%3)").arg (i + 1).arg (to + 1).arg (e.scene + 1));
        }
        else if (picked == before)
            songSceneMenu (at, [this, i] (int scene) { addSongScene (scene, i); });
        else if (picked == dupA)
            songDuplicateBlocks();
        else if (picked == play)
        {
            sequencer.songStartFrom (i);
            setSongMode (true);
            if (! transport->playing())
                transport->play();
        }
        else if (picked == delA)
            songDeleteBlocks();
    });
    connect (transport, &Transport::row, songView, [this] { songView->followPlayhead(); songView->update(); });
    return panel;
}

void MainWindow::songEdit (const QString& label, const std::function<void (std::vector<seq::SongEntry>&)>& change)
{
    // Toute modification du morceau passe ici : Cmd+Z la defait
    rememberPatterns (-1, label);
    std::vector<seq::SongEntry> s = sequencer.song();
    change (s);
    sequencer.setSong (s);
    if (songView)
    {
        songView->selected = std::clamp (songView->selected, 0, std::max (0, (int) s.size() - 1));
        songView->update();
    }
    refreshMaschine();
}

void MainWindow::setSongMode (bool on)
{
    sequencer.setSongMode (on);
    for (auto* b : { songButton, songTransportButton })
        if (b)
        {
            const QSignalBlocker block (b);
            b->setChecked (on);
        }
    if (songView)
        songView->update();
    toast (on ? "SONG MODE ON: PLAY follows the song" : "SONG MODE OFF");
    refreshMaschine();
}

void MainWindow::addSongScene (int scene, int before)
{
    if (scene < 0 || scene >= seq::kPatternSlots || ! sequencer.scene (scene).used)
    {
        toast ("Empty scene (make it in Scenes)");
        return;
    }
    if ((int) sequencer.song().size() >= seq::kSongMax)
    {
        toast (QString ("%1 blocks maximum").arg (seq::kSongMax));
        return;
    }
    const int n = (int) sequencer.song().size();
    const int at = before >= 0 ? std::clamp (before, 0, n) : (n == 0 ? 0 : std::clamp (songView->selected + 1, 0, n));
    songEdit (tr ("Add scene to song"), [scene, at] (std::vector<seq::SongEntry>& s)
    {
        seq::SongEntry e;
        e.scene = scene;
        s.insert (s.begin() + at, e);
    });
    songView->selectOnly (at);
    toast (QString ("SONG + S%1").arg (scene + 1));
}

void MainWindow::songSceneMenu (const QPoint& at, const std::function<void (int)>& picked)
{
    // Nouvelle scene (vide, ou ce qui joue), puis les scenes faites (nom et ce qu'elles jouent)
    QMenu menu (this);
    auto* empty = menu.addAction (tr ("New empty scene"));
    auto* playing = menu.addAction (tr ("New scene from what's playing"));
    connect (empty, &QAction::triggered, this, [this, picked] { const int i = newScene (false); if (i >= 0) picked (i); });
    connect (playing, &QAction::triggered, this, [this, picked] { const int i = newScene (true); if (i >= 0) picked (i); });
    menu.addSeparator();
    int count = 0;
    for (int i = 0; i < seq::kPatternSlots; ++i)
    {
        const seq::Scene sc = sequencer.scene (i);
        if (! sc.used)
            continue;
        QStringList parts;
        for (int g = 0; g < kGroups; ++g)
            if (sc.pattern[(size_t) g] >= 0)
                parts << groupName (g) + QString ("P%1").arg (sc.pattern[(size_t) g] + 1);
        auto* a = menu.addAction (QString ("S%1 %2   %3").arg (i + 1).arg (QString::fromStdString (sc.name)).arg (parts.join (", ")));
        connect (a, &QAction::triggered, this, [picked, i] { picked (i); });
        ++count;
    }
    Q_UNUSED (count);
    menu.exec (at);
}

// ------------------------------------------------------------ Maschine en mode ARRANGER (vue Song)

bool MainWindow::arrangerButton (const QString& name)
{
    // Comme le pilote : ecran 5 SONG, 6 GO, 7 LOOP, 3 HALF ; ERASE / DUPLICATE sur le bloc ;
    // < > : banque des scenes des pads
    const int sel = songView->selected;
    const int n = (int) sequencer.song().size();
    if (name == "screen_5")
        setSongMode (! sequencer.songMode());
    else if (name == "screen_6" && n > 0)            // GO : jouer depuis le bloc choisi
    {
        sequencer.songStartFrom (sel);
        setSongMode (true);
        if (! transport->playing())
            transport->play();
    }
    else if (name == "screen_7")
    {
        setLoopOn (! sequencer.songLoop());          // lot 3 : Song + Multi
    }
    else if (name == "screen_3")
    {
        songHalf = ! songHalf;
        toast (songHalf ? "HALF: by 0.5" : "HALF off: by 1");
    }
    else if (name == "erase" && n > 0)
        songEdit (tr ("Delete block"), [sel] (std::vector<seq::SongEntry>& s) { s.erase (s.begin() + sel); });
    else if (name == "duplicate" && n > 0 && ! maschine->property ("shiftHeld").toBool())
    {
        songEdit (tr ("Duplicate block"), [sel] (std::vector<seq::SongEntry>& s)
        {
            if ((int) s.size() < seq::kSongMax)
                s.insert (s.begin() + sel + 1, s[(size_t) sel]);
        });
        songView->selectOnly (sel + 1);
    }
    else if (name == "nav_prev" || name == "nav_next")
    {
        patternBar->sceneBank = std::clamp (patternBar->sceneBank + (name == "nav_next" ? 1 : -1), 0, 3);
        patternBar->refresh (true);
        toast (QString ("SCENES BANK %1").arg (patternBar->sceneBank + 1));
    }
    else
        return false;
    songView->update();
    refreshMaschine();
    return true;
}

void MainWindow::arrangerKnob (int index, int delta)
{
    // 1 bloc choisi, 2 sa scene, 3 repetitions, 4 longueur en mesures (pas a pas, comme le pilote)
    int& acc = songKnobAcc[(size_t) index];
    acc += delta;
    const int steps = acc / 8;
    acc %= 8;
    const auto song = sequencer.song();
    if (! steps || song.empty())
        return;
    const int sel = std::clamp (songView->selected, 0, (int) song.size() - 1);
    const double unit = songHalf ? 0.5 : 1;
    if (index == 0)
    {
        songView->selectOnly (std::clamp (sel + steps, 0, (int) song.size() - 1));
        toast (QString ("BLOCK %1  S%2").arg (songView->selected + 1).arg (song[(size_t) songView->selected].scene + 1));
    }
    else if (index == 1)                             // scene suivante / precedente (faites seulement)
    {
        int sc = song[(size_t) sel].scene;
        for (int k = 0; k < std::abs (steps); ++k)
            for (int t = 1; t <= seq::kPatternSlots; ++t)
            {
                const int c = ((sc + (steps > 0 ? t : -t)) % seq::kPatternSlots + seq::kPatternSlots) % seq::kPatternSlots;
                if (sequencer.scene (c).used)
                {
                    sc = c;
                    break;
                }
            }
        songEdit (tr ("Block scene"), [sel, sc] (std::vector<seq::SongEntry>& s) { s[(size_t) sel].scene = sc; });
        toast (QString ("BLOCK %1 = S%2").arg (sel + 1).arg (sc + 1));
    }
    else if (index == 2)
    {
        const double r = std::clamp (song[(size_t) sel].repeats + steps * unit, 0.5, 16.0);
        songEdit (tr ("Block repeats"), [sel, r] (std::vector<seq::SongEntry>& s) { s[(size_t) sel].repeats = r; s[(size_t) sel].bars = 0; });
        toast (QString::fromUtf8 ("BLOCK %1 ×%2").arg (sel + 1).arg (r));
    }
    else
    {
        const seq::SongEntry e = song[(size_t) sel];
        const double now = e.bars > 0 ? e.bars : sequencer.entryRows (e) / double (seq::kRowsPerBar);
        const double b = std::clamp (std::round ((now + steps * unit) * 2) / 2, 0.5, 64.0);
        songEdit (tr ("Block length"), [sel, b] (std::vector<seq::SongEntry>& s) { s[(size_t) sel].bars = b; });
        toast (QString ("BLOCK %1: %2 BARS").arg (sel + 1).arg (b));
    }
    songView->update();
}

int MainWindow::freeScene() const
{
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (! sequencer.scene (i).used)
            return i;
    return -1;
}

int MainWindow::newScene (bool fromPlaying)
{
    const int i = freeScene();
    if (i < 0)
    {
        toast ("No free scene slot");
        return -1;
    }
    rememberPatterns (-1, tr ("New scene"));
    seq::Scene sc;
    sc.used = true;
    if (fromPlaying)                                 // ce qui joue maintenant (eteint = Off)
        for (int g = 0; g < kGroups; ++g)
            sc.pattern[(size_t) g] = sequencer.groupOff (g) ? (int) seq::kOff : sequencer.currentPattern (g);
    else
        sc.pattern.fill (seq::kOff);
    sequencer.setScene (i, sc);
    patternBar->refresh (true);
    patternsChanged();
    toast (QString ("NEW SCENE S%1").arg (i + 1));
    return i;
}

void MainWindow::songCellMenu (int entry, int g, const QPoint& at)
{
    // Case groupe x bloc de la vue Song : le pattern de ce groupe dans la scene du bloc.
    // La scene peut servir a plusieurs blocs : « Only this block » en fait une copie pour ce bloc.
    const auto song = sequencer.song();
    if (entry < 0 || entry >= (int) song.size())
        return;
    const int sc = song[(size_t) entry].scene;
    const seq::Scene scene = sequencer.scene (sc);
    if (! scene.used)
    {
        toast ("Empty scene");
        return;
    }
    QStringList users;
    for (int i = 0; i < (int) song.size(); ++i)
        if (song[(size_t) i].scene == sc)
            users << QString::number (i + 1);
    constexpr int kNew = -100;
    auto apply = [this, entry, g, sc] (int value, bool onlyThis)
    {
        seq::Scene target = sequencer.scene (sc);
        int where = sc;
        std::vector<seq::SongEntry> s = sequencer.song();
        int usersCount = 0;
        for (const auto& e : s)
            usersCount += e.scene == sc ? 1 : 0;
        if (target.locked && ! onlyThis)
        {
            toast (QString ("SCENE %1 is locked (use \"Only this block\")").arg (sc + 1));
            return;
        }
        rememberPatterns (g, tr ("Pattern in scene"));
        if (value == kNew)                           // nouveau pattern vide dans le groupe
        {
            value = -1;
            for (int k = 0; k < seq::kPatternSlots && value < 0; ++k)
                if (! sequencer.hasPattern (g, k))
                    value = k;
            if (value < 0)
            {
                toast ("No free pattern slot");
                return;
            }
            seq::Pattern p;
            p.length = std::min (seq::kMaxRows, sequencer.sceneRows (sc));   // la longueur de la scene
            sequencer.setPatternAt (g, value, p);
        }
        if (onlyThis && (usersCount > 1 || target.locked))   // une copie de la scene, pour ce bloc seul
        {
            where = freeScene();
            if (where < 0)
            {
                toast ("No free scene slot");
                return;
            }
            target.locked = false;
            s[(size_t) entry].scene = where;
            sequencer.setSong (s);
        }
        target.pattern[(size_t) g] = value;
        sequencer.setScene (where, target);
        patternBar->refresh (true);
        patternsChanged();
        songView->update();
        toast (QString ("S%1 %2 = %3").arg (where + 1).arg (groupName (g))
                   .arg (value >= 0 ? PatternBar::patternName (sequencer, g, value) : value == seq::kFree ? QString ("free") : QString ("off")));
    };
    QMenu menu (this);
    auto* title = menu.addAction (tr ("Block %1 · S%2 · group %3").arg (entry + 1).arg (sc + 1).arg (groupTitle (state, g)));
    title->setEnabled (false);
    if (users.size() > 1)
    {
        auto* note = menu.addAction (tr ("S%1 is used by blocks %2: changes apply to all").arg (sc + 1).arg (users.join (", ")));
        note->setEnabled (false);
    }
    if (scene.locked)
    {
        auto* note = menu.addAction (tr ("S%1 is locked: use \"Only this block\"").arg (sc + 1));
        note->setEnabled (false);
    }
    menu.addSeparator();
    auto fill = [&] (QMenu* m, bool onlyThis)
    {
        const int now = scene.pattern[(size_t) g];
        for (int k = 0; k < seq::kPatternSlots; ++k)
            if (sequencer.hasPattern (g, k))
            {
                auto* a = m->addAction (groupName (g) + QString ("P%1  %2").arg (k + 1).arg (PatternBar::patternName (sequencer, g, k)));
                a->setCheckable (true);
                a->setChecked (now == k);
                a->setEnabled (onlyThis || ! scene.locked);
                connect (a, &QAction::triggered, this, [apply, k, onlyThis] { apply (k, onlyThis); });
            }
        m->addSeparator();
        auto* fresh = m->addAction (tr ("New pattern (empty)"));
        fresh->setEnabled (onlyThis || ! scene.locked);
        connect (fresh, &QAction::triggered, this, [apply, onlyThis] { apply (kNew, onlyThis); });
        auto* off = m->addAction (tr ("Off (remove from the scene)"));
        off->setCheckable (true);
        off->setChecked (now == seq::kOff);
        off->setEnabled (onlyThis || ! scene.locked);
        connect (off, &QAction::triggered, this, [apply, onlyThis] { apply (seq::kOff, onlyThis); });
        auto* free = m->addAction (tr ("Free (the group keeps its pattern)"));
        free->setCheckable (true);
        free->setChecked (now == seq::kFree);
        free->setEnabled (onlyThis || ! scene.locked);
        connect (free, &QAction::triggered, this, [apply, onlyThis] { apply (seq::kFree, onlyThis); });
    };
    fill (&menu, false);
    if (scene.pattern[(size_t) g] >= 0)               // renommer le pattern de cette case
    {
        const int pi = scene.pattern[(size_t) g];
        menu.addSeparator();
        connect (menu.addAction (tr ("Rename pattern %1...").arg (PatternBar::patternName (sequencer, g, pi))), &QAction::triggered, this,
                 [this, g, pi]
        {
            patternBar->renamePattern (g, pi);
            patternsChanged();
            songView->update();
        });
    }
    if (users.size() > 1 || scene.locked)
    {
        menu.addSeparator();
        fill (menu.addMenu (tr ("Only this block (new scene)...")), true);
    }
    menu.exec (at);
}

// ------------------------------------------------------------ ligne d'aide

void MainWindow::registerHint (QLabel* hint, const QString& view)
{
    // Les aides des vues ne prennent plus de place dans les barres : elles vont dans la ligne d'aide
    hint->hide();
    helps.push_back ({ hint, view });
}

void MainWindow::showHelpFor (QWidget* w)
{
    auto dockOf = [] (QWidget* x) -> QWidget*
    {
        while (x && ! qobject_cast<QDockWidget*> (x))
            x = x->parentWidget();
        return x;
    };
    QWidget* dock = dockOf (w);
    if (! dock)
        return;
    for (const auto& h : helps)
    {
        if (! h.label || dockOf (h.label) != dock || ! h.label->parentWidget() || ! h.label->parentWidget()->isVisible())
            continue;
        // « action = effet · ... » : la vue en blanc, les actions en orange pale, le reste en gris clair
        QStringList parts;
        for (QString part : h.label->text().split (QChar (0x00B7), Qt::SkipEmptyParts))
        {
            part = part.trimmed().toHtmlEscaped();
            const int eq = (int) part.indexOf (" = ");
            parts << (eq > 0 ? QString ("<span style='color:#f5c9a0'>%1</span> = %2").arg (part.left (eq), part.mid (eq + 3)) : part);
        }
        helpLine->setText (QString ("<b style='color:#ffffff'>%1</b>&nbsp;&nbsp;&nbsp;%2")
                               .arg (h.view.toHtmlEscaped(), parts.join (" <span style='color:#66666e'>&middot;</span> ")));
        return;
    }
}

void MainWindow::showShortcuts()
{
    // Help > Keyboard shortcuts : la liste, en un coup d'oeil
#ifdef Q_OS_MACOS
    const QString mod = "Cmd";
#else
    const QString mod = "Ctrl";
#endif
    QMessageBox box (this);
    box.setWindowTitle (tr ("Keyboard shortcuts"));
    box.setTextFormat (Qt::RichText);
    box.setText (QString ("<table cellspacing=4>"
        "<tr><td><b>Space</b></td><td>Play / pause</td></tr>"
        "<tr><td><b>%1+Z / %1+Shift+Z</b></td><td>Undo / redo</td></tr>"
        "<tr><td><b>%1+C / X / V</b></td><td>Copy / cut / paste (pads, groups, notes: last clicked area)</td></tr>"
        "<tr><td><b>%1+S / %1+O / %1+N</b></td><td>Save / open / new project</td></tr>"
        "<tr><td><b>%1+,</b></td><td>Settings</td></tr>"
        "<tr><td><b>%1+1 / %1+2</b></td><td>Show Pads / Groups</td></tr>"
        "<tr><td><b>%1+I</b></td><td>Status window</td></tr>"
        "<tr><td><b>%1+U</b></td><td>Sound tab</td></tr>"
        "<tr><td><b>F12</b></td><td>Display diagnostics</td></tr>"
        "<tr><td><b>W / X (Z / X)</b></td><td>Octave - / + (PC keys)</td></tr>"
        "<tr><td><b>C / V</b></td><td>Velocity - / + (PC keys)</td></tr>"
        "<tr><td><b>Enter</b></td><td>Edit a cell (Pattern, Tracker)</td></tr>"
        "<tr><td><b>Del</b></td><td>Erase the selection</td></tr>"
        "<tr><td><b>%1 + wheel</b></td><td>Zoom (Song) / value (Tracker)</td></tr>"
        "</table>").arg (mod));
    box.exec();
}

// ------------------------------------------------------------ Song : blocs choisis, clavier, couleurs

void MainWindow::songDuplicateBlocks()
{
    const QList<int> list = songView->chosenList();
    if (list.isEmpty())
        return;
    const int at = list.last() + 1;
    songEdit (tr ("Duplicate blocks"), [list, at] (std::vector<seq::SongEntry>& s)
    {
        std::vector<seq::SongEntry> copy;
        for (int i : list)
            copy.push_back (s[(size_t) i]);
        if ((int) (s.size() + copy.size()) > seq::kSongMax)
            copy.resize ((size_t) std::max (0, seq::kSongMax - (int) s.size()));
        s.insert (s.begin() + std::min (at, (int) s.size()), copy.begin(), copy.end());
    });
    songView->chosen.clear();
    for (int k = 0; k < list.size(); ++k)
        songView->chosen.insert (at + k);
    songView->selected = at;
    songView->update();
}

void MainWindow::songDeleteBlocks()
{
    const QList<int> list = songView->chosenList();
    if (list.isEmpty())
        return;
    songEdit (list.size() > 1 ? tr ("Delete blocks") : tr ("Delete block"), [list] (std::vector<seq::SongEntry>& s)
    {
        for (int k = (int) list.size() - 1; k >= 0; --k)
            if (list[k] < (int) s.size())
                s.erase (s.begin() + list[k]);
    });
    songView->selectOnly (std::max (0, list.first() - 1));
    toast (QString ("%1 BLOCK(S) DELETED").arg (list.size()));
}

void MainWindow::songCopyBlocks (bool cut)
{
    const auto song = sequencer.song();
    songClip.clear();
    for (int i : songView->chosenList())
        songClip.push_back (song[(size_t) i]);
    toast (QString ("%1 BLOCK(S) %2").arg (songClip.size()).arg (cut ? "CUT" : "COPIED"));
    if (cut)
        songDeleteBlocks();
}

void MainWindow::songPasteBlocks()
{
    if (songClip.empty())
        return;
    const int n = (int) sequencer.song().size();
    const int at = n == 0 ? 0 : std::clamp (songView->selected + 1, 0, n);
    const auto clip = songClip;
    songEdit (tr ("Paste blocks"), [clip, at] (std::vector<seq::SongEntry>& s)
    {
        auto add = clip;
        if ((int) (s.size() + add.size()) > seq::kSongMax)
            add.resize ((size_t) std::max (0, seq::kSongMax - (int) s.size()));
        s.insert (s.begin() + std::min (at, (int) s.size()), add.begin(), add.end());
    });
    songView->chosen.clear();
    for (int k = 0; k < (int) clip.size(); ++k)
        songView->chosen.insert (at + k);
    songView->selected = at;
    songView->update();
}

bool MainWindow::songKey (QKeyEvent* e)
{
    // La Song a la main (derniere zone cliquee, vue montree) : Del, fleches, Entree
    const int n = (int) sequencer.song().size();
    switch (e->key())
    {
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            songDeleteBlocks();
            return true;
        case Qt::Key_Left:
        case Qt::Key_Right:
            if (n > 0)
            {
                songView->selectOnly (std::clamp (songView->selected + (e->key() == Qt::Key_Right ? 1 : -1), 0, n - 1));
                emit songView->selectedChanged (songView->selected);
            }
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (n > 0)
            {
                sequencer.songStartFrom (songView->selected, transport->playing() && sequencer.songMode());
                setSongMode (true);
                if (! transport->playing())
                    transport->play();
            }
            return true;
        default:
            return false;
    }
}

void MainWindow::sceneColorMenu (QMenu* menu, int scene)
{
    // 12 teintes + automatique ; s'applique aux vues Song et Scenes
    const seq::Scene sc = sequencer.scene (scene);
    auto* autoA = menu->addAction (tr ("Automatic"));
    autoA->setCheckable (true);
    autoA->setChecked (sc.color < 0);
    connect (autoA, &QAction::triggered, this, [this, scene]
    {
        seq::Scene s = sequencer.scene (scene);
        rememberPatterns (-1, tr ("Scene color"));
        s.color = -1;
        sequencer.setScene (scene, s);
        patternsChanged();
        songView->update();
    });
    static const char* names[12] { "Red", "Orange", "Yellow", "Lime", "Green", "Teal", "Cyan", "Sky", "Blue", "Violet", "Magenta", "Pink" };
    for (int k = 0; k < 12; ++k)
    {
        const int hue = k * 30;
        QPixmap swatch (14, 14);
        swatch.fill (seq::sceneColor (0, hue));
        auto* a = menu->addAction (QIcon (swatch), names[k]);
        a->setCheckable (true);
        a->setChecked (sc.color == hue);
        connect (a, &QAction::triggered, this, [this, scene, hue]
        {
            seq::Scene s = sequencer.scene (scene);
            rememberPatterns (-1, tr ("Scene color"));
            s.color = hue;
            sequencer.setScene (scene, s);
            patternsChanged();
            songView->update();
        });
    }
}

void MainWindow::groupContextMenu (int g, const QPoint& at)
{
    // Clic droit sur un groupe (bloc Groups, colonne des groupes) : Mute / Solo, copier, coller,
    // renommer, exporter / importer
    const int count = (int) groupTargets (g).size();
    const bool several = count > 1;              // groupes choisis : « Mute 3 groups »...
    QMenu menu (this);
    QAction* chosen = nullptr;
    QList<QAction*> items;
    for (const bool solo : { false, true })
    {
        const bool on = solo ? state.groupSolo[(size_t) g].load() : state.groupMute[(size_t) g].load();
        auto* button = new QPushButton ((on ? QStringLiteral ("\u2713 ") : QStringLiteral ("   "))
                                        + (solo ? "Solo " : "Mute ") + (several ? QString ("%1 groups").arg (count) : groupName (g)));
        button->setFlat (true);
        button->setStyleSheet (QString ("QPushButton { color: %1; text-align: left; padding: 5px 14px; border: none; font-weight: bold; }"
                                        "QPushButton:hover { background: #2c2c36; }").arg (solo ? "#e8c040" : "#6088d2"));
        auto* action = new QWidgetAction (&menu);
        action->setDefaultWidget (button);
        menu.addAction (action);
        items << action;
        connect (button, &QPushButton::clicked, &menu, [&menu, &chosen, action] { chosen = action; menu.close(); });
    }
    menu.addSeparator();
    const QList<int> targets = groupTargets (g);
    QStringList names;
    for (int t : targets)
        names << groupName (t);
    auto* copyGroup = menu.addAction (several ? tr ("Copy %1 groups").arg (count) : tr ("Copy Group %1").arg (groupName (g)));
    auto* cutGroup = menu.addAction (several ? tr ("Cut %1 groups (move)").arg (count) : tr ("Cut Group %1 (move)").arg (groupName (g)));
    // V6d : le groupe part avec ses effets et ceux de ses 16 sons
    auto* copyGroupFx = menu.addAction (several ? tr ("Copy %1 groups with FX").arg (count)
                                                : tr ("Copy Group %1 with FX").arg (groupName (g)));
    QStringList clipNames;
    for (int t : groupClips)
        clipNames << groupName (t);
    auto* pasteGroup = menu.addAction (groupClips.empty() ? tr ("Paste Group")
                                       : groupClips.size() > 1 ? tr ("Paste %1 groups here").arg (groupClips.size()) : tr ("Paste Group %1 here").arg (clipNames.join (" ")));
    pasteGroup->setEnabled (! groupClips.empty() && ! (groupClips.size() == 1 && groupClips[0] == g));
    // V6d1 : vider le groupe (avec confirmation)
    auto* deleteGroup = menu.addAction (several ? tr ("Delete %1 groups...").arg (count) : tr ("Delete Group %1...").arg (groupName (g)));
    menu.addSeparator();
    auto* renameAction = menu.addAction (tr ("Rename Group %1...").arg (groupName (g)));
    auto* exportAction = menu.addAction (tr ("Export Group %1...").arg (groupName (g)));
    auto* importAction = menu.addAction (tr ("Import Group into %1...").arg (groupName (g)));
    auto* picked = menu.exec (at);
    if (chosen)
    {
        // Mute / Solo : tous les groupes choisis comme celui-ci
        const bool solo = chosen == items[1];
        const bool on = ! (solo ? state.groupSolo[(size_t) g].load() : state.groupMute[(size_t) g].load());
        for (int t : targets)
            (solo ? state.groupSolo : state.groupMute)[(size_t) t] = on;
        refreshMuteSolo();
    }
    else if (picked == copyGroup || picked == cutGroup || picked == copyGroupFx)   // V6d1 : « with FX » oublie
        copyGroups (targets, picked == cutGroup, picked == copyGroupFx);
    else if (picked == deleteGroup)
        deleteGroups (targets, true);
    else if (picked == pasteGroup)
        pasteGroups (g);
    else if (picked == renameAction)
        renameGroup (g);
    else if (picked == exportAction || picked == importAction)
    {
        if (g != state.group)                    // le groupe du clic devient le groupe choisi
            selectGroup (g);
        picked == exportAction ? exportGroup() : importGroup();
    }
}

// ------------------------------------------------------------ colonne des groupes (a gauche)

namespace
{
// 16 cases carrees (4 x 4) qui suivent la largeur (et la hauteur) du panneau
class SquareGrid : public QWidget
{
public:
    std::array<QPushButton*, 16> cells {};
    explicit SquareGrid (QWidget* parent = nullptr) : QWidget (parent)
    {
        setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumSize (4 * 24 + 9, 4 * 24 + 9);
    }
    QSize sizeHint() const override { return { 200, 200 }; }
protected:
    void resizeEvent (QResizeEvent*) override
    {
        const int gap = 3;
        const int side = std::max (16, std::min ((width() - 3 * gap) / 4, (height() - 3 * gap) / 4));
        const int x0 = (width() - (4 * side + 3 * gap)) / 2;
        for (int k = 0; k < 16; ++k)
            if (cells[(size_t) k])
                cells[(size_t) k]->setGeometry (x0 + (k % 4) * (side + gap), (k / 4) * (side + gap), side, side);
    }
};
} // namespace

QWidget* MainWindow::buildGroupColumn()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    col->setContentsMargins (6, 4, 6, 4);
    col->setSpacing (3);
    auto* head = new QHBoxLayout;
    head->addWidget (muteSoloRow (colUnmute, colUnsolo, true));
    head->addStretch();
    col->addLayout (head);
    // Une ligne par groupe : M, S, nom (clic = choisir ; clic droit = menu ; glisser = copier / deplacer)
    struct Row { QPushButton *m, *s, *name; };
    auto rows = std::make_shared<std::array<Row, kGroups>>();
    for (int g = 0; g < kGroups; ++g)
    {
        auto* line = new QHBoxLayout;
        line->setSpacing (3);
        Row r;
        r.m = new QPushButton ("M");
        r.s = new QPushButton ("S");
        for (auto* b : { r.m, r.s })
        {
            b->setFixedWidth (20);                   // la hauteur suit la place (lignes qui remplissent la colonne)
            b->setMinimumHeight (19);
            b->setMaximumHeight (46);
            b->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Expanding);
            b->setFocusPolicy (Qt::NoFocus);
        }
        r.name = new QPushButton;
        r.name->setMinimumHeight (19);
        r.name->setMaximumHeight (46);
        r.name->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
        r.name->setFocusPolicy (Qt::NoFocus);
        r.name->setAcceptDrops (true);               // pad ou groupe lache dessus
        r.name->installEventFilter (this);           // glisser le groupe (comme le bloc Groups)
        r.name->setProperty ("groupIndex", 100 + g);
        r.name->setProperty ("groupAbs", g);
        r.name->setContextMenuPolicy (Qt::CustomContextMenu);
        connect (r.name, &QPushButton::clicked, this, [this, g] { selectGroup (g); });
        connect (r.name, &QPushButton::customContextMenuRequested, this, [this, g, b = r.name] (const QPoint& p)
        {
            groupContextMenu (g, b->mapToGlobal (p));
        });
        connect (r.m, &QPushButton::clicked, this, [this, g]
        {
            state.groupMute[(size_t) g] = ! state.groupMute[(size_t) g];
            refreshMuteSolo();
        });
        connect (r.s, &QPushButton::clicked, this, [this, g]
        {
            state.groupSolo[(size_t) g] = ! state.groupSolo[(size_t) g];
            refreshMuteSolo();
        });
        line->addWidget (r.m);
        line->addWidget (r.s);
        line->addWidget (r.name, 1);
        col->addLayout (line, 1);
        (*rows)[(size_t) g] = r;
    }
    col->addStretch (0);                             // reste (lignes a leur hauteur maxi) : en bas
    // Les patterns du groupe choisi : 16 cases (banque < >) ; clic = jouer / choisir, clic droit = menu
    // (toujours visibles, sous la liste des groupes qui, elle, defile si la fenetre est basse)
    auto* ppanel = new QFrame;
    ppanel->setObjectName ("panel");
    auto* pcol = new QVBoxLayout (ppanel);
    pcol->setContentsMargins (6, 6, 6, 6);
    pcol->setSpacing (3);
    auto* phead = new QHBoxLayout;
    auto* ptitle = new QLabel;
    ptitle->setObjectName ("hint");
    auto* prev = new QPushButton (QStringLiteral ("\u25C0"));
    auto* next = new QPushButton (QStringLiteral ("\u25B6"));
    auto* bankLabel = new QLabel;
    bankLabel->setObjectName ("hint");
    for (auto* b : { prev, next })
    {
        b->setFixedSize (22, 20);
        b->setFocusPolicy (Qt::NoFocus);
        b->setStyleSheet ("QPushButton { padding: 0; font-size: 9px; }");
    }
    phead->addWidget (ptitle, 1);
    phead->addWidget (prev);
    phead->addWidget (bankLabel);
    phead->addWidget (next);
    pcol->addLayout (phead);
    auto* squares = new SquareGrid;
    auto cells = std::make_shared<std::array<QPushButton*, 16>>();
    for (int k = 0; k < 16; ++k)
    {
        auto* c = new QPushButton (squares);
        c->setFocusPolicy (Qt::NoFocus);
        c->setContextMenuPolicy (Qt::CustomContextMenu);
        c->setProperty ("patternSlot", k);           // lot 2b : cible des raccourcis (Cmd+C / V, Suppr)
        const int slot = k;                          // case 0-15 de la banque (rangees de 4)
        connect (c, &QPushButton::clicked, this, [this, slot]
        {
            if (sequencer.songMode())                // Pattern Select : Play joue ce pattern (Song eteinte)
                setSongMode (false);
            patternBar->choosePattern (patternBar->patternBank * 16 + slot);
        });
        connect (c, &QPushButton::customContextMenuRequested, this, [this, slot, c] (const QPoint& p)
        {
            patternBar->patternMenu (patternBar->patternBank * 16 + slot, c->mapToGlobal (p));
        });
        (*cells)[(size_t) k] = c;
        squares->cells[(size_t) k] = c;
    }
    pcol->addWidget (squares, 1);
    connect (prev, &QPushButton::clicked, this, [this] { patternBar->patternBank = (patternBar->patternBank + 3) % 4; patternBar->refresh (true); if (groupColRefresh) groupColRefresh(); });
    connect (next, &QPushButton::clicked, this, [this] { patternBar->patternBank = (patternBar->patternBank + 1) % 4; patternBar->refresh (true); if (groupColRefresh) groupColRefresh(); });

    groupColRefresh = [this, rows, cells, ptitle, bankLabel]
    {
        for (int g = 0; g < kGroups; ++g)
        {
            const Row& r = (*rows)[(size_t) g];
            const bool mute = state.groupMute[(size_t) g], solo = state.groupSolo[(size_t) g];
            r.m->setStyleSheet (mute ? "QPushButton { padding: 0; font-size: 10px; background: #2a4c8c; color: #e8eef8; font-weight: bold; border: none; }"
                                     : "QPushButton { padding: 0; font-size: 10px; background: #17171c; color: #8a8a94; border: 1px solid #3a3a44; }");
            r.s->setStyleSheet (solo ? "QPushButton { padding: 0; font-size: 10px; background: #e8c040; color: #111; font-weight: bold; border: none; }"
                                     : "QPushButton { padding: 0; font-size: 10px; background: #17171c; color: #8a8a94; border: 1px solid #3a3a44; }");
            const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);
            const bool chosen = g == state.group;
            r.name->setText (groupTitle (state, g));
            r.name->setStyleSheet (QString ("QPushButton { text-align: left; padding: 0 6px; font-weight: bold; color: %1; background: %2; border: %3; }")
                                       .arg (chosen ? "#111" : css (c.lighter (130)), chosen ? css (c) : css (c.darker (330)),
                                             groupChosen.contains (g) ? "2px dashed #fc8c28" : chosen ? "2px solid #ffffff" : "1px solid " + css (c.darker (200))));
        }
        const int g = state.group;
        ptitle->setText (tr ("PATTERNS %1").arg (groupTitle (state, g)));
        bankLabel->setText (QString ("%1/4").arg (patternBar->patternBank + 1));
        const int cur = sequencer.groupOff (g) ? -1 : sequencer.currentPattern (g);
        const int queued = sequencer.queuedPattern (g);
        const QColor c = groupColor (g);
        for (int k = 0; k < 16; ++k)
        {
            const int i = patternBar->patternBank * 16 + k;
            auto* b = (*cells)[(size_t) k];
            const bool exists = sequencer.hasPattern (g, i);
            QString name = QString::fromStdString (sequencer.patternName (g, i));
            b->setText (exists && ! name.isEmpty() ? name.left (6) : QString::number (i + 1));
            b->setToolTip (exists ? QString ("%1 %2").arg (i + 1).arg (PatternBar::patternName (sequencer, g, i)) : tr ("Empty: click = new pattern"));
            b->setStyleSheet (QString ("QPushButton { font-size: 11px; padding: 0; border-radius: 4px; color: %1; background: %2; border: %3; }")
                                  .arg (i == cur ? "#111" : exists ? "#f0f0f5" : "#5a5a64",
                                        i == cur ? css (c) : exists ? css (c.darker (260)) : "#141418",
                                        i == queued ? "2px dashed #fc8c28" : i == cur ? "2px solid #ffffff" : exists ? "1px solid " + css (c.darker (180)) : "1px solid #26262e"));
        }
    };
    connect (patternBar, &PatternBar::changed, this, [this] { if (groupColRefresh) groupColRefresh(); refreshCounter (counterRow); });
    QTimer::singleShot (0, this, [this] { if (groupColRefresh) groupColRefresh(); });
    auto* scroll = new QScrollArea;                  // si la fenetre est basse : la colonne defile
    scroll->setWidget (panel);
    scroll->setWidgetResizable (true);
    scroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape (QFrame::NoFrame);
    auto* outer = new QWidget;
    auto* ov = new QVBoxLayout (outer);
    ov->setContentsMargins (0, 0, 0, 0);
    ov->setSpacing (4);
    ov->addWidget (scroll, 1);
    patternSelPanel = ppanel;                        // va dans son propre panneau (Pattern select)
    return outer;
}

void MainWindow::refreshCounter (int row)
{
    // Position : mesure.temps (16 lignes = 1 mesure), temps ecoule ; en Song : dans le morceau
    if (! counterLabel)
        return;
    counterRow = row;
    const double bpm = bpmBox ? std::max (1, bpmBox->value()) : 120;
    auto clock = [bpm] (int rows, bool tenths)
    {
        const double secs = rows / 4.0 * 60.0 / bpm;
        const int whole = (int) secs;
        return tenths ? QString ("%1:%2.%3").arg (whole / 60).arg (whole % 60, 2, 10, QChar ('0')).arg ((int) ((secs - whole) * 10))
                      : QString ("%1:%2").arg (whole / 60).arg (whole % 60, 2, 10, QChar ('0'));
    };
    // Noms coupes a 16 caracteres (en entier dans l'infobulle) : la largeur du compteur reste fixe
    QString tip;
    auto cut = [&tip] (const QString& name, int n)
    {
        if (! name.isEmpty())
            tip += (tip.isEmpty() ? "" : "\n") + name;
        return (name.size() > n ? name.left (n - 1) + QChar (0x2026) : name).toHtmlEscaped();
    };
    if (sequencer.songMode() && ! sequencer.song().empty())   // Song : la position dans le morceau
        row = transport && (transport->playing() || transport->position() > 0) ? sequencer.songPlayRow() : sequencer.songCursorRow();
    QString text = QString ("<b>%1.%2</b>&nbsp;&nbsp;<span style='color:#b8b8c4'>%3</span>")
                       .arg (row / seq::kRowsPerBar + 1, 3, 10, QChar ('0')).arg (row % seq::kRowsPerBar / 4 + 1).arg (clock (row, true));
    if (sequencer.songMode() && ! sequencer.song().empty())
    {
        const auto song = sequencer.song();
        int entry = 0, inEntry = 0, before = 0, total = 0;
        sequencer.songPosition (entry, inEntry);
        for (int i = 0; i < (int) song.size(); ++i)
        {
            const int len = sequencer.entryRows (song[(size_t) i]);
            if (i < entry)
                before += len;
            total += len;
        }
        const auto songs = sequencer.allSongs();
        const int cs = sequencer.currentSong();
        const QString songName = cs >= 0 && cs < (int) songs.size() ? QString::fromStdString (songs[(size_t) cs].name) : QString();
        const int sc = song[(size_t) std::clamp (entry, 0, (int) song.size() - 1)].scene;
        const QString scName = cut (QString::fromStdString (sequencer.scene (sc).name), 16);
        text += QString ("&nbsp;&nbsp;<span style='color:#f5c9a0'>SONG <b>%1</b> %2 / %3 \u00B7 Block %4/%5 \u00B7 SCENE %6%7</span>")
                    .arg (cut (songName, 12), clock (std::min (total, before + inEntry), false), clock (total, false))
                    .arg (std::min (entry + 1, (int) song.size())).arg (song.size())
                    .arg (sc + 1, 2, 10, QChar ('0')).arg (scName.isEmpty() ? QString() : " " + scName);
    }
    else if (const int q = sequencer.queuedScene(); q >= 0)   // scene en attente (fin des patterns) : orange
    {
        const int now = sequencer.currentScene();
        if (now >= 0)
            text += QString ("&nbsp;&nbsp;<span style='color:#9a9aa6'>S%1</span>").arg (now + 1, 2, 10, QChar ('0'));
        text += QString ("&nbsp;&nbsp;<span style='color:#fc8c28'>\u2192 SCENE %1%2</span>")
                    .arg (q + 1, 2, 10, QChar ('0'))
                    .arg (cut (QString::fromStdString (sequencer.scene (q).name), 12).isEmpty() ? QString()
                          : " " + cut (QString::fromStdString (sequencer.scene (q).name), 12));
    }
    else if (sequencer.currentScene() >= 0)          // mode Patterns : la derniere scene lancee
    {
        const int sc = sequencer.currentScene();
        const QString scName = cut (QString::fromStdString (sequencer.scene (sc).name), 16);
        text += QString ("&nbsp;&nbsp;<span style='color:%1'>SCENE %2%3</span>")
                    .arg (css (seq::sceneColor (sc, sequencer.scene (sc).color).lighter (140)))
                    .arg (sc + 1, 2, 10, QChar ('0')).arg (scName.isEmpty() ? QString() : " " + scName);
    }
    counterLabel->setText (text);
    // Largeur fixe selon le mode (mesuree sur un texte modele, police a chasse fixe)
    const bool songText = sequencer.songMode() && ! sequencer.song().empty();
    const QString model = songText ? QString ("001.1  0:00.0  SONG WWWWWWWWWWWW 00:00 / 00:00 - Block 00/00 - SCENE 00 WWWWWWWWWWWWWWWW")
                                   : QString ("001.1  0:00.0  SCENE 00 WWWWWWWWWWWWWWWW");
    const int w = counterLabel->fontMetrics().horizontalAdvance (model) + 26;
    // V6q2 : plus de largeur fixe : le compteur prend cette largeur s'il y a la place, mais peut se
    // reduire jusqu'a « 001.1  0:00.0 » (la fin du texte est alors cachee) : la fenetre tient sur l'ecran
    const int least = counterLabel->fontMetrics().horizontalAdvance ("001.1  0:00.0") + 48;   // + marges et gras
    if (counterLabel->maximumWidth() != w || counterLabel->minimumWidth() != least)
    {
        counterLabel->setMinimumWidth (least);
        counterLabel->setMaximumWidth (w);
        counterLabel->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Preferred);
    }
    counterLabel->setToolTip (tip.isEmpty() ? tr ("Playback position (bar.beat) and time; in Song mode: time in the song / length and block") : tip);
}

void MainWindow::updateColumnFor()
{
    if (gridOnScreen != gridShown())                 // Scene Grid montree / cachee : la Maschine suit
        refreshMaschine();
    // Scenes / Song devant : liste des groupes cachee (ces vues ont deja une ligne par groupe) ;
    // les cases des patterns restent. Mixer et Sounds : tout reste (choisir le groupe, ses patterns)
    // Plus de masquage automatique : la colonne des groupes reste (la vue enregistree est respectee).
    // On ne fait que remontrer un panneau qu'une ancienne version avait cache elle-meme.
    const bool rows = false;
    auto apply = [] (QDockWidget* d, bool hide)
    {
        if (! d)
            return;
        if (hide && d->isVisible() && ! d->isFloating())
        {
            d->hide();
            d->setProperty ("autoHidden", true);
        }
        else if (! hide && d->property ("autoHidden").toBool())
        {
            d->setProperty ("autoHidden", false);
            d->show();
        }
    };
    apply (groupColDock, rows);
    apply (patternSelDock, false);
}

// ------------------------------------------------------------ Scene Grid (facon Maschine)

bool MainWindow::gridShown() const
{
    return sceneGrid && sceneGrid->isVisible() && ! sceneGrid->visibleRegion().isEmpty();
}

void MainWindow::gridChooseScene (int scene, bool fromMaschine)
{
    // Choisir la scene ; avec Play allume (et pleine), elle se lance aussi
    if (scene < 0 || scene >= seq::kPatternSlots)
        return;
    gridScene = scene;
    sceneGrid->setScene (scene);
    const seq::Scene s = sequencer.scene (scene);
    if (s.used)                                      // une scene pleine se lance (en lecture : a la fin du pattern)
        sequencer.launchScene (scene, transport && transport->playing());
    else
        toast (scenesLocked() ? QString ("S%1 is empty (Lock is on)").arg (scene + 1)
                              : QString ("S%1 empty: click a pattern (or PATTERN + pad) to fill it").arg (scene + 1));
    patternBar->refresh (true);
    sceneGrid->update();
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    refreshCounter (counterRow);
    if (fromMaschine)
        refreshMaschine();
}

void MainWindow::gridToggle (int group, int pattern, bool fromMaschine)
{
    // Un seul pattern par groupe et par scene : clic sur celui de la scene = il sort (le groupe se
    // tait dans cette scene) ; clic sur un autre = il entre et remplace l'ancien
    seq::Scene s = sequencer.scene (gridScene);
    const bool playing = transport && transport->playing();
    const bool nowOn = ! sequencer.groupOff (group) && sequencer.currentPattern (group) == pattern
                       && sequencer.queuedPattern (group) == seq::kNoQueue;
    if (scenesLocked() || (s.used && s.locked))      // Lock : on essaie en live, la scene ne change pas
    {
        if (! sequencer.hasPattern (group, pattern))
        {
            toast (QString ("Pattern %1 is empty").arg (pattern + 1));
            return;
        }
        sequencer.selectPattern (group, nowOn ? seq::kOff : pattern, playing);
        toast (QString ("LIVE %1 %2 (%3 not changed)").arg (groupTitle (state, group))
                   .arg (nowOn ? QString ("off") : PatternBar::patternName (sequencer, group, pattern))
                   .arg (QString ("S%1").arg (gridScene + 1)));
        patternBar->refresh (true);
        sceneGrid->update();
        if (fromMaschine)
            refreshMaschine();
        return;
    }
    rememberPatterns (-1, QString ("Scene S%1").arg (gridScene + 1));
    if (! sequencer.hasPattern (group, pattern))       // Maschine : pad vide = nouveau pattern vide
    {
        seq::Pattern p;
        p.length = sequencer.patternAt (group, sequencer.currentPattern (group)).length;
        sequencer.setPatternAt (group, pattern, p);
    }
    if (! s.used)                                    // scene vide : comme la Maschine, tout se tait
    {
        s.used = true;
        s.pattern.fill (seq::kOff);
    }
    const bool out = s.pattern[(size_t) group] == pattern;
    s.pattern[(size_t) group] = out ? seq::kOff : pattern;
    sequencer.setScene (gridScene, s);
    // Ce qui entre joue ; ce qui sort se tait (s'il jouait)
    if (! out)
        sequencer.selectPattern (group, pattern, playing);
    else if (nowOn || sequencer.currentScene() == gridScene)
        sequencer.selectPattern (group, seq::kOff, playing);
    toast (QString ("S%1  %2 %3 %4").arg (gridScene + 1).arg (groupTitle (state, group))
               .arg (out ? "out:" : "in:").arg (PatternBar::patternName (sequencer, group, pattern)));
    patternBar->refresh (true);
    patternsChanged();
    sceneGrid->update();
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    if (fromMaschine)
        refreshMaschine();
}

bool MainWindow::scenesLocked() const
{
    return ! sceneLockBtn || sceneLockBtn->isChecked();
}

void MainWindow::stopPressed()
{
    // Double Stop : deux appuis en moins de 1,5 s
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool doubleStop = now - lastStopMs < 1500;
    lastStopMs = doubleStop ? 0 : now;
    // Song : Stop = pause (Play reprend au meme endroit ; RESTART = debut) ; Patterns : arret
    if (sequencer.songMode() && ! sequencer.song().empty())
    {
        if (transport->playing())
        {
            transport->pause();
            if (! state.anySpLatched())              // les boucles SP continuent (2e Stop = les couper)
                engine->panic();
            toast ("PAUSE: Play = resume here, \u23EE = start of the song");
        }
        else                                         // deja en pause : Stop = retour au curseur
        {
            transport->stop();
            toast ("STOP: back to the song cursor");
        }
        if (doubleStop && state.anySpLatched())      // Stop deux fois de suite : les boucles SP s'arretent
        {
            stopSpLoops();
            toast ("LOOP SP stopped");
        }
        songView->update();
        return;
    }
    // Les boucles SP continuent ; Stop deux fois de suite (en 1,5 s) : elles s'arretent aussi
    if (state.anySpLatched() && ! doubleStop)
    {
        transport->stop();
        backToPatternCursor();
        toast ("STOP: Loop SP / Audio SP still playing (press Stop again to stop them)");
        return;
    }
    transport->stop();
    backToPatternCursor();
    stopSpLoops();
    engine->panic();
}

void MainWindow::stopSpLoops()
{
    for (auto it = spKeys.cbegin(); it != spKeys.cend(); ++it)   // notes du clavier en boucle
    {
        engine->noteOff (it->sound, it->sent, it->group);
        if (keyboardView)
            keyboardView->setActive (it.key() % 128, false);
    }
    spKeys.clear();
    for (int i = 0; i < session::kGroups * 16; ++i)
        if (state.spLatched[(size_t) i].exchange (false))
        {
            engine->noteOff (i % 16 + 1, state.spNote[(size_t) i], i / 16);
            for (int j = 0; j < session::kGroups * 16; ++j)   // et ses sons lies
                if (session::State::hasBit (state.linkMask[(size_t) i], j))
                    engine->cut (j % 16 + 1, j / 16);
        }
    refreshSpLoops();
}

void MainWindow::refreshSpLoops()
{
    // Un son qui n'est plus en Loop SP : sa boucle s'arrete
    for (int i = 0; i < session::kGroups * 16; ++i)
        if (! state.latchedMode ((int) i / 16, (int) i % 16 + 1) && state.spLatched[(size_t) i].exchange (false))
            engine->noteOff (i % 16 + 1, state.spNote[(size_t) i], i / 16);
    // Pads en boucle SP : ils clignotent (appli et Maschine) tant qu'une boucle tourne
    std::array<bool, 16> on {};
    for (int p = 1; p <= 16; ++p)
        on[(size_t) p - 1] = state.spLatched[(size_t) state.index (state.group, p)];
    pads->setLatched (on);
    if (! spBlink)
    {
        spBlink = new QTimer (this);
        spBlink->setInterval (350);
        connect (spBlink, &QTimer::timeout, this, [this]
        {
            spPhase = ! spPhase;
            pads->setBlink (spPhase);
            refreshMaschine();
            if (! state.anySpLatched())
                spBlink->stop();
        });
    }
    if (state.anySpLatched() && ! spBlink->isActive())
        spBlink->start();
    refreshMaschine();
}

// lot 2b (08/12) : Play alors que rien ne peut jouer (projet neuf, aucun pattern avec des notes, Song
// vide, pas de bloc dans le Multi) : on ne lance pas, on le dit. Record arme : Play demarre quand meme
// (enregistrer dans un projet vide). Renvoie vrai si Play est refuse.
// lot 2b (08/12) : Suppr apres un clic dans Pattern select : supprimer ce pattern (avec confirmation)
bool MainWindow::patternSelectKeys (QKeyEvent* e)
{
    if (lastArea != Area::PatternSelect || patternSelTarget < 0 || ! patternSelDock->isVisible()
        || (e->key() != Qt::Key_Delete && e->key() != Qt::Key_Backspace))
        return false;
    patternBar->erasePattern (state.group, patternSelTarget, true);
    return true;
}

bool MainWindow::nothingToPlay() const
{
    if (recArmed)
        return false;
    for (const auto& track : state.multi)
        if (! track.clips.isEmpty())
            return false;
    if (sequencer.songMode())
        return sequencer.song().empty();
    for (int g = 0; g < kGroups; ++g)
    {
        const seq::Pattern p = sequencer.pattern (g);
        for (int r = 0; r < p.length; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                if (! p.rows[(size_t) r][(size_t) t].empty())
                    return false;
    }
    return true;
}

bool MainWindow::refusePlay()
{
    if (! nothingToPlay())
        return false;
    toast ("SELECT SOMETHING TO PLAY");               // ecran de la Maschine
    statusBar()->showMessage (tr ("Select something to play (pattern, scene or song)"), 4000);
    return true;
}

void MainWindow::restartPressed()
{
    if (sequencer.songMode() && ! sequencer.song().empty())
        sequencer.songSeekRow (0);                   // Song : le curseur revient au debut
    transport->restart();
    songView->update();
}

// ------------------------------------------------------------ glisser un onglet vers l'autre barre

void MainWindow::hookTabBars()
{
    // Les barres d'onglets des panneaux sont creees par Qt (et recreees quand la disposition change)
    for (auto* bar : findChildren<QTabBar*> (QString(), Qt::FindDirectChildrenOnly))
        if (! bar->property ("dockTabs").toBool())
        {
            bar->setProperty ("dockTabs", true);
            bar->setMovable (true);                  // l'ordre des onglets se change en glissant
            bar->installEventFilter (this);
        }
}

bool MainWindow::tabDrag (QTabBar* bar, QEvent* event)
{
    // Dans la barre : glisser un onglet change l'ordre (Qt). En sortant de la barre (vers le haut
    // ou le bas), on le porte : lache sur l'autre barre d'onglets (ou sur un panneau), il y rejoint
    // ses onglets.
    auto dockOfTab = [this] (QTabBar* b, int index) -> QDockWidget*
    {
        if (index < 0)
            return nullptr;
        const quintptr id = b->tabData (index).value<quintptr>();   // Qt range le panneau ici
        for (auto* d : findChildren<QDockWidget*>())
            if ((quintptr) d == id || (id == 0 && d->windowTitle() == b->tabText (index)))
                return d->isFloating() ? nullptr : d;
        return nullptr;
    };
    if (event->type() == QEvent::MouseButtonPress)
    {
        auto* me = static_cast<QMouseEvent*> (event);
        if (me->button() == Qt::LeftButton)
        {
            tabDragDock = dockOfTab (bar, bar->tabAt (me->position().toPoint()));
            tabDragFrom = me->globalPosition().toPoint();
            tabDragging = false;
        }
        return false;
    }
    if (event->type() == QEvent::MouseMove && tabDragDock)
    {
        auto* me = static_cast<QMouseEvent*> (event);
        const QPoint local = me->position().toPoint();
        const bool outside = local.y() < -20 || local.y() > bar->height() + 20;
        if (! tabDragging && outside)
        {
            tabDragging = true;
            QApplication::setOverrideCursor (Qt::ClosedHandCursor);
            toast (QString ("Drop %1 on the other tab bar (or on a panel)").arg (tabDragDock->windowTitle()));
        }
        return tabDragging;                          // hors de la barre : Qt ne detache pas le panneau
    }
    if (event->type() == QEvent::MouseButtonRelease && tabDragDock)
    {
        auto* me = static_cast<QMouseEvent*> (event);
        QPointer<QDockWidget> moved = tabDragDock;
        const bool wasDragging = tabDragging;
        tabDragDock = nullptr;
        tabDragging = false;
        if (! wasDragging)
            return false;                            // simple clic ou ordre change dans la barre
        QApplication::restoreOverrideCursor();
        const QPoint at = me->globalPosition().toPoint();
        QPointer<QDockWidget> target;
        QWidget* w = QApplication::widgetAt (at);
        if (auto* other = qobject_cast<QTabBar*> (w); other && other != bar)
            target = dockOfTab (other, other->currentIndex());
        for (QWidget* p = w; p && ! target; p = p->parentWidget())
            if (auto* d = qobject_cast<QDockWidget*> (p))
                target = d;
        if (! target || target == moved || target->isFloating() || tabifiedDockWidgets (moved).contains (target))
        {
            toast ("Drop it on the other tab bar");
            return false;                            // la barre finit son geste normalement
        }
        // Apres le geste (la barre d'onglets peut etre recreee par Qt) : on deplace
        QTimer::singleShot (0, this, [this, moved, target]
        {
            if (! moved || ! target)
                return;
            tabifyDockWidget (target, moved);
            moved->show();
            moved->raise();
            QTimer::singleShot (0, this, [this, moved]
            {
                if (moved && moved->height() < 220)  // la zone qui recoit grandit un peu si besoin
                    resizeDocks ({ moved }, { 220 }, Qt::Vertical);
                fixSeparators();
                hookTabBars();
            });
            toast (QString ("%1 moved next to %2").arg (moved->windowTitle(), target->windowTitle()));
        });
        return false;
    }
    return false;
}

// ------------------------------------------------------------ File > Open Recent

void MainWindow::rememberRecent (const QString& file)
{
    if (file.isEmpty())
        return;
    QSettings s;
    s.setValue ("lastProject", file);
    QStringList list = s.value ("recentProjects").toStringList();
    list.removeAll (file);
    list.prepend (file);
    while (list.size() > 10)
        list.removeLast();
    s.setValue ("recentProjects", list);
}

void MainWindow::fillRecentMenu (QMenu* menu)
{
    menu->clear();
    QStringList list = QSettings().value ("recentProjects").toStringList();
    if (list.isEmpty() && ! QSettings().value ("lastProject").toString().isEmpty())
        list << QSettings().value ("lastProject").toString();   // avant cette version : le dernier
    int shown = 0;
    for (const QString& file : list)
    {
        if (! QFileInfo::exists (file))
            continue;                                // projet deplace ou efface : pas dans la liste
        // Nom du projet = le dossier NOM.fuzzy ; le chemin en infobulle
        const QString name = QFileInfo (QFileInfo (file).absolutePath()).completeBaseName();
        auto* a = menu->addAction (name, this, [this, file]
        {
            if (maybeSave())
                openProjectFile (file);
        });
        a->setToolTip (file);
        a->setStatusTip (file);
        ++shown;
    }
    if (shown == 0)
        menu->addAction (tr ("(no recent project)"))->setEnabled (false);
    menu->addSeparator();
    menu->addAction (tr ("Clear Menu"), this, []
    {
        QSettings().remove ("recentProjects");
    });
    menu->setToolTipsVisible (true);
}

// --- MIDI (Settings > MIDI) --------------------------------------------------------------
// Le moteur ouvre les ports MIDI ; il renvoie les notes et les controles (CC) recus.
// Notes : jouent les pads (C1 = pad 1) ou le clavier (son choisi), comme la Maschine.
// MIDI Learn : un controle (CC ou note) est relie a une commande de l'app.

QList<QPair<QString, QString>> MainWindow::midiActions()
{
    QList<QPair<QString, QString>> list {
        { "play", tr ("Play / Pause") }, { "stop", tr ("Stop") }, { "rec", tr ("Record") },
        { "restart", tr ("Restart") }, { "metro", tr ("Metronome on / off") },
        { "tempo", tr ("Tempo (knob: 40-240 BPM)") }, { "master", tr ("Master volume (knob)") },
    };
    for (int g = 0; g < kGroups; ++g)
        list.append ({ QString ("vol:%1").arg (g), tr ("Group %1: volume (knob)").arg (groupName (g)) });
    for (int g = 0; g < kGroups; ++g)
        list.append ({ QString ("mute:%1").arg (g), tr ("Group %1: mute").arg (groupName (g)) });
    for (int g = 0; g < kGroups; ++g)
        list.append ({ QString ("group:%1").arg (g), tr ("Group %1: select").arg (groupName (g)) });
    for (int s = 0; s < 16; ++s)
        list.append ({ QString ("scene:%1").arg (s), tr ("Scene %1: launch").arg (s + 1) });
    return list;
}

QString MainWindow::midiMessageName (const MidiBinding& b)
{
    return (b.cc ? QString ("CC %1").arg (b.number) : QString ("Note %1").arg (session::noteName (b.number)))
           + QString (" (ch %1)").arg (b.channel);
}

void MainWindow::loadMidi()
{
    QSettings s;
    midiPadsMode = s.value ("midi/notes", "pads").toString() == "pads";
    midiPadBase = s.value ("midi/padBase", 36).toInt();
    midiChannel = s.value ("midi/channel", 0).toInt();
    for (int g = 0; g < kGroups; ++g)
        engine->setMidiOutChannel (g, s.value (QString ("midi/outCh%1").arg (g), 0).toInt());
    midiMap.clear();
    for (const QString& line : s.value ("midi/learn").toStringList())
    {
        const QStringList p = line.split ('|');
        if (p.size() == 4)
            midiMap.append ({ p[0], p[1] == "cc", p[2].toInt(), p[3].toInt() });
    }
}

void MainWindow::saveMidiMap()
{
    QStringList lines;
    for (const auto& b : midiMap)
        lines << QString ("%1|%2|%3|%4").arg (b.action, b.cc ? "cc" : "note").arg (b.channel).arg (b.number);
    QSettings().setValue ("midi/learn", lines);
}

void MainWindow::sendMidiSetup()
{
    QSettings s;
    engine->setMidi (s.value ("midi/in").toString(), s.value ("midi/out").toString(), s.value ("midi/clock", 0).toInt(),
                     s.value ("midi/startStop", true).toBool(), s.value ("midi/thru", false).toBool());
    engine->setTransport (transport->playing(), bpmBox->value());
    midiSetupSent = true;
}

void MainWindow::midiLearned (bool cc, int channel, int number)
{
    const QString action = midiLearning;
    midiLearning.clear();
    midiMap.erase (std::remove_if (midiMap.begin(), midiMap.end(), [&] (const MidiBinding& b)
    {
        return b.action == action || (b.cc == cc && b.channel == channel && b.number == number);
    }), midiMap.end());
    const MidiBinding b { action, cc, channel, number };
    midiMap.append (b);
    saveMidiMap();
    toast ("MIDI LEARN: " + midiMessageName (b));
    if (midiLearnDone)
        midiLearnDone();
}

void MainWindow::onMidiNote (int channel, int note, int velocity)
{
    const bool down = velocity > 0;
    if (! midiLearning.isEmpty() && down)
        return midiLearned (false, channel, note);
    for (const auto& b : midiMap)                    // note reliee a une commande : pas jouee
        if (! b.cc && b.channel == channel && b.number == note)
        {
            if (down)
                runMidiAction (b.action, velocity);
            return;
        }
    if (midiChannel > 0 && channel != midiChannel)
        return;
    if (midiPadsMode)                                // pads : comme les pads de la Maschine
    {
        const int pad = note - midiPadBase + 1;
        if (pad < 1 || pad > 16)
            return;
        playPad (pad, std::max (1, velocity), down);
        loopDialogPad (pad, down);
        pads->flash (pad, down);
        if (down && ! padKeyboard)
            selectSound (pad);
    }
    else
    {
        playNote (note, std::max (1, velocity), down);
        if (keyboardView)
            keyboardView->setActive (note, down);
    }
    if (maschine)
        maschine->updateLights();
}

void MainWindow::onMidiCc (int channel, int number, int value)
{
    const int key = channel * 128 + number;
    const int before = midiCcLast.value (key, 0);
    midiCcLast[key] = value;
    if (! midiLearning.isEmpty())
        return midiLearned (true, channel, number);
    for (const auto& b : midiMap)
        if (b.cc && b.channel == channel && b.number == number)
        {
            const bool knob = b.action == "tempo" || b.action == "master" || b.action.startsWith ("vol:");
            if (knob)
                runMidiAction (b.action, value);
            else if (value >= 64 && before < 64)     // bouton : a l'appui seulement
                runMidiAction (b.action, value);
            return;
        }
}

void MainWindow::runMidiAction (const QString& id, int value)
{
    const int n = id.section (':', 1).toInt();
    if (id == "play" || id == "rec" || id == "restart")
        onMaschineButton (id, true);
    else if (id == "stop")
        stopPressed();
    else if (id == "metro")
        metroButton->toggle();
    else if (id == "tempo")
        bpmBox->setValue (40 + value * 200 / 127);
    else if (id == "master" || id.startsWith ("vol:"))
    {
        auto& v = id == "master" ? state.masterVolume : state.groupVolume[(size_t) std::clamp (n, 0, kGroups - 1)];
        v = std::clamp (value, 0, 127);
        mixer->update();
        QSettings().setValue (id == "master" ? QString ("volume/master") : QString ("volume/%1").arg (groupName (n)), value);
    }
    else if (id.startsWith ("mute:"))
        toggleGroup (n, false);
    else if (id.startsWith ("group:"))
        selectGroup (n);
    else if (id.startsWith ("scene:"))
        gridChooseScene (n);
    refreshMaschine();
}

QWidget* MainWindow::prefMidi()
{
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    auto* top = new QHBoxLayout;
    auto* form = new QFormLayout;
    auto* form2 = new QFormLayout;
    top->addLayout (form, 1);
    top->addSpacing (16);
    top->addLayout (form2, 1);
    col->addLayout (top);

    // Ports (listes du moteur) ; « Fuzzy (virtual) » : port vu par les autres logiciels
    auto* in = new QComboBox;
    auto* out = new QComboBox;
    auto fillPorts = [this, in, out]
    {
        const MidiState& m = engine->midiState();
        for (auto [box, list, key] : { std::tuple { in, m.inputs, "midi/in" }, std::tuple { out, m.outputs, "midi/out" } })
        {
            const QString want = QSettings().value (key).toString();
            QStringList items { tr ("None") };
            items << list;
            if (! want.isEmpty() && ! list.contains (want))
                items << want;                       // appareil debranche : garde son nom
            QStringList now;
            for (int i = 0; i < box->count(); ++i)
                now << box->itemText (i);
            if (now != items)
            {
                QSignalBlocker block (box);
                box->clear();
                box->addItems (items);
            }
            QSignalBlocker block (box);
            box->setCurrentIndex (want.isEmpty() ? 0 : std::max (0, box->findText (want)));
        }
    };
    fillPorts();
    auto sendLater = [this] { sendMidiSetup(); };
    for (auto [box, key] : { std::pair { in, "midi/in" }, std::pair { out, "midi/out" } })
        connect (box, &QComboBox::activated, page, [box, key, sendLater]
        {
            QSettings().setValue (key, box->currentIndex() == 0 ? QString() : box->currentText());
            sendLater();
        });
    form->addRow (tr ("Input"), in);
    form->addRow (tr ("Output"), out);

    auto* notes = new QComboBox;
    notes->addItems ({ tr ("Play the pads (like the Maschine)"), tr ("Play the selected sound (keyboard)") });
    notes->setCurrentIndex (midiPadsMode ? 0 : 1);
    auto* base = new QSpinBox;
    base->setRange (0, 112);
    base->setValue (midiPadBase);
    auto baseText = [base] { base->setSuffix (QString ("  (%1 = pad 1)").arg (session::noteName (base->value()))); };
    baseText();
    connect (notes, &QComboBox::activated, page, [this, notes, base]
    {
        midiPadsMode = notes->currentIndex() == 0;
        QSettings().setValue ("midi/notes", midiPadsMode ? "pads" : "keys");
        base->setEnabled (midiPadsMode);
    });
    base->setEnabled (midiPadsMode);
    connect (base, &QSpinBox::valueChanged, page, [this, baseText] (int v)
    {
        midiPadBase = v;
        QSettings().setValue ("midi/padBase", v);
        baseText();
    });
    auto* channel = new QComboBox;
    channel->addItem (tr ("All channels"));
    for (int c = 1; c <= 16; ++c)
        channel->addItem (tr ("Channel %1").arg (c));
    channel->setCurrentIndex (midiChannel);
    connect (channel, &QComboBox::activated, page, [this, channel]
    {
        midiChannel = channel->currentIndex();
        QSettings().setValue ("midi/channel", midiChannel);
    });
    form->addRow (tr ("Notes received"), notes);
    form->addRow (tr ("First pad"), base);
    form->addRow (tr ("Listen to"), channel);

    auto* clock = new QComboBox;
    clock->addItems ({ tr ("Off"), tr ("Send (this app leads)"), tr ("Receive (follow another device)") });
    clock->setCurrentIndex (QSettings().value ("midi/clock", 0).toInt());
    auto* startStop = new QCheckBox (tr ("Start / Stop with the clock"));
    startStop->setChecked (QSettings().value ("midi/startStop", true).toBool());
    auto* thru = new QCheckBox (tr ("Thru (input copied to the output)"));
    thru->setChecked (QSettings().value ("midi/thru", false).toBool());
    connect (clock, &QComboBox::activated, page, [clock, sendLater] { QSettings().setValue ("midi/clock", clock->currentIndex()); sendLater(); });
    connect (startStop, &QCheckBox::toggled, page, [sendLater] (bool on) { QSettings().setValue ("midi/startStop", on); sendLater(); });
    connect (thru, &QCheckBox::toggled, page, [sendLater] (bool on) { QSettings().setValue ("midi/thru", on); sendLater(); });
    form2->addRow (tr ("Clock"), clock);
    form2->addRow (QString(), startStop);
    form2->addRow (QString(), thru);
    auto* activity = new QLabel;
    activity->setObjectName ("hint");
    auto showActivity = [this, activity]
    {
        const MidiState& m = engine->midiState();
        activity->setText (tr ("Received %1, sent %2%3").arg (m.inCount).arg (m.outCount)
                               .arg (m.clockBpm > 0 ? tr (", clock %1 BPM").arg (m.clockBpm, 0, 'f', 1) : QString()));
    };
    showActivity();
    connect (engine, &EngineLink::midiStateChanged, page, [fillPorts, showActivity] { fillPorts(); showActivity(); });
    form2->addRow (tr ("Activity"), activity);

    // Groupes joues par un instrument MIDI externe (sortie ci-dessus)
    auto* outBox = new QGroupBox (tr ("Groups played by an external instrument (MIDI output)"));
    auto* outGrid = new QGridLayout (outBox);
    for (int g = 0; g < kGroups; ++g)
    {
        auto* ch = new QComboBox;
        ch->addItem (tr ("App sounds"));
        for (int c = 1; c <= 16; ++c)
            ch->addItem (tr ("MIDI ch %1").arg (c));
        ch->setCurrentIndex (engine->midiOutChannel (g));
        connect (ch, &QComboBox::activated, page, [this, g, ch]
        {
            engine->setMidiOutChannel (g, ch->currentIndex());
            QSettings().setValue (QString ("midi/outCh%1").arg (g), ch->currentIndex());
        });
        auto* label = new QLabel (groupName (g));
        label->setStyleSheet (QString ("color: %1; font-weight: bold;").arg (groupColor (g).name()));
        const int row = g % 4, c = (g / 4) * 2;
        outGrid->addWidget (label, row, c);
        outGrid->addWidget (ch, row, c + 1);
    }
    col->addWidget (outBox);

    col->addStretch (1);
    return page;
}

QWidget* MainWindow::prefMidiLearn()
{
    // MIDI Learn : onglet a part (la page MIDI etait trop haute pour l'ecran)
    auto* page = new QWidget;
    auto* learnCol = new QVBoxLayout (page);
    auto* title = new QLabel (tr ("Link a knob, fader, button or pad of your MIDI controller to a command."));
    learnCol->addWidget (title);
    auto* list = new QTreeWidget;
    list->setHeaderLabels ({ tr ("Command"), tr ("Controller") });
    list->setRootIsDecorated (false);
    for (const auto& [id, name] : midiActions())
    {
        auto* item = new QTreeWidgetItem ({ name, QString() });
        item->setData (0, Qt::UserRole, id);
        list->addTopLevelItem (item);
    }
    list->setColumnWidth (0, 320);
    auto* learn = new QPushButton (tr ("Learn"));
    learn->setCheckable (true);
    auto* remove = new QPushButton (tr ("Remove"));
    auto* removeAll = new QPushButton (tr ("Remove all"));
    auto* learnHint = new QLabel (tr ("Choose a command, click Learn, then move a control on your MIDI controller."));
    learnHint->setObjectName ("hint");
    learnHint->setWordWrap (true);
    auto refresh = [this, list, learn, learnHint]
    {
        for (int i = 0; i < list->topLevelItemCount(); ++i)
        {
            auto* item = list->topLevelItem (i);
            QString text;
            for (const auto& b : midiMap)
                if (b.action == item->data (0, Qt::UserRole).toString())
                    text = midiMessageName (b);
            item->setText (1, text);
        }
        QSignalBlocker block (learn);
        learn->setChecked (! midiLearning.isEmpty());
        learn->setText (midiLearning.isEmpty() ? tr ("Learn") : tr ("Waiting... move a control"));
        learnHint->setText (midiLearning.isEmpty() ? tr ("Choose a command, click Learn, then move a control on your MIDI controller.")
                                                   : tr ("Move a knob or press a button / pad on the controller (click again to cancel)."));
    };
    refresh();
    midiLearnDone = refresh;
    connect (page, &QObject::destroyed, this, [this] { midiLearnDone = nullptr; midiLearning.clear(); });
    connect (learn, &QPushButton::toggled, page, [this, list, refresh] (bool on)
    {
        auto* item = list->currentItem();
        midiLearning = on && item ? item->data (0, Qt::UserRole).toString() : QString();
        refresh();
    });
    connect (list, &QTreeWidget::itemDoubleClicked, page, [learn] { learn->setChecked (true); });
    connect (remove, &QPushButton::clicked, page, [this, list, refresh]
    {
        if (auto* item = list->currentItem())
        {
            const QString id = item->data (0, Qt::UserRole).toString();
            midiMap.erase (std::remove_if (midiMap.begin(), midiMap.end(), [&] (const MidiBinding& b) { return b.action == id; }), midiMap.end());
            saveMidiMap();
            refresh();
        }
    });
    connect (removeAll, &QPushButton::clicked, page, [this, refresh]
    {
        midiMap.clear();
        saveMidiMap();
        refresh();
    });
    auto* buttonsRow = new QHBoxLayout;
    buttonsRow->addWidget (learn);
    buttonsRow->addWidget (remove);
    buttonsRow->addWidget (removeAll);
    buttonsRow->addStretch (1);
    learnCol->addWidget (list, 1);
    learnCol->addLayout (buttonsRow);
    learnCol->addWidget (learnHint);
    return page;
}

QWidget* MainWindow::prefHardware()
{
    // Maschine : sensibilite des pads et luminosite des boutons (fichier partage avec le pilote seul)
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    auto* title = new QLabel (tr ("Maschine NATIVE Hardware (Maschine MK3 and Maschine+ in controller mode)"));
    title->setStyleSheet ("font-weight: bold;");
    col->addWidget (title);
    {   // lot 5 (09/12) : etat de la Maschine et Connect / Give back to NI (avant : vue Status)
        auto* row = new QHBoxLayout;
        maschineLabel = new QLabel (maschineText);
        maschineLabel->setWordWrap (false);          // une ligne : le bouton reste a cote
        maschineButton = new QPushButton;
        maschineButton->setFocusPolicy (Qt::NoFocus);
        maschineButton->setToolTip (tr ("Give the Maschine back to the Native Instruments software, or take it again"));
        connect (maschineButton, &QPushButton::clicked, this, [this]
        {
            if (maschine->isOpen())
                maschine->close();
            else
                maschine->open();
            setMaschineText (maschine->isOpen() ? maschine->status() : tr ("Maschine given back to the NI software"));
            refreshMaschineButton();
        });
        refreshMaschineButton();
        row->addWidget (maschineLabel);              // le bouton juste a cote du texte (retour 09/12)
        row->addSpacing (12);
        row->addWidget (maschineButton);
        row->addStretch (1);
        col->addLayout (row);
    }
    col->addSpacing (6);
    auto* form = new QFormLayout;
    col->addLayout (form);
    const MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
    auto* curve = new QComboBox;
    const QList<QPair<QString, double>> curves { { tr ("Very soft (light touch is enough)"), 0.35 }, { tr ("Soft (default)"), 0.5 },
                                                 { tr ("Linear"), 1.0 }, { tr ("Hard (hit harder for loud notes)"), 1.6 } };
    for (const auto& [name, v] : curves)
        curve->addItem (name, v);
    int best = 1;
    for (int i = 0; i < curves.size(); ++i)
        if (std::abs (curves[i].second - h.curve) < std::abs (curves[best].second - h.curve))
            best = i;
    curve->setCurrentIndex (best);
    auto* minVel = new QSpinBox;
    minVel->setRange (1, 127);
    minVel->setValue (h.minVelocity);
    auto* bright = new QComboBox;
    bright->addItems ({ tr ("Low"), tr ("Normal"), tr ("High"), tr ("Maximum") });
    bright->setCurrentIndex (h.brightness);
    auto apply = [this, curve, minVel, bright]
    {
        MaschineLink::Hardware n;
        n.curve = curve->currentData().toDouble();
        n.minVelocity = minVel->value();
        n.brightness = bright->currentIndex();
        if (maschine)
            maschine->setHardware (n);
        else
            MaschineLink::saveHardware (n);
        refreshMaschine();
    };
    connect (curve, &QComboBox::activated, page, apply);
    connect (minVel, &QSpinBox::valueChanged, page, apply);
    connect (bright, &QComboBox::activated, page, apply);
    form->addRow (tr ("Pad sensitivity"), curve);
    form->addRow (tr ("Minimum velocity"), minVel);
    form->addRow (tr ("Button lights"), bright);
    auto* hint = new QLabel (tr ("Minimum velocity: even a very soft hit plays at least this loud.\n"
                                 "Button lights: the one-color buttons and the buttons above the screens "
                                 "(pad colors keep their own levels).\n"
                                 "The Maschine driver alone (mk3_live.py) uses the same settings at its next start."));
    hint->setObjectName ("hint");
    hint->setWordWrap (true);
    col->addWidget (hint);
    col->addStretch (1);
    return page;
}

// --- Piano Roll / Tracker : clic dans la regle (ou sur un numero de ligne) -----------------
// En lecture : la lecture saute tout de suite a cette ligne du pattern du groupe choisi.
// A l'arret : Play partira d'ici. Les autres groupes avancent d'autant (ils restent ensemble).
void MainWindow::playFromPatternRow (int localRow)
{
    // Le pattern affiche : Play le joue, meme s'il n'est ni dans une scene ni dans la Song
    if (sequencer.songMode())
        setSongMode (false);
    const int g = state.group;
    const bool playing = transport->playing();
    const int now = playing ? (int) std::floor (transport->position()) + 1 : transport->rowIndexNow();
    patternCursor = localRow;
    pianoRoll->setCursorRow (localRow);
    transport->jumpTo (sequencer.alignRow (g, now, localRow));
    const int bar = localRow / seq::kRowsPerBar + 1, beat = localRow % seq::kRowsPerBar / 4 + 1;
    toast (QString ("CURSOR %1.%2.%3").arg (bar).arg (beat).arg (localRow % 4 + 1));
}

// Editeur de sample (Edit Loop) ouvert : le curseur de lecture suit les frappes de son son
void MainWindow::loopDialogPad (int pad, bool down)
{
    auto* d = qobject_cast<LoopDialog*> (openLoopDialog);
    if (! d || d->groupIndex() != state.group)
        return;
    if (padKeyboard ? state.sound == d->soundIndex() : pad == d->soundIndex())
        d->notePlayed (-1, down);
}

void MainWindow::backToPatternCursor()
{
    // Patterns (pas la Song) : apres Stop, Play repart du curseur du Piano Roll
    if (patternCursor > 0 && ! sequencer.songMode())
        transport->jumpTo (sequencer.alignRow (state.group, 0, std::min (patternCursor, std::max (0, sequencer.pattern (state.group).length - 1))));
}

// --- Instruments SFZ / Decent Sampler ------------------------------------------------------
void MainWindow::importInstrumentDialog()
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName (this, tr ("Import Instrument"), sampleStartDir ("instrumentDir"),
                                                       tr ("Instruments (*.sfz *.dspreset *.sf2 *.sf3)"));
    if (path.isEmpty())
        return;
    settings.setValue ("instrumentDir", QFileInfo (path).absolutePath());
    sessionSampleDir = QFileInfo (path).absolutePath();   // lot 2b
    importInstrument (path, state.sound);
}

QString MainWindow::choosePreset (const QString& path)
{
    // SoundFont : souvent plusieurs instruments (General MIDI : plus de 128) ; on en choisit un
    const auto presets = fzinst::listPresets (path.toStdString());
    if (presets.empty())
        return path;                                  // illisible : l'erreur viendra ensuite
    if (presets.size() == 1)
        return path + QString ("#preset=%1:%2").arg (presets[0].bank).arg (presets[0].program);
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Choose an instrument in %1").arg (QFileInfo (path).fileName()));
    dialog.resize (460, 520);
    auto* col = new QVBoxLayout (&dialog);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search (name, or number)"));
    search->setClearButtonEnabled (true);
    auto* list = new QListWidget;
    for (const auto& p : presets)
    {
        const QString bank = p.bank == 128 ? tr ("Drums  ") : p.bank > 0 ? tr ("Bank %1  ").arg (p.bank) : QString();
        auto* item = new QListWidgetItem (QString ("%1%2   %3").arg (bank).arg (p.program + 1, 3, 10, QChar ('0'))
                                             .arg (QString::fromStdString (p.name)));   // numero 1-128 (comme en General MIDI)
        item->setData (Qt::UserRole, QString ("%1:%2").arg (p.bank).arg (p.program));
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
    });
    auto* hint = new QLabel (tr ("%1 instruments in this SoundFont. Bank 128 = drum kits.").arg (presets.size()));
    hint->setObjectName ("hint");
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    col->addWidget (hint);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem())
        return {};
    return path + "#preset=" + list->currentItem()->data (Qt::UserRole).toString();
}

void MainWindow::importInstrument (const QString& chosen, int pad)
{
    QString path = chosen;
    const QString lowerPath = path.section ('#', 0, 0).toLower();
    if ((lowerPath.endsWith (".sf2") || lowerPath.endsWith (".sf3")) && ! path.contains ("#preset="))
    {
        path = choosePreset (path);
        if (path.isEmpty())
            return;
    }
    const fzinst::Instrument inst = fzinst::load (path.toStdString());
    const QString name = path.contains ("#preset=") ? QString::fromStdString (inst.name) : QFileInfo (path.section ('#', 0, 0)).completeBaseName();
    if (inst.empty())
    {
        QMessageBox::warning (this, tr ("Import Instrument"), tr ("%1: %2").arg (QFileInfo (path.section ('#', 0, 0)).fileName(), QString::fromStdString (inst.error)));
        return;
    }
    const std::vector<int> keys = inst.keys();
    std::set<std::pair<int, int>> layers;
    int rr = 1;
    for (const auto& z : inst.zones)
    {
        layers.insert ({ z.lovel, z.hivel });
        rr = std::max (rr, z.rrLen);
    }
    const int g = state.group;

    // Choix a chaque import : un son melodique, ou un kit (une note par pad)
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Import Instrument"));
    auto* col = new QVBoxLayout (&dialog);
    auto* title = new QLabel (QString ("<b>%1</b>").arg (name.toHtmlEscaped()));
    col->addWidget (title);
    auto* info = new QLabel (tr ("%1 samples, notes %2 to %3, %4 velocity layer(s)%5")
                                 .arg (inst.zones.size()).arg (session::noteName (keys.front()), session::noteName (keys.back()))
                                 .arg (layers.size()).arg (rr > 1 ? tr (", %1 alternating takes (round robin)").arg (rr) : QString()));
    info->setObjectName ("hint");
    col->addWidget (info);
    col->addSpacing (8);
    auto* melodic = new QRadioButton (tr ("One sound: pad %1 of group %2, played with the keyboard (all notes)").arg (pad).arg (groupName (g)));
    auto* kit = new QRadioButton (tr ("Drum kit: one note per pad, on the 16 pads of group %1").arg (groupName (g)));
    (inst.looksLikeKit() ? kit : melodic)->setChecked (true);
    col->addWidget (melodic);
    col->addWidget (kit);
    auto* firstRow = new QHBoxLayout;
    auto* firstLabel = new QLabel (tr ("First note (pad 1)"));
    auto* first = new QSpinBox;
    first->setRange (0, 112);
    const bool has36 = std::find (keys.begin(), keys.end(), 36) != keys.end();
    first->setValue (has36 ? 36 : keys.front());
    auto showFirst = [first] { first->setSuffix (QString ("  (%1)").arg (session::noteName (first->value()))); };
    showFirst();
    connect (first, &QSpinBox::valueChanged, &dialog, showFirst);
    firstRow->addSpacing (24);
    firstRow->addWidget (firstLabel);
    firstRow->addWidget (first);
    firstRow->addStretch (1);
    col->addLayout (firstRow);
    auto enableFirst = [kit, first, firstLabel] { first->setEnabled (kit->isChecked()); firstLabel->setEnabled (kit->isChecked()); };
    enableFirst();
    connect (kit, &QRadioButton::toggled, &dialog, enableFirst);
    auto* warn = new QLabel (tr ("The samples stay in the instrument folder (they are not copied with the project)."));
    warn->setObjectName ("hint");
    warn->setWordWrap (true);
    col->addSpacing (6);
    col->addWidget (warn);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const int releaseMs = inst.release > 0 ? std::clamp ((int) std::lround (inst.release * 1000), 20, 5000) : 300;
    if (melodic->isChecked())
    {
        rememberSounds ({ { g, pad } }, {}, tr ("Import instrument"));
        const size_t i = (size_t) session::State::index (g, pad);
        state.playMode[i] = session::State::Gate;     // la note tient tant que la touche est enfoncee
        state.releaseMs[i] = releaseMs;
        setPadSample (g, pad, path, false);
        selectSound (pad);
        toast ("INSTRUMENT " + name.toUpper() + ": PLAY IT WITH THE KEYBOARD");
        return;
    }
    std::vector<std::pair<int, int>> pads;
    for (int p = 1; p <= 16; ++p)
        pads.push_back ({ g, p });
    rememberSounds (pads, {}, tr ("Import drum kit"));
    int placed = 0;
    for (int p = 1; p <= 16; ++p)
    {
        const int key = first->value() + p - 1;
        if (std::find (keys.begin(), keys.end(), key) == keys.end())
            continue;                                 // pas de sample sur cette note : pad laisse tel quel
        const size_t i = (size_t) session::State::index (g, p);
        state.playMode[i] = session::State::OneShot;
        state.samples[i] = path + QString ("#key=%1").arg (key);
        ++placed;
    }
    syncSamples();
    refreshAll();
    toast (QString ("KIT %1: %2 PADS").arg (name.toUpper()).arg (placed));
}

// --- Plugins VST3 / AU (V5a) ------------------------------------------------------------------
void MainWindow::scanPlugins (std::function<void (const QString&)> progress, std::function<void (const QString&)> done)
{
    // Le moteur cherche les plugins dans un processus a part. S'il plante sur un plugin, on
    // relance : ce plugin est saute (fichier .dead), jusqu'a 8 fois.
    const QString program = EngineLink::findEngine();
    if (program.isEmpty())
    {
        done (tr ("The sound engine (fuzzy_pad_sound) was not found: is it compiled? "
                  "(cmake --build prototypes/pad-sound/build)"));
        return;
    }
    QDir().mkpath (QFileInfo (plugins::listFile()).absolutePath());
    auto attempts = std::make_shared<int> (0);
    auto run = std::make_shared<std::function<void()>>();
    *run = [this, program, progress, done, attempts, run]
    {
        auto* p = new QProcess (this);
        auto finished = std::make_shared<bool> (false);
        connect (p, &QProcess::readyReadStandardOutput, this, [p, progress, finished]
        {
            for (const QString& line : QString::fromUtf8 (p->readAllStandardOutput()).split ('\n', Qt::SkipEmptyParts))
                if (line.startsWith ("SCAN "))
                    progress (tr ("Checking %1").arg (QFileInfo (line.mid (5).trimmed()).fileName()));
                else if (line.startsWith ("DONE"))
                    *finished = true;
        });
        connect (p, &QProcess::errorOccurred, this, [p, done] (QProcess::ProcessError e)
        {
            if (e == QProcess::FailedToStart)
            {
                p->deleteLater();
                done (tr ("The sound engine could not be started for the search."));
            }
        });
        connect (p, &QProcess::finished, this, [p, progress, done, attempts, run, finished] (int code, QProcess::ExitStatus status)
        {
            p->deleteLater();
            if (*finished)
            {
                done ({});
                return;
            }
            if ((status == QProcess::CrashExit || code != 0) && ++*attempts < 8)
            {
                progress (tr ("A plugin crashed during the check: it is skipped, the search goes on..."));
                (*run)();
                return;
            }
            done (tr ("The search stopped before the end (code %1). Is the sound engine up to date?").arg (code));
        });
        // Formats coches et dossiers en plus (Settings > Plugins)
        QStringList formats;
        for (const QString& f : { QString ("VST3"), QString ("AudioUnit") })
            if (plugins::formatOn (f))
                formats << f;
        p->start (program, { "--scan-plugins", plugins::listFile(), "--plugin-formats", formats.join (','),
                             "--plugin-paths", plugins::extraPaths().join (';') });
    };
    (*run)();
}

QWidget* MainWindow::prefPlugins()
{
    // Settings > Plugins : Manager (cocher les plugins, etat) et Locations (dossiers de recherche)
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    auto* tabs = new QTabWidget;
    col->addWidget (tabs, 1);

    // --- Manager
    auto* manager = new QWidget;
    auto* mcol = new QVBoxLayout (manager);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search (name, maker, format)"));
    search->setClearButtonEnabled (true);
    mcol->addWidget (search);
    auto* list = new QTreeWidget;
    list->setHeaderLabels ({ tr ("Plugin"), tr ("Format"), tr ("Maker"), tr ("Type"), tr ("Status") });
    list->setRootIsDecorated (false);
    list->setSortingEnabled (true);
    mcol->addWidget (list, 1);
    auto* status = new QLabel;
    status->setObjectName ("hint");
    status->setWordWrap (true);
    auto filling = std::make_shared<bool> (false);
    auto fill = [list, status, filling, search]
    {
        *filling = true;
        list->clear();
        const QStringList off = plugins::disabled();
        const QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
        int count = 0;
        for (const auto& p : plugins::load())
        {
            auto* item = new QTreeWidgetItem ({ p.name, p.format == "AudioUnit" ? "AU" : p.format, p.maker,
                                                p.instrument ? tr ("Instrument") : tr ("Effect"),
                                                bad.contains (p.name) ? QString::fromUtf8 ("⚠ ") + tr ("Window crashed") : QString() });
            item->setFlags (item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState (0, off.contains (p.key()) ? Qt::Unchecked : Qt::Checked);
            item->setData (0, Qt::UserRole, p.key());
            if (! plugins::formatOn (p.format))
                item->setDisabled (true);            // format decoche plus bas
            list->addTopLevelItem (item);
            ++count;
        }
        for (const QString& f : plugins::scanCrashed())   // plantes pendant la recherche : jamais charges
        {
            auto* item = new QTreeWidgetItem ({ QFileInfo (f).completeBaseName(), QFileInfo (f).suffix().toUpper(), QString(), QString(),
                                                QString::fromUtf8 ("⛔ ") + tr ("Crashed during scan") });
            item->setDisabled (true);
            list->addTopLevelItem (item);
        }
        list->sortItems (0, Qt::AscendingOrder);
        for (int c = 0; c < 5; ++c)
            list->resizeColumnToContents (c);
        status->setText (tr ("%1 plugin(s). Unchecked plugins are not offered in the menus.").arg (count));
        *filling = false;
        const QString t = search->text();
        for (int i = 0; i < list->topLevelItemCount(); ++i)
        {
            auto* it = list->topLevelItem (i);
            it->setHidden (! t.isEmpty() && ! (it->text (0) + " " + it->text (1) + " " + it->text (2)).contains (t, Qt::CaseInsensitive));
        }
    };
    connect (search, &QLineEdit::textChanged, page, [list] (const QString& t)
    {
        for (int i = 0; i < list->topLevelItemCount(); ++i)
        {
            auto* it = list->topLevelItem (i);
            it->setHidden (! t.isEmpty() && ! (it->text (0) + " " + it->text (1) + " " + it->text (2)).contains (t, Qt::CaseInsensitive));
        }
    });
    connect (list, &QTreeWidget::itemChanged, page, [filling] (QTreeWidgetItem* item, int column)
    {
        if (*filling || column != 0 || item->data (0, Qt::UserRole).toString().isEmpty())
            return;
        QStringList off = plugins::disabled();
        const QString key = item->data (0, Qt::UserRole).toString();
        off.removeAll (key);
        if (item->checkState (0) == Qt::Unchecked)
            off << key;
        plugins::setDisabled (off);
    });
    auto* checkRow = new QHBoxLayout;
    auto* all = new QPushButton (tr ("Check all"));
    auto* none = new QPushButton (tr ("Uncheck all"));
    auto setAll = [list, filling] (bool on)
    {
        QStringList off = plugins::disabled();
        *filling = true;
        for (int i = 0; i < list->topLevelItemCount(); ++i)
        {
            auto* it = list->topLevelItem (i);
            const QString key = it->data (0, Qt::UserRole).toString();
            if (it->isHidden() || key.isEmpty())
                continue;                            // seulement ceux affiches (recherche)
            it->setCheckState (0, on ? Qt::Checked : Qt::Unchecked);
            off.removeAll (key);
            if (! on)
                off << key;
        }
        *filling = false;
        plugins::setDisabled (off);
    };
    connect (all, &QPushButton::clicked, page, [setAll] { setAll (true); });
    connect (none, &QPushButton::clicked, page, [setAll] { setAll (false); });
    checkRow->addWidget (all);
    checkRow->addWidget (none);
    checkRow->addStretch (1);
    mcol->addLayout (checkRow);
    auto* useVst3 = new QCheckBox (tr ("Use VST3 plugins"));
    auto* useAu = new QCheckBox (tr ("Use Audio Units (Mac)"));
    useVst3->setChecked (plugins::formatOn ("VST3"));
    useAu->setChecked (plugins::formatOn ("AudioUnit"));
    connect (useVst3, &QCheckBox::toggled, page, [fill] (bool on) { QSettings().setValue ("plugins/useVST3", on); fill(); });
    connect (useAu, &QCheckBox::toggled, page, [fill] (bool on) { QSettings().setValue ("plugins/useAudioUnit", on); fill(); });
    mcol->addWidget (useVst3);
    mcol->addWidget (useAu);
    auto* hint = new QLabel (tr ("VST2 plugins are not supported (Steinberg no longer distributes the VST2 kit): use their VST3 or AU version."));
    hint->setObjectName ("hint");
    hint->setWordWrap (true);
    mcol->addWidget (hint);
    tabs->addTab (manager, tr ("Manager"));

    // --- Locations
    auto* locations = new QWidget;
    auto* lcol = new QVBoxLayout (locations);
    auto* paths = new QListWidget;
    auto fillPaths = [paths]
    {
        paths->clear();
        for (const QString& p : plugins::standardPaths())
        {
            auto* item = new QListWidgetItem (QString::fromUtf8 ("\U0001F4C1  ") + p + "   " + tr ("(standard)"));
            item->setFlags (Qt::ItemIsEnabled);          // toujours cherche, non modifiable
            item->setForeground (QColor (140, 140, 150));
            paths->addItem (item);
        }
        for (const QString& p : plugins::extraPaths())
        {
            auto* item = new QListWidgetItem (QString::fromUtf8 ("\U0001F4C1  ") + p);
            item->setData (Qt::UserRole, p);
            paths->addItem (item);
        }
    };
    fillPaths();
    lcol->addWidget (paths, 1);
    auto* pathRow = new QHBoxLayout;
    auto* add = new QPushButton (tr ("Add..."));
    auto* remove = new QPushButton (tr ("Remove"));
    connect (add, &QPushButton::clicked, page, [page, fillPaths]
    {
        const QString d = QFileDialog::getExistingDirectory (page, tr ("Folder with VST3 plugins"));
        if (d.isEmpty())
            return;
        QStringList p = plugins::extraPaths();
        if (! p.contains (d))
            p << d;
        QSettings().setValue ("plugins/paths", p);
        fillPaths();
    });
    connect (remove, &QPushButton::clicked, page, [paths, fillPaths]
    {
        if (! paths->currentItem() || paths->currentItem()->data (Qt::UserRole).toString().isEmpty())
            return;
        QStringList p = plugins::extraPaths();
        p.removeAll (paths->currentItem()->data (Qt::UserRole).toString());
        QSettings().setValue ("plugins/paths", p);
        fillPaths();
    });
    pathRow->addWidget (add);
    pathRow->addWidget (remove);
    pathRow->addStretch (1);
    lcol->addLayout (pathRow);
    auto* lhint = new QLabel (tr ("Your own folders are searched for VST3 plugins. Audio Units are found by the system. Click Rescan after a change."));
    lhint->setObjectName ("hint");
    lhint->setWordWrap (true);
    lcol->addWidget (lhint);
    tabs->addTab (locations, tr ("Locations"));

    // --- Rescan (sous les onglets)
    auto* row = new QHBoxLayout;
    auto* scan = new QPushButton (tr ("Rescan"));
    row->addWidget (scan);
    row->addWidget (status, 1);
    col->addLayout (row);
    fill();
    QPointer<QLabel> statusPtr (status);
    QPointer<QPushButton> scanPtr (scan);
    connect (scan, &QPushButton::clicked, page, [this, scan, status, fill, statusPtr, scanPtr]
    {
        scan->setEnabled (false);
        status->setText (tr ("Searching... (this can take a few minutes the first time)"));
        scanPlugins ([statusPtr] (const QString& text) { if (statusPtr) statusPtr->setText (text); },
                     [statusPtr, scanPtr, fill] (const QString& error)
                     {
                         if (! statusPtr) return;
                         fill();
                         if (! error.isEmpty())
                             statusPtr->setText (error);
                         scanPtr->setEnabled (true);
                     });
    });
    return page;
}

void MainWindow::loadPluginDialog (int pad)
{
    QList<plugins::Info> found;
    for (const auto& p : plugins::load())
        if (p.instrument && plugins::usable (p))     // coche dans Settings > Plugins > Manager
            found << p;
    if (found.isEmpty())
    {
        if (QMessageBox::question (this, tr ("Load Instrument Plugin"),
                                   tr ("No instrument plugin known yet. Search the plugins installed on this computer now?"))
            == QMessageBox::Yes)
            openSettings (5);                         // Settings > Plugins
        return;
    }
    QDialog dialog (this);
    dialog.setWindowTitle (tr ("Instrument plugin for pad %1 of group %2").arg (pad).arg (groupName (state.group)));
    dialog.resize (480, 480);
    auto* col = new QVBoxLayout (&dialog);
    auto* search = new QLineEdit;
    search->setPlaceholderText (tr ("Search"));
    search->setClearButtonEnabled (true);
    auto* list = new QListWidget;
    for (int k = 0; k < found.size(); ++k)
    {
        auto* item = new QListWidgetItem (QString ("%1   (%2, %3)").arg (found[k].name, found[k].maker, found[k].format));
        item->setData (Qt::UserRole, k);
        list->addItem (item);
    }
    list->setCurrentRow (0);
    connect (search, &QLineEdit::textChanged, &dialog, [list] (const QString& t)
    {
        for (int i = 0; i < list->count(); ++i)
            list->item (i)->setHidden (! t.isEmpty() && ! list->item (i)->text().contains (t, Qt::CaseInsensitive));
    });
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect (list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    col->addWidget (search);
    col->addWidget (list, 1);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted || ! list->currentItem())
        return;
    const plugins::Info& chosen = found[list->currentItem()->data (Qt::UserRole).toInt()];
    const QString file = plugins::newSound (chosen);
    if (file.isEmpty())
        return;
    const int g = state.group;
    rememberSounds ({ { g, pad } }, {}, tr ("Load plugin"));
    state.playMode[(size_t) session::State::index (g, pad)] = session::State::Gate;   // la note tient
    pendingPluginWindow = g * 16 + pad - 1;
    setPadSample (g, pad, file, false);
    selectSound (pad);
    toast ("PLUGIN " + chosen.name.toUpper() + ": PLAY IT WITH THE KEYBOARD");
}

bool MainWindow::savePluginStates (const QString& projectFolder)
{
    // Chaque son plugin : son etat actuel dans NOM.fuzzy/plugins/A-05.fzplugin (le moteur l'ecrit)
    if (! engine->running())
        return true;
    const bool fxOk = saveFxStates (projectFolder);  // effets en insert (V5b) : FX-A-1.fzplugin...
    QHash<QString, int> waiting;                     // fichier -> son
    for (int g = 0; g < kGroups; ++g)
        for (int p = 1; p <= 16; ++p)
        {
            const size_t i = (size_t) session::State::index (g, p);
            if (! plugins::isPluginSound (state.samples[i]))
                continue;
            const QString target = projectFolder + QString ("/plugins/%1-%2.fzplugin").arg (groupName (g)).arg (p, 2, 10, QChar ('0'));
            QDir().mkpath (projectFolder + "/plugins");
            waiting.insert (target, (int) i);
            engine->savePlugin (g, p, target);
        }
    if (waiting.isEmpty())
        return fxOk;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot (true);
    connect (&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    int failed = 0;
    auto conn = connect (engine, &EngineLink::pluginSaved, &loop, [&] (int, int, const QString& file, bool ok)
    {
        if (! waiting.contains (file))
            return;
        const int i = waiting.take (file);
        if (ok)
        {
            state.samples[(size_t) i] = file;        // le son pointe sur le fichier du projet
            sentSamples[(size_t) i] = sampleKey ((int) i / 16, (int) i % 16 + 1, file);   // deja charge
        }
        else
            ++failed;
        if (waiting.isEmpty())
            loop.quit();
    });
    timeout.start (5000);
    loop.exec();
    disconnect (conn);
    if (failed || ! waiting.isEmpty())
        QMessageBox::warning (this, tr ("Save Project"), tr ("The settings of %1 plugin(s) could not be saved.").arg (failed + waiting.size()));
    return fxOk && failed == 0 && waiting.isEmpty();
}

// --- Le moteur a plante (le plus souvent un plugin) : on le relance avec le projet ----------
void MainWindow::restartAfterCrash()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (! lastWindowPlugin.isEmpty() && now - lastWindowMs < 15000)   // plantage juste apres l'ouverture d'une fenetre
    {
        QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
        if (! bad.contains (lastWindowPlugin))
            bad << lastWindowPlugin;
        QSettings().setValue ("plugins/badWindows", bad);
        if (! lastWindowKey.isEmpty())               // et decoche (Settings > Plugins > Manager)
        {
            QStringList off = plugins::disabled();
            if (! off.contains (lastWindowKey))
                plugins::setDisabled (off << lastWindowKey);
        }
        statusBar()->showMessage (tr ("The window of %1 crashed the audio engine: it is now marked.").arg (lastWindowPlugin), 8000);
        lastWindowPlugin.clear();
    }
    engineCrashes.append (now);
    while (! engineCrashes.isEmpty() && now - engineCrashes.first() > 60000)
        engineCrashes.removeFirst();                 // les plantages de la derniere minute
    bool anyPlugin = false;
    for (const QString& s : state.samples)
        anyPlugin |= plugins::isPluginSound (s);
    for (const auto& c : state.fxPath)               // effets en insert (V5b) : des plugins aussi
        for (const QString& f : c)
            anyPlugin |= ! f.isEmpty();
    if (engineCrashes.size() >= 2 && anyPlugin && ! pluginsSuspended)
    {
        // Deux plantages en une minute : un plugin est sans doute en cause. Relance sans eux.
        pluginsSuspended = true;
        QMessageBox::warning (this, tr ("Audio engine"),
                              tr ("The audio engine crashed twice in a minute, probably because of a plugin.\n\n"
                                  "It restarts now WITHOUT the plugins (their pads stay in the project, silent). "
                                  "Remove or replace the plugin that causes the problem, then reopen the project "
                                  "to hear the plugins again."));
    }
    else if (engineCrashes.size() >= 4)
    {
        QMessageBox::critical (this, tr ("Audio engine"),
                               tr ("The audio engine keeps crashing: it is not restarted. Save your project, then restart DAW Pulses."));
        return;
    }
    toast ("AUDIO ENGINE CRASHED: RESTARTING");
    QTimer::singleShot (1000, this, [this]
    {
        if (! engine->start (QSettings().value ("output").toString()))
            setEngineText (engine->error());
        // Les samples, plugins, boucles et le MIDI sont renvoyes quand il repond (stateChanged)
    });
}

void MainWindow::openPluginWindow (int g, int pad, bool askIfRisky)
{
    const QString path = state.samples[(size_t) session::State::index (g, pad)];
    if (! plugins::isPluginSound (path))
        return;
    const QString name = plugins::nameOf (path);
    if (QSettings().value ("plugins/badWindows").toStringList().contains (name))
    {
        if (! askIfRisky)                            // ouverture automatique (chargement) : non
        {
            statusBar()->showMessage (tr ("%1: its window crashed the engine before, it is not opened automatically.").arg (name), 6000);
            return;
        }
        QMessageBox box (QMessageBox::Warning, tr ("Plugin window"),
                         tr ("The window of %1 made the audio engine crash before (the sound stops, then comes back).\n\n"
                             "Open it anyway?").arg (name), QMessageBox::NoButton, this);
        auto* open = box.addButton (tr ("Open anyway"), QMessageBox::AcceptRole);
        auto* forget = box.addButton (tr ("Open and forget the warning"), QMessageBox::ResetRole);
        box.addButton (QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == forget)
        {
            QStringList bad = QSettings().value ("plugins/badWindows").toStringList();
            bad.removeAll (name);
            QSettings().setValue ("plugins/badWindows", bad);
        }
        else if (box.clickedButton() != open)
            return;
    }
    lastWindowPlugin = name;
    lastWindowKey = plugins::keyOf (path);
    lastWindowMs = QDateTime::currentMSecsSinceEpoch();
    // V6a3 : le moteur est un programme separe ; en vrai plein ecran macOS lui donne son propre bureau,
    // sa fenetre ne peut donc pas passer devant. On le dit, au lieu de laisser croire a une panne.
    if (isFullScreen())
        statusBar()->showMessage (tr ("%1: in fullscreen its window stays behind — use a maximized window instead "
                                      "(double-click the title bar).").arg (name), 8000);
    engine->editPlugin (g, pad);
}

// V6o : Note Repeat (V6s : l'arpege est par son) -------------------------------------------
void MainWindow::setNoteRepeat (bool on)
{
    noteRepeat->on = on;
    if (! on)
    {
        nrPage = 0;
        noteRepeat->menu = false;
        noteRepeat->lock = false;
        noteRepeat->releaseRepeat();                 // V6s : les arpeges des sons continuent
    }
    refreshRepeatButton();
    toast (on ? QString ("REPEAT %1").arg (NoteRepeat::rateName (noteRepeat->rate)) : QString ("NOTE REPEAT OFF"));
    if (maschine)
        maschine->updateScreens();
}

// Comme le pilote : 1er appui = marche + menu ; menu ouvert sans LOCK = arret ; avec LOCK :
// le menu se ferme (il continue) ; menu ferme (LOCK) : il se rouvre
void MainWindow::noteRepeatButton()
{
    if (! noteRepeat->on)
    {
        noteRepeat->menu = true;
        nrPage = 0;
        setNoteRepeat (true);
        return;
    }
    if (! noteRepeat->menu)
    {
        noteRepeat->menu = true;
        nrPage = 0;
    }
    else if (noteRepeat->lock)
        noteRepeat->menu = false;
    else
    {
        setNoteRepeat (false);
        return;
    }
    refreshRepeatButton();
    if (maschine)
        maschine->updateScreens();
}

// V6s : Shift + NOTE REPEAT : la page ARP du son choisi, sans allumer le REPEAT ; encore : fermer
void MainWindow::arpMenuButton()
{
    if (noteRepeat->menu)
        noteRepeat->menu = false;
    else
    {
        noteRepeat->menu = true;
        nrPage = 1;
    }
    refreshRepeatButton();
    if (maschine)
    {
        maschine->updateLights();
        maschine->updateScreens();
    }
}

void MainWindow::noteRepeatLock()
{
    noteRepeat->lock = ! noteRepeat->lock;
    if (noteRepeat->lock && noteRepeat->on)
        noteRepeat->menu = false;                    // on peut aller dans les autres ecrans
    else if (! noteRepeat->lock && ! noteRepeat->menu && noteRepeat->on)
    {
        setNoteRepeat (false);                       // deverrouille, menu ferme : arret
        return;
    }
    toast (noteRepeat->lock ? "NOTE REPEAT LOCK" : "NOTE REPEAT UNLOCK");
    refreshRepeatButton();
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::nrKnob (int index, int delta)
{
    int& acc = nrKnobAcc[(size_t) index];
    acc += delta;
    const int n = acc / 8;
    acc %= 8;
    if (! n || index != 0)
        return;
    noteRepeat->rate = ((noteRepeat->rate + n) % NoteRepeat::kRates + NoteRepeat::kRates) % NoteRepeat::kRates;
    saveRepeatSettings();
}

void MainWindow::saveRepeatSettings()
{
    QSettings s;
    s.setValue ("noteRepeat/rateName", QString (NoteRepeat::rateName (noteRepeat->rate)));
    refreshRepeatButton();
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::refreshRepeatButton()
{
    if (! repeatButton)
        return;
    const QSignalBlocker block (repeatButton);
    repeatButton->setChecked (noteRepeat->on);
    repeatButton->setText (QString ("%1 %2%3").arg (tr ("Repeat"), NoteRepeat::rateName (noteRepeat->rate), noteRepeat->lock ? " L" : ""));
    refreshArpPanel();
}

// Boutons au-dessus de l'ecran gauche (1 a 4, 120 px chacun) : un libelle, en blanc s'il est allume
static void menuButtons (fc::Canvas& left, const QColor& acc, const std::array<std::pair<std::string, bool>, 4>& b,
                         const std::string& title, bool lock)
{
    left.fill (fc::kBlack);
    left.fillRect (0, 0, 480, 26, fc::Rgb { (uint8_t) acc.red(), (uint8_t) acc.green(), (uint8_t) acc.blue() });
    for (int k = 0; k < 4; ++k)
    {
        if (b[(size_t) k].first.empty())
            continue;
        if (b[(size_t) k].second)
            left.fillRect (k * 120, 0, 120, 26, fc::kWhite);
        left.text (k * 120 + 8, 5, b[(size_t) k].first, fc::kBlack);
    }
    left.fillRect (0, 26, 480, 2, fc::Rgb { 40, 40, 46 });
    left.text (8, 34, title + (lock ? "   LOCK" : ""), fc::kWhite);
}

// Ecran gauche : le menu ; ecran droit : un bandeau en bas a droite (REPEAT en marche)
void MainWindow::paintNoteRepeat (fc::Canvas& left, fc::Canvas& right) const
{
    const QColor acc = groupColor (state.group);
    if (noteRepeat->menu && nrPage == 2)             // V6p : page STEPS (son choisi)
        paintArpSteps (left);
    else if (noteRepeat->menu && nrPage == 1)        // V6s : page ARP (son choisi)
        paintArpPage (left);
    else if (noteRepeat->menu)                       // page REPEAT
    {
        menuButtons (left, acc, { { { "", false }, { "", false }, { "HOLD", (bool) noteRepeat->hold }, { "ARP >", false } } },
                     noteRepeat->on ? "NOTE REPEAT" : "NOTE REPEAT (off)", noteRepeat->lock);
        left.text (8, 64, "Rate", fc::Rgb { 150, 150, 160 });
        left.text (8, 84, NoteRepeat::rateName (noteRepeat->rate), fc::kWhite, 2);
        left.text (8, 212, noteRepeat->lock ? "LOCK on: NOTE REPEAT = hide menu, it keeps running"
                                            : "NOTE REPEAT again = stop    LOCK = keep running", fc::Rgb { 150, 150, 160 });
        left.text (8, 230, "Sounds with their Arp on are not repeated", fc::Rgb { 150, 150, 160 });
        left.text (8, 248, "ARP > = arpeggio of the chosen sound", fc::Rgb { 150, 150, 160 });
    }
    if (! noteRepeat->on)
        return;
    const std::string badge = std::string ("REPEAT ") + NoteRepeat::rateName (noteRepeat->rate) + (noteRepeat->lock ? " L" : "");
    const int w = fc::Canvas::textWidth (badge) + 16;
    right.fillRect (478 - w, 246, w, 22, rgb (acc));
    right.text (478 - w + 8, 249, badge, fc::kBlack);
}

// V6q : le pad d'arrivee joue sa propre note par defaut (pads 1-4 : C4 ; 5-16 : la gamme depuis C3).
// Un sample (ou un pad de kit) est charge a la hauteur de son pad : il la garde tout seul. Un synthe,
// un instrument joue en notes ou un plugin joue la note telle quelle : on corrige son Pitch.
MainWindow::SoundCopy MainWindow::retuned (SoundCopy s, int fromPad, int toPad) const
{
    if (fromPad == toPad)
        return s;
    const bool sample = ! s.sample.isEmpty() && ! plugins::isPluginSound (s.sample)
                        && (! session::isInstrumentPath (s.sample) || s.sample.contains ("#key="));
    if (! sample)
        s.pitch = std::clamp (s.pitch - noteShift (fromPad, toPad), 64 - 24, 64 + 24);
    return s;
}

// V6q : copier / coller des notes du Piano Roll ----------------------------------------------
bool MainWindow::copyRollNotes (bool cut)
{
    const QList<QPoint> sel = pianoRoll->selection();   // x = ligne, y = note
    if (sel.isEmpty())
        return false;
    if (cut && refuseRollLocked())                   // lot 4 : Cut refuse (rien n'est copie)
        return true;
    const seq::Pattern p = sequencer.pattern (state.group);
    const int t = state.sound - 1;
    int first = seq::kMaxRows;
    for (const QPoint& n : sel)
        first = std::min (first, n.x());
    rollClipboard.clear();
    for (const QPoint& n : sel)
    {
        const seq::Cell& c = p.rows[(size_t) n.x()][(size_t) t];
        if (! c.empty())
            rollClipboard.push_back ({ n.x() - first, n.y(), c });
    }
    if (rollClipboard.empty())
        return false;
    rollClipLast = true;
    if (cut)
    {
        remember (state.group);
        pianoRoll->deleteSelection();
    }
    statusBar()->showMessage (tr ("%n note(s) %1 — choose a sound (or a group), then Paste at the Piano Roll cursor", "",
                                  (int) rollClipboard.size()).arg (cut ? tr ("cut") : tr ("copied")), 4000);
    toast (QString ("%1 %2 NOTE(S)").arg (cut ? "CUT" : "COPY").arg (rollClipboard.size()));
    return true;
}

void MainWindow::pasteRollNotes()
{
    if (refuseRollLocked())                          // lot 4
        return;
    // Chaque note a sa place depuis le curseur du Piano Roll, dans la piste du son choisi ; une case
    // deja occupee devient un accord (comme quand on pose une note a la souris)
    const int g = state.group, t = state.sound - 1;
    const int base = pianoRoll->cursor(), length = sequencer.patternLength (g);
    remember (g);
    seq::Pattern pat = sequencer.pattern (g);
    QList<QPoint> pasted;
    int lost = 0;
    for (const RollNote& n : rollClipboard)
    {
        const int row = base + n.row;
        if (row >= length)
        {
            ++lost;
            continue;
        }
        seq::Cell& c = pat.rows[(size_t) row][(size_t) t];
        QList<int> notes = PianoRollView::notesOf (c);
        if (c.empty())
            c = { n.pitch, n.cell.velocity, n.cell.length, n.cell.offset };
        if (! notes.contains (n.pitch) && notes.size() <= seq::kChordExtra)
            notes << n.pitch;
        c = PianoRollView::withNotes (c, notes);
        sequencer.setCell (g, row, t, c);
        pasted << QPoint (row, n.pitch);
    }
    pianoRoll->setSelection (pasted);
    if (patternView)
        patternView->update();
    toast (QString ("PASTE %1 NOTE(S) > %2 %3").arg (pasted.size()).arg (groupName (g)).arg (state.sound.load(), 2, 10, QChar ('0')));
    statusBar()->showMessage (lost > 0 ? tr ("%n note(s) pasted, %1 left out (end of the pattern)", "", (int) pasted.size()).arg (lost)
                                       : tr ("%n note(s) pasted", "", (int) pasted.size()), 3000);
}

// V6p / V6s : onglet Repeat : le REPEAT (global) et l'Arp du son choisi ---------------------
QWidget* MainWindow::buildArpTab()
{
    // 1re ligne : REPEAT (pour toute l'appli) : vitesse, Lock, Hold (des arpeges), etat.
    // 2e ligne : l'Arp du son choisi : allume / eteint, vitesse, sens, octaves, pas, swing.
    // Dessous : ses 16 pas. La 2e ligne et la grille sont grisees quand l'Arp du son est eteint.
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto label = [] (const QString& t)
    {
        auto* l = new QLabel (t);
        l->setObjectName ("hint");
        return l;
    };
    auto* head = new QHBoxLayout;
    arpTitle = new QLabel (tr ("REPEAT"));
    arpTitle->setObjectName ("section");
    rptRate = new QComboBox;
    for (int r = 0; r < NoteRepeat::kRates; ++r)
        rptRate->addItem (NoteRepeat::rateName (r));
    rptRate->setFocusPolicy (Qt::NoFocus);
    rptRate->setToolTip (tr ("Rate of the Note Repeat (Maschine: knob 1 of the NOTE REPEAT menu)"));
    rptLock = new QPushButton (tr ("Lock"));
    rptLock->setCheckable (true);
    rptLock->setFocusPolicy (Qt::NoFocus);
    rptLock->setObjectName ("keys");
    rptLock->setToolTip (tr ("Lock: keeps running when the Maschine menu is closed (Maschine: LOCK)"));
    arpHoldButton = new QPushButton (tr ("Hold"));
    arpHoldButton->setObjectName ("arpHold");
    arpHoldButton->setCheckable (true);
    arpHoldButton->setFocusPolicy (Qt::NoFocus);
    arpHoldButton->setStyleSheet ("QPushButton#arpHold:checked { background: #8cc8ff; color: #0b1724; font-weight: bold;"
                                  " border: 1px solid #b8ddff; border-radius: 4px; }");
    arpHoldButton->setToolTip (tr ("Hold (all sounds): arpeggios keep playing after you release, until the next chord (Maschine: NOTE REPEAT menu, button 3)"));
    arpStateLabel = new QLabel;
    arpStateLabel->setObjectName ("hint");
    auto* hint = new QLabel (tr ("click On = step on / off (drag = several) · drag the bars = velocity, transpose, chance · "
                                 "click Length / Ratchet = next value · double-click or Option + click = default · wheel = fine"));
    hint->setObjectName ("hint");
    registerHint (hint, "REPEAT");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setMinimumWidth (0);
    head->addWidget (arpTitle);
    head->addSpacing (10);
    head->addWidget (label (tr ("Rate")));
    head->addWidget (rptRate);
    head->addSpacing (8);
    head->addWidget (rptLock);
    head->addWidget (arpHoldButton);
    head->addSpacing (12);
    head->addWidget (arpStateLabel);
    head->addWidget (hint, 1);
    head->addStretch (1);
    col->addLayout (head);

    auto* row2 = new QHBoxLayout;
    arpSoundTitle = new QLabel;
    arpSoundTitle->setObjectName ("section");
    arpOnButton = new QPushButton (tr ("Arp"));
    arpOnButton->setObjectName ("keys");
    arpOnButton->setCheckable (true);
    arpOnButton->setFocusPolicy (Qt::NoFocus);
    arpOnButton->setToolTip (tr ("Arpeggio of this sound: on / off (also in the pad menu; Maschine: Shift + NOTE REPEAT, button 1)"));
    row2->addWidget (arpOnButton);                   // V6s2 : le bouton Arp d'abord, puis le nom du son
    row2->addSpacing (8);
    row2->addWidget (arpSoundTitle);
    row2->addStretch (1);
    col->addLayout (row2);
    auto* row3 = new QHBoxLayout;                    // V6s : les reglages de l'Arp sur leur ligne (largeur)
    arpRow = new QWidget;                            // ce qui se grise quand l'Arp du son est eteint
    auto* row2b = new QHBoxLayout (arpRow);
    row2b->setContentsMargins (0, 0, 0, 0);
    arpRate = new QComboBox;
    for (int r = 0; r < NoteRepeat::kRates; ++r)
        arpRate->addItem (NoteRepeat::rateName (r));
    arpRate->setFocusPolicy (Qt::NoFocus);
    rptDir = new QComboBox;
    for (int d = 0; d < NoteRepeat::kDirs; ++d)
        rptDir->addItem (NoteRepeat::dirName (d));
    rptDir->setFocusPolicy (Qt::NoFocus);
    rptOct = new QSpinBox;
    rptOct->setRange (-3, 3);
    rptOct->setFocusPolicy (Qt::ClickFocus);
    rptOct->setToolTip (tr ("Octaves added to the arpeggio (- = downwards)"));
    arpCount = new QSpinBox;
    arpCount->setRange (1, 16);
    arpCount->setFocusPolicy (Qt::ClickFocus);
    arpCount->setToolTip (tr ("Number of steps played (1 to 16), whatever the number of held notes"));
    arpSwing = new QSpinBox;
    arpSwing->setRange (0, 100);
    arpSwing->setSingleStep (5);
    arpSwing->setSuffix (" %");
    arpSwing->setFocusPolicy (Qt::ClickFocus);
    arpSwing->setToolTip (tr ("Swing of the arpeggio: even steps (2, 4...) come later, up to half a step"));
    auto* reset = new QPushButton (tr ("Reset"));
    reset->setFocusPolicy (Qt::NoFocus);
    reset->setToolTip (tr ("Back to 16 plain steps for this sound"));
    rptDir->setToolTip (tr ("Direction of the arpeggio"));
    arpRate->setMaximumWidth (84);                   // V6s : la ligne doit tenir dans l'onglet
    rptDir->setMaximumWidth (112);
    for (auto* sb : { rptOct, arpCount })
        sb->setMaximumWidth (72);
    arpSwing->setMaximumWidth (86);                  // « 100 % »
    arpSoundTitle->setMaximumWidth (320);
    // V6s : libelles courts, pour que la ligne tienne dans l'onglet
    for (auto [w, t] : std::initializer_list<std::pair<QWidget*, QString>> {
             { arpRate, tr ("Rate") }, { rptDir, tr ("Dir") }, { rptOct, tr ("Oct") }, { arpCount, tr ("Steps") }, { arpSwing, tr ("Swing") } })
    {
        row2b->addWidget (label (t));
        row2b->addWidget (w);
        row2b->addSpacing (6);
    }
    row2b->addWidget (reset);
    // V6s2 : Randomize : clic = un nouveau motif ; la fleche : quoi changer, et a quel point
    arpRandomButton = new QToolButton;
    arpRandomButton->setText (tr ("Randomize"));
    arpRandomButton->setPopupMode (QToolButton::MenuButtonPopup);
    arpRandomButton->setFocusPolicy (Qt::NoFocus);
    arpRandomButton->setToolTip (tr ("A new random pattern for this sound (Cmd+Z: back). Arrow: what changes, and how much (Maschine: STEPS page, button 4)"));
    {
        auto* m = new QMenu (arpRandomButton);
        struct Item { QString name, key; bool def; };
        const Item items[] { { tr ("On"), "lane0", true }, { tr ("Velocity"), "lane1", true }, { tr ("Length"), "lane2", true },
                             { tr ("Transpose (in the key)"), "lane3", true }, { tr ("Ratchet"), "lane4", true }, { tr ("Chance"), "lane5", true },
                             { "", "", false },
                             { tr ("Rate"), "param0", false }, { tr ("Direction"), "param1", false }, { tr ("Octaves"), "param2", false },
                             { tr ("Steps"), "param3", false } };
        m->addSection (tr ("Steps: what changes"));
        for (const Item& it : items)
        {
            if (it.key.isEmpty())
            {
                m->addSection (tr ("Arp settings"));
                continue;
            }
            auto* a = m->addAction (it.name);
            a->setCheckable (true);
            a->setChecked (QSettings().value ("arpRandom/" + it.key, it.def).toBool());
            const QString key = it.key;
            connect (a, &QAction::toggled, this, [key] (bool on) { QSettings().setValue ("arpRandom/" + key, on); });
        }
        m->addSeparator();
        auto* amountBox = new QWidget;
        auto* amountRow = new QHBoxLayout (amountBox);
        amountRow->setContentsMargins (12, 4, 12, 4);
        amountRow->addWidget (new QLabel (tr ("Amount")));
        auto* amount = new QSpinBox;
        amount->setRange (0, 100);
        amount->setSingleStep (10);
        amount->setSuffix (" %");
        amount->setValue (QSettings().value ("arpRandom/amount", 100).toInt());
        amount->setToolTip (tr ("100 %: all new; 20 %: a few steps change (a variation of your pattern)"));
        amount->setObjectName ("arpRandomAmount");
        connect (amount, &QSpinBox::valueChanged, this, [] (int v) { QSettings().setValue ("arpRandom/amount", v); });
        amountRow->addWidget (amount);
        auto* amountAction = new QWidgetAction (m);
        amountAction->setDefaultWidget (amountBox);
        m->addAction (amountAction);
        arpRandomButton->setMenu (m);
    }
    connect (arpRandomButton, &QToolButton::clicked, this, [this] { randomizeArp (currentSoundIndex()); });
    row2b->addWidget (arpRandomButton);
    row3->addWidget (arpRow);
    row3->addStretch (1);
    col->addLayout (row3);
    arpView = new ArpView (state);
    arpView->playingStep = [this] { return noteRepeat->shownStep (currentSoundIndex()); };
    col->addWidget (arpView, 1);

    auto editArp = [this] (auto change)               // un reglage de l'Arp du son choisi
    {
        const int si = currentSoundIndex();
        rememberArp (si);
        change (state.soundArp[(size_t) si]);
        arpChanged (si);
    };
    connect (rptRate, &QComboBox::currentIndexChanged, this, [this] (int r) { noteRepeat->rate = r; saveRepeatSettings(); });
    connect (rptLock, &QPushButton::clicked, this, [this] { noteRepeatLock(); });
    connect (arpHoldButton, &QPushButton::clicked, this, [this] (bool on) { setArpHold (on); });
    connect (arpOnButton, &QPushButton::clicked, this, [this] (bool on) { setSoundArp (currentSoundIndex(), on); });
    connect (arpRate, &QComboBox::currentIndexChanged, this, [editArp] (int r) { editArp ([r] (session::SoundArp& a) { a.rate = r; }); });
    connect (rptDir, &QComboBox::currentIndexChanged, this, [editArp] (int d) { editArp ([d] (session::SoundArp& a) { a.dir = d; }); });
    connect (rptOct, &QSpinBox::valueChanged, this, [editArp] (int o) { editArp ([o] (session::SoundArp& a) { a.octaves = o; }); });
    connect (arpCount, &QSpinBox::valueChanged, this, [editArp] (int v) { editArp ([v] (session::SoundArp& a) { a.pattern.count = v; }); });
    connect (arpSwing, &QSpinBox::valueChanged, this, [editArp] (int v) { editArp ([v] (session::SoundArp& a) { a.pattern.swing = v; }); });
    connect (reset, &QPushButton::clicked, this, [this]
    {
        const int si = currentSoundIndex();
        arpUndoSound = -1;                           // un pas d'annulation a lui
        rememberArp (si);
        state.soundArp[(size_t) si].pattern = {};
        arpChanged (si);
    });
    for (auto* sb : { arpCount, arpSwing, rptOct })
        connect (sb, &QSpinBox::editingFinished, sb, [sb] { sb->clearFocus(); });
    connect (arpView, &ArpView::aboutToEdit, this, [this] (int si) { rememberArp (si); });
    connect (arpView, &ArpView::edited, this, [this] (int si) { arpChanged (si); });
    // Maschine, page STEPS : le pas en cours allume son pad
    auto* lightTimer = new QTimer (panel);
    lightTimer->setInterval (40);
    connect (lightTimer, &QTimer::timeout, this, [this]
    {
        static int last = -2;
        if (! maschine || ! noteRepeat->menu || nrPage != 2)
            return;
        const int now = noteRepeat->shownStep (currentSoundIndex());
        if (now != last)
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
        last = now;
    });
    lightTimer->start();
    return panel;
}

void MainWindow::syncArp()
{
    for (int i = 0; i < session::kGroups * 16; ++i)
        noteRepeat->setArp (i, state.soundArp[(size_t) i]);
}

// Un pas d'annulation par geste : les reglages qui suivent de pres (glisser, molette, encodeur)
// sur le meme son restent dans le meme pas
void MainWindow::rememberArp (int si)
{
    if (si == arpUndoSound && arpUndoClock.isValid() && arpUndoClock.elapsed() < 700)
    {
        arpUndoClock.restart();
        return;
    }
    rememberSounds ({ { si / 16, si % 16 + 1 } }, {}, tr ("Edit arp"));
    arpUndoSound = si;
    arpUndoClock.restart();
}

void MainWindow::setSoundArp (int si, bool on)
{
    if (si < 0 || si >= session::kGroups * 16 || state.soundArp[(size_t) si].on == on)
        return;
    arpUndoSound = -1;
    rememberSounds ({ { si / 16, si % 16 + 1 } }, {}, on ? tr ("Arp on") : tr ("Arp off"));
    arpUndoSound = -1;
    state.soundArp[(size_t) si].on = on;
    arpChanged (si);
    refreshPadArps();                                // V6s3 : seulement le repere (pas les 256 Mute au moteur)
    toast (QString ("ARP %1 %2 %3").arg (groupName (si / 16)).arg (si % 16 + 1, 2, 10, QChar ('0')).arg (on ? "ON" : "OFF"));
}

void MainWindow::arpChanged (int si)
{
    if (si < 0 || si >= session::kGroups * 16)
        return;
    noteRepeat->setArp (si, state.soundArp[(size_t) si]);
    projectModified = true;
    updateTitle();
    refreshArpPanel();
    if (maschine)
    {
        maschine->updateLights();
        maschine->updateScreens();
    }
}

void MainWindow::refreshArpPanel()
{
    if (! arpView || ! arpTitle)
        return;
    const int g = std::clamp (state.group.load(), 0, session::kGroups - 1);
    const int si = currentSoundIndex();
    const session::SoundArp& a = state.soundArp[(size_t) si];
    {
        const QString t = tr ("ARP — SND %1 %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (g, state.sound));
        arpSoundTitle->setText (arpSoundTitle->fontMetrics().elidedText (t, Qt::ElideRight, 316));   // nom long : « … »
        arpSoundTitle->setToolTip (t);
    }
    arpSoundTitle->setStyleSheet (QString ("color: %1;").arg (groupColor (g).name()));
    {
        const QSignalBlocker b1 (arpCount), b2 (arpSwing), b3 (arpHoldButton), b4 (rptRate), b5 (rptDir), b6 (rptOct),
                             b7 (rptLock), b8 (arpOnButton), b9 (arpRate);
        arpCount->setValue (a.pattern.count);
        arpSwing->setValue (a.pattern.swing);
        arpHoldButton->setChecked (noteRepeat->hold);
        rptRate->setCurrentIndex (noteRepeat->rate);
        arpRate->setCurrentIndex (a.rate);
        rptDir->setCurrentIndex (a.dir);
        rptOct->setValue (a.octaves);
        rptLock->setChecked (noteRepeat->lock);
        arpOnButton->setChecked (a.on);
    }
    // Arp eteint : ses reglages et la grille sont grises (on voit le motif)
    for (auto* w : arpRow->findChildren<QWidget*> (Qt::FindDirectChildrenOnly))
    {
        w->setEnabled (a.on);
        auto* fx = qobject_cast<QGraphicsOpacityEffect*> (w->graphicsEffect());
        if (! fx)
        {
            fx = new QGraphicsOpacityEffect (w);
            w->setGraphicsEffect (fx);
        }
        fx->setOpacity (a.on ? 1.0 : 0.35);
    }
    arpView->setEnabled (a.on);
    arpStateLabel->setText (noteRepeat->on ? QString ("REPEAT %1 on").arg (NoteRepeat::rateName (noteRepeat->rate)) : tr ("Repeat off"));
    arpView->update();
}

void MainWindow::setArpHold (bool on)
{
    noteRepeat->setHold (on);
    QSettings().setValue ("noteRepeat/hold", on);
    toast (on ? "ARP HOLD ON" : "ARP HOLD OFF");
    refreshArpPanel();
    if (maschine)
        maschine->updateScreens();
}

// Boutons au-dessus de l'ecran gauche, dans le menu NOTE REPEAT :
//   REPEAT : 3 HOLD, 4 ARP >  ;  ARP : 1 ARP ON / OFF, 2 < REPEAT, 3 HOLD, 4 STEPS >  ;  STEPS : 2 < ARP, 3 HOLD, 4 RANDOM
bool MainWindow::nrScreenButton (const QString& name)
{
    const int b = name.mid (7).toInt();
    auto show = [this]
    {
        if (maschine)
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
    };
    if (b == 3)
    {
        setArpHold (! noteRepeat->hold);
        return true;
    }
    if (b == 4 && nrPage == 2)                       // V6s2 : page STEPS : RANDOM (reglages de l'onglet)
    {
        randomizeArp (currentSoundIndex());
        show();
        return true;
    }
    if (b == 4 && nrPage < 2)
    {
        ++nrPage;
        nrStepHeld = -1;
        toast (nrPage == 1 ? QString ("ARP SND %1").arg (state.sound.load(), 2, 10, QChar ('0')) : QString ("ARP STEPS"));
        show();
        return true;
    }
    if (b == 2 && nrPage > 0)
    {
        --nrPage;
        nrStepHeld = -1;
        show();
        return true;
    }
    if (b == 1 && nrPage == 1)
    {
        setSoundArp (currentSoundIndex(), ! state.soundArp[(size_t) currentSoundIndex()].on);
        show();
        return true;
    }
    return false;
}

void MainWindow::nrStepPad (int pad, bool down)
{
    const int si = currentSoundIndex();
    if (down)
    {
        nrStep = pad - 1;                            // le pas choisi (les encodeurs le reglent)
        nrStepHeld = pad;
        nrStepTurned = false;
        if (maschine)
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
        return;
    }
    if (nrStepHeld == pad)
    {
        if (! nrStepTurned)                          // appui court : pas allume / eteint
        {
            arpUndoSound = -1;
            rememberArp (si);
            session::ArpStep& s = state.soundArp[(size_t) si].pattern.steps[(size_t) (pad - 1)];
            s.on = ! s.on;
            arpChanged (si);
        }
        nrStepHeld = -1;
    }
}

// Encodeurs : page ARP : 1 vitesse, 2 sens, 3 octaves, 7 pas, 8 swing ;
// page STEPS : 1 force, 2 duree, 3 transpo, 4 ratchet, 5 chance (du pas choisi), 7 pas, 8 swing
void MainWindow::nrStepsKnob (int index, int delta)
{
    int& acc = nrStepAcc[(size_t) index];
    acc += delta;
    const int n = acc / 8;
    acc %= 8;
    if (! n)
        return;
    const int si = currentSoundIndex();
    session::SoundArp& a = state.soundArp[(size_t) si];
    session::ArpPattern& p = a.pattern;
    session::ArpStep& s = p.steps[(size_t) std::clamp (nrStep, 0, 15)];
    const session::SoundArp before = a;
    if (nrPage == 1)
        switch (index)
        {
            case 0: a.rate = std::clamp (a.rate + n, 0, NoteRepeat::kRates - 1); break;
            case 1: a.dir = std::clamp (a.dir + n, 0, NoteRepeat::kDirs - 1); break;
            case 2: a.octaves = std::clamp (a.octaves + n, -3, 3); break;
            case 6: p.count = std::clamp (p.count + n, 1, 16); break;
            case 7: p.swing = std::clamp (p.swing + 5 * n, 0, 100); break;
            default: return;
        }
    else
        switch (index)
        {
            case 0: ArpView::setValue (s, ArpView::Velocity, s.velocity + 5 * n); break;
            case 1: ArpView::setValue (s, ArpView::Length, s.length + n); break;
            case 2: ArpView::setValue (s, ArpView::Transpose, s.transpose + n); break;
            case 3: ArpView::setValue (s, ArpView::Ratchet, s.ratchet + n); break;
            case 4: ArpView::setValue (s, ArpView::Chance, s.chance + 5 * n); break;
            case 6: p.count = std::clamp (p.count + n, 1, 16); break;
            case 7: p.swing = std::clamp (p.swing + 5 * n, 0, 100); break;
            default: return;
        }
    if (a == before)
        return;
    const session::SoundArp after = a;               // l'annulation garde l'etat d'avant ce geste
    a = before;
    rememberArp (si);
    a = after;
    if (nrPage == 2 && nrStepHeld >= 0 && index <= 4)
        nrStepTurned = true;                         // pad tenu + encodeur : on regle, on n'inverse pas
    arpChanged (si);
}

// Ecran gauche, page ARP : l'Arp du son choisi
void MainWindow::paintArpPage (fc::Canvas& left) const
{
    const int g = state.group, si = currentSoundIndex();
    const session::SoundArp& a = state.soundArp[(size_t) si];
    menuButtons (left, groupColor (g), { { { a.on ? "ARP ON" : "ARP OFF", a.on }, { "< REPEAT", false },
                                           { "HOLD", (bool) noteRepeat->hold }, { "STEPS >", false } } },
                 QString ("ARP  SND %1 %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (g, state.sound).toUpper()).toStdString(),
                 noteRepeat->lock);
    const std::string vals[5] = { NoteRepeat::rateName (a.rate), NoteRepeat::dirName (a.dir),
                                  a.octaves ? QString::asprintf ("%+d", a.octaves).toStdString() : std::string ("0"),
                                  std::to_string (a.pattern.count), std::to_string (a.pattern.swing) + "%" };
    const char* names[5] = { "1 Rate", "2 Direction", "3 Octaves", "7 Steps", "8 Swing" };
    for (int k = 0; k < 5; ++k)
    {
        const int x = 8 + (k % 3) * 158, y = k < 3 ? 64 : 140;
        left.text (x, y, names[k], fc::Rgb { 150, 150, 160 });
        left.text (x, y + 20, vals[k], a.on ? fc::kWhite : fc::Rgb { 110, 110, 120 }, 2);
    }
    left.text (8, 230, a.on ? "Play this sound: its notes are arpeggiated" : "Button 1 = Arp on for this sound",
               fc::Rgb { 150, 150, 160 });
    left.text (8, 248, "Pattern notes are never arpeggiated", fc::Rgb { 120, 120, 130 });
}

// Ecran gauche, page STEPS : une colonne par pas (barre = force), le pas choisi en detail
void MainWindow::paintArpSteps (fc::Canvas& left) const
{
    const int g = state.group, si = currentSoundIndex();
    const QColor acc = groupColor (g);
    const session::SoundArp& a = state.soundArp[(size_t) si];
    const session::ArpPattern& p = a.pattern;
    menuButtons (left, acc, { { { "", false }, { "< ARP", false }, { "HOLD", (bool) noteRepeat->hold }, { "RANDOM", false } } },
                 QString ("STEPS  SND %1 %2%3").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (g, state.sound).toUpper())
                     .arg (a.on ? "" : "  (ARP OFF)").toStdString(),
                 noteRepeat->lock);
    const int playing = noteRepeat->shownStep (si);
    const fc::Rgb on = rgb (acc), off { 70, 70, 80 }, out { 35, 35, 40 };
    for (int k = 0; k < 16; ++k)
    {
        const session::ArpStep& s = p.steps[(size_t) k];
        const int x = k * 30 + 2, top = 62, h = 78;
        const bool inside = k < p.count;
        left.fillRect (x, top, 26, h, fc::Rgb { 22, 22, 26 });
        const int bh = std::max (3, h * s.velocity / 200);
        left.fillRect (x + 3, top + h - bh, 20, bh, ! inside ? out : s.on ? on : off);
        if (s.ratchet > 1)                            // ratchet : petits traits
            for (int r = 1; r < s.ratchet; ++r)
                left.fillRect (x + 3, top + h - bh + r * 5, 20, 1, fc::kBlack);
        if (k == nrStep)                              // pas choisi : cadre blanc
        {
            left.fillRect (x, top - 3, 26, 2, fc::kWhite);
            left.fillRect (x, top + h + 1, 26, 2, fc::kWhite);
        }
        if (k == playing)
            left.fillRect (x, top + h + 6, 26, 4, fc::kWhite);
        const std::string num = std::to_string (k + 1);
        left.text (x + 13 - fc::Canvas::textWidth (num) / 2, top + h + 12, num, inside ? fc::Rgb { 170, 170, 180 } : out);
    }
    const session::ArpStep& s = p.steps[(size_t) std::clamp (nrStep, 0, 15)];
    const std::string head = QString ("STEP %1  %2").arg (nrStep + 1).arg (s.on ? "ON" : "OFF  (tap the pad: on)").toStdString();
    left.text (8, 172, head, fc::kWhite);
    const char* names[5] { "Veloc", "Length", "Transp", "Ratch", "Chance" };
    for (int k = 0; k < 5; ++k)
    {
        const int lane = k == 0 ? ArpView::Velocity : k == 1 ? ArpView::Length : k == 2 ? ArpView::Transpose
                       : k == 3 ? ArpView::Ratchet : ArpView::Chance;
        const int x = 8 + k * 94;
        left.text (x, 194, names[k], fc::Rgb { 150, 150, 160 });
        left.text (x, 210, ArpView::valueText (s, lane).toStdString(), fc::kWhite);
    }
    left.text (8, 236, QString ("Knob 7 Steps %1   Knob 8 Swing %2%").arg (p.count).arg (p.swing).toStdString(), fc::Rgb { 150, 150, 160 });
    left.text (8, 254, "pad = step on/off   hold pad + knobs 1-5 = set it", fc::Rgb { 120, 120, 130 });
}

// V6s2 : Randomize de l'Arp d'un son (un pas d'annulation par appui) ----------------------------
std::vector<int> MainWindow::arpScaleTransposes() const
{
    std::vector<int> t;                              // dans la gamme du Keyboard (Root / Scale)
    for (int d = -12; d <= 12; ++d)
        if (d != 0 && music::inScale (keySettings.root + d, keySettings))
            t.push_back (d);
    return t;
}

void MainWindow::randomizeArp (int si)
{
    if (si < 0 || si >= session::kGroups * 16)
        return;
    QSettings s;
    int lanes = 0, params = 0;
    for (int k = 0; k < 6; ++k)
        if (s.value (QString ("arpRandom/lane%1").arg (k), true).toBool())
            lanes |= 1 << k;
    for (int k = 0; k < 4; ++k)
        if (s.value (QString ("arpRandom/param%1").arg (k), false).toBool())
            params |= 1 << k;
    arpUndoSound = -1;                               // chaque appui : son pas d'annulation
    rememberArp (si);
    arpUndoSound = -1;
    ArpView::randomize (state.soundArp[(size_t) si], lanes, params, s.value ("arpRandom/amount", 100).toInt(),
                        arpScaleTransposes(), arpRng);
    arpChanged (si);
    toast (QString ("ARP RANDOM %1%").arg (s.value ("arpRandom/amount", 100).toInt()));
}

// V6s3 : repere « ARP » sur les pads du groupe choisi (sans rien envoyer au moteur)
void MainWindow::refreshPadArps()
{
    std::array<bool, 16> arps {};
    for (int p = 1; p <= 16; ++p)
        arps[(size_t) p - 1] = state.soundArp[(size_t) state.index (state.group, p)].on;
    if (pads)                                        // (syncSamples peut venir avant les pads)
        pads->setArps (arps);
    if (maschine)
        maschine->updateScreens();
}
