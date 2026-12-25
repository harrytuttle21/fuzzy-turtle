// Fuzzy John DAW Pulses — fenetre principale : vue TRACKER sur les ecrans de la Maschine (RC5t), comme le
// pilote (draw_tracks, track_function, gestes 4D). Bouton 3 TRACKER : en Pad mode, les 16 pistes sur les
// 2 ecrans (1-8 a gauche, 9-16 a droite) ; en Keyboard / Chords, l'ecran gauche garde le clavier et le
// tracker va sur l'ecran droit. Le curseur est celui du Tracker de l'ordinateur (qui passe devant).
// Encodeurs (Pad mode) : 1 ligne, 2 piste, 3 note, 4 volume, 8 longueur. 4D : tourner / haut-bas = ligne,
// gauche-droite = piste ; a l'arret : appui long + tourner = deplacer la note (Shift : copier), double
// appui = couper / coller. Shift + pad : les fonctions de la serigraphie (shiftPad). Licence : GPLv3.
#include "maschine_draw.h"

#include "piano_roll.h"
#include "tracker_view.h"

using namespace maschinedraw;

namespace
{
constexpr int kHoldMs = 400, kDoubleMs = 400;        // appui long, double appui (comme le pilote)
constexpr int kRows = 12, kTop = 49, kRowH = 16, kX0 = 28, kW = 56;

QString cellText (const seq::Cell& c)
{
    if (c.empty())
        return "---";
    const QList<int> notes = PianoRollView::notesOf (c);
    return session::noteName (c.note) + (notes.size() > 1 ? "+" : "");
}
}

bool MainWindow::trackerFull() const
{
    return ! padKeyboard && ! stepMode;              // Pad mode : les 2 ecrans ; Keyboard / Chords / STEP (RC5d) : l'ecran droit
}

void MainWindow::trackerPressed()
{
    setMaschineMode (maschineMode == ModeTracker ? ModeNone : ModeTracker);
}

void MainWindow::trackerSyncCursor()
{
    // Le curseur du Tracker de l'ordinateur suit la piste choisie (le son choisi)
    patternView->setCurrentCell (std::clamp (patternView->selectedRow(), 0, sequencer.patternLength (state.group) - 1), state.sound - 1);
    if (tracker)
        tracker->update();
}

void MainWindow::trackerMoveLine (int n)
{
    patternView->moveCursor (n, 0);
    if (tracker)
        tracker->update();
    refreshMaschine();
}

void MainWindow::trackerMoveTrack (int n)
{
    selectSound (std::clamp (state.sound + n, 1, 16));
    trackerSyncCursor();
    refreshMaschine();
}

void MainWindow::trackerEdit (bool note, int delta)
{
    const int g = state.group, row = patternView->selectedRow(), track = state.sound - 1;
    seq::Cell c = sequencer.pattern (g).rows[(size_t) row][(size_t) track];
    if (c.empty() || ! delta)
        return;
    // Un seul pas d'annulation pour une suite de crans sur la meme case (comme le pilote)
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - trkEditMs > 1000 || trkEditCell != QPoint (track, row))
        remember (g);
    trkEditMs = now;
    trkEditCell = QPoint (track, row);
    if (note)
    {
        QList<int> notes = PianoRollView::notesOf (c);
        for (const int n : notes)
            if (n + delta < 0 || n + delta > 127)
                return;
        for (int& n : notes)
            n += delta;
        c = PianoRollView::withNotes (c, notes);
    }
    else
        c.velocity = std::clamp (c.velocity + delta, 1, 127);
    sequencer.setCell (g, row, track, c);
    patternView->update();
    if (tracker)
        tracker->update();
    refreshMaschine();
}

bool MainWindow::trackerKnob (int index, int delta)
{
    if (maschineMode != ModeTracker || ! trackerFull())
        return false;                                // Keyboard / Chords : les encodeurs de toujours (5 ligne, 6 note...)
    if (index == 7)
        return false;                                // 8 : longueur du pattern (comme ailleurs)
    if (index > 3)
        return true;
    int& acc = trkKnobAcc[(size_t) index];
    acc += delta;
    const int n = index >= 2 ? delta : acc / 12;     // note et volume : chaque cran ; ligne et piste : plus lent
    if (index < 2)
        acc %= 12;
    else
        acc = 0;
    if (! n)
        return true;
    if (index == 0)
        trackerMoveLine (n);
    else if (index == 1)
        trackerMoveTrack (n);
    else
        trackerEdit (index == 2, n);
    return true;
}

bool MainWindow::trackerModeButton (const QString& name)
{
    // Vrai : le bouton a servi ici. Les autres modes et vues : on sort, et le bouton fait son travail
    if (name == "screen_3")
    {
        setMaschineMode (ModeNone);
        return true;
    }
    if (name == "nav_up" || name == "nav_down")
        trackerMoveLine (name == "nav_down" ? 1 : -1);
    else if (name == "nav_left" || name == "nav_right")
        trackerMoveTrack (name == "nav_right" ? 1 : -1);
    else
    {
        static const QStringList leave { "arranger", "events", "plug_in", "note_repeat", "mixer" };   // RC5d : STEP garde le tracker
        if (leave.contains (name))
            setMaschineMode (ModeNone, name != "mixer");
        return false;
    }
    return true;
}

void MainWindow::trackerTurn (int d)
{
    // 4D tourne : la ligne ; pendant un appui long sur une note (a l'arret) : elle suit (deplacer / copier)
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int g = state.group;
    if (trkPress.down && ! trkPress.drag && ! transport->playing() && ! trkPress.cell.empty() && now - trkPress.t0 >= kHoldMs)
    {
        trkPress.drag = true;
        trkPress.copy = maschineShift;
        const seq::Pattern p = sequencer.pattern (g);
        trkPress.column.clear();
        for (int r = 0; r < p.length; ++r)
            trkPress.column << p.rows[(size_t) r][(size_t) trkPress.track];
        remember (g);
    }
    if (! trkPress.drag)
    {
        trackerMoveLine (d);
        return;
    }
    const int length = sequencer.patternLength (g), t = trkPress.track;
    const int to = std::clamp (patternView->selectedRow() + d, 0, length - 1);
    for (int r = 0; r < trkPress.column.size() && r < length; ++r)   // apercu : la colonne d'origine...
        sequencer.setCell (g, r, t, trkPress.column[r]);
    if (! trkPress.copy)
        sequencer.setCell (g, trkPress.row, t, {});  // ...sans la note (deplacer)
    sequencer.setCell (g, to, t, trkPress.cell);     // ...et la note sous le curseur
    patternView->setCurrentCell (to, t);
    toast (QString ("%1 to line %2 - release to drop").arg (trkPress.copy ? "Copy" : "Move").arg (to + 1, 2, 10, QChar ('0')));
    patternView->update();
    if (tracker)
        tracker->update();
    refreshMaschine();
}

void MainWindow::trackerClick (bool down)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int g = state.group, row = patternView->selectedRow(), t = state.sound - 1;
    if (down)
    {
        trkPress = {};
        trkPress.down = true;
        trkPress.t0 = now;
        trkPress.row = row;
        trkPress.track = t;
        trkPress.cell = sequencer.pattern (g).rows[(size_t) row][(size_t) t];
        return;
    }
    const auto press = std::exchange (trkPress, {});
    if (! press.down || transport->playing())
        return;
    if (press.drag)                                  // fin du glisser : la note reste ou elle est
    {
        const int to = patternView->selectedRow();
        toast (to == press.row && ! press.copy ? QString ("Note not moved")
                                               : QString ("Note %1 to line %2").arg (press.copy ? "copied" : "moved").arg (to + 1, 2, 10, QChar ('0')));
        trkLastClick = 0;
        return;
    }
    if (now - press.t0 >= kHoldMs)                   // appui long sans tourner : rien
    {
        trkLastClick = 0;
        return;
    }
    if (! (now - trkLastClick < kDoubleMs && trkLastCell == QPoint (t, row)))
    {
        trkLastClick = now;                          // 1er appui : on attend le 2e
        trkLastCell = QPoint (t, row);
        return;
    }
    trkLastClick = 0;                                // double appui : couper la note, ou coller sur une ligne vide
    lastArea = Area::Pattern;
    lastNoteViewRoll = false;
    if (! press.cell.empty())
    {
        patternView->setSelection ({ QPoint (t, row) });
        copySelection (true);
        patternView->clearSelection();
        patternView->setCurrentCell (row, t);
        toast ("Note cut - double press on an empty line: paste");
    }
    else if (! clipboard.empty())
    {
        patternView->clearSelection();
        patternView->setCurrentCell (row, t);
        paste();
        patternView->clearSelection();
        patternView->setCurrentCell (row, t);
        toast (QString ("Note pasted line %1").arg (row + 1, 2, 10, QChar ('0')));
    }
    else
        toast ("Nothing to paste (double press on a note = cut)");
    if (tracker)
        tracker->update();
    refreshMaschine();
}

void MainWindow::paintTrackerLights (fc::Mk3Lights& l) const
{
    l.setButton ("screen_3", fc::Shade::Bright);
}

void MainWindow::trackerLegend (fc::Canvas& c, const QColor& acc, bool on, const QString& right) const
{
    // La legende 3 TRACKER dans le bandeau d'un ecran qui n'est pas un mode (pads, Keyboard, Chords)
    c.fillRect (232, 0, 248, 26, rgb (acc));         // le titre s'arrete avant (28 lettres)
    c.fillRect (244, 3, 112, 20, on ? fc::kWhite : rgb (acc.darker (290)));
    centered (c, 244, 112, 5, "TRACKER", on ? fc::kBlack : fc::Rgb { 235, 235, 235 });
    const std::string r = right.left (13).toStdString();
    c.text (472 - fc::Canvas::textWidth (r), 5, r, fc::kBlack);
}

QString MainWindow::maschineChord (const seq::Pattern& p) const
{
    // Comme sur l'ordinateur : la ligne du curseur ; en lecture avec FOLLOW, le dernier accord joue (une mesure en arriere au plus)
    const int length = std::max (1, p.length), track = state.sound - 1;
    if (! (transport->playing() && viewFollow && stepPlayRow >= 0))
        return music::chordTitle (music::notesOf (p.rows[(size_t) std::clamp (patternView->selectedRow(), 0, length - 1)][(size_t) track]));
    for (int back = 0; back < std::min (16, length); ++back)
        if (const seq::Cell& c = p.rows[(size_t) (((stepPlayRow - back) % length + length) % length)][(size_t) track]; ! c.empty())
            return music::chordTitle (music::notesOf (c));
    return {};
}

void MainWindow::paintTrackerPage (fc::Canvas& c, const QColor& acc, int first, bool leftScreen) const
{
    // 8 pistes (first+1 a first+8) ; leftScreen : l'ecran gauche (legende TRACKER, ligne d'infos)
    const int g = state.group, cur = sequencer.currentPattern (g);
    const seq::Pattern p = sequencer.pattern (g);
    const bool playing = transport->playing();
    const int row = patternView->selectedRow(), track = state.sound - 1;
    const QString rec = recButton && recButton->isChecked() ? "REC  " : "";
    const QString name = QString::fromStdString (sequencer.patternName (g, cur)).trimmed();
    const QString title = QString ("P%1 %2 %3").arg (cur + 1, 2, 10, QChar ('0')).arg (name, groupName (g)).simplified();
    if (leftScreen)
        bar (c, title, rec + QString ("%1-%2").arg (first + 1).arg (first + 8), { "", "", "TRACKER", "" }, 4, acc);
    else
        bar (c, trackerFull() ? QString ("TRACKS %1-%2").arg (first + 1).arg (first + 8) : title + QString ("  %1-%2").arg (first + 1).arg (first + 8),
             rec + QString ("Length %1").arg (p.length), {}, 0, acc);
    for (int k = 0; k < 8; ++k)                      // en-tete des pistes : numero et nom (MUTE / SOLO)
    {
        const int t = first + k, x = kX0 + k * kW;
        const bool sel = t == track, silent = ! state.soundAudible (g, t + 1);
        c.fillRect (x, 30, kW - 2, 16, sel ? rgb (acc) : silent ? fc::Rgb { 45, 45, 50 } : rgb (acc.darker (290)));
        const char tag = state.soundMute[(size_t) state.index (g, t + 1)] ? 'M' : state.soundSolo[(size_t) state.index (g, t + 1)] ? 'S' : 0;
        const QString label = QString ("%1").arg (t + 1, 2, 10, QChar ('0'))
                              + (tag == 'M' ? QString ("MUTE") : tag == 'S' ? QString ("SOLO") : padName (g, t + 1).simplified().left (4));
        c.text (x + 2, 30, label.left (6).toStdString(), sel ? fc::kBlack : silent ? fc::Rgb { 120, 120, 120 } : fc::kWhite);
    }
    const int length = std::max (1, p.length);
    const int center = trackerCenter (playing);      // RC5d1 : FOLLOW off : le curseur
    const int top = std::clamp (center - kRows / 2, 0, std::max (0, length - kRows));
    const bool wide = length > 99;
    for (int k = 0; k < kRows && top + k < length; ++k)
    {
        const int r = top + k, y = kTop + k * kRowH;
        if (r == row)
            c.fillRect (0, y - 1, 480, kRowH, fc::Rgb { 45, 45, 55 });
        else if (playing && r == stepPlayRow)
            c.fillRect (0, y - 1, 480, kRowH, fc::Rgb { 0, 55, 38 });
        else if (r % 4 == 0)
            c.fillRect (0, y - 1, 480, kRowH, fc::Rgb { 26, 26, 32 });
        c.text (2, y, QString::number (r + 1).rightJustified (wide ? 3 : 2, '0').toStdString(), r % 4 == 0 ? rgb (acc) : fc::Rgb { 120, 120, 120 });
        for (int t2 = 0; t2 < 8; ++t2)
        {
            const int t = first + t2, x = kX0 + t2 * kW;
            const seq::Cell cell = p.rows[(size_t) r][(size_t) t];
            if (r == row && t == track)
                c.fillRect (x - 1, y - 1, kW - 2, kRowH, rgb (acc.darker (220)));
            const bool silent = ! state.soundAudible (g, t + 1);
            c.text (x + 2, y, cellText (cell).toStdString(), cell.empty() ? fc::Rgb { 80, 80, 80 } : silent ? fc::Rgb { 95, 95, 95 } : fc::kWhite);
            if (! cell.empty())                      // le volume : une petite barre a droite de la case
            {
                const int h = std::max (2, cell.velocity * 13 / 127);
                c.fillRect (x + kW - 7, y + 14 - h, 3, h, silent ? fc::Rgb { 95, 95, 95 } : rgb (acc));
            }
        }
    }
    const seq::Cell cell = p.rows[(size_t) row][(size_t) track];
    if (leftScreen || ! trackerFull())               // en bas : la case du curseur
    {
        const QString info = QString ("Line %1  Track %2  Note %3  Vol %4")
                                 .arg (row + 1, 2, 10, QChar ('0')).arg (track + 1, 2, 10, QChar ('0'))
                                 .arg (cell.empty() ? QString ("---") : cellText (cell)).arg (cell.empty() ? QString ("--") : QString::number (cell.velocity));
        c.text (6, 254, info.toStdString(), kSoft);
        if (const std::string chord = maschineChord (p).toStdString(); ! chord.empty())   // K1 : a droite
            c.text (472 - fc::Canvas::textWidth (chord), 254, chord, fc::kWhite);
    }
    else
        c.text (6, 254, "4D: line / track. Hold + turn: move. Double: cut / paste", kSoft);
    if ((leftScreen || ! trackerFull()) && QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s, au milieu
    {
        const std::string t = toastText.left (50).toStdString();
        const int w = fc::Canvas::textWidth (t) + 24;
        c.fillRect ((480 - w) / 2, 120, w, 30, fc::Rgb { 20, 20, 26 });
        c.frameRect ((480 - w) / 2, 120, w, 30, rgb (acc), 2);
        c.text ((480 - w) / 2 + 12, 127, t, fc::kWhite);
    }
}
