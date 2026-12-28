// Fuzzy John DAW Pulses — vue Drums : agir sur le son d'une ligne (C2, 23/12) : boutons M / S, clic droit sur le nom
// (charger, fenetre du plugin, Sync, Reset, Empty, Clear Notes), fichiers glisses ; sur la Maschine, Shift tenu :
// boutons au-dessus de l'ecran gauche : 2 LOAD (BROWSER), 3 RESET, 4 EMPTY pour la ligne choisie. Licence : GPLv3.
#include "main_window_local.h"

#include "drums_view.h"

using session::State;

void MainWindow::connectDrumSounds()
{
    connect (drumsView, &DrumsView::muteClicked, this, [this] (int pad, bool solo) { toggleSound (state.group, pad, solo); });
    connect (drumsView, &DrumsView::soundMenuRequested, this, &MainWindow::drumsSoundMenu);
    connect (drumsView, &DrumsView::filesDropped, this, [this] (int pad, const QStringList& files)
    {
        drumsView->selectedPad = pad;
        dropFilesOnPad (pad, files);
    });
}

// Fichiers laches sur un pad (vues Pads et Drums)
void MainWindow::dropFilesOnPad (int pad, const QStringList& files)
{
    if (files.isEmpty())
        return;
    if (session::isInstrumentPath (files.first()))   // instrument SFZ / Decent Sampler
        return importInstrument (files.first(), pad);
    // Un fichier = ce pad ; plusieurs = ce pad et les suivants (par ordre de nom)
    for (int k = 0; k < files.size() && pad + k <= 16; ++k)
        setPadSample (state.group, pad + k, files[k]);
    selectSound (pad);
}

void MainWindow::drumsSoundMenu (int pad, const QPoint& at)
{
    const int g = state.group;
    const size_t i = (size_t) state.index (g, pad);
    const QString file = state.samples[i];
    const bool plugin = plugins::isPluginSound (file), full = ! soundIsEmpty (g, pad);
    drumsView->selectedPad = pad;
    drumsView->update();
    refreshMaschine();
    QMenu menu (this);
    auto* title = menu.addAction (tr ("Sound %1: %2").arg (pad, 2, 10, QChar ('0')).arg (padName (g, pad)));
    title->setEnabled (false);
    menu.addSeparator();
    auto* load = menu.addAction (tr ("Load Sample..."));
    auto* loadPlugin = menu.addAction (tr ("Load Instrument Plugin..."));
    menu.addSeparator();
    auto* window = menu.addAction (tr ("Open Plugin Window"));
    window->setEnabled (plugin);
    QAction* restart = crashedPlugins.contains ((int) i) ? menu.addAction (tr ("Restart Plugin")) : nullptr;   // P3b
    auto* sync = menu.addAction (tr ("Sync to Tempo and Play"));
    sync->setCheckable (true);
    sync->setEnabled (plugin);
    sync->setChecked (plugin && plugins::syncOn (file));
    menu.addSeparator();
    auto* reset = menu.addAction (tr ("Reset Sound Settings"));
    reset->setToolTip (tr ("Volume, pan, pitch, cutoff, release, polyphony, play mode, loop and reverse"));
    auto* empty = menu.addAction (tr ("Empty Sound (keeps the notes)"));
    reset->setEnabled (full);
    empty->setEnabled (full);
    auto* fresh = menu.addAction (tr ("Default Sound (%1)").arg (g >= 8 ? tr ("empty in A2-H2") : soundName (pad)));   // C2b : comme dans la vue Pads
    fresh->setEnabled (state.synth[i] != -1 || ! file.isEmpty());
    auto* notes = menu.addAction (tr ("Clear Notes (whole pattern)"));
    notes->setEnabled (drumsHasNotes (pad) && ! drumsLocked());
    menu.setToolTipsVisible (true);
    QAction* chosen = menu.exec (at);
    if (chosen == load)
        loadSampleDialog (pad);
    else if (chosen == loadPlugin)
        loadPluginDialog (pad);
    else if (chosen == window)
        openPluginWindow (g, pad);
    else if (chosen && chosen == restart)
        restartPlugin ((int) i);
    else if (chosen == sync)
        setPluginSync ({ file }, sync->isChecked());
    else if (chosen == reset)
        resetSound (g, pad);
    else if (chosen == empty)
    {
        rememberSounds ({ { g, pad } }, {}, tr ("Empty sound"));
        emptyPads (g, { pad }, true);
    }
    else if (chosen == fresh)
    {
        rememberSounds ({ { g, pad } }, {}, tr ("Default sound"));
        emptyPads (g, { pad }, false);
    }
    else if (chosen == notes)
        drumsClearNotes (pad);
}

bool MainWindow::drumsHasNotes (int pad) const
{
    const seq::Pattern p = sequencer.pattern (state.group);
    for (int r = 0; r < p.length; ++r)
        if (! p.rows[(size_t) r][(size_t) (pad - 1)].empty())
            return true;
    return false;
}

void MainWindow::drumsClearNotes (int pad)
{
    const int g = state.group;
    remember (g);
    for (int r = 0; r < sequencer.patternLength (g); ++r)
        sequencer.setCell (g, r, pad - 1, seq::Cell {});
    drumsEdited();
}

// Reset (choix 1a) : volume, pan, pitch, cutoff, release, polyphonie, mode de jeu, boucle, Reverse. Restent : le son, son
// nom, sa couleur, son Arp, ses effets, ses liens et ses coupures. Son d'un kit : les reglages du kit (choix 2a).
void MainWindow::resetSound (int g, int pad)
{
    if (soundIsEmpty (g, pad))
        return;
    rememberSounds ({ { g, pad } }, {}, tr ("Reset sound"));
    const size_t i = (size_t) state.index (g, pad);
    if (state.edited (i) && QFileInfo (state.soundEdit[i].original).isFile())   // ED1 : Start et End repartent de zero : les fondus aussi
        state.samples[i] = QString (state.soundEdit[i].original);
    const QString file = state.sourceFile (i);
    const bool instrument = plugins::isPluginSound (file) || session::isInstrumentPath (file);
    QString kit;
    const QJsonObject o = ! file.isEmpty() && ! instrument ? kitSound (file, kit) : QJsonObject();
    const auto take = [&o] (const char* what, int fresh, int lo, int hi) { return std::clamp (o[what].toInt (fresh), lo, hi); };
    state.soundVolume[i] = take ("volume", 100, 0, 127);
    state.soundPan[i] = take ("pan", 64, 0, 127);
    state.soundPitch[i] = take ("pitch", 64, 0, 127);
    state.soundCutoff[i] = take ("cutoff", 90, 0, 127);
    state.releaseMs[i] = take ("release", 150, 5, 5000);
    state.soundPoly[i] = take ("polyphony", State::kPoly, 1, 16);
    // une batterie joue jusqu'au bout (comme loadKit) ; un plugin ou un instrument tient la note ; sinon : celui du pad
    state.playMode[i] = take ("mode", ! kit.isEmpty() ? (int) State::OneShot : instrument ? (int) State::Gate : State::defaultMode (pad), 0, State::kPlayModes - 1);
    state.soundReverse[i] = o["reverse"].toBool (false);
    state.loopStart[i] = (float) std::clamp (o["loop"].toObject()["start"].toDouble (0.0), 0.0, 1.0);
    state.loopEnd[i] = (float) std::clamp (o["loop"].toObject()["end"].toDouble (1.0), 0.0, 1.0);
    refreshSpLoops();                                // plus en Loop SP : sa boucle s'arrete
    syncSamples();
    refreshAll();
    toast (QString ("SOUND %1: SETTINGS RESET").arg (pad, 2, 10, QChar ('0')) + (kit.isEmpty() ? QString() : QString (" (KIT %1)").arg (kit.toUpper())));
}

// Le kit de ce fichier (son nom, vide : pas un kit) et ce que kit.json dit de ce son
QJsonObject MainWindow::kitSound (const QString& file, QString& kit)
{
    const QFileInfo info (file);
    const QString folder = info.absolutePath();
    kit.clear();
    if (! QFile::exists (folder + "/kit.json") && ! QFile::exists (folder + "/roles.txt") && ! listKits().contains (folder))
        return {};
    kit = QFileInfo (folder).fileName();
    const int at = (int) kitPads (folder).indexOf (info.absoluteFilePath());   // sa place dans le kit (le pad a pu changer)
    return at < 0 ? QJsonObject() : kitSettings (folder)[QString::number (at + 1)].toObject();
}

// empty : « None » (plus de son) ; sinon le son par defaut du pad
void MainWindow::emptyPads (int g, const QList<int>& list, bool empty)
{
    for (int p : list)
    {
        const size_t k = (size_t) state.index (g, p);
        state.synth[k] = empty ? 0 : -1;             // 0 = aucun instrument (« None » du pilote)
        state.samples[k].clear();
        state.soundLabel[k].clear();                 // V6r : nom automatique
        state.soundColor[k] = QColor();              // V6y13 : couleur du groupe
        state.soundArp[k] = {};                      // V6s : pas d'Arp
        noteRepeat->setArp ((int) k, {});
    }
    syncSamples();
    refreshAll();
}

// Maschine, Shift tenu : 2 LOAD, 3 RESET, 4 EMPTY (choix 3a)
bool MainWindow::drumsSoundButton (const QString& name)
{
    if (! maschineShift || (name != "screen_2" && name != "screen_3" && name != "screen_4"))
        return false;
    const int g = state.group, pad = drumsView->selectedPad;
    if (name == "screen_2")
    {
        browserPressed();                            // sur la ligne choisie ; BROWSER a nouveau : retour ici
        toast (QString ("LOAD ON SOUND %1 (BROWSER: BACK)").arg (pad, 2, 10, QChar ('0')));
    }
    else if (soundIsEmpty (g, pad))
        toast (QString ("SOUND %1 IS EMPTY").arg (pad, 2, 10, QChar ('0')));
    else if (name == "screen_3")
        resetSound (g, pad);
    else
    {
        rememberSounds ({ { g, pad } }, {}, tr ("Empty sound"));
        emptyPads (g, { pad }, true);
        toast (QString ("SOUND %1 EMPTIED").arg (pad, 2, 10, QChar ('0')));
    }
    return true;
}
