// Fuzzy John DAW Pulses — fenetre principale : la boite a rythmes (Drums 1, 19/12).
// Onglet Drums : le groupe choisi est la boite a rythmes (choix 1a) ; panneau Tempo (celui du projet), Shuffle
// (le Swing, choix 4a), Volume (du groupe), Kit, Length ; grille d'une mesure ou de toutes (« 1 bar / All », D1c).
// Clic : pas allume / eteint (velocite 100) ; Shift + clic : accent (127, choix 3a) ; glisser : cadre, Cmd + C / V.
// Maschine, bouton MACRO (choix 8a) : ecran DRUMS ; les pads = les 16 pas de la ligne choisie (D2a), Shift + pad :
// accent ; 4D : la ligne ; < > : la mesure. Les rythmes (Drums Pattern, A / B / FILL) : mw_drum_styles.cpp (Drums 2a).
// Licence : GPLv3.
#include "maschine_draw.h"

#include "drums_view.h"
#include "piano_roll.h"
#include "step_view.h"
#include "tracker_view.h"

using namespace maschinedraw;

namespace
{
constexpr int kDrumNormal = 100, kDrumAccent = 127;

// La liste des kits est relue a l'ouverture du menu (pas a chaque rafraichissement : c'est une lecture du disque)
struct KitCombo : QComboBox
{
    std::function<void()> beforeOpen;
    void showPopup() override
    {
        if (beforeOpen)
            beforeOpen();
        QComboBox::showPopup();
    }
};
}

// ------------------------------------------------------------------------------ l'onglet

QWidget* MainWindow::buildDrums()
{
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (6, 6, 6, 4);
    auto* panel = new QHBoxLayout;
    const auto labelled = [panel] (const QString& text, QWidget* w)
    {
        auto* box = new QVBoxLayout;
        auto* l = new QLabel (text);
        l->setObjectName ("hint");
        box->setSpacing (1);
        box->addWidget (l);
        box->addWidget (w);
        panel->addLayout (box);
    };
    drumsTempo = new QSpinBox;
    drumsTempo->setRange (bpmBox->minimum(), bpmBox->maximum());
    drumsTempo->setSuffix (" BPM");
    drumsTempo->setToolTip (tr ("Tempo of the project"));
    drumsSwing = new QSpinBox;
    drumsSwing->setRange (swingBox->minimum(), swingBox->maximum());
    drumsSwing->setSuffix (" %");
    drumsSwing->setToolTip (tr ("Shuffle: the swing of the project (every second 16th note a bit later)"));
    drumsVolume = new QSpinBox;
    drumsVolume->setRange (0, 127);
    drumsVolume->setToolTip (tr ("Volume of the group (as in the Mixer)"));
    auto* kitCombo = new KitCombo;
    kitCombo->beforeOpen = [this]
    {
        const QSignalBlocker b (drumsKit);
        drumsKit->clear();
        drumsKit->addItem (tr ("Choose a kit..."), QString());
        for (const QString& k : listKits())
            drumsKit->addItem (QFileInfo (k).fileName(), k);
        if (! ownKits().isEmpty())
        {
            drumsKit->insertSeparator (drumsKit->count());
            drumsKit->addItem (tr ("Delete Kit..."), QStringLiteral ("delete"));
        }
    };
    drumsKit = kitCombo;
    drumsKit->addItem (tr ("Choose a kit..."), QString());
    drumsKit->setMinimumWidth (170);
    drumsKit->setToolTip (tr ("Load a kit on the 16 pads of the group (Undo works)"));
    drumsLength = new QSpinBox;
    drumsLength->setRange (1, seq::kMaxRows);
    drumsLength->setSuffix (tr (" steps"));
    drumsLength->setToolTip (tr ("Length of the pattern (16 steps = 1 bar in 4/4)"));
    for (auto* w : std::initializer_list<QWidget*> { drumsTempo, drumsSwing, drumsVolume, drumsKit, drumsLength })
        w->setFocusPolicy (Qt::ClickFocus);
    labelled (tr ("Tempo"), drumsTempo);
    labelled (tr ("Shuffle"), drumsSwing);
    labelled (tr ("Volume"), drumsVolume);
    labelled (tr ("Kit"), drumsKit);
    labelled (tr ("Length"), drumsLength);
    drumsMeterBox = new QComboBox;                   // Drums 2d
    for (const auto& m : seq::kMeters)
        drumsMeterBox->addItem (m.name);
    drumsMeterBox->setFocusPolicy (Qt::ClickFocus);
    drumsMeterBox->setToolTip (tr ("Time signature of this pattern: the number of bars stays, each bar keeps its first beat. "
                                   "Notes beyond a shorter bar are removed (Undo, or choose the signature before again)."));
    connect (drumsMeterBox, &QComboBox::activated, this, [this] (int i)
    {
        if (! drumsRefuseLocked())
            drumsSetMeter (i);
        drumsRefresh();
    });
    labelled (tr ("Signature"), drumsMeterBox);
    panel->addSpacing (10);
    auto* bars = new QHBoxLayout;
    bars->setSpacing (3);
    drumsAll = new QPushButton (tr ("All"));
    drumsAll->setCheckable (true);
    drumsAll->setChecked (QSettings().value ("drums/all", false).toBool());
    drumsAll->setToolTip (tr ("All the bars (4 at most) or one bar at a time"));
    drumsAll->setFocusPolicy (Qt::NoFocus);
    for (int b = 0; b < seq::kMaxRows / 8; ++b)      // Drums 2d : 2/4 : 32 mesures au plus (16 boutons montres a la fois)
    {
        auto* button = new QPushButton (QString::number (b + 1));
        button->setCheckable (true);
        button->setFixedWidth (30);
        button->setFocusPolicy (Qt::NoFocus);
        button->setToolTip (tr ("Bar %1").arg (b + 1));
        connect (button, &QPushButton::clicked, this, [this, b] { drumsSetBar (b); });
        drumsBarButtons << button;
        bars->addWidget (button);
    }
    auto* barBox = new QVBoxLayout;
    auto* barLabel = new QLabel (tr ("Bar"));
    barLabel->setObjectName ("hint");
    barBox->setSpacing (1);
    barBox->addWidget (barLabel);
    auto* barRow = new QHBoxLayout;
    barRow->addWidget (drumsAll);
    barRow->addLayout (bars);
    barBox->addLayout (barRow);
    panel->addLayout (barBox);
    panel->addSpacing (10);
    drumsEditButton = new QPushButton (tr ("Edit"));   // Drums 1b : cadenas, comme celui du Piano Roll
    drumsEditButton->setCheckable (true);
    drumsEditButton->setObjectName ("keys");
    drumsEditButton->setFocusPolicy (Qt::NoFocus);
    drumsEditButton->setIconSize (QSize (14, 14));
    drumsEditButton->setToolTip (tr ("Lock open (Edit): the grid can be changed with the mouse.\n"
                                     "Lock closed: steps can be chosen and copied, nothing can be added, erased or pasted. "
                                     "The Maschine pads still write steps."));
    drumsEditButton->setChecked (QSettings().value ("drums/edit", true).toBool());
    drumsEditButton->setIcon (lockIcon (drumsEditButton->isChecked()));
    connect (drumsEditButton, &QPushButton::toggled, this, [this] (bool open)
    {
        drumsEditButton->setIcon (lockIcon (open));
        QSettings().setValue ("drums/edit", open);
    });
    auto* lockBox = new QVBoxLayout;
    auto* lockLabel = new QLabel (" ");
    lockLabel->setObjectName ("hint");
    lockBox->setSpacing (1);
    lockBox->addWidget (lockLabel);
    lockBox->addWidget (drumsEditButton);
    panel->addLayout (lockBox);
    panel->addStretch (1);
    col->addLayout (panel);
    col->addWidget (buildDrumStyles());              // Drums 2a : styles, A / B / FILL

    drumsView = new DrumsView (sequencer, state);
    drumsView->soundName = [this] (int pad) { return padName (state.group, pad); };
    drumsView->roleOf = [this] (int pad) { return drumsRole (pad); };   // Drums 2c1
    drumsView->accentColor = [this] { return groupColor (state.group); };
    drumsView->setAll (drumsAll->isChecked());
    drumsView->showRoles = [this] { return state.groupPads[(size_t) state.group].roles; };
    // Drums 1a (choix B1a) : au-dessus des noms : roles (01 Kick...) montres ou non, pour ce groupe (projet)
    drumsRolesButton = new QPushButton (tr ("Drums Roles"), drumsView);   // A2b (20/12) : avant « Roles »
    drumsRolesButton->setCheckable (true);
    drumsRolesButton->setFocusPolicy (Qt::NoFocus);
    drumsRolesButton->setGeometry (6, 2, 100, 22);
    drumsRolesButton->setStyleSheet ("QPushButton { padding: 0 6px; font-size: 11px; }");
    drumsRolesButton->setToolTip (tr ("Show the drum roles (01 Kick, 02 Snare...) for this group; off: the sound names (a grid of samples)"));
    connect (drumsRolesButton, &QPushButton::toggled, this, [this] (bool on)
    {
        state.groupPads[(size_t) state.group].roles = on;
        drumsView->update();
        refreshTrackNames();                         // TP1
        refreshMaschine();
    });
    col->addWidget (drumsView, 1);
    auto* hint = new QLabel (tr ("Click: step on / off.  Shift + click: accent.  Drag: select, then %1+C / %1+V, Delete.  "
                                 "The chosen group is the drum machine.  Maschine: MACRO.")
#ifdef Q_OS_MACOS
                                 .arg ("Cmd"));
#else
                                 .arg ("Ctrl"));
#endif
    hint->setObjectName ("hint");
    col->addWidget (hint);

    connect (drumsTempo, &QSpinBox::valueChanged, this, [this] (int v) { if (bpmBox->value() != v) bpmBox->setValue (v); });
    connect (bpmBox, &QSpinBox::valueChanged, this, [this] (int v) { QSignalBlocker b (drumsTempo); drumsTempo->setValue (v); });
    connect (drumsSwing, &QSpinBox::valueChanged, this, [this] (int v) { if (swingBox->value() != v) swingBox->setValue (v); });
    connect (swingBox, &QSpinBox::valueChanged, this, [this] (int v) { QSignalBlocker b (drumsSwing); drumsSwing->setValue (v); });
    connect (drumsLength, &QSpinBox::valueChanged, this, [this] (int v) { if (lengthBox->value() != v) lengthBox->setValue (v); drumsRefresh(); });
    connect (lengthBox, &QSpinBox::valueChanged, this, [this] (int v) { QSignalBlocker b (drumsLength); drumsLength->setValue (v); drumsRefresh(); });
    connect (drumsVolume, &QSpinBox::valueChanged, this, [this] (int v)
    {
        state.groupVolume[(size_t) state.group] = v;
        updateMixers();
    });
    connect (drumsKit, &QComboBox::activated, this, [this] (int i)
    {
        const QString folder = drumsKit->itemData (i).toString();
        if (folder == "delete")
            QTimer::singleShot (0, this, [this] { deleteKit(); });   // la liste se ferme d'abord
        else if (! folder.isEmpty())
            loadKit (folder);
        drumsRefresh();
    });
    connect (drumsAll, &QPushButton::toggled, this, [this] (bool on)
    {
        QSettings().setValue ("drums/all", on);
        drumsView->setAll (on);
        drumsRefresh();
    });
    connect (drumsView, &DrumsView::stepClicked, this, [this] (int pad, int step, bool accent)
    {
        if (! drumsRefuseLocked())                   // Drums 1b : cadenas (la souris seulement)
            drumsToggle (pad, step, accent);
    });
    connect (drumsView, &DrumsView::menuRequested, this, &MainWindow::drumsMenu);
    connectDrumSounds();                             // C2 : M / S, menu du nom, fichiers glisses
    connect (drumsView, &DrumsView::copyRequested, this, &MainWindow::drumsCopy);
    connect (drumsView, &DrumsView::pasteRequested, this, &MainWindow::drumsPaste);
    connect (drumsView, &DrumsView::deleteRequested, this, &MainWindow::drumsDelete);
    connect (drumsView, &DrumsView::padChosen, this, [this] (int pad)
    {
        drumsView->selectedPad = pad;
        drumsHear (pad, kDrumNormal);
        drumsView->update();
        refreshMaschine();
    });
    return page;
}

void MainWindow::drumsRefresh()
{
    if (! drumsView)
        return;
    const QSignalBlocker b1 (drumsTempo), b2 (drumsSwing), b3 (drumsVolume), b4 (drumsLength);
    drumsTempo->setValue (bpmBox->value());
    drumsSwing->setValue (swingBox->value());
    drumsVolume->setValue (state.groupVolume[(size_t) state.group]);
    drumsLength->setValue (sequencer.patternLength (state.group));
    drumsMeterBox->setCurrentIndex (sequencer.patternMeter (state.group));
    drumsKit->setCurrentIndex (0);
    drumsStylesRefresh();                            // Drums 2a
    {
        const QSignalBlocker b5 (drumsRolesButton);
        drumsRolesButton->setChecked (state.groupPads[(size_t) state.group].roles);
    }
    drumsBars();
}

void MainWindow::drumsBars()
{
    const int bars = drumsView->bars();
    if (drumsView->currentBar() >= bars)
        drumsView->setBar (bars - 1);
    const bool all = drumsView->showsAll();
    for (int b = 0; b < drumsBarButtons.size(); ++b)
    {
        // « All » : un bouton par bloc de 4 mesures (s'il y en a plus de 4)
        const bool visible = all ? bars > 4 && b % 4 == 0 && b < bars : bars > 1 && b < bars && b / 16 == drumsView->currentBar() / 16;
        drumsBarButtons[b]->setVisible (visible);
        drumsBarButtons[b]->setText (all ? QString ("%1-%2").arg (b + 1).arg (std::min (bars, b + 4)) : QString::number (b + 1));
        drumsBarButtons[b]->setFixedWidth (all ? 44 : 30);
        drumsBarButtons[b]->setChecked (all ? b / 4 == drumsView->currentBar() / 4 : b == drumsView->currentBar());
    }
    drumsView->update();
}

void MainWindow::drumsSetBar (int bar)
{
    bar = std::clamp (bar, 0, drumsView->bars() - 1);
    if (bar != drumsView->currentBar())
        drumsPage = 0;
    drumsView->setBar (bar);
    drumsBars();
    refreshMaschine();
}

// ------------------------------------------------------------------------------ changer les pas

int MainWindow::drumsPageNow() const
{
    return drumsView->barSteps() > 16 ? std::clamp (drumsPage, 0, 1) : 0;
}

void MainWindow::drumsFollow (int row)
{
    const int n = drumsView->barSteps(), bar = row / n, page = n > 16 ? row % n / 16 : 0;
    if (bar != drumsView->currentBar() && (! drumsView->showsAll() || bar / 4 != drumsView->currentBar() / 4))
        drumsSetBar (bar);
    if (page != drumsPageNow() && bar == drumsView->currentBar())
    {
        drumsPage = page;
        refreshMaschine();
    }
}

void MainWindow::drumsSetMeter (int meter)
{
    const int g = state.group, slot = sequencer.currentPattern (g);
    meter = std::clamp (meter, 0, (int) seq::kMeters.size() - 1);
    const seq::Pattern now = sequencer.pattern (g);
    if (meter == now.meter)
        return;
    // Plusieurs signatures de suite (encodeur) : chacune part des notes d'origine, rien ne se perd en passant par 2/4 ;
    // un seul Undo. Une modification du pattern entre deux : on repart de la.
    const bool same = meterSeries && meterSeries->group == g && meterSeries->slot == slot && meterSeries->after == now;
    if (! same)
    {
        meterSeries = std::make_unique<MeterSeries>();
        meterSeries->group = g;
        meterSeries->slot = slot;
        meterSeries->before = now;
        remember (g);
    }
    const seq::Pattern& from = meterSeries->before;
    meterSeries->after = meter == from.meter ? from : seq::Sequencer::withMeter (from, meter);
    sequencer.setPattern (g, meterSeries->after);
    drumsView->selPad0 = -1;
    showPatternState();                              // Length, partout
    drumsRefresh();
    drumsEdited();
    toast (QString ("SIGNATURE %1").arg (seq::kMeters[(size_t) meter].name));
}

void MainWindow::drumsEdited()
{
    patternView->update();
    pianoRoll->update();
    stepView->update();
    tracker->update();
    rollTracker->update();
    if (drumsView)
        drumsView->update();
    refreshMaschine();
}

void MainWindow::drumsHear (int pad, int velocity)
{
    // On entend le pas pose (a l'arret seulement : en lecture, le pattern le joue deja). Pas enregistre en REC.
    const int g = state.group;
    const size_t i = (size_t) state.index (g, pad);
    if (transport->playing() || ! state.audible (g, pad) || ! state.hasInstrument[i])
        return;
    engine->hit (pad, velocity, state.pitched (g, pad, state.padNote (g, pad)), g, state.held (g, pad), state.releaseMs[i],
                 150, state.effSynth (g, pad), state.pan (g, pad), state.poly (g, pad));
}

void MainWindow::drumsToggle (int pad, int step, bool accent)
{
    const int g = state.group;
    if (step < 0 || step >= sequencer.patternLength (g) || pad < 1 || pad > 16)
        return;
    const seq::Cell old = sequencer.pattern (g).rows[(size_t) step][(size_t) (pad - 1)];
    remember (g);
    seq::Cell c;
    if (old.empty())                                 // vide : un pas (Shift : accentue)
        c = { state.padNote (g, pad), accent ? kDrumAccent : kDrumNormal, 1, 0 };
    else if (accent)                                 // Shift sur un pas : normal <-> accent
    {
        c = old;
        c.velocity = old.velocity >= 120 ? kDrumNormal : kDrumAccent;
    }
    // sinon : le pas s'eteint (c vide)
    sequencer.setCell (g, step, pad - 1, c);
    drumsView->selectedPad = pad;
    if (! c.empty())
        drumsHear (pad, c.velocity);
    drumsEdited();
}

void MainWindow::drumsCopy()
{
    if (drumsView->selPad0 < 0)
    {
        statusBar()->showMessage (tr ("Drag over steps first to choose what to copy."), 2500);
        return;
    }
    const int g = state.group;
    const seq::Pattern pat = sequencer.pattern (g);
    const int p0 = std::min (drumsView->selPad0, drumsView->selPad1), p1 = std::max (drumsView->selPad0, drumsView->selPad1);
    const int s0 = std::min (drumsView->selStep0, drumsView->selStep1), s1 = std::max (drumsView->selStep0, drumsView->selStep1);
    drumsClip.clear();
    for (int p = p0; p <= p1; ++p)
        for (int s = s0; s <= s1 && s < seq::kMaxRows; ++s)
            drumsClip << DrumsClipCell { p - p0, s - s0, pat.rows[(size_t) s][(size_t) (p - 1)] };
    statusBar()->showMessage (tr ("%1 steps copied (%2 sounds x %3 steps). Click where they go, then paste.")
                                  .arg (drumsClip.size()).arg (p1 - p0 + 1).arg (s1 - s0 + 1), 3000);
}

void MainWindow::drumsPaste()
{
    if (drumsClip.isEmpty() || drumsRefuseLocked())
        return;
    const int g = state.group, len = sequencer.patternLength (g);
    const int p0 = drumsView->selPad0 >= 0 ? std::min (drumsView->selPad0, drumsView->selPad1) : drumsView->anchorPad;
    const int s0 = drumsView->selPad0 >= 0 ? std::min (drumsView->selStep0, drumsView->selStep1) : drumsView->anchorStep;
    remember (g);
    for (const DrumsClipCell& k : drumsClip)
    {
        const int p = p0 + k.pad, s = s0 + k.step;
        if (p >= 1 && p <= 16 && s >= 0 && s < len)
        {
            seq::Cell c = k.cell;
            if (! c.empty())
                c.note = state.padNote (g, p);       // la note du pad d'arrivee
            sequencer.setCell (g, s, p - 1, c);
        }
    }
    drumsEdited();
}

void MainWindow::drumsDelete()
{
    if (drumsView->selPad0 < 0 || drumsRefuseLocked())
        return;
    const int g = state.group;
    remember (g);
    for (int p = std::min (drumsView->selPad0, drumsView->selPad1); p <= std::max (drumsView->selPad0, drumsView->selPad1); ++p)
        for (int s = std::min (drumsView->selStep0, drumsView->selStep1); s <= std::max (drumsView->selStep0, drumsView->selStep1); ++s)
            if (s < sequencer.patternLength (g))
                sequencer.setCell (g, s, p - 1, {});
    drumsEdited();
}

// ------------------------------------------------------------------------------ Maschine : MACRO = DRUMS

void MainWindow::drumsPressed()
{
    if (maschineMode == ModeDrums)
    {
        setMaschineMode (ModeNone);
        return;
    }
    if (stepMode)                                    // STEP faisait la meme chose : il laisse la place
        setStepMode (false);
    drumsWide = QSettings().value ("drums/wide", true).toBool();
    drumsStyleList = false;                          // Drums 2a
    drumsRefresh();
    setMaschineMode (ModeDrums);
}

void MainWindow::drumsPad (int pad)
{
    const int inBar = drumsPageNow() * 16 + stepOfPad (pad), step = drumsView->currentBar() * drumsView->barSteps() + inBar;
    if (inBar >= drumsView->barSteps())              // Drums 2d : 3/4 : 12 pads
    {
        toast (QString ("%1: %2 steps in a bar").arg (seq::kMeters[(size_t) sequencer.patternMeter (state.group)].name).arg (drumsView->barSteps()));
        return;
    }
    if (step >= sequencer.patternLength (state.group))
    {
        toast ("Beyond the length of the pattern");
        return;
    }
    drumsToggle (drumsView->selectedPad, step, maschineShift);   // Shift + pad : accent
}

void MainWindow::drumsMove (int n)
{
    if (drumsStyleList)                              // Drums 2a : la liste des styles
    {
        drumsStyleSel = std::clamp (drumsStyleSel + n, 0, drumsStyleCount() - 1);
        refreshMaschine();
        return;
    }
    drumsView->selectedPad = std::clamp (drumsView->selectedPad + n, 1, 16);
    drumsView->update();
    refreshMaschine();
}

bool MainWindow::drumsModeButton (const QString& name)
{
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (drumsSoundButton (name))                     // C2 : Shift + 2 LOAD, 3 RESET, 4 EMPTY
    {
        refreshMaschine();
        return true;
    }
    if (drumsStyleButton (name))                     // Drums 2a : 5 A, 6 B, 7 FILL, 8 STYLE ; clic du 4D : charger
    {
        refreshMaschine();
        return true;
    }
    if (name == "screen_1")                          // Drums 1a (choix A3a) : 32 STEPS <-> 16 SOUNDS
    {
        drumsWide = ! drumsWide;
        QSettings().setValue ("drums/wide", drumsWide);
        toast (drumsWide ? "32 STEPS: 8 sounds, 2 bars" : "16 SOUNDS: 1 bar");
    }
    else if (name == "nav_up" || name == "nav_down")
        drumsMove (name == "nav_down" ? 1 : -1);
    else if (name == "nav_prev" || name == "nav_next")   // < > : la mesure
    {
        drumsView->setAll (false);                   // la Maschine montre une mesure
        if (drumsAll)
            drumsAll->setChecked (false);
        const bool next = name == "nav_next", isLong = drumsView->barSteps() > 16;
        if (isLong && drumsPageNow() == (next ? 0 : 1))   // Drums 2d : d'abord l'autre partie de la mesure
        {
            drumsPage = next ? 1 : 0;
            refreshMaschine();
        }
        else
        {
            const int bar = drumsView->currentBar();
            drumsSetBar (bar + (next ? 1 : -1));
            if (isLong && ! next && drumsView->currentBar() != bar)
                drumsPage = 1;                       // en arriere : la fin de la mesure d'avant
        }
        toast (QString ("BAR %1/%2").arg (drumsView->currentBar() + 1).arg (drumsView->bars())
               + (isLong ? QString ("  STEPS %1").arg (drumsPageNow() ? QString ("17-%1").arg (drumsView->barSteps()) : "1-16") : QString()));
    }
    refreshMaschine();
    return true;
}

void MainWindow::paintDrumsLights (fc::Mk3Lights& l) const
{
    const int g = state.group, hue = groupHue (g), pad0 = drumsView->selectedPad - 1;
    const int perBar = drumsView->barSteps(), page = drumsPageNow();   // Drums 2d
    const int first = drumsView->currentBar() * perBar + page * 16, len = sequencer.patternLength (g);
    const seq::Pattern pat = sequencer.pattern (g);
    for (int p = 1; p <= 16; ++p)                    // les pads : les pas de la ligne choisie
    {
        const int s = first + stepOfPad (p);
        if (muteHeld || soloHeld)                    // C2b : MUTE / SOLO tenu : les pads sont les sons ; blanc : deja coupe / solo
        {
            const size_t i = (size_t) state.index (g, p);
            const bool on = soloHeld ? state.soundSolo[i].load() : state.soundMute[i].load();
            if (on)
                l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
            else
                l.setPad (p, hue, state.hasInstrument[i] ? fc::Shade::Dim : fc::Shade::Off);
        }
        else if (page * 16 + stepOfPad (p) >= perBar || s >= len)
            l.setPad (p, hue, fc::Shade::Off);
        else if (transport->playing() && s == stepPlayRow)
            l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
        else
            l.setPad (p, hue, pat.rows[(size_t) s][(size_t) pad0].empty() ? fc::Shade::Off : fc::Shade::Bright);
    }
    l.setButton ("macro", fc::Shade::Bright);
    l.setButton ("screen_1", fc::Shade::Dim);        // Drums 1a : 32 STEPS / 16 SOUNDS
    for (const char* b : { "screen_2", "screen_3", "screen_4" })   // C2 : LOAD, RESET, EMPTY (Shift tenu)
        l.setButton (b, maschineShift ? fc::Shade::Dim : fc::Shade::Off);
    int variant = -1;                                // Drums 2a : A / B / FILL (vif : choisi), STYLE
    const std::string base = drumsBase (&variant);
    for (int v = 0; v < 3; ++v)
        l.setButton (QString ("screen_%1").arg (v + 5).toStdString(),
                     v == variant ? (drumsOnce() && ! modeBlink ? fc::Shade::Dim : fc::Shade::Bright) : v == 2 && drumsOnce() ? fc::Shade::Bright : drumsVariantSlot (base, v) >= 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_8", drumsStyleList ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("nav_prev", drumsView->currentBar() > 0 || page > 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", drumsView->currentBar() + 1 < drumsView->bars() || (perBar > 16 && page == 0) ? fc::Shade::Dim : fc::Shade::Off);
}

QString MainWindow::drumsRowName (int pad, bool shortName) const
{
    // Role (01 Kick...) ou, roles caches (bouton Roles), le nom du son
    const QString role = state.groupPads[(size_t) state.group].roles ? drumsRole (pad) : QString();
    const QString name = role.isEmpty() ? padName (state.group, pad) : role;   // Drums 2c1 : role du kit
    return shortName ? name.left (13) : name;
}

bool MainWindow::drumsKnob (int index, int delta)
{
    // Encodeur 1 (choix A1a) : sons 1-8 / 9-16 (la ligne choisie passe sur l'autre page). Les autres : comme avant
    if (maschineMode == ModeDrums && index == 1)     // Drums 2d : encodeur 2 : la signature
    {
        if (const int n = knobUnits (index, delta, keyStepCounts()); n != 0)
            drumsSetMeter (sequencer.patternMeter (state.group) + n);
        return true;
    }
    if (maschineMode != ModeDrums || index != 0)
        return false;
    drumsKnobAcc += delta;
    const int n = drumsKnobAcc / 12;
    drumsKnobAcc %= 12;
    if (n)
    {
        const int page = std::clamp ((drumsView->selectedPad - 1) / 8 + (n > 0 ? 1 : -1), 0, 1);
        drumsView->selectedPad = page * 8 + (drumsView->selectedPad - 1) % 8 + 1;
        drumsView->update();
        refreshMaschine();
    }
    return true;
}

void MainWindow::paintDrumsHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    // 32 STEPS (Drums 1a) : 8 sons (page de la ligne choisie) ; ecran gauche : noms + 1re mesure de la paire,
    // ecran droit : 2e mesure + reperes. 16 SOUNDS (Drums 1) : 8 sons par ecran, une mesure.
    const int g = state.group, len = sequencer.patternLength (g), bars = drumsView->bars(), cur = drumsView->currentBar();
    const seq::Pattern pat = sequencer.pattern (g);
    const bool wide = drumsWide;
    const int page = (drumsView->selectedPad - 1) / 8;
    // Drums 2d : perBar pas par mesure ; plus de 16 (5/4, 9/8, 12/8) : une mesure sur les deux ecrans en 32 STEPS
    const int meter = sequencer.patternMeter (g), perBar = seq::kMeters[(size_t) meter].steps, page16 = drumsPageNow();
    const bool isLong = perBar > 16;
    const int offset = isLong ? (wide ? half : page16) * 16 : 0;     // 1er pas de cet ecran, dans sa mesure
    const int columns = std::min (16, perBar - offset);
    const int first = isLong ? cur * perBar + offset : wide ? (cur / 2 * 2 + half) * perBar : cur * perBar;
    const auto stepX = [&] (int k) { return k * 22 + (seq::beatOf (meter, offset + k) - seq::beatOf (meter, offset)) * 2; };
    const int x0 = wide && half == 1 ? 4 : 116;      // ecran droit en 32 STEPS : pas de colonne des noms
    const bool showToast = QDateTime::currentMSecsSinceEpoch() < toastUntil;   // message de 2 s : dans le bandeau droit
    const QString legend = wide ? "32 STEPS" : "16 SOUNDS";
    // Drums 2a : A / B / FILL / STYLE prennent le bandeau droit : la mesure et les messages passent a gauche
    if (half == 0)
        bar (c, showToast ? toastText.left (43) : "DRUMS  " + groupTitle (state, g),
             showToast ? QString() : QString ("%1  BAR %2/%3").arg (seq::kMeters[(size_t) meter].name).arg (cur + 1).arg (bars), maschineShift ? QStringList { legend, "LOAD", "RESET", "EMPTY" } : QStringList { legend, "", "", "" }, 0, acc);   // C2
    else
    {
        int variant = -1;
        const std::string base = drumsBase (&variant);
        const auto name = [&] (int v, const char* text) { return drumsVariantSlot (base, v) >= 0 ? QString (text) : QString(); };
        bar (c, "", "", { name (0, "A"), name (1, "B"), name (2, maschineShift ? "FILL LOOP" : "FILL"), drumsStyleList ? "CLOSE" : "STYLE" },
             (drumsOnce() ? 4 | (variant >= 0 && modeBlink ? 1 << variant : 0) : variant >= 0 ? 1 << variant : 0) | (drumsStyleList ? 8 : 0), acc);
        if (drumsStyleList)
        {
            paintDrumStyles (c, acc);
            return;
        }
    }
    // tete de lecture : une fine bande au-dessus des pas (peu de lignes a renvoyer a la Maschine)
    if (transport->playing() && stepPlayRow >= first && stepPlayRow < first + columns)
    {
        const int k = stepPlayRow - first;
        c.fillRect (x0 + stepX (k), 28, 18, 3, fc::kWhite);
    }
    if (wide && (isLong ? half == page16 : first / perBar == cur && bars > 1))   // la mesure des pads (choix A2a) : encadree
        c.frameRect (x0 - 3, 31, stepX (columns - 1) + 18 + 6, 238, rgb (acc), 1);
    for (int i = 0; i < 8; ++i)
    {
        const int pad = (wide ? page * 8 : half * 8) + i + 1, y = 33 + i * 29;
        const bool chosen = pad == drumsView->selectedPad;
        const char tag = state.soundTag (g, pad);     // C2 : 'M' coupe, 'S' solo, 'm' muet a cause d'un solo ailleurs
        const bool silent = tag == 'M' || tag == 'm';
        const bool has = state.hasInstrument[(size_t) state.index (g, pad)] && ! silent;
        if (x0 > 100)                                // colonne des noms
        {
            const bool white = tag == 'M';           // C2b : son coupe : case blanche (la ligne choisie garde un cadre)
            c.fillRect (2, y, 108, 25, white ? fc::kWhite : chosen ? rgb (acc) : fc::Rgb { 30, 30, 38 });
            if (white && chosen)
                c.frameRect (2, y, 108, 25, rgb (acc), 3);
            const bool mark = tag == 'M' || tag == 'S';   // C2 : la lettre, au bout du nom
            c.text (6, y + 5, drumsRowName (pad, true).left (mark ? 10 : 13).toStdString(), chosen || white ? fc::kBlack : has ? fc::kWhite : kGrey);
            if (mark)
            {
                c.fillRect (92, y + 4, 16, 18, tag == 'M' ? fc::Rgb { 230, 70, 70 } : fc::Rgb { 240, 200, 40 });
                c.text (96, y + 5, std::string (1, tag), fc::kBlack);
            }
        }
        else if (chosen)                             // ecran droit : la ligne choisie marquee a gauche
            c.fillRect (0, y + 3, 2, 19, rgb (acc));
        for (int k = 0; k < columns; ++k)
        {
            const int s = first + k, x = x0 + stepX (k);
            const seq::Cell& cell = pat.rows[(size_t) std::min (s, seq::kMaxRows - 1)][(size_t) (pad - 1)];
            const bool on = s < len && ! cell.empty();
            const bool odd = meter != seq::kMeter44 && seq::beatOf (meter, offset + k) % 2;   // Drums 2d : un temps sur deux plus sombre
            const fc::Rgb ink = s >= len ? fc::Rgb { 22, 22, 26 } : ! on ? (odd ? (chosen ? fc::Rgb { 58, 58, 68 } : fc::Rgb { 38, 38, 46 }) : chosen ? fc::Rgb { 78, 78, 90 } : fc::Rgb { 60, 60, 70 })
                              : silent ? (cell.velocity >= 120 ? fc::Rgb { 140, 140, 148 } : fc::Rgb { 104, 104, 112 })   // C2 : muet : gris
                              : cell.velocity >= 120 ? rgb (acc.lighter (150)) : rgb (acc.darker (110));
            c.fillRect (x, y + 3, 18, 19, ink);
        }
    }
    if (half == 0 && showToast && maschineShift)     // C2 : Shift tenu : le bandeau est pris, le message passe en bas
    {
        c.fillRect (0, 250, 480, 22, fc::Rgb { 30, 30, 38 });
        c.text (8, 253, toastText.left (58).toStdString(), rgb (acc));
    }
    if (wide && half == 1)                           // reperes, a droite des pas
    {
        const int pair = cur / 2 * 2;
        c.text (364, 40, (isLong ? QString ("BAR %1").arg (cur + 1) : QString ("BARS %1-%2").arg (pair + 1).arg (std::min (bars, pair + 2))).toStdString(), fc::kWhite);
        c.text (364, 58, QString ("SOUNDS %1-%2").arg (page * 8 + 1).arg (page * 8 + 8).toStdString(), fc::kWhite);
        c.text (364, 92, "4D: sound", kSoft);
        c.text (364, 108, "Enc1: 1-8/9-16", kSoft);
        c.text (364, 124, "< >: bar", kSoft);
        c.text (364, 140, (muteHeld || soloHeld ? QString (soloHeld ? "Pads: SOLO" : "Pads: MUTE") : isLong ? page16 ? QString ("Pads: 17-%1").arg (perBar) : QString ("Pads: 1-16") : QString ("Pads: bar %1").arg (cur + 1)).toStdString(), rgb (acc));
        c.text (364, 196, QString ("Enc2: %1").arg (seq::kMeters[(size_t) meter].name).toStdString(), fc::kWhite);
        c.text (364, 156, "Shift+pad:", kSoft);
        c.text (364, 170, " accent", kSoft);
    }
}

// ------------------------------------------------------------------------------ groupes vides (E1c)

bool MainWindow::groupEmpty (int g) const
{
    // 31/12 : un groupe au MIDI OUT a hasInstrument partout (l'instrument externe joue meme ses sons vides) et restait allume,
    // dans tous les morceaux (reglage de l'ordinateur) : pour lui, seuls comptent ses propres sons et ses notes
    const bool midi = engine->midiOutChannel (g) > 0;
    for (int p = 1; p <= 16; ++p)
        if ((! midi && state.hasInstrument[(size_t) state.index (g, p)]) || ! state.samples[(size_t) state.index (g, p)].isEmpty()
            || state.effSynth (g, p) != 0)
            return false;
    return ! sequencer.groupHasNotes (g);
}

// ------------------------------------------------------------------------------ vitesse des encodeurs (K1a, K2a)

int MainWindow::knobUnits (int index, int delta, int counts)
{
    if (index < 0 || index >= (int) knobAcc.size() || counts <= 1)
        return delta;
    int& acc = knobAcc[(size_t) index];
    if ((acc > 0 && delta < 0) || (acc < 0 && delta > 0))
        acc = 0;                                     // changement de sens : on repart de zero (pas de retard)
    acc += delta;
    const int n = acc / counts;
    acc -= n * counts;
    return n;
}

int MainWindow::encoderSpeed (int which)
{
    which = std::clamp (which, 0, 1);
    int& v = encSpeed[(size_t) which];
    if (v < 0)
        v = std::clamp (QSettings().value (which == 0 ? "maschine/soundEncoderSpeed" : "maschine/editEncoderSpeed", 1).toInt(), 0, 2);
    return v;
}

void MainWindow::setEncoderSpeed (int which, int speed)
{
    which = std::clamp (which, 0, 1);
    encSpeed[(size_t) which] = std::clamp (speed, 0, 2);
    QSettings().setValue (which == 0 ? "maschine/soundEncoderSpeed" : "maschine/editEncoderSpeed", encSpeed[(size_t) which]);
}

int MainWindow::valueKnobUnits (int index, int delta, bool pitch)
{
    // A1b : mesure du 20/12 : ~800 crans par tour. Volume, Pan, Cutoff (128 pas) : Slow ~6 tours, Normal ~4, Fast ~2,5 ;
    // Pitch (crans par demi-ton) : 100 / 67 / 42 ; Shift : 4 fois plus fin (Pitch : 2 fois)
    static constexpr int kValue[3] { 38, 25, 16 }, kPitch[3] { 100, 67, 42 };
    const int speed = encoderSpeed (0);
    int counts = pitch ? kPitch[speed] : kValue[speed];
    if (maschineShift)
        counts *= pitch ? 2 : 4;
    return knobUnits (index, delta, counts);
}

float MainWindow::paramsStep()
{
    // A1b : Edit / PARAMS continus (~800 crans par tour) : Slow = 2 tours, Normal = 1 tour, Fast = un demi-tour ;
    // Shift : 5 fois plus fin
    const int speed = encoderSpeed (1);
    const float counts = speed == 0 ? 1600.0f : speed == 2 ? 400.0f : 800.0f;
    return 1.0f / (counts * (maschineShift ? 5.0f : 1.0f));
}

// ------------------------------------------------------------------------------ cadenas et clic droit (Drums 1b)

bool MainWindow::drumsLocked() const
{
    return drumsEditButton && ! drumsEditButton->isChecked();
}

bool MainWindow::drumsRefuseLocked()
{
    if (! drumsLocked())
        return false;
    statusBar()->showMessage (tr ("Drums: the grid is locked. Click Edit (the lock) to change it."), 2500);
    return true;
}

void MainWindow::drumsFill (int pad, int every, int fromStep)
{
    // La mesure affichee (choix R1a ; « All » : les mesures affichees). every 0 : la ligne se vide.
    // A4b (22/12) : les pas suivent le pas clique (fromStep), avant et apres lui : clic sur le pas 2,
    // « every 2 » = 2, 4, 6... (avant : toujours a partir du 1er pas de la mesure)
    const int g = state.group, len = sequencer.patternLength (g);
    if (fromStep < 0)
        fromStep = drumsView->firstStep();
    remember (g);
    for (int k = 0; k < drumsView->shownSteps(); ++k)
    {
        const int s = drumsView->firstStep() + k;
        if (s >= len)
            break;
        const bool on = every > 0 && ((s - fromStep) % every + every) % every == 0;
        const seq::Cell old = sequencer.pattern (g).rows[(size_t) s][(size_t) (pad - 1)];
        if (on && ! old.empty())
            continue;                                // un pas deja la (accent compris) : garde
        sequencer.setCell (g, s, pad - 1, on ? seq::Cell { state.padNote (g, pad), kDrumNormal, 1, 0 } : seq::Cell {});
    }
    drumsEdited();
}

void MainWindow::drumsAccent (bool on)
{
    if (drumsView->selPad0 < 0)
        return;
    const int g = state.group;
    remember (g);
    for (int p = std::min (drumsView->selPad0, drumsView->selPad1); p <= std::max (drumsView->selPad0, drumsView->selPad1); ++p)
        for (int s = std::min (drumsView->selStep0, drumsView->selStep1); s <= std::max (drumsView->selStep0, drumsView->selStep1); ++s)
        {
            if (s >= sequencer.patternLength (g))
                continue;
            seq::Cell c = sequencer.pattern (g).rows[(size_t) s][(size_t) (p - 1)];
            if (c.empty())
                continue;
            c.velocity = on ? kDrumAccent : kDrumNormal;
            sequencer.setCell (g, s, p - 1, c);
        }
    drumsEdited();
}

void MainWindow::drumsMenu (int pad, int step, const QPoint& at)
{
    // Comme le Piano Roll : sans selection (ou hors de la selection), le menu agit sur la case sous la souris
    const bool inside = drumsView->selPad0 >= 0
                     && pad >= std::min (drumsView->selPad0, drumsView->selPad1) && pad <= std::max (drumsView->selPad0, drumsView->selPad1)
                     && step >= std::min (drumsView->selStep0, drumsView->selStep1) && step <= std::max (drumsView->selStep0, drumsView->selStep1);
    if (! inside)
    {
        drumsView->selPad0 = drumsView->selPad1 = pad;
        drumsView->selStep0 = drumsView->selStep1 = step;
    }
    drumsView->anchorPad = pad;
    drumsView->anchorStep = step;
    drumsView->update();
    const bool locked = drumsLocked();
    const seq::Cell cell = sequencer.pattern (state.group).rows[(size_t) step][(size_t) (pad - 1)];
    const QString row = drumsRowName (pad, false);
    QMenu menu (this);
    auto* copy = menu.addAction (tr ("Copy"));
    auto* cut = menu.addAction (tr ("Cut"));
    auto* paste = menu.addAction (tr ("Paste here"));
    auto* erase = menu.addAction (tr ("Delete"));
    cut->setEnabled (! locked);
    erase->setEnabled (! locked);
    paste->setEnabled (! drumsClip.isEmpty() && ! locked);
    menu.addSeparator();
    auto* fill1 = menu.addAction (tr ("Fill %1: every step").arg (row));
    auto* fill2 = menu.addAction (tr ("Fill %1: every 2 steps").arg (row));
    auto* fill4 = menu.addAction (tr ("Fill %1: every 4 steps").arg (row));
    auto* clear = menu.addAction (tr ("Clear %1").arg (row));
    menu.addSeparator();
    auto* accent = menu.addAction (tr ("Accent"));
    auto* plain = menu.addAction (tr ("Remove accent"));
    menu.addSeparator();
    auto* options = menu.addAction (tr ("Note Options..."));
    options->setEnabled (! cell.empty() && ! locked);
    for (auto* a : { fill1, fill2, fill4, clear, accent, plain })
        a->setEnabled (! locked);
    QAction* chosen = menu.exec (at);
    if (chosen == copy || chosen == cut)
        drumsCopy();
    if (chosen == cut || chosen == erase)
        drumsDelete();
    else if (chosen == paste)
    {
        drumsView->selPad0 = -1;                     // le collage part de la case cliquee
        drumsPaste();
    }
    else if (chosen == fill1 || chosen == fill2 || chosen == fill4)
        drumsFill (pad, chosen == fill1 ? 1 : chosen == fill2 ? 2 : 4, step);   // A4b : depuis le pas clique
    else if (chosen == clear)
        drumsFill (pad, 0);
    else if (chosen == accent || chosen == plain)
        drumsAccent (chosen == accent);
    else if (chosen == options)
    {
        noteOptions (step, pad - 1);
        drumsEdited();
    }
    if (chosen == nullptr && ! inside)
        drumsView->selPad0 = -1;                     // menu ferme sans choix : rien ne change
    drumsView->update();
}
