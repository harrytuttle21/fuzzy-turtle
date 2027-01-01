// Fuzzy John DAW Pulses — fenetre principale : Maschine : boutons, ecrans, mode STEP.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "live_fx.h"
#include "main_window_local.h"

static constexpr int kLoopSpHue = 7;                 // V6y9 : vert de la palette NI (pads Loop SP qui tournent)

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
    arrangerMode = viewFollowsMaschine() ? songView && ! songView->visibleRegion().isEmpty()   // la vue Song est devant
                                         : arrangerOn;   // RC5e : reglage No : le bouton ARRANGER seul
    gridOnScreen = gridShown();                      // Scene Grid devant : PATTERN / SCENE + pad la modifient
    if (! maschine)
        return;
    const bool blink = sequencer.songMode() && ! arrangerMode && maschine->isOpen();   // RC5e1 : voyant ARRANGER
    if (blink && ! arrangerBlink)
    {
        arrangerBlink = new QTimer (this);
        arrangerBlink->setInterval (400);
        connect (arrangerBlink, &QTimer::timeout, this, [this]
        {
            arrangerPhase = ! arrangerPhase;
            refreshMaschine();
        });
    }
    if (arrangerBlink && blink != arrangerBlink->isActive())
        blink ? arrangerBlink->start() : arrangerBlink->stop();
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

// RC2 : la Maschine est debranchee en jouant. Ses pads sont deja relaches ; les boutons tenus ne doivent
// pas rester « tenus » (sans l'action de leur relachement : PATTERN relache changerait de vue)
void MainWindow::maschineUnplugged()
{
    for (const char* p : { "shiftHeld", "tempoHeld", "swingHeld", "recHeld", "tapHeld", "volumeHeld" })
        maschine->setProperty (p, false);
    multiKill (false);                               // RC5d2 : les pistes Multi Audio reprennent
    maschineShift = muteHeld = soloHeld = patternHeld = sceneHeld = duplicateHeld = selectHeld = false;
    eraseHeld = nrPickHeld = holdUsed = tapTurned = false;
    nameEdit = NameNone;                             // RC4a
    fileAsk.clear();                                 // RC4b2e
    titlesHoldTimer.stop();                             // SL2
    dupGroup = -1;
    dupPad = 0;
    eraseAskGroup = -1;
    refreshShiftLabels();
    refreshMaschine();
    toast ("CONTROLLER UNPLUGGED");
}

// Shift + MUTE : tout couper (la lecture, elle, continue)
void MainWindow::cutAllSounds()
{
    if (liveFx) liveFx->letGo();                     // PF1 : HOLD compris
    releaseAllKeys();
    noteRepeat->releaseAll();                        // V6s4 : le Repeat et les arpeges s'arretent aussi
    for (auto& r : padRepeat)                        //        (notes gardees par Hold comprises)
        r = false;
    arpKeys.clear();
    arpKeyNotes.clear();                             // C1
    for (auto& t : arpUntil)
        t = 0;
    engine->panic();                                 // tous les sons se coupent
    keptLoops.clear();                               // V6y11 : celles du projet d'avant aussi
    for (auto& l : state.spLatched)                  // boucles SP comprises
        l = false;
    if (keyboardView)
        keyboardView->clearActive();                 // RC3b : aucune touche ne reste allumee
    refreshSpLoops();
}

// RC5d2 : Shift + MUTE tenu coupe aussi Multi Audio (les pistes avancent sans son) ; au relachement de MUTE,
// chaque piste retrouve son Mute d'avant (une piste deja coupee le reste)
void MainWindow::multiKill (bool on)
{
    if (on == multiKillHeld)
        return;
    multiKillHeld = on;
    if (on)
    {
        multiMuteBefore.clear();
        for (session::MultiTrack& t : state.multi)
        {
            multiMuteBefore.push_back (t.mute);
            t.mute = true;
        }
    }
    else
        for (int i = 0; i < state.multi.size() && i < multiMuteBefore.size(); ++i)
            state.multi[i].mute = multiMuteBefore[i];
    refreshMuteSolo();
}

// Mute general (26/12, choix 1a 2a) : rien ne sort, tout continue d'avancer. Un nouveau projet ne le rallume pas tout seul.
void MainWindow::setAllMute (bool on)
{
    state.allMute = on;
    syncAllMute();
    allMuteButton->setChecked (on);
    mixer->update();
    statusBar()->showMessage (on ? tr ("MUTE: no sound on any output, playback goes on") : tr ("Sound is back"), 3000);
    toast (on ? "MUTE: NO SOUND" : "SOUND ON");
    refreshMaschine();
}

void MainWindow::syncAllMute (bool all)
{
    const std::pair<bool, bool> now { state.allMute, state.allMute && QSettings().value ("midi/muteAll", true).toBool() };
    if (! engine->running() || (! all && now == sentAllMute))
        return;
    engine->setAllMute (now.first, now.second);
    sentAllMute = now;
}

// V6y10 : bouton PANIC (barre du haut) : comme Shift + MUTE, et la lecture s'arrete aussi (sinon le
// pattern ou Multi Audio rejouerait aussitot). Song : la position est gardee (Play reprend la).
void MainWindow::panicPressed()
{
    cancelCountIn();
    if (transport->playing())
    {
        if (sequencer.songMode() && ! sequencer.song().empty())
            transport->pause();
        else
        {
            transport->stop();
            backToPatternCursor();
        }
    }
    stopSpLoops();                                   // notes du clavier en boucle comprises
    cutAllSounds();
    if (songView)
        songView->update();
    toast ("PANIC: ALL SOUNDS OFF");
}

void MainWindow::onMaschineButton (const QString& name, bool down)
{
    if (name == "nav_touch")                         // RC4b2i : doigt pose sur la molette 4D : pas un bouton
        return;
    if (name == "tempo")
        maschine->setProperty ("tempoHeld", down);
    if (name == "volume")                            // RC5d : tenu + molette : volume master (comme le pilote)
    {
        maschine->setProperty ("volumeHeld", down);
        if (down)
            toast (QString ("MASTER %1 (turn the jog wheel)").arg (state.masterVolume.load()));
        refreshMaschine();
        return;
    }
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
        toast (solo ? "MULTI AUDIO: ALL SOLO OFF" : "MULTI AUDIO: ALL UNMUTED");
        return;
    }
    if (name == "mute" && ! down && multiKillHeld)   // RC5d2 : MUTE relache : Multi Audio reprend
    {
        multiKill (false);
        muteHeld = false;
        refreshMaschine();
        return;
    }
    if (name == "mute" && down && maschine->property ("shiftHeld").toBool())   // Shift + MUTE : panique
    {
        cutAllSounds();
        if (state.multi.isEmpty())
            toast ("ALL SOUNDS OFF");
        else                                         // RC5d1, RC5d2 : Multi Audio en Mute tant que MUTE est tenu
        {
            multiKill (true);
            toast ("ALL OFF, MULTI AUDIO MUTED");
        }
        return;
    }
    if (name == "follow")                            // RC5d1 : FOLLOW : les vues Tracker et Song suivent la lecture
    {
        if (down)
        {
            setViewFollow (! viewFollow);
            toast (viewFollow ? "FOLLOW ON" : "FOLLOW OFF");
        }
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
    if (name == "screen_1")                          // C1 : bouton 1 (STEPS) tenu sur la page STEPS : les pads sont les pas
    {
        const bool pick = down && arpStepsOpen();
        if (pick != nrPickHeld.exchange (pick) && maschine)
        {
            maschine->updateLights();
            maschine->updateScreens();
        }
    }
    if (down && noteRepeat->menu && name.startsWith ("screen_"))   // V6s : boutons du menu (ARP ON, pages, HOLD)
    {
        QMetaObject::invokeMethod (this, [this, name] { nrScreenButton (name); }, Qt::QueuedConnection);
        return;
    }
    if (down && noteRepeat->menu && nrPage == 2 && (name == "nav_prev" || name == "nav_next" || name == "nav_click"))
    {                                                // 22/12 : page STEPS : < > = pas d'avant / d'apres ; clic 4D = on / off
        QMetaObject::invokeMethod (this, [this, name]
        {
            if (name == "nav_click")
                nrStepToggle (nrStep);
            else
                nrStepMove (name == "nav_next" ? 1 : -1);
        }, Qt::QueuedConnection);
        return;
    }
    if (name == "erase")                             // V6d1 : tenu, pour SHIFT + ERASE + groupe
        eraseHeld = down;
    if (name == "nav_click" && down && maschineMode == ModeNone && QDateTime::currentMSecsSinceEpoch() - fileLoadedMs < 700)
        return;                                      // RC4b2g : double clic sur un projet dans FILE
    if (name == "file")                              // RC4b2e : FILE : ouvrir un projet ; Shift + FILE : enregistrer
    {
        if (down)
            filePressed();
        return;
    }
    if (name == "notes")                             // RC4b4 : NOTES : la fiche et le memo de jeu
    {
        if (down)
            notesPressed();
        return;
    }
    if (maschineMode == ModeParams && (name == "screen_5" || name == "screen_7"))   // V6z1 : LEARN / CLEAR tenus
    {
        paramsHeld (name, down);
        return;
    }
    if (name == "midi_channel")                      // A5b : la page MIDI des reglages (2e appui : fermer)
    {                                                // (Shift + MIDI CHANNEL : garde pour « Give back to NI », plus tard)
        if (down && ! maschineShift)
            midiChannelPressed();
        return;
    }
    if (name == "settings")                          // A5a : les reglages sur la Maschine (2e appui : fermer) ;
    {                                                // Shift + SETTINGS : la fenetre de l'ordinateur (avant : toujours elle)
        if (down)
            settingsPressed();
        return;
    }
    if (name == "macro")                             // Drums 1 (choix 8a) : MACRO : la boite a rythmes (2e appui : sortie)
    {
        if (down)
            drumsPressed();
        return;
    }
    if (name == "browser")                           // RC6a : BROWSER : samples et instruments sur le son choisi
    {
        if (down)
            browserPressed();
        return;
    }
    if (name == "nav_click" && maschineMode == ModeTracker)   // RC5t : appui et relache (glisser, double appui)
    {
        trackerClick (down);
        return;
    }
    if (name == "screen_6" && ! down && titlesHoldTimer.isActive())   // SL2 : NEXT relache avant la fin
    {
        titlesRelease();
        return;
    }
    if (down && ! patternHeld && ! sceneHeld && modeButton (name))   // RC4a : modes PATTERN / SCENE
        return;
    if (name == "arranger")                          // ARRANGER : vue Song (2e appui : retour)
    {
        if (! down)
            return;
        if (maschine->property ("shiftHeld").toBool())   // RC5e : Shift + ARRANGER : l'ordinateur suit ou non
        {
            setViewFollowsMaschine (! viewFollowsMaschine());
            toast (viewFollowsMaschine() ? "VIEW FOLLOWS ON" : "VIEW FOLLOWS OFF");
        }
        else if (viewFollowsMaschine())
            toggleView (7, "SONG");
        else
        {
            arrangerOn = ! arrangerOn;               // RC5e : la Maschine seule, l'ordinateur ne bouge pas
            toast (arrangerOn ? "ARRANGER" : "ARRANGER OFF");
            refreshMaschine();
        }
        return;
    }
    if (down && arrangerMode && maschineMode == ModeNone && arrangerButton (name))   // vue Song : ERASE, DUPLICATE, ecrans 3/5/6/7...
        return;
    if (name == "screen_3" && maschineMode == ModeNone && ! noteRepeat->menu)   // RC5t : 3 TRACKER (RC5d : aussi en STEP)
    {
        if (down)
            trackerPressed();
        return;
    }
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
        else if (! holdUsed)                         // RC4a : appui court : le mode (et sa vue) ; 2e appui : retour
        {
            const int mode = name == "pattern" ? ModePattern : ModeScene;
            setMaschineMode (maschineMode == mode ? ModeNone : mode);
        }
        refreshMaschine();                           // lumieres PATTERN / SCENE
        return;
    }
    if (name == "duplicate")                         // DUPLICATE tenu + source + cible (pad ou groupe)
    {
        duplicateHeld = down;
        dupGroup = -1;
        dupPad = 0;
        if (down)
            toast (padMode() ? "DUPLICATE + pad: copy here" : "DUPLICATE: source, then target");
        if (down && padMode() && ! transport->playing())
            startModeBlink();                        // RC4a2 : ce qui sera copie clignote
        else if (! down)
            refreshMaschine();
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
        if (maschineMode == ModeScene && selectHeld)   // RC4a : SELECT + groupe : libre / fixe dans la scene
            sceneFreeToggle (i + (bank2 ? 8 : 0));
        else if (duplicateHeld)                      // DUPLICATE + groupe + groupe : copie du groupe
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
            chordMenuForPads = true;                 // C3 : Separate : les accords des pads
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
    else if (name == "plug_in")                      // RC6b : PLUG-IN : le mode sur les ecrans (choix 4a) ; Shift = la fenetre du plugin
    {
        if (! shift)
            pluginPressed();
        else if (plugins::isPluginSound (state.samples[(size_t) state.index (state.group, state.sound)]))
        {
            toast ("PLUGIN WINDOW");                  // V6a3 : comme le bouton « Plugin » des vues
            openPluginWindow (state.group, state.sound);
        }
        else
            toast ("NO PLUGIN ON THIS SOUND");
    }
    else if (name == "mixer")                        // RC5a : le mixeur sur les ecrans (la vue de l'appli suit)
        mixerPressed();
    else if (name == "variation")                    // nouveau tirage ; Shift = la fenetre Generate
        shift ? openGenerate() : quickVariation();
    else if (name == "sampling")                     // mode du son ; Shift = Edit Sound
    {
        if (openLoopDialog)                          // fenetre Edit Sound ouverte : SAMPLING la ferme (reglages gardes)
        {
            auto* d = qobject_cast<LoopDialog*> (openLoopDialog);
            if (! d)                                 // ED3b : la liste des blocs se regle a l'ordinateur
                toast ("FINISH ON THE COMPUTER");
            else if (d->needsProject() && project.file.isEmpty())   // ED1 : aucune question ne s'ouvre depuis la Maschine
                toast ("SAVE THE PROJECT FIRST");
            else
            {
                openLoopDialog->accept();
                toast (openLoopDialog->isVisible() ? "EDIT SOUND: WAIT" : "EDIT SOUND closed");
            }
        }
        else
            shift ? editSound (state.sound) : cyclePlayMode();
    }
    else if (name == "nav_left" || name == "nav_right")   // case du pattern : ligne (Shift = piste)
    {
        const int step = name == "nav_right" ? 1 : -1;
        maschineShowTab (1);
        shift ? patternView->moveCursor (0, step) : patternView->moveCursor (step, 0);
    }
    else if (name == "nav_click")                    // appui molette : la note du son choisi (mode EDIT)
    {
        maschineShowTab (1);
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
    // A1 : Follow Off : la page du curseur (la ligne qui joue reste allumee si elle est sur cette page)
    const int row = transport->playing() && viewFollow && stepPlayRow >= 0 ? stepPlayRow : patternView->selectedRow();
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
    if (maschineShift && fxShiftPad (pad))           // RC5b : MIXER > FX, meme en mode STEP
    {
        refreshMaschine();
        return;
    }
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
                                 .arg (state.sound.load(), 2, 10, QChar ('0')).arg (padLabel (state.sound)).left (arrangerMode ? 40 : 28).toStdString();
    left.text (8, 5, head, fc::kBlack);
    const std::string lockText = rollLocked() ? "LOCKED" : "EDIT";
    if (arrangerMode)
        left.text (480 - 8 - fc::Canvas::textWidth (lockText), 5, lockText, fc::kBlack);
    else                                             // RC5d : 3 TRACKER aussi en STEP
        trackerLegend (left, acc, maschineMode == ModeTracker, QString::fromStdString (lockText));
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
    const bool arp = arpPageOpen(), tune = pad >= 13 && (padKeyboard || arp);   // C1 : pages ARP et STEPS : tonique et octave aussi
    if (arp && (! tune || (stepMode && ! arpStepsOpen())))
        return {};
    if (stepMode && ! arp)
        return QStringLiteral ("TRACK");
    if (tune)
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
    if (maschineMode == ModeDrums)                   // C2 : boutons 2-4 : LOAD, RESET, EMPTY (aussi leurs voyants)
        refreshMaschine();
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::shiftPad (int pad)
{
    if (fxShiftPad (pad))                            // RC5b : MIXER > FX
        return;
    // Shift + pad, comme la serigraphie de la Maschine (et le pilote) :
    // 1/3 Undo, 2/4 Redo, 5 Quantize, 6 Quantize 50 %, 7/8 Nudge, 9 Clear, 11 Copy, 12 Paste,
    // 13/14 demi-ton, 15/16 octave. Cible : la selection, sinon la case du curseur ;
    // 2e appui rapide : toute la piste du curseur.
    // V6s1g : pages ARP / STEPS : 1 / 3 annuler, 2 / 4 refaire, les autres Shift + pad ne font rien (comme le pilote) ;
    // C1 (22/12) : sauf 13-16 = tonique et octave, comme en KEYBOARD (plus bas), quel que soit le mode des pads
    if (arpPageOpen() && pad < 13)
    {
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
    if ((padKeyboard || arpPageOpen()) && pad >= 13)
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
    if (maschineMode == ModeTracker)                 // RC5t : sur la piste choisie, l'onglet Tracker reste devant
        trackerSyncCursor();
    else
        maschineShowTab (1);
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

// R1 : Maschine (boutons, pads, ecrans)
void MainWindow::setupMaschine()
{
    // --- Maschine
    maschine = new MaschineLink (this);
    knobCountOn = qEnvironmentVariableIntValue ("FUZZY_KNOB_COUNT") == 1;   // A1 : mesure des crans par tour
    setupMeters();                                   // RC5f : vumetres des ecrans MIXER
    auto* keysTimer = new QTimer (this);             // C1 : clavier de l'ecran droit : 25 images/s au plus, si une touche a change
    keysTimer->setInterval (40);
    connect (keysTimer, &QTimer::timeout, this, [this]
    {
        if (maschine->isOpen())
            keysTick();
    });
    keysTimer->start();
    maschine->setPadHandler ([this] (int pad, int vel, bool down) { maschinePad (pad, vel, down); });
    connect (maschine, &MaschineLink::pad, this, [this] (int pad, int, bool down)
    {
        if (pad >= 1 && pad <= 16 && (down ? modePadSkip[(size_t) pad].load() : modePadSkip[(size_t) pad].exchange (false)))
        {                                            // RC4a : pris par le mode PATTERN / SCENE : aucun son choisi
            maschine->updateLights();
            return;
        }
        if (stepMode && ! arpStepsOpen() && ! patternHeld && ! sceneHeld)   // lot 4 : STEP : le pad est un pas (pas un son)
        {
            maschine->updateLights();
            return;
        }
        loopDialogPad (pad, down);
        pads->flash (pad, down);
        // KEYBOARD / CHORDS : le son joue reste le meme ; V6s1d : page ARP / STEPS ouverte aussi
        // (on regle l'Arp de ce son : SELECT + pad pour en changer)
        if (down && ! padKeyboard && ! arpPageOpen())
            selectSound (pad);
        maschine->updateLights();
    });
    connect (maschine, &MaschineLink::button, this, &MainWindow::onMaschineButton);
    connect (maschine, &MaschineLink::knob, this, &MainWindow::soundKnob);
    connect (maschine, &MaschineLink::jog, this, [this] (int d)
    {
        if (maschine->property ("volumeHeld").toBool())   // RC5d : VOLUME tenu : le master
            masterTurn (2 * d);
        else if (maschine->property ("tempoHeld").toBool())
            bpmBox->setValue (bpmBox->value() + d);
        else if (maschine->property ("swingHeld").toBool())   // SWING tenu + molette : swing
        {
            swingBox->setValue (swingBox->value() + d);
            toast (QString ("SWING %1 %").arg (swingBox->value()));
        }
        else if (maschine->property ("tapHeld").toBool())
        {
            metroVolume->setValue (metroVolume->value() + 4 * d);
            tapTurned = true;
        }
        else if (maschineMode == ModeFile)            // RC4b2e
            fileMove (d);
        else if (maschineMode == ModeNotes)           // RC4b4 : la partie surlignee
            notesMove (d);
        else if (maschineMode == ModeBrowser)         // RC6a : la ligne (Shift : banque d'un SoundFont)
            browserMove (d);
        else if (maschineMode == ModePlugin)          // RC6b : la ligne de la liste ouverte
            pluginMove (d);
        else if (maschineMode == ModeDrums)           // Drums 1 : la ligne (le son)
            drumsMove (d);
        else if (maschineMode == ModeSettings)        // A5a : le dernier reglage touche
            settingsTurn (d);
        else if (noteRepeat->menu && nrPage == 2)     // 22/12 : page STEPS de l'Arp : le pas (avant : le son choisi)
            nrStepMove (d);
        else if (maschineMode == ModeParams)          // V6z1 : les pages
        {
            prmPage = std::clamp (prmPage + d, 0, std::max (0, paramPages() - 1));
            paramsRequest();
            refreshMaschine();
        }
        else if (gridActive())                        // RC4c : SCENE GRID
            gridTurn (d);
        else if (sfxActive())                         // RC5c : SCENE FX : - / ON / OFF
            sfxTurn (d);
        else if (maschineMode == ModePattern && nameEdit == NameNone)   // RC5e2 : le cadre des patterns
            patternTurn (d);
        else if (maschineMode == ModeTracker)         // RC5t : la ligne (ou la note tenue)
            trackerTurn (d);
        else if (maschineMode == ModeMixer && mixFx && mixFxList)   // RC5d : liste des effets : choisir
        {
            fxListSel = std::clamp (fxListSel + d, 0, (int) fxItems.size() - 1);
            refreshMaschine();
        }
        else if (maschineMode == ModeMixer)           // RC5d : MIXER : le master (comme le pilote)
            masterTurn (2 * d);
        else
            selectSound (qBound (1, state.sound + d, 16));
    });
    connect (maschine, &MaschineLink::statusChanged, this, [this] { setMaschineText (maschine->status()); refreshMaschineButton(); });
    maschine->setLightPainter ([this] (fc::Mk3Lights& l)
    {
        const int g = state.group, hue = groupHue (g);
        const bool gridPads = (patternHeld || sceneHeld) && gridOnScreen;   // Scene Grid : scenes / patterns
        const seq::Scene gs = sequencer.scene (gridScene);
        for (int p = 1; p <= 16 && gridPads; ++p)
        {
            if (sceneHeld)                            // la scene choisie vive, les pleines douces
            {
                const int i = patternBar->sceneBank * seq::kSlotsPerBank + p - 1;
                const seq::Scene s = sequencer.scene (i);
                l.setPad (p, session::niHueOf (seq::sceneColor (i, s.color)), i == gridScene ? fc::Shade::Bright : s.used ? fc::Shade::Dim : fc::Shade::Off);
            }
            else                                      // patterns du groupe : dans la scene = vif
            {
                const int i = patternBar->patternBank * seq::kSlotsPerBank + p - 1;
                l.setPad (p, hue, gs.used && gs.pattern[(size_t) g] == i ? fc::Shade::Bright
                                  : sequencer.hasPattern (g, i) ? fc::Shade::Dim : fc::Shade::Off);
            }
        }
        const bool modePads = padMode() && ! gridPads;   // RC4a : modes PATTERN / SCENE
        const bool stepPads = arpStepsOpen() && nrPickHeld && ! gridPads && ! modePads;   // V6p, C1 : page STEPS, bouton 1 tenu : les pas
        if (stepPads)
        {
            const session::ArpPattern& ap = state.soundArp[(size_t) currentSoundIndex()].pattern;   // V6s : le son choisi
            const int playing = noteRepeat->shownStep (currentSoundIndex());
            for (int p = 1; p <= 16; ++p)
            {
                const bool inside = p <= ap.count, on = inside && ap.steps[(size_t) (p - 1)].on;
                l.setPad (p, hue, p - 1 == playing || p - 1 == nrStep ? fc::Shade::Bright : on ? fc::Shade::Dim : fc::Shade::Off);
            }
        }
        const bool seqPads = stepMode && ! arpStepsOpen() && ! gridPads && ! modePads && ! selectHeld;   // lot 4 : mode STEP
        if (seqPads)
        {
            const seq::Pattern pat = sequencer.pattern (g);
            const int page = stepPage() * 16, t = state.sound - 1;
            for (int p = 1; p <= 16; ++p)
            {
                const int r = page + stepOfPad (p);
                if (r >= pat.length)
                    l.setPad (p, hue, fc::Shade::Off);
                else if (transport->playing() && r == stepPlayRow)
                    l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
                else
                    l.setPad (p, hue, pat.rows[(size_t) r][(size_t) t].empty() ? fc::Shade::Off : fc::Shade::Bright);
            }
        }
        for (int p = 1; p <= 16 && ! gridPads && ! modePads && ! stepPads && ! seqPads; ++p)   // son coupe : eteint ; solo : vif
        {
            const char tag = state.soundTag (g, p);
            if (padChords)                            // mode CHORDS : pads avec accord doux, le 1er vif
            {
                l.setPad (p, hue, padChordKey (p) < 1 ? fc::Shade::Off : p == 1 ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            if (padKeyboard)                          // mode KEYBOARD : toniques vives, autres notes douces
            {
                const bool playable = state.hasInstrument[(size_t) state.index (g, state.sound)];
                l.setPad (p, hue, ! playable ? fc::Shade::Off
                                  : (padNote (p) - keySettings.root) % 12 == 0 ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            if (state.spLatched[(size_t) state.index (g, p)])   // Loop SP en marche : le pad clignote
            {                                         // V6y9 : en vert (choix 3b ; avant : couleur du groupe)
                l.setPad (p, kLoopSpHue, spPhase ? fc::Shade::Bright : fc::Shade::Dim);
                continue;
            }
            l.setPad (p, state.padHue (g, p), tag == 'M' || tag == 'm' || ! state.hasInstrument[(size_t) state.index (g, p)] ? fc::Shade::Off
                              : p == state.sound || tag == 'S' ? fc::Shade::Bright : fc::Shade::Dim);
        }
        const int bank = g / 8 * 8;
        for (int i = 0; i < 8; ++i)
            if (emptyGroupsKey.size() > bank + i && emptyGroupsKey[bank + i] == '1')   // Drums 1a (E1c) : groupe vide (releve toutes les 500 ms) : blanc, demi-lumiere
                l.setGroup (i, fc::kWhiteHue, bank + i == g ? fc::Shade::Bright : fc::Shade::Dim);
            else
            l.setGroup (i, groupHue (bank + i), ! state.groupAudible (bank + i) ? fc::Shade::Off
                                               : bank + i == g || state.groupSolo[(size_t) (bank + i)] ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("mute", muteHeld ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("solo", soloHeld ? fc::Shade::Bright : fc::Shade::Dim);
        // Vues de l'app et nouveautes : vif = la vue affichee
        l.setButton ("pattern", patternHeld ? fc::Shade::Bright : fc::Shade::Dim);   // RC5e2 : vif = mode PATTERN (paintModeLights) ou tenu
        {
            bool anyScene = false;                   // SCENE : vif tenu ou scene en cours, doux s'il y en a
            for (int i = 0; i < seq::kPatternSlots && ! anyScene; ++i)
                anyScene = sequencer.scene (i).used;
            l.setButton ("scene", sceneHeld || sequencer.currentScene() >= 0 ? fc::Shade::Bright   // RC5e2 : plus la vue de l'ordinateur
                                  : anyScene ? fc::Shade::Dim : fc::Shade::Off);
        }
        l.setButton ("swing", state.swing.load() > 0 ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("arranger", arrangerMode || (sequencer.songMode() && arrangerPhase) ? fc::Shade::Bright : fc::Shade::Dim);   // RC5e1
        l.setButton ("events", pianoRoll && ! pianoRoll->visibleRegion().isEmpty() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("mixer", fc::Shade::Dim);       // RC5e2 : vif = mode MIXER (paintMixerLights)
        l.setButton ("keyboard", padKeyboard && ! padChords ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("chords", padChords ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("pad_mode", padKeyboard ? fc::Shade::Dim : fc::Shade::Bright);
        l.setButton ("plug_in", fc::Shade::Dim);      // RC6b : vif = mode PLUG-IN (paintPluginLights)
        l.setButton ("variation", fc::Shade::Dim);
        l.setButton ("sampling", fc::Shade::Dim);
        l.setButton ("play", transport->playing() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("stop", fc::Shade::Dim);
        l.setButton ("restart", fc::Shade::Dim);
        l.setButton ("rec", recButton->isChecked() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("tap", transport->metronome() ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("follow", viewFollow ? fc::Shade::Bright : fc::Shade::Dim);   // RC5d1
        l.setButton ("tempo", fc::Shade::Dim);
        l.setButton ("shift", fc::Shade::Dim);
        l.setButton ("step", stepMode ? fc::Shade::Bright : fc::Shade::Dim);   // lot 4
        // V6s1b (10/12) : NOTE REPEAT et LOCK, comme le pilote : NOTE REPEAT doux au repos, vif quand le
        // Repeat tourne ou que le menu (REPEAT / ARP) est ouvert ; LOCK seulement quand le Repeat tourne
        l.setButton ("note_repeat", noteRepeat->on || noteRepeat->menu ? fc::Shade::Bright : fc::Shade::Dim);
        l.setButton ("lock", ! noteRepeat->on ? fc::Shade::Off : noteRepeat->lock ? fc::Shade::Bright : fc::Shade::Dim);
        // lot 7 (09/12) : SELECT eclaire quand SELECT + pad a une fonction ; vif quand il est tenu
        l.setButton ("select", selectHeld ? fc::Shade::Bright
                               : fc::Shade::Dim);   // V6s1e : SELECT + pad choisit le son dans tous les modes
        l.setButton ("file", fc::Shade::Dim);         // RC4b2e : ouvrir un projet
        l.setButton ("notes", fc::Shade::Dim);        // RC4b4 : fiche et memo
        l.setButton ("browser", fc::Shade::Dim);      // RC6a : vif = mode BROWSER (paintBrowserLights)
        l.setButton ("settings", maschineMode == ModeSettings ? fc::Shade::Bright : fc::Shade::Dim);   // A5a : allume quand les reglages sont ouverts
        l.setButton ("midi_channel", fc::Shade::Dim);   // A5b : la page MIDI des reglages (paintSettingsLights : vif)
        l.setButton ("macro", fc::Shade::Dim);        // Drums 1b : demi-lumiere hors du mode DRUMS (1a : eteint ; paintDrumsLights : vif)
        l.setButton ("screen_3", ! arrangerMode ? fc::Shade::Dim : fc::Shade::Off);   // RC5t : TRACKER (RC5d : aussi en STEP)
        l.setButton ("volume", maschine->property ("volumeHeld").toBool() ? fc::Shade::Bright : fc::Shade::Dim);   // RC5d : + 4D = master
        for (const char* b : { "erase", "duplicate", "nav_prev", "nav_next", "screen_5", "screen_6", "screen_7", "screen_8" })
            l.setButton (b, fc::Shade::Off);         // RC4a : eteints en sortant d'un mode (ils gardent leur etat)
        if (stepMode || (noteRepeat->menu && nrPage == 2))   // 22/12 : aussi la page STEPS de l'Arp (< > : le pas)
        {
            l.setButton ("nav_prev", fc::Shade::Dim);
            l.setButton ("nav_next", fc::Shade::Dim);
        }
        if (maschineMode != ModeNone)                // RC4a : en dernier, ses boutons passent avant
            paintModeLights (l, modePads);
    });
    mainScreenPainter = [this] (fc::Canvas& left, fc::Canvas& right)
    {
        const QColor acc = groupColor (state.group);
        // V6f1 : modes KEYBOARD et CHORDS : l'ecran gauche montre la note ou l'accord de chaque pad,
        // allume tant qu'on le joue (meme disposition que les pads : 13-16 en haut)
        const bool modeScreens = maschineMode != ModeNone && exportRun.phase == 0 && countInBeat < 0;
        if (maschineMode != ModeNone && maschineMode != ModeNotes)   // RC4a : modes PATTERN / SCENE (RC4b4c : NOTES = ecran droit seul)
            paintModeLeft (left, acc);
        else if (stepMode && ! selectHeld)           // lot 4 : mode STEP : les 16 pas de la page
            paintStepScreen (left, acc);
        else if (padKeyboard)
        {
            paintKeyboardScreen (left, acc);
            if (! arrangerMode)                       // RC5t : 3 TRACKER
                trackerLegend (left, acc, false, QString ("%1").arg (state.sound.load(), 2, 10, QChar ('0')));
        }
        else
        {
        // Ecran gauche : les 16 sons du groupe, comme les pads
        left.fill (fc::kBlack);
        left.fillRect (0, 0, 480, 26, rgb (acc));
        left.text (8, 5, "FUZZY JOHN  DAW PULSES", fc::kBlack);
        const std::string groupText = ("Group " + groupTitle (state, state.group)).toStdString();
        left.text (480 - 8 - fc::Canvas::textWidth (groupText), 5, groupText, fc::kBlack);
        if (! arrangerMode)                           // RC5t : 3 TRACKER
            trackerLegend (left, acc, false, groupTitle (state, state.group));
        for (int p = 1; p <= 16; ++p)
        {
            const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 58;
            const bool chosen = p == state.sound;
            const QColor own = padKeyboard ? acc : state.padColor (state.group, p);   // V6y13 : couleur du pad
            left.fillRect (x, y, 110, 50, chosen ? rgb (own) : fc::Rgb { 26, 26, 34 });
            left.frameRect (x, y, 110, 50, rgb (own.darker (150)));
            // Numero du pad petit, en haut a gauche (gris) ; nom du sample centre, sur 2 lignes s'il le faut
            const fc::Rgb ink = chosen ? fc::kBlack : fc::kWhite;
            left.text (x + 3, y + 2, QString ("%1").arg (p, 2, 10, QChar ('0')).toStdString(),
                       chosen ? fc::Rgb { 40, 40, 40 } : fc::Rgb { 120, 120, 130 });
            if (const std::string sl = shiftLabel (p).toStdString(); ! sl.empty())   // V6s1g : Shift tenu : sa fonction
                left.text (x + 110 - 3 - fc::Canvas::textWidth (sl), y + 2, sl,
                           chosen ? fc::Rgb { 60, 50, 20 } : fc::Rgb { 235, 190, 110 });
            else
            {
                int right = x + 110 - 3;
                if (state.soundArp[(size_t) state.index (state.group, p)].on)   // V6s : repere ARP, en haut a droite
                {
                    right -= fc::Canvas::textWidth ("ARP");
                    left.text (right, y + 2, "ARP", chosen ? fc::Rgb { 20, 20, 20 } : fc::Rgb { 140, 200, 255 });
                    right -= 6;
                }
                const int m = state.mode (state.group, p);   // V6y9 : LOOP bleu, SP vert (vif s'il tourne)
                const bool running = state.spLatched[(size_t) state.index (state.group, p)];
                const std::string lt = padChords ? "" : m == session::State::Loop ? "LOOP"
                                     : (m == session::State::LoopSP || running) ? "SP" : "";
                if (! lt.empty())
                    left.text (right - fc::Canvas::textWidth (lt), y + 2, lt,
                               chosen ? fc::Rgb { 20, 20, 20 } : lt == "LOOP" ? fc::Rgb { 100, 150, 255 }
                               : running ? fc::Rgb { 120, 240, 150 } : fc::Rgb { 60, 135, 80 });
            }
            const int perLine = 13;                      // 13 caracteres de 8 px dans 110 px
            QString name = padLabel (p).simplified();
            QStringList lines;
            if (name.size() <= perLine)
                lines << name;
            else
            {
                int cut = (int) name.left (perLine + 1).lastIndexOf (' ');   // couper a un espace si possible
                if (cut <= 0)
                    cut = perLine;
                lines << name.left (cut).trimmed() << name.mid (cut).trimmed().left (perLine);
            }
            const int top = lines.size() == 1 ? y + 21 : y + 15;
            for (int k = 0; k < lines.size(); ++k)
            {
                const std::string t = lines[k].toStdString();
                left.text (x + (110 - fc::Canvas::textWidth (t)) / 2, top + k * 14, t, ink);
            }
        }
        }
        // Ecran droit, PATTERN ou SCENE tenu : les 16 noms de la banque, places comme les pads
        if (patternHeld || sceneHeld)
        {
            const bool scenes = sceneHeld;
            const int bank = scenes ? patternBar->sceneBank : patternBar->patternBank;
            const int g = state.group;
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            const bool grid = gridOnScreen;          // Scene Grid : la scene choisie et son contenu
            const seq::Scene gs = sequencer.scene (gridScene);
            const std::string head = grid ? (scenes ? QString ("SCENE GRID  S%1  bank %2/4").arg (gridScene + 1).arg (bank + 1)
                                                    : QString ("S%1 + PATTERNS %2  bank %3/4").arg (gridScene + 1).arg (groupTitle (state, g)).arg (bank + 1)).toStdString()
                                          : scenes ? QString ("SCENES  bank %1/4").arg (bank + 1).toStdString()
                                                   : QString ("PATTERNS %1  bank %2/4").arg (groupTitle (state, g)).arg (bank + 1).toStdString();
            right.text (8, 5, head, fc::kBlack);
            const int nowIndex = grid ? (scenes ? gridScene : gs.used ? gs.pattern[(size_t) g] : -1)
                                      : scenes ? sequencer.currentScene() : (sequencer.groupOff (g) ? -1 : sequencer.currentPattern (g));
            const int queued = scenes || grid ? -1 : sequencer.queuedPattern (g);
            for (int k = 0; k < 16; ++k)
            {
                const int pad = 13 + k % 4 - 4 * (k / 4);   // pad 13 en haut a gauche
                const int i = bank * 16 + pad - 1;
                const int x = 4 + (k % 4) * 119, y = 32 + (k / 4) * 60;
                const bool used = scenes ? sequencer.scene (i).used : sequencer.hasPattern (g, i);
                const bool now = i == nowIndex;
                right.fillRect (x, y, 112, 54, now ? rgb (acc) : used ? fc::Rgb { 44, 44, 54 } : fc::Rgb { 18, 18, 22 });
                if (i == queued)                     // en attente : cadre blanc
                {
                    right.fillRect (x, y, 112, 2, fc::kWhite);
                    right.fillRect (x, y + 52, 112, 2, fc::kWhite);
                    right.fillRect (x, y, 2, 54, fc::kWhite);
                    right.fillRect (x + 110, y, 2, 54, fc::kWhite);
                }
                const fc::Rgb ink = now ? fc::kBlack : used ? fc::kWhite : fc::Rgb { 90, 90, 100 };
                const std::string num = (scenes ? QString ("S%1").arg (i + 1) : QString::number (i + 1)).toStdString();
                const QString given = ! used ? QString() : scenes ? QString::fromStdString (sequencer.scene (i).name) : QString::fromStdString (sequencer.patternName (g, i));
                if (! PatternBar::namesOnly || given.trimmed().isEmpty())   // RC4b2c
                    right.text (x + 4, y + 4, num, ink);
                if (used)
                {
                    QString name = scenes ? QString::fromStdString (sequencer.scene (i).name) : QString::fromStdString (sequencer.patternName (g, i));
                    if (name.isEmpty() && ! scenes)
                        name = QString ("Pat%1").arg (i + 1);
                    if (scenes && sequencer.scene (i).locked)
                        right.text (x + 112 - 4 - fc::Canvas::textWidth ("LOCK"), y + 4, "LOCK", ink);
                    const QStringList lines = PatternBar::nameLines (name, 13);   // RC4b2c : 2 lignes
                    for (int k = 0; k < lines.size(); ++k)
                    {
                        const std::string t = lines[k].toStdString();
                        right.text (x + (112 - fc::Canvas::textWidth (t)) / 2, y + (lines.size() > 1 ? 20 : 26) + k * 15, t, ink);
                    }
                }
            }
            return;
        }
        if (modeScreens)                             // RC4a (l'export et le decompte passent avant)
        {
            paintModeRight (right, acc);
            return;
        }
        // A4 (21/12) : KEYBOARD / CHORDS : tonalite et accords (avant la vue Song et Multi Audio ; pas pendant
        // un export ni un decompte)
        // C1 (22/12) : aussi sur les pages ARP et STEPS ; le clavier s'envoie par petits bouts (les notes passent avant)
        const bool keysScreen = rightKeysOn() && exportRun.phase <= 0 && countInBeat < 0;
        maschine->setScreenParts (keysScreen);
        if (keysScreen)
        {
            paintKeysRight (right, acc);
            return;
        }
        // Ecran droit, vue Song montree (ARRANGER) : le morceau, comme le pilote
        if (arrangerMode && maschineMode == ModeNone)
        {
            const auto song = sequencer.song();
            const auto grid = sequencer.songBars();  // Song 3 : mesures de chaque bloc
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, QString ("ARRANGER  %1 bars").arg (grid.plain ? grid.total() : seq::round2 (grid.total())).toStdString(), fc::kBlack);
            right.text (8, 34, ((sequencer.songMode() ? QString ("SONG ON   ") : QString ("SONG off  "))
                                   + (sequencer.songLoop() ? "LOOP" : "no loop") + (songHalf ? "   HALF" : "")).toStdString(), fc::kWhite);
            if (song.empty())
                right.text (8, 70, "Empty song: SELECT + pad = add a scene", fc::kWhite);
            int playEntry = -1, playRow = 0;
            if (transport->playing() && sequencer.songMode())
                sequencer.songPosition (playEntry, playRow);
            const int sel = std::clamp (songView->selected, 0, std::max (0, (int) song.size() - 1));
            // RC4b2d : 4 colonnes, chacune au-dessus de son encodeur (5 a 8)
            const int anchor = viewFollow && playEntry >= 0 ? playEntry : sel;   // RC5d1 : FOLLOW : la partie qui joue
            const int first = std::clamp (anchor - 3, 0, std::max (0, (int) song.size() - 7));
            const auto mid = [&right] (int x, int w, int y, const QString& t, fc::Rgb ink)
            {
                const std::string s = t.toStdString();
                right.text (x + (w - fc::Canvas::textWidth (s)) / 2, y, s, ink);
            };
            for (int k = 0; k < 7 && first + k < (int) song.size(); ++k)
            {
                const int i = first + k;
                const auto& e = song[(size_t) i];
                const int y = 58 + k * 26;
                if (i == sel)
                    right.fillRect (0, y - 3, 480, 24, fc::Rgb { 60, 60, 72 });
                const fc::Rgb ink = i == playEntry ? rgb (acc) : fc::kWhite;
                const double bars = ! grid.plain && i < (int) grid.meters.size() ? seq::round2 (grid.length (i))
                                  : e.bars > 0 ? e.bars : sequencer.entryRows (e) / double (seq::kRowsPerBar);
                mid (0, 110, y, QString (bars == 1 ? "%1 bar" : "%1 bars").arg (bars), e.bars > 0 ? ink : fc::Rgb { 140, 140, 150 });   // gris : longueur automatique
                mid (110, 90, y, QString ("%1%2").arg (i == playEntry ? "> " : "").arg (i + 1), ink);
                mid (200, 190, y, PatternBar::sceneLabel (sequencer, e.scene), ink);
                mid (390, 90, y, e.bars > 0 ? QString ("-") : QString ("x%1").arg (e.repeats), ink);
            }
            right.fillRect (0, 246, 480, 26, fc::Rgb { 30, 30, 38 });
            mid (0, 110, 251, "Length", rgb (acc));
            mid (110, 90, 251, "Block", rgb (acc));
            mid (200, 190, 251, "Scene", rgb (acc));
            mid (390, 90, 251, "Repeats", rgb (acc));
            return;
        }
        // V6j : export en cours : pourcentage en grand, STOP annule
        if (exportRun.phase > 0)
        {
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, "EXPORT AUDIO", fc::kBlack);
            const std::string n = std::to_string ((int) std::lround (exportProgress() * 100)) + " %";
            right.text (240 - fc::Canvas::textWidth (n, 6) / 2, 70, n, fc::kWhite, 6);
            right.fillRect (40, 150, 400, 10, fc::Rgb { 40, 40, 48 });
            right.fillRect (40, 150, (int) (400 * exportProgress()), 10, rgb (acc));
            right.text (240 - fc::Canvas::textWidth ("STOP = CANCEL", 2) / 2, 210, "STOP = CANCEL", fc::Rgb { 230, 60, 60 }, 2);
            return;
        }
        // V6g : decompte avant REC : 4 3 2 1 en grand (Song 2 : 3 2 1 en 3/4...)
        if (countInBeat >= 0)
        {
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, "COUNT-IN", fc::kBlack);
            const std::string n = std::to_string (std::max (1, countInTotal + 1 - countInBeat));
            right.text (240 - fc::Canvas::textWidth (n, 8) / 2, 60, n, fc::kWhite, 8);
            right.text (240 - fc::Canvas::textWidth ("REC", 2) / 2, 210, "REC", fc::Rgb { 230, 60, 60 }, 2);
            return;
        }
        // V6g : onglet Multi a l'ecran : les volumes des 8 pistes que reglent les encodeurs
        if (multiShown())
        {
            const int first = maschineShift ? 8 : 0;
            right.fill (fc::kBlack);
            right.fillRect (0, 0, 480, 26, rgb (acc));
            right.text (8, 5, QString ("MULTI AUDIO %1-%2 (Shift: %3-%4)").arg (first + 1).arg (first + 8)
                                  .arg (first == 0 ? 9 : 1).arg (first == 0 ? 16 : 8).toStdString(), fc::kBlack);
            if (state.anyPadSolo() || state.multiSolo || state.anyBusSolo())   // V6i : temoin SOLO
            {
                right.fillRect (276, 3, 44, 20, fc::kBlack);
                right.text (282, 5, "SOLO", fc::Rgb { 232, 192, 64 });
            }
            // V6h : mode Song : la scene qui joue (a l'arret : celle du curseur), a droite du titre
            if (const std::vector<seq::SongEntry> song = sequencer.song(); sequencer.songMode() && ! song.empty())
            {
                int entry = sequencer.songFrom(), row = 0;
                if (transport->playing())
                    sequencer.songPosition (entry, row);
                if (entry >= 0 && entry < (int) song.size())
                {
                    const int sc = song[(size_t) entry].scene;
                    std::string name = PatternBar::sceneLabel (sequencer, sc).left (14).trimmed().toStdString();
                    const int w = fc::Canvas::textWidth (name, 1);
                    right.fillRect (472 - w - 6, 3, w + 6, 20, fc::kBlack);
                    right.text (472 - w - 3, 5, name, rgb (acc));
                }
            }
            for (int k = 0; k < 8; ++k)
            {
                const int t = first + k;
                const int y = 32 + k * 30;
                if (t >= state.multi.size())
                {
                    right.text (8, y + 6, QString ("%1  -").arg (t + 1, 2).toStdString(), fc::Rgb { 70, 70, 80 });
                    continue;
                }
                const session::MultiTrack& tr = state.multi[t];
                const bool hot = t == multiKnobTrack;
                if (hot)
                    right.fillRect (0, y, 480, 28, fc::Rgb { 44, 44, 56 });
                right.text (8, y + 6, QString ("%1 %2").arg (t + 1, 2).arg (tr.name.left (12)).toStdString(),
                            tr.mute ? fc::Rgb { 96, 136, 210 } : fc::kWhite);
                const int bx = 150, bw = 180;
                right.fillRect (bx, y + 10, bw, 8, fc::Rgb { 40, 40, 48 });
                right.fillRect (bx, y + 10, bw * tr.volume / 127, 8, hot ? rgb (acc) : fc::Rgb { 150, 150, 165 });
                right.fillRect (bx + bw * 100 / 127, y + 6, 1, 16, fc::Rgb { 120, 120, 130 });   // repere 100
                right.text (bx + bw + 10, y + 6, MultiView::volumeText (tr.volume).toStdString(), hot ? rgb (acc) : fc::kWhite);
            }
            return;
        }
        // Ecran droit : transport
        right.fill (fc::kBlack);
        right.fillRect (0, 0, 480, 26, rgb (acc));
        right.text (8, 5, "TRANSPORT", fc::kBlack);
        if (state.anyPadSolo() || state.multiSolo || state.anyBusSolo())       // V6i : temoin SOLO
        {
            right.fillRect (422, 3, 44, 20, fc::kBlack);
            right.text (428, 5, "SOLO", fc::Rgb { 232, 192, 64 });
        }
        right.text (8, 50, QString ("%1 BPM").arg (transport->bpm(), 0, 'f', 0).toStdString(), fc::kWhite, 3);
        right.text (8, 120, transport->playing() ? "PLAY" : "STOP", transport->playing() ? rgb (acc) : fc::kWhite, 2);
        for (int i = 0; i < seq::beatCount (sequencer.meterNow (state.group)); ++i)   // Song 3
            right.fillRect (200 + i * 40, 122, 28, 28, transport->playing() && i == beatShown ? rgb (acc) : fc::Rgb { 40, 40, 48 });
        {
            // Scene en cours et pattern du groupe choisi (noms)
            const int sc = sequencer.currentScene();
            const QString sceneText = sc < 0 ? QString ("-")
                                    : PatternBar::sceneLabel (sequencer, sc);
            right.text (8, 92, ("SCENE   " + sceneText.trimmed()).toStdString(), fc::kWhite);
            const int g = state.group;
            const int pi = sequencer.currentPattern (g);
            QString pn = QString::fromStdString (sequencer.patternName (g, pi));
            const bool named = ! pn.isEmpty();
            if (! named)
                pn = QString ("Pat%1").arg (pi + 1);
            const QString patText = sequencer.groupOff (g) ? QString ("off") : PatternBar::namesOnly && named ? pn : QString ("%1 %2").arg (pi + 1).arg (pn);
            right.text (8, 160, QString ("PATTERN %1 : %2").arg (groupTitle (state, g), patText).toStdString(), fc::kWhite);
        }
        right.text (8, 180, QString ("Metronome %1  vol %2").arg (transport->metronome() ? "ON" : "OFF")
                                .arg (transport->metronomeVolume()).toStdString(), fc::kWhite);
        right.text (8, 204, QString ("Keyboard : sound %1, octave %2").arg (state.sound.load())
                                .arg (state.octave.load()).toStdString(), fc::Rgb { 170, 170, 170 });
        // Bas : message de 2 s, sinon le mode du son choisi
        const bool showToast = QDateTime::currentMSecsSinceEpoch() < toastUntil;
        const QString bottom = showToast ? toastText
                             : QString ("Sound %1 : %2").arg (state.sound.load(), 2, 10, QChar ('0'))
                                   .arg (QStringList { "ONE-SHOT", "GATE", "LOOP", "LOOP SP" }.value (state.mode (state.group, state.sound), "GATE"));
        right.text (8, 244, bottom.toStdString(), showToast ? rgb (acc) : fc::Rgb { 140, 140, 140 }, showToast ? 2 : 1);
    };
    maschine->setScreenPainter ([this] (fc::Canvas& left, fc::Canvas& right)   // V6o : + Note Repeat
    {
        maschine->setScreenParts (false);            // C1 : par petits bouts seulement avec le clavier (mainScreenPainter)
        mainScreenPainter (left, right);
        paintNoteRepeat (left, right);
        if (state.allMute)                           // Mute general : sur toutes les pages
        {
            right.fillRect (414, 246, 66, 26, fc::Rgb { 224, 48, 48 });
            right.text (430, 252, "MUTE", fc::kWhite);
        }
    });
    connect (maschine, &MaschineLink::unplugged, this, &MainWindow::maschineUnplugged);   // RC2
    connect (maschine, &MaschineLink::reconnected, this, [this] { refreshMaschine(); toast ("CONTROLLER CONNECTED"); });
    // RC2 : Settings > Hardware > Connect controller : Auto (depart) ou Manual
    // A1b (plantage du 20/12 sur le Mac M2) : la recherche de la Maschine fait tourner la boucle d'evenements de macOS ;
    // pendant le constructeur, des taches prevues pour plus tard partaient trop tot. On la lance une fois la fenetre affichee.
    const bool automatic = QSettings().value ("controller/autoConnect", true).toBool();
    setMaschineText (! opts.maschine ? tr ("Maschine: not opened (--no-maschine)")
                     : automatic ? tr ("Looking for the controller...") : tr ("Not connected (Manual): click Connect"));
    if (opts.maschine && automatic)
        QTimer::singleShot (0, this, [this]
        {
            maschine->setAutoConnect (true);
            maschine->open();
            setMaschineText (maschine->status());
            refreshMaschine();
        });
}
