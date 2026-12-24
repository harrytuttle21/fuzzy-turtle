// Fuzzy John DAW Pulses — fenetre principale : modes PATTERN et SCENE de la Maschine (RC4a), comme le pilote.
// Un appui court sur PATTERN ou SCENE ouvre le mode (2e appui : retour) : les pads sont les 16 patterns du
// groupe, ou les 16 scenes de la banque ; ecran gauche : la liste ; ecran droit : le detail.
// Tenir PATTERN ou SCENE + pad marche toujours, sans ouvrir le mode (mw_maschine.cpp). Licence : GPLv3.
#include "maschine_draw.h"
#include <QComboBox>
#include <QSettings>

using namespace maschinedraw;

namespace
{
// RC4b2c : minuscules, # et / (accords : F#m, C/E) ; un nom de groupe sert aussi de nom de fichier : pas de /
const QString kNameChars = QStringLiteral (" ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-#/");
const QStringList kReadyNames { "", "INTRO", "VERSE", "CHORUS", "BRIDGE", "BUILD", "DROP", "BREAK", "FILL", "OUTRO", "MAIN", "VAR",
                                "DRUMS", "PERC", "BASS", "GUIT", "VOX", "SYNTH", "KEYS", "PIANO", "PAD", "LEAD", "STRINGS", "BRASS",
                                "FX", "SAMPLE", "LOOP" };
constexpr int kGroupNameLength = session::kGroupLabelMax;   // RC5a : 16 (avant : 8)

// « SCENE 01 Dm Bb » ; View > Names Only : « SCENE Dm Bb » (RC4b2d)
QString titleOf (const char* what, int index, const QString& name)
{
    return PatternBar::namesOnly && ! name.trimmed().isEmpty() ? QString ("%1 %2").arg (what, name)
                                                               : QString ("%1 %2 %3").arg (what).arg (index + 1, 2, 10, QChar ('0')).arg (name);
}
}

// ------------------------------------------------------------------------------ ouvrir, fermer

void MainWindow::setMaschineMode (int mode, bool keepView)
{
    // k1 : la vue de l'appli suit (Pattern ou Scenes) ; 2e appui : retour a la vue d'avant
    const int before = maschineMode;
    if (before == ModeBrowser && mode != ModeBrowser)   // RC6a : les essais sont remis, la pre-ecoute s'arrete
        browserClose();
    if (before == ModeParams)                        // V6z1 : LEARN / CLEAR relaches
        prmLearn = prmClear = false;
    maschineMode = mode;
    if (mode == ModeSettings && noteRepeat->menu)    // A5a : le menu Note Repeat laisse les boutons d'ecran (le Repeat continue)
    {
        noteRepeat->menu = false;
        refreshRepeatButton();
    }
    if (mode == ModeParams || mode == ModeSettings)  // V6z1, A5a : la vue de l'ordinateur ne change pas (retour : celle d'avant)
    {
        nameEdit = NameNone;
        refreshMaschine();
        return;
    }
    nameEdit = NameNone;
    patFrame = -1;                                   // RC5e2
    sfxOn = false;                                   // RC5c : SCENE rouvre la page des scenes
    if (mode != ModeFile)
        fileAsk.clear();
    if (mode != ModeNone)
    {
        if (noteRepeat->menu)                        // son menu laisse l'ecran (le Repeat, lui, continue)
        {
            noteRepeat->menu = false;
            refreshRepeatButton();
        }
        if (mode == ModeMixer || mode == ModeTracker || mode == ModePlugin || mode == ModeDrums)   // RC5a, RC5t, RC6b, Drums 1 : la vue de l'ordinateur suit ; 2e appui : retour
        {
            const int view = mode == ModeMixer ? 0 : mode == ModePlugin ? 4 : mode == ModeDrums ? 8 : 5;
            if (before == ModeNone || before == ModeFile || before == ModeNotes || before == ModeBrowser)
                viewBefore = currentView() == view ? -1 : currentView();
            else if (before == ModeMixer && mode == ModeTracker && viewBefore == 5)
                viewBefore = -1;
            if (mode == ModeMixer)
            {
                mixerShowView();
                toast (mixerGroups() ? "MIXER GROUPS" : "MIXER SOUNDS");
            }
            else if (mode == ModeDrums)             // Drums 1 : l'onglet Drums
            {
                maschineShowTab (8);
                toast ("DRUMS");
            }
            else if (mode == ModePlugin)            // RC6b (choix 4a) : la vue Sound, si « View follows the Maschine » = Yes
            {
                maschineShowTab (4);
                toast ("PLUG-IN");
            }
            else
            {
                maschineShowTab (5);
                trackerSyncCursor();                 // RC5d : plus de message : la legende TRACKER s'allume
            }
            refreshMaschine();
            return;
        }
        if (mode == ModeFile || mode == ModeNotes || mode == ModeBrowser)   // RC4b2e, RC4b4, RC6a (choix 5a) : la vue de l'appli ne change pas
        {
            viewBefore = -1;
            refreshMaschine();
            return;
        }
        if (mode == ModePattern)
            patternBar->patternBank = sequencer.currentPattern (state.group) / seq::kSlotsPerBank;
        else if (sequencer.currentScene() >= 0)
            patternBar->sceneBank = sequencer.currentScene() / seq::kSlotsPerBank;
        patternBar->refresh (true);
        const int view = mode == ModePattern ? 1 : 6, now = currentView();
        if (before == ModeNone || before == ModeFile || before == ModeNotes || before == ModeBrowser)
            viewBefore = now == view ? -1 : now;
        if (now != view)
            maschineShowTab (view);
        toast (mode == ModePattern ? "PATTERN MODE" : "SCENE MODE");
    }
    else if (! keepView && (before == ModeMixer || before == ModeTracker || before == ModePlugin || before == ModeDrums) && viewBefore >= 0)
        maschineShowTab (std::exchange (viewBefore, -1));
    else if (! keepView && before != ModeMixer && before != ModeTracker && before != ModePlugin && before != ModeDrums && before != ModeNone && before != ModeFile && before != ModeNotes && before != ModeBrowser && viewBefore >= 0 && currentView() == (before == ModePattern ? 1 : 6))
        maschineShowTab (std::exchange (viewBefore, -1));
    refreshMaschine();
}

// ------------------------------------------------------------------------------ pads

bool MainWindow::modeTakesPads() const
{
    // MUTE / SOLO + pad, PATTERN / SCENE tenus + pad et (mode PATTERN) SELECT + pad gardent leur fonction
    if (maschineMode == ModeDrums)                   // Drums 1 : les pads sont les pas (MUTE / SOLO + pad : comme avant)
        return ! patternHeld && ! sceneHeld && ! muteHeld && ! soloHeld && ! selectHeld;
    return padMode() && ! patternHeld && ! sceneHeld && ! muteHeld && ! soloHeld
           && ! (selectHeld && maschineMode == ModePattern);
}

void MainWindow::maschinePad (int pad, int velocity, bool down)
{
    // Tache des pads. Les pads a la souris ou au clavier, eux, jouent toujours leur son
    if (pad >= 1 && pad <= 16)
    {
        if (down && modeTakesPads())
        {
            modePadDown[(size_t) pad] = modePadSkip[(size_t) pad] = true;
            QMetaObject::invokeMethod (this, [this, pad] { modePad (pad); }, Qt::QueuedConnection);
            return;
        }
        if (! down && modePadDown[(size_t) pad].exchange (false))
            return;
    }
    playPad (pad, velocity, down);
}

void MainWindow::modePad (int pad)
{
    if (gridPad (pad))                               // RC4c : SCENE GRID
    {
        refreshMaschine();
        return;
    }
    if (maschineMode == ModePattern)
        maschineShift ? patternFunction (pad) : modePatternPad (patternBar->patternBank * seq::kSlotsPerBank + pad - 1);
    else if (maschineMode == ModeScene)
        maschineShift ? sceneFunction (pad) : modeScenePad (patternBar->sceneBank * seq::kSlotsPerBank + pad - 1);
    else if (maschineMode == ModeDrums)
        drumsPad (pad);
    refreshMaschine();
}

void MainWindow::modeChanged()
{
    patternBar->refresh (true);
    emit patternBar->changed();                      // RC4a2 : patternsChanged, et la colonne des groupes / Pattern select
    refreshMaschine();
}

// RC4a2 : pads qui clignotent : ce qui joue (blanc / sa couleur, au tempo) ; DUPLICATE tenu : ce qui sera copie
bool MainWindow::modeBlinks() const
{
    return padMode() && (transport->playing() || duplicateHeld);
}

void MainWindow::startModeBlink()
{
    // En lecture, c'est l'horloge qui donne le rythme (signal row) ; a l'arret, ce minuteur
    if (! modeBlinkTimer)
    {
        modeBlinkTimer = new QTimer (this);
        connect (modeBlinkTimer, &QTimer::timeout, this, [this]
        {
            if (! modeBlinks() || transport->playing())
            {
                modeBlinkTimer->stop();
                return;
            }
            modeBlink = ! modeBlink;
            if (maschine)
                maschine->updateLights();
        });
    }
    modeBlink = true;
    modeBlinkTimer->start (500);                     // RC4a3 : plus lent (avant : 250)
}

void MainWindow::modePatternPad (int index)
{
    const int g = state.group, cur = sequencer.currentPattern (g);
    nameEdit = NameNone;
    if (eraseHeld)
    {
        if (! sequencer.hasPattern (g, index))
            toast (QString ("PATTERN %1 is empty").arg (index + 1));
        else if (patternBar->erasePattern (g, index, false, false))
            toast (QString ("PATTERN %1 erased (Shift + 1: undo)").arg (index + 1));
    }
    else if (duplicateHeld)                          // le pattern choisi est copie ici, et choisi
    {
        if (index == cur)
        {
            toast ("DUPLICATE: choose another pad");
            return;
        }
        rememberPatterns (g, tr ("Duplicate pattern"));
        const std::string name = sequencer.copyName (g, sequencer.patternName (g, cur), cur, index);
        sequencer.setPatternAt (g, index, sequencer.patternAt (g, cur));
        sequencer.setPatternName (g, index, name);
        sequencer.setPatternMemo (g, index, sequencer.patternMemo (g, cur));   // RC4b4
        sequencer.selectPattern (g, index, transport->playing());
        sequencer.setCurrentScene (-1);
        toast (QString ("PATTERN %1 > %2").arg (cur + 1).arg (index + 1));
        modeChanged();
    }
    else
        patternBar->choosePattern (index);           // le choisi : eteint / rallume ; vide : nouveau pattern
}

bool MainWindow::sceneReadOnly (int index)
{
    const seq::Scene s = sequencer.scene (index);
    if (s.used && s.locked)
        toast (QString ("S%1 is locked").arg (index + 1));
    else if (s.used && scenesLocked())
        toast ("LOCK is on: button 5 turns it off");
    else
        return false;
    return true;
}

void MainWindow::modeScenePad (int index)
{
    const seq::Scene s = sequencer.scene (index);
    const int cur = sequencer.currentScene();
    nameEdit = NameNone;
    if ((eraseHeld || duplicateHeld || selectHeld) && sceneReadOnly (index))
        return;
    if (eraseHeld)
    {
        if (! s.used)
            return;
        rememberPatterns (-1, QString ("Erase S%1").arg (index + 1));
        sequencer.setScene (index, seq::Scene());
        if (cur == index)
            sequencer.setCurrentScene (-1);
        toast (QString ("S%1 erased (Shift + 1: undo)").arg (index + 1));
        modeChanged();
        return;
    }
    if (duplicateHeld)
    {
        if (cur < 0 || ! sequencer.scene (cur).used || cur == index)
        {
            toast (cur == index ? "DUPLICATE: choose another pad" : "Choose a scene first");
            return;
        }
        rememberPatterns (-1, QString ("Copy S%1").arg (cur + 1));
        seq::Scene copy = sequencer.scene (cur);
        copy.locked = false;                         // la copie se modifie
        sequencer.setScene (index, copy);
        sequencer.setCurrentScene (index);
        toast (QString ("S%1 > S%2").arg (cur + 1).arg (index + 1));
    }
    else if (! s.used || selectHeld)                 // vide : y ranger ce qui joue ; SELECT : remplacer
    {
        rememberPatterns (-1, QString ("Store S%1").arg (index + 1));
        seq::Scene now = s;
        now.used = true;
        now.pattern = sequencer.currentCombo();
        for (int g = 0; g < kGroups && s.used; ++g)
            if (s.pattern[(size_t) g] == seq::kFree)   // les groupes libres le restent
                now.pattern[(size_t) g] = seq::kFree;
        sequencer.setScene (index, now);
        sequencer.setCurrentScene (index);
        toast (QString ("S%1 %2").arg (index + 1).arg (s.used ? "replaced" : "stored"));
    }
    else
        patternBar->chooseScene (index);             // pleine : la lancer (en lecture : a la fin du pattern)
    gridScene = index;                               // la Scene Grid de l'appli suit
    if (sceneGrid)
        sceneGrid->setScene (index);
    modeChanged();
}

void MainWindow::sceneFreeToggle (int g)
{
    // SELECT + groupe : libre dans la scene (garde le pattern qu'il joue), ou de nouveau fixe
    const int cur = sequencer.currentScene();
    if (cur < 0 || ! sequencer.scene (cur).used)
    {
        toast ("Choose a scene first");
        return;
    }
    if (sceneReadOnly (cur))
        return;
    rememberPatterns (-1, QString ("Free group in S%1").arg (cur + 1));
    seq::Scene s = sequencer.scene (cur);
    const bool free = s.pattern[(size_t) g] != seq::kFree;
    s.pattern[(size_t) g] = free ? seq::kFree : sequencer.currentCombo()[(size_t) g];
    sequencer.setScene (cur, s);
    toast (QString ("S%1 %2: %3").arg (cur + 1).arg (groupName (g), free ? "FREE" : "fixed"));
    modeChanged();
}

// ------------------------------------------------------------------------------ Shift + pad

QString MainWindow::modeShiftLabel (int pad) const
{
    if (! maschineShift)
        return {};
    if (pad <= 4)
        return pad % 2 ? "UNDO" : "REDO";
    if (maschineMode == ModeScene)
    {
        const int cur = sequencer.currentScene();
        return pad == 9 ? "CLEAR" : pad == 11 ? "COPY" : pad == 12 ? "PASTE"
               : pad == 16 ? (cur >= 0 && sequencer.scene (cur).locked ? "UNLOCK" : "LOCK") : QString();
    }
    static const char* const names[17] { "", "", "", "", "", "QUANT", "Q 50%", "", "", "CLEAR", "", "COPY", "PASTE",
                                         "-1 ST", "+1 ST", "-1 OCT", "+1 OCT" };
    return names[pad];
}

void MainWindow::patternFunction (int pad)
{
    const int g = state.group, cur = sequencer.currentPattern (g);
    const QString label = QString ("PATTERN %1").arg (cur + 1);
    if (pad <= 4)
    {
        undo (pad % 2 == 0);
        toast (pad % 2 == 0 ? "REDO" : "UNDO");
        return;
    }
    if (pad == 11)
    {
        patternBar->copyPattern (g, cur);
        return;
    }
    if (pad == 12)
    {
        if (! patternBar->pastePattern (g, cur))
            toast ("Nothing to paste (Shift + 11: copy)");
        return;
    }
    if (pad == 9)
    {
        remember (g);
        sequencer.clear (g);
        toast (label + " cleared");
        modeChanged();
        return;
    }
    if (pad != 5 && pad != 6 && pad < 13)
        return;
    // Tout le pattern : 5 / 6 Quantize (100 %, 50 %) ; 13-16 demi-ton / octave (sons 5-16, comme le pilote)
    const bool quant = pad <= 6;
    const int step = pad == 13 ? -1 : pad == 14 ? 1 : pad == 15 ? -12 : 12;
    const seq::Pattern before = sequencer.pattern (g);
    seq::Pattern p = before;
    int moved = 0;
    for (int r = 0; r < p.length; ++r)
        for (int t = quant ? 0 : 4; t < seq::kTracks; ++t)
        {
            seq::Cell& c = p.rows[(size_t) r][(size_t) t];
            if (c.empty() || (quant && c.anyOffset() == 0))
                continue;
            if (quant)
                c.pullToGrid (pad == 5 ? 0.0 : 0.5);
            else
            {
                QList<int> notes = PianoRollView::notesOf (c);
                bool fits = true;
                for (int& n : notes)
                    fits &= (n += step) >= 0 && n <= 127;
                if (! fits)
                    continue;
                c = PianoRollView::withNotes (c, notes);
            }
            ++moved;
        }
    if (moved)
    {
        remember (g);
        sequencer.setPattern (g, p);
    }
    const QString what = quant ? (pad == 5 ? "QUANTIZE" : "QUANTIZE 50%") : std::abs (step) == 12 ? (step > 0 ? "OCT +1" : "OCT -1")
                                                                                              : (step > 0 ? "SEMI +1" : "SEMI -1");
    toast (moved ? QString ("%1: %2 note(s)").arg (what).arg (moved)
                 : quant ? what + ": already on the grid" : what + ": no note (sounds 5-16)");
    modeChanged();
}

void MainWindow::sceneFunction (int pad)
{
    if (pad <= 4)
    {
        undo (pad % 2 == 0);
        toast (pad % 2 == 0 ? "REDO" : "UNDO");
        return;
    }
    if (pad != 9 && pad != 11 && pad != 12 && pad != 16)
        return;
    const int cur = sequencer.currentScene();
    if (cur < 0 || ! sequencer.scene (cur).used)
    {
        toast ("Choose a scene first");
        return;
    }
    seq::Scene s = sequencer.scene (cur);
    const QString label = QString ("S%1").arg (cur + 1);
    if (pad == 11)
    {
        patternBar->clipScene = s;
        patternBar->clipScene.locked = false;
        patternBar->clipSceneFull = true;
        toast (label + " copied");
        return;
    }
    if (pad == 16)
    {
        if (scenesLocked())                          // comme le cadenas de la Scene Grid
        {
            toast ("LOCK is on: button 5 turns it off");
            return;
        }
        rememberPatterns (-1, "Lock " + label);
        s.locked = ! s.locked;
        sequencer.setScene (cur, s);
        toast (label + (s.locked ? " locked" : " unlocked"));
        modeChanged();
        return;
    }
    if (sceneReadOnly (cur))
        return;
    if (pad == 12 && ! patternBar->clipSceneFull)
    {
        toast ("Nothing to paste (Shift + 11: copy)");
        return;
    }
    rememberPatterns (-1, (pad == 9 ? "Clear " : "Paste ") + label);
    sequencer.setScene (cur, pad == 9 ? seq::Scene() : patternBar->clipScene);
    if (pad == 9)
        sequencer.setCurrentScene (-1);
    toast (pad == 9 ? label + " cleared" : "PASTE > " + label);
    modeChanged();
}

// ------------------------------------------------------------------------------ boutons

bool MainWindow::modeButton (const QString& name)
{
    // Appuis pendant un mode ; vrai : le bouton a servi ici
    if (maschineMode == ModeNone)
        return false;
    if (maschineMode == ModeFile && fileModeButton (name))   // RC4b2e
        return true;
    if (maschineMode == ModeNotes && notesModeButton (name))   // RC4b4
        return true;
    if (maschineMode == ModeMixer && mixerModeButton (name))   // RC5a
        return true;
    if (maschineMode == ModeBrowser && browserModeButton (name))   // RC6a
        return true;
    if (maschineMode == ModePlugin && pluginModeButton (name))     // RC6b
        return true;
    if (maschineMode == ModeParams && paramsModeButton (name))     // V6z1
        return true;
    if (maschineMode == ModeSettings)                // A5a : ses boutons d'ecran et < > ; le reste fait son travail habituel
        return settingsModeButton (name);
    if (maschineMode == ModeDrums && drumsModeButton (name))       // Drums 1
        return true;
    if (maschineMode == ModeTracker)                 // RC5t : ses boutons ; le reste fait son travail habituel
        return trackerModeButton (name);
    if (gridNavButton (name))                        // RC4c : 4D dans la SCENE GRID
        return true;
    if (sfxButton (name))                            // RC5c : page SCENE FX (6), 5 TAKE, 4D
        return true;
    if (name == "nav_click" && maschineMode == ModePattern && nameEdit == NameNone)   // RC5e2 : clic du 4D : choisir
    {
        if (patFrame >= 0)
            modePatternPad (patFrame);
        else
            patternTurn (0);                         // 1er clic : le cadre apparait sur le pattern en cours
        refreshMaschine();
        return true;
    }
    if (name == "screen_7" && maschineMode == ModeScene && nameEdit == NameNone)   // RC4c : 7 GRID
    {
        gridOnOff();
        return true;
    }
    const bool scenes = maschineMode == ModeScene;
    if (name == "nav_prev" || name == "nav_next")
    {
        int& bank = scenes ? patternBar->sceneBank : patternBar->patternBank;
        bank = std::clamp (bank + (name == "nav_next" ? 1 : -1), 0, 3);
        patternBar->refresh (true);
        (scenes ? scenePageByHand : pageByHand) = true;   // C3 : elle reste tant que ce mode est ouvert
        toast (QString ("%1 BANK %2/4").arg (scenes ? "SCENES" : "PATTERNS").arg (bank + 1));
        refreshMaschine();
        return true;
    }
    if (name == "screen_5" && scenes)                // Lock de la vue Scenes (allume au lancement de l'appli)
    {
        if (sceneLockBtn)
            sceneLockBtn->toggle();
        toast (scenesLocked() ? "LOCK on: scenes are protected" : "LOCK off: scenes can be changed");
        refreshMaschine();
        return true;
    }
    if (name == "screen_8" || (name == "screen_7" && ! scenes))
    {
        const NameEdit kind = name == "screen_7" ? NameGroup : scenes ? NameScene : NamePattern;
        if (nameEdit == kind)
            nameEdit = NameNone;
        else
        {
            const int scene = sequencer.currentScene();
            if (kind == NameScene && (scene < 0 || ! sequencer.scene (scene).used))
                toast ("Choose a scene first");
            else if (kind != NameScene || ! sceneReadOnly (scene))
            {
                nameEdit = kind;
                nameGroup = state.group;
                nameIndex = kind == NameScene ? scene : sequencer.currentPattern (state.group);
                namePos = 0;
                nameRemembered = false;
                nameKnobAcc.fill (0);
            }
        }
        refreshMaschine();
        return true;
    }
    if (name.startsWith ("screen_") || name == "nav_click")   // rien ici (avant : une note s'ajoutait sans la voir)
        return true;
    if (scenes && (name == "nav_left" || name == "nav_right"))
        return true;
    // Un autre mode ou une autre vue : on sort, et le bouton fait son travail
    static const QStringList leave { "keyboard", "chords", "pad_mode", "step", "arranger", "mixer", "events", "plug_in", "note_repeat" };
    if (leave.contains (name))
    {
        setMaschineMode (ModeNone, true);
        // Ce mode etait deja dessous : on y revient, sans l'eteindre
        if (name == "step" && stepMode)
            return true;
        if (! stepMode && ((name == "keyboard" && padKeyboard && ! padChords) || (name == "chords" && padChords && ! maschineShift)
                           || (name == "pad_mode" && ! padKeyboard)))
            return true;
    }
    return false;
}

// ------------------------------------------------------------------------------ noms

QString MainWindow::editedName() const
{
    return nameEdit == NameGroup ? state.groupLabel[(size_t) nameGroup]
           : nameEdit == NamePattern ? QString::fromStdString (sequencer.patternName (nameGroup, nameIndex))
           : nameEdit == NameScene ? QString::fromStdString (sequencer.scene (nameIndex).name) : QString();
}

int MainWindow::nameLength() const
{
    return nameEdit == NameGroup ? kGroupNameLength : seq::Sequencer::kNameMax;
}

void MainWindow::saveEditedName (const QString& text)
{
    if (! nameRemembered)                            // une seule annulation pour tout le nom
    {
        if (nameEdit == NameGroup)
            rememberSounds ({}, { nameGroup }, tr ("Rename group"));
        else
            rememberPatterns (nameEdit == NamePattern ? nameGroup : -1, nameEdit == NamePattern ? tr ("Rename pattern") : tr ("Rename scene"));
        nameRemembered = true;
    }
    if (nameEdit == NameGroup)
    {
        state.groupLabel[(size_t) nameGroup] = text;
        refreshMuteSolo();
    }
    else if (nameEdit == NamePattern)
        sequencer.setPatternName (nameGroup, nameIndex, text.toStdString());
    else
    {
        seq::Scene s = sequencer.scene (nameIndex);
        s.name = text.toStdString();
        sequencer.setScene (nameIndex, s);
    }
    modeChanged();
}

bool MainWindow::nameKnob (int index, int delta)
{
    // Encodeurs sous l'ecran droit : 5 place, 6 lettre, 7 noms tout prets (pas a pas, comme le pilote)
    if (nameEdit == NameNone || index < 4 || index > 7)
        return false;
    if (index == 7)
        return true;
    int& acc = nameKnobAcc[(size_t) index - 4];
    acc += delta;
    const int n = acc / 8;
    acc %= 8;
    if (! n)
        return true;
    const QString name = editedName();
    if (index == 4)
        namePos = std::clamp (namePos + n, 0, nameLength() - 1);
    else if (index == 5)
    {
        QString text = name.leftJustified (nameLength(), ' ', true);
        if (maschineShift)                           // RC4b2c : Shift + Letter : a droite minuscule, a gauche majuscule
            text[namePos] = n > 0 ? text[namePos].toLower() : text[namePos].toUpper();
        else
        {
            const int k = std::max (0, (int) kNameChars.indexOf (text[namePos])), size = (int) kNameChars.size() - (nameEdit == NameGroup ? 1 : 0);
            text[namePos] = kNameChars[((k + n) % size + size) % size];
        }
        while (text.endsWith (' '))
            text.chop (1);
        saveEditedName (text);
    }
    else
    {
        const int k = std::max (0, (int) kReadyNames.indexOf (name.toUpper())), size = (int) kReadyNames.size();
        saveEditedName (kReadyNames[((k + n) % size + size) % size]);
        namePos = 0;
    }
    refreshMaschine();
    return true;
}

// ------------------------------------------------------------------------------ lumieres

void MainWindow::paintModeLights (fc::Mk3Lights& l, bool padsToo) const
{
    if (maschineMode == ModeFile)                    // RC4b2e : les pads jouent toujours leur son
    {
        paintFileLights (l);
        return;
    }
    if (maschineMode == ModeNotes)                   // RC4b4 : pareil
    {
        paintNotesLights (l);
        return;
    }
    if (maschineMode == ModeMixer)                   // RC5a : pareil
    {
        paintMixerLights (l);
        return;
    }
    if (maschineMode == ModeBrowser)                 // RC6a : pareil
    {
        paintBrowserLights (l);
        return;
    }
    if (maschineMode == ModePlugin)                  // RC6b : pareil
    {
        paintPluginLights (l);
        return;
    }
    if (maschineMode == ModeParams)                  // V6z1 : pareil
    {
        paintParamsLights (l);
        return;
    }
    if (maschineMode == ModeSettings)                // A5a : pareil (les pads jouent)
    {
        paintSettingsLights (l);
        return;
    }
    if (maschineMode == ModeDrums)                   // Drums 1 : pareil
    {
        paintDrumsLights (l);
        return;
    }
    if (maschineMode == ModeTracker)                 // RC5t : pareil
    {
        paintTrackerLights (l);
        return;
    }
    const int g = state.group;
    const bool scenes = maschineMode == ModeScene, white = modeBlinks() && modeBlink;
    if (gridActive() && padsToo)                     // RC4c : pads de la grille
    {
        paintGridLights (l);
        padsToo = false;
    }
    for (int p = 1; p <= 16 && padsToo; ++p)
    {
        if (scenes)
        {
            const int i = patternBar->sceneBank * seq::kSlotsPerBank + p - 1;
            const seq::Scene s = sequencer.scene (i);
            if (i == sequencer.queuedScene() || (i == sequencer.currentScene() && white))
                l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
            else                                     // RC4a2 : teinte 0-15 de la Maschine (avant : 0-359, pads eteints)
                l.setPad (p, session::niHueOf (seq::sceneColor (i, s.color)), i == sequencer.currentScene() ? fc::Shade::Bright
                                                                  : s.used ? fc::Shade::Dim : fc::Shade::Off);
        }
        else
        {
            const int i = patternBar->patternBank * seq::kSlotsPerBank + p - 1;
            if (i == sequencer.queuedPattern (g) || (i == sequencer.currentPattern (g) && white && (duplicateHeld || ! sequencer.groupOff (g))))
                l.setPad (p, fc::kWhiteHue, fc::Shade::Bright);
            else
                l.setPad (p, groupHue (g), i == sequencer.currentPattern (g) && ! sequencer.groupOff (g) ? fc::Shade::Bright
                                           : sequencer.hasPattern (g, i) ? fc::Shade::Dim : fc::Shade::Off);
        }
    }
    const int bank = scenes ? patternBar->sceneBank : patternBar->patternBank;
    l.setButton ("pattern", scenes ? fc::Shade::Dim : fc::Shade::Bright);
    l.setButton ("scene", scenes ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("pad_mode", fc::Shade::Dim);
    l.setButton ("keyboard", fc::Shade::Dim);
    l.setButton ("chords", fc::Shade::Dim);
    l.setButton ("step", fc::Shade::Dim);
    l.setButton ("nav_prev", bank > 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", bank < 3 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("erase", eraseHeld ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("duplicate", duplicateHeld ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_5", ! scenes ? fc::Shade::Off : scenesLocked() ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_7", scenes ? (gridOn ? fc::Shade::Bright : fc::Shade::Dim) : nameEdit == NameGroup ? fc::Shade::Bright : fc::Shade::Dim);   // RC4c : GRID
    l.setButton ("screen_8", nameEdit == NamePattern || nameEdit == NameScene ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_6", ! scenes ? fc::Shade::Off : sfxActive() ? fc::Shade::Bright : fc::Shade::Dim);   // RC5c : 6 FX
    if (sfxActive())                                 // RC5c : 5 TAKE ; < > : banques des scenes, comme avant
        l.setButton ("screen_5", fc::Shade::Dim);
}

// ------------------------------------------------------------------------------ ecrans

void MainWindow::paintModeLeft (fc::Canvas& c, const QColor& acc) const
{
    if (maschineMode == ModeFile)
    {
        paintFileLeft (c, acc);
        return;
    }
    if (maschineMode == ModeMixer)
    {
        paintMixerHalf (c, acc, 0);
        return;
    }
    if (maschineMode == ModeBrowser)                 // RC6a
    {
        paintBrowserLeft (c, acc);
        return;
    }
    if (maschineMode == ModePlugin)                  // RC6b
    {
        paintPluginLeft (c, acc);
        return;
    }
    if (maschineMode == ModeParams)                  // V6z1
    {
        paintParamsHalf (c, acc, 0);
        return;
    }
    if (maschineMode == ModeSettings)                // A5a
    {
        paintSettingsHalf (c, acc, 0);
        return;
    }
    if (maschineMode == ModeDrums)                   // Drums 1
    {
        paintDrumsHalf (c, acc, 0);
        return;
    }
    if (maschineMode == ModeTracker)                 // RC5t : Keyboard / Chords : le clavier reste a gauche
    {
        if (trackerFull())
            paintTrackerPage (c, acc, 0, true);
        else if (stepMode)                           // RC5d : STEP : les 16 pas restent a gauche
            paintStepScreen (c, acc);
        else
        {
            paintKeyboardScreen (c, acc);
            trackerLegend (c, acc, true, QString ("%1").arg (state.sound.load(), 2, 10, QChar ('0')));
        }
        return;
    }
    if (gridActive())                                // RC4c
    {
        paintGridHalf (c, acc, 0);
        return;
    }
    const bool scenes = maschineMode == ModeScene;
    const int g = state.group, bank = scenes ? patternBar->sceneBank : patternBar->patternBank;
    header (c, scenes ? QString ("SCENES") : "PATTERNS  Group " + groupTitle (state, g), QString ("Bank %1/4").arg (bank + 1), acc);
    const int now = scenes ? sequencer.currentScene() : sequencer.currentPattern (g);
    const int queued = scenes ? sequencer.queuedScene() : sequencer.queuedPattern (g);
    const bool silent = ! scenes && sequencer.groupOff (g);
    for (int p = 1; p <= 16; ++p)
    {
        const int i = bank * seq::kSlotsPerBank + p - 1;
        const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 58;
        const seq::Scene s = scenes ? sequencer.scene (i) : seq::Scene();
        const bool used = scenes ? s.used : sequencer.hasPattern (g, i), chosen = i == now, lit = chosen && ! silent;
        c.fillRect (x, y, 110, 50, lit ? rgb (acc) : used ? rgb (acc.darker (380)) : fc::Rgb { 14, 14, 18 });
        c.frameRect (x, y, 110, 50, chosen ? rgb (acc) : used ? rgb (acc.darker (200)) : fc::Rgb { 44, 44, 52 }, chosen ? 2 : 1);
        if (i == queued)                             // en attente : cadre blanc
            c.frameRect (x - 2, y - 2, 114, 54, fc::kWhite, 2);
        if (! scenes && i == patFrame)               // RC5e2 : cadre du 4D (ambre)
            c.frameRect (x - 4, y - 4, 118, 58, kAmber, 2);
        const fc::Rgb ink = lit ? fc::kBlack : used ? fc::kWhite : kGrey;
        const bool bare = PatternBar::namesOnly && used   // son nom suffit
                          && ! (scenes ? QString::fromStdString (s.name) : QString::fromStdString (sequencer.patternName (g, i))).trimmed().isEmpty();
        if (! bare)
            c.text (x + 5, y + 4, QString ("%1%2").arg (scenes ? "S" : "P").arg (i + 1, 2, 10, QChar ('0')).toStdString(), ink);
        QString tag = modeShiftLabel (p);            // Shift tenu : la fonction du pad
        const bool shifted = ! tag.isEmpty();
        if (! shifted && used && scenes)
            tag = s.locked ? (s.hasFx() ? "LOCK FX" : "LOCK") : s.hasFx() ? "FX" : "";
        const std::string t = tag.toStdString();
        c.text (x + 106 - fc::Canvas::textWidth (t), y + 4, t, lit ? fc::Rgb { 50, 40, 20 } : shifted ? kAmber : kSoft);
        QString text = scenes ? QString::fromStdString (s.name) : QString::fromStdString (sequencer.patternName (g, i));
        if (! used)
            text = "empty";
        else if (text.isEmpty() && ! scenes)         // sans nom : longueur et nombre de notes
        {
            const seq::Pattern pat = sequencer.patternAt (g, i);
            int notes = 0;
            for (int r = 0; r < pat.length; ++r)
                for (const seq::Cell& cell : pat.rows[(size_t) r])
                    notes += ! cell.empty();
            text = QString ("%1 l  %2 n").arg (pat.length).arg (notes);
        }
        else if (text.isEmpty())                     // sans nom : ses premiers patterns
        {
            QStringList parts;
            for (int k = 0; k < kGroups; ++k)
                if (s.pattern[(size_t) k] >= 0)
                    parts << QString ("%1%2%3").arg (groupName (k), k >= 8 ? ":" : "").arg (s.pattern[(size_t) k] + 1);
            text = parts.isEmpty() ? "-" : parts.size() > 4 ? parts.mid (0, 3).join (' ') + " .." : parts.join (' ');
        }
        // RC4b2c : le nom sur 2 lignes s'il est long ; View > Names Only : sans le numero
        const QStringList lines = used ? PatternBar::nameLines (text, 13) : QStringList { text };
        const int top = bare && t.empty() ? (lines.size() > 1 ? 9 : 17) : lines.size() > 1 ? 16 : 27;
        for (int k = 0; k < lines.size(); ++k)
            centered (c, x, 110, y + top + k * 15, lines[k], ink);
    }
}

void MainWindow::paintModeRight (fc::Canvas& c, const QColor& acc) const
{
    if (maschineMode == ModeFile)
    {
        paintFileRight (c, acc);
        return;
    }
    if (maschineMode == ModeNotes)
    {
        paintNotesRight (c, acc);
        return;
    }
    if (maschineMode == ModeMixer)
    {
        paintMixerHalf (c, acc, 1);
        return;
    }
    if (maschineMode == ModeBrowser)                 // RC6a
    {
        paintBrowserRight (c, acc);
        return;
    }
    if (maschineMode == ModePlugin)                  // RC6b
    {
        paintPluginRight (c, acc);
        return;
    }
    if (maschineMode == ModeParams)                  // V6z1
    {
        paintParamsHalf (c, acc, 1);
        return;
    }
    if (maschineMode == ModeSettings)                // A5a
    {
        paintSettingsHalf (c, acc, 1);
        return;
    }
    if (maschineMode == ModeDrums)                   // Drums 1
    {
        paintDrumsHalf (c, acc, 1);
        return;
    }
    if (maschineMode == ModeTracker)                 // RC5t
    {
        paintTrackerPage (c, acc, trackerFull() ? 8 : (state.sound - 1) / 8 * 8, false);
        return;
    }
    if (gridActive())                                // RC4c
    {
        paintGridHalf (c, acc, 1);
        return;
    }
    if (sfxActive())                                 // RC5c
    {
        paintSceneFx (c, acc);
        return;
    }
    const bool scenes = maschineMode == ModeScene;
    const int g = state.group;
    const QString playing = transport->playing() ? "PLAYING" : "STOPPED";
    QStringList help;
    if (! scenes)
    {
        const int cur = sequencer.currentPattern (g), queued = sequencer.queuedPattern (g);
        const QString title = titleOf ("PATTERN", cur, QString::fromStdString (sequencer.patternName (g, cur)));
        const QString state3 = queued == seq::kOff ? "NEXT: OFF" : queued >= 0 ? QString ("NEXT: P%1").arg (queued + 1) : sequencer.groupOff (g) ? "OFF (silent)" : playing;
        statusLine (c, bar (c, title, state3, { "", "", "GROUP", "NAME" }, nameEdit == NameGroup ? 4 : nameEdit == NamePattern ? 8 : 0, acc), title, state3);   // RC5a1
        const seq::Pattern p = sequencer.pattern (g);
        const int row = transport->playing() ? stepPlayRow : -1;
        const int first = p.length > 64 && row >= 0 ? row / 64 * 64 : 0, count = std::clamp (p.length - first, 1, 64);
        const int w = std::clamp (464 / count, 3, 28);
        for (int t = 0; t < seq::kTracks; ++t)       // apercu : une ligne par son (01 en haut)
            for (int k = 0; k < count; ++k)
            {
                const bool note = ! p.rows[(size_t) (first + k)][(size_t) t].empty();
                const int x = 8 + k * w, y = 54 + t * 7;
                if (first + k == row)
                    c.fillRect (x, y, w - 1, 6, note ? fc::kWhite : fc::Rgb { 0, 80, 54 });
                else if (note)
                    c.fillRect (x, y, w - 1, 6, rgb (t == state.sound - 1 ? acc : acc.darker (160)));
                else if ((first + k) % 4 == 0)
                    c.fillRect (x, y + 2, 1, 2, fc::Rgb { 70, 70, 80 });
            }
        const QString lines = p.length > 64 ? QString ("lines %1-%2 of %3").arg (first + 1).arg (first + count).arg (p.length)
                                            : QString ("%1 lines").arg (p.length);
        help << lines + "   Encoder 8: length" << "Pad, or 4D turn + click: choose. Again: off / on." << "DUPLICATE + pad: copy here. ERASE + pad: erase."
             << "< >: bank. Shift + pad: functions.";
    }
    else
    {
        const int cur = sequencer.currentScene();
        const bool has = cur >= 0 && sequencer.scene (cur).used;
        const seq::Scene s = has ? sequencer.scene (cur) : seq::Scene();
        const auto live = sequencer.currentCombo();
        const QString title = has ? titleOf ("SCENE", cur, QString::fromStdString (s.name)) : QString ("NO SCENE: what plays now");
        const QString state3 = sequencer.queuedScene() >= 0 ? "NEXT: " + PatternBar::sceneLabel (sequencer, sequencer.queuedScene()) : playing;
        statusLine (c, bar (c, title, state3, { "LOCK", "FX", "GRID", "NAME" }, (scenesLocked() ? 1 : 0) | (nameEdit == NameScene ? 8 : 0), acc), title, state3);   // RC5a1 ; RC4c : 7 GRID
        for (int k = 0; k < kGroups; ++k)            // le pattern de chaque groupe dans cette scene
        {
            const int x = 8 + (k % 4) * 118, y = 54 + (k / 4) * 29, v = has ? s.pattern[(size_t) k] : live[(size_t) k];
            const QColor color = groupColor (k);
            const bool on = v >= 0 && live[(size_t) k] == v;
            c.fillRect (x, y, 110, 24, on ? rgb (color) : fc::Rgb { 22, 22, 28 });
            c.frameRect (x, y, 110, 24, v == seq::kOff ? fc::Rgb { 60, 60, 70 } : rgb (color));
            const QString pn = v >= 0 && PatternBar::namesOnly ? QString::fromStdString (sequencer.patternName (k, v)).trimmed() : QString();
            centered (c, x, 110, y + 4, ! pn.isEmpty() ? groupName (k) + " " + pn.left (12 - (int) groupName (k).size()) : groupName (k).leftJustified (3) + (v == seq::kFree ? QString ("FREE") : v < 0 ? QString ("--") : QString ("P%1").arg (v + 1, 2, 10, QChar ('0'))),
                      on ? fc::kBlack : v == seq::kOff ? kGrey : fc::kWhite);
        }
        help << "Pad: launch. Empty pad: store what plays." << "SELECT + pad: replace. SELECT + group: FREE." << "DUPLICATE + pad: copy here. ERASE + pad: erase."
             << "< >: bank. Shift + pad: functions.";
    }
    for (int k = 0; k < help.size(); ++k)
        c.text (8, 173 + k * 17, help[k].toStdString(), kSoft);
    if (nameEdit != NameNone)
    {
        c.fillRect (12, 52, 456, 188, fc::Rgb { 14, 14, 20 });
        c.frameRect (12, 52, 456, 188, rgb (acc), 2);
        const QString what = nameEdit == NameGroup ? "GROUP " + groupName (nameGroup)
                             : nameEdit == NamePattern ? QString ("PATTERN %1  %2").arg (nameIndex + 1).arg (groupName (nameGroup)) : QString ("SCENE %1").arg (nameIndex + 1);
        c.text (28, 62, ("NAME  " + what).toStdString(), rgb (acc));
        const int count = nameLength(), step = count > 8 ? 27 : 52, boxW = count > 8 ? 24 : 46, scale = count > 8 ? 2 : 3;
        const QString text = editedName().leftJustified (count, ' ', true);
        for (int k = 0; k < count; ++k)
        {
            const int x = count > 8 ? 25 + k * step : 34 + k * step;
            const bool here = k == namePos;
            c.fillRect (x, 88, boxW, 56, here ? rgb (acc) : fc::Rgb { 32, 32, 42 });
            centered (c, x, boxW, count > 8 ? 100 : 92, QString (text[k]), here ? fc::kBlack : fc::kWhite, scale);
        }
        c.text (28, 156, "Press the same button again: done", kSoft);
        c.text (28, 176, "Shift + Letter: right = a, left = A", kSoft);
        centered (c, 12, 108, 214, "Position", rgb (acc));
        centered (c, 120, 120, 214, "Letter", rgb (acc));
        centered (c, 240, 120, 214, "Ready names", rgb (acc));
    }
    if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s
    {
        c.fillRect (0, 244, 480, 28, fc::Rgb { 30, 30, 38 });
        c.text (8, 250, toastText.left (58).toStdString(), rgb (acc));
    }
}

// RC5e : reglage « Computer view follows the Maschine » ---------------------------------------------
bool MainWindow::viewFollowsMaschine()
{
    return QSettings().value ("maschine/viewFollows", true).toBool();
}

void MainWindow::setViewFollowsMaschine (bool on)
{
    if (! on && viewFollowsMaschine())
        arrangerOn = arrangerMode;                   // la Maschine garde son mode ARRANGER du moment
    QSettings().setValue ("maschine/viewFollows", on);
    if (! on)
        viewBefore = -1;                             // rien a remettre sur l'ordinateur
    if (viewFollowsCombo && viewFollowsCombo->currentIndex() != (on ? 0 : 1))
        viewFollowsCombo->setCurrentIndex (on ? 0 : 1);
    refreshMaschine();
}

void MainWindow::maschineShowTab (int index)
{
    if (index >= 0 && viewFollowsMaschine())
        showLeftTab (index);
}

// RC5e2 : 4D en mode PATTERN ------------------------------------------------------------------------
void MainWindow::patternTurn (int delta)
{
    // 1er cran : le cadre part du pattern en cours ; la banque suit le cadre (< > changent toujours de banque)
    const int start = patFrame >= 0 ? patFrame : std::max (0, sequencer.currentPattern (state.group));
    patFrame = std::clamp (patFrame >= 0 ? start + delta : start, 0, seq::kPatternSlots - 1);
    pageByHand = true;                               // C3
    if (patternBar->patternBank != patFrame / seq::kSlotsPerBank)
    {
        patternBar->patternBank = patFrame / seq::kSlotsPerBank;
        patternBar->refresh (true);
    }
    refreshMaschine();
}
