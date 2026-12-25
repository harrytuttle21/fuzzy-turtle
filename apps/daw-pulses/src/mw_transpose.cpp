// Fuzzy John DAW Pulses — fenetre principale : Transpose Notes (T1, 25/12) : les notes enregistrees d'un ou de plusieurs
// groupes, dans tous leurs patterns, et la Root qui suit (choix 1a, 2a). Licence : GPLv3.
#include "main_window_local.h"
#include "transpose_dialog.h"

void MainWindow::openTranspose (const QList<int>& groups)
{
    TransposeDialog d (sequencer, state, groups, [this] (int g, int s) { return padName (g, s); }, this);
    if (d.exec() == QDialog::Accepted)
        transposeGroups (d.plan());
}

int MainWindow::transposeGroups (const TransposePlan& plan)
{
    // Tout ou rien : une note qui sortirait du clavier (ou entrerait dans les touches de fonction) : rien ne change
    seq::NoteShift shift;
    shift.step = plan.step;
    for (size_t i = 0; i < shift.from.size(); ++i)
        if (plan.moves[i])
            shift.from[i] = shift.floor[i] = plan.keepBelow[i];
    const seq::ShiftCheck check = sequencer.checkShift (shift);
    if (plan.step == 0 || check.track >= 0 || check.notes == 0)
        return 0;
    // Le choix de chaque son est garde dans le projet (coche : seulement s'il differe du choix de depart)
    for (int g : plan.groups)
    {
        const auto use = sequencer.noteUse (g);
        for (int s = 1; s <= 16; ++s)
            if (use[(size_t) s - 1].notes > 0)
            {
                const size_t i = (size_t) state.index (g, s);
                const bool usual = TransposeDialog::movesByDefault (state, g, s, use[(size_t) s - 1]);
                state.soundMoves[i] = plan.moves[i] == usual ? 0 : plan.moves[i] ? 1 : 2;
                state.soundKeepBelow[i] = plan.keepBelow[i];
            }
    }
    {
        UndoStep step;                               // pas de copie des patterns (des Mo) : le decalage inverse suffit
        step.label = tr ("Transpose");
        step.shift = shift.inverse();
        step.keys = state.groupKey;
        std::lock_guard<std::mutex> lk (undoLock);
        undoStack.push_back (std::move (step));
        if (undoStack.size() > 100)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    sequencer.shiftNotes (shift);
    QString linked;
    if (plan.root && plan.step % 12 != 0)
    {
        // Un groupe lie (LINK) a un groupe qui ne bouge pas : sa Root est commune, elle reste
        bool outside = false;
        for (int g = 0; g < kGroups; ++g)
            outside = outside || (state.keyLinked[(size_t) g] && ! plan.groups.contains (g) && sequencer.groupHasNotes (g));
        for (int g = 0; g < kGroups; ++g)
        {
            const bool in = plan.groups.contains (g), link = state.keyLinked[(size_t) g];
            if (link && outside)
            {
                if (in)
                    linked = tr (" (Root not changed: linked with other groups)");
                continue;
            }
            bool linkedIn = false;                   // groupe vide, mais lie a un groupe deplace : il suit
            for (int k : plan.groups)
                linkedIn = linkedIn || (link && state.keyLinked[(size_t) k]);
            if (in || linkedIn)
                state.groupKey[(size_t) g].root = ((state.groupKey[(size_t) g].root + plan.step) % 12 + 12) % 12;
        }
        loadGroupKey();
    }
    notesShifted();
    const QString by = QString ("%1%2").arg (plan.step > 0 ? "+" : "").arg (plan.step);
    toast (QString ("TRANSPOSE %1 : %2 NOTES").arg (by).arg (check.notes));
    statusBar()->showMessage (tr ("%1 note(s) moved by %2 semitone(s)%3").arg (check.notes).arg (by, linked), 5000);
    return check.notes;
}

void MainWindow::notesShifted()
{
    // Les vues qui montrent des notes ; les notes choisies du Piano Roll n'existent plus a cette hauteur
    if (pianoRoll)
        pianoRoll->clearSelection();
    showPatternState();
    patternBar->refresh (true);
    if (sceneView)
        sceneView->update();
    if (sceneGrid)
        sceneGrid->update();
    if (songView)
        songView->update();
    refreshAll();
    refreshMaschine();
}
