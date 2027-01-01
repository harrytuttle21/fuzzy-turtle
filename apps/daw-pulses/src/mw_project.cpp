// Fuzzy John DAW Pulses — fenetre principale : projets .fuzzy (New, Open, Save, Save As, recents) et annuler / retablir.
// Partie de MainWindow (etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
#include "live_fx.h"
#include "main_window_local.h"

QString MainWindow::projectsDir() const
{
    return QSettings().value ("projectsDir", Project::defaultDir()).toString();
}

// RC1 : tant que le dossier des projets n'en contient aucun, File > Open s'ouvre sur les anciens (depot)
QString MainWindow::openStartDir() const
{
    const QString dir = projectsDir(), old = Project::repoDir();
    const bool any = ! QDir (dir).entryList ({ "*.fuzzy" }, QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
    return any || old.isEmpty() ? dir : old;
}

void MainWindow::updateTitle()
{
    setWindowTitle (QString ("%1%2 — Fuzzy John DAW Pulses").arg (project.name, projectModified ? " *" : ""));
    if (projectLabel)
        projectLabel->setText (QString ("%1%2").arg (project.name, projectModified ? " *" : ""));
}

void MainWindow::projectChanged()
{
    // Tempo, volumes et patterns viennent d'etre remplaces : l'affichage suit
    if (mixer)
        mixer->update();
    if (soundMixer)
        soundMixer->update();
    {
        const QSignalBlocker block (lengthBox);
        lengthBox->setValue (sequencer.patternLength (state.group));
    }
    patternView->update();
    refreshGroups();
    syncArp();                                       // V6p : les motifs d'arpege du projet
    refreshArpPanel();
    refreshMaschine();
    projectModified = false;
    updateTitle();
}

void MainWindow::newProject()
{
    if (! maybeSave())
        return;
    transport->stop();
    liveFx->letGo();                                 // PF1
    forgetAllCopies();                               // P3e
    setlistRun.onStage = false;                      // SL1
    loopsBeforeProject();                            // V6y11
    project.reset();
    sequencer.reset();                               // patterns, scenes : tout repart de zero
    drumsForgetTrials();                             // Drums 2a
    if (songsRefresh)
        songsRefresh();
    if (songSceneListRefresh)                        // 09/12 : listes de scenes (vue Song, Scenes > List,
        songSceneListRefresh();                      // gestionnaire de patterns) : celles du projet
    if (sceneListRefresh)
        sceneListRefresh();
    if (patternManagerRefresh)
        patternManagerRefresh();
    state.swing = 0;                                 // nouveau projet : sans swing
    state.notes = {};                                // RC4b4 : fiche vide
    if (swingBox)
    {
        const QSignalBlocker block (swingBox);
        swingBox->setValue (0);
    }
    for (auto* sb : { songButton, songTransportButton })   // SONG : celui du projet
        if (sb)
        {
            const QSignalBlocker block (sb);
            sb->setChecked (sequencer.songMode());
        }
    for (int g = 0; g < kGroups; ++g)
    {
        state.groupVolume[(size_t) g] = 100;
        state.groupPan[(size_t) g] = 64;
        state.groupOut[(size_t) g] = 0;              // E3
        state.groupMidi[(size_t) g] = {};            // 31/12 : reglage general
        state.padShift[(size_t) g] = 0;              // lot 6
        state.groupLabel[(size_t) g].clear();
    }
    applyGroupMidi();
    state.resetSounds();
    state.clearFx();                                 // nouveau projet : sans effets (V5b)
    state.clearBuses();                              // BUS1
    state.multi.clear();                             // V6j1 : nouveau projet : pas de pistes dans le Multi
    state.soloAll = false;                           // V6j1 : ni « Solo affects all »
    if (muteSoloRule() != "keep")                    // A2b : nouveau projet : Mute / Solo remis a zero (sauf Keep)
        state.clearMuteSolo();
    syncSamples();
    syncClips (true);                                // V6j1 : le moteur libere les blocs de l'ancien projet
    if (multiView)
        multiChanged();
    refreshMuteSolo();
    state.masterVolume = 100;
    state.audioVolume = 100;                         // AV1
    bpmBox->setValue (QSettings().value ("general/newBpm", 120).toInt());   // Settings > General
    if (const int len = QSettings().value ("general/newLength", 16).toInt(); len != sequencer.patternLength (0))
        for (int g = 0; g < kGroups; ++g)
            sequencer.setPatternLength (g, len);
    newProjectKeys();                                // V6y4 : la tonalite actuelle, groupes non lies
    for (auto& v : state.padShift)
        v = 0;
    refreshPadsSpin();
    project.fromApp (sequencer, state, bpmBox->value());
    project.markSaved();
    clearHistory();
    QSettings().remove ("lastProject");
    projectChanged();
}

QString MainWindow::muteSoloRule()
{
    const QString r = QSettings().value ("project/muteSolo", "reset").toString();
    return r == "keep" || r == "save" ? r : QString ("reset");
}

MainWindow::MuteSolo MainWindow::muteSoloNow() const
{
    MuteSolo m;
    for (size_t i = 0; i < m.groupMute.size(); ++i)
    {
        m.groupMute[i] = state.groupMute[i];
        m.groupSolo[i] = state.groupSolo[i];
    }
    for (size_t i = 0; i < m.soundMute.size(); ++i)
    {
        m.soundMute[i] = state.soundMute[i];
        m.soundSolo[i] = state.soundSolo[i];
    }
    m.audioMute = state.audioMute;                   // AV1
    m.audioSolo = state.audioSolo;
    return m;
}

void MainWindow::restoreMuteSolo (const MuteSolo& m)
{
    for (size_t i = 0; i < m.groupMute.size(); ++i)
    {
        state.groupMute[i] = m.groupMute[i];
        state.groupSolo[i] = m.groupSolo[i];
    }
    for (size_t i = 0; i < m.soundMute.size(); ++i)
    {
        state.soundMute[i] = m.soundMute[i];
        state.soundSolo[i] = m.soundSolo[i];
    }
    state.audioMute = m.audioMute;                   // AV1
    state.audioSolo = m.audioSolo;
}

void MainWindow::openProject()
{
    if (! maybeSave())
        return;
    // Un projet = un dossier NOM.fuzzy ; on choisit le project.json qu'il contient
    QDir().mkpath (projectsDir());
    const QString path = QFileDialog::getOpenFileName (this, tr ("Open Project (choose project.json in a .fuzzy folder)"),
                                                       openStartDir(), tr ("Fuzzy project (project.json)"));
    if (! path.isEmpty())
        openProjectFile (path);
}

bool MainWindow::openProjectFile (const QString& path, bool quiet)
{
    pluginsSuspended = false;                        // projet (re)ouvert : les plugins rejouent
    setlistRun.onStage = setlistRun.busy;            // SL1
    engineCrashes.clear();
    loadCrashCount.clear();                          // RC5e3 : les plugins mis de cote aussi
    setAsidePlugins.clear();
    playCrashCount.clear();                          // 3b : la seance repart de zero
    drumsForgetTrials();                             // Drums 2a
    Project loaded;
    QString error;
    if (! loaded.load (path, error))
    {
        if (! quiet)
            QMessageBox::warning (this, tr ("Open Project"), error);
        return false;
    }
    transport->stop();
    liveFx->letGo();                                 // PF1 : l'effet tenu ne passe pas au morceau suivant
    forgetAllCopies();                               // P3e : ce projet repart de ses fichiers
    loopsBeforeProject();                            // V6y11 : couper les boucles, ou les garder
    project = loaded;
    int bpm = 120;
    const MuteSolo before = muteSoloNow();          // A2b : pour « Keep »
    project.toApp (sequencer, state, bpm);
    applyGroupMidi();                                // 31/12 : le MIDI OUT de ce morceau, groupe par groupe
    songView->clearAudioPick();                      // S2a
    const QString rule = muteSoloRule();             // A2b : Reset (defaut) / Keep / Save with the project
    if (rule == "keep")
        restoreMuteSolo (before);
    else if (rule == "reset" || ! state.muteSoloInProject)
        state.clearMuteSolo();
    refreshMuteSolo();
    groupSound.fill (0);                             // V6y4 : memoire des sons par groupe : projet neuf
    applyProjectKeys();                              // lot 6b : tonalite des groupes (ou l'actuelle)
    for (int g = 0; g < kGroups; ++g)                // Song 2a : un groupe encore vide est « nouveau » : Drums Roles eteint
        if (std::all_of (&state.samples[(size_t) state.index (g, 1)], &state.samples[(size_t) state.index (g, 1)] + 16, [] (const QString& s) { return s.isEmpty(); })
            && ! sequencer.groupHasNotes (g) && state.groupPads[(size_t) g].roleNames.isEmpty())
            state.groupPads[(size_t) g].roles = false;
    bpmBox->setValue (bpm);
    project.fromApp (sequencer, state, bpm);          // reference pour savoir s'il est modifie
    retryClosedPlugins();                            // RC4b3 : disque rebranche, plugin installe entre-temps
    syncSamples();
    syncClips (true);                                // onglet Multi (V6a) : les blocs du projet (tous recharges)
    if (multiView)
        multiChanged();
    if (songsRefresh)
        songsRefresh();                              // la liste des songs du projet
    if (songSceneListRefresh)                        // 09/12 : listes de scenes (vue Song, Scenes > List,
        songSceneListRefresh();                      // gestionnaire de patterns) : celles du projet
    if (sceneListRefresh)
        sceneListRefresh();
    if (patternManagerRefresh)
        patternManagerRefresh();
    if (swingBox)                                    // SWING du projet
    {
        const QSignalBlocker block (swingBox);
        swingBox->setValue (state.swing.load());
    }
    for (auto* sb : { songButton, songTransportButton })   // SONG : celui du projet
        if (sb)
        {
            const QSignalBlocker block (sb);
            sb->setChecked (sequencer.songMode());
        }
    clearHistory();
    project.markSaved();
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    if (projectLabel)
        projectChanged();
    if (missingDialog)
        missingDialog->close();                      // la liste de l'ancien projet
    if (! quiet)                                     // RC4b : fichiers introuvables : proposer de les chercher
        QTimer::singleShot (0, this, [this] { offerMissingFiles (false); });
    return true;
}

bool MainWindow::saveProject()
{
    browserUndoTrial();                              // RC6a : un essai du BROWSER n'est pas enregistre
    if (project.file.isEmpty())
        return saveProjectAs();
    if (followFolder() == Followed::Gone)            // NOM1a : ne plus recreer un dossier sans ses samples
    {
        QMessageBox box (QMessageBox::Warning, tr ("Save Project"),
                         tr ("The folder of %1 is not there any more:\n%2\n\nIt was moved or deleted, or its disk is unplugged. Plug the disk in and save again, or save the project somewhere else.")
                             .arg (project.name, QDir::toNativeSeparators (QFileInfo (project.file).absolutePath())), QMessageBox::Cancel, this);
        QAbstractButton* other = box.addButton (tr ("Save As..."), QMessageBox::AcceptRole);
        box.exec();
        return box.clickedButton() == other && saveProjectAs();
    }
    savePluginStates (QFileInfo (project.file).absolutePath());   // reglages des plugins (avant le projet)
    project.fromApp (sequencer, state, bpmBox->value());
    QString error;
    // Enregistre dans le dossier du projet ouvert (meme s'il n'est pas dans le dossier par defaut)
    if (! project.saveIn (QFileInfo (project.file).absolutePath(), error))
    {
        QMessageBox::warning (this, tr ("Save Project"), error);
        return false;
    }
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    projectModified = false;
    updateTitle();
    statusBar()->showMessage (tr ("Saved %1").arg (project.file), 3000);
    return true;
}

// RC2 : le nom est propose sans « .fuzzy » : si ce projet existe, NOM.fuzzy est un dossier, et la fenetre
// s'ouvrait DEDANS, sans nom. Projet jamais enregistre : un nom libre (UNTITLED, UNTITLE2, UNTITLE3...)
QString MainWindow::saveAsStart() const
{
    const QDir dir (projectsDir());
    QString name = project.name;
    if (project.file.isEmpty())
        for (int n = 2; n < 100 && dir.exists (name + ".fuzzy"); ++n)
        {
            const QString number = QString::number (n);
            name = project.name.left (Project::kNameLength - number.size()) + number;
        }
    return dir.filePath (name);
}

bool MainWindow::saveProjectAs (bool withSamples)
{
    browserUndoTrial();                              // RC6a
    // Emplacement et nom au choix ; le projet est un dossier NOM.fuzzy
    // 08/12 : on part toujours du dossier des projets (Preferences > General > Projects folder)
    const QString startDir = projectsDir();
    QDir().mkpath (startDir);
    const QString path = QFileDialog::getSaveFileName (this, withSamples ? tr ("Save Project With Samples") : tr ("Save Project As"),
                                                       saveAsStart(),
                                                       tr ("Fuzzy project (*.fuzzy)"), nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty())
        return false;
    QString base = QFileInfo (path).fileName();
    if (base.endsWith (".fuzzy", Qt::CaseInsensitive))
        base.chop (6);
    const QString name = Project::cleanName (base);
    const QString dir = QFileInfo (path).absolutePath();
    // 08/12 : pas de projet DANS un autre projet (il ne pourrait plus etre deplace)
    for (QDir up (dir); ; )
    {
        if (up.dirName().endsWith (".fuzzy", Qt::CaseInsensitive))
        {
            QMessageBox::warning (this, withSamples ? tr ("Save Project With Samples") : tr ("Save Project As"),
                                  tr ("A project cannot be saved inside another project (%1).\nChoose another folder, for example the Projects folder.")
                                      .arg (up.dirName()));
            return false;
        }
        if (! up.cdUp())
            break;
    }
    const QString folder = Project::folderFor (dir, name);
    const QString target = folder + "/project.json";
    if (QFile::exists (target) && QFileInfo (target).absoluteFilePath() != project.file
        && QMessageBox::question (this, tr ("Save Project As"),
                                  tr ("A project named %1 already exists here. Replace it?").arg (name))
               != QMessageBox::Yes)
        return false;
    const bool isNew = ! QFileInfo::exists (folder);
    QDir().mkpath (folder);

    // SWS1 (mw_save_copies.cpp) : les fichiers son vont dans NOM.fuzzy/samples, et le projet utilise les copies
    SampleCopies copies;
    QStringList failed;
    if (! copyIntoProject (folder, withSamples, copies, failed))
    {
        if (isNew)                                   // annule : pas de dossier vide derriere
        {
            QDir().rmdir (folder + "/samples");
            QDir().rmdir (folder);
        }
        return false;
    }
    const QString oldName = project.name;
    project.name = name;
    savePluginStates (folder);                       // reglages des plugins (avant le projet)
    project.fromApp (sequencer, state, bpmBox->value());
    QString error;
    if (! project.save (dir, error))
    {
        project.name = oldName;
        useCopies (copies, true);                    // SWS1 : le projet ouvert reste comme avant
        dropCopies (copies);
        QMessageBox::warning (this, tr ("Save Project"), error);
        return false;
    }
    // 08/12 : le dossier des projets ne change plus tout seul (seulement dans Preferences > General)
    rememberRecent (project.file);   // dernier projet + File > Open Recent
    projectModified = false;
    updateTitle();
    if (withSamples)
        tellCopies (copies, failed);
    else
        statusBar()->showMessage (tr ("Saved %1").arg (project.file), 3000);
    if (base.simplified().size() > Project::kNameLength)   // NOM1 : un nom coupe ne passe plus inapercu
        QMessageBox::information (this, tr ("Save Project As"), tr ("A title has %1 characters at most. Saved as:\n%2").arg (Project::kNameLength).arg (project.name));
    if (! withSamples && ! failed.isEmpty())
        QMessageBox::warning (this, tr ("Save Project As"), tr ("Not copied, the new project still uses the old folder:") + "\n" + failed.join ("\n"));
    return true;
}

bool MainWindow::maybeSave()
{
    if (! project.modified (sequencer, state, bpmBox->value()))
        return true;
    // Don't Save / Cancel / Save : 1re lettre en gras soulignee = sa touche (D, C, S, avec ou sans Cmd).
    // Cancel est choisi par defaut (Entree ne perd rien).
    QDialog box (this);
    box.setWindowTitle (tr ("Unsaved changes"));
    auto* col = new QVBoxLayout (&box);
    auto* text = new QLabel (tr ("Save the changes to project <b>%1</b>?").arg (project.name.toHtmlEscaped()));
    text->setContentsMargins (6, 6, 6, 10);
    col->addWidget (text);
    auto* row = new QHBoxLayout;
    int answer = 0;                                  // 0 = Cancel, 1 = Don't Save, 2 = Save
    auto button = [&] (const QString& word, int value)
    {
        auto* b = new QPushButton;
        auto* inner = new QHBoxLayout (b);
        inner->setContentsMargins (14, 0, 14, 0);
        auto* l = new QLabel (QString ("<b><u>%1</u></b>%2").arg (word.left (1).toHtmlEscaped(), word.mid (1).toHtmlEscaped()));
        l->setAttribute (Qt::WA_TransparentForMouseEvents);
        l->setStyleSheet ("background: transparent;");
        l->setAlignment (Qt::AlignCenter);
        inner->addWidget (l);
        b->setMinimumSize (l->sizeHint().width() + 34, 30);
        connect (b, &QPushButton::clicked, &box, [&box, &answer, value] { answer = value; box.accept(); });
        for (const QString& key : { word.left (1), "Ctrl+" + word.left (1) })   // Ctrl = Cmd sur Mac
            connect (new QShortcut (QKeySequence (key), &box), &QShortcut::activated, b, &QPushButton::click);
        row->addWidget (b);
        return b;
    };
    button (tr ("Don't Save"), 1);
    row->addStretch();
    auto* cancel = button (tr ("Cancel"), 0);
    auto* save = button (tr ("Save"), 2);
    save->setObjectName ("accent");
    col->addLayout (row);
    cancel->setDefault (true);
    cancel->setFocus();
    box.exec();
    if (answer == 2)
        return saveProject();
    return answer == 1;
}

void MainWindow::remember (int group)
{
    std::lock_guard<std::mutex> lk (undoLock);
    // Rien de gros sur la pile : appele aussi par l'Arp et par les pads de la Maschine (REC), 512 Ko de pile sur Mac
    UndoStep& step = undoStack.emplace_back();
    step.group = group;
    step.patternIndex = sequencer.currentPattern (group);
    sequencer.copyPattern (group, step.pattern);
    if (undoStack.size() > 100)                       // 100 pas en arriere (patterns de 256 lignes)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

MainWindow::UndoStep MainWindow::capture (const UndoStep& like) const
{
    UndoStep now;
    now.label = like.label;
    now.group = like.group;
    now.trackFrom = like.trackTo;                    // V6l : l'inverse du deplacement
    now.trackTo = like.trackFrom;
    if (like.mix.track >= 0 && like.mix.track < state.multi.size())   // F2
        now.mix = { like.mix.track, state.multi[like.mix.track].volume, state.multi[like.mix.track].pan, state.multi[like.mix.track].sends };
    if (like.bus.has)                                // BUS1
        now.bus = busMixNow();
    if (like.hasMulti)                               // V6m : le Multi tel qu'il est maintenant
    {
        now.hasMulti = true;
        now.multi = state.multi;
        now.multiBpm = state.multiBpm;               // T2
        for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        {
            const int c = session::State::multiFxChain (t);
            now.multiFxPath.push_back (state.fxPath[(size_t) c]);
            now.multiFxParams.push_back (state.fxParams[(size_t) c]);   // B1
            now.multiFxBypass.push_back (state.fxBypass[(size_t) c]);
            now.multiFxOff.push_back (state.fxChainOff[(size_t) c]);
        }
    }
    if (like.fxChain >= 0)                           // V6x : la voie d'effets telle qu'elle est maintenant
    {
        now.fxChain = like.fxChain;
        now.fxMoveFrom = like.fxMoveTo;              // un deplacement : l'inverse
        now.fxMoveTo = like.fxMoveFrom;
        now.fxPath = state.fxPath[(size_t) like.fxChain];
        now.fxBypass = state.fxBypass[(size_t) like.fxChain];
        now.fxParams = state.fxParams[(size_t) like.fxChain];   // V6z1
        now.fxOff = state.fxChainOff[(size_t) like.fxChain];
    }
    if (like.shift.step != 0)                        // T1 : le meme decalage, dans l'autre sens
    {
        now.shift = like.shift.inverse();
        now.keys = state.groupKey;
    }
    for (const auto& f : like.files)                 // D3 : l'echange dans l'autre sens
        now.files.append (f.back());
    if (like.group >= 0)
        now.pattern = sequencer.patternAt (like.group, like.patternIndex);
    for (const auto& gs : like.groups)
        now.groups.push_back ({ gs.group, sequencer.groupPatterns (gs.group), state.groupVolume[(size_t) gs.group].load(), state.groupLabel[(size_t) gs.group], state.groupPads[(size_t) gs.group], state.groupSend[(size_t) gs.group] });
    for (const auto& entry : like.sounds)
        now.sounds.push_back ({ entry.first, takeSound (entry.first / 16, entry.first % 16 + 1) });
    if (like.clip.track >= 0)                         // V6e : le bloc tel qu'il est maintenant
    {
        now.clip = like.clip;
        if (like.clip.track < state.multi.size() && like.clip.index < state.multi[like.clip.track].clips.size())
        {
            const session::Clip& c = state.multi[like.clip.track].clips[like.clip.index];
            now.clip.start = c.start;
            now.clip.fileIn = c.fileIn;
            now.clip.keep = c.keep;
            now.clip.fadeIn = c.fadeIn;               // V6f
            now.clip.fadeOut = c.fadeOut;
            now.clip.bpm = c.bpm;                     // T2
            now.clip.tempo = state.multiBpm;
        }
    }
    for (UndoStep::ClipPlace p : like.clips)                    // MA1
    {
        if (p.track < state.multi.size() && p.index < state.multi[p.track].clips.size())
        {
            const session::Clip& c = state.multi[p.track].clips[p.index];
            p = { p.track, p.index, p.file, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut, c.bpm, state.multiBpm };
        }
        now.clips.push_back (p);
    }
    for (const auto& row : like.fxRows)               // MA1
        now.fxRows.push_back ({ row.first, takeChain (row.first) });
    if (like.hasScenes)
    {
        now.hasScenes = true;
        for (int i = 0; i < seq::kPatternSlots; ++i)
            now.scenes.push_back (sequencer.scene (i));
        now.songs = sequencer.allSongs();
        now.songIndex = sequencer.currentSong();
    }
    return now;
}

void MainWindow::rememberPatterns (int g, const QString& label)
{
    // Avant une action du gestionnaire de patterns : Cmd+Z remet les patterns du groupe et les scenes
    UndoStep step;
    step.label = label;
    if (g >= 0)                                      // -1 : les scenes seulement
        step.groups.push_back ({ g, sequencer.groupPatterns (g), state.groupVolume[(size_t) g].load(), state.groupLabel[(size_t) g], state.groupPads[(size_t) g], state.groupSend[(size_t) g] });
    step.hasScenes = true;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        step.scenes.push_back (sequencer.scene (i));
    step.songs = sequencer.allSongs();
    step.songIndex = sequencer.currentSong();
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::rememberSounds (const std::vector<std::pair<int, int>>& pads, const std::vector<int>& groups, const QString& label)
{
    // Avant de changer des sons (et des groupes entiers) : Cmd+Z les remet
    UndoStep step;
    step.label = label;
    for (const auto& [g, p] : pads)
        step.sounds.push_back ({ state.index (g, p), takeSound (g, p) });
    for (int g : groups)
    {
        step.groups.push_back ({ g, sequencer.groupPatterns (g), state.groupVolume[(size_t) g].load(), state.groupLabel[(size_t) g], state.groupPads[(size_t) g], state.groupSend[(size_t) g] });
        for (int p = 1; p <= 16; ++p)
            step.sounds.push_back ({ state.index (g, p), takeSound (g, p) });
    }
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::rememberClip (int track, int index, const QString& label)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
        return;
    const session::Clip& c = state.multi[track].clips[index];
    UndoStep step;
    step.label = label;
    step.clip = { track, index, c.file, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut, c.bpm, state.multiBpm };
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::rememberFx (int chain, const QString& label, int moveFrom, int moveTo)
{
    // V6x : avant de changer les effets d'une voie (Add, Replace, Remove, Paste, Move) ;
    // Bypass et voie coupee ne passent pas ici (gestes de jeu)
    if (chain < 0 || chain >= session::State::kFxChains)
        return;
    UndoStep step;
    step.label = label;
    step.fxChain = chain;
    step.fxMoveFrom = moveFrom;
    step.fxMoveTo = moveTo;
    step.fxPath = state.fxPath[(size_t) chain];
    step.fxBypass = state.fxBypass[(size_t) chain];
    step.fxParams = state.fxParams[(size_t) chain];   // V6z1
    step.fxOff = state.fxChainOff[(size_t) chain];
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::clearHistory()
{
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.clear();
    redoStack.clear();
}

void MainWindow::undo (bool redoIt)
{
    UndoStep step;
    {
        std::lock_guard<std::mutex> lk (undoLock);
        auto& from = redoIt ? redoStack : undoStack;
        auto& to = redoIt ? undoStack : redoStack;
        if (from.empty())
        {
            statusBar()->showMessage (redoIt ? tr ("Nothing to redo") : tr ("Nothing to undo"), 1200);
            return;
        }
        step = from.back();
        from.pop_back();
        to.push_back (capture (step));
    }
    if (step.group >= 0)
    {
        // Le pattern ou la modification a eu lieu (il peut ne plus etre celui qui joue)
        sequencer.setPatternAt (step.group, step.patternIndex, step.pattern);
        if (sequencer.currentPattern (step.group) != step.patternIndex && ! transport->playing())
            sequencer.selectPattern (step.group, step.patternIndex, false);
        drumsRefresh();                              // Drums 2d : Length et Signature de l'onglet Drums
    }
    for (const auto& gs : step.groups)
    {
        sequencer.setGroupPatterns (gs.group, gs.patterns);
        state.groupVolume[(size_t) gs.group] = gs.volume;
        state.groupLabel[(size_t) gs.group] = gs.label;
        state.groupPads[(size_t) gs.group] = gs.pads;   // RC4b2c
        state.groupSend[(size_t) gs.group] = gs.sends;   // BUS1
    }
    if (! step.groups.empty())
        syncBuses();
    if (! step.groups.empty())
        loadGroupKey();
    if (step.hasScenes)
    {
        for (int i = 0; i < (int) step.scenes.size(); ++i)
            sequencer.setScene (i, step.scenes[(size_t) i]);
        if (! step.songs.empty())
        {
            const bool mode = sequencer.songMode();
            sequencer.setAllSongs (step.songs, step.songIndex);
            sequencer.setSongMode (mode);
            multiChanged();                          // MA2 : END suit l'audio d'aujourd'hui
        }
        if (songView)
            songView->update();
        if (songsRefresh)
            songsRefresh();
    }
    if (step.fxChain >= 0)                            // V6x : effets d'une voie du mixeur
    {
        const size_t c = (size_t) step.fxChain;
        if (step.fxMoveFrom >= 0)                     // deplacement : on le refait a l'envers
            moveFx (step.fxChain, step.fxMoveTo, step.fxMoveFrom, false);
        else
        {
            state.fxPath[c] = step.fxPath;
            state.fxBypass[c] = step.fxBypass;
            state.fxParams[c] = step.fxParams;           // V6z1
            state.fxChainOff[c] = step.fxOff;
            syncFx();
            updateMixers();
        }
        statusBar()->showMessage (QString ("%1 (%2, %3)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label,
                                                               fxChainName (step.fxChain)), 1500);
        return;
    }
    if (step.mix.track >= 0)                          // F2 : volume ou pan d'une piste audio
    {
        if (step.mix.track < state.multi.size())
        {
            state.multi[step.mix.track].volume = step.mix.volume;
            state.multi[step.mix.track].pan = step.mix.pan;
            state.multi[step.mix.track].sends = step.mix.sends;   // BUS2
            syncMultiTimeline();
            multiChanged();
            if (maschine)
                maschine->updateScreens();
        }
        mixLast.clear();                              // le geste suivant : une nouvelle etape
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.bus.has)                                 // BUS1 : envois, volume, pan, nom des bus
    {
        for (size_t b = 0; b < step.bus.name.size(); ++b)
        {
            state.busName[b] = step.bus.name[b];
            state.busVolume[b] = step.bus.volume[b];
            state.busPan[b] = step.bus.pan[b];
        }
        state.audioVolume = step.bus.audio;           // AV1
        setAudioMain (step.bus.audio, false);
        state.groupSend = step.bus.sends;
        state.soundSend = step.bus.soundSends;        // BUS2
        syncBuses();
        updateMixers();
        mixLast.clear();
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.hasMulti)                                // V6m : ajout de piste, depot de fichiers
    {
        restoreMulti (step);
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.trackFrom >= 0)                          // V6l : piste du Multi deplacee : on la remet
    {
        moveMultiTrack (step.trackTo, step.trackFrom, false);
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (! step.clips.empty())                         // MA1 : les fondus de plusieurs pistes (le son n'est pas recharge)
    {
        for (const auto& p : step.clips)
            if (p.track < state.multi.size() && p.index < state.multi[p.track].clips.size() && state.multi[p.track].clips[p.index].file == p.file)
            {
                session::Clip& c = state.multi[p.track].clips[p.index];
                c.fadeIn = p.fadeIn;
                c.fadeOut = p.fadeOut;
                c.clampFades();
            }
        syncMultiTimeline();
        multiChanged();
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (! step.fxRows.empty())                        // MA1 : les effets copies sur plusieurs pistes
    {
        std::vector<int> chains;
        for (const auto& row : step.fxRows)
            chains.push_back (row.first);
        refreshFxFiles (chains);                      // un Redo les retrouve comme ils sont
        for (const auto& row : step.fxRows)
            putChain (row.first, row.second, false);
        syncFx();
        updateMixers();
        multiChanged();
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.clip.track >= 0)                         // V6e : rognage d'un bloc du Multi
    {
        const auto& cp = step.clip;
        if (cp.track < state.multi.size() && cp.index < state.multi[cp.track].clips.size()
            && state.multi[cp.track].clips[cp.index].file == cp.file)
        {
            session::Clip& c = state.multi[cp.track].clips[cp.index];
            c.start = cp.tempo > 0 && cp.tempo != state.multiBpm ? cp.start * cp.tempo / state.multiBpm : cp.start;   // T2 : a sa mesure
            c.bpm = cp.bpm;
            c.fileIn = cp.fileIn;
            c.keep = cp.keep;
            c.fadeIn = cp.fadeIn;                     // V6f
            c.fadeOut = cp.fadeOut;
            syncMultiTimeline();
            if (multiView)
                multiChanged();
        }
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;                                       // rien d'autre dans ce pas
    }
    if (! step.files.isEmpty())                       // D3 : Convert to WAV
    {
        swapFiles (step.files);
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    if (step.shift.step != 0)                         // T1 : Transpose Notes
    {
        sequencer.shiftNotes (step.shift);
        state.groupKey = step.keys;
        loadGroupKey();
        notesShifted();
        statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"), step.label), 1500);
        return;
    }
    for (const auto& [i, s] : step.sounds)
        putSound (i / 16, i % 16 + 1, s);
    if (! step.sounds.empty() || ! step.groups.empty())
    {
        syncSamples();
        refreshAll();
        refreshPadArps();                            // V6s : repere « ARP » des pads
        arpUndoSound = -1;                           // le geste suivant : un nouveau pas d'annulation
    }
    const int shown = step.group >= 0 ? step.group : ! step.groups.empty() ? step.groups.back().group
                    : ! step.sounds.empty() ? step.sounds.back().first / 16 : state.group.load();
    if (shown != state.group)                         // on montre le groupe concerne
        selectGroup (shown);
    showPatternState();
    patternBar->refresh (true);
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    if (patternManagerRefresh)
        patternManagerRefresh();
    if (sceneListRefresh)
        sceneListRefresh();
    if (songSceneListRefresh)                        // 09/12 : scenes de la vue Song aussi
        songSceneListRefresh();
    if (palette)
        palette->refresh();
    if (groupColRefresh)
        groupColRefresh();                           // L1 : Pattern select aussi (un pattern efface revient)
    statusBar()->showMessage (QString ("%1 (%2)").arg (redoIt ? tr ("Redo") : tr ("Undo"),
                                                       step.label.isEmpty() ? groupName (shown) : step.label), 1500);
}

void MainWindow::rememberRecent (const QString& file)
{
    if (file.isEmpty())
        return;
    if (file == project.file)
        noteFolder();                                // NOM1a
    QSettings s;
    s.setValue ("lastProject", file);
    QStringList list = s.value ("recentProjects").toStringList();
    list.removeAll (file);
    list.prepend (file);
    while (list.size() > 10)
        list.removeLast();
    s.setValue ("recentProjects", list);
}

void MainWindow::fillRecentMenu (QMenu* menu)
{
    menu->clear();
    QStringList list = QSettings().value ("recentProjects").toStringList();
    if (list.isEmpty() && ! QSettings().value ("lastProject").toString().isEmpty())
        list << QSettings().value ("lastProject").toString();   // avant cette version : le dernier
    int shown = 0;
    for (const QString& file : list)
    {
        if (! QFileInfo::exists (file))
            continue;                                // projet deplace ou efface : pas dans la liste
        // Nom du projet = le dossier NOM.fuzzy ; le chemin en infobulle
        const QString name = QFileInfo (QFileInfo (file).absolutePath()).completeBaseName();
        auto* a = menu->addAction (name, this, [this, file]
        {
            if (maybeSave())
                openProjectFile (file);
        });
        a->setToolTip (file);
        a->setStatusTip (file);
        ++shown;
    }
    if (shown == 0)
        menu->addAction (tr ("(no recent project)"))->setEnabled (false);
    menu->addSeparator();
    menu->addAction (tr ("Clear Menu"), this, []
    {
        QSettings().remove ("recentProjects");
    });
    menu->setToolTipsVisible (true);
}

// ------------------------------------------------------------------------------- HUB2 : un projet demande de l'exterieur
void MainWindow::comeToFront()
{
    if (isMinimized())
        showNormal();
    raise();
    activateWindow();
}

QString MainWindow::askedToOpen (const QString& file)
{
    if (exportRun.phase > 0)
        return tr ("an export is running");
    if (QApplication::activeModalWidget() != nullptr)   // une question attend deja une reponse : pas une deuxieme par-dessus
    {
        comeToFront();
        return tr ("a window waits for an answer");
    }
    comeToFront();
    QTimer::singleShot (0, this, [this, file] { openAsked (file); });   // apres la reponse au Hub : les questions bloquent
    return {};
}

void MainWindow::openAsked (const QString& file)
{
    if (QFileInfo (project.file).canonicalFilePath() == QFileInfo (file).canonicalFilePath())
    {
        toast (tr ("%1 is already open").arg (project.name));
        return;
    }
    if (transport->playing())                        // en scene : jamais couper le son sans le demander
    {
        QMessageBox box (QMessageBox::Question, tr ("Open Project"),
                         tr ("%1 is playing. Stop it and open %2?").arg (project.name, QFileInfo (QFileInfo (file).absolutePath()).completeBaseName()), QMessageBox::NoButton, this);
        box.setObjectName ("stopAndOpen");
        auto* go = box.addButton (tr ("Stop and Open"), QMessageBox::AcceptRole);
        box.setDefaultButton (box.addButton (QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != go)
            return;
    }
    if (maybeSave())
        openProjectFile (file);
}

// R1 : projet au demarrage (le dernier ouvert) et « * » dans le titre
void MainWindow::openStartProject()
{
    Project::repoDir();                              // RC1 : retenir ou sont les anciens projets
    QSettings settings;
    // --- projet : le dernier ouvert revient au demarrage ; « * » dans le titre si modifie
    // (Settings > General : on peut demander de partir d'un projet vide)
    const QString last = settings.value ("general/reopenLast", true).toBool() ? settings.value ("lastProject").toString() : QString();
    const bool asked = ! opts.project.isEmpty() && openProjectFile (opts.project, true);   // HUB2 : celui du Hub
    if (! asked && (last.isEmpty() || ! openProjectFile (last, true)))
    {
        newProjectKeys();                            // V6y4 : projet vide : tonalite actuelle, aucun lien
        project.fromApp (sequencer, state, bpmBox->value());
        project.markSaved();
    }
    else
        QTimer::singleShot (900, this, [this] { offerMissingFiles (false); });   // RC4b : fenetre deja affichee
    projectTimer.setInterval (500);
    connect (&projectTimer, &QTimer::timeout, this, [this]
    {
        drumsStylesTick();                           // Drums 2a
        const bool m = project.modified (sequencer, state, bpmBox->value());
        QString empties;                             // Drums 1a (E1c) : un groupe devient vide ou ne l'est plus
        for (int g = 0; g < kGroups; ++g)
            empties += groupEmpty (g) ? '1' : '0';
        for (int g = 0; g < kGroups; ++g)            // 31/12 : ou part au MIDI OUT (le repere « MIDI »)
            empties += engine->midiOutChannel (g) > 0 ? '1' : '0';
        if (empties != emptyGroupsKey)
        {
            emptyGroupsKey = empties;
            refreshMuteSolo();                       // boutons de groupes, colonne Groups, Maschine
        }
        if (m != projectModified)
        {
            projectModified = m;
            updateTitle();
        }
    });
    projectTimer.start();
    updateTitle();
}
