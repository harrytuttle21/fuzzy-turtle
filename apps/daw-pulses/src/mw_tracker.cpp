// Fuzzy John DAW Pulses — fenetre principale : vue Tracker.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

#include <QStackedWidget>

// TP1 (27/12) : le bouton a deux positions, a la place du titre : Tracker | Pattern
QWidget* MainWindow::makeTrackerSwitch()
{
    auto* box = new QWidget;
    auto* row = new QHBoxLayout (box);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (0);
    for (int page = 0; page < 2; ++page)
    {
        auto* b = new QPushButton (page == 0 ? tr ("Tracker") : tr ("Pattern"));
        b->setCheckable (true);
        b->setAutoExclusive (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setObjectName (page == 0 ? "pageTracker" : "pagePattern");
        b->setProperty ("page", page);
        b->setStyleSheet (page == 0 ? "QPushButton { border-top-right-radius: 0; border-bottom-right-radius: 0; }"
                                    : "QPushButton { border-top-left-radius: 0; border-bottom-left-radius: 0; border-left: none; }");
        b->setToolTip (page == 0 ? tr ("Tracker: note, velocity and length of each line, in figures (Cmd+T)")
                                 : tr ("Pattern: the 16 sounds as a grid, notes to drag (Cmd+P)"));
        connect (b, &QPushButton::clicked, this, [this, page] { showLeftTab (page == 0 ? 5 : 1); });
        row->addWidget (b);
        trackerSwitch << b;
    }
    return box;
}

void MainWindow::setTrackerPage (int page)
{
    for (auto* b : trackerSwitch)
        b->setChecked (b->property ("page").toInt() == page);
    if (trackerPages->currentIndex() == page)
        return;
    trackerPages->setCurrentIndex (page);
    QSettings().setValue ("tracker/page", page == 1 ? "pattern" : "tracker");
    typedDigits.clear();
    if (tracker)
        tracker->setTyping ({});
}

void MainWindow::refreshTrackNames()
{
    if (! tracker || ! patternView)
        return;
    const bool roles = state.groupPads[(size_t) state.group].roles;
    QStringList names, tips;
    for (int p = 1; p <= 16; ++p)
    {
        const QString sound = padName (state.group, p), role = roles ? drumsRole (p) : QString();
        const QString name = role.isEmpty() ? sound : role;
        names << name;
        tips << QString ("<b>%1 %2</b>").arg (p, 2, 10, QChar ('0')).arg (name.toHtmlEscaped()) + (role.isEmpty() || sound.isEmpty() ? QString() : "<br>" + sound.toHtmlEscaped())
                    + "<br>" + tr ("Click: mute. Shift + click: solo");
    }
    patternView->setTrackNames (names, tips);
    tracker->setTrackNames (names, tips);
    if (rollTracker)
        rollTracker->setTrackNames (names, tips);
}

QWidget* MainWindow::buildTracker()
{
    auto* panel = new QFrame;
    panel->setObjectName ("panel");
    auto* col = new QVBoxLayout (panel);
    auto* head = new QHBoxLayout;
    head->addWidget (makeTrackerSwitch());           // TP1 : a la place du titre
    head->addSpacing (8);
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
    head->addWidget (makeSelectAllButton (SelectIn::Grid));   // V6w3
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
    head->addSpacing (8);
    trackerChord = new ChordField;                   // K1 (25/12) : l'accord de la ligne du curseur
    head->addWidget (trackerChord);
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
    tracker->chordSeen = [this] (const seq::Cell& c, bool playing) { trackerChord->show (c, playing); };
    col->addWidget (tracker, 1);

    QSettings s;
    trackerEditButton->setChecked (s.value ("tracker/edit", true).toBool());
    trackerStep->setValue (s.value ("tracker/step", 1).toInt());
    viewFollow = followSetting();                    // RC5d1 : un seul Follow (Tracker et Song) ; Drums 1b : bouton FOLLOW du haut
    tracker->setEditMode (trackerEditButton->isChecked());
    tracker->setFollow (viewFollow);
    tracker->chordFollow = viewFollow;
    patternView->setFollow (viewFollow);             // A1 : vue Pattern (Follow Off : pas de defilement)
    connect (trackerEditButton, &QPushButton::toggled, this, [this] (bool on)
    {
        tracker->setEditMode (on);
        QSettings().setValue ("tracker/edit", on);
    });
    connect (trackerStep, &QSpinBox::valueChanged, this, [] (int v) { QSettings().setValue ("tracker/step", v); });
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
            c.length = std::clamp (c.length + steps, 1, sequencer.patternLength (state.group));
        sequencer.setCell (state.group, row, track, c);
        patternView->update();
        tracker->update();
    });
    // Le Tracker suit les changements (enregistrement, Maschine, autres vues)
    auto* timer = new QTimer (tracker);
    connect (timer, &QTimer::timeout, this, [this]
    {
        // OPT1 (1/01) : seulement si ce qu'elles montrent a change (avant : 15 fois par seconde, meme a l'arret)
        if (rollTracker && ! rollTracker->visibleRegion().isEmpty() && rollTracker->stale())   // Piano Roll
            rollTracker->update();
        if (stepView && ! stepView->visibleRegion().isEmpty() && stepView->stale())
            stepView->update();
        if (sceneView && ! sceneView->visibleRegion().isEmpty())
            sceneView->update();
        if (rollLength && ! rollLength->hasFocus() && rollLength->value() != sequencer.patternLength (state.group))
        {
            const QSignalBlocker block (rollLength);  // longueur changee ailleurs
            rollLength->setValue (sequencer.patternLength (state.group));
        }
        if (trackerShown())
        {
            if (tracker->stale())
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
    QList<int> notes = pcChordKeys.chordMode ? music::chordFor (note, pcChordKeys) : QList<int> { note };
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
    const int length = sequencer.patternLength (state.group);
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

// RC5d1 : un seul Follow pour la vue Tracker et la vue Song (ordinateur et ecrans de la Maschine).
// Avant : deux reglages (tracker/follow, oui au depart ; song/follow, non au depart) ; on part de celui du Tracker.
bool MainWindow::followSetting()
{
    QSettings s;
    return s.value ("view/follow", s.value ("tracker/follow", true)).toBool();
}

void MainWindow::setViewFollow (bool on)
{
    viewFollow = on;
    QSettings s;
    s.setValue ("view/follow", on);
    s.setValue ("tracker/follow", on);
    s.setValue ("song/follow", on);
    for (QPushButton* b : { followButton })
        if (b && b->isChecked() != on)
        {
            const QSignalBlocker block (b);
            b->setChecked (on);
        }
    if (tracker)
    {
        tracker->chordFollow = on;                   // K1
        tracker->setFollow (on);
    }
    if (patternView)
        patternView->setFollow (on);                 // A1 : vue Pattern
    if (rollTracker)                                 // K1 : le champ Chord suit la lecture, ou reste au curseur
    {
        rollTracker->chordFollow = on;
        stepView->setFollow (on);
        pianoRoll->setFollow (on);
        rollStack->update();
    }
    if (songView)
    {
        songView->follow = on;
        songView->followPlayhead();
    }
    pageSeen = { -1, -1 };                           // C3 : la page de ce qui joue, tout de suite
    pageSceneSeen = -1;
    followPages();
    refreshMaschine();
}

void MainWindow::followPages()
{
    if (maschineMode != ModePattern)
        pageByHand = false;
    if (maschineMode != ModeScene && ! arrangerMode)
        scenePageByHand = false;
    if (! viewFollow || ! patternBar || ! transport->playing())
        return;
    // R1 (25/12) : la vue Scene Grid a l'ecran ne bloque plus tout. Seule la grille de la Maschine garde ses pages : elles sont
    // sous les pads (mode PATTERN : les patterns ; mode PATTERN ou SCENE : les scenes)
    const bool grid = gridActive(), gridHeld = gridOnScreen && (patternHeld || sceneHeld);
    const int g = state.group;
    bool moved = false;
    // Pads en train de choisir (bouton tenu) ou page choisie a la main : plus tard, au prochain passage
    if (const std::pair<int, int> now { g, sequencer.currentPattern (g) }; now != pageSeen && ! sequencer.groupOff (g) && ! pageByHand && ! patternHeld
        && ! gridHeld && ! (grid && maschineMode == ModePattern))
    {
        pageSeen = now;
        moved = std::exchange (patternBar->patternBank, now.second / seq::kSlotsPerBank) != now.second / seq::kSlotsPerBank;
    }
    if (const int scene = sequencer.currentScene(); scene >= 0 && scene != pageSceneSeen && ! scenePageByHand && ! sceneHeld && ! selectHeld
        && ! gridHeld && ! grid)
    {
        pageSceneSeen = scene;
        moved = (std::exchange (patternBar->sceneBank, scene / seq::kSlotsPerBank) != scene / seq::kSlotsPerBank) || moved;
    }
    if (! moved)
        return;
    patternBar->refresh (true);
    if (groupColRefresh)
        groupColRefresh();                           // Pattern select
    refreshMaschine();
}

int MainWindow::trackerCenter (bool playing) const
{
    // Page TRACKER de la Maschine : la ligne qui joue (Follow) ou celle du curseur
    return playing && viewFollow && stepPlayRow >= 0 ? stepPlayRow : patternView->selectedRow();
}
