// Fuzzy John DAW Pulses — fenetre principale : Scenes, gestionnaire de patterns, Song, Maschine en mode ARRANGER, colonne des groupes, Scene Grid.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "elided_label.h"
#include "main_window_local.h"

#include <QPainterPath>
#include <QTextDocumentFragment>

void MainWindow::patternsChanged()
{
    if (songSceneListRefresh)
        songSceneListRefresh();                      // les scenes de la vue Song
    if (palette)
        palette->refresh();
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
    // Vue par defaut : Scene Grid (facon Maschine) ; l'ancienne vue = Advanced View (V6y8 : avant « Alternative View »)
    auto* altBtn = new QPushButton (tr ("Advanced View"));
    sceneAltBtn = altBtn;
    altBtn->setCheckable (true);
    altBtn->setFocusPolicy (Qt::NoFocus);
    altBtn->setObjectName ("keys");
    altBtn->setToolTip (tr ("The table of scenes (one column per group); Rotate, Palette and List work there"));
    head->insertWidget (2, altBtn);
    auto* paletteBtn = new QPushButton (tr ("Palette"));
    paletteBtn->setCheckable (true);
    paletteBtn->setFocusPolicy (Qt::NoFocus);
    paletteBtn->setObjectName ("keys");
    paletteBtn->setToolTip (tr ("The patterns of the chosen group, as squares or as a list: drag one into a scene cell (Edit on)"));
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
    // Ordre : Lock, Store, Advanced View, puis Rotate, Palette et List (Advanced View seulement ;
    // V6y8 : List passe a la fin, avant il etait 2e et visible sans effet dans la grille).
    // Largeur fixe ; Rotate, Palette et List gardent leur place cachee (rien ne bouge quand ils apparaissent)
    {
        int at = 1;
        for (QPushButton* w : { lockBtn, store, altBtn, rotate, paletteBtn, listBtn })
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
        rotate->setVisible (! grid);                 // Rotate, Palette et List : seulement dans l'Advanced View
        paletteBtn->setVisible (! grid);
        listBtn->setVisible (! grid);                // V6y8 : avant, visible mais grise dans la grille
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
        area->setAlignment (palette, palette->isList() ? Qt::Alignment() : Qt::AlignTop);   // L2 : la liste prend toute la hauteur
        palette->setVisible (paletteBtn->isChecked());
        Q_UNUSED (rotate);
    };
    palette->setFixedWidth (palette->sizeHint().width());
    palette->mayFollow = [this] { return viewFollow || ! transport || ! transport->playing(); };
    palette->setList (QSettings().value ("scenes/paletteList", false).toBool());   // L2
    connect (palette, &PaletteView::listChanged, this, [this, area] (bool on)
    {
        QSettings().setValue ("scenes/paletteList", on);
        area->setAlignment (palette, on ? Qt::Alignment() : Qt::AlignTop);
    });
    connect (palette, &PaletteView::newRequested, this, [this] (int i)
    {
        if (scenesLocked())                          // comme le clic droit : Lock protege aussi la palette
            return toast ("Turn Lock off to make a new pattern");
        if (sequencer.songMode())
            setSongMode (false);
        patternBar->choosePattern (i);
    });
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
        palette->refresh();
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
        patternBar->clipPatternMemo = sequencer.patternMemo (g, i);   // RC4b4
        patternBar->clipPatternSlot = i;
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
        sequencer.setPatternName (g, i, sequencer.copyName (g, patternBar->clipPatternName, patternBar->clipPatternSlot, i));   // V6y4
        sequencer.setPatternMemo (g, i, patternBar->clipPatternMemo);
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
        sequencer.setPatternName (g, to, sequencer.copyName (g, sequencer.patternName (g, i), i, to));   // V6y4 : « #2 »
        sequencer.setPatternMemo (g, to, sequencer.patternMemo (g, i));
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
    head->addStretch();
    // C5 : bandeau NOW / NEXT, puis la vue : Timeline (longueurs vraies) ou Columns (colonnes, noms lisibles)
    auto* nowBtn = button (tr ("Now / Next"), tr ("Show the band with the block that plays, the next one and the time"), true);
    head->addSpacing (8);
    songTimelineBtn = button (tr ("Timeline"), tr ("Timeline: blocks drawn to their real length, ruler, exact lengths"), true);
    songColumnsBtn = button (tr ("Columns"), tr ("Columns: one column per block, names in full. Drag the right edge of a column to widen it"), true);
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
        zoomH->setRange (0, 1000);                   // S2b : logarithme (16 a 1280 points par mesure), comme dans Multi Audio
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
    auto* banner = new SongBanner (sequencer, songView);   // C5
    col->addWidget (banner);
    const bool showBanner = QSettings().value ("song/nowNext", true).toBool();
    banner->setVisible (showBanner);
    nowBtn->setChecked (showBanner);
    connect (nowBtn, &QPushButton::clicked, banner, [banner] (bool on)
    {
        banner->setVisible (on);
        QSettings().setValue ("song/nowNext", on);
    });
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
    songSceneList->setMinimumWidth (90);             // 22/12 : largeur reglable (90 a 400), ou cachee
    songSceneList->setMaximumWidth (400);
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
            auto* item = new QListWidgetItem (QIcon (swatch), PatternBar::sceneLabel (sequencer, i));   // RC4b2d : Names Only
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
    // La liste des scenes, puis la timeline ; le bord se glisse (tout a gauche : liste cachee), double-clic : 150
    struct SongSplitter : QSplitter
    {
        using QSplitter::QSplitter;
        struct Handle : QSplitterHandle
        {
            using QSplitterHandle::QSplitterHandle;
            void mouseDoubleClickEvent (QMouseEvent*) override
            {
                splitter()->setSizes ({ 150, std::max (100, splitter()->width() - 150) });
                emit splitter()->splitterMoved (150, 1);
            }
        };
        QSplitterHandle* createHandle() override
        {
            auto* h = new Handle (orientation(), this);
            h->setToolTip (tr ("Drag: width of the scene list (all the way left: hidden). Double-click: normal width."));
            return h;
        }
    };
    songSplit = new SongSplitter (Qt::Horizontal);
    songSplit->addWidget (songSceneList);
    songSplit->addWidget (songScroll);
    songSplit->setCollapsible (0, true);
    songSplit->setCollapsible (1, false);
    songSplit->setStretchFactor (0, 0);
    songSplit->setStretchFactor (1, 1);
    songSplit->setHandleWidth (7);
    songSplit->setStyleSheet ("QSplitter::handle { background: #2a2a33; margin: 0 2px; } QSplitter::handle:hover { background: #fc6400; }");
    songSplit->setSizes ({ 150, 1000 });
    if (const QByteArray sizes = QSettings().value ("song/listSplit").toByteArray(); ! sizes.isEmpty())
        songSplit->restoreState (sizes);
    connect (songSplit, &QSplitter::splitterMoved, this, [this] { QSettings().setValue ("song/listSplit", songSplit->saveState()); });
    songView->setShowEmpty (QSettings().value ("song/showEmpty", false).toBool());   // S1
    connect (songView, &SongView::showEmptyChanged, this, [] (bool on) { QSettings().setValue ("song/showEmpty", on); });
    songView->showNotes = QSettings().value ("song/patternNotes", true).toBool();   // F1a
    connect (songView, &SongView::showNotesChanged, this, [] (bool on) { QSettings().setValue ("song/patternNotes", on); });
    songView->setLabelWidth (QSettings().value ("song/groupsWidth", SongView::kLabelDefault).toInt());
    connect (songView, &SongView::labelWidthChanged, this, [] (int px) { QSettings().setValue ("song/groupsWidth", px); });
    col->addWidget (songSplit, 1);
    const QString timelineHelp = tr ("click a group cell = its pattern in the scene \u00B7 drag on the ruler = loop zone \u00B7 drag a block = move · drag its right edge = length · double-click = scene · "
                                 "right-click = repeats, length, duplicate, delete · click the ruler = song cursor on a step (Shift = on a beat; Play starts there, Stop = pause) · 1 bar = 16 lines");
    const QString columnsHelp = tr ("click a cell = its pattern in the scene \u00B7 click the length (\u00D74, 8 bars) = change it \u00B7 drag the right edge of a column = its width on screen \u00B7 "
                                    "double-click the edge = normal width \u00B7 drag a block = move \u00B7 double-click = scene \u00B7 right-click = all the choices \u00B7 drag on the ruler = loop zone");
    auto* hint = new QLabel (timelineHelp);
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
    songView->follow = followSetting();              // RC5d1 : un seul Follow ; Drums 1b : bouton FOLLOW du haut
    connect (songView, &SongView::loopRegion, this, [this] (int a, int b)
    {
        sequencer.setSongLoopRange (a, b);
        transport->updateMultiLoop();                // lot 3
        if (a >= 0)
            toast (QString ("LOOP BLOCKS %1 - %2%3").arg (a + 1).arg (b + 1).arg (sequencer.songLoop() ? "" : " (turn Loop on)"));
        songView->update();
    });
    connect (songView, &SongView::cellClicked, this, &MainWindow::songCellMenu);
    connect (songView, &SongView::selectedChanged, this, [this] { songBlockPicked = ! sequencer.songMode(); });   // E1
    connect (patternBar, &PatternBar::changed, this, [this] { songBlockPicked = false; });   // autre pattern ou scene : Play le joue
    const auto barSlider = [this] { return (int) std::lround (1000 * std::log (songView->barWidth() / SongView::kBarMin) / std::log (SongView::kBarMax / SongView::kBarMin)); };
    zoomH->setValue (barSlider());
    zoomV->setValue (songView->laneHeight());
    // C5 : les deux curseurs reglent la vue montree ; ceux de Columns sont gardes
    connect (zoomH, &QSlider::valueChanged, this, [this] (int v)
    {
        if (! songView->columnsOn())
            return songView->setBarWidth ((int) std::lround (SongView::kBarMin * std::pow (SongView::kBarMax / SongView::kBarMin, v / 1000.0)));
        songView->setColumnWidth (v);
        QSettings().setValue ("song/columnWidth", v);
    });
    connect (zoomV, &QSlider::valueChanged, this, [this] (int v)
    {
        if (! songView->columnsOn())
            return songView->setLaneHeight (v);
        songView->setColumnRows (v);
        QSettings().setValue ("song/columnRows", v);
    });
    connect (songView, &SongView::zoomChanged, this, [this, zoomH, zoomV, barSlider]
    {
        const QSignalBlocker block (zoomH), blockV (zoomV);
        zoomV->setValue (songView->laneHeight());
        zoomH->setValue (songView->columnsOn() ? songView->columnWidth() : barSlider());
        if (songView->columnsOn())
            QSettings().setValue ("song/columnWidth", songView->columnWidth());
    });
    songShowColumns = [this, barSlider, zoomH, zoomV, hint, stepBox, timelineHelp, columnsHelp] (bool on)
    {
        songView->setColumns (on);
        {
            const QSignalBlocker b1 (zoomH), b2 (zoomV);
            zoomH->setRange (on ? SongView::kColMin : 0, on ? 320 : 1000);
            zoomH->setValue (on ? songView->columnWidth() : barSlider());
            zoomV->setValue (songView->laneHeight());
        }
        zoomH->setToolTip (on ? tr ("Horizontal zoom: width of the columns (Cmd + wheel)") : tr ("Horizontal zoom: bar width (Cmd + wheel)"));
        hint->setText (on ? columnsHelp : timelineHelp);
        stepBox->setVisible (! on);                  // le pas sert a tirer la longueur, dans la Timeline
        songTimelineBtn->setChecked (! on);
        songColumnsBtn->setChecked (on);
    };
    songView->setColumnWidth (QSettings().value ("song/columnWidth", 110).toInt());
    songView->setColumnRows (QSettings().value ("song/columnRows", 0).toInt());
    songShowColumns (QSettings().value ("song/view", "columns").toString() == "columns");   // la derniere utilisee
    for (auto* b : { songTimelineBtn, songColumnsBtn })
        connect (b, &QPushButton::clicked, this, [this, b]
        {
            const bool on = b == songColumnsBtn;
            songShowColumns (on);
            QSettings().setValue ("song/view", on ? "columns" : "timeline");
        });
    connect (songView, &SongView::columnStretched, this, [this] (int i, double width)
    {
        songEdit (tr ("Column width"), [i, width] (std::vector<seq::SongEntry>& s)
        {
            if (i >= 0 && i < (int) s.size())
                s[(size_t) i].width = width;
        });
    });
    connect (songView, &SongView::lengthClicked, this, [this] (int i, const QPoint& at)
    {
        QMenu menu (this);
        songLengthMenu (menu, i);
        menu.exec (at);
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
        if (loopTransportButton)
            loopTransportButton->setChecked (sequencer.songLoop());   // Song 2
        songView->selectOnly (0);
    };
    connect (songList, &QComboBox::currentIndexChanged, this, [this] (int i)
    {
        if (i < 0 || i == sequencer.currentSong())
            return;
        rememberPatterns (-1, tr ("Choose song"));
        sequencer.switchSong (i);
        multiChanged();                              // MA2 : chaque version a son END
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
        menu.addSeparator();
        addRulerItems (menu);                        // MA2
        menu.addSeparator();
        auto* notes = menu.addAction (tr ("Pattern Notes in Songs"));   // F1a : aussi dans View
        notes->setCheckable (true);
        notes->setChecked (songView->showNotes);
        const auto* chosen = menu.exec (at);
        if (chosen == notes)
            songView->setShowNotes (! songView->showNotes);
        if (chosen == clear)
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
        // E1 (24/12) : PLAY SONG eteint, il le reste : le curseur attend qu'on l'allume (les patterns qui jouent ne bougent pas)
        const bool playing = transport->playing() && sequencer.songMode();
        sequencer.songSeekRow (row, playing);
        if (! sequencer.songMode())
        {
            sequencer.takeSeekRow();                 // sinon Play ferait partir les patterns de cette ligne
            songCursorPlaced = true;
        }
        if (! transport->playing() && ! state.multi.isEmpty() && (! sequencer.songMode() || ! transport->multiFollowsSong()))
            transport->setMultiSeconds (row * transport->rowSeconds());   // F2 : l'audio qui va seul part aussi de la (a l'arret)
        const auto pos = sequencer.songBars().at (row);   // Song 3
        const int bar = pos.bar + 1, beat = pos.beat + 1;
        toast (QString ("SONG CURSOR %1.%2%3").arg (bar).arg (beat).arg (playing ? " (next bar)" : sequencer.songMode() ? "" : " (PLAY SONG is off)"));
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
        const auto all = sequencer.songBars();       // Song 3 : en mesures du bloc (`bars` : en mesures de 16 lignes, comme le projet)
        toast (QString ("BLOCK %1: %2 BARS").arg (i + 1).arg (all.plain || i >= (int) all.meters.size() ? bars : seq::round2 (all.length (i))));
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
        songLengthMenu (menu, i);
        menu.addSeparator();
        auto* change = menu.addAction (tr ("Change scene..."));
        auto* copyScene = menu.addAction (tr ("New scene from this one (copy)"));
        auto* renameScene = menu.addAction (tr ("Rename scene S%1...").arg (e.scene + 1));
        sceneColorMenu (menu.addMenu (tr ("Scene S%1 color").arg (e.scene + 1)), e.scene);
        auto* before = menu.addAction (tr ("Insert a scene before..."));
        auto* dupA = menu.addAction (tr ("Duplicate"));
        QAction* evenA = songView->columnsOn() ? menu.addAction (tr ("All columns: normal width")) : nullptr;   // C5
        if (evenA)
            evenA->setEnabled (std::any_of (song.begin(), song.end(), [] (const seq::SongEntry& x) { return x.width != 1; }));
        auto* play = menu.addAction (tr ("Play from here"));
        menu.addSeparator();
        auto* delA = menu.addAction (tr ("Delete"));
        auto* picked = menu.exec (at);
        if (picked == change)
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
        else if (picked && picked == evenA)
            songEdit (tr ("Column width"), [] (std::vector<seq::SongEntry>& s)
            {
                for (auto& x : s)
                    x.width = 1;
            });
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

void MainWindow::songLengthMenu (QMenu& menu, int i)
{
    // Repetitions, longueur fixe ou automatique : clic droit sur un bloc, et clic sur sa duree (C5, vue Columns)
    const auto song = sequencer.song();
    if (i < 0 || i >= (int) song.size())
        return;
    const seq::SongEntry e = song[(size_t) i];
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
    const auto all = sequencer.songBars();           // Song 3 : des mesures du bloc ; dans le projet, toujours en mesures de 16 lignes
    const double unit = all.plain ? 1.0 : all.steps (i) / double (seq::kRowsPerBar);
    auto* lengths = menu.addMenu (all.plain ? tr ("Fixed length (bars)") : tr ("Fixed length (bars of %1)").arg (seq::kMeters[(size_t) all.meters[(size_t) i]].name));
    for (double b : { 0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0, 32.0 })
    {
        auto* a = lengths->addAction (QString ("%1").arg (b));
        a->setCheckable (true);
        a->setChecked (std::abs (e.bars - b * unit) < 1e-6);
        connect (a, &QAction::triggered, this, [this, i, b, unit]
        {
            songEdit (tr ("Block length"), [i, b, unit] (std::vector<seq::SongEntry>& s) { s[(size_t) i].bars = b * unit; });
        });
    }
    auto* autoLen = menu.addAction (tr ("Length auto (scene x repeats)"));
    autoLen->setEnabled (e.bars > 0);
    connect (autoLen, &QAction::triggered, this, [this, i]
    {
        songEdit (tr ("Block length"), [i] (std::vector<seq::SongEntry>& s) { s[(size_t) i].bars = 0; });
    });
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

void MainWindow::playPickedBlock()
{
    const auto song = sequencer.song();
    const int i = songView ? songView->selected : -1;
    if (! std::exchange (songBlockPicked, false) || sequencer.songMode() || ! songView->isVisible() || i < 0 || i >= (int) song.size())
        return;
    if (const int scene = song[(size_t) i].scene; scene >= 0 && sequencer.scene (scene).used)
        patternBar->chooseScene (scene);
}

QIcon MainWindow::loopIcon()
{
    QIcon icon;                                      // deux fleches qui tournent, dessinees (pas de police)
    for (const bool on : { false, true })
    {
        QPixmap pm (36, 36);
        pm.fill (Qt::transparent);
        QPainter g (&pm);
        g.setRenderHint (QPainter::Antialiasing);
        const QColor c = on ? QColor (20, 20, 24) : QColor (225, 228, 236);
        for (int half = 0; half < 2; ++half)
        {
            g.setPen (QPen (c, 3.4, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            g.setBrush (Qt::NoBrush);
            QPainterPath line;                       // du bas a gauche, par le coin, jusqu'a la pointe en haut a droite
            line.moveTo (5, 19);
            line.lineTo (5, 15);
            line.quadTo (5, 9, 11, 9);
            line.lineTo (24, 9);
            g.drawPath (line);
            g.setPen (Qt::NoPen);
            g.setBrush (c);
            g.drawPolygon (QPolygonF ({ QPointF (23, 2), QPointF (32, 9), QPointF (23, 16) }));
            g.translate (36, 36);                    // l'autre moitie : la meme, retournee
            g.rotate (180);
        }
        g.end();
        icon.addPixmap (pm, QIcon::Normal, on ? QIcon::On : QIcon::Off);
    }
    return icon;
}

void MainWindow::loopMenu (QMenu& menu)
{
    const int n = (int) sequencer.song().size();
    int la = -1, lb = -1;
    sequencer.songLoopRange (la, lb);
    const auto name = [] (int a, int b) { return a == b ? QString::number (a + 1) : QString ("%1 - %2").arg (a + 1).arg (b + 1); };
    const auto loop = [this] (int a, int b, const QString& what)   // regle la zone et allume Loop
    {
        sequencer.setSongLoopRange (a, b);
        setLoopOn (true);                            // recale aussi le Multi
        songView->update();
        toast (what);
    };
    const QList<int> chosen = songView->chosenList();
    const int a = chosen.isEmpty() ? 0 : std::clamp (chosen.first(), 0, std::max (0, n - 1));
    const int b = chosen.isEmpty() ? 0 : std::clamp (chosen.last(), a, std::max (a, n - 1));
    auto* blocks = menu.addAction (a == b ? tr ("Loop the chosen block (%1)").arg (name (a, b)) : tr ("Loop the chosen blocks (%1)").arg (name (a, b)),
                                   this, [loop, a, b, name] { loop (a, b, "LOOP BLOCKS " + name (a, b)); });
    auto* whole = menu.addAction (tr ("Loop the whole song"), this, [loop] { loop (-1, -1, "LOOP: WHOLE SONG"); });
    for (auto* act : { blocks, whole })
    {
        act->setCheckable (true);
        act->setEnabled (n > 0);
    }
    blocks->setChecked (n > 0 && sequencer.songLoop() && la == a && lb == b);
    whole->setChecked (n > 0 && sequencer.songLoop() && la < 0);
    if (la >= 0 && ! (la == a && lb == b))           // une autre zone est reglee : on la montre
    {
        menu.addSeparator();
        menu.addAction (tr ("Loop zone now: blocks %1").arg (name (la, lb)))->setEnabled (false);
    }
}

void MainWindow::setSongMode (bool on)
{
    sequencer.setSongMode (on);
    songBlockPicked = false;                         // E1
    if (on && std::exchange (songCursorPlaced, false) && ! transport->playing())
        sequencer.songSeekRow (sequencer.songCursorRow());   // le curseur pose quand PLAY SONG etait eteint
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
    songView->reveal (at);                           // C5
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
        auto* a = menu.addAction (QString ("%1   %2").arg (PatternBar::sceneLabel (sequencer, i), parts.join (", ")));
        connect (a, &QAction::triggered, this, [picked, i] { picked (i); });
        ++count;
    }
    Q_UNUSED (count);
    menu.exec (at);
}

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
        scenePageByHand = true;                      // C3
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
    // index : 0 bloc choisi, 1 sa scene, 2 repetitions, 3 longueur en mesures (pas a pas). RC4b2d : encodeurs 6, 7,
    // 8 et 5, sous l'ecran droit qui montre le morceau (avant : 1 a 4 ; le pilote, lui, le montre a gauche)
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
        songView->reveal (songView->selected);       // C5
        toast (QString ("BLOCK %1  %2").arg (songView->selected + 1).arg (PatternBar::sceneLabel (sequencer, song[(size_t) songView->selected].scene)));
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
        toast (QString ("BLOCK %1 = %2").arg (sel + 1).arg (PatternBar::sceneLabel (sequencer, sc)));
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
        const auto all = sequencer.songBars();       // Song 3 : par vraies mesures du bloc
        const double one = all.plain ? 1.0 : all.steps (sel) / double (seq::kRowsPerBar);
        const double now = (e.bars > 0 ? e.bars : sequencer.entryRows (e) / double (seq::kRowsPerBar)) / one;
        const double b = std::clamp (std::round ((now + steps * unit) * 2) / 2, 0.5, 64.0);
        songEdit (tr ("Block length"), [sel, b, one] (std::vector<seq::SongEntry>& s) { s[(size_t) sel].bars = b * one; });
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

void MainWindow::songDuplicateBlocks()
{
    if (songView->audioPicked())                     // S2a
        return songAudioDuplicate();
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
    if (songView->audioPicked())                     // S2a
        return songAudioDelete();
    if (std::any_of (state.multi.begin(), state.multi.end(), [] (const session::MultiTrack& t) { return t.picked; }))   // MA1 : jamais une scene a la place
    {
        statusBar()->showMessage (tr ("To remove an audio track: right-click its name, Remove Track"), 4000);
        return;
    }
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
    songClipAudio = songView->audioPicked();         // S2a
    if (songClipAudio)
    {
        copyClip (songView->audioTrack, songView->audioClip, cut);
        if (cut)
            songView->clearAudioPick();
        return;
    }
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
    if (songClipAudio)                               // S2a
        return songAudioPaste();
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
                songView->reveal (songView->selected);   // C5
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
    fillMidiMenu (menu.addMenu (several ? tr ("MIDI Output of %1 groups").arg (count) : tr ("MIDI Output of %1").arg (groupName (g))), targets);   // 31/12
    auto* transposeAction = menu.addAction (several ? tr ("Transpose Notes of %1 groups...").arg (count) : tr ("Transpose Notes of %1...").arg (groupName (g)));   // T1
    auto* exportAction = menu.addAction (tr ("Export Group %1...").arg (groupName (g)));
    auto* kitAction = menu.addAction (tr ("Export %1 as Drum Kit...").arg (groupName (g)));   // Drums 2c2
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
    else if (picked == transposeAction)
        openTranspose (targets);
    else if (picked == kitAction)
    {
        if (g != state.group)
            selectGroup (g);
        exportKit();
    }
    else if (picked == exportAction || picked == importAction)
    {
        if (g != state.group)                    // le groupe du clic devient le groupe choisi
            selectGroup (g);
        picked == exportAction ? exportGroup() : importGroup();
    }
}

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
    struct Row { QPushButton *m, *s; ElidedButton* name; };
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
        r.name = new ElidedButton;                   // N2 : un nom long se coupe (avant : le bouton depassait de la colonne)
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
    auto* ptitle = new ElidedLabel;                  // N2 : un nom long se coupe (avant : il elargissait toute la colonne)
    ptitle->setObjectName ("hint");
    ptitle->setProperty ("patternsTitle", true);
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
        patternBar->makeDraggable (c, k);            // V6y12 : glisser = deplacer le pattern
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
    patternList = new PatternList (sequencer, patternBar);   // L1 : la meme chose en liste
    for (int i = -1; i < seq::kPatternSlots; ++i)
    {
        auto* r = i < 0 ? patternList->newRow() : patternList->row (i);
        connect (r, &QPushButton::clicked, this, [this, i]
        {
            const int index = i < 0 ? patternList->newIndex() : i;
            if (index < 0)
                return;
            if (sequencer.songMode())                // comme une case : Play joue ce pattern (Song eteinte)
                setSongMode (false);
            patternBar->choosePattern (index);
        });
        connect (r, &QPushButton::customContextMenuRequested, this, [this, i, r] (const QPoint& p)
        {
            if (const int index = i < 0 ? patternList->newIndex() : i; index >= 0)
                patternBar->patternMenu (index, r->mapToGlobal (p));
        });
    }
    pcol->addWidget (patternList, 1);
    patternList->hide();
    showPatternList = [this, squares, prev, next, bankLabel] (bool on)
    {
        squares->setVisible (! on);
        for (QWidget* b : std::initializer_list<QWidget*> { prev, next, bankLabel })   // pas de pages dans la liste
            b->setVisible (! on);
        patternList->setVisible (on);
        patternListSeen = { -1, -1 };
        if (groupColRefresh)
            groupColRefresh();
    };
    patternBar->makeBankTarget (prev, -1);           // V6y12
    patternBar->makeBankTarget (next, 1);
    connect (patternBar, &PatternBar::patternMoved, this, [this] (int to) { patternSelTarget = to; });   // Copy / Suppr : le pattern deplace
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
            const bool empty = groupEmpty (g);
            if (const int ch = engine->midiOutChannel (g); ch > 0)   // 31/12 (choix 1a) : ce groupe part au MIDI OUT
                r.name->setBadge ("MIDI", state.groupMidi[(size_t) g].channel >= 0
                                      ? tr ("This group plays an external instrument: MIDI channel %1 (in this project)").arg (ch)
                                      : tr ("This group plays an external instrument: MIDI channel %1 (Settings > MIDI, for all the projects)").arg (ch),
                                  chosen && ! empty ? QColor (17, 17, 17) : QColor (190, 190, 200));
            else
                r.name->setBadge ({}, {}, {});
            if (empty)                      // Drums 1a (E1c) : groupe vide : gris transparent
            {
                r.name->setStyleSheet (QString ("QPushButton { text-align: left; padding: 0 6px; font-weight: bold; color: %1; background: %2; border: %3; }")
                                           .arg (chosen ? "#eee" : "rgba(150,150,160,0.5)", chosen ? "rgba(150,150,160,0.35)" : "transparent",
                                                 groupChosen.contains (g) ? "2px dashed #fc8c28" : chosen ? "2px solid #ffffff" : "1px solid rgba(150,150,160,0.18)"));
                continue;
            }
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
        if (palette)                                 // L2 : la palette des Scenes suit aussi la lecture (avant : seulement un clic ou un changement)
            palette->refresh();
        patternSelShown = { g, sequencer.currentPattern (g), queued, sequencer.groupOff (g) ? 1 : 0 };
        if (! patternList->isHidden())               // L1 : la liste ; elle se place sur le pattern qui change (FOLLOW, ou a l'arret)
        {
            patternList->refresh (g, c);
            const std::pair<int, int> now { g, sequencer.currentPattern (g) };
            if (now != patternListSeen && (viewFollow || ! transport->playing()))
            {
                patternListSeen = now;
                patternList->reveal (now.second);
            }
            return;
        }
        for (int k = 0; k < 16; ++k)
        {
            const int i = patternBar->patternBank * 16 + k;
            auto* b = (*cells)[(size_t) k];
            const bool exists = sequencer.hasPattern (g, i);
            QString name = QString::fromStdString (sequencer.patternName (g, i));
            if (exists && ! name.isEmpty())          // RC4b2c : 2 lignes dans la case
            {
                QFont small = b->font();
                small.setPixelSize (11);
                QStringList lines = PatternBar::nameLines (name, 6);
                if (b->height() < 30)
                    lines = { name };
                for (QString& l : lines)
                    l = QFontMetrics (small).elidedText (l, Qt::ElideRight, std::max (36, b->width() - 4));
                b->setText (lines.join ('\n'));
            }
            else
                b->setText (QString::number (i + 1));
            b->setToolTip (exists ? tr ("%1 %2 \u00B7 drag = move").arg (i + 1).arg (PatternBar::patternName (sequencer, g, i)) : tr ("Empty: click = new pattern"));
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

int MainWindow::counterRoom() const
{
    // La place du texte du compteur jusqu'au bout de la barre du haut (apres lui, il n'y a que du vide)
    // Largeurs voulues, pas la position du compteur : les autres cases s'ecartent quand son texte est court
    const QWidget* bar = counterLabel ? counterLabel->parentWidget() : nullptr;
    if (! bar || ! bar->isVisible() || ! bar->layout())
        return 0;
    return bar->width() - (bar->layout()->sizeHint().width() - counterLabel->sizeHint().width()) - 23;   // 23 : ses marges et ses bords
}

void MainWindow::refreshCounter (int row)
{
    // R1 (25/12, choix 2b) : « S03 Refrain » (avant : « SCENE 03 Refrain ») ; RC4b2d : Names Only : pas de numero s'il y a un nom
    const auto sceneText = [] (int scene, const QString& name)
    {
        const QString number = QString ("S%1").arg (scene + 1, 2, 10, QChar ('0'));
        return name.isEmpty() ? number : PatternBar::namesOnly ? name : number + " " + name;
    };
    // Numero du bloc : meme largeur du premier au dernier (« 9/12 » puis « 10/12 »)
    const auto blockText = [] (int entry, int count)
    {
        return QString ("%1/%2").arg (entry, (int) QString::number (count).size(), 10, QChar (0xA0)).arg (count);
    };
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
    // Song 3 : mesure et temps selon la signature : celle du bloc en PLAY SONG, sinon celle du pattern du groupe (4/4 : comme avant)
    int bar = 0, beat = 0;
    if (sequencer.songMode() && ! sequencer.song().empty())
    {
        const auto at = sequencer.songBars().at (row);
        bar = at.bar;
        beat = at.beat;
    }
    else
    {
        const int meter = sequencer.patternMeter (state.group), steps = seq::kMeters[(size_t) meter].steps;
        bar = row / steps;
        beat = seq::beatOf (meter, row % steps);
        if (meter != seq::kMeter44)                  // comme le metronome : depuis le debut du pattern
        {
            const int in = sequencer.pulse (row, state.group).inBar;
            bar = (std::max (0, row - in) + steps / 2) / steps;
            beat = seq::beatOf (meter, in);
        }
    }
    const QString head = QString ("%1.%2").arg (bar + 1, 3, 10, QChar ('0')).arg (beat + 1);
    QString text = QString ("<b>%1</b>&nbsp;&nbsp;<span style='color:#b8b8c4'>%2</span>").arg (head, clock (row, true));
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
        total += sequencer.songTail();               // MA2
        const auto songs = sequencer.allSongs();
        const int cs = sequencer.currentSong();
        const QString songName = cs >= 0 && cs < (int) songs.size() ? QString::fromStdString (songs[(size_t) cs].name) : QString();
        const int sc = song[(size_t) std::clamp (entry, 0, (int) song.size() - 1)].scene;
        const QString scName = cut (QString::fromStdString (sequencer.scene (sc).name), 16);
        text += QString ("&nbsp;&nbsp;<span style='color:#f5c9a0'>SONG <b>%1</b> %2 / %3 \u00B7 Block %4 \u00B7 %5</span>")
                    .arg (cut (songName, 12), clock (std::min (total, before + inEntry), false), clock (total, false))
                    .arg (blockText (std::min (entry + 1, (int) song.size()), (int) song.size()), sceneText (sc, scName));
    }
    else if (const int q = sequencer.queuedScene(); q >= 0)   // scene en attente (fin des patterns) : orange
    {
        const int now = sequencer.currentScene();
        if (now >= 0)
            text += QString ("&nbsp;&nbsp;<span style='color:#9a9aa6'>S%1</span>").arg (now + 1, 2, 10, QChar ('0'));
        text += QString ("&nbsp;&nbsp;<span style='color:#fc8c28'>\u2192 %1</span>").arg (sceneText (q, cut (QString::fromStdString (sequencer.scene (q).name), 12)));
    }
    else if (sequencer.currentScene() >= 0)          // mode Patterns : la derniere scene lancee
    {
        const int sc = sequencer.currentScene();
        const QString scName = cut (QString::fromStdString (sequencer.scene (sc).name), 16);
        text += QString ("&nbsp;&nbsp;<span style='color:%1'>%2</span>")
                    .arg (css (seq::sceneColor (sc, sequencer.scene (sc).color).lighter (140)), sceneText (sc, scName));
    }
    // Song 2a (25/12) : pas la place (ecran du M2) : le meme texte en plus court, au lieu d'etre coupe
    QString full;
    if (const int room = counterRoom(); room > 0 && sequencer.songMode() && ! sequencer.song().empty())
    {
        const double one = QFontMetricsF (counterLabel->font(), counterLabel).horizontalAdvance (QString (20, '0')) / 20;   // police a chasse fixe
        const auto song = sequencer.song();
        int entry = 0, inEntry = 0, total = 0, longest = 0;
        sequencer.songPosition (entry, inEntry);
        entry = std::clamp (entry, 0, (int) song.size() - 1);
        for (const auto& e : song)                   // selon le nom le plus long du morceau : la forme ne change pas d'un bloc a l'autre
        {
            total += sequencer.entryRows (e);
            longest = std::max (longest, std::min (16, (int) sequencer.scene (e.scene).name.size()));
        }
        total += sequencer.songTail();               // MA2
        const QString plain = QTextDocumentFragment::fromHtml (text).toPlainText();
        const int now = std::min (16, (int) sequencer.scene (song[(size_t) entry].scene).name.size());
        if (((int) plain.size() + longest - now) * one > room)
        {
            full = plain;
            const QString time = clock (row, true), all = "/" + clock (total, false);
            QString block = "B" + blockText (entry + 1, (int) song.size());
            const int sc = song[(size_t) entry].scene;
            const QString scene = QString::fromStdString (sequencer.scene (sc).name);
            const int chars = (int) (room / one), base = (int) (head.size() + 2 + time.size());
            text = QString ("<b>%1</b>&nbsp;&nbsp;<span style='color:#b8b8c4'>%2</span>").arg (head, time);
            int used = base;
            const bool withAll = used + (int) (all.size() + 2 + block.size() + 1 + 6) <= chars;   // la duree totale : si le nom garde 6 lettres
            if (withAll)
            {
                text += QString ("<span style='color:#77777f'>%1</span>").arg (all);
                used += (int) all.size();
            }
            // R1 (25/12) : la scene passe avant le reste : « B9/12 S03 Refrain », sinon « B9/12 S03 », sinon « B9 S03 »,
            // sinon « S03 »
            if (used + 2 + (int) block.size() + 4 > chars)
                block = block.left (block.indexOf ('/'));
            if (used + 2 + (int) block.size() + 4 > chars)
                block.clear();                       // meme pas : « S03 » seul
            if (used + 2 + 3 <= chars)
            {
                text += QString ("&nbsp;&nbsp;<span style='color:#f5c9a0'>%1").arg (block + (block.isEmpty() ? "" : "&nbsp;"));
                used += 2 + (int) block.size() + (block.isEmpty() ? 0 : 1);
                const int left = chars - used;
                QString shown = sceneText (sc, scene);
                if (longest + 4 > left && left < 4 + 6 && ! (PatternBar::namesOnly && ! scene.isEmpty()))
                    shown = sceneText (sc, {});      // pas la place d'un nom lisible : le numero seul
                if (left >= 3)
                    text += "<b>" + (shown.size() > left ? shown.left (left - 1) + QChar (0x2026) : shown).toHtmlEscaped() + "</b>";
                text += "</span>";
            }
        }
    }
    counterLabel->setText (text);
    // Largeur fixe selon le mode (mesuree sur un texte modele, police a chasse fixe)
    const bool songText = sequencer.songMode() && ! sequencer.song().empty();
    const QString model = songText ? QString ("001.1  0:00.0  SONG WWWWWWWWWWWW 00:00 / 00:00 - Block 00/00 - S00 WWWWWWWWWWWWWWWW")
                                   : QString ("001.1  0:00.0  S00 WWWWWWWWWWWWWWWW");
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
    if (! full.isEmpty())
        return counterLabel->setToolTip (full);      // le texte entier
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
        p.length = sequencer.patternLength (group);
        p.meter = sequencer.patternMeter (group);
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

// V6t : effets par scene. La scene regle le bouton FX (toute la chaine) des voies qu'elle a gardees
// (V6t1 : et chacun de leurs effets, ON ou bypass),
// comme si on les appuyait : l'etat reste ensuite (visible dans le Mixer). Une voie « inchangee »
// (ou une scene sans reglage) ne bouge pas. Le reglage se fait par le menu de la scene (Store FX).
void MainWindow::applySceneFx (int index)
{
    if (index < 0 || index >= seq::kPatternSlots)
        return;
    const seq::Scene sc = sequencer.scene (index);
    if (! sc.used || ! sc.hasFx())
        return;
    bool changed = false;
    for (int c = 0; c < seq::kSceneFxChains; ++c)    // 0-15 : groupes, 16 : master (= State::kMasterFx), 17-20 : bus (BUS3a)
    {
        const size_t at = (size_t) seq::sceneFxChain (c);
        const signed char want = sc.fx[(size_t) c];
        const auto& paths = state.fxPath[at];
        const bool bus = seq::sceneFxBus (c) >= 0;   // BUS3a : un bus vide depuis : on n'y touche pas (il resterait ferme sans le montrer)
        if (bus && std::all_of (paths.begin(), paths.end(), [] (const QString& f) { return f.isEmpty(); }))
            continue;
        if (want != seq::kFxKeep && state.fxChainOff[at] != (want == seq::kFxOff))
        {
            state.fxChainOff[at] = want == seq::kFxOff;
            changed = true;
        }
        for (int k = 0; k < seq::kSceneFxSlots; ++k)  // V6t1 : chaque effet (emplacement vide : ignore)
        {
            const signed char w = sc.fxSlot[(size_t) c][(size_t) k];
            bool& b = state.fxBypass[at][(size_t) k];
            if (w == seq::kFxKeep || state.fxPath[at][(size_t) k].isEmpty() || b == (w == seq::kFxOff))
                continue;
            b = w == seq::kFxOff;
            changed = true;
        }
    }
    if (! changed)
        return;
    syncFx();
    updateMixers();
    if (maschine)
        maschine->updateScreens();
}

// V6t1 : « Edit FX... » : pour chaque voie qui a des effets (groupes, master), le bouton FX et chacun
// de ses effets : « - » (la scene n'y touche pas), ON ou OFF (bypass). Annulable (Cmd+Z).
void MainWindow::editSceneFx (int index)
{
    if (index < 0 || index >= seq::kPatternSlots)
        return;
    seq::Scene sc = sequencer.scene (index);
    if (! sc.used || sc.locked)
        return;
    QDialog dlg (this);
    dlg.setObjectName ("sceneFxDialog");
    dlg.setWindowTitle (tr ("Scene FX - %1").arg (PatternBar::sceneName (sequencer, index)));
    auto* box = new QVBoxLayout (&dlg);
    auto* help = new QLabel (tr ("When this scene starts: ON / OFF is applied, \u2014 leaves it as it is."));
    box->addWidget (help);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing (10);
    box->addLayout (grid);
    grid->addWidget (new QLabel (tr ("FX button")), 0, 1);
    for (int k = 0; k < seq::kSceneFxSlots; ++k)
        grid->addWidget (new QLabel (tr ("Effect %1").arg (k + 1)), 0, 2 + k);
    // combos[c][0] : bouton FX de la voie ; [1..4] : effets (nullptr : pas d'effet)
    std::array<std::array<QComboBox*, seq::kSceneFxSlots + 1>, seq::kSceneFxChains> combos {};
    auto makeCombo = [&] (int c, int col, signed char value)
    {
        auto* cb = new QComboBox;
        cb->setObjectName (QString ("fx_%1_%2").arg (c).arg (col));
        cb->addItems ({ QString::fromUtf8 ("\u2014"), "ON", "OFF" });
        cb->setCurrentIndex (value + 1);             // kFxKeep -1, kFxOn 0, kFxOff 1
        cb->setMinimumWidth (70);
        return cb;
    };
    int row = 1;
    for (int line = 0; line < seq::kSceneFxChains; ++line)   // groupes, bus (BUS3a), master
    {
        const int c = seq::sceneFxAt (line), bus = seq::sceneFxBus (c);
        const auto& paths = state.fxPath[(size_t) seq::sceneFxChain (c)];
        if (std::all_of (paths.begin(), paths.end(), [] (const QString& f) { return f.isEmpty(); }))
            continue;
        auto* voice = new QLabel (bus >= 0 ? state.busTitle (bus) : c < kGroups ? tr ("Group %1").arg (session::groupName (c)) : tr ("Master"));
        if (bus >= 0)
            voice->setStyleSheet (QString ("color: %1;").arg (css (session::busColor (bus))));
        voice->setMinimumHeight (24);
        grid->addWidget (voice, row, 0, Qt::AlignBottom);
        combos[(size_t) c][0] = makeCombo (c, 0, sc.fx[(size_t) c]);
        if (bus >= 0)
            combos[(size_t) c][0]->setToolTip (tr ("OFF: nothing goes in this bus any more; its reverb or delay rings out"));
        grid->addWidget (combos[(size_t) c][0], row, 1, Qt::AlignBottom);   // a la hauteur des listes des effets
        for (int k = 0; k < seq::kSceneFxSlots; ++k)
        {
            if (paths[(size_t) k].isEmpty())
            {
                auto* dot = new QLabel (QString::fromUtf8 ("\u00b7"));
                dot->setAlignment (Qt::AlignCenter);
                dot->setMinimumHeight (24);
                grid->addWidget (dot, row, 2 + k, Qt::AlignBottom);
                continue;
            }
            auto* cell = new QWidget;
            auto* v = new QVBoxLayout (cell);
            v->setContentsMargins (0, 0, 0, 0);
            v->setSpacing (1);
            const QString name = plugins::nameOf (paths[(size_t) k]);
            auto* lab = new QLabel (name.isEmpty() ? QFileInfo (paths[(size_t) k]).completeBaseName() : name);
            QFont f = lab->font();
            if (f.pointSizeF() > 0)                  // A2 : police en pixels (pointSizeF = -1) : la taille en pixels
                f.setPointSizeF (f.pointSizeF() * 0.85);
            else
                f.setPixelSize (std::max (6, (int) std::lround (f.pixelSize() * 0.85)));
            lab->setFont (f);
            combos[(size_t) c][(size_t) k + 1] = makeCombo (c, k + 1, sc.fxSlot[(size_t) c][(size_t) k]);
            v->addWidget (lab);
            v->addWidget (combos[(size_t) c][(size_t) k + 1]);
            grid->addWidget (cell, row, 2 + k);
        }
        ++row;
    }
    if (row == 1)
    {
        toast ("No effect loaded : load effects in the Mixer first");
        return;
    }
    auto* tools = new QHBoxLayout;
    auto* take = new QPushButton (tr ("Take FX buttons now"));
    take->setObjectName ("sceneFxTake");
    take->setToolTip (tr ("Fill with the FX buttons and effects as they are in the Mixer now"));
    auto* none = new QPushButton (tr ("All \u2014"));
    none->setObjectName ("sceneFxNone");
    tools->addWidget (take);
    tools->addWidget (none);
    tools->addStretch();
    box->addLayout (tools);
    connect (take, &QPushButton::clicked, &dlg, [&]
    {
        for (int c = 0; c < seq::kSceneFxChains; ++c)
        {
            if (combos[(size_t) c][0])
                combos[(size_t) c][0]->setCurrentIndex (state.fxChainOff[(size_t) seq::sceneFxChain (c)] ? 2 : 1);
            for (int k = 0; k < seq::kSceneFxSlots; ++k)
                if (auto* cb = combos[(size_t) c][(size_t) k + 1])
                    cb->setCurrentIndex (state.fxBypass[(size_t) seq::sceneFxChain (c)][(size_t) k] ? 2 : 1);
        }
    });
    connect (none, &QPushButton::clicked, &dlg, [&]
    {
        for (auto& line : combos)
            for (QComboBox* cb : line)
                if (cb)
                    cb->setCurrentIndex (0);
    });
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    box->addWidget (buttons);
    if (dlg.exec() != QDialog::Accepted)
        return;
    seq::Scene edit = sc;
    for (int c = 0; c < seq::kSceneFxChains; ++c)    // une voie sans effet : inchangee
    {
        edit.fx[(size_t) c] = combos[(size_t) c][0] ? (signed char) (combos[(size_t) c][0]->currentIndex() - 1) : seq::kFxKeep;
        for (int k = 0; k < seq::kSceneFxSlots; ++k)
        {
            QComboBox* cb = combos[(size_t) c][(size_t) k + 1];
            edit.fxSlot[(size_t) c][(size_t) k] = cb ? (signed char) (cb->currentIndex() - 1) : seq::kFxKeep;
        }
    }
    if (edit.fx == sc.fx && edit.fxSlot == sc.fxSlot)
        return;
    rememberPatterns (-1, tr ("Scene %1 FX").arg (index + 1));   // Cmd+Z remet les scenes
    sequencer.setScene (index, edit);
    emit patternBar->changed();
    toast (QString ("SCENE %1 : FX %2").arg (index + 1).arg (edit.hasFx() ? "SET" : "CLEARED"));
}
