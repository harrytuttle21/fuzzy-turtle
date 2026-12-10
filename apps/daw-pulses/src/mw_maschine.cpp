// Fuzzy John DAW Pulses — fenetre principale : Maschine : boutons, ecrans, mode STEP.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "main_window_local.h"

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
        if (const std::string sl = shiftLabel (p).toStdString(); ! sl.empty())   // V6s1g : Shift tenu : sa fonction
            left.text (x + 110 - 3 - fc::Canvas::textWidth (sl), y + 2, sl, lit ? fc::Rgb { 60, 50, 20 } : fc::Rgb { 235, 190, 110 });
        if (label.isEmpty())
            label = "-";
        const std::string t = label.left (13).toStdString();
        const int scale = fc::Canvas::textWidth (t, 2) <= 104 ? 2 : 1;   // gros si ca tient
        const fc::Rgb ink = lit ? fc::kBlack : empty ? fc::Rgb { 80, 80, 90 } : tonic ? rgb (acc.lighter (130)) : fc::kWhite;
        left.text (x + (110 - fc::Canvas::textWidth (t, scale)) / 2, y + (50 - 16 * scale) / 2, t, ink, scale);   // centre dans la case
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
    if (name == "screen_1")                          // V6s1e : bouton 1 (PICK) tenu sur la page STEPS
        QMetaObject::invokeMethod (this, [this, down]
        {
            nrPickHeld = down && noteRepeat->menu && nrPage == 2;
            if (maschine)
                maschine->updateScreens();
        }, Qt::QueuedConnection);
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
        QMetaObject::invokeMethod (this, [this] { refreshShiftLabels(); }, Qt::QueuedConnection);   // V6s1g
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

// V6s1g : la fonction Shift de chaque pad, comme shiftPad / stepPad (et le pilote) ; pad 10 : aucune
QString MainWindow::shiftLabel (int pad) const
{
    if (! (maschineShift || kbShiftHeld) || pad < 1 || pad > 16)
        return {};
    if (pad <= 4)
        return pad % 2 ? QStringLiteral ("UNDO") : QStringLiteral ("REDO");
    if (arpPageOpen())
        return {};
    if (stepMode)
        return QStringLiteral ("TRACK");
    if (padKeyboard && pad >= 13)
        return pad == 13 ? "ROOT -" : pad == 14 ? "ROOT +" : pad == 15 ? "OCT -" : "OCT +";
    static const char* const names[17] { "", "", "", "", "", "QUANT", "Q 50%", "NUDGE <", "NUDGE >", "CLEAR", "",
                                         "COPY", "PASTE", "-1 ST", "+1 ST", "-1 OCT", "+1 OCT" };
    return QString (names[pad]);
}

void MainWindow::refreshShiftLabels()
{
    if (pads)
    {
        std::array<QString, 16> l;
        for (int p = 1; p <= 16; ++p)
            l[(size_t) p - 1] = shiftLabel (p);
        pads->setShiftLabels (l);
    }
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::shiftPad (int pad)
{
    // Shift + pad, comme la serigraphie de la Maschine (et le pilote) :
    // 1/3 Undo, 2/4 Redo, 5 Quantize, 6 Quantize 50 %, 7/8 Nudge, 9 Clear, 11 Copy, 12 Paste,
    // 13/14 demi-ton, 15/16 octave. Cible : la selection, sinon la case du curseur ;
    // 2e appui rapide : toute la piste du curseur.
    if (arpPageOpen())                               // V6s1g : pages ARP / STEPS : 1 / 3 annuler, 2 / 4 refaire,
    {                                                // les autres Shift + pad ne font rien (comme le pilote)
        if (pad <= 4)
        {
            undo (pad == 2 || pad == 4);
            toast (pad == 2 || pad == 4 ? "REDO" : "UNDO");
        }
        return;
    }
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
