// Fuzzy John DAW Pulses — fenetre principale : Note Repeat et Arp (onglet Repeat, pages de la Maschine).
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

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
    {
        maschine->updateLights();                    // V6s1b : voyants NOTE REPEAT / LOCK
        maschine->updateScreens();
    }
}

// Comme le pilote : 1er appui = marche + menu ; menu ouvert sans LOCK = arret ; avec LOCK :
// le menu se ferme (il continue) ; menu ferme (LOCK) : il se rouvre
void MainWindow::noteRepeatButton()
{
    // V6s1d : le son choisi a son Arp allume : la page ARP s'ouvre directement (< REPEAT y mene)
    const int page = noteRepeat->arpOn (currentSoundIndex()) ? 1 : 0;
    if (! noteRepeat->on)
    {
        noteRepeat->menu = true;
        nrPage = page;
        setNoteRepeat (true);
        return;
    }
    if (! noteRepeat->menu)
    {
        noteRepeat->menu = true;
        nrPage = page;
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
    {
        maschine->updateLights();                    // V6s1b : voyants NOTE REPEAT / LOCK
        maschine->updateScreens();
    }
}

bool MainWindow::arpPageOpen() const { return noteRepeat->menu && nrPage >= 1; }
bool MainWindow::arpStepsOpen() const { return noteRepeat->menu && nrPage == 2; }

// C1 (22/12, choix 1a) : les pads jouent sur la page STEPS. Ni KEYBOARD ni CHORDS en l'ouvrant : KEYBOARD le temps de
// la page ; en la quittant, Pad mode revient (sauf si on a choisi un mode a la main entre-temps)
void MainWindow::syncStepsPage()
{
    const bool open = arpStepsOpen();
    if (open == stepsPageWas)
        return;
    stepsPageWas = open;
    nrPickHeld = false;
    nrStepHeld = -1;
    if (open && ! padKeyboard)
        stepsKeys = padKeyboard = true;
    else if (! open && stepsKeys)
        stepsKeys = padKeyboard = false;
    else
        return;
    refreshPadModeButtons();
    refreshAll();
    refreshMaschine();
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
    {
        maschine->updateLights();                    // V6s1b : voyants NOTE REPEAT / LOCK
        maschine->updateScreens();
    }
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
    syncStepsPage();                                 // C1 : le menu s'est peut-etre ouvert / ferme
    if (! repeatButton)
        return;
    const QSignalBlocker block (repeatButton);
    repeatButton->setChecked (noteRepeat->on);
    repeatButton->setText (QString ("%1 %2").arg (tr ("Rpt"), NoteRepeat::rateName (noteRepeat->rate)));
    if (const bool lock = noteRepeat->lock; repeatButton->property ("locked").toBool() != lock)   // R1 (25/12) : LOCK = contour orange (avant : « L », plus large)
    {
        repeatButton->setProperty ("locked", lock);
        repeatButton->style()->unpolish (repeatButton);
        repeatButton->style()->polish (repeatButton);
    }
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
    if (keyboardView)
        keyboardView->update();                      // Song 2 : son repere ARP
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
//   REPEAT : 3 HOLD, 4 ARP >  ;  ARP : 1 ARP ON / OFF, 2 < REPEAT, 3 HOLD, 4 STEPS >  ;
//   STEPS : 1 STEPS (tenu : les pads sont les 16 pas, C1, voir onMaschineButton), 2 < ARP, 3 HOLD, 4 RANDOM
bool MainWindow::nrScreenButton (const QString& name)
{
    const int b = name.mid (7).toInt();
    auto show = [this]
    {
        syncStepsPage();                             // C1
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
    if (down)
    {
        nrStep = pad - 1;                            // le pas choisi (les encodeurs le reglent)
        nrStepHeld = pad;
        nrStepTurned = false;                        // C1 (choix 2a) : choisi, et inverse au relachement (sauf si un encodeur a tourne)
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
            nrStepToggle (pad - 1);
        nrStepHeld = -1;
    }
}

// 22/12 : page STEPS : 4D (un pas par cran) et < > choisissent le pas ; apres 16, retour a 1 (choix 1 : boucler)
void MainWindow::nrStepMove (int d)
{
    nrStep = ((std::clamp (nrStep, 0, 15) + d) % 16 + 16) % 16;
    nrStepHeld = -1;
    if (maschine)
    {
        maschine->updateLights();
        maschine->updateScreens();
    }
}

// Clic de la 4D sur la page STEPS : le pas choisi allume / eteint, comme un appui court sur son pad (choix 2)
void MainWindow::nrStepToggle (int step)
{
    const int si = currentSoundIndex();
    arpUndoSound = -1;
    rememberArp (si);
    session::ArpStep& s = state.soundArp[(size_t) si].pattern.steps[(size_t) std::clamp (step, 0, 15)];
    s.on = ! s.on;
    arpChanged (si);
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
    left.text (8, 248, maschineShift ? "Shift + pads: 1 undo  2 redo  13 14 root  15 16 octave" : "Pattern notes are never arpeggiated", fc::Rgb { 120, 120, 130 });
}

// Ecran gauche, page STEPS : une colonne par pas (barre = force), le pas choisi en detail
void MainWindow::paintArpSteps (fc::Canvas& left) const
{
    const int g = state.group, si = currentSoundIndex();
    const QColor acc = groupColor (g);
    const session::SoundArp& a = state.soundArp[(size_t) si];
    const session::ArpPattern& p = a.pattern;
    menuButtons (left, acc, { { { "STEPS", nrPickHeld.load() }, { "< ARP", false }, { "HOLD", (bool) noteRepeat->hold }, { "RANDOM", false } } },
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
        if (s.ratchet > 1)                            // V6s1e : ratchet ecrit « x2 » dans le bas de la barre (ou
        {                                             // au-dessus si elle est courte) ; avant : des traits noirs
            const std::string rt = "x" + std::to_string (s.ratchet);   // qui la faisaient paraitre cassee
            const int tx = x + 13 - fc::Canvas::textWidth (rt) / 2;
            if (bh >= 18)
                left.text (tx, top + h - 17, rt, fc::kBlack);
            else
                left.text (tx, top + h - bh - 17, rt, fc::Rgb { 220, 220, 230 });
        }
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
    const std::string head = QString ("STEP %1  %2").arg (nrStep + 1).arg (s.on ? "ON" : "OFF").toStdString();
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
    left.text (8, 254, maschineShift ? "Shift + pads: 1 undo  2 redo  13 14 root  15 16 octave"
                                     : "4D, < >=choose  4D click=on/off  knobs=set  STEPS+pad=step", fc::Rgb { 120, 120, 130 });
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
