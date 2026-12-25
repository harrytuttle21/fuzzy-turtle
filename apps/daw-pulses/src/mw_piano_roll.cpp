// Fuzzy John DAW Pulses — fenetre principale : Piano Roll, Quantize, cadenas, transposer.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

QWidget* MainWindow::buildPianoRoll()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    rollTitle = new QLabel;
    rollTitle->setObjectName ("section");
    rollTitle->setFixedWidth (150);                  // V6q2 : « SND » au lieu de « SOUND »                  // largeur fixe : la barre ne bouge plus (nom raccourci)
    auto* hint = new QLabel (tr ("click = note \u00B7 drag in empty space = select \u00B7 drag a note = move (%1 copy) \u00B7 double-click = erase \u00B7 right-click = menu (Note Options) \u00B7 bottom bars = velocity (drag sideways = draw, Shift = straight line)")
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
    // V6y2 : HUMANIZE : la velocite des notes choisies (sinon toutes celles du son) varie au hasard
    auto* humanize = new QPushButton (tr ("Humanize"));
    humanize->setObjectName ("humanizeButton");
    humanize->setFocusPolicy (Qt::NoFocus);
    humanize->setToolTip (tr ("Humanize: the velocity and the timing of the selected notes (or of all the notes of this sound) "
                              "change a little, at random (amounts set in the window). Undo: Cmd+Z"));
    connect (humanize, &QPushButton::clicked, this, [this] { openHumanize(); });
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
        menu.addSeparator();                         // RC5e2 : comme la vue Steps
        auto* options = menu.addAction (tr ("Note Options..."));
        options->setEnabled (pitch >= 0 && ! rollLocked());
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
        else if (chosen == options)
        {
            if (picked)
                pianoRoll->clearSelection();
            noteOptions (row, state.sound - 1);
        }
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
        z->setFixedWidth (110);                      // V6w : sur la ligne du bas, la place ne manque plus (comme Songs)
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
    zoomBox->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Preferred);   // V6w : sur la ligne du bas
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
    rollChord = new ChordField;                      // K1 (25/12) : l'accord de la ligne du curseur (Roll, Steps, Track)
    head->addWidget (humanize);                      // V6y2 : 1re ligne (la 2e est pleine a 1 332 px)
    // V6w2 : 2 lignes en haut. 1re : titre, Roll / Steps / Track, Edit / Select / Snap (l'aide a droite) ;
    // 2e : la barre de Patterns / Tracker (Length, x2, Generate, Clear, SEMI / OCT), puis Zoom H / V.
    // Sur une seule ligne, SEMI +, OCT et le Zoom etaient coupes (1 332 px ; Zoom V meme a 1 625 px).
    auto* head2 = new QHBoxLayout;
    head2->setSpacing (head->spacing());
    col->insertLayout (col->indexOf (head) + 1, head2);
    head2->addWidget (lenLabel);
    head2->addWidget (rollLength);
    head2->addWidget (twice);
    head2->addWidget (gen);
    head2->addWidget (clear);
    head2->addWidget (makeSelectAllButton (SelectIn::Roll));  // V6w3 : Roll, ou le son choisi en Steps / Track
    head2->addSpacing (8);
    for (auto* t : transposes)
        head2->addWidget (t);
    head2->addSpacing (16);
    head2->addWidget (zoomBox);
    head2->addStretch (1);
    head->addSpacing (8);
    head->addWidget (rollChord);
    {
        const auto seen = [this] (const seq::Cell& c, bool playing) { rollChord->show (c, playing); };
        pianoRoll->chordSeen = seen;
        stepView->chordSeen = seen;
        rollTracker->chordSeen = seen;
        const bool on = followSetting();
        pianoRoll->setFollow (on);
        stepView->setFollow (on);
        rollTracker->chordFollow = on;
    }
    const QList<QWidget*> rollOnly { zoomBox };       // V6q2 : Edit / Select / Snap et Edit / Step : la pile modeBox
    const QList<QWidget*> trackOnly {};
    head->addWidget (hint, 1);
    head->addStretch (1);                            // V6q1 : aide cachee (ligne d'aide) : la place libre va a droite
    hint->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    hint->setMinimumWidth (0);                       // l'aide cede la place, pas les boutons
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    // Roll / Steps / Track et les boutons communs : la meme taille dans les 3 affichages
    for (auto* b : modes->buttons())
        b->setFixedWidth (70);                       // V6q2 : 78 -> 70, de la marge au bout de la barre
    for (QWidget* w : std::initializer_list<QWidget*> { twice, gen, humanize, clear })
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
                     : id == 0 ? tr ("click = note \u00B7 drag in empty space = select \u00B7 drag a note = move (%1 copy) \u00B7 double-click = erase \u00B7 right-click = menu (Note Options) \u00B7 bottom bars = velocity (drag sideways = draw, Shift = straight line)").arg (PatternView::copyKey())
                     : id == 1 ? tr ("click an empty step = add \u00B7 click a step = remove \u00B7 drag in empty space = frame \u00B7 Cmd + click = choose \u00B7 Shift + wheel = velocity \u00B7 Del = erase")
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
    if (dialog.target() == midi::Target::Drums)      // Drums 3 : un nouveau pattern, par roles
    {
        if (dialog.useTempo())
            bpmBox->setValue ((int) std::lround (file.bpm));
        return importDrumMidi (file, QFileInfo (path).completeBaseName());
    }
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
        if (cell.empty() || cell.anyOffset() == 0)
            continue;
        if (! remembered)                             // Cmd+Z : avant la premiere note deplacee
        {
            remember (g);
            remembered = true;
        }
        cell.pullToGrid (std::max (0.0, 1.0 - amount));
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
    // RC5e1 : jusqu'a la longueur d'un pattern entier (une note peut deborder sur la boucle suivante ;
    // avant : la fin du pattern, et OK coupait une note qui debordait)
    NoteDialog dialog (c.empty() ? seq::Cell { defaultNote (track + 1), state.velocity.load(), 1, 0 } : c,
                       row, track, std::max (length, c.length), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    remember (state.group);
    sequencer.setCell (state.group, row, track, dialog.cell());
    patternView->update();
    if (pianoRoll)
        pianoRoll->update();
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
        rollEditButton->setIcon (lockIcon (open));   // le texte reste « Edit » (la barre ne bouge pas)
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

QIcon MainWindow::lockIcon (bool open)
{
    // Drums 1b : sorti de setRollLock (meme dessin) pour servir aussi au cadenas de l'onglet Drums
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
        return QIcon (pm);
    }
}

bool MainWindow::rollLocked() const
{
    return rollEditButton && ! rollEditButton->isChecked();
}

// V6y2 : HUMANIZE -----------------------------------------------------------------------------
int MainWindow::humanizeVelocity (int amount, int timing)
{
    // Les notes choisies (Roll : selection du Piano Roll ; Steps / Track : celle de la grille, piste du
    // son) ; sans selection : toutes les notes du son. Velocite + un ecart au hasard (-amount..+amount),
    // gardee entre 1 et 127 ; un seul pas d'annulation. E2 : chaque note d'un accord a son propre ecart ; Roll : seulement
    // les notes choisies de l'accord. E2c : `timing` : pareil pour le decalage fin (en 1/24 de ligne), chaque note le sien ;
    // sur la 1re ligne, jamais en avance : au Play, une note en avance de la ligne 1 ne serait pas jouee
    const int t = state.sound - 1;
    seq::Pattern p = sequencer.pattern (state.group);
    QSet<int> rows;
    QSet<int> picked;                                // Roll : ligne x 128 + note
    if (rollStack && rollStack->currentIndex() != 0)
    {
        for (const QPoint& q : patternView->selection())   // x = piste, y = ligne
            if (q.x() == t)
                rows.insert (q.y());
    }
    else
        for (const QPoint& q : pianoRoll->selection())     // x = ligne, y = note
        {
            rows.insert (q.x());
            picked.insert (q.x() * 128 + q.y());
        }
    if (rows.isEmpty())
        for (int r = 0; r < p.length; ++r)
            rows.insert (r);
    QList<int> todo;
    for (int r : rows)
        if (r >= 0 && r < p.length && ! p.rows[(size_t) r][(size_t) t].empty())
            todo.append (r);
    if (todo.isEmpty() || (amount <= 0 && timing <= 0))
        return 0;
    std::sort (todo.begin(), todo.end());
    remember (state.group);
    std::uniform_int_distribution<int> spread (-std::max (0, amount), std::max (0, amount)), shift (-std::max (0, timing), std::max (0, timing));
    int changed = 0;
    for (int r : todo)
    {
        seq::Cell& c = p.rows[(size_t) r][(size_t) t];
        for (int pitch : PianoRollView::notesOf (c))
            if (picked.isEmpty() || picked.contains (r * 128 + pitch))
            {
                if (amount > 0)
                    c.setVelocityOf (pitch, c.velocityOf (pitch) + spread (humanizeRng));
                if (timing > 0)
                {
                    const int was = c.offsetOf (pitch), most = seq::kTiming / 2 - 1;
                    c.setOffsetOf (pitch, std::clamp (was + shift (humanizeRng), r == 0 ? std::min (0, was) : -most, most));
                }
                ++changed;
            }
    }
    sequencer.setPattern (state.group, p);
    pianoRoll->update();
    patternView->update();
    return changed;
}

void MainWindow::openHumanize()
{
    if (refuseRollLocked())                          // comme Generate : cadenas ferme, rien
        return;
    QDialog dialog (this);
    dialog.setObjectName ("humanizeDialog");
    dialog.setWindowTitle (tr ("Humanize"));
    auto* col = new QVBoxLayout (&dialog);
    auto* text = new QLabel (tr ("The selected notes (or all the notes of this sound) change at random,\n"
                                 "up to these amounts. Quantize puts the timing back on the grid."));
    auto* amount = new QSpinBox;
    amount->setObjectName ("humanizeAmount");
    amount->setRange (0, 64);
    amount->setPrefix (tr ("Velocity \u00B1"));
    amount->setSpecialValueText (tr ("Velocity: off"));
    amount->setValue (std::clamp (QSettings().value ("roll/humanize", 10).toInt(), 0, 64));
    amount->setMinimumWidth (190);
    // E2c : le decalage est garde en 1/24 de ligne ; les ms dependent du tempo
    auto* timing = new QSpinBox;
    timing->setObjectName ("humanizeTiming");
    timing->setRange (0, seq::kTiming / 2 - 1);
    timing->setPrefix (tr ("Timing \u00B1"));
    timing->setSpecialValueText (tr ("Timing: off"));
    timing->setMinimumWidth (190);
    timing->setToolTip (tr ("Each note a little early or late. Notes on the first line are never early."));
    const double tickMs = 60000.0 / std::max (1, bpmBox->value()) / 4 / seq::kTiming;
    const auto showMs = [timing, tickMs] (int v) { timing->setSuffix (tr (" (%1 ms)").arg ((int) std::lround (v * tickMs))); };
    connect (timing, &QSpinBox::valueChanged, timing, showMs);
    timing->setValue (std::clamp (QSettings().value ("roll/humanizeTiming", 0).toInt(), 0, seq::kTiming / 2 - 1));
    showMs (timing->value());
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Cancel);
    auto* apply = buttons->addButton (tr ("Apply"), QDialogButtonBox::AcceptRole);
    apply->setObjectName ("humanizeApply");
    const auto allow = [=] { apply->setEnabled (amount->value() > 0 || timing->value() > 0); };
    connect (amount, &QSpinBox::valueChanged, apply, allow);
    connect (timing, &QSpinBox::valueChanged, apply, allow);
    allow();
    connect (buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    col->addWidget (text);
    col->addWidget (amount);
    col->addWidget (timing);
    col->addWidget (buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QSettings().setValue ("roll/humanize", amount->value());   // le reglage reste pour la fois suivante
    QSettings().setValue ("roll/humanizeTiming", timing->value());
    const int n = humanizeVelocity (amount->value(), timing->value());
    QStringList what;
    if (amount->value() > 0)
        what << QString ("VEL \u00B1%1").arg (amount->value());
    if (timing->value() > 0)
        what << QString ("TIME \u00B1%1 MS").arg ((int) std::lround (timing->value() * tickMs));
    toast (n ? QString ("HUMANIZE %1 : %2 note(s)").arg (what.join (", ")).arg (n) : QString ("No note to humanize"));
    showPatternState();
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
            c = { n.pitch, n.cell.velocityOf (n.pitch), n.cell.length, n.cell.offsetOf (n.pitch) };
        const bool added = ! notes.contains (n.pitch) && notes.size() <= seq::kChordExtra;
        if (added)
            notes << n.pitch;
        c = PianoRollView::withNotes (c, notes);
        if (added)
        {
            c.setVelocityOf (n.pitch, n.cell.velocityOf (n.pitch));   // E2
            c.setOffsetOf (n.pitch, n.cell.offsetOf (n.pitch));       // E2c
        }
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
