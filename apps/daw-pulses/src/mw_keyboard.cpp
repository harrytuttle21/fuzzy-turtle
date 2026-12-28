// Fuzzy John DAW Pulses — fenetre principale : onglet Keyboard, accords, tonalite par groupe, Pad mode.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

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
    fitCombo (layoutBox);
    layoutBox->setCurrentText (QSettings().value ("layout", "AZERTY").toString());
    connect (layoutBox, &QComboBox::currentTextChanged, this, [this] (const QString& t)
    {
        releasePcPads();                             // RC4b2
        QSettings().setValue ("layout", t);
        updateKeyLabels();
    });
    keysButton = new QPushButton (QStringLiteral ("\u2328  PC KEYS"));
    keysButton->setCheckable (true);
    keysButton->setChecked (QSettings().value ("pcKeys", true).toBool());
    pcPads = QSettings().value ("pcKeysPads", false).toBool();   // RC4b2
    keysButton->setFocusPolicy (Qt::NoFocus);
    keysButton->setToolTip (tr ("Play with the computer keyboard (on / off)"));
    connect (keysButton, &QPushButton::toggled, this, [this] (bool on)
    {
        QSettings().setValue ("pcKeys", on);
        updateKeyLabels();                           // lettres sur les touches seulement si actif
        if (! on)
            releasePcPads();                         // RC4b2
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

void MainWindow::releaseAllKeys()
{
    releasePcPads();                                 // RC4b2
    for (auto it = keyNotes.begin(); it != keyNotes.end(); ++it)
    {
        playKey (it.value(), 0, false);
        piano->setHeld (it.value(), false);
    }
    keyNotes.clear();
    const auto left = liveNotes;                     // et ce qui resterait (souris, Maschine...)
    for (auto it = left.begin(); it != left.end(); ++it)
    {
        engine->noteOff (it->sound, it->sent, it->group);
        if (keyboardView)
            keyboardView->setActive (it.key(), false);   // RC3b : sa touche aussi
    }
    liveNotes.clear();
    keyChords.clear();
}

void MainWindow::syncPcKeys()
{
    if (! pcChordsSeparate)
        pcChordKeys = keySettings;
    pcChordKeys.root = keySettings.root;
    pcChordKeys.scale = keySettings.scale;
}

void MainWindow::loadPcChords()
{
    const auto& c = state.groupPads[(size_t) state.group].pc;
    pcChordKeys.harmony = std::clamp (c.harmony, 0, (int) music::harmonies().size() - 1);
    pcChordKeys.chordSet = std::clamp (c.set, 0, (int) music::chordSets().size() - 1);
    pcChordKeys.customChord = std::clamp (c.custom, 0, std::max (0, (int) music::customChords().size() - 1));
    pcChordKeys.userBank = std::clamp (c.user, 0, music::kUserBanks - 1);
    pcChordKeys.chordMode = c.mode == 3 && music::customChords().empty() ? 0 : std::clamp (c.mode, 0, 4);
    syncPcKeys();
}

void MainWindow::setPcChordsSeparate (bool on)
{
    if (on == pcChordsSeparate)
        return;
    if (on)                                          // au depart : les memes accords, dans chaque groupe (rien ne change)
        for (auto& p : state.groupPads)
            if (p.pc.mode < 0 && p.chordMode != 0)
                p.pc = { p.chordMode, p.harmony, p.chordSet, p.customChord, p.userBank };
    pcChordsSeparate = on;
    QSettings().setValue ("keyboard/pcChordsSeparate", on);
    loadPcChords();
    if (saveKeySettings)
        saveKeySettings();
}

void MainWindow::playKey (int key, int velocity, bool down, bool chords, bool fromPads)
{
    const music::KeySettings& how = fromPads ? keySettings : pcChordKeys;   // C3
    // Une touche joue une note, ou un accord (Harmonizer, Chord Set) ; on garde les notes
    // jouees pour les relacher toutes, meme si les reglages changent entre-temps
    // V6s : son avec Arp : les notes vont a son arpege (qui les joue et les enregistre)
    if (down && noteRepeat->arpOn (currentSoundIndex()))
    {
        if (arpKeys.contains (key))
            noteRepeat->release (kArpKeyBase + key);
        std::vector<NoteRepeat::Source> src;
        QList<int>& named = arpKeyNotes[key];        // C1 : clavier de l'ecran droit
        named = chords ? music::chordFor (key, how) : QList<int> { key };
        for (int n : named)
        {
            src.push_back ({ state.group, state.sound, n, velocity });
            if (n >= 0 && n < 128)
                keyForce[(size_t) n] = velocity;
        }
        arpKeys.insert (key);
        noteRepeat->pressArp (kArpKeyBase + key, src);
        return;
    }
    if (! down && arpKeys.remove (key))
    {
        arpKeyNotes.remove (key);
        noteRepeat->release (kArpKeyBase + key);
        liveCheck();
        return;
    }
    if (down)
    {
        if (keyChords.contains (key))                 // la meme touche encore : son accord d'avant s'arrete
            playKey (key, 0, false);
        const QList<int> notes = chords ? music::chordFor (key, how) : QList<int> { key };
        keyChords[key] = notes;
        for (int i = 0; i < notes.size(); ++i)
        {
            chordMerge = i > 0;                       // un accord s'enregistre dans une seule case
            playNote (notes[i], velocity, true);
            if (i == 0)
            {
                std::lock_guard<std::mutex> lk (recLock);
                const RecNote first = noteRec.value (notes[0]);
                chordFirst = first.active ? first.where : seq::Sequencer::Written {};
            }
        }
        chordMerge = false;
        return;
    }
    const QList<int> notes = keyChords.contains (key) ? keyChords.take (key) : QList<int> { key };
    for (int n : notes)
        playNote (n, 0, false);
    liveCheck();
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
    fitSpin (octaveSpin, tr ("Octave ") + "7");      // Song 2a (25/12) : juste la largeur du texte le plus long
    fitSpin (velocitySpin, tr ("Velocity ") + "127");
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
    pcChordsSeparate = settings.value ("keyboard/pcChordsSeparate", false).toBool();   // C3
    loadPcChords();
    auto save = [this, scaleButton, chordButton]
    {
        syncPcKeys();                                // C3
        storeGroupKey();                             // lot 6b : root / gamme du groupe (et des groupes lies)
        storeGroupPads();                            // RC4b2c : accords du groupe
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
        chordButton->setText (music::chordLabel (pcChordKeys));   // C3 : ce que jouent les touches de l'ordinateur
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
        const auto fill = [this, save] (QMenu* menu, music::KeySettings& target)
        {
            music::fillChordMenu (menu, target, [save, &target] (int mode, int idx)
            {
                target.chordMode = mode;
                if (mode == 1)
                    target.harmony = idx;
                else if (mode == 2)
                    target.chordSet = idx;
                else if (mode == 3)
                    target.customChord = idx;
                else if (mode == 4)
                    target.userBank = idx;
                save();
            }, this);
        };
        const bool pads = std::exchange (chordMenuForPads, false);
        fill (chordMenu, pads || ! pcChordsSeparate ? keySettings : pcChordKeys);
        if (pcChordsSeparate && ! pads)              // C3 : les accords des pads, aussi sans la Maschine
        {
            chordMenu->addSeparator();
            auto* sub = chordMenu->addMenu (tr ("Pads and Maschine: %1").arg (music::chordLabel (keySettings)));
            connect (sub, &QMenu::aboutToShow, sub, [this, sub, fill] { if (sub->isEmpty()) fill (sub, keySettings); });
        }
    });
    scaleButton->setText (music::scaleLabel (keySettings.scale));
    chordButton->setText (music::chordLabel (pcChordKeys));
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
    fitCombo (layout2);                              // Song 2a : AZERTY / QWERTY en entier sur Mac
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
    auto* octHint = keyHint ("W / X");
    row->addWidget (octHint);
    row->addSpacing (10);
    row->addWidget (velocitySpin);
    auto* velHint = keyHint ("C / V");
    row->addWidget (velHint);
    row->addSpacing (10);
    row->addWidget (makePluginButton (2, false));     // V6a3 : apres « C / V »
    row->addStretch (1);
    row->addWidget (pcKeys);
    row->addWidget (makePcModeBox());                // RC4b2 : Notes / Pads
    {   // en Pads, ces touches jouent les pads : leurs reperes s'eteignent (la place reste)
        const auto dim = [octHint, velHint] (bool on) { octHint->setText (on ? " " : "W / X"); velHint->setText (on ? " " : "C / V"); };
        for (auto* h : { octHint, velHint })
        {
            h->ensurePolished();
            h->setMinimumWidth (h->sizeHint().width());
        }
        dim (pcPads);
        connect (this, &MainWindow::pcPadsChanged, octHint, dim);
    }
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
    keyboardView = new KeyboardView (state, pcChordKeys);
    keyboardView->setColorScale (QSettings().value ("keys/color", true).toBool());
    keyboardView->arpLights = [this]                 // Song 2 : les memes donnees que l'ecran droit de la Maschine (keyLights)
    {
        KeyboardView::ArpLights a;
        a.on = noteRepeat->arpOn (currentSoundIndex());
        a.keys = arpKeyNotes.keys();
        for (const QList<int>& notes : arpKeyNotes)
            for (int n : notes)
                if (! a.held.contains (n))
                    a.held << n;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (int n = 0; n < 128; ++n)
            if (now < arpUntil[(size_t) n].load())
                a.sounding << n;
        return a;
    };
    connect (keyboardView, &KeyboardView::keyPressed, this, [this] (int n) { playKey (n, state.velocity, true); });
    connect (keyboardView, &KeyboardView::keyReleased, this, [this] (int n) { playKey (n, 0, false); });
    col->addWidget (keyboardView, 1);
    QTimer::singleShot (0, this, [this] { updateKeyLabels(); });
    return panel;
}

void MainWindow::storeGroupKey()
{
    if (loadingKey)
        return;
    const session::State::GroupKey k { keySettings.root, keySettings.scale, state.octave.load(), state.pcOctave.load() };
    const int g = state.group;
    for (int i = 0; i < kGroups; ++i)
        if (i == g || (state.keyLinked[(size_t) g] && state.keyLinked[(size_t) i]))
            state.groupKey[(size_t) i] = k;
}

void MainWindow::storeGroupPads()
{
    if (loadingKey)
        return;
    auto& p = state.groupPads[(size_t) state.group];
    p.mode = padChords ? 2 : padKeyboard && ! stepsKeys ? 1 : 0;   // C1 : KEYBOARD de la page STEPS : pas un choix
    p.chordMode = keySettings.chordMode;
    if (keySettings.chordMode != 0)
    {
        p.lastChord = keySettings.chordMode;
        p.harmony = keySettings.harmony;
        p.chordSet = keySettings.chordSet;
        p.customChord = keySettings.customChord;
        p.userBank = keySettings.userBank;
    }
    if (pcChordsSeparate && (p.pc.mode >= 0 || pcChordKeys.chordMode != 0))   // C3 (jamais choisis : rien dans le projet)
        p.pc = { pcChordKeys.chordMode, pcChordKeys.harmony, pcChordKeys.chordSet, pcChordKeys.customChord, pcChordKeys.userBank };
}

void MainWindow::applyGroupPads()
{
    // Un groupe jamais regle : Pad mode, accords off (choix a1 du 17/12). Les notes tenues par les pads gardent
    // leur hauteur et leur fin (padKey, keyChords)
    const auto p = state.groupPads[(size_t) state.group];
    if (p.lastChord > 0)                             // accords personnalises : ceux de cet ordinateur
    {
        keySettings.harmony = std::clamp (p.harmony, 0, (int) music::harmonies().size() - 1);
        keySettings.chordSet = std::clamp (p.chordSet, 0, (int) music::chordSets().size() - 1);
        keySettings.customChord = std::clamp (p.customChord, 0, std::max (0, (int) music::customChords().size() - 1));
        keySettings.userBank = std::clamp (p.userBank, 0, music::kUserBanks - 1);
    }
    keySettings.chordMode = p.chordMode == 3 && music::customChords().empty() ? 0 : std::clamp (p.chordMode, 0, 4);
    const bool chords = p.mode == 2 && keySettings.chordMode != 0;
    padChords = chords;
    padKeyboard = chords || p.mode == 1;
    stepsKeys = arpStepsOpen() && ! padKeyboard;     // C1 : page STEPS ouverte : les pads y jouent toujours
    if (stepsKeys)
        padKeyboard = true;
    loadPcChords();                                  // C3
    refreshPadModeButtons();
}

void MainWindow::loadGroupKey()
{
    const session::State::GroupKey k = state.groupKey[(size_t) state.group];
    loadingKey = true;
    keySettings.root = k.root;
    keySettings.scale = k.scale;
    state.octave = k.octave;
    state.pcOctave = k.pcOctave >= 0 ? k.pcOctave : k.octave;   // A2b
    applyGroupPads();                                // RC4b2c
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
        const session::State::GroupKey k { keySettings.root, keySettings.scale, state.octave.load(), state.pcOctave.load() };
        state.groupKey.fill (k);
        state.keyLinked.fill (true);
    }
    loadGroupKey();
}

void MainWindow::newProjectKeys()
{
    // V6y4 : nouveau projet (ou demarrage sans projet) : chaque groupe prend la tonalite actuelle,
    // sans lien entre groupes (« Groups: A ») ; avant (lot 6b) : tous lies (« Groups: all »)
    state.keysInProject = false;
    applyProjectKeys();
    state.keyLinked.fill (false);
    groupSound.fill (0);                             // les sons du projet d'avant ne comptent plus
    state.groupPads.fill ({});                       // RC4b2c : Pad mode partout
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
        const int own = state.groupPads[(size_t) state.group].lastChord;   // RC4b2c : d'abord celui du groupe
        const int last = own > 0 ? own : s.value ("keys/lastChordMode", 0).toInt();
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
    stepsKeys = false;                               // C1 : page STEPS : un choix fait a la main reste
    padChords = on;
    padKeyboard = on;                                // lot 7 : le son choisi reste choisi
    storeGroupPads();                                // RC4b2c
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
    stepsKeys = false;                               // C1
    padKeyboard = on;
    padChords = false;                               // lot 7 : le son choisi reste choisi (meme une batterie de synthese)
    storeGroupPads();                                // RC4b2c
    refreshPadModeButtons();
    refreshAll();
    refreshMaschine();
    toast (on ? QString ("KEYBOARD : sound %1 %2").arg (state.sound.load(), 2, 10, QChar ('0')).arg (padName (state.group, state.sound))
              : QString ("PAD MODE"));
}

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

// R1 : pads et clavier de l'ecran
void MainWindow::connectPadsAndKeys()
{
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
        auto* colorMenu = menu.addMenu (many ? tr ("Pad Color (%1 pads)").arg (targets.size()) : tr ("Pad Color"));   // V6y13
        fillColorMenu (colorMenu, targets);
        auto* editSoundAction = menu.addAction (tr ("Edit Sound..."));
        editSoundAction->setEnabled (! state.samples[i].isEmpty() && ! many);
        menu.addSeparator();
        auto* load = menu.addAction (tr ("Load Sample..."));
        load->setEnabled (! many);
        auto* loadPlugin = menu.addAction (tr ("Load Instrument Plugin..."));   // VST3 / AU
        loadPlugin->setEnabled (! many);
        auto* kitMenu = menu.addMenu (tr ("Load Kit (16 pads of %1)").arg (groupName (g)));   // V6y11
        connect (kitMenu, &QMenu::aboutToShow, this, [this, kitMenu] { fillKitMenu (kitMenu); });
        auto* pluginWindow = menu.addAction (tr ("Open Plugin Window"));
        pluginWindow->setEnabled (! many && plugins::isPluginSound (state.samples[i]));
        QAction* restart = crashedPlugins.contains ((int) i) ? menu.addAction (tr ("Restart Plugin")) : nullptr;   // P3b
        QStringList synced;                          // P2 : tous les plugins choisis, comme le pad clique
        for (int p : targets)
            if (const QString& f = state.samples[(size_t) state.index (g, p)]; plugins::isPluginSound (f))
                synced << f;
        auto* pluginSync = menu.addAction (tr ("Sync to Tempo and Play"));
        pluginSync->setCheckable (true);
        pluginSync->setEnabled (! synced.isEmpty());
        pluginSync->setChecked (! synced.isEmpty() && plugins::syncOn (synced.contains (state.samples[i]) ? state.samples[i] : synced.first()));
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
        else if (chosen == editSoundAction)
            editSound (pad);
        else if (chosen == load)
            loadSampleDialog (pad);
        else if (chosen == loadPlugin)
            loadPluginDialog (pad);
        else if (chosen == pluginWindow)
            openPluginWindow (g, pad);
        else if (chosen && chosen == restart)
            restartPlugin ((int) i);
        else if (chosen == pluginSync)
            setPluginSync (synced, pluginSync->isChecked());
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
            emptyPads (g, targets, chosen == emptyPad);
        }
    });
    connect (pads, &PadGrid::midiDropped, this, &MainWindow::importMidi);
    connect (pads, &PadGrid::soundDropped, this, &MainWindow::soundDropMenu);
    connect (pads, &PadGrid::filesDropped, this, &MainWindow::dropFilesOnPad);
    connect (piano, &PianoKeys::noteOn, this, [this] (int n, int v) { playKey (n, v, true); piano->setHeld (n, true); });
    connect (piano, &PianoKeys::noteOff, this, [this] (int n) { playKey (n, 0, false); piano->setHeld (n, false); });
}
