// Fuzzy DAW Pulses — ED1 (28/12, choix 1a 3a) : Edit Sound : Start, End, mode de jeu, Normalize, Fade In, Fade Out et (ED2) Stretch, Tune d'un pad. Le son
// modifie est un nouveau WAV dans le dossier « samples » du projet, toujours fait a partir de l'original, qui n'est jamais touche ;
// l'original et les reglages sont gardes avec le son (session::SoundEdit). Cmd+Z revient au son d'avant. Licence : GPLv3.
#include "main_window_local.h"

// Un nom neuf pour chaque WAV d'essai
std::function<QString()> MainWindow::trialNames()
{
    soundEditTrials = std::make_unique<QTemporaryDir>();   // les essais d'avant s'en vont : plus aucun son ne les joue
    return [this, count = 0] () mutable
    {
        if (! soundEditTrials->isValid())
            return QString();
        QFile::remove (soundEditTrials->filePath (QString ("trial-%1.wav").arg (count - 2)));   // deux de garde : le moteur lit peut-etre le dernier
        return soundEditTrials->filePath (QString ("trial-%1.wav").arg (++count));
    };
}

void MainWindow::editSound (int pad)
{
    const int g = state.group;
    const size_t i = (size_t) session::State::index (g, pad);
    LoopDialog dialog (*engine, state, g, pad, padName (g, pad), groupColor (g), this);
    dialog.setObjectName ("editSound");
    dialog.setTempo (bpmBox->value());                // ED2
    dialog.trialFile = trialNames();
    dialog.beforeKeep = [this, &dialog] { return soundEditPlace (&dialog); };
    openLoopDialog = &dialog;                        // SAMPLING (Maschine) la ferme
    const bool ok = dialog.exec() == QDialog::Accepted;
    openLoopDialog = nullptr;
    engine->renderSound (0);
    const bool sound = ok && dialog.soundChanged();
    const bool zone = ok && state.samples[i] == dialog.openedSample()
        && (dialog.modeBefore() != state.playMode[i] || dialog.startBefore() != state.loopStart[i] || dialog.endBefore() != state.loopEnd[i]);
    if (sound || zone)
    {
        SoundCopy before = takeSound (g, pad);
        before.mode = dialog.modeBefore();
        before.loopStart = dialog.startBefore();
        before.loopEnd = dialog.endBefore();
        bool kept = true;
        if (sound)
        {
            session::SoundEdit edit = dialog.edit();
            const QString file = edit.neutral() ? edit.original : keepRendered (dialog.editedFile(), edit.original);
            kept = ! file.isEmpty();
            if (kept)
            {
                edit.file = file;
                state.samples[i] = file;
                state.soundEdit[i] = edit.neutral() ? session::SoundEdit {} : edit;
            }
            sentSamples[i] = "?";                    // le moteur jouait l'essai (ou : il reprend le son d'avant)
        }
        if (kept || zone)
        {
            UndoStep step;
            step.label = tr ("Edit sound");
            step.sounds.push_back ({ (int) i, before });
            std::lock_guard<std::mutex> lk (undoLock);
            undoStack.push_back (std::move (step));
            if (undoStack.size() > 100)
                undoStack.erase (undoStack.begin());
            redoStack.clear();
        }
    }
    // Ce que la fenetre a envoye au moteur est maintenant la reference
    sentLoops[i] = QString ("%1;%2;%3").arg (state.playMode[i] == session::State::Loop || state.playMode[i] == session::State::LoopSP)
                       .arg (state.loopStart[i].load()).arg (state.loopEnd[i].load());
    syncSamples();
    refreshAll();
}

// Le WAV va dans le dossier du projet, qui doit exister : comme Convert to WAV
bool MainWindow::soundEditPlace (QWidget* parent)
{
    if (! project.file.isEmpty())
        return true;
    return QMessageBox::question (parent, tr ("Edit Sound"), tr ("The edited sound goes into the project folder.\nSave the project first?"),
                                  QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Save) == QMessageBox::Save
        && saveProjectAs() && ! project.file.isEmpty();
}

// « Kick.wav » -> « Kick_edit.wav ». Le meme rendu deja la (memes reglages, meme original) sert encore ; un autre : un numero, car
// Cmd+Z et le projet enregistre peuvent encore avoir besoin du premier
QString MainWindow::keepRendered (const QString& rendered, const QString& original, bool* wrote)
{
    const QString folder = QFileInfo (project.file).absolutePath() + "/samples";
    QDir().mkpath (folder);
    QString base = QFileInfo (original).completeBaseName();
    if (! base.endsWith ("_edit"))
        base += "_edit";
    const QFileInfo made (rendered);
    if (made.size() == 0)
    {
        QMessageBox::warning (this, tr ("Edit Sound"), tr ("The edited sound could not be written. Nothing was changed."));
        return {};
    }
    for (const QFileInfo& f : QDir (folder).entryInfoList ({ "*.wav" }, QDir::Files, QDir::Name))
        if (f.fileName().startsWith (base) && f.size() == made.size() && sameContent (f.filePath(), rendered))
            return f.filePath();
    SampleCopies copies;
    copies.files.append ({ rendered, freeWavName (folder, base + ".wav", {}), made.size(), false });
    copies.bytes = made.size();
    QStringList failed;
    if (! runCopies (copies, failed) || copies.files.isEmpty())
    {
        QMessageBox::warning (this, tr ("Edit Sound"), tr ("The edited sound could not be written. Nothing was changed.") + "\n" + failed.join ("\n"));
        return {};
    }
    if (wrote != nullptr)                            // un nouveau fichier, pas un WAV deja la
        *wrote = true;
    return copies.files.first().to;
}

// Octet par octet : deux fondus de fermeture peuvent ne differer qu'au milieu d'un long fichier
bool MainWindow::sameContent (const QString& a, const QString& b)
{
    QFile x (a), y (b);
    if (! x.open (QIODevice::ReadOnly) || ! y.open (QIODevice::ReadOnly) || x.size() != y.size())
        return false;
    while (! x.atEnd())
        if (const QByteArray part = x.read (1 << 20); part.isEmpty() || part != y.read (1 << 20))
            return false;
    return true;
}

// ------------------------------------------------------------------------------- ED3 (28/12, choix 1a 2a) : un bloc audio

void MainWindow::editClip (int track, int index)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size() || openLoopDialog)
        return;
    LoopDialog::ClipTarget target;
    target.clip = state.multi[track].clips[index];
    const QString from = target.clip.file;
    for (const auto& t : state.multi)
        for (const auto& c : t.clips)
            target.others += c.file == from ? 1 : 0;
    --target.others;
    target.spare = freeClipSlot();
    target.play = [this, track, like = target.clip] (int slot, double in, double keep)
    {
        session::Clip c = like;
        c.fileIn = in;
        c.keep = keep;
        return playClipAlone (track, slot, c);
    };
    LoopDialog dialog (*engine, state, target, QFileInfo (target.clip.sourceFile()).fileName(), QColor (90, 150, 220), this);
    dialog.setObjectName ("editSound");
    dialog.setTempo (transport->bpm());
    dialog.trialFile = trialNames();
    dialog.beforeKeep = [this, &dialog] { return soundEditPlace (&dialog); };
    openLoopDialog = &dialog;                        // SAMPLING (Maschine) la ferme aussi
    const bool ok = dialog.exec() == QDialog::Accepted;
    openLoopDialog = nullptr;
    engine->renderSound (0);
    playClipAlone (track, -1, {});
    if (target.spare >= 0 && sentClips[(size_t) target.spare].isEmpty())   // l'essai quitte la memoire du moteur
        engine->loadClip (target.spare, {});
    if (! ok || ! dialog.soundChanged())
        return;
    session::SoundEdit edit = dialog.edit();
    edit.file = edit.neutral() ? edit.original : keepRendered (dialog.editedFile(), edit.original);
    if (edit.file.isEmpty())
        return;
    clipEdits.push_back ({ track, index, from, edit, dialog.allBlocks(), project.file });
    if (transport->playing())
        statusBar()->showMessage (tr ("Edit Sound: the block changes at the next Stop"), 5000);
    else
        applyClipEdits();
}

// A l'arret seulement : jamais de trou dans la musique
void MainWindow::applyClipEdits()
{
    int batch = 0, changed = 0;
    for (const ClipEdit& e : std::exchange (clipEdits, {}))
    {
        if (e.project != project.file)               // un autre projet a ete ouvert entre-temps
            continue;
        QList<std::pair<int, int>> blocks;           // piste, place : la photo pour Cmd+Z partage la memoire tant que rien ne change
        for (int t = 0; t < state.multi.size(); ++t)
            for (int i = 0; i < state.multi[t].clips.size(); ++i)
                if (state.multi.at (t).clips.at (i).file == e.from && (e.others || (t == e.track && i == e.index)))
                    blocks.append ({ t, i });
        if (blocks.isEmpty())
        {
            statusBar()->showMessage (tr ("Edit Sound: this block has moved or gone, nothing was changed"), 5000);
            continue;
        }
        if (e.batch == 0 || e.batch != batch)        // ED3b : tous les blocs d'une commande : une seule etape
        {
            rememberMulti (e.batch == 0 ? tr ("Edit sound") : tr ("Stretch blocks"));
            changed = 0;
        }
        batch = e.batch;
        changed += (int) blocks.size();
        for (const auto& [t, i] : blocks)
        {
            session::Clip* c = &state.multi[t].clips[i];
            const bool was = c->edited() && c->edit.newBpm > 0;
            const double ratio = e.edit.factor() / (c->edited() ? c->edit.factor() : 1.0);
            // Son tempo : le nouveau ; Stretch enleve : celui du son d'origine
            if (e.edit.newBpm > 0)
                c->bpm = std::clamp (e.edit.newBpm, 20.0, 400.0);
            else if (was)
                c->bpm = std::clamp (c->edit.bpm, 20.0, 400.0);
            c->fileIn *= ratio;                      // la meme coupe, dans le son etire
            c->keep *= ratio;
            c->length *= ratio;
            c->file = e.edit.file;
            c->edit = e.edit.neutral() ? session::SoundEdit {} : e.edit;
            c->error.clear();
            c->wave.clear();
            c->clampFades();
        }
        statusBar()->showMessage (tr ("Edit Sound: %n block(s) changed", "", changed), 3000);
    }
    syncClips();
    multiChanged();
}

// « Hold to preview » : ce passage seul, sur sa piste, donc avec son volume et ses effets. slot -1 : fini, tout est remis en place
bool MainWindow::playClipAlone (int track, int slot, const session::Clip& like)
{
    if (slot < 0)
    {
        if (clipAlone < 0)
            return true;
        clipAlone = -1;
        if (! transport->playing())
            engine->stopClips();
        sentClipTracks = {};
        sentClipSpots = {};
        transport->resendMultiLoop();
        syncMultiTimeline();
        return true;
    }
    if (transport->playing() || track < 0 || track >= std::min ((int) state.multi.size(), (int) session::State::kMultiFxTracks))
        return false;
    clipAlone = track;
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        engine->clearClipSpots (t);
    const auto& t = state.multi[track];
    engine->setClipTrack (track, false, true, t.volume * (state.masterVolume.load() / 100.0) * (state.audioVolume.load() / 100.0), t.pan);
    engine->setClipSpot (track, 0, slot, 0, like.fileIn, like.keep, like.fadeIn, like.fadeOut);
    engine->setClipLoop (-1, -1);
    engine->playClips (0);
    return true;
}
