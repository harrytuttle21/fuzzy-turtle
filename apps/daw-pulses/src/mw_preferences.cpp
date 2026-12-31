// Fuzzy John DAW Pulses — fenetre principale : Preferences (General, Layout, Colors, Keys, MIDI, Hardware, Plugins), theme, MIDI.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"
#include "plugin_tester.h"

void MainWindow::openSettings (int page)
{
    // Settings : General, Audio, Layout, Colors, Keys (puis MIDI et Hardware a venir)
    SettingsDialog dialog (*engine, this);
    dialog.outputName = [this] (int pair) { return outputName (pair); };   // E3
    dialog.clickOutChosen = [this] (int pair) { setOutput (3, 0, pair); };
    dialog.diskChosen = [this] (bool) { applyDiskStream(); };   // D1
    dialog.isPlaying = [this] { return transport->playing(); };  // D3
    dialog.convertAsked = [this, &dialog] { openConvert (&dialog); };
    connect (transport, &Transport::playingChanged, &dialog, [&dialog] { dialog.refreshDisk(); });
    dialog.refreshDisk();
    dialog.refresh();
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
    dialog.openToFit();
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
    form->setFieldGrowthPolicy (QFormLayout::ExpandingFieldsGrow);   // 23/12 : Mac : les dossiers prennent la largeur (avant : coupes)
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
    folderRow (tr ("Kits Folder"), "general/kitsDir", folderShown (QDir::homePath() + "/Music/Fuzzy Kits"));   // Drums 3
    folderRow (tr ("Drum Patterns Folder"), "general/drumsDir", folderShown (QDir::homePath() + "/Music/Fuzzy Drums"));
    folderRow (tr ("Groups Folder"), "general/groupsDir", tr ("Last folder used"));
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
    // A2 (Settings > General, 20/12 16 h) : fluidite de la ligne verticale de lecture (Piano Roll, Drums)
    auto* fps = new QComboBox;
    fps->setObjectName ("playheadFps");
    fps->setMinimumWidth (200);
    fps->addItem (tr ("Smooth (60 images/s)"), 60);
    fps->addItem (tr ("Normal (30 images/s)"), 30);
    fps->addItem (tr ("Light (15 images/s)"), 15);
    fps->setCurrentIndex (fps->findData (playheadFps()));
    fps->setToolTip (tr ("How often the thin playhead line of the Piano Roll and Drums moves during playback.\n"
                         "Smooth looks best, Light uses the least computer power."));
    connect (fps, &QComboBox::activated, page, [this, fps] { setPlayheadFps (fps->currentData().toInt()); });
    form->addRow (tr ("Playhead line"), fps);
    // A2b : Mute / Solo des groupes et des sons quand on change de projet
    auto* muteSolo = new QComboBox;
    muteSolo->setObjectName ("muteSoloRule");
    muteSolo->setMinimumWidth (200);
    muteSolo->addItem (tr ("Reset"), "reset");
    muteSolo->addItem (tr ("Keep"), "keep");
    muteSolo->addItem (tr ("Save with the project"), "save");
    muteSolo->setCurrentIndex (std::max (0, muteSolo->findData (muteSoloRule())));
    muteSolo->setToolTip (tr ("Mute and Solo of the groups and sounds when you open or create a project.\n"
                              "Reset: all off. Keep: they stay as they are. Save with the project: each project keeps its own\n"
                              "(saved with it; a project saved without them opens with all off)."));
    connect (muteSolo, &QComboBox::activated, page, [muteSolo] { QSettings().setValue ("project/muteSolo", muteSolo->currentData().toString()); });
    form->addRow (tr ("Mute / Solo when changing project"), muteSolo);
    // A2b : octave des touches de l'ordinateur (keyswitches de Kontakt pendant que la Maschine joue ailleurs...)
    auto* keysOct = new QComboBox;
    keysOct->setObjectName ("pcOctaveSeparate");
    keysOct->setMinimumWidth (200);
    keysOct->addItem (tr ("Linked to the Maschine"), false);
    keysOct->addItem (tr ("Separate"), true);
    keysOct->setCurrentIndex (pcOctaveSeparate ? 1 : 0);
    keysOct->setToolTip (tr ("Octave of the computer keys (W / X, QWERTY: Z / X).\n"
                             "Linked: one octave for the computer keys, the Maschine and the Keyboard tab.\n"
                             "Separate: the computer keys keep their own octave, for each group (saved with the project)."));
    connect (keysOct, &QComboBox::activated, page, [this, keysOct] { setPcOctaveSeparate (keysOct->currentData().toBool()); });
    form->addRow (tr ("Computer keys octave"), keysOct);
    // C3 : accords de l'ordinateur a part (CHORDS sur la Maschine, des notes seules au clavier...)
    auto* keysChords = new QComboBox;
    keysChords->setObjectName ("pcChordsSeparate");
    keysChords->setMinimumWidth (200);
    keysChords->addItem (tr ("Linked to the Maschine"), false);
    keysChords->addItem (tr ("Separate"), true);
    keysChords->setCurrentIndex (pcChordsSeparate ? 1 : 0);
    keysChords->setToolTip (tr ("Chords of the computer keys (Chords menu of the Keyboard tab).\n"
                                "Linked: the same chords for the computer keys and the pads (CHORDS on the Maschine).\n"
                                "Separate: the computer keys, the screen keyboard and a MIDI keyboard have their own chords,\n"
                                "for each group (saved with the project). Root and Scale stay the same for all."));
    connect (keysChords, &QComboBox::activated, page, [this, keysChords] { setPcChordsSeparate (keysChords->currentData().toBool()); });
    form->addRow (tr ("Computer keys chords"), keysChords);
    // Vue Scenes par defaut
    auto* scenes = new QComboBox;
    scenes->addItems ({ tr ("Grid (Maschine style)"), tr ("Advanced View (table)") });
    scenes->setCurrentIndex (QSettings().value ("scenes/alternative", false).toBool() ? 1 : 0);
    connect (scenes, &QComboBox::activated, page, [this, scenes]
    {
        QSettings().setValue ("scenes/alternative", scenes->currentIndex() == 1);
        if (sceneAltBtn)
            sceneAltBtn->setChecked (scenes->currentIndex() == 1);
    });
    form->addRow (tr ("Scenes view"), scenes);
    // RC4b4 : ou le bouton NOTES de la Maschine montre la fiche et le memo
    auto* notesOn = new QComboBox;
    notesOn->setObjectName ("notesShowOn");
    notesOn->addItems ({ tr ("Maschine"), tr ("App"), tr ("Maschine and app") });
    notesOn->setCurrentIndex (notesShowOn());
    notesOn->setMinimumWidth (notesOn->sizeHint().width());
    connect (notesOn, &QComboBox::activated, page, [notesOn] { QSettings().setValue ("notes/showOn", notesOn->currentIndex()); });
    form->addRow (tr ("Show notes on"), notesOn);
    // RC5e : la vue de l'ordinateur suit les modes de la Maschine (Shift + ARRANGER change aussi ce reglage)
    auto* follows = viewFollowsCombo = new QComboBox;
    follows->setObjectName ("viewFollowsMaschine");
    follows->addItems ({ tr ("Yes"), tr ("No") });
    follows->setCurrentIndex (viewFollowsMaschine() ? 0 : 1);
    follows->setMinimumWidth (follows->sizeHint().width());
    follows->setToolTip (tr ("No: PATTERN, SCENE, MIXER, TRACKER, ARRANGER and the jog wheel change the Maschine screens only;\n"
                             "the computer keeps its view (Shift + ARRANGER switches this setting)"));
    connect (follows, &QComboBox::activated, page, [this] (int i) { setViewFollowsMaschine (i == 0); });
    connect (follows, &QObject::destroyed, this, [this] { viewFollowsCombo = nullptr; });
    form->addRow (tr ("Computer view follows the Maschine"), follows);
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
    form->addRow (tr ("Computer keys play"), makePcModeBox());   // RC4b2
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
        QComboBox, QSpinBox, QDoubleSpinBox { background: #22222a; border: 1px solid #34343e; border-radius: 6px; padding: 4px 8px; }
        QLineEdit, QPlainTextEdit, QTextEdit { background: #15151a; border: 1px solid #4a4a56; border-radius: 4px;
                                               selection-background-color: #f5c9a0; selection-color: #111; }
        QLineEdit { padding: 2px 5px; }
        QLineEdit:focus, QPlainTextEdit:focus { border-color: %1; }
        QLineEdit:disabled, QPlainTextEdit:disabled { color: #66666e; border-color: #2c2c36; }
        QAbstractItemView QLineEdit { padding: 0; border-radius: 0; }
        QScrollBar:horizontal { background: #15151a; height: 12px; margin: 0; border: none; }
        QScrollBar:vertical { background: #15151a; width: 12px; margin: 0; border: none; }
        QScrollBar::handle { background: #3a3a46; border-radius: 5px; min-width: 24px; min-height: 24px; }
        QScrollBar::handle:hover { background: #50505e; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: none; }
        QSpinBox, QDoubleSpinBox { padding-right: 22px; }
        QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 20px; border: none; background: #30303a; }
        QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; border-top-right-radius: 6px; border-bottom: 1px solid #22222a; }
        QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; border-bottom-right-radius: 6px; }
        QSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover { background: #44444f; }
        QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(:/arrow_up.png); width: 10px; height: 6px; }
        QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(:/arrow_down.png); width: 10px; height: 6px; }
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
    midiPadsMode = s.value ("midi/notes", "pads").toString() != "keys";
    midiDrumKeys = s.value ("midi/notes").toString() == "drums";
    midiPadBase = s.value ("midi/padBase", 36).toInt();
    midiChannel = s.value ("midi/channel", 0).toInt();
    applyGroupMidi();                                // canaux des groupes : reglage general, ou celui du projet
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
                     s.value ("midi/startStop", true).toBool(), s.value ("midi/thru", false).toBool(), s.value ("midi/noEcho", false).toBool());
    engine->setTransport (transport->playing(), bpmBox->value());
    midiSetupSent = true;
}

void MainWindow::reopenMidi()
{
    // RC3 : un appareil choisi (entree ou sortie) est allume ou rebranche apres coup : le moteur le voit dans
    // sa liste mais ne l'a pas ouvert. On redemande, au plus toutes les 3 s (port pris par un autre logiciel)
    if (! midiSetupSent)
        return;
    const MidiState& m = engine->midiState();
    const QStringList open = m.input.split ('\n', Qt::SkipEmptyParts);
    const QStringList openOut = m.output.split ('\n', Qt::SkipEmptyParts);
    bool missing = false;
    for (const QString& out : QSettings().value ("midi/out").toString().split ('\n', Qt::SkipEmptyParts))   // 31/12 : plusieurs sorties
        missing |= ! openOut.contains (out) && m.outputs.contains (out);
    for (const QString& in : QSettings().value ("midi/in").toString().split ('\n', Qt::SkipEmptyParts))
        missing |= ! open.contains (in) && m.inputs.contains (in);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (! missing || now - midiReopened < 3000)
        return;
    midiReopened = now;
    sendMidiSetup();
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

void MainWindow::onMidiNote (int channel, int note, int velocity, const QString& from)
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
    const int pad = midiPadsMode ? midiPadOf (note, down) : 0;
    // RC3 : « No echo » : une note venue du port de sortie (MC-101 branchee dans les deux sens, en USB ou par
    // une carte son) ne lui est pas renvoyee : l'appareil l'a deja jouee. Au choix, car sur les prises MIDI
    // d'une carte son, l'entree et la sortie peuvent etre deux appareils differents
    std::optional<EngineLink::NoMidiOut> noReturn;
    const QStringList outs = engine->midiState().output.split ('\n', Qt::SkipEmptyParts);
    if (! from.isEmpty() && outs.contains (from) && QSettings().value ("midi/noEcho", false).toBool())
    {
        const QString skip = outs.size() > 1 ? from : QString();   // 31/12 : les autres sorties la recoivent
        if (midiPadsMode && pad >= 1 && pad <= 16)
            noReturn.emplace (down ? state.group : padGroup[(size_t) pad], pad, skip);
        else if (! midiPadsMode)
        {
            const LiveNote live = ! down && liveNotes.contains (note) ? liveNotes.value (note) : LiveNote { state.sound, note, state.group };
            noReturn.emplace (live.group, live.sound, skip);
        }
    }
    if (midiPadsMode)                                // pads : comme les pads de la Maschine
    {
        if (pad < 1 || pad > 16)
            return;
        playPad (pad, std::max (1, velocity), down);
        loopDialogPad (pad, down);
        pads->flash (pad, down);
        if (down && ! padKeyboard && ! arpPageOpen())   // V6s1d : page ARP / STEPS : le son choisi reste
            selectSound (pad);
    }
    else
    {
        // V6s1b : son avec Arp : la note va a son arpege, comme le clavier de l'ecran (playKey) ;
        // la fin de note suit meme si l'Arp a ete eteint entre-temps. Loop SP : jamais d'Arp (comme le pilote)
        const bool arp = (down && noteRepeat->arpOn (currentSoundIndex()) && ! state.latchedMode (state.group, state.sound))
                         || (! down && arpKeys.contains (note));
        const bool chords = pcChordsSeparate && (down ? pcChordKeys.chordMode != 0 : keyChords.contains (note));   // C3 (choix 3a) : Linked : des notes, comme avant
        if (arp || chords)
            playKey (note, std::max (1, velocity), down, chords);
        else
            playNote (note, std::max (1, velocity), down);   // RC3b : elle allume / eteint aussi la touche (Loop SP : allumee tant que la boucle tourne)
        if (keyboardView && (arp || chords))
            keyboardView->setActive (note, down);
    }
    if (maschine)
        maschine->updateLights();
}

int MainWindow::midiPadOf (int note, bool down)
{
    if (! midiDrumKeys)
        return note - midiPadBase + 1;
    if (! down)                                      // le pad joue par cette note, meme si le groupe ou le kit a change
        return midiDrumDown.take (note);
    int pad = 0;
    for (int p = 1; p <= 16 && pad == 0; ++p)        // la note que ce pad envoie
        if (engine->drumNote (state.group, p) == note)
            pad = p;
    if (const int role = drumfile::roleOfNote (note); pad == 0 && role > 0)   // une note voisine (35 : Kick)
        pad = drumsPadOf (role);
    if (pad > 0)
        midiDrumDown[note] = pad;
    return pad;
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

namespace
{
// RC3b : menu qui reste ouvert quand on coche
class CheckMenu : public QMenu
{
public:
    using QMenu::QMenu;

protected:
    void mouseReleaseEvent (QMouseEvent* e) override
    {
        if (QAction* a = actionAt (e->pos()); a && a->isCheckable())
            a->trigger();
        else
            QMenu::mouseReleaseEvent (e);
    }
    void keyPressEvent (QKeyEvent* e) override
    {
        const bool toggle = e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter;
        if (toggle && activeAction() && activeAction()->isCheckable())
            activeAction()->trigger();
        else
            QMenu::keyPressEvent (e);
    }
};

// RC3b : ressemble aux autres listes deroulantes, mais chaque ligne a sa case. Ferme, il montre les noms coches
class CheckListBox : public QComboBox
{
public:
    CheckListBox() { menu = new CheckMenu (this); }
    std::function<void()> changed;                   // une case a ete cochee / decochee a la main

    void setItems (const QStringList& names, const QStringList& labels, const QStringList& checked)
    {
        QStringList now;
        for (auto* a : menu->actions())
            now << a->data().toString();
        if (now != names)
        {
            menu->clear();
            for (const QString& name : names)
            {
                auto* a = menu->addAction (QString());
                a->setData (name);
                a->setCheckable (true);
                QObject::connect (a, &QAction::triggered, this, [this]
                {
                    refresh();
                    if (changed)
                        changed();
                });
            }
        }
        const auto actions = menu->actions();
        for (int i = 0; i < actions.size(); ++i)
        {
            actions[i]->setText (QString (labels[i]).replace ("&", "&&"));
            actions[i]->setChecked (checked.contains (names[i]));
        }
        refresh();
    }
    QStringList checkedItems() const
    {
        QStringList out;
        for (auto* a : menu->actions())
            if (a->isChecked())
                out << a->data().toString();
        return out;
    }
    QString shownText() const
    {
        const QStringList on = checkedItems();
        return on.isEmpty() ? QCoreApplication::translate ("MainWindow", "None") : on.join (", ");
    }
    void showPopup() override
    {
        menu->setMinimumWidth (width());
        menu->popup (mapToGlobal (QPoint (0, height())));
    }
    void hidePopup() override { menu->close(); }
    CheckMenu* menu = nullptr;

protected:
    void paintEvent (QPaintEvent*) override
    {
        QStylePainter p (this);
        QStyleOptionComboBox o;
        initStyleOption (&o);
        p.drawComplexControl (QStyle::CC_ComboBox, o);
        const int room = style()->subControlRect (QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxEditField, this).width() - 6;
        o.currentText = fontMetrics().elidedText (shownText(), Qt::ElideRight, room);
        p.drawControl (QStyle::CE_ComboBoxLabel, o);
    }

private:
    void refresh()
    {
        setToolTip (checkedItems().join ("\n"));
        update();
    }
};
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
    // RC3 : plusieurs entrees a la fois : une case par appareil (reglage « midi/in » : un nom par ligne)
    auto* in = new CheckListBox;                     // RC3b : menu deroulant a cases
    in->setObjectName ("midiInputs");
    // 31/12 : plusieurs sorties aussi (« midi/out » : un nom par ligne) : un synthe et le VJing Player en meme temps
    auto* out = new CheckListBox;
    out->setObjectName ("midiOutputs");
    out->setToolTip (tr ("Several outputs at once: every group is sent to all of them. Give each instrument its own MIDI channel."));
    auto fillPorts = [this, in, out]
    {
        const MidiState& m = engine->midiState();
        for (auto [box, list, key] : { std::tuple { in, m.inputs, "midi/in" }, std::tuple { out, m.outputs, "midi/out" } })
        {
            const QStringList want = QSettings().value (key).toString().split ('\n', Qt::SkipEmptyParts);
            QStringList items = list;
            for (const QString& w : want)
                if (! items.contains (w))
                    items << w;                      // appareil debranche : garde sa case
            QStringList labels;
            for (const QString& name : items)
                labels << (list.contains (name) ? name : tr ("%1 (not connected)").arg (name));
            box->setItems (items, labels, want);
        }
    };
    fillPorts();
    auto sendLater = [this] { sendMidiSetup(); };
    for (auto [box, key] : { std::pair { in, "midi/in" }, std::pair { out, "midi/out" } })
        box->changed = [box, key, sendLater]
        {
            QSettings().setValue (key, box->checkedItems().join ('\n'));
            sendLater();
        };
    form->addRow (tr ("Inputs"), in);
    form->addRow (tr ("Outputs"), out);

    auto* notes = new QComboBox;
    notes->addItems ({ tr ("Play the pads (like the Maschine)"), tr ("Play the selected sound (keyboard)"),
                       tr ("Play the drums (kick 36, snare 38...)") });
    notes->setItemData (2, tr ("Each General MIDI drum note plays the pad that has this role in the chosen group: for the pads of an MC-101"), Qt::ToolTipRole);
    notes->setCurrentIndex (midiDrumKeys ? 2 : midiPadsMode ? 0 : 1);
    auto* base = new QSpinBox;
    base->setRange (0, 112);
    base->setValue (midiPadBase);
    auto baseText = [base] { base->setSuffix (QString ("  (%1 = pad 1)").arg (session::noteName (base->value()))); };
    baseText();
    connect (notes, &QComboBox::activated, page, [this, notes, base]
    {
        midiPadsMode = notes->currentIndex() != 1;
        midiDrumKeys = notes->currentIndex() == 2;
        QSettings().setValue ("midi/notes", midiDrumKeys ? "drums" : midiPadsMode ? "pads" : "keys");
        base->setEnabled (midiPadsMode && ! midiDrumKeys);
    });
    base->setEnabled (midiPadsMode && ! midiDrumKeys);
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
    auto* noEcho = new QCheckBox (tr ("No echo (to the port a note comes from)"));
    noEcho->setObjectName ("midiNoEcho");
    noEcho->setToolTip (tr ("For an instrument connected both ways: the notes you play on it are not sent back to it.\n"
                            "Leave it off if another instrument is plugged into the same MIDI interface."));
    noEcho->setChecked (QSettings().value ("midi/noEcho", false).toBool());
    connect (noEcho, &QCheckBox::toggled, page, [sendLater] (bool on) { QSettings().setValue ("midi/noEcho", on); sendLater(); });
    form2->addRow (QString(), noEcho);
    auto* muteOut = new QCheckBox (tr ("MUTE also stops external synths"));   // Mute general : 2a (depart), 2b si decoche
    muteOut->setObjectName ("midiMuteAll");
    muteOut->setToolTip (tr ("MUTE, next to PANIC: their sound does not go through this app, so their notes are stopped,\n"
                             "and no new note is sent until you turn the sound back on. The clock goes on.\n"
                             "Off: they keep playing while everything else is muted."));
    muteOut->setChecked (QSettings().value ("midi/muteAll", true).toBool());
    connect (muteOut, &QCheckBox::toggled, page, [this] (bool on) { QSettings().setValue ("midi/muteAll", on); syncAllMute(); });
    form2->addRow (QString(), muteOut);
    auto* activity = new QLabel;
    activity->setObjectName ("hint");
    auto showActivity = [this, activity]
    {
        const MidiState& m = engine->midiState();
        // RC2 : toujours deux lignes (avant : l'horloge apparaissait et disparaissait au bout de la ligne)
        activity->setText (tr ("Received %1, sent %2").arg (m.inCount).arg (m.outCount) + "\n"
                           + (m.clockBpm > 0 ? tr ("Clock received: %1 BPM").arg (m.clockBpm, 0, 'f', 1) : tr ("No clock received")));
    };
    showActivity();
    connect (engine, &EngineLink::midiStateChanged, page, [fillPorts, showActivity] { fillPorts(); showActivity(); });
    form2->addRow (tr ("Activity"), activity);
    // RC2 : largeurs fixes : sur le Mac, les champs suivaient la longueur du texte « Activity » (et des noms de
    // ports) et toute la page bougeait sans arret. Mesurees une fois, quand le style de la fenetre est pose.
    for (auto* f : { form, form2 })
    {
        f->setFormAlignment (Qt::AlignLeft | Qt::AlignTop);
        f->setFieldGrowthPolicy (QFormLayout::FieldsStayAtSizeHint);
    }
    const auto fix = [in, out, notes, base, channel, clock, activity]
    {
        const int w = std::max ({ 220, notes->sizeHint().width(), clock->sizeHint().width() });
        for (QWidget* f : std::initializer_list<QWidget*> { in, out, notes, base, channel, clock })
            f->setFixedWidth (w);                    // un nom de port plus long est coupe (entier dans la liste)
        activity->setFixedWidth (std::max (w, activity->fontMetrics().horizontalAdvance (tr ("Received %1, sent %2").arg (99999999).arg (99999999)) + 8));
    };
    fix();
    QTimer::singleShot (0, page, fix);

    // Groupes joues par un instrument MIDI externe (sortie ci-dessus)
    auto* outBox = new QGroupBox (tr ("Groups played by an external instrument (MIDI output), for all the projects"));
    auto* outGrid = new QGridLayout (outBox);
    for (int g = 0; g < kGroups; ++g)
    {
        auto* ch = new QComboBox;
        ch->addItem (tr ("App sounds"));
        for (int c = 1; c <= 16; ++c)
            ch->addItem (tr ("MIDI ch %1").arg (c));
        ch->setObjectName (QString ("midiOutCh%1").arg (g));
        const session::State::GroupMidi general = generalMidi (g);   // 31/12 : pas celui du projet ouvert
        ch->setCurrentIndex (general.channel);
        // RC3 : entendre aussi les sons de l'appli ; notes d'un kit de batterie
        auto* plus = new QCheckBox;
        plus->setObjectName (QString ("midiPlusApp%1").arg (g));
        plus->setToolTip (tr ("Play the app sounds too, together with the external instrument"));
        plus->setChecked (general.plusApp);
        auto* drums = new QCheckBox;
        drums->setObjectName (QString ("midiDrums%1").arg (g));
        drums->setToolTip (tr ("Each pad sends its own drum note: pad 1 = Kick (36), 2 = Snare (38), 3 = Closed HH (42), 4 = Open HH (46)..."));
        drums->setChecked (general.drums);
        for (auto* b : { plus, drums })
            b->setEnabled (ch->currentIndex() > 0);
        connect (plus, &QCheckBox::toggled, page, [this, g] (bool on)
        {
            QSettings().setValue (QString ("midi/plusApp%1").arg (g), on);
            applyGroupMidi();
        });
        connect (drums, &QCheckBox::toggled, page, [this, g] (bool on)
        {
            QSettings().setValue (QString ("midi/drums%1").arg (g), on);
            applyGroupMidi();
        });
        connect (ch, &QComboBox::activated, page, [this, g, ch, plus, drums]
        {
            for (auto* b : { plus, drums })
                b->setEnabled (ch->currentIndex() > 0);
            QSettings().setValue (QString ("midi/outCh%1").arg (g), ch->currentIndex());
            applyGroupMidi();                        // V6s1b : sons du groupe jouables (ou plus) ; pads a jour
            refreshAll();
        });
        auto* label = new QLabel (groupName (g));
        label->setStyleSheet (QString ("color: %1; font-weight: bold;").arg (groupColor (g).name()));
        // RC3 : la lettre colle a son menu ; la place en trop va a droite de la grille. 5 colonnes par bloc :
        // lettre, menu, + App, Drums, espace
        const int row = g % 4 + 1, c = (g / 4) * 5;
        if (g % 4 == 0)
            for (auto [text, at] : { std::pair { tr ("+ App"), c + 2 }, std::pair { tr ("Drums"), c + 3 } })
            {
                auto* head = new QLabel (text);
                head->setObjectName ("hint");
                outGrid->addWidget (head, 0, at, Qt::AlignCenter);
            }
        outGrid->addWidget (label, row, c, Qt::AlignRight | Qt::AlignVCenter);
        outGrid->addWidget (ch, row, c + 1);
        outGrid->addWidget (plus, row, c + 2, Qt::AlignCenter);
        outGrid->addWidget (drums, row, c + 3, Qt::AlignCenter);
        if (g >= 4)
            outGrid->setColumnMinimumWidth (c - 1, 14);
    }
    outGrid->setColumnStretch (20, 1);
    outGrid->setHorizontalSpacing (5);
    auto* outHint = new QLabel (tr ("+ App: the app sounds play too.   Drums: each pad sends its own drum note (1 = Kick 36, 2 = Snare 38, 3 = Closed HH 42, 4 = Open HH 46...)."));
    outHint->setObjectName ("hint");
    outHint->setWordWrap (true);
    outGrid->addWidget (outHint, 5, 0, 1, 21);
    // 31/12 : les groupes qui ont leur propre choix dans le projet ouvert (clic droit sur le groupe)
    QStringList own;
    for (int g = 0; g < kGroups; ++g)
        if (state.groupMidi[(size_t) g].channel >= 0)
            own << groupName (g) + ": " + midiChoiceText (state.groupMidi[(size_t) g]);
    auto* ownHint = new QLabel (own.isEmpty() ? tr ("For one project only: right-click a group, MIDI Output.")
                                              : tr ("This project has its own choice for %1. To change it: right-click the group, MIDI Output.").arg (own.join (", ")));
    ownHint->setObjectName (own.isEmpty() ? "hint" : "midiOwn");
    ownHint->setWordWrap (true);
    outGrid->addWidget (ownHint, 6, 0, 1, 21);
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
            {
                maschine->giveBack();                // RC2 : plus reprise toute seule
                setMaschineText (tr ("Maschine given back to the NI software"));
            }
            else
            {
                maschine->open();
                setMaschineText (maschine->status());
            }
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
    // RC2 : reglage de l'ordinateur (pas du projet)
    auto* connectBox = new QComboBox;
    connectBox->setObjectName ("connectController");
    connectBox->addItems ({ tr ("Auto"), tr ("Manual") });
    connectBox->setCurrentIndex (QSettings().value ("controller/autoConnect", true).toBool() ? 0 : 1);
    connectBox->setToolTip (tr ("Auto: the controller is used as soon as it is plugged in, and comes back if it is unplugged.\n"
                                "Manual: only when you click Connect."));
    connect (connectBox, &QComboBox::activated, page, [this] (int i)
    {
        QSettings().setValue ("controller/autoConnect", i == 0);
        if (maschine && opts.maschine)
            maschine->setAutoConnect (i == 0);
    });
    form->addRow (tr ("Connect controller"), connectBox);
    form->addRow (tr ("Pad sensitivity"), curve);
    form->addRow (tr ("Minimum velocity"), minVel);
    form->addRow (tr ("Button lights"), bright);
    // A1 : vitesse des encodeurs (reglage de l'ordinateur, appli seulement ; le MIXER garde sa vitesse)
    const QStringList tips { tr ("Volume, Pan, Pitch and Cutoff of the sound (normal screen and PLUG-IN).\n"
                                 "Slow: the whole range in about 6 turns. Normal: about 4 turns. Fast: about 2.5 turns.\n"
                                 "Shift + encoder: 4 times finer (Pitch: 2 times).\n"
                                 "The MIXER keeps its own speed. The Maschine driver alone (mk3_live.py) does not use this."),
                             tr ("Plugin parameters on the PARAMS page (EDIT).\n"
                                 "Slow: the whole range in 2 turns. Normal: one turn. Fast: half a turn.\n"
                                 "Shift + encoder: 5 times finer. Parameters with steps move one step at a time."),
                           };
    for (int which = 0; which < 2; ++which)
    {
        auto* speed = new QComboBox;
        speed->setObjectName (which == 0 ? "soundEncoderSpeed" : "editEncoderSpeed");
        speed->addItems ({ tr ("Slow"), tr ("Normal"), tr ("Fast") });
        speed->setMinimumWidth (120);
        speed->setCurrentIndex (encoderSpeed (which));
        speed->setToolTip (tips[which]);
        connect (speed, &QComboBox::activated, page, [this, which] (int i) { setEncoderSpeed (which, i); });
        form->addRow (which == 0 ? tr ("Encoder speed (sound)") : tr ("Encoder speed (Edit / PARAMS)"), speed);
    }
    auto* hint = new QLabel (tr ("Minimum velocity: even a very soft hit plays at least this loud.\n"
                                 "Button lights: the one-color buttons and the buttons above the screens "
                                 "(pad colors keep their own levels).\n"
                                 "The Maschine driver alone (mk3_live.py) uses the same settings at its next start.\n"
                                 "Encoder speed: this app only (Volume, Pan, Pitch, Cutoff and PARAMS; the MIXER keeps its speed). "
                                 "Shift + encoder: finer."));
    hint->setObjectName ("hint");
    hint->setWordWrap (true);
    col->addWidget (hint);
    col->addStretch (1);
    return page;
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
            // RC5e3 : ⚠ aussi pour un plugin qui a fait planter le moteur pendant son chargement
            QStringList marks;
            if (bad.contains (p.name))
                marks << QString::fromUtf8 ("⚠ ") + tr ("Window crashed");
            const QString loadCrash = plugins::loadCrashDate (p.name);
            if (! loadCrash.isEmpty())
                marks << QString::fromUtf8 ("⚠ ") + tr ("Crashed while loading (%1)").arg (loadCrash);
            const int plays = plugins::playCrashCount (p.name);   // 3b : plantages en jeu (rapports de macOS)
            if (plays > 0)
                marks << QString::fromUtf8 ("⚠ ") + tr ("Crashed the audio engine %n time(s), last %1", nullptr, plays).arg (plugins::playCrashDate (p.name));
            if (const int own = plugins::ownCrashCount (p.name); own > 0)   // P3d
                marks << QString::fromUtf8 ("⚠ ") + tr ("Crashed or froze %1 time(s) in its own process, last %2").arg (own).arg (plugins::ownCrashDate (p.name));
            if (plugins::keptInside().contains (p.format + "|" + p.name))   // P3b
                marks << tr ("Kept in the audio engine");
            if (plugins::closedWindows().contains (p.format + "|" + p.name))   // W1
                marks << tr ("Window always closed");
            const QString test = plugins::testText (p);   // P1a : dernier essai
            if (! test.isEmpty())
                marks << test;
            auto* item = new QTreeWidgetItem ({ p.name, p.format == "AudioUnit" ? "AU" : p.format, p.maker,
                                                p.instrument ? tr ("Instrument") : tr ("Effect"), marks.join (" — ") });
            if (! loadCrash.isEmpty() || plays > 0 || test.startsWith (QString::fromUtf8 ("⚠")))
                item->setData (0, Qt::UserRole + 2, p.name);   // « Clear Warning » (3b : les deux)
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
            item->setData (0, Qt::UserRole + 1, f);      // RC4b3 : Try Again
            item->setToolTip (0, f);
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
    auto* tryAgain = new QPushButton (tr ("Try Again"));
    tryAgain->setObjectName ("tryAgain");
    tryAgain->setToolTip (tr ("Choose a plugin marked \342\233\224 in the list: it is checked again"));
    tryAgain->setEnabled (false);
    checkRow->addWidget (tryAgain);
    // RC5e3 : efface le ⚠ « Crashed while loading » (simple avertissement : le plugin se charge quand meme)
    auto* clearWarning = new QPushButton (tr ("Clear Warning"));
    clearWarning->setObjectName ("clearLoadWarning");
    clearWarning->setToolTip (tr ("Choose a plugin marked \342\232\240 (crashed while loading, while playing or in a test): the warning goes away"));
    clearWarning->setEnabled (false);
    checkRow->addWidget (clearWarning);
    const auto warnedName = [list]
    {
        const auto chosen = list->selectedItems();
        return chosen.isEmpty() ? QString() : chosen.first()->data (0, Qt::UserRole + 2).toString();
    };
    connect (clearWarning, &QPushButton::clicked, page, [warnedName, fill, clearWarning]
    {
        const QString name = warnedName();
        if (name.isEmpty())
            return;
        plugins::forgetLoadCrash (name);
        for (const auto& p : plugins::load())        // P1a : l'essai rate aussi
            if (p.name == name && plugins::testResult (p.key()).state != "ok")
                plugins::forgetTestResult (p.key());
        fill();
        clearWarning->setEnabled (false);
    });
    connect (list, &QTreeWidget::itemSelectionChanged, page, [clearWarning, warnedName] { clearWarning->setEnabled (! warnedName().isEmpty()); });
    const auto crashedId = [list]
    {
        const auto chosen = list->selectedItems();
        return chosen.isEmpty() ? QString() : chosen.first()->data (0, Qt::UserRole + 1).toString();
    };
    mcol->addLayout (checkRow);
    // P1a (choix 1b) : essai des plugins, dans un processus a part
    auto* testRow = new QHBoxLayout;
    auto* testOne = new QPushButton (tr ("Test Plugin"));
    testOne->setObjectName ("testPlugin");
    testOne->setToolTip (tr ("Opens, plays and closes the chosen plugin several times, in a separate program without sound (about 1 minute)"));
    testOne->setEnabled (false);
    auto* testAll = new QPushButton (tr ("Test Project Plugins"));
    testAll->setObjectName ("testProjectPlugins");
    testAll->setToolTip (tr ("The same test for each plugin of the open project, with its saved settings"));
    auto* testStop = new QPushButton (tr ("Stop"));
    testStop->setObjectName ("stopPluginTest");
    testStop->setEnabled (false);
    auto* testStatus = new QLabel (pluginTester ? pluginTester->lastText() : QString());
    testStatus->setObjectName ("hint");
    testStatus->setWordWrap (true);
    testRow->addWidget (testOne);
    testRow->addWidget (testAll);
    testRow->addWidget (testStop);
    testRow->addWidget (testStatus, 1);
    mcol->addLayout (testRow);
    const auto chosenKey = [list]
    {
        const auto chosen = list->selectedItems();
        return chosen.isEmpty() ? QString() : chosen.first()->data (0, Qt::UserRole).toString();
    };
    auto* processRow = new QHBoxLayout;              // P3a : mesure « un processus par plugin »
    auto* separate = new QPushButton (tr ("Test Separate Processes..."));
    separate->setObjectName ("testSeparate");
    separate->setToolTip (tr ("Measures how this computer behaves with one process per plugin (time, late blocks, memory). Nothing changes in the app."));
    connect (separate, &QPushButton::clicked, page, [this] { showProcessTest(); });
    // P3b, P3c : un processus par plugin (choix 4a : non au depart ; 2a : au prochain lancement ; 1a : exceptions)
    auto* mode = new QComboBox;
    mode->setObjectName ("instrumentProcesses");
    mode->addItems ({ tr ("In the audio engine"), tr ("Each in its own process") });
    mode->setCurrentIndex (plugins::separate() ? 1 : 0);
    mode->setToolTip (tr ("Each in its own process: a plugin that crashes does not stop the sound (an instrument: only its pad is silent; an effect: the sound goes on without it), "
                          "and the plugins share the processor better.\n"
                          "Takes effect the next time DAW Pulses starts."));
    auto* keepInside = new QPushButton (tr ("Keep in Engine"));
    keepInside->setObjectName ("keepInside");
    keepInside->setCheckable (true);
    keepInside->setEnabled (false);
    keepInside->setToolTip (tr ("The chosen plugin stays in the audio engine even with \"Each in its own process\" (if its window or its sound has a problem).\n"
                                "Takes effect the next time DAW Pulses starts."));
    auto* later = new QLabel (tr ("Quit and reopen DAW Pulses to apply."));
    later->setObjectName ("processLater");
    later->setWordWrap (true);
    later->setStyleSheet ("color: #ffa020;");
    const auto changed = [this, later]
    {
        const bool now = plugins::separate();
        later->setVisible (now != engine->separatePlugins || (now && plugins::keptInside() != engine->keptInside));
    };
    const auto insideKey = [list]                    // « format|nom » du plugin choisi ("" : aucun)
    {
        const auto chosen = list->selectedItems();
        const QString key = chosen.isEmpty() ? QString() : chosen.first()->data (0, Qt::UserRole).toString();
        for (const auto& p : plugins::load())
            if (! key.isEmpty() && p.key() == key)
                return p.format + "|" + p.name;
        return QString();
    };
    const auto showInside = [keepInside, insideKey]
    {
        const QString key = insideKey();
        keepInside->setEnabled (! key.isEmpty());
        keepInside->setChecked (! key.isEmpty() && plugins::keptInside().contains (key));
    };
    connect (mode, &QComboBox::activated, page, [changed] (int i) { plugins::setSeparate (i == 1); changed(); });
    connect (list, &QTreeWidget::itemSelectionChanged, page, showInside);
    connect (keepInside, &QPushButton::clicked, page, [insideKey, fill, changed, list, chosenKey] (bool on)
    {
        const QString key = insideKey(), row = chosenKey();
        if (key.isEmpty())
            return;
        QStringList names = plugins::keptInside();
        names.removeAll (key);
        if (on)
            names << key;
        names.sort();
        plugins::setKeptInside (names);
        fill();
        for (int i = 0; i < list->topLevelItemCount(); ++i)   // la ligne choisie reste choisie
            if (list->topLevelItem (i)->data (0, Qt::UserRole).toString() == row)
                list->topLevelItem (i)->setSelected (true);
        changed();
    });
    processRow->addWidget (new QLabel (tr ("Plugins run:")));
    processRow->addWidget (mode);
    processRow->addWidget (keepInside);
    processRow->addWidget (later, 1);
    processRow->addStretch (0);
    mcol->addLayout (processRow);
    // W1 (25/12) : fenetres gardees pretes ; la memoire est toujours montree, pour comparer avec et sans
    auto* windowRow = new QHBoxLayout;
    auto* keepWindows = new QCheckBox (tr ("Keep the last %1 plugin windows ready").arg (plugins::kKeptWindows));
    keepWindows->setObjectName ("keepWindows");
    keepWindows->setChecked (plugins::keepWindows());
    keepWindows->setToolTip (tr ("Closing the window of a plugin hides it: it comes back almost at once, where it was. The first opening is not faster.\n"
                                 "Uses more memory. Off: the hidden windows are freed right away."));
    auto* alwaysClose = new QPushButton (tr ("Always Close Its Window"));
    alwaysClose->setObjectName ("alwaysClose");
    alwaysClose->setCheckable (true);
    alwaysClose->setEnabled (false);
    alwaysClose->setToolTip (tr ("The window of the chosen plugin is really closed, not hidden: if it comes back black, frozen, or slows the computer down."));
    auto* windowInfo = new QLabel;
    windowInfo->setObjectName ("windowInfo");
    windowRow->addWidget (keepWindows);
    windowRow->addWidget (alwaysClose);
    windowRow->addWidget (windowInfo, 1);
    mcol->addLayout (windowRow);
    auto* keysThere = new QCheckBox (tr ("Computer keyboard plays in the plugin windows too"));   // FX1a (28/12, choix 1a)
    keysThere->setObjectName ("keysInPlugins");
    keysThere->setChecked (plugins::keysInWindows());
    keysThere->setToolTip (tr ("While the window of a plugin is in front: the notes, the octave and Space (Play) of the computer keyboard still work.\n"
                               "Always on in the windows of the Fuzzy effects. Turn it off to type in a plugin (search field, name of a preset)."));
    mcol->addWidget (keysThere);
    connect (keysThere, &QCheckBox::toggled, page, [this] (bool on)
    {
        plugins::setKeysInWindows (on);
        sendWindowRules();
    });
    connect (keepWindows, &QCheckBox::toggled, page, [this] (bool on)
    {
        plugins::setKeepWindows (on);
        sendWindowRules();
        engine->askKeptWindows();
    });
    connect (list, &QTreeWidget::itemSelectionChanged, page, [alwaysClose, insideKey]
    {
        const QString key = insideKey();
        alwaysClose->setEnabled (! key.isEmpty());
        alwaysClose->setChecked (! key.isEmpty() && plugins::closedWindows().contains (key));
    });
    connect (alwaysClose, &QPushButton::clicked, page, [this, insideKey, fill, list, chosenKey] (bool on)
    {
        const QString key = insideKey(), row = chosenKey();
        if (key.isEmpty())
            return;
        QStringList names = plugins::closedWindows();
        names.removeAll (key);
        if (on)
            names << key;
        names.sort();
        plugins::setClosedWindows (names);
        sendWindowRules();
        fill();
        for (int i = 0; i < list->topLevelItemCount(); ++i)   // la ligne choisie reste choisie
            if (list->topLevelItem (i)->data (0, Qt::UserRole).toString() == row)
                list->topLevelItem (i)->setSelected (true);
    });
    connect (engine, &EngineLink::keptWindows, page, [windowInfo] (int count, int engineMB, int pluginsMB)
    {
        windowInfo->setText (tr ("Kept now: %1. Memory: audio engine %2 MB").arg (count).arg (engineMB)
                             + (pluginsMB > 0 ? tr (", plugins %1 MB").arg (pluginsMB) : QString()));
    });
    auto* askWindows = new QTimer (page);
    connect (askWindows, &QTimer::timeout, page, [this, manager] { if (manager->isVisible()) engine->askKeptWindows(); });
    askWindows->start (1000);
    engine->askKeptWindows();
    auto* measureRow = new QHBoxLayout;
    measureRow->addWidget (separate);
    measureRow->addStretch (1);
    mcol->addLayout (measureRow);
    changed();
    if (! pluginTester)
        pluginTester = new PluginTester (this);
    const auto testButtons = [this, testOne, testAll, testStop, chosenKey]
    {
        const bool busy = pluginTester->running();
        testOne->setEnabled (! busy && ! chosenKey().isEmpty());
        testAll->setEnabled (! busy);
        testStop->setEnabled (busy);
    };
    testButtons();
    connect (list, &QTreeWidget::itemSelectionChanged, page, testButtons);
    connect (testOne, &QPushButton::clicked, page, [this, chosenKey, testButtons] { testPlugin (chosenKey()); testButtons(); });
    connect (testAll, &QPushButton::clicked, page, [this, testButtons] { testProjectPlugins(); testButtons(); });
    connect (testStop, &QPushButton::clicked, page, [this] { pluginTester->stop(); });
    connect (pluginTester, &PluginTester::progress, page, [testStatus, testButtons] (const QString& t) { testStatus->setText (t); testButtons(); });
    connect (pluginTester, &PluginTester::tested, page, [fill, list, chosenKey]   // la ligne choisie reste choisie
    {
        const QString key = chosenKey();
        fill();
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (! key.isEmpty() && list->topLevelItem (i)->data (0, Qt::UserRole).toString() == key)
                list->topLevelItem (i)->setSelected (true);
    });
    connect (pluginTester, &PluginTester::finished, page, [testButtons] (const QString&) { testButtons(); });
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
    connect (list, &QTreeWidget::itemSelectionChanged, page, [tryAgain, scan, crashedId] { tryAgain->setEnabled (scan->isEnabled() && ! crashedId().isEmpty()); });
    // RC4b3 : again = le plugin ⛔ a verifier de nouveau ("" : Rescan)
    const auto runScan = [this, scan, status, fill, statusPtr, scanPtr, tryAgain] (const QString& again)
    {
        scan->setEnabled (false);
        tryAgain->setEnabled (false);
        status->setText (tr ("Searching... (this can take a few minutes the first time)"));
        scanPlugins ([statusPtr] (const QString& text) { if (statusPtr) statusPtr->setText (text); },
                     [statusPtr, scanPtr, fill, again] (const QString& error)
                     {
                         if (! statusPtr) return;
                         fill();
                         if (! error.isEmpty())
                             statusPtr->setText (error);
                         else if (! again.isEmpty())
                         {
                             bool works = false;
                             for (const auto& p : plugins::load())
                                 works |= p.file == again;
                             const QString name = QFileInfo (again).completeBaseName();
                             statusPtr->setText (plugins::scanCrashed().contains (again) ? tr ("%1 crashed again: it stays off.").arg (name)
                                                 : works ? tr ("%1 works now: it is in the list.").arg (name)
                                                         : tr ("%1 did not crash, but it could not be read (removed, Intel only or damaged?).").arg (name));
                         }
                         scanPtr->setEnabled (true);
                     });
    };
    connect (scan, &QPushButton::clicked, page, [runScan] { runScan ({}); });
    connect (tryAgain, &QPushButton::clicked, page, [runScan, crashedId, status]
    {
        const QString id = crashedId();
        if (id.isEmpty())
            return;
        if (plugins::forgetCrash (id))
            runScan (id);
        else
            status->setText (tr ("The list of plugins could not be changed (%1).").arg (plugins::listFile()));
    });
    return page;
}
