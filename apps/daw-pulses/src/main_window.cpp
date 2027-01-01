// Fuzzy John DAW Pulses — fenetre principale (squelette Qt). Licence : GPLv3.
#include "app_link.h"
#include "plugin_tester.h"
#include "version.h"
#include "main_window_local.h"
#include "dock_title_bar.h"
#include "live_notes.h"

#include <QScreen>

#ifndef _WIN32
#include <sys/resource.h>
#endif
#include <cstdio>

#include <QPlainTextEdit>
#include <QTextEdit>
#include "wheel_steps.h"
#include <QStyleOptionSpinBox>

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
        if (s.group == state.group && s.sound == state.sound && s.note >= 0 && s.note < 128)   // C1 : clavier de l'ecran droit
        {
            arpForce[(size_t) s.note] = s.velocity;
            arpUntil[(size_t) s.note] = QDateTime::currentMSecsSinceEpoch()
                                        + std::max (60, (int) (gateRows * transport->rowSeconds() * 1000.0));
        }
        if (! recArmed || ! transport->playing() || s.group != state.group)
            return;
        std::lock_guard<std::mutex> lk (recLock);
        if (! takeSaved[(size_t) s.group].exchange (true))
            remember (s.group);
        // C2 : les notes s'ajoutent, sauf celles d'un arpege : a chaque tour il tombe autrement, il finirait en accords
        const bool add = ! recReplace && ! s.arp && state.poly (s.group, s.sound) > 1;
        const auto w = sequencer.record (s.group, s.sound - 1, s.note, s.velocity, transport->position(), merge, {},
                                         merge ? &repeatWrote : nullptr, add);
        if (w.full)
            chordFull();
        if (! merge)
            repeatWrote = w;
        sequencer.setLength (w, gateRows);
        QMetaObject::invokeMethod (this, [this] { patternView->update(); }, Qt::QueuedConnection);
    };
    transport->setBpm (settings.value ("bpm", 120).toDouble());
    state.multiBpm = transport->bpm();               // T2
    transport->setMetronome (settings.value ("metronome", true).toBool());
    transport->setMetronomeVolume (settings.value ("metronomeVolume", 90).toInt());
    state.octave = settings.value ("octave", 3).toInt();
    pcOctaveSeparate = settings.value ("keyboard/pcOctaveSeparate", false).toBool();   // A2b
    state.pcOctave = settings.value ("pcOctave", state.octave.load()).toInt();
    for (int g = 0; g < kGroups; ++g)
        state.groupVolume[(size_t) g] = settings.value (QString ("volume/%1").arg (groupName (g)), 100).toInt();
    state.masterVolume = settings.value ("volume/master", 100).toInt();

    // R1 (12/12) : le constructeur faisait 1 355 lignes ; chaque partie est dans sa fonction,
    // dans le fichier de son theme, appelees dans le meme ordre qu'avant.
    buildLayout();
    buildMenus();
    openStartProject();

    // --- traits parasites (macOS) : nettoyage au demarrage, F12 = diagnostic
    QTimer::singleShot (300, this, [this] { fixSeparators(); update(); });
    QTimer::singleShot (1500, this, [this] { fixSeparators(); update(); });
    // 31/12 : trait noir et bout de cadre dans la colonne Groups, au demarrage, partis apres ~5 s : une ancienne image que
    // macOS garde pendant que les panneaux prennent leur place. Les deux lignes au-dessus ne redessinent que la fenetre :
    // ici, l'interieur des panneaux aussi, plusieurs fois (un gros projet s'ouvre plus lentement)
    for (const int ms : { 200, 500, 900, 1500, 2200, 3000, 4000, 5500, 7500 })
        QTimer::singleShot (ms, this, [this] { repaintDockSoon(); });
    // 08/12 : un panneau ancre qui change de taille (nom de groupe long, bord glisse...) : macOS
    // laisse parfois l'ancien trait du separateur a l'ecran ; on redessine tout le panneau
    // (les changements de taille arrivent deja par le filtre de l'application : voir eventFilter)
    auto* diag = new QShortcut (QKeySequence (Qt::Key_F12), this);
    connect (diag, &QShortcut::activated, this, &MainWindow::showDisplayDiagnostics);

    // --- charge de l'ordinateur (barre du haut), une fois par seconde
    playFrame.setInterval (1000 / playheadFps());    // A2 : Settings > Layout (60 / 30 / 15 images/s), seulement en lecture
    connect (&playFrame, &QTimer::timeout, this, &MainWindow::playFrameTick);
    cpuLogOn = qEnvironmentVariableIntValue ("FUZZY_CPU_LOG") == 1;
    statsTimer.setInterval (1000);
    connect (&statsTimer, &QTimer::timeout, this, &MainWindow::refreshStats);
    statsTimer.start();
    refreshStats();

    connectPadsAndKeys();
    connectTransport();
    connectEngine();
    setupMaschine();

    // lot 5 (09/12) : la barre d'etat existe des le depart ; avant, elle naissait au 1er message
    // (chargement d'un titre, un toast...) et toute la fenetre se tassait d'environ 22 px
    statusBar()->setSizeGripEnabled (false);
    appLink = new AppLink (this);                    // HUB2 : les demandes du Hub
    appLink->open = [this] (const QString& file) { return askedToOpen (file); };
    appLink->focus = [this] { comeToFront(); };
    qApp->installEventFilter (this);                 // clavier de l'ordinateur, ou que soit le focus
    pads->setFocusPolicy (Qt::StrongFocus);
    pads->setFocus();
    selectGroup (settings.value ("group", 0).toInt());
    selectSound (state.sound);
    updateKeyLabels();
    refreshEngine();
}

// R1 : mise en page (panneaux, barres, docks, taille de depart)
void MainWindow::buildLayout()
{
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
    PatternBar::namesOnly = QSettings().value ("names/only", false).toBool();   // RC4b2c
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
    connect (patternBar, &PatternBar::editSceneFx, this, &MainWindow::editSceneFx);   // V6t1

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
    // TP1 (27/12, choix 3a) : une seule vue : l'onglet Tracker, avec un bouton Tracker | Pattern (avant : deux onglets)
    trackerPages = new QStackedWidget;
    QWidget* patternPage = buildLeftPanel();         // d'abord : le Tracker utilise son curseur
    trackerPages->addWidget (buildTracker());
    trackerPages->addWidget (patternPage);
    mixerDock = makeDock (tr ("Mixer"), "mixerDock", buildMixer());
    trackerDock = makeDock (tr ("Tracker"), "trackerDock", trackerPages);   // avant le Piano Roll (Edit / Step partages)
    rollDock = makeDock (tr ("Piano Roll"), "pianoRollDock", buildPianoRoll());
    addDockWidget (Qt::TopDockWidgetArea, rollDock);
    drumsDock = makeDock (tr ("Drums"), "drumsDock", buildDrums());   // Drums 1 : la boite a rythmes, apres le Piano Roll
    tabifyDockWidget (rollDock, drumsDock);
    tabifyDockWidget (drumsDock, trackerDock);      // V6s2 : onglets : Piano Roll, (Drums), Tracker, Mixer
    setTrackerPage (QSettings().value ("tracker/page", "tracker").toString() == "pattern" ? 1 : 0);
    tabifyDockWidget (trackerDock, mixerDock);
    soundMixDock = makeDock (tr ("Mix Sounds"), "soundMixerDock", buildSoundMixer());
    tabifyDockWidget (mixerDock, soundMixDock);     // onglet Sounds (mixeur des sons), apres le Mixer
    sceneDock = makeDock (tr ("Scenes"), "scenesDock", buildScenes());
    tabifyDockWidget (soundMixDock, sceneDock);     // onglet Scenes, apres Sounds
    songDock = makeDock (tr ("Songs"), "songDock", buildSong());
    tabifyDockWidget (sceneDock, songDock);         // onglet Song, apres Scenes
    multiDock = makeDock (tr ("Multi Audio"), "multiDock", buildMulti());   // V6a : pistes audio
    connectSongAudio();                              // S2a
    tabifyDockWidget (songDock, multiDock);         // onglet Multi, apres Songs
    // Les grandes vues dans une zone qui defile si le panneau est trop petit : n'importe quel onglet
    // peut aller dans la barre du bas (ou du haut) sans que Qt le refuse pour sa taille minimale
    for (auto* d : { rollDock, drumsDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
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
    notesDock = makeDock (tr ("Notes"), "notesDock", buildNotesTab());   // RC4b4 : fiche du projet, memo de jeu
    for (auto* d : { keysTabDock, soundDock, arpDock, notesDock })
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
        padsOnlyButton = new QPushButton (tr ("Pad\nmode"));
        padModeButton = new QPushButton (tr ("Keyboard\nmode"));
        chordsModeButton = new QPushButton (tr ("Chords\nmode"));
        padsOnlyButton->setToolTip (tr ("Pads play their 16 sounds (Maschine: PAD MODE)"));
        padModeButton->setToolTip (tr ("Pads play the chosen sound on 16 notes of the scale (Maschine: KEYBOARD)"));
        chordsModeButton->setToolTip (tr ("Each pad plays a chord of the Chords menu (Maschine: CHORDS)"));
        connect (padsOnlyButton, &QPushButton::clicked, this, [this] { setPadKeyboard (false); });
        connect (padModeButton, &QPushButton::clicked, this, [this] { setPadKeyboard (true); });
        connect (chordsModeButton, &QPushButton::clicked, this, [this] { setPadChords (true); });
        // RC4a2 : texte sur 2 lignes : le panneau Pads peut etre bien plus etroit (ecran de portable),
        // la place va a l'onglet Keyboard
        for (auto* b : { padsOnlyButton, padModeButton, chordsModeButton })
        {
            b->setFocusPolicy (Qt::NoFocus);
            b->setObjectName ("keys");
            b->setCheckable (true);
            b->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
            b->setStyleSheet ("padding: 3px 6px;");
            row->addWidget (b);
        }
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
    buildLiveFx();                                   // PF1
    buildLiveNotes();                                // N1 : apres Songs (bandeau) et le bouton Play
    buildSetlist();                                  // SL1
    connect (qApp, &QGuiApplication::applicationStateChanged, this, [this] (Qt::ApplicationState s) { if (s == Qt::ApplicationActive) followFolderSoon(); });   // NOM1a
    connect (transport, &Transport::playingChanged, this, [this] (bool on) { if (! on) followFolderSoon(); });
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
    buildListToggles();                              // L1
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
    for (auto* d : { rollDock, drumsDock, trackerDock, mixerDock, sceneDock, songDock, multiDock })
        connect (d, &QDockWidget::visibilityChanged, this, [this, d] (bool shown)
        {
            d->setProperty ("front", shown);
            QTimer::singleShot (0, this, [this] { updateColumnFor(); });
        });
    addDockWidget (Qt::BottomDockWidgetArea, padsDock);
    splitDockWidget (keysTabDock, padsDock, Qt::Horizontal);
    tabifyDockWidget (keysTabDock, soundDock);       // Keyboard et Sound en onglets (apres les pads)
    tabifyDockWidget (soundDock, arpDock);           // V6p : puis Repeat
    tabifyDockWidget (arpDock, notesDock);           // RC4b4 : puis Notes
    tabifyDockWidget (notesDock, liveNotesDock);     // N1 : sa place, mais ferme : menu View > Live Notes
    liveNotesDock->hide();
    tabifyDockWidget (liveNotesDock, liveFxDock);    // PF1 : pareil : menu View > Live FX
    liveFxDock->hide();
    tabifyDockWidget (liveFxDock, setlistDock);      // SL1 : pareil : menu View > Setlist
    setlistDock->hide();
    keysTabDock->raise();


    // Transport : sous les groupes (panneau Groups), plus de barre en bas de la fenetre
    applyTheme();
    if (auto* screen = QGuiApplication::primaryScreen())   // grande fenetre au premier lancement
        resize (screen->availableGeometry().size() * 0.92);
    else
        resize (1280, 900);
    rollDock->raise();                               // V6s2 : le Piano Roll devant au depart
}

// R1 : menus (File, Edit, View, Settings, Help) et disposition de la derniere fois
void MainWindow::buildMenus()
{
    QSettings settings;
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
    fileMenu->addAction (tr ("Rename Project..."), this, [this]   // NOM1
    {
        project.file.isEmpty() ? void (saveProjectAs()) : renameTitleDialog (QFileInfo (project.file).absolutePath());
    });
    fileMenu->addAction (tr ("Find Missing Files..."), this, [this] { offerMissingFiles (true); });   // RC4b
    fileMenu->addSeparator();
    fileMenu->addAction (tr ("Export Group..."), this, [this] { exportGroup(); });   // un groupe entier dans un fichier
    fileMenu->addAction (tr ("Export Drum Kit..."), this, [this] { exportKit(); });   // Drums 2c2 : le groupe en kit
    fileMenu->addAction (tr ("Delete Drum Kit..."), this, [this] { deleteKit(); });
    fileMenu->addAction (tr ("Export Drum Pattern..."), this, [this] { exportDrumPattern(); });   // Drums 3 : .fzdrum
    fileMenu->addAction (tr ("Import Drum Pattern..."), this, [this] { importDrumPattern(); });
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
    fileMenu->addAction (tr ("Export Drums as MIDI..."), this, [this] { exportDrumMidi(); });   // Drums 3
    fileMenu->addAction (settingsAction);            // Mac : range dans le menu de l'app (Cmd + ,)

    // Menu Help : a propos (lien GitHub), raccourcis
    auto* aboutMenu = menuBar()->addMenu (tr ("&Help"));
    auto* aboutAction = aboutMenu->addAction (tr ("About Fuzzy John DAW Pulses..."), this, [this] { showAbout(); });
    aboutMenu->addAction (tr ("Keyboard shortcuts..."), this, [this] { showShortcuts(); });
    aboutMenu->addAction (tr ("How To..."), this, [this] { showHowTo(); });   // RC4b2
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
        return a;
    };
    undoAction = addEdit (tr ("Undo"), QKeySequence::Undo, "Meta+Z", [this] { undo (false); });
    redoAction = addEdit (tr ("Redo"), QKeySequence::Redo, "Meta+Shift+Z", [this] { undo (true); });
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
    editMenu->addAction (tr ("Transpose Notes..."), this, [this] { openTranspose ({ state.group.load() }); });   // T1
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
    // puis la disposition de la derniere fois si elle existe (A1b : runInitialLayout attend la fenetre affichee)
    initialLayout = [this]
    {
        resizeDocks ({ groupsDock, keysTabDock, padsDock }, { width() * 25 / 100, width() * 50 / 100, width() * 25 / 100 }, Qt::Horizontal);
        resizeDocks ({ trackerDock, padsDock }, { height() * 57 / 100, height() * 43 / 100 }, Qt::Vertical);   // vue d'usine (mesuree sur la capture de reference)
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
        const auto fitPads = [this]
        {
            const int both = keysTabDock->width() + padsDock->width();
            // carres (hauteur = largeur) ; au moins la largeur des 3 boutons de mode + A/M A/S dessous
            const int padsW = std::max (pads->height() * 135 / 100, padsOnlyButton->width() * 3 + 90) + 16;
            if (both - padsW > 400)
                resizeDocks ({ keysTabDock, padsDock }, { both - padsW, padsW }, Qt::Horizontal);
        };
        fitPads();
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
        // RC4a2 : une disposition enregistree avant garde les Pads larges : resserres une fois, si l'onglet
        // Keyboard n'a pas la place de tout montrer (ensuite, la largeur choisie est respectee)
        if (! s.value ("layout/narrowPads", false).toBool())
            QTimer::singleShot (300, this, [this, fitPads]
            {
                auto* area = qobject_cast<QScrollArea*> (keysTabDock->widget());
                if (area && area->widget() && ! keysTabDock->isFloating() && ! padsDock->isFloating()
                    && area->widget()->minimumSizeHint().width() > area->width())
                    fitPads();
                QSettings().setValue ("layout/narrowPads", true);
            });
        // et une 2e fois quand les onglets sont dessines (sur Mac, ils arrivent un peu apres)
        QTimer::singleShot (250, this, [this]
        {
            placeTracker();
            hookTabBars();                           // onglets : glisser vers l'autre barre
            // Bloc Groups (Maschine layout) : ferme au demarrage, sauf s'il etait ouvert en quittant
            if (! QSettings().value ("layout/groupsBlockOpen", false).toBool())
                groupsDock->hide();
        });
    };
    QTimer::singleShot (0, this, [this] { runInitialLayout(); });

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
}

// R1 : transport (temps, mesures, lecture)
void MainWindow::connectTransport()
{
    // --- transport
    connect (transport, &Transport::beat, this, [this] (int b)
    {
        beatShown = b;
        QString dots;
        for (int i = 0; i < seq::beatCount (sequencer.meterNow (state.group)); ++i)   // Drums 2d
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
        if (g == state.group && ! padKeyboard && transport->playing() && ! pads->visibleRegion().isEmpty())
            pads->light (snd, gateMs);               // S1 : Pad mode : un pad = un son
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
        drumsView->setPlayRow (local);
        if (viewFollow && local >= 0)                // Drums 1 (4a) : FOLLOW : la mesure qui joue
            drumsFollow (local);
        stepPlayRow = local;                         // lot 4 : mode STEP de la Maschine
        rowLocal = local;                            // A2 : depart de la position continue
        rowClock.restart();
        modeBlink = r % 8 < 4;                       // RC4a3 : blanc un temps, sa couleur le temps suivant
        if ((stepMode || maschineMode != ModeNone) && maschine)   // RC4a : modes PATTERN / SCENE aussi
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
        followPages();                               // C3 : la page de ce qui joue
        if (patternBar)
            patternBar->refresh();                   // pattern en attente : il vient de commencer ?
        // L1 : Pattern select aussi (avant : la case allumee ne changeait qu'avec la page)
        if (const std::array<int, 4> now { state.group, sequencer.currentPattern (state.group), sequencer.queuedPattern (state.group), sequencer.groupOff (state.group) ? 1 : 0 };
            now != patternSelShown && groupColRefresh)
            groupColRefresh();
        drumsStylesTick();                           // Drums 2a : pareil pour l'onglet Drums
    });
    connect (transport, &Transport::playingChanged, this, [this] (bool on)
    {
        if (! on)
            pads->lightsOff();                       // S1
        if (on)
        {
            pageSeen = { -1, -1 };                   // C3 : Play : la page de ce qui joue
            pageSceneSeen = -1;
        }
        if (on && pluginTester)                      // P1a : l'essai d'un plugin prend du calcul : la lecture passe avant
            pluginTester->stop();
        if (on)
            stopProcessTest (tr ("Test stopped: the playback started."));   // P3a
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
        rowLocal = -1;                               // A2 : la tete continue attend la 1re ligne
        if (on)
            playFrame.start();
        else
            playFrame.stop();
        tracker->setPlaying (on);
        rollTracker->setPlaying (on);
        stepView->setPlaying (on);
        drumsView->setPlaying (on);
        QTimer::singleShot (0, this, [this] { drumsStylesTick(); });   // Drums 2b : STOP pendant un FILL
        for (auto& t : takeSaved)                     // nouvelle prise a chaque lecture
            t = false;
        playButton->setChecked (on);
        playButton->setText (on ? QStringLiteral ("\u275A\u275A") : QStringLiteral ("\u25B6"));   // pause / lecture
        if (! on)
            beatLabel->setText (QStringLiteral ("○ ○ ○ ○"));
        refreshMaschine();
    });
}

// R1 : moteur audio, MIDI, volumes des sons, horloge de 20 ms
void MainWindow::connectEngine()
{
    QSettings settings;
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
        for (int slot : std::as_const (crashedPlugins))   // P3b : tous les plugins repartent
            pluginErrors.remove (slot);
        crashedPlugins.clear();
        revivals.clear();                              // P3d : et le compte repart
        crashTests.clear();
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
    connect (engine, &EngineLink::keyRelayed, this, &MainWindow::relayedKey);   // FX1a
    connect (engine, &EngineLink::stopped, this, [this]        // il ne dira plus qu'une touche est relachee
    {
        if (! keyNotes.isEmpty() || std::any_of (pcPadDown.begin(), pcPadDown.end(), [] (bool d) { return d; }))
            releaseAllKeys();
    });
    connectFx();                                     // effets en insert dans le Mixer (V5b)
    connectCopies();                                 // P3e : copies automatiques des reglages
    if (opts.engine && ! engine->start (settings.value ("output").toString()))
        setEngineText (engine->error());

    // --- MIDI : ports et horloge envoyes au moteur des qu'il repond ; notes et controles recus
    loadMidi();
    connect (engine, &EngineLink::stateChanged, this, [this] { if (! midiSetupSent) sendMidiSetup(); });
    connect (engine, &EngineLink::stopped, this, [this] { midiSetupSent = false; });
    connect (engine, &EngineLink::midiNote, this, &MainWindow::onMidiNote);
    connect (engine, &EngineLink::midiStateChanged, this, &MainWindow::reopenMidi);
    connect (engine, &EngineLink::pluginCrashed, this, &MainWindow::onPluginCrashed);   // P3b
    connect (engine, &EngineLink::pluginLoaded, this, [this] (int g, int snd, const QString& name, const QString& error)
    {
        const int slot = g * 16 + snd - 1;
        crashedPlugins.remove (slot);
        pluginErrors.remove (slot);                  // RC4b2 : la raison, pour la liste a l'enregistrement
        const QString path = state.samples[(size_t) slot];
        if (! error.isEmpty())
        {
            if (! plugins::isPluginSound (path))
                return;                              // remplace entre-temps
            pluginErrors.insert (slot, error);
            if (error == "crashed while opening")    // P3b : dans son processus : le moteur ne l'a pas senti
                plugins::markLoadCrash (name);
            if (pluginCameBack (slot, name, error))  // P3d : relance automatique ratee
            {
                refreshAll();
                return;
            }
            pendingPluginWindow = -1;
            const QString next = afterPluginError (path, error, QString ("%1 %2").arg (groupName (g)).arg (snd, 2, 10, QChar ('0')), tr ("Plugin"));
            if (next != path && state.samples[(size_t) slot] == path)   // RC4b3
            {
                state.samples[(size_t) slot] = next;
                if (triedPlugins.contains (next))
                    syncSamples();                   // a essayer
                else
                    sentSamples[(size_t) slot] = sampleKey (g, snd, next);   // retour au fichier du projet : deja essaye
                refreshAll();
            }
            return;
        }
        if (triedPlugins.remove (path))
            toast (tr ("%1: opened from another place. Save the project to keep it").arg (name));
        statusBar()->showMessage (tr ("Plugin %1 loaded on %2 %3").arg (name, groupName (g)).arg (snd, 2, 10, QChar ('0')), 3000);
        pluginCameBack (slot, name, {});             // P3d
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
        if (setlistQuiet (zones > 0 ? tr ("%1: samples missing").arg (name) : tr ("%1 could not be loaded").arg (name)))   // SL1
            return;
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
        {
            tempoFromClock = true;
            bpmBox->setValue (qRound (bpm));         // horloge recue : le tempo suit
            tempoFromClock = false;
        }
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
        // V6t : une scene vient de demarrer (lancee, ses patterns sont partis, ou entree du morceau) :
        // ses effets s'appliquent (au plus 20 ms apres)
        if (const int n = sequencer.sceneStartCount(); n != sceneFxSeen)
        {
            sceneFxSeen = n;
            applySceneFx (sequencer.currentScene());
        }
    });
    clockTimer->start (20);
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
        toast (QString ("MULTI AUDIO: no track %1").arg (t + 1));
        return;
    }
    session::MultiTrack& tr = state.multi[t];
    const int v = std::clamp (tr.volume + delta, 0, 127);
    multiKnobTrack = t;
    if (v != tr.volume)
    {
        tr.volume = v;
        syncMultiTimeline();
        multiChanged();
    }
    toast (QString ("%1 : %2").arg (tr.name, MultiView::volumeText (tr.volume)));
    statusBar()->showMessage (tr.name + " : volume " + MultiView::volumeText (tr.volume), 2000);
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::startCountIn()
{
    // V6g : decompte du metronome (1er temps accentue), puis l'enregistrement et la lecture demarrent ensemble.
    // Song 2 (25/12, choix 2a) : une mesure de la signature que suit le metronome ; deux si elle n'a que 2 temps ; 4/4 : 4 temps.
    // Pendant la lecture, REC arme directement (pas de decompte).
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
    const int meter = sequencer.meterNow (state.group), inBar = seq::beatCount (meter);   // Song 3 : en PLAY SONG, le bloc du curseur
    countInTotal = inBar <= 2 ? inBar * 2 : inBar;
    const double rowMs = 15000.0 / std::max (20.0, transport->bpm());
    auto beat = [this, meter, inBar, rowMs]
    {
        if (countInBeat >= countInTotal)
        {
            countInTimer.stop();
            countInBeat = -1;
            transport->play();                        // fin du dernier temps : REC + lecture
            refreshMaschine();
            return;
        }
        engine->click (countInBeat % inBar == 0, std::max (60, transport->metronomeVolume()));
        // 5/8, 7/8 : les temps n'ont pas tous la meme duree ; sinon la minuterie n'est pas touchee (elle garde son pas)
        const int ms = (int) std::lround (rowMs * seq::kMeters[(size_t) meter].beats[(size_t) (countInBeat % inBar)]);
        if (countInTimer.interval() != ms)
            countInTimer.setInterval (ms);
        const int shown = countInTotal - countInBeat;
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

MainWindow::~MainWindow()
{
    qApp->removeEventFilter (this);
    delete findChild<QDialog*> ("processTest");      // P3a : sa fermeture arrete l'essai (avant nos membres)
    stopProcessTest ({});
    // V6c : le moteur, le transport et la Maschine sont des enfants de la fenetre : ils sont
    // detruits APRES nos membres. Le moteur, en s'arretant, emet « stopped », et le code qui
    // ecoute ce signal touchait alors des donnees deja detruites (trouve au detecteur memoire :
    // ecriture dans une zone liberee, a chaque fermeture de l'app moteur allume). On coupe donc
    // d'abord toutes leurs liaisons vers cette fenetre.
    for (QObject* o : { (QObject*) engine, (QObject*) transport, (QObject*) maschine })
        if (o != nullptr)
            o->disconnect (this);
    for (QDockWidget* d : { liveNotesDock, setlistDock })   // SL1 : pareil, quand un panneau est detruit
        if (d != nullptr)
            d->disconnect (this);
    notesView = nullptr;                             // leur remise a jour s'arrete la
    setlistView = nullptr;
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
    statsLabel->setToolTip (tr ("Computer CPU and memory, audio engine load, memory of this app.\nDisk: long audio files read while they play (Settings > Audio); DISK LATE: too slow, DISK LOST: file not found"));
    projectLabel = new QLabel;
    projectLabel->setObjectName ("projectName");
    projectLabel->setToolTip (tr ("Project (File > Save, Cmd+S)"));
    row->addWidget (title);
    row->addSpacing (18);
    row->addWidget (projectLabel);
    row->addStretch();
    allMuteButton = new QPushButton (tr ("MUTE"));   // Mute general (26/12)
    allMuteButton->setObjectName ("allMute");
    allMuteButton->setCheckable (true);
    allMuteButton->setFocusPolicy (Qt::NoFocus);
    allMuteButton->setFixedHeight (24);
    allMuteButton->setToolTip (tr ("Mute everything: no sound on any output, metronome included. Playback goes on, click again to hear it.\n"
                                   "Same button as M under MASTER, in the Mixer. External MIDI synths: Settings > MIDI."));
    allMuteButton->setStyleSheet ("QPushButton#allMute { color: #b8b8c0; border: 1px solid #55555e; border-radius: 5px; background: #1c1c22;"
                                  " font-weight: bold; padding: 0 12px; }"
                                  "QPushButton#allMute:hover { background: #33333c; color: #ffffff; }"
                                  "QPushButton#allMute:checked { background: #e03030; border-color: #ff7070; color: #ffffff; }");
    connect (allMuteButton, &QPushButton::clicked, this, [this] (bool on) { setAllMute (on); });
    row->addWidget (allMuteButton);
    row->addSpacing (6);
    panicButton = new QPushButton (tr ("PANIC"));    // V6y10 : a gauche du CPU
    panicButton->setObjectName ("panic");
    panicButton->setFocusPolicy (Qt::NoFocus);       // la barre Espace reste Play
    panicButton->setFixedHeight (24);
    panicButton->setToolTip (tr ("Cut every sound now and stop playback (pads, loops, arpeggios, plugins, Multi Audio)"));
    panicButton->setStyleSheet ("QPushButton#panic { color: #ff6b6b; border: 1px solid #a03030; border-radius: 5px; background: #241416;"
                                " font-weight: bold; padding: 0 12px; }"
                                "QPushButton#panic:hover { background: #5a1c1c; color: #ffffff; }"
                                "QPushButton#panic:pressed { background: #e03030; color: #ffffff; }");
    connect (panicButton, &QPushButton::clicked, this, [this] { panicPressed(); });
    row->addWidget (panicButton);
    row->addSpacing (12);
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
    auto* hint = new QLabel (tr ("click a name = play it on the keyboard \u00B7 drag = volume \u00B7 double-click = 100 \u00B7 Cmd + wheel = volume"));
    hint->setObjectName ("hint");
    head->addWidget (title);
    soundBusesButton = new QPushButton (tr ("Buses"));   // BUS2a : le meme que sous MASTER, dans le Mixer
    soundBusesButton->setObjectName ("soundBuses");
    soundBusesButton->setCheckable (true);
    soundBusesButton->setFocusPolicy (Qt::NoFocus);
    soundBusesButton->setFixedHeight (22);
    soundBusesButton->setToolTip (tr ("Show or hide what each sound sends to the 4 effect buses (they keep playing).\nSame button in the Mixer, under MASTER"));
    soundBusesButton->setStyleSheet ("QPushButton#soundBuses { color: #96969e; border: 1px solid #3c3c46; border-radius: 3px; background: #16161b; padding: 0 10px; }"
                                     "QPushButton#soundBuses:checked { background: #224258; color: #bee1f5; }");
    connect (soundBusesButton, &QPushButton::clicked, this, [this] (bool on) { mixer->setShowBuses (on); });
    head->addSpacing (8);
    head->addWidget (soundBusesButton);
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
    head->addWidget (makeTrackerSwitch());           // TP1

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
        // V6w3 : les changements qui se suivent (moins de 1,5 s, ou la case encore active : fleches,
        // molette, chiffres tapes) = une seule annulation (avant : une par cran, 16 -> 32 = 16 Ctrl + Z)
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const bool same = lengthUndoGroup == state.group && lengthUndoPattern == sequencer.currentPattern (state.group)
                          && lengthUndoDepth == undoStack.size() && ! undoStack.empty()
                          && (now - lengthUndoAt < lengthUndoMs || lengthBoxFocused());
        if (! same)
            remember (state.group);
        lengthUndoAt = now;
        lengthUndoGroup = state.group;
        lengthUndoPattern = sequencer.currentPattern (state.group);
        lengthUndoDepth = undoStack.size();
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
    tools->addWidget (makeSelectAllButton (SelectIn::Grid));   // V6w3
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
                      : index == 7 ? songDock : index == 8 ? drumsDock : trackerDock;   // 8 : Drums (Drums 1)
    if (dock == trackerDock)                         // TP1 : 1 = Pattern, 5 = Tracker : la meme place
        setTrackerPage (index == 5 ? 0 : 1);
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

void MainWindow::runInitialLayout()
{
    // A1b (plantage du 20/12 sur le Mac M2) : sur macOS, la recherche de la Maschine (hidapi) fait tourner la boucle
    // d'evenements ; cette mise en place partait alors avant la fin du constructeur et avant show(), et Qt plantait en
    // rangeant les onglets (tabifyDockWidget). Elle attend maintenant la fenetre affichee (2 s au plus).
    if (initialLayoutDone || ! initialLayout)
        return;
    if (! isVisible() && initialLayoutTries++ < 40)
    {
        QTimer::singleShot (50, this, [this] { runInitialLayout(); });
        return;
    }
    initialLayoutDone = true;
    initialLayout();
    for (auto* d : findChildren<QDockWidget*>())     // A3 : vues detachees de la derniere fois : la barre de l'appli
        if (d->isFloating())
            scheduleDockTitle (d);
}

void MainWindow::placeTracker()
{
    // Une disposition enregistree avant le Tracker ne le connait pas : il rejoint les onglets.
    // Ordre des onglets du haut (V6s2) : Piano Roll, Pattern, Tracker, Mixer.
    if (! trackerDock->isVisible() && ! trackerDock->isFloating())
    {
        moveTab (rollDock, trackerDock);
    }
    if (! sceneDock->isVisible() && ! sceneDock->isFloating())   // disposition d'avant l'onglet Scenes
    {
        moveTab (mixerDock, sceneDock);
    }
    if (! songDock->isVisible() && ! songDock->isFloating())     // disposition d'avant l'onglet Song
    {
        moveTab (sceneDock, songDock);
    }
    for (auto* bar : findChildren<QTabBar*>())
    {
        QStringList titles;
        for (int k = 0; k < bar->count(); ++k)
            titles << bar->tabText (k);
        if (! titles.contains (trackerDock->windowTitle())
            || ! titles.contains (rollDock->windowTitle()) || ! titles.contains (mixerDock->windowTitle()))
            continue;
        const int roll = (int) titles.indexOf (rollDock->windowTitle()),
                  trk = (int) titles.indexOf (trackerDock->windowTitle()), mix = (int) titles.indexOf (mixerDock->windowTitle()),
                  drm = (int) titles.indexOf (drumsDock->windowTitle());
        // Drums 1 : l'onglet Drums juste apres le Piano Roll ; une disposition d'avant ne le connait pas : il y vient
        // (sauf s'il a ete mis dans l'autre barre, detache ou ferme)
        // (ferme par l'utilisateur apres sa 1re mise en place : il reste ferme)
        bool drumsElsewhere = drumsDock->isFloating() || (! drumsDock->isVisible() && QSettings().value ("layout/drumsPlaced", false).toBool());
        for (auto* other : findChildren<QTabBar*>())
            for (int k = 0; other != bar && k < other->count(); ++k)
                drumsElsewhere = drumsElsewhere || other->tabText (k) == drumsDock->windowTitle();
        const bool drumsOk = drumsElsewhere ? true : drm == roll + 1;
        QSettings().setValue ("layout/drumsPlaced", true);
        if (drumsOk && trk == (drm == roll + 1 ? drm : roll) + 1 && mix == trk + 1)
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
        if (! drumsElsewhere)
            order.push_back (drumsDock);
        for (auto* d : { trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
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
        for (auto* d : { rollDock, drumsDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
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
            // RC4b2 : vues Live et Mix : le Mixer est en bas, a la place du Keyboard : Mix Sounds reste en haut
            // (avant, il le rejoignait en bas a chaque lancement)
            if (snd >= 0 && mix < 0 && (titles.contains (rollDock->windowTitle()) || titles.contains (trackerDock->windowTitle())))
                placed = true;
        }
        if (! placed && (soundMixDock->isVisible() || ! soundMixDock->property ("closedByUser").toBool()))
        {
            removeDockWidget (soundMixDock);
            tabifyDockWidget (mixerDock, soundMixDock);
            soundMixDock->show();
            for (auto* d : { rollDock, drumsDock, trackerDock, mixerDock, soundMixDock, sceneDock, songDock, multiDock })
                if (d->windowTitle() == front)
                    d->raise();
        }
    }
}

bool MainWindow::patternShown() const
{
    return trackerDock->isVisible() && ! patternView->visibleRegion().isEmpty();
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
    restart->setToolTip (tr ("Restart from the beginning, or from the start of the loop zone\nwhen Loop is on in the Song (Maschine: RESTART)"));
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
    recButton->setToolTip (tr ("Record: with PLAY on, the notes you play go into the pattern of the chosen group.\n"
                               "Right click: at the next pass of the loop, add notes to the ones already there, or replace them"));
    recReplace = QSettings().value ("record/replace", false).toBool();
    recButton->setContextMenuPolicy (Qt::CustomContextMenu);
    connect (recButton, &QPushButton::customContextMenuRequested, this, [this] (const QPoint& at)
    {
        QMenu menu (this);
        recMenu (menu);
        menu.exec (recButton->mapToGlobal (at));
    });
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
    countInBox->setToolTip (tr ("REC while stopped: one bar of metronome (4 3 2 1 in 4/4, two bars when the signature has only 2 beats),\n"
                                "then recording and playback start together.\n"
                                "Maschine: hold REC + press TAP. PLAY or STOP cancels."));
    connect (countInBox, &QCheckBox::toggled, this, [] (bool on) { QSettings().setValue ("countIn", on); });
    row->addWidget (countInBox);
    row->addSpacing (4);                             // V6y2 : 8 -> 4
    // V6o : Note Repeat : clic = marche / arret ; la fleche (V6p2) : Repeat / Arpeggiator, onglet Repeat
    repeatButton = new QToolButton;
    repeatButton->setObjectName ("repeat");
    repeatButton->setCheckable (true);
    repeatButton->setFocusPolicy (Qt::NoFocus);
    repeatButton->setPopupMode (QToolButton::MenuButtonPopup);
    // V6q2 : largeur fixe, juste celle du texte le plus long + la fleche du menu. Song 2a (25/12) : « Rpt » au lieu de « Repeat »,
    // plus etroit : la place va au compteur, coupe sur l'ecran du M2
    // R1 (25/12) : sans le « L » de LOCK (contour orange a la place) ; mesure en gras : le texte est gras quand Repeat est allume
    {
        QFont bold = repeatButton->font();
        bold.setBold (true);
        repeatButton->setFixedSize (QFontMetrics (bold).horizontalAdvance ("Rpt 1/32T") + 28, 30);
    }
    repeatButton->setStyleSheet ("QToolButton#repeat { padding-left: 4px; }"
                                 "QToolButton#repeat:checked { background: #8cc8ff; color: #0b1724; font-weight: bold;"
                                 " border: 1px solid #b8ddff; border-radius: 4px; }"     // allume : bleu clair
                                 "QToolButton#repeat[locked=\"true\"] { border: 2px solid #fc8c28; border-radius: 4px; }");
    repeatButton->setToolTip (tr ("Note Repeat: held pads repeat at the chosen rate (Maschine: NOTE REPEAT; LOCK: orange frame). The arpeggio is a setting of each sound (pad menu > Arp)."));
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
    refreshRepeatButton();                           // A3 (20/12) : Repeat est place apres le metronome (plus bas)
    // V6i : temoin SOLO : jaune des qu'un solo existe (pads ou Multi) ; un clic les eteint tous
    soloLamp = new QPushButton (tr ("SOLO"));
    soloLamp->setObjectName ("soloLamp");
    soloLamp->setFocusPolicy (Qt::NoFocus);
    soloLamp->setFixedHeight (30);
    connect (soloLamp, &QPushButton::clicked, this, [this] { clearAllSolos(); });
    row->addWidget (soloLamp);   // (espace suivant : V6y2 10 -> 6)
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
    row->addSpacing (6);

    bpmBox = new QSpinBox;
    bpmBox->setRange (30, 300);
    bpmBox->setValue ((int) transport->bpm());
    bpmBox->setSuffix (" BPM");
    bpmBox->setToolTip (tr ("Tempo. Cmd (Ctrl) + wheel = change it. Maschine: hold TEMPO + turn the 4D wheel"));
    bpmBox->setFocusPolicy (Qt::ClickFocus);         // le clavier reste au clavier musical
    connect (bpmBox, &QSpinBox::editingFinished, bpmBox, [this] { bpmBox->clearFocus(); });
    connect (bpmBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        transport->setBpm (v, tempoFromClock ? 0.020 : 0.012);
        retimeMulti();                               // T2 : les blocs de Multi Audio restent a leur mesure
        QSettings().setValue ("bpm", v);
        refreshMaschine();
    });
    beatLabel = new QLabel (QStringLiteral ("○ ○ ○ ○"));
    beatLabel->setObjectName ("beats");
    // V6y2 : largeur fixe = le texte le plus long + les fleches (avant : la case suivait la place libre,
    // donc changeait d'un projet ou d'une taille de fenetre a l'autre ; Swing pouvait etre coupe)
    // V6y3 : la place des fleches et des bords est demandee au style de la machine (Mac, Linux...) ;
    // largeur = texte le plus long + cette place + 3 px (avant : + 62 px partout, trop large sur Mac).
    // (fitSpin, dans main_window_local.h : sert aussi a l'onglet Keyboard)
    fitSpin (bpmBox, "300 BPM");
    row->addWidget (bpmBox);
    swingBox = new QSpinBox;                         // SWING : une double-croche sur deux plus tard
    swingBox->setRange (0, 100);
    swingBox->setPrefix (tr ("Swing "));
    swingBox->setSuffix (" %");
    swingBox->setValue (state.swing.load());
    fitSpin (swingBox, tr ("Swing ") + "100 %");     // V6y2 (avant : largeur minimale 100, sinon libre)
    swingBox->setToolTip (tr ("Swing for patterns and the song (0 % = straight). Cmd (Ctrl) + wheel = change it. Maschine: SWING held + jog wheel"));
    connect (swingBox, &QSpinBox::valueChanged, this, [this] (int v)
    {
        state.swing = v;
        refreshMaschine();
    });

    metroButton = new QPushButton (QStringLiteral ("♩"));   // Song 2 (25/12) : sans le mot METRO, pour la place de LOOP
    metroButton->setCheckable (true);
    metroButton->setChecked (transport->metronome());
    metroButton->setFocusPolicy (Qt::NoFocus);
    metroButton->setToolTip (tr ("Metronome (Maschine: TAP)"));
    metroButton->setStyleSheet ("font-size: 20px; padding: 0px;");
    metroButton->setFixedSize (40, 30);              // V6y3 : 88 avec le mot METRO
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
    top->addSpacing (4);                            // V6o1 ; V6y2 : 8 -> 4
    songTransportButton = new QPushButton (tr ("PLAY SONG"));   // la lecture suit le morceau (vue Song)
    songTransportButton->setCheckable (true);
    songTransportButton->setObjectName ("keys");
    songTransportButton->setFocusPolicy (Qt::NoFocus);
    songTransportButton->setToolTip (tr ("Song mode: PLAY follows the song (Song view)"));
    songTransportButton->setChecked (sequencer.songMode());
    connect (songTransportButton, &QPushButton::clicked, this, [this] (bool on) { setSongMode (on); });
    loopTransportButton = new QPushButton;           // Song 2 (25/12, 1a) : le Loop des Songs et du Multi, toujours sous la main
    loopTransportButton->setCheckable (true);
    loopTransportButton->setObjectName ("keys");
    loopTransportButton->setStyleSheet ("padding: 0px;");
    loopTransportButton->setFocusPolicy (Qt::NoFocus);
    loopTransportButton->setFixedSize (34, 30);
    loopTransportButton->setIcon (loopIcon());
    loopTransportButton->setIconSize ({ 18, 18 });
    loopTransportButton->setToolTip (tr ("Loop of the song: at the end, start again (same switch as Loop in Songs and Multi Audio).\n"
                                         "Used when PLAY SONG is on. Turned off while a loop zone plays: the song goes on.\n"
                                         "Right click: loop the chosen blocks, or the whole song"));
    loopTransportButton->setChecked (sequencer.songLoop());
    connect (loopTransportButton, &QPushButton::clicked, this, [this] (bool on) { setLoopOn (on); });
    loopTransportButton->setContextMenuPolicy (Qt::CustomContextMenu);
    connect (loopTransportButton, &QPushButton::customContextMenuRequested, this, [this] (const QPoint& at)
    {
        QMenu menu (this);
        loopMenu (menu);
        menu.exec (loopTransportButton->mapToGlobal (at));
    });
    followButton = new QPushButton (tr ("FOLLOW"));  // Drums 1b (V2 a) : un seul Follow pour toutes les vues (Tracker, Songs,
    followButton->setCheckable (true);               // Drums, Pattern Select) et la Maschine (bouton FOLLOW)
    followButton->setObjectName ("keys");
    followButton->setFocusPolicy (Qt::NoFocus);
    followButton->setToolTip (tr ("While playing, the views follow what plays (Patterns, Tracker, Piano Roll, Songs, Drums, the pages of Pattern select and of the scenes). Maschine: FOLLOW"));
    followButton->setChecked (followSetting());
    connect (followButton, &QPushButton::toggled, this, [this] (bool on) { setViewFollow (on); });
    // A3 (20/12, 18 h 52) : PLAY SONG et FOLLOW juste apres Count-in ; Repeat et Swing a leur ancienne place (apres METRO)
    {
        int at = row->indexOf (countInBox) + 1;
        row->insertSpacing (at++, 4);
        row->insertWidget (at++, songTransportButton);
        row->insertWidget (at++, loopTransportButton);
        row->insertWidget (at, followButton);
    }
    top->addWidget (repeatButton);
    top->addSpacing (4);
    top->addWidget (swingBox);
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

// ------------------------------------------------------------------------------------ jouer

void MainWindow::playPad (int pad, int velocity, bool down)
{
    if (pad < 1 || pad > 16)
        return;
    // V6p, C1 (22/12) : page STEPS du menu Note Repeat, bouton 1 (STEPS) tenu : les pads sont les 16 pas ;
    // sans lui, ils jouent (le relachement d'un pad frappe avant reste un relachement de note)
    // V6s1e : SELECT + pad y choisit le son (plus bas), comme dans tous les modes
    static std::array<bool, 17> stepPadDown {};
    // V6s1f : Shift + pad y annule / refait (shiftPad, plus bas), comme ailleurs et comme le pilote
    if ((down && arpStepsOpen() && nrPickHeld && ! selectHeld && ! maschineShift) || (! down && stepPadDown[(size_t) pad]))
    {
        stepPadDown[(size_t) pad] = down;
        QMetaObject::invokeMethod (this, [this, pad, down] { nrStepPad (pad, down); }, Qt::QueuedConnection);
        return;
    }
    // lot 4 : mode STEP : un pad = un pas (le relachement d'un pad frappe avant reste une fin de note)
    static std::array<bool, 17> seqPadDown {};
    if ((down && stepMode && ! arpStepsOpen() && ! patternHeld && ! sceneHeld && ! duplicateHeld) || (! down && seqPadDown[(size_t) pad]))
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
        // vue Song (ARRANGER) : SELECT + pad = ajouter la scene. 09/12 : pas en KEYBOARD / CHORDS,
        // ou SELECT + pad choisit toujours le son (l'onglet Songs visible ne doit pas l'empecher)
        if (arrangerMode && selectHeld && ! padKeyboard && ! arpPageOpen())
        {
            QMetaObject::invokeMethod (this, [this, pad]
            {
                addSongScene (patternBar->sceneBank * seq::kSlotsPerBank + pad - 1, -1);
            }, Qt::QueuedConnection);
            return;
        }
        // V6f1 : SELECT + pad = choisir le son du pad, sans jouer (09/12 : aussi Songs devant) ;
        // V6s1e : dans tous les modes, comme le pilote (Pad mode, pages ARP / STEPS compris) ;
        // seule exception : la vue Song en Pad mode (au-dessus : ajouter la scene)
        if (selectHeld)
        {
            padSelectOnly[(size_t) pad] = true;      // son relachement ne joue rien non plus
            if (maschineMode == ModePlugin)          // RC6b (choix 1a) : en PLUG-IN, plusieurs sons (selection orange)
            {
                QMetaObject::invokeMethod (this, [this, pad] { pluginSelectPad (pad); }, Qt::QueuedConnection);
                return;
            }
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
                playKey (note, velocity, true, chords, true);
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
    if (down && note >= 0 && note < 128)
        keyForce[(size_t) note] = velocity;          // C1 : clavier de l'ecran droit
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
    const auto now = std::chrono::steady_clock::now();
    const int group = state.group;
    const bool mono = state.poly (group, track + 1) < 2;   // C2 : une seule note a la fois, la nouvelle remplace toujours
    const double near = std::min (kSameChordMs / 1000.0, transport->rowSeconds() / 2.0);
    std::vector<seq::Sequencer::Written> held;       // E2 : touches du clavier encore tenues
    const RecNote* last = nullptr;                   // C2 : la touche jouee juste avant, encore tenue
    for (auto it = noteRec.cbegin(); it != noteRec.cend(); ++it)
        if (it->active && &*it != &slot)
        {
            held.push_back (it->where);
            if (! mono && it->where.group == group && it->where.track == track && std::chrono::duration<double> (now - it->start).count() < near
                && (last == nullptr || it->start > last->start))
                last = &*it;
        }
    const seq::Sequencer::Written* join = chordMerge ? (chordFirst.note >= 0 ? &chordFirst : nullptr) : last ? &last->where : nullptr;
    slot.where = sequencer.record (group, track, note, velocity, transport->position(), chordMerge, held, join, ! recReplace && ! mono);
    if (slot.where.full)
    {
        chordFull();
        return;
    }
    slot.start = now;
    slot.active = true;
    QMetaObject::invokeMethod (this, [this] { patternView->update(); }, Qt::QueuedConnection);
}

void MainWindow::chordFull()
{
    QMetaObject::invokeMethod (this, [this] { toast ("CHORD FULL: 8 NOTES"); }, Qt::QueuedConnection);
}

void MainWindow::recMenu (QMenu& menu)
{
    // C2 (choix 1a) : ce que devient une note jouee la ou il y en a deja une (tour de boucle suivant)
    menu.addSection (tr ("Recording over notes already there"));
    auto* choice = new QActionGroup (&menu);
    for (const bool replace : { false, true })
    {
        auto* a = menu.addAction (replace ? tr ("Replace the Notes") : tr ("Add to the Notes"));
        a->setCheckable (true);
        a->setChecked (recReplace == replace);
        choice->addAction (a);
        connect (a, &QAction::triggered, this, [this, replace]
        {
            recReplace = replace;
            QSettings().setValue ("record/replace", replace);
            toast (replace ? "REC: REPLACE NOTES" : "REC: ADD NOTES");
        });
    }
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
    QTimer::singleShot (0, this, [this] { if (patternManagerRefresh) patternManagerRefresh(); if (palette) palette->refresh(); if (soundMixRefresh) soundMixRefresh(); if (songView) songView->update(); });   // la liste suit le groupe
    const int old = state.group;
    state.group = qBound (0, group, kGroups - 1);
    if (old != state.group)                          // V6y4 : chaque groupe retrouve son dernier son
    {
        groupSound[(size_t) old] = state.sound;
        const int g = state.group;
        state.sound = groupSound[(size_t) g] > 0 ? groupSound[(size_t) g] : firstSoundOf (g);
    }
    if (maschineMode == ModeSettings && setPage == SetMidi && setMidiPage == 1)   // 31/12 : page MIDI GROUPS : ce groupe-la
    {
        setMidiGroup = state.group;
        setLast = state.group % 8;
    }
    if (patternBar)
        patternBar->refresh();
    QSettings().setValue ("group", state.group.load());
    loadGroupKey();                                  // lot 6b : la tonalite du groupe
    refreshGroups();
    if (pads)                                        // V6y8 : LOOP sur les pads du nouveau groupe seulement
        refreshSpLoops();
    refreshAll();
}

int MainWindow::firstSoundOf (int g) const
{
    for (int s = 1; s <= 16; ++s)
        if (state.hasInstrument[(size_t) state.index (g, s)])
            return s;
    return 1;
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

void MainWindow::setPcOctave (int octave)
{
    // A2b : touches de l'ordinateur sur leur propre octave (reglage « Separate ») : gardee par groupe, comme l'autre
    if (! pcOctaveSeparate)
    {
        setOctave (octave);
        return;
    }
    state.pcOctave = qBound (0, octave, 7);
    storeGroupKey();
    QSettings().setValue ("pcOctave", state.pcOctave.load());
    refreshAll();
    statusBar()->showMessage (tr ("Computer keys: octave %1").arg (state.pcOctave.load()), 800);
}

void MainWindow::setPcOctaveSeparate (bool on)
{
    pcOctaveSeparate = on;
    QSettings().setValue ("keyboard/pcOctaveSeparate", on);
    if (on)                                          // au depart : la meme octave que la Maschine, dans chaque groupe
    {
        state.pcOctave = state.octave.load();
        for (auto& k : state.groupKey)
            k.pcOctave = k.octave;
    }
    refreshAll();
}

void MainWindow::refreshAll()
{
    syncDrumNotes();                                 // Drums 3 : roles du kit -> notes MIDI
    refreshArpPanel();                               // V6p : le motif du groupe choisi
    drumsRefresh();                                  // Drums 1 : groupe, longueur, volume, kits
    if (notesRefresh)
        notesRefresh (true);                         // RC4b4 : projet ouvert, groupe change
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
    {
        std::array<QColor, 16> own;                  // V6y13 : couleurs des pads (KEYBOARD / CHORDS : celle du groupe)
        for (int p = 1; p <= 16 && ! padKeyboard; ++p)
            own[(size_t) p - 1] = state.soundColor[(size_t) state.index (state.group, p)];
        pads->setPadColors (own);
    }
    pads->setGroup (state.group);
    refreshTrackNames();                             // en-tetes du Tracker et de Pattern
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
    pads->setLoops (padLoopKinds());                 // V6y9 : LOOP / SP
    piano->setColor (c);
    piano->setBaseNote (12 * (keysOctave() + 1));    // A2b : l'octave des touches de l'ordinateur
    octaveLabel->setText (pcOctaveSeparate ? tr ("Keys octave %1 (Maschine %2)   Velocity %3").arg (keysOctave()).arg (state.octave.load()).arg (state.velocity.load())
                                           : tr ("Octave %1   Velocity %2").arg (state.octave.load()).arg (state.velocity.load()));
    if (octaveSpin)
    {
        const QSignalBlocker b1 (octaveSpin), b2 (velocitySpin);
        octaveSpin->setValue (state.octave);
        velocitySpin->setValue (state.velocity);
    }
    updateKeyLabels();                               // les lettres suivent l'octave
    refreshMaschine();
}

// Le texte d'un bouton du bloc Groups : lettre, M ou S, puis le nom ; 31/12 : « MIDI » si le groupe part au MIDI OUT
QString MainWindow::groupButtonText (int g) const
{
    const QString& label = state.groupLabel[(size_t) g];
    const bool midi = engine->midiOutChannel (g) > 0;
    QString text = groupName (g) + (state.groupMute[(size_t) g] ? " M" : state.groupSolo[(size_t) g] ? " S" : "");
    if (! label.isEmpty())
        text += (midi ? " MIDI\n" : "\n") + label;
    else if (midi)
        text += "\nMIDI";
    return text;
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
        b->setText (groupButtonText (g));
        b->setChecked (g == state.group);
        const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);   // muet : gris
        if (groupEmpty (g))                          // Drums 1a (E1c) : groupe vide : gris transparent
            b->setStyleSheet ("QPushButton { color: rgba(150,150,160,0.5); border: 2px solid rgba(150,150,160,0.22); background: transparent; font-size: 16px; font-weight: bold; }"
                              "QPushButton:checked { color: #eee; background: rgba(150,150,160,0.35); border: 2px solid rgba(220,220,230,0.6); }");
        else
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
    syncPlaceNames();                                // SC1
#ifndef _WIN32
    if (cpuLogOn)                                    // A2 : FUZZY_CPU_LOG=1 : CPU de l'appli seule (100 % = un coeur)
    {
        static QElapsedTimer wall;
        if (! wall.isValid())
            wall.start();
        rusage ru {};
        getrusage (RUSAGE_SELF, &ru);
        const double cpu = (double) ru.ru_utime.tv_sec + ru.ru_utime.tv_usec * 1e-6 + (double) ru.ru_stime.tv_sec + ru.ru_stime.tv_usec * 1e-6;
        const double now = wall.elapsed() / 1000.0;
        if (cpuLogLast < 0)
        {
            cpuLogLast = cpu;
            cpuLogSince = now;
        }
        else if (now - cpuLogSince >= 5.0)
        {
            const auto shown = [] (QWidget* v) { return v && ! v->visibleRegion().isEmpty(); };
            std::fprintf (stderr, "CPU app : %5.1f %% (5 s, %s%s%s)\n", (cpu - cpuLogLast) / (now - cpuLogSince) * 100.0,
                          transport->playing() ? "lecture" : "arret", shown (pianoRoll) ? ", Piano Roll" : "", shown (drumsView) ? ", Drums" : "");
            std::fflush (stderr);
            cpuLogLast = cpu;
            cpuLogSince = now;
        }
    }
#endif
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
    if (const auto& d = engine->diskState(); d.files > 0)   // D1
        parts << (QDateTime::currentMSecsSinceEpoch() < diskAlertUntil ? QString ("<span style='color:#ff4040'><b>%1</b></span>").arg (tr ("DISK LATE"))
                  : ! d.lost.isEmpty() ? QString ("<span style='color:#ff4040'><b>%1</b></span>").arg (tr ("DISK LOST")) : tr ("Disk %1").arg (d.files));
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

// lot 5 (09/12) : textes d'etat gardes ; affiches dans Preferences quand la boite est ouverte
void MainWindow::setEngineText (const QString& text)
{
    engineText = text;
    if (engineLabel)
        engineLabel->setText (text);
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

// ------------------------------------------------------------ clavier de l'ordinateur

bool MainWindow::eventFilter (QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::FileOpen)           // HUB2 : Mac, « Ouvrir avec > Fuzzy DAW Pulses » sur un project.json
    {
        if (const QString file = AppLink::projectFile (static_cast<QFileOpenEvent*> (event)->file()); ! file.isEmpty())
            askedToOpen (file);
        return true;
    }
    // 31/12 : une petite case (Octave, Velocity, Pads, tempo, Length...) gardait le clavier apres un clic sur ses fleches :
    // les touches ne jouaient plus. Elle le rend des que la souris est relachee ; un clic dans le chiffre (la ligne de
    // texte, un autre widget) le garde, pour taper une valeur. Pas dans les dialogues : on y passe de case en case.
    if (event->type() == QEvent::MouseButtonRelease)
        if (auto* box = qobject_cast<QAbstractSpinBox*> (watched); box && ! QApplication::activeModalWidget()
            && (box->window() == this || qobject_cast<QDockWidget*> (box->window())))
            QTimer::singleShot (0, box, [box]
            {
                if (QWidget* f = QApplication::focusWidget(); f && (f == box || box->isAncestorOf (f)))
                    f->clearFocus();
            });
    if (event->type() == QEvent::Resize && counterLabel && watched == counterLabel->parentWidget())   // Song 2a : sa forme suit la place
        QTimer::singleShot (0, this, [this] { refreshCounter (counterRow); });
    // V6w3 : Ctrl / Cmd + Z (et Redo) dans une case Length : l'annulation de l'appli, pas celle du
    // texte de la case (avant : rien ne se passait tant que la case etait active)
    if (event->type() == QEvent::ShortcutOverride && undoAction && lengthBoxFocused())
    {
        const QKeySequence key (static_cast<QKeyEvent*> (event)->keyCombination());
        if (undoAction->shortcuts().contains (key) || redoAction->shortcuts().contains (key))
        {
            if (QWidget* f = QApplication::focusWidget())
                f->clearFocus();                     // la case affiche ensuite la longueur rendue
            event->ignore();
            return true;                             // non accepte : le raccourci Undo / Redo part
        }
    }
    if (event->type() == QEvent::Wheel && bpmBox && (watched == bpmBox || watched == swingBox))
    {   // RC4b2 : tempo et Swing : seulement avec Cmd (Ctrl), un pas par cran
        auto* e = static_cast<QWheelEvent*> (event);
        auto* box = static_cast<QSpinBox*> (watched);
        if (wheelChangesValue (e))
            if (const int n = wheelSteps (e, box == bpmBox ? bpmWheel : swingWheel, 1, 10))
                box->setValue (box->value() + n);
        e->accept();
        return true;
    }
    // 23/12 : liste d'un petit menu deroulant (Notes / Pads...) : assez large pour lire les choix en entier
    if (event->type() == QEvent::Show && watched->inherits ("QComboBoxPrivateContainer"))
    {
        auto* popup = static_cast<QWidget*> (watched);
        if (auto* view = popup->findChild<QAbstractItemView*>())
        {
            const int need = view->sizeHintForColumn (0) + 28;   // + coche et marges
            if (popup->width() < need)
            {
                popup->setMinimumWidth (need);
                popup->resize (need, popup->height());
            }
        }
    }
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
    if (event->type() == QEvent::MouseButtonPress && watched->isWidgetType()   // V6y10 : fleches sur les pads ?
        && ! QApplication::activePopupWidget() && ! QApplication::activeModalWidget()
        && ! qobject_cast<QMenuBar*> (watched))      // menu Edit > Select All : garde la zone
    {
        padKeys = watched == pads;
        liveKeysPress (static_cast<QWidget*> (watched), static_cast<QMouseEvent*> (event)->position().toPoint());   // N1a
        if (pads)
            pads->setKeyCursor (0);                  // le cadre pointille revient a la prochaine fleche
    }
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
            if (w->property ("patternIndex").isValid())  // L1 : une ligne de la liste
            {
                lastArea = Area::PatternSelect;
                patternSelTarget = w->property ("patternIndex").toInt();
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
    // V6s1g : touche Shift de l'ordinateur : les fonctions Shift s'affichent sur les pads (aide seulement :
    // Shift + clic garde la selection de plusieurs pads)
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
        && static_cast<QKeyEvent*> (event)->key() == Qt::Key_Shift && ! static_cast<QKeyEvent*> (event)->isAutoRepeat())
    {
        const bool held = event->type() == QEvent::KeyPress;
        if (held != kbShiftHeld)
        {
            kbShiftHeld = held;
            refreshShiftLabels();
        }
    }
    if (event->type() == QEvent::ApplicationDeactivate && kbShiftHeld)   // fenetre quittee Shift tenu
    {
        kbShiftHeld = false;
        refreshShiftLabels();
    }
    if (event->type() == QEvent::KeyRelease)
    {
        // Une touche qui joue une note : son relachement passe toujours (Cmd, Alt, menu ouvert,
        // champ de saisie...), sinon la note resterait tenue jusqu'a la securite du moteur (30 s)
        auto* k = static_cast<QKeyEvent*> (event);
        if (const int pad = k->isAutoRepeat() ? 0 : padOfPcKey (k); pad > 0 && pcPadDown[(size_t) pad])
        {
            pcPad (pad, false);                      // RC4b2
            return true;
        }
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
                         || qobject_cast<QPlainTextEdit*> (focus) || qobject_cast<QTextEdit*> (focus)   // RC4b4b : champ Notes
                         || QApplication::activePopupWidget() || QApplication::activeModalWidget();   // menu, dialogue
        if (! typing && handleKey (static_cast<QKeyEvent*> (event), event->type() == QEvent::KeyPress))
            return true;
    }
    return QMainWindow::eventFilter (watched, event);
}

bool MainWindow::padKeysOn() const
{
    return padKeys && pads && ! pads->visibleRegion().isEmpty() && ! padKeyboard;
}

// V6y10 : fleches = cadre pointille ; Entree = ce pad devient le son choisi (sans le jouer) ;
// Shift + Entree = l'ajoute a la selection orange (ou le retire)
bool MainWindow::padsKey (QKeyEvent* e)
{
    const int k = e->key();
    const int dx = k == Qt::Key_Left ? -1 : k == Qt::Key_Right ? 1 : 0;
    const int dy = k == Qt::Key_Up ? 1 : k == Qt::Key_Down ? -1 : 0;   // pad 1 en bas a gauche
    if (dx || dy)
    {
        pads->moveKeyCursor (dx, dy);
        return true;
    }
    if (k != Qt::Key_Return && k != Qt::Key_Enter)
        return false;
    if (e->isAutoRepeat())
        return true;
    const int pad = pads->keyCursor() ? pads->keyCursor() : state.sound.load();
    if (e->modifiers() & Qt::ShiftModifier)
    {
        pads->toggleChosen (pad);
        statusBar()->showMessage (tr ("%1 pad(s) selected").arg (pads->selection().size()), 1200);
        return true;
    }
    pads->clearSelection();                          // comme un clic simple
    lastPad = pad;                                   // cible de Copy / Paste
    selectSound (pad);
    return true;
}

bool MainWindow::handleKey (QKeyEvent* e, bool down)
{
    if (down && padKeysOn() && ! (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) && padsKey (e))
        return true;                                 // V6y10 : fleches et Entree sur les pads
    if (down && liveKeysOn() && ! (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) && liveKeysFor->key (e))
        return true;                                 // N1 : fleches, < > dans Live Notes
    if (e->isAutoRepeat())
        return keyNotes.contains (e->key()) || e->key() == Qt::Key_Space || (pcPadsOn() && padOfPcKey (e) > 0);   // touche tenue : on ignore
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
        spaceKey();
        return true;
    }
    if (const int pad = pcPadsOn() ? padOfPcKey (e) : 0)
    {   // RC4b2 : PC KEYS > Pads. Tracker, colonne velocite ou longueur : les chiffres restent des valeurs
        auto* tv = activeTracker();
        if (! (pad >= 13 && tv && tv->field() != TrackerView::Note))
        {
            pcPad (pad, true);
            return true;
        }
    }
    if (pcPadsOn() && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z)
        return true;                                 // RC4b2 : les autres lettres ne jouent pas de notes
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
    return playPcKey (e);
}

void MainWindow::spaceKey()
{
    if (cancelCountIn())                              // V6g : pendant le decompte, espace l'annule
        return;
    if (transport->playing())
        transport->pause();
    else if (! refusePlay())                          // lot 2b : rien a jouer
        transport->play();
}

// FX1a (28/12) : une touche tapee dans la fenetre d'un plugin, renvoyee par le moteur. Seulement ce qui joue : notes, octave,
// velocite, pads (PC KEYS > Pads) et Espace ; elle n'ecrit et n'efface rien dans les vues
void MainWindow::relayedKey (int character, bool down)
{
    const QChar c ((ushort) character);
    QKeyEvent e (down ? QEvent::KeyPress : QEvent::KeyRelease, character == ' ' ? (int) Qt::Key_Space : (int) c.toUpper().unicode(), Qt::NoModifier, QString (c));
    const int pad = padOfPcKey (&e);
    if (! down)                                      // toujours, meme si un menu s'est ouvert entre-temps
    {
        if (pad > 0 && pcPadDown[(size_t) pad])
            pcPad (pad, false);
        if (keyNotes.contains (e.key()))
        {
            const int note = keyNotes.take (e.key());
            playKey (note, 0, false);
            piano->setHeld (note, false);
        }
        return;
    }
    if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
        return;
    if (e.key() == Qt::Key_Space)
        spaceKey();
    else if (pcPadsOn())
    {
        if (pad > 0)
            pcPad (pad, true);
    }
    else if (! keyNotes.contains (e.key()))
        playPcKey (&e);
}

bool MainWindow::playPcKey (QKeyEvent* e)
{
    if (! keysButton->isChecked() || pcPads)         // jeu au clavier coupe (bouton PC KEYS), ou sur les pads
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
        setPcOctave (keysOctave() + (c == lay.octUp ? 1 : -1));   // A2b : Linked = setOctave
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
    const int note = qBound (0, 12 * (keysOctave() + 1) + int (pos - lay.notes), 127);   // A2b
    keyNotes.insert (e->key(), note);
    playKey (note, state.velocity, true);
    piano->setHeld (note, true);
    return true;
}

void MainWindow::updateKeyLabels()
{
    const KeyLayout& lay = layoutBox->currentText() == "QWERTY" ? kQwerty : kAzerty;
    QMap<int, QString> labels;
    updatePcPadLabels();                             // RC4b2 : en Pads, les lettres sont sur les pads
    for (int i = 0; keysButton->isChecked() && ! pcPads && lay.notes[i]; ++i)
        labels.insert (i, QString (QChar (lay.notes[i])).toUpper());
    piano->setKeyLabels (labels);
    if (keyboardView)                                // les lettres sur le grand clavier aussi
    {
        QMap<int, QString> byNote;
        for (auto it = labels.begin(); it != labels.end(); ++it)
            byNote.insert (12 * (keysOctave() + 1) + it.key(), it.value());   // A2b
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
    maschine->giveBack();                            // la Maschine revient au logiciel NI
    engine->stop();
    QMainWindow::closeEvent (event);
}

// ------------------------------------------------------------------------------- projets .fuzzy

// ------------------------------------------------------------------------------- panneaux et vues

void MainWindow::buildListToggles()
{
    patternListToggle = new ListToggle (patternSelDock);
    padsListToggle = new ListToggle (padsDock);
    pads->clickVelocity = [this] { return state.velocity.load(); };
    connect (patternListToggle, &QToolButton::toggled, this, [this] (bool on)
    {
        showPatternList (on);
        QSettings().setValue ("patternSelect/list", on);
    });
    connect (padsListToggle, &QToolButton::toggled, this, [this] (bool on)
    {
        pads->setListMode (on);
        QSettings().setValue ("pads/list", on);
    });
    patternListToggle->setChecked (QSettings().value ("patternSelect/list", false).toBool());
    padsListToggle->setChecked (QSettings().value ("pads/list", false).toBool());
}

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
    connect (dock, &QDockWidget::topLevelChanged, this, [this, dock] { scheduleDockTitle (dock); });   // A3
    return dock;
}

// A3 (20/12) : vues detachees : barre de titre de l'appli (double-clic : agrandir / taille d'avant ;
// clic droit : Maximize, Previous size, Put back in the window). Dans la fenetre : la barre de Qt, comme avant.
void MainWindow::scheduleDockTitle (QDockWidget* dock)
{
    QTimer::singleShot (0, this, [this, dock]
    {
        if (QApplication::mouseButtons() != Qt::NoButton)   // pendant un glisser : apres le lacher
            QTimer::singleShot (100, this, [this, dock] { scheduleDockTitle (dock); });
        else
            updateDockTitle (dock);
    });
}

void MainWindow::updateDockTitle (QDockWidget* dock)
{
    auto* mine = dynamic_cast<DockTitleBar*> (dock->titleBarWidget());
    if (dock->isFloating() && ! mine)
    {
        auto* bar = new DockTitleBar (dock);
        bar->doubleClicked = [this, dock] { toggleDockMaximized (dock); };
        bar->menuWanted = [this, dock] (const QPoint& at) { dockTitleMenu (dock, at); };
        dock->setTitleBarWidget (bar);
    }
    else if (! dock->isFloating() && mine)
    {
        dock->setTitleBarWidget (nullptr);
        mine->deleteLater();
        dockMaxed.remove (dock);
        dockPrevGeom.remove (dock);
    }
}

void MainWindow::toggleDockMaximized (QDockWidget* dock)
{
    if (! dock->isFloating())
        return;
    if (dockMaxed.contains (dock))                   // taille et place d'avant
    {
        dockMaxed.remove (dock);
        if (dockPrevGeom.contains (dock))
            dock->setGeometry (dockPrevGeom.value (dock));
        return;
    }
    QScreen* screen = dock->screen() ? dock->screen() : QGuiApplication::primaryScreen();
    if (! screen)
        return;
    dockPrevGeom.insert (dock, dock->geometry());
    dockMaxed.insert (dock);
    dock->setGeometry (screen->availableGeometry());  // tout l'ecran, sans la barre des menus ni le Dock (choix 2)
}

void MainWindow::dockTitleMenu (QDockWidget* dock, const QPoint& at)
{
    QMenu menu (this);
    auto* maxi = menu.addAction (tr ("Maximize"), this, [this, dock] { if (! dockMaxed.contains (dock)) toggleDockMaximized (dock); });
    maxi->setEnabled (! dockMaxed.contains (dock));
    auto* before = menu.addAction (tr ("Previous size"), this, [this, dock] { if (dockMaxed.contains (dock)) toggleDockMaximized (dock); });
    before->setEnabled (dockMaxed.contains (dock));
    menu.addSeparator();
    menu.addAction (tr ("Put back in the window"), this, [dock] { dock->setFloating (false); });
    menu.exec (at);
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
    menu->addAction (tr ("Mix Sounds"), this, [this]        // F2 : manquait (seulement dans Go to Tab : Cmd+Option+5)
    {
        soundMixDock->show();
        soundMixDock->raise();
        QTimer::singleShot (0, this, [this] { refreshMaschine(); });
    });
    delete busesAction;                              // BUS2a : le menu est refait de temps en temps
    busesAction = menu->addAction (tr ("Effect Buses and Sends"), this, [this] (bool on) { mixer->setShowBuses (on); });
    busesAction->setCheckable (true);
    busesAction->setChecked (state.showBuses);
    auto* patternAction = menu->addAction (tr ("Patterns"), this, [this] { showLeftTab (1); });
    patternAction->setShortcut (QKeySequence ("Ctrl+P"));
    auto* scenesAction = menu->addAction (tr ("Scenes"), this, [this] { showLeftTab (6); });
    scenesAction->setShortcut (QKeySequence ("Ctrl+Shift+S"));
    menu->addAction (tr ("Songs"), this, [this] { showLeftTab (7); });   // F1a (26/12) : manquait (seulement dans Go to Tab : Cmd+Option+7)
    menu->addAction (tr ("Multi Audio"), this, [this]       // lot 2a (08/12) ; raccourci : Go to Tab (Cmd+Option+8)
    {
        multiDock->show();
        multiDock->raise();
        QTimer::singleShot (0, this, [this] { refreshMaschine(); });
    });
    auto* trackerAction = menu->addAction (tr ("Tracker"), this, [this] { showLeftTab (5); });
    trackerAction->setShortcut (QKeySequence ("Ctrl+T"));
    auto* rollAction = menu->addAction (tr ("Piano Roll"), this, [this] { showLeftTab (2); });
    rollAction->setShortcut (QKeySequence ("Ctrl+R"));
    auto* drumsAction = menu->addAction (tr ("Drums"), this, [this] { showLeftTab (8); });   // Drums 1b (oubli de la Drums 1)
    drumsAction->setShortcut (QKeySequence ("Ctrl+Shift+D"));   // libre (Ctrl+D = Duplicate) ; Go to Tab : Cmd+Option+9
    auto* keysAction = menu->addAction (tr ("Keyboard"), this, [this] { showLeftTab (3); });
    keysAction->setShortcut (QKeySequence ("Ctrl+K"));
    auto* soundAction = menu->addAction (tr ("Sound"), this, [this] { showLeftTab (4); });
    soundAction->setShortcut (QKeySequence ("Ctrl+U"));
    auto* liveAction = menu->addAction (tr ("Live Notes"), this, [this] { showLiveNotes(); });   // N1
    liveAction->setShortcut (QKeySequence ("Ctrl+Shift+L"));
    menu->addAction (tr ("Setlist"), this, [this] { showSetlist(); })->setShortcut (QKeySequence ("Ctrl+Shift+E"));   // SL1
    menu->addAction (tr ("Live FX"), this, [this] { showLiveFx(); })->setShortcut (QKeySequence ("Ctrl+Shift+X"));   // PF1
    menu->addAction (tr ("Project Plugins..."), this, [this] { showProjectPlugins(); });   // C4 (choix 1a)
    // Les onglets du haut dans l'ordre : Cmd+Option+1 a 9 (Drums : 9)
    {
        auto* tabs = menu->addMenu (tr ("Go to Tab"));
        const std::vector<std::pair<QDockWidget*, QString>> order {
            { nullptr, tr ("Patterns") }, { rollDock, tr ("Piano Roll") }, { trackerDock, tr ("Tracker") },
            { mixerDock, tr ("Mixer") }, { soundMixDock, tr ("Mix Sounds") }, { sceneDock, tr ("Scenes") },
            { songDock, tr ("Songs") }, { multiDock, tr ("Multi Audio") },
            { drumsDock, tr ("Drums") } };          // Drums 1 : en dernier (Cmd+Option+9) : les autres raccourcis ne bougent pas
        for (size_t k = 0; k < order.size(); ++k)
        {
            QDockWidget* d = order[k].first;
            auto* a = tabs->addAction (order[k].second, this, [this, d]
            {
                if (d == nullptr || d == trackerDock)    // TP1 : la meme place, dans sa vue
                {
                    showLeftTab (d == nullptr ? 1 : 5);
                    toast (d == nullptr ? "PATTERN" : "TRACKER");
                    return;
                }
                d->show();
                d->raise();
                toast (d->windowTitle().toUpper());
            });
            a->setShortcut (QKeySequence (QString ("Ctrl+Alt+%1").arg (k + 1)));
        }
    }
    auto* bankAction = menu->addAction (tr ("Switch Group Bank (A-H / A2-H2)"), this, [this] { switchBank(); });
    bankAction->setShortcut (QKeySequence ("Ctrl+B"));

    auto* namesAction = menu->addAction (tr ("Names Only (no pattern / scene numbers)"), this, [this] (bool on)   // RC4b2c
    {
        PatternBar::namesOnly = on;
        QSettings().setValue ("names/only", on);
        patternBar->refresh (true);
        if (songSceneListRefresh)                    // RC4b2d : Songs, Scenes, Scene Grid
            songSceneListRefresh();
        for (QWidget* v : { (QWidget*) songView, (QWidget*) sceneView, (QWidget*) sceneGrid })
            if (v)
                v->update();
        if (palette)                                 // L2
            palette->refresh();
        refreshCounter (counterRow);
        refreshMaschine();
    });
    if (patternListToggle && padsListToggle)         // L1
    {
        const std::pair<QString, ListToggle*> lists[] { { tr ("Pattern Select as a List"), patternListToggle }, { tr ("Pads as a List"), padsListToggle } };
        for (const auto& [text, button] : lists)
        {
            auto* a = menu->addAction (text, this, [button = button] (bool on) { button->setChecked (on); });
            a->setCheckable (true);
            a->setChecked (button->isChecked());
            connect (button, &QToolButton::toggled, a, &QAction::setChecked);
        }
    }
    if (songView)                                    // F1a
    {
        auto* a = menu->addAction (tr ("Pattern Notes in Songs"), this, [this] (bool on) { songView->setShowNotes (on); });
        a->setCheckable (true);
        a->setChecked (songView->showNotes);
    }
    namesAction->setCheckable (true);
    namesAction->setChecked (PatternBar::namesOnly);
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
        {   // RC4b2 : Ctrl + Option + 1 a 9 (sur Mac, Meta = la touche Ctrl) ; avant : Cmd + Option, deja pris par
            // Go to Tab : les deux s'annulaient. En AZERTY, la rangee du haut donne & é " ' : acceptes aussi
            static const QString azerty = QString::fromUtf8 ("&é\"'(§è!ç");
            a->setShortcuts ({ QKeySequence (Qt::MetaModifier | Qt::AltModifier | Qt::Key (Qt::Key_1 + n)),
                               QKeySequence (Qt::MetaModifier | Qt::AltModifier | Qt::Key (azerty[n].toUpper().unicode())) });
            ++n;
        }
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

// RC4b2b : depuis Qt 6.12 (MacPorts), tabifyDockWidget ne deplace plus un panneau qui est deja un onglet
// ailleurs : il faut d'abord le retirer. Avant, les vues Live et Mix laissaient le Mixer en haut sur le Mac.
void MainWindow::moveTab (QDockWidget* after, QDockWidget* dock)
{
    if (! after || ! dock || after == dock)
        return;
    removeDockWidget (dock);
    tabifyDockWidget (after, dock);
    dock->show();
}

void MainWindow::applyView (const QString& name)
{
    if (kBuiltInViews.contains (name))
    {
        // RC4a3 : vues d'apres les captures du 15/12. Default : Piano Roll, Keyboard et Pads (ou la disposition
        // enregistree par « Save as Default », telle quelle). Live et Mix partent toujours de la vue d'usine :
        // barre PATTERNS / SCENES, Mixer en bas a la place du clavier, Songs (Live) ou Mix Sounds (Mix) en haut
        const bool own = name == "Default" && QSettings().contains ("layout/default");
        restoreState (own ? defaultLayout : factoryLayout, kLayoutVersion);
        placeTracker();
        if (name != "Default")
        {
            patternsToolBar->show();
            moveTab (keysTabDock, mixerDock);            // en bas : Mixer, Keyboard, Sound, Repeat
            moveTab (mixerDock, keysTabDock);
            moveTab (keysTabDock, soundDock);
            moveTab (soundDock, arpDock);
            moveTab (arpDock, notesDock);                // RC4b4
            mixerDock->raise();
            auto* front = name == "Live" ? songDock : soundMixDock;
            front->show();
            front->raise();
            QTimer::singleShot (60, this, [this]         // Mixer assez haut pour ses 4 effets
            {
                const int both = soundMixDock->height() + mixerDock->height();
                auto* area = qobject_cast<QScrollArea*> (mixerDock->widget());
                const int need = (area && area->widget() ? area->widget()->minimumSizeHint().height() : 330) + mixerDock->height() - mixerDock->widget()->height() + 6;
                const int low = std::min (both * 56 / 100, need);
                resizeDocks ({ songDock, mixerDock }, { both - low, low }, Qt::Vertical);
            });
        }
        else if (! own)
        {
            showLeftTab (2);
            keysTabDock->raise();
        }
        QTimer::singleShot (50, this, [this] { fixSeparators(); });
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
    if (! noteGridShown())                           // V6w3 : aussi Tracker, Steps, Track
        return;
    if (cut && ! patternShown() && ! trackerShown() && refuseRollLocked())   // V6w3 : Steps / Track, cadenas ferme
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
    if (! noteGridShown() || clipboard.empty())       // V6w3 : aussi Tracker, Steps, Track
        return;
    if (! patternShown() && ! trackerShown() && refuseRollLocked())   // V6w3 : Steps / Track, cadenas ferme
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
    for (QWidget* v : std::initializer_list<QWidget*> { tracker, stepView, rollTracker })   // V6w3
        if (v)
            v->update();
    statusBar()->showMessage (tr ("%1 note(s) pasted").arg (pasted.size()), 1200);
}

void MainWindow::selectAll()
{
    selectAllIn (SelectIn::Auto);
}

void MainWindow::selectAllIn (SelectIn where)
{
    // V6w3 : avant, seulement Patterns et le Roll : rien dans Tracker, Steps et Track (ils ont
    // pourtant la meme selection que Patterns). Ctrl / Cmd + A : la vue affichee.
    if (where == SelectIn::Auto && padKeysOn())      // V6y10 : un pad clique en dernier : les 16 pads
    {
        pads->selectAll();
        statusBar()->showMessage (tr ("%1 pad(s) selected").arg (16), 1200);
        return;
    }
    if (where == SelectIn::Auto)
        where = rollShown() ? SelectIn::Roll : rollGridShown() ? SelectIn::Sound
              : (patternShown() || trackerShown()) ? SelectIn::Grid : SelectIn::Auto;
    if (where == SelectIn::Auto)
        return;
    if (where == SelectIn::Roll)
    {
        pianoRoll->selectAll();
        lastNoteViewRoll = true;
        return;
    }
    const seq::Pattern p = sequencer.pattern (state.group);
    QList<QPoint> all;
    for (int r = 0; r < p.length; ++r)
        for (int t = 0; t < seq::kTracks; ++t)
            if ((where == SelectIn::Grid || t == state.sound - 1) && ! p.rows[(size_t) r][(size_t) t].empty())
                all.append (QPoint (t, r));
    patternView->setSelection (all);
    lastNoteViewRoll = false;
    lastArea = Area::Pattern;
    for (QWidget* v : std::initializer_list<QWidget*> { tracker, stepView, rollTracker })
        if (v)
            v->update();
    statusBar()->showMessage (tr ("%1 note(s) selected").arg (all.size()), 1200);
}

bool MainWindow::rollGridShown() const
{
    return rollDock && rollDock->isVisible() && rollStack && rollStack->currentIndex() != 0
           && rollStack->currentWidget() && ! rollStack->currentWidget()->visibleRegion().isEmpty();
}

bool MainWindow::noteGridShown() const
{
    return patternShown() || trackerShown() || rollGridShown();
}

bool MainWindow::lengthBoxFocused() const
{
    for (const QWidget* b : { (const QWidget*) lengthBox, (const QWidget*) rollLength, (const QWidget*) trackerLength })
        if (b && (b->hasFocus() || b->isAncestorOf (QApplication::focusWidget())))
            return true;
    return false;
}

QPushButton* MainWindow::makeSelectAllButton (SelectIn where)
{
    auto* b = new QPushButton (tr ("Select All"));
    b->setFocusPolicy (Qt::NoFocus);
    b->setToolTip (tr ("Select all the notes (%1+A)").arg (PatternView::copyKey()));
    connect (b, &QPushButton::clicked, this, [this, where]
    {
        // Piano Roll : Roll ou, en Steps / Track, les notes du son choisi
        selectAllIn (where != SelectIn::Roll ? where : rollStack && rollStack->currentIndex() != 0 ? SelectIn::Sound : SelectIn::Roll);
    });
    return b;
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
        multiChanged();
    refreshSoloLamp();
    if (multiUnmute)                                 // V6i1 : A/M et A/S du Multi
    {
        multiUnmute->setEnabled (std::any_of (state.multi.cbegin(), state.multi.cend(), [] (const session::MultiTrack& t) { return t.mute; }) || state.audioMute);   // AV1
        multiUnsolo->setEnabled (state.multiSolo || state.audioSolo);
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
    for (const auto& m : state.busMute) anyGMute |= m.load();   // BUS1
    anyGMute |= state.audioMute;                     // AV1
    anyGSolo |= state.anyBusSolo() || state.audioSolo;
    syncBuses();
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
    if (drumsView) drumsView->update();              // C2 : M / S des lignes
    // Boutons de groupes (sans toucher au reste de l'affichage du groupe)
    const int bank = state.group >= 8 ? 8 : 0;
    for (int i = 0; i < 8; ++i)
    {
        const int g = bank + i;
        groupButtons[(size_t) i]->setText (groupButtonText (g));
        const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);
        const QString frame = groupChosen.contains (g) ? QString ("3px dashed #fc8c28") : QString ("2px solid %1").arg (css (c));
        if (groupEmpty (g))                          // Drums 1a (E1c) : groupe vide : gris transparent
            groupButtons[(size_t) i]->setStyleSheet (QString ("QPushButton { color: rgba(150,150,160,0.5); border: %1; background: transparent; font-size: 16px; font-weight: bold; }"
                                                              "QPushButton:checked { color: #eee; background: rgba(150,150,160,0.35); }")
                                                         .arg (groupChosen.contains (g) ? frame : QString ("2px solid rgba(150,150,160,0.22)")));
        else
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
    for (const auto& s : state.busSolo)              // BUS1
        sig += s ? '1' : '0';
    sig += state.audioSolo ? '1' : '0';              // AV1
    return sig;
}

void MainWindow::refreshSoloLamp()
{
    if (! soloLamp)
        return;
    const bool pads = state.anyPadSolo(), multi = state.multiSolo, bus = state.anyBusSolo();   // BUS1
    const QString where = bus && (pads || multi) ? tr ("SOLO Bus + ...") : bus ? tr ("SOLO Bus")
                        : pads && multi ? tr ("SOLO Pads + Multi") : pads ? tr ("SOLO Pads") : multi ? tr ("SOLO Multi") : tr ("SOLO");
    soloLamp->setText (where);
    soloLamp->setEnabled (pads || multi || bus);
    soloLamp->setStyleSheet (pads || multi || bus ? "QPushButton#soloLamp { background: #e8c040; color: #111; font-weight: bold; padding: 0 8px; }"
                                           : "QPushButton#soloLamp { color: #55555e; padding: 0 8px; }");
    soloLamp->setToolTip (pads || multi || bus ? tr ("Something is solo (%1). Click to clear every solo: pads, Multi Audio and effect buses.").arg (where.mid (5))
                                        : tr ("Lights up when a group, a sound or a Multi Audio track is solo"));
}

void MainWindow::clearAllSolos()
{
    for (auto& s : state.groupSolo) s = false;
    for (auto& s : state.soundSolo) s = false;
    for (session::MultiTrack& t : state.multi) t.solo = false;
    for (auto& s : state.busSolo) s = false;         // BUS1
    state.audioSolo = false;                         // AV1
    refreshMuteSolo();
    statusBar()->showMessage (tr ("Every solo cleared (pads and Multi Audio)"), 2500);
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
    unmute->setToolTip (groups ? tr ("A/M: turn every muted group (and effect bus) back on (blue = something is muted)")
                               : tr ("A/M: turn every muted sound of this group back on (blue = something is muted)"));
    unsolo->setToolTip (groups ? tr ("A/S: clear the solo of every group (and effect bus) (yellow = something is solo)")
                               : tr ("A/S: clear the solo of every sound of this group (yellow = something is solo)"));
    connect (unmute, &QPushButton::clicked, this, [this, groups]
    {
        for (int i = 0; i < (groups ? kGroups : 16); ++i)
            (groups ? state.groupMute[(size_t) i] : state.soundMute[(size_t) (state.group * 16 + i)]) = false;
        if (groups)                                  // BUS1 : les bus aussi
            for (auto& m : state.busMute) m = false;
        if (groups)
            state.audioMute = false;                 // AV1
        refreshMuteSolo();
    });
    connect (unsolo, &QPushButton::clicked, this, [this, groups]
    {
        for (int i = 0; i < (groups ? kGroups : 16); ++i)
            (groups ? state.groupSolo[(size_t) i] : state.soundSolo[(size_t) (state.group * 16 + i)]) = false;
        if (groups)
            for (auto& s : state.busSolo) s = false;
        if (groups)
            state.audioSolo = false;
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

// ------------------------------------------------------------------------------- samples des pads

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

// ------------------------------------------------------------------------------- piano roll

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
    const GenerateSettings s = lastGenerate ? *lastGenerate : GenerateDialog::defaults (state.sound, state.groupKey[(size_t) state.group]);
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
    return shown (drumsView) ? 8 : shown (songView) ? 7 : shown (sceneView) || shown (sceneGrid) ? 6 : shown (tracker) ? 5 : shown (pianoRoll) || shown (stepView) || shown (rollTracker) ? 2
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
        toast (QStringList { "MIXER", "PATTERN", "PIANO ROLL", "KEYBOARD", "SOUND", "TRACKER", "SCENES", "SONG", "DRUMS" }.value (back));
        return;
    }
    if (now != index)
        viewBefore = now;
    showLeftTab (index);
    toast (name);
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

// ------------------------------------------------------------ lot 4 (08/12) : mode STEP de la Maschine
// Comme le pilote : les 16 pads = 16 pas du son choisi (pads 13-16 = pas 1-4, en haut), < > = page,
// SELECT + pad = choisir le son, Shift + pad 1-4 = Undo / Redo, Shift + pad 5-16 = choisir le son.
// Cadenas du Piano Roll ouvert : un pad ajoute / enleve le pas ; ferme : on ecoute seulement.

// ------------------------------------------------------------ lot 6 (09/12) : notes des pads
// ------------------------------------------------------------ lot 6b (09/12) : tonalite par groupe, LINK
// La tonalite affichee (keySettings.root / scale, state.octave) est celle du groupe choisi ; la changer
// la change aussi dans tous les groupes lies (si le groupe choisi est lie), comme le pilote.

// ------------------------------------------------------------------------------- onglet Sound

// ------------------------------------------------------------------------------- pads : mode KEYBOARD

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
    auto* text = new QLabel (tr ("<p align='center'><b>Fuzzy John DAW Pulses</b><br>Version %1 &middot; %2<br>%3</p>"
                                 "<p align='center'>Fuzzy Turtle Software<br>Free software, GPLv3 license</p>"
                                 "<p align='center' style='color:#8a8a92'>Qt %4 &middot; JUCE engine &middot; Maschine MK3 / Maschine+<br>Stretch and Tune: Signalsmith Stretch, MIT license</p>")
                                 .arg (appVersion(), appVersionName(), appVersionDate(), qVersion()));
    text->setObjectName ("aboutText");
    text->setTextInteractionFlags (Qt::TextSelectableByMouse);   // a copier dans un message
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

// ------------------------------------------------------------ copier / deplacer sons et groupes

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

// ------------------------------------------------------------ vue TRACKER

// ------------------------------------------------------------ vue SCENES

// ------------------------------------------------------------ groupe entier : exporter / importer

// ------------------------------------------------------------ gestionnaire de patterns (groupe choisi)

// ------------------------------------------------------------ liste des scenes (vue Scenes > List)

// ------------------------------------------------------------ accords User (mode Chords)

// ------------------------------------------------------------ vue Song (morceau)

// ------------------------------------------------------------ Maschine en mode ARRANGER (vue Song)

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
        "<tr><td><b>%1+Shift+L</b></td><td>Live Notes</td></tr>"
        "<tr><td><b>%1+Shift+E</b></td><td>Setlist</td></tr>"
        "<tr><td><b>%1+Shift+X</b></td><td>Live FX</td></tr>"
        "<tr><td><b>F12</b></td><td>Display diagnostics</td></tr>"
        "<tr><td><b>W / X (Z / X)</b></td><td>Octave - / + (PC keys)</td></tr>"
        "<tr><td><b>C / V</b></td><td>Velocity - / + (PC keys)</td></tr>"
        "<tr><td><b>Enter</b></td><td>Edit a cell (Pattern, Tracker)</td></tr>"
        "<tr><td><b>Del</b></td><td>Erase the selection</td></tr>"
        "<tr><td><b>%1 + wheel</b></td><td>Zoom (Song) / value (Tracker) / volume (Mixer) / tempo / swing</td></tr>"
        "<tr><td><b>%2</b></td><td>Views: Default, Live, Mix</td></tr>"
        "<tr><td><b>%3</b></td><td>Go to a tab</td></tr>"
        "</table>").arg (mod, mod == "Cmd" ? "Ctrl+Option+1 / 2 / 3" : "Meta+Alt+1 / 2 / 3", mod == "Cmd" ? "Cmd+Option+1 to 9" : "Ctrl+Alt+1 to 9"));
    box.exec();
}

// ------------------------------------------------------------ Song : blocs choisis, clavier, couleurs

// ------------------------------------------------------------ colonne des groupes (a gauche)

// ------------------------------------------------------------ Scene Grid (facon Maschine)

void MainWindow::stopPressed()
{
    // Double Stop : deux appuis en moins de 1,5 s
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool doubleStop = now - lastStopMs < 1500;
    lastStopMs = doubleStop ? 0 : now;
    stopKeptLoops();                                 // V6y11 : boucles gardees du projet d'avant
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

// V6y11 : un projet s'ouvre (ou New) : avant, les boucles continuaient sans pad pour les arreter
void MainWindow::loopsBeforeProject()
{
    if (! maschine || ! pads)                        // projet du demarrage : rien ne joue encore
        return;
    if (! keepLoopsOnOpen())
    {
        stopSpLoops();
        cutAllSounds();
        return;
    }
    const size_t before = keptLoops.size();
    for (auto it = spKeys.cbegin(); it != spKeys.cend(); ++it)   // notes du clavier en boucle
    {
        keptLoops.push_back ({ it->sound, it->sent, it->group });
        if (keyboardView)
            keyboardView->setActive (it.key() % 128, false);
    }
    spKeys.clear();
    for (int i = 0; i < session::kGroups * 16; ++i)
        if (state.spLatched[(size_t) i].exchange (false))
        {
            keptLoops.push_back ({ i % 16 + 1, state.spNote[(size_t) i], i / 16 });
            for (int j = 0; j < session::kGroups * 16; ++j)   // et ses sons lies
                if (session::State::hasBit (state.linkMask[(size_t) i], j))
                    keptLoops.push_back ({ j % 16 + 1, -1, j / 16 });
        }
    refreshSpLoops();
    if (keptLoops.size() > before)
        toast ("LOOP KEPT: STOP OR PANIC = CUT");
}

void MainWindow::stopKeptLoops()
{
    for (const KeptLoop& k : keptLoops)
        k.note < 0 ? engine->cut (k.sound, k.group) : engine->noteOff (k.sound, k.note, k.group);
    keptLoops.clear();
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
    if (keyboardView)
        keyboardView->clearActive();                 // RC3b : Stop : aucune touche ne reste allumee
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

// V6y9 : mode de boucle des sons du groupe affiche : 'L' Loop, 'P' Loop SP (rien en mode Chords)
std::array<char, 16> MainWindow::padLoopKinds() const
{
    std::array<char, 16> k {};
    if (padChords)
        return k;
    for (int p = 1; p <= 16; ++p)
    {
        const int m = state.mode (state.group, p);
        k[(size_t) p - 1] = m == session::State::Loop ? 'L' : m == session::State::LoopSP ? 'P' : 0;
    }
    return k;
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
    pads->setLoops (padLoopKinds());                 // V6y9 : un changement de mode passe par ici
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
    playPickedBlock();                               // E1 : vue Song, PLAY SONG eteint
    if (! nothingToPlay())
        return false;
    toast ("SELECT SOMETHING TO PLAY");               // ecran de la Maschine
    statusBar()->showMessage (tr ("Select something to play (pattern, scene or song)"), 4000);
    return true;
}

int MainWindow::playheadFps()
{
    const int fps = QSettings().value ("view/playheadFps", 30).toInt();
    return fps == 60 || fps == 15 ? fps : 30;
}

void MainWindow::setPlayheadFps (int fps)
{
    fps = fps == 60 || fps == 15 ? fps : 30;
    QSettings().setValue ("view/playheadFps", fps);
    playFrame.setInterval (1000 / fps);
}

double MainWindow::playPos() const
{
    // A2 : la derniere ligne recue + le temps ecoule depuis, en lignes (jamais la ligne suivante : elle arrive par le transport)
    if (! transport->playing() || rowLocal < 0)
        return -1;
    const double rowSec = std::max (1e-3, transport->rowSeconds());
    return rowLocal + std::clamp (rowClock.elapsed() / 1000.0 / rowSec, 0.0, 0.999);
}

void MainWindow::playFrameTick()
{
    // A2 : ~60 fois par seconde en lecture : la barre fine du Piano Roll et de Drums (vue visible seulement) ;
    // FOLLOW : pages tournees 30 ms en avance (Drums : la mesure ; Piano Roll zoome : la page, choix 1a)
    const double pos = playPos();
    if (pos >= 0)
        playFrameAt (pos);
}

void MainWindow::playFrameAt (double pos)
{
    const int len = std::max (1, sequencer.patternLength (state.group));
    const double lead = kPageLeadSeconds / std::max (1e-3, transport->rowSeconds());
    const double ahead = std::fmod (pos + lead, (double) len);
    if (drumsView && ! drumsView->visibleRegion().isEmpty())
    {
        if (viewFollow)
        {
            drumsFollow ((int) ahead);
        }
        drumsView->setPlayPos (pos);
    }
    if (pianoRoll && ! pianoRoll->visibleRegion().isEmpty())
    {
        const int vis = pianoRoll->visibleRows();
        if (viewFollow && vis < len)
        {
            const int page = std::min ((int) ahead / vis * vis, len - vis);
            if (page != pianoRoll->scrollX())
                pianoRoll->setScrollX (page);
        }
        pianoRoll->setPlayPos (pos);
    }
}

void MainWindow::restartPressed()
{
    if (sequencer.songMode() && ! sequencer.song().empty())
    {                                                // Song : le curseur revient au debut
        int la = -1, lb = -1;                        // A1 : Loop allume et zone de boucle : son debut
        sequencer.songLoopRange (la, lb);
        if (sequencer.songLoop() && la >= 0 && lb >= la && lb < (int) sequencer.song().size())
            sequencer.songStartFrom (la);
        else
            sequencer.songSeekRow (0);
    }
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
            moveTab (target, moved);                 // RC4b2b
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

// --- MIDI (Settings > MIDI) --------------------------------------------------------------
// Le moteur ouvre les ports MIDI ; il renvoie les notes et les controles (CC) recus.
// Notes : jouent les pads (C1 = pad 1) ou le clavier (son choisi), comme la Maschine.
// MIDI Learn : un controle (CC ou note) est relie a une commande de l'app.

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
    const int meter = sequencer.patternMeter (g), steps = seq::kMeters[(size_t) meter].steps;   // Song 3 : la signature du pattern
    const int beat = seq::beatOf (meter, localRow % steps);
    int first = localRow % steps;                    // le 1er pas de ce temps
    while (first > 0 && seq::beatOf (meter, first - 1) == beat)
        --first;
    toast (QString ("CURSOR %1.%2.%3").arg (localRow / steps + 1).arg (beat + 1).arg (localRow % steps - first + 1));
}

void MainWindow::backToPatternCursor()
{
    // Patterns (pas la Song) : apres Stop, Play repart du curseur du Piano Roll
    if (patternCursor > 0 && ! sequencer.songMode())
        transport->jumpTo (sequencer.alignRow (state.group, 0, std::min (patternCursor, std::max (0, sequencer.pattern (state.group).length - 1))));
}
