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
