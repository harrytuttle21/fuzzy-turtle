// Fuzzy John DAW Pulses — vue Piano Roll. Licence : GPLv3.
#include "keyboard_view.h"
#include "piano_roll.h"

#include <QHelpEvent>
#include <QToolTip>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
bool isBlack (int pitch)
{
    const int n = pitch % 12;
    return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}
}

PianoRollView::PianoRollView (seq::Sequencer& s, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (s), state (st)
{
    setMouseTracking (true);
    setAcceptDrops (true);                           // fichiers MIDI
    repaint.setInterval (250);                       // A2 : 250 ms a l'arret (avant : 60 ms tout le temps)
    connect (&repaint, &QTimer::timeout, this, [this] { if (isVisible()) update(); });
    repaint.start();
}

void PianoRollView::setPlaying (bool on)
{
    playing = on;
    repaint.setInterval (on ? 60 : 250);             // A2 : en lecture, les notes enregistrees apparaissent vite
    if (! on)
        playPos = -1;
    update();
}

QRectF PianoRollView::playBand (double pos) const
{
    const int len = std::max (1, sequencer.patternLength (state.group));
    const double x = xOfRow (std::fmod (pos, (double) len));
    return QRectF (x - 3, 0, 6 + colWidth() + 2, height());
}

void PianoRollView::setPlayPos (double pos)
{
    // A2 : seule la bande autour de l'ancienne et de la nouvelle position est redessinee
    if (pos == playPos)
        return;
    if (playPos >= 0)
        update (playBand (playPos).toAlignedRect());
    playPos = pos;
    if (playPos >= 0)
        update (playBand (playPos).toAlignedRect());
}

QList<int> PianoRollView::notesOf (const seq::Cell& c)
{
    QList<int> out;
    if (c.empty())
        return out;
    out << c.note;
    for (int n : c.extra)
        if (n >= 0)
            out << n;
    return out;
}

seq::Cell PianoRollView::withNotes (seq::Cell base, const QList<int>& notes)
{
    if (notes.isEmpty())
        return {};
    // E2 : chaque note garde sa velocite : par sa hauteur, ou par sa place si tout l'accord est transpose
    const QList<int> old = notesOf (base);
    const int shift = old.isEmpty() ? 0 : notes[0] - old[0];
    bool shifted = shift != 0 && old.size() == notes.size();
    for (int i = 0; shifted && i < notes.size(); ++i)
        shifted = notes[i] - old[i] == shift;
    const auto place = [&] (int i) { return shifted ? i : (int) old.indexOf (notes[i]); };
    const auto force = [&] (int i)                   // (sans limite : les ecarts restent justes)
    {
        const int at = place (i);
        return base.velocity + (at > 0 ? base.gap[(size_t) at - 1] : 0);
    };
    const auto when = [&] (int i)                    // E2c : pareil pour le decalage fin
    {
        const int at = place (i);
        return base.offset + (at > 0 ? base.late[(size_t) at - 1] : 0);
    };
    seq::Cell out = base;
    out.note = notes[0];
    out.velocity = seq::Cell::limited (force (0));
    out.offset = seq::Cell::inRow (when (0));
    out.extra.fill (-1);
    out.gap.fill (0);
    out.late.fill (0);
    for (int i = 1; i < notes.size() && i <= seq::kChordExtra; ++i)
    {
        out.extra[(size_t) i - 1] = notes[i];
        out.gap[(size_t) i - 1] = force (i) - out.velocity;
        out.late[(size_t) i - 1] = when (i) - out.offset;
    }
    return out;
}

void PianoRollView::centerOn (int pitch)
{
    setTopPitch (pitch + visiblePitches() / 2);
}

int PianoRollView::visibleRows() const
{
    const int length = std::max (1, sequencer.patternLength (state.group));
    return std::clamp ((int) std::lround (length * 100.0 / zoomPercent), 1, length);
}

int PianoRollView::visiblePitches() const
{
    return std::max (1, (notesBottom() - kHeader) / rowPx);
}

void PianoRollView::setZoomX (int percent)
{
    zoomPercent = std::clamp (percent, 100, 1600);
    setScrollX (firstRowShown);
}

void PianoRollView::setRowHeight (int px)
{
    const int middle = topPitch - visiblePitches() / 2;     // garder le milieu en place
    rowPx = std::clamp (px, 3, 30);
    setTopPitch (middle + visiblePitches() / 2);
}

void PianoRollView::setScrollX (int first)
{
    const int length = std::max (1, sequencer.patternLength (state.group));
    firstRowShown = std::clamp (first, 0, std::max (0, length - visibleRows()));
    update();
    emit viewChanged();
}

void PianoRollView::setTopPitch (int pitch)
{
    topPitch = std::clamp (pitch, std::min (127, visiblePitches() - 1), 127);
    update();
    emit viewChanged();
}

double PianoRollView::colWidth() const
{
    return (width() - kKeys) / double (visibleRows());
}

double PianoRollView::xOfRow (double row) const { return kKeys + (row - firstRowShown) * colWidth(); }
double PianoRollView::rowAt (double x) const { return (x - kKeys) / colWidth() + firstRowShown; }
double PianoRollView::yOfPitch (int pitch) const { return kHeader + (topPitch - pitch) * rowPx; }
int PianoRollView::pitchAt (double y) const { return std::clamp (topPitch - (int) std::floor ((y - kHeader) / rowPx), 0, 127); }

bool PianoRollView::noteAt (const QPointF& p, int& row, int& pitch, bool& edge) const
{
    // La note la plus recente qui couvre ce point (une note peut durer plusieurs lignes)
    const seq::Pattern pat = sequencer.pattern (state.group);
    const int y = pitchAt (p.y());
    for (int r = pat.length - 1; r >= 0; --r)
    {
        const seq::Cell& c = pat.rows[(size_t) r][(size_t) track()];
        if (! notesOf (c).contains (y))
            continue;
        // RC5e1 : une note qui deborde du pattern s'attrape au bord qu'on voit (la fin du pattern)
        const double x0 = xOfRow (r + c.offsetOf (y) / double (seq::kTiming)), x1 = xOfRow (std::min (r + c.length, pat.length));
        if (p.x() >= x0 && p.x() <= x1)
        {
            row = r;
            pitch = y;
            edge = x1 - p.x() < std::min (7.0, (x1 - x0) / 3);
            return true;
        }
    }
    return false;
}

void PianoRollView::removeNote (int row, int pitch)
{
    seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track()];
    QList<int> notes = notesOf (c);
    notes.removeAll (pitch);
    sequencer.setCell (state.group, row, track(), withNotes (c, notes));
}

QRectF PianoRollView::noteBox (int r, const seq::Cell& c, int pitch) const
{
    const double cw = colWidth();
    const double late = c.offsetOf (pitch) / double (seq::kTiming);
    return QRectF (xOfRow (r + late) + 1, yOfPitch (pitch) + 1, std::max (4.0, (c.length - late) * cw - 2), rowPx - 2);
}

QList<QPoint> PianoRollView::selection() const
{
    QList<QPoint> out;
    for (int k : sel)
        out << QPoint (k / 128, k % 128);
    return out;
}

void PianoRollView::selectAll()
{
    const seq::Pattern pat = sequencer.pattern (state.group);
    sel.clear();
    for (int r = 0; r < pat.length; ++r)
        for (int p : notesOf (pat.rows[(size_t) r][(size_t) track()]))
            sel.insert (key (r, p));
    update();
}

int PianoRollView::deleteSelection()
{
    if (sel.isEmpty())
        return 0;
    emit aboutToEdit();
    const int n = (int) sel.size();
    for (int k : sel)
        removeNote (k / 128, k % 128);
    sel.clear();
    emit edited();
    update();
    return n;
}

int PianoRollView::transpose (int step)
{
    QList<int> keys = sel.values();
    if (keys.isEmpty() && lastNote >= 0)
        keys << lastNote;
    // la note doit encore exister
    const seq::Pattern pat = sequencer.pattern (state.group);
    keys.erase (std::remove_if (keys.begin(), keys.end(), [&] (int k)
    {
        return k / 128 >= pat.length || ! notesOf (pat.rows[(size_t) (k / 128)][(size_t) track()]).contains (k % 128);
    }), keys.end());
    if (keys.isEmpty())
        return 0;
    emit aboutToEdit();
    const bool hadSel = ! sel.isEmpty();
    if (! moveNotes (keys, 0, step, false))
        return 0;
    if (! hadSel)
    {
        lastNote = keys[0] + step;
        sel.clear();
    }
    emit edited();
    if (keys.size() == 1)
        emit keyPressed (keys[0] % 128 + step), emit keyReleased (keys[0] % 128 + step);
    return (int) keys.size();
}

void PianoRollView::freePlace (int row, int offset, int ticks, int& newRow, int& newOffset)
{
    // Position en 1/24 de ligne ; la case la plus proche garde le reste (-12 a +11), comme le jeu enregistre
    const int total = row * seq::kTiming + offset + ticks;
    newRow = (int) std::floor ((total + seq::kTiming / 2) / double (seq::kTiming));
    newOffset = total - newRow * seq::kTiming;
}

bool PianoRollView::moveNotes (const QList<int>& keys, int dr, int dp, bool copy, bool free, int ticks)
{
    // Toutes les notes bougent ensemble ; si une sortait du pattern ou du clavier : rien ne bouge
    seq::Pattern pat = sequencer.pattern (state.group);
    const int t = track();
    struct N { int row, pitch; seq::Cell from; int toRow = 0, toOffset = 0; };
    QList<N> list;
    for (int k : keys)
    {
        const int r = k / 128, p = k % 128;
        N n { r, p, pat.rows[(size_t) r][(size_t) t] };
        if (free)                                    // V6q : hors grille
            freePlace (r, n.from.offsetOf (p), ticks, n.toRow, n.toOffset);
        else
        {
            n.toRow = r + dr;
            n.toOffset = dr == 0 ? n.from.offsetOf (p) : 0;
        }
        if (n.toRow < 0 || n.toRow >= pat.length || p + dp < 0 || p + dp > 127)
            return false;
        list << n;
    }
    const seq::Pattern before = pat;
    if (! copy)
        for (const N& n : list)
        {
            seq::Cell& c = pat.rows[(size_t) n.row][(size_t) t];
            QList<int> notes = notesOf (c);
            notes.removeAll (n.pitch);
            c = withNotes (c, notes);
        }
    QSet<int> placed;
    for (const N& n : list)
    {
        seq::Cell& to = pat.rows[(size_t) n.toRow][(size_t) t];
        QList<int> notes = notesOf (to);
        if (to.empty())
            to = { n.pitch + dp, n.from.velocityOf (n.pitch), n.from.length, n.toOffset };
        const bool added = ! notes.contains (n.pitch + dp) && notes.size() <= seq::kChordExtra;
        if (added)
            notes << n.pitch + dp;
        to = withNotes (to, notes);
        if (added)
            to.setVelocityOf (n.pitch + dp, n.from.velocityOf (n.pitch));   // E2
        if (added && (free || dr == 0))
            to.setOffsetOf (n.pitch + dp, n.toOffset);                       // E2c
        placed.insert (key (n.toRow, n.pitch + dp));
    }
    for (int r = 0; r < pat.length; ++r)
        if (pat.rows[(size_t) r][(size_t) t] != before.rows[(size_t) r][(size_t) t])
            sequencer.setCell (state.group, r, t, pat.rows[(size_t) r][(size_t) t]);
    if (! sel.isEmpty())
        sel = placed;                                // la selection suit les notes
    update();
    return true;
}

const seq::Pattern& PianoRollView::patternFor (const QRect& area)
{
    // A2 : la bande etroite de la tete (60 fois par seconde) reprend la derniere copie ; tout autre dessin la refait
    // (en lecture, toutes les 60 ms et a chaque ligne : une note enregistree apparait aussi vite qu'avant)
    if (area.width() > 40 || paintCacheGroup != state.group)
    {
        paintCache = sequencer.pattern (state.group);
        paintCacheGroup = state.group;
    }
    return paintCache;
}

bool PianoRollView::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)                // K1 : l'accord de la note sous la souris
    {
        auto* h = static_cast<QHelpEvent*> (e);
        int row = 0, pitch = 0;
        bool edge = false;
        if (h->pos().x() >= kKeys && h->pos().y() < notesBottom() && noteAt (h->pos(), row, pitch, edge))
            if (const QString tip = music::chordTip (notesOf (sequencer.pattern (state.group).rows[(size_t) row][(size_t) track()])); ! tip.isEmpty())
                QToolTip::showText (h->globalPos(), tip, this);
        return true;
    }
    return QWidget::event (e);
}

void PianoRollView::paintEvent (QPaintEvent* e)
{
    QPainter g (this);
    const seq::Pattern& pat = patternFor (e->rect());
    const QColor color = session::groupColor (state.group);
    if (shownSound != state.sound || shownGroup != state.group)   // autre son : on se place sur ses notes
    {
        shownSound = state.sound;
        shownGroup = state.group;
        sel.clear();
        lastNote = -1;
        int sum = 0, n = 0;
        for (int r = 0; r < pat.length; ++r)
            for (int p : notesOf (pat.rows[(size_t) r][(size_t) track()]))
                sum += p, ++n;
        centerOn (n ? sum / n : session::defaultNote (state.sound));
    }
    if (pat.length != lastLength)
    {
        lastLength = pat.length;
        firstRowShown = std::clamp (firstRowShown, 0, std::max (0, pat.length - visibleRows()));
        QMetaObject::invokeMethod (this, [this] { emit viewChanged(); }, Qt::QueuedConnection);
    }
    g.fillRect (rect(), QColor (18, 18, 22));
    const double cw = colWidth();

    // Lignes de notes (touches noires plus sombres) et clavier
    for (int pitch = topPitch; yOfPitch (pitch) < notesBottom(); --pitch)
    {
        if (pitch < 0)
            break;
        const double y = yOfPitch (pitch);
        g.fillRect (QRectF (kKeys, y, width() - kKeys, rowPx), isBlack (pitch) ? QColor (22, 22, 27) : QColor (28, 28, 34));
        g.fillRect (QRectF (0, y, kKeys - 2, rowPx - 1), pitch == keyDown ? color
                                                           : isBlack (pitch) ? QColor (40, 40, 46) : QColor (210, 210, 214));
        if (pitch % 12 == 0)                          // les do : nom et trait
        {
            g.setPen (QColor (90, 90, 100));
            g.drawLine (QPointF (kKeys, y + rowPx), QPointF (width(), y + rowPx));
            QFont f = font();
            f.setPixelSize (9);
            g.setFont (f);
            g.setPen (QColor (40, 40, 46));
            g.drawText (QRectF (2, y, kKeys - 6, rowPx), Qt::AlignVCenter | Qt::AlignRight, session::noteName (pitch));
        }
    }
    // Colonnes : temps (traits plus marques) et fin du pattern
    for (int r = firstRowShown; r <= std::min (pat.length, firstRowShown + visibleRows()); ++r)
    {
        g.setPen (r % 4 == 0 ? QColor (60, 60, 70) : QColor (34, 34, 40));
        g.drawLine (QPointF (xOfRow (r), kHeader), QPointF (xOfRow (r), notesBottom()));
    }
    // En-tete : numero des lignes a chaque temps
    g.fillRect (QRectF (0, 0, width(), kHeader), QColor (14, 14, 17));
    QFont f = font();
    f.setPixelSize (10);
    g.setFont (f);
    g.setPen (QColor (140, 140, 150));
    g.setClipRect (QRectF (kKeys, 0, width() - kKeys, kHeader));
    // A2 (20/12, 16 h) : plus de marque de la case qui joue (ni colonne, ni barre du haut) : la ligne verticale seule
    const int every = cw * 4 >= 26 ? 4 : cw * 8 >= 26 ? 8 : 16;   // numeros lisibles meme dezoome
    for (int r = 0; r < pat.length; r += every)
        g.drawText (QRectF (xOfRow (r) + 3, 0, cw * every, kHeader), Qt::AlignVCenter | Qt::AlignLeft,
                    QString ("%1").arg (r, 2, 16, QChar ('0')).toUpper());
    g.setClipping (false);
    g.setPen (color);
    g.drawText (QRectF (0, 0, kKeys, kHeader), Qt::AlignCenter, QString ("%1").arg (state.sound.load(), 2, 10, QChar ('0')));

    // Notes du son choisi
    g.setClipRect (QRectF (kKeys, kHeader, width() - kKeys, notesBottom() - kHeader));
    for (int r = 0; r < pat.length; ++r)
    {
        const seq::Cell& c = pat.rows[(size_t) r][(size_t) track()];
        for (int pitch : notesOf (c))
        {
            const bool dragged = drag != Drag::None && moved && r == dragRow && pitch == dragPitch;
            const int length = dragged && drag == Drag::Resize ? newLength : c.length;
            const double late = c.offsetOf (pitch) / double (seq::kTiming);
            QRectF box (xOfRow (r + late) + 1, yOfPitch (pitch) + 1, std::max (4.0, (length - late) * cw - 2), rowPx - 2);
            QColor fill = color;
            fill.setAlphaF (0.4 + 0.6 * c.velocityOf (pitch) / 127.0);   // plus vif = plus fort
            if (dragged && drag == Drag::Move)
                fill.setAlphaF (0.25);                     // sa place d'origine pendant le deplacement
            g.fillRect (box, fill);
            const bool chosen = sel.contains (key (r, pitch));
            g.setPen (chosen ? QPen (Qt::white, 2) : QPen (QColor (255, 255, 255, 90)));
            g.drawRect (box);
            if (box.width() > 34)
            {
                QFont nf = font();
                nf.setPixelSize (9);
                g.setFont (nf);
                g.setPen (QColor (15, 15, 15));
                g.drawText (box.adjusted (3, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, session::noteName (pitch));
            }
        }
    }
    // Notes deplacees : leur nouvelle place
    if (drag == Drag::Move && moved)
    {
        const int dr = targetRow - dragRow, dp = targetPitch - dragPitch;
        g.setPen (QPen (Qt::white, 1.5, Qt::DashLine));
        g.setBrush (QColor (255, 255, 255, 40));
        const QSet<int> keys = sel.contains (key (dragRow, dragPitch)) ? sel : QSet<int> { key (dragRow, dragPitch) };
        for (int k : keys)
        {
            const seq::Cell& c = pat.rows[(size_t) (k / 128)][(size_t) track()];
            const double at = freeMove ? k / 128 + (c.offsetOf (k % 128) + moveTicks) / double (seq::kTiming)   // V6q : hors grille
                                       : k / 128 + dr;
            g.drawRect (QRectF (xOfRow (at) + 1, yOfPitch (k % 128 + dp) + 1, std::max (4.0, c.length * cw - 2), rowPx - 2));
        }
    }
    if (banding && ! bandRect.isNull())               // cadre de selection
    {
        g.setPen (QPen (QColor (255, 255, 255, 160), 1, Qt::DashLine));
        g.setBrush (QColor (255, 255, 255, 18));
        g.drawRect (bandRect);
    }
    // Tete de lecture
    {                                                // curseur (depart de Play), comme dans la Song
        const int c = rulerDrag >= 0 ? rulerDrag : cursorRow;
        const double x = xOfRow (c);
        if (x >= kKeys)
        {
            g.save();
            g.setClipping (false);
            g.setPen (Qt::NoPen);
            g.setBrush (QColor (252, 140, 40));
            g.drawPolygon (QPolygonF ({ QPointF (x, kHeader - 1), QPointF (x - 6, kHeader - 11), QPointF (x + 6, kHeader - 11) }));
            g.setPen (QPen (QColor (252, 140, 40, 150), 1, Qt::DashLine));
            g.drawLine (QPointF (x, kHeader), QPointF (x, notesBottom()));
            g.restore();
        }
    }
    if (chordSeen && pat.length > 0)                 // K1
    {
        const bool there = playing && follow && playPos >= 0;
        chordSeen (pat.rows[(size_t) (there ? (int) playPos % pat.length : std::clamp (cursorRow, 0, pat.length - 1))][(size_t) track()], there);
    }
    if (playing && playPos >= 0)                     // A2 : fine barre qui glisse entre les cases
    {
        const double x = xOfRow (std::fmod (playPos, (double) std::max (1, pat.length)));
        g.fillRect (QRectF (x - 1, kHeader, 2, notesBottom() - kHeader), QColor (255, 255, 255, 170));
    }
    // Barres de velocite (E2c : une par note, celles d'un accord cote a cote) ; tirer = regler ou dessiner
    if (laneH() > 0)
    {
        g.setClipping (false);
        const double top = notesBottom();
        g.fillRect (QRectF (0, top, width(), laneH()), QColor (14, 14, 17));
        g.setPen (QColor (60, 60, 70));
        g.drawLine (QPointF (0, top), QPointF (width(), top));
        g.setPen (QColor (140, 140, 150));
        QFont lf = font();
        lf.setPixelSize (10);
        g.setFont (lf);
        g.drawText (QRectF (0, top, kKeys - 4, laneH()), Qt::AlignCenter, "VEL");
        g.setClipRect (QRectF (kKeys, top, width() - kKeys, laneH()));
        for (const LaneBar& b : laneBars (pat))
        {
            const bool chosen = std::any_of (b.pitches.begin(), b.pitches.end(), [&] (int pitch) { return sel.contains (key (b.row, pitch)); });
            const double h = (laneH() - 8) * b.velocity / 127.0;
            g.fillRect (QRectF (b.x, top + laneH() - 3 - h, b.w, h), chosen ? QColor (252, 140, 40) : color);
        }
        if (laneWide && laneLine.size() > 1)         // E2b : le trait qu'on dessine
        {
            QPolygonF trace;
            for (int px = laneLine.firstKey(); px <= laneLine.lastKey(); px += 3)
                trace << QPointF (px, top + laneH() - 3 - (laneH() - 8) * laneAt (px) / 127.0);
            g.setRenderHint (QPainter::Antialiasing);
            g.setPen (QPen (QColor (255, 255, 255, 190), 1.5));
            g.drawPolyline (trace);
            g.setRenderHint (QPainter::Antialiasing, false);
        }
        g.setClipping (false);
    }
}

double PianoRollView::laneValue (double y) const
{
    return std::clamp ((height() - 3 - y) / (laneH() - 8) * 127.0, 1.0, 127.0);
}

QList<int> PianoRollView::laneNotes (int row, const seq::Cell& c) const
{
    QList<int> all = notesOf (c), chosen;
    for (int pitch : all)
        if (sel.contains (key (row, pitch)))
            chosen << pitch;
    if (! chosen.isEmpty())
        all = chosen;
    std::sort (all.begin(), all.end());
    return all;
}

int PianoRollView::loudest (const seq::Cell& c, const QList<int>& pitches)
{
    int best = 0;
    for (int pitch : pitches)
        best = std::max (best, c.velocityOf (pitch));
    return best;
}

QList<PianoRollView::LaneBar> PianoRollView::laneBars (const seq::Pattern& pat) const
{
    QList<LaneBar> out;
    const double cw = colWidth(), alone = std::clamp (cw * 0.5, 3.0, 10.0);
    const int first = std::max (0, firstRowShown - 1), last = std::min (pat.length - 1, firstRowShown + visibleRows());
    for (int r = first; r <= last; ++r)
    {
        const seq::Cell& c = pat.rows[(size_t) r][(size_t) track()];
        if (c.empty())
            continue;
        const QList<int> notes = laneNotes (r, c);
        const double slot = std::min (11.0, (cw - 3) / notes.size());
        if (notes.size() == 1 || slot < 4)           // une note, ou pas la place : une seule barre
        {
            const int at = notes.size() == 1 ? c.offsetOf (notes[0]) : c.offsetOf (c.note);
            out << LaneBar { r, notes, xOfRow (r + at / double (seq::kTiming)) + 1, alone, loudest (c, notes) };
            continue;
        }
        const double x = xOfRow (r + c.offsetOf (c.note) / double (seq::kTiming)) + 1;
        for (int i = 0; i < notes.size(); ++i)
            out << LaneBar { r, { notes[i] }, x + i * slot, slot - 1, c.velocityOf (notes[i]) };
    }
    return out;
}

seq::Cell PianoRollView::raised (seq::Cell c, const QList<int>& pitches, int by)
{
    if (pitches.size() < c.chordSize())
    {
        for (int pitch : pitches)
            c.setVelocityOf (pitch, c.velocityOf (pitch) + by);
        return c;
    }
    const int first = c.velocity + by;               // tout l'accord : les ecarts restent, meme au bout de l'echelle
    c.velocity = seq::Cell::limited (first);
    for (size_t i = 0; i < c.extra.size(); ++i)
        if (c.extra[i] >= 0)
            c.gap[i] += first - c.velocity;
    return c;
}

void PianoRollView::setVelocityAt (const QPointF& p, bool whole)
{
    // V6q : la barre attrapee au clic, pas celle de la ligne
    const seq::Pattern pat = sequencer.pattern (state.group);
    if (laneBar.row < 0 || laneBar.row >= pat.length)
        return;
    const auto before = [&] (int row) { return laneBefore.value (row, pat.rows[(size_t) row][(size_t) track()]); };
    const seq::Cell cell = before (laneBar.row);
    if (cell.empty())
        return;
    const int v = (int) std::lround (laneValue (p.y()));
    // Option : tout l'accord ; barre d'une note choisie : toutes les notes choisies prennent cette velocite (les notes choisies
    // d'un meme accord gardent leurs ecarts)
    QList<int> notes = whole ? notesOf (cell) : laneBar.pitches;
    QHash<int, seq::Cell> wanted;
    if (! whole && std::any_of (laneBar.pitches.begin(), laneBar.pitches.end(), [&] (int n) { return sel.contains (key (laneBar.row, n)); }))
    {
        notes = laneNotes (laneBar.row, cell);
        for (int k : sel)
            if (const int row = k / 128; row != laneBar.row && row < pat.length && ! wanted.contains (row))
                if (const seq::Cell c = before (row); ! c.empty())
                {
                    const QList<int> theirs = laneNotes (row, c);
                    wanted.insert (row, raised (c, theirs, v - loudest (c, theirs)));
                }
    }
    wanted.insert (laneBar.row, raised (cell, notes, v - loudest (cell, laneBar.pitches)));
    applyLane (wanted);
    if (cell.chordSize() > 1)                        // quelle note de l'accord ?
    {
        QStringList names;
        for (int n : laneBar.pitches)
            names << session::noteName (n);
        QToolTip::showText (mapToGlobal (p.toPoint()), QString ("%1 : %2").arg (whole ? tr ("Chord") : names.join (' ')).arg (v), this);
    }
}

void PianoRollView::applyLane (const QHash<int, seq::Cell>& wanted)
{
    const seq::Pattern pat = sequencer.pattern (state.group);
    const auto set = [&] (int row, const seq::Cell& to)
    {
        if (row < 0 || row >= pat.length)
            return;
        const seq::Cell& c = pat.rows[(size_t) row][(size_t) track()];
        if (c.empty() || c == to)
            return;
        if (! std::exchange (laneTold, true))
            emit aboutToEdit();
        if (! laneBefore.contains (row))
            laneBefore.insert (row, c);
        sequencer.setCell (state.group, row, track(), to);
    };
    const auto touched = laneBefore;
    for (auto it = touched.cbegin(); it != touched.cend(); ++it)
        if (! wanted.contains (it.key()))
            set (it.key(), it.value());
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it)
        set (it.key(), it.value());
    update();
}

void PianoRollView::drawLane (const QPointF& p, bool straight, bool whole)
{
    if (! laneWide)
    {
        // Presque tout droit vers le haut ou le bas : une seule barre, comme avant
        // (E2c : Option : on regle un accord, jamais de trait)
        if (whole || std::abs (p.x() - laneStart.x()) < std::clamp (colWidth() * 0.5, 8.0, 24.0))
            return setVelocityAt (p, whole);
        laneWide = true;
        laneLast = laneStart;
    }
    // Du dernier point a celui-ci, sans trou (souris rapide)
    const auto line = [this] (const QPointF& a, const QPointF& b)
    {
        const int from = (int) std::lround (a.x()), to = (int) std::lround (b.x()), n = std::abs (to - from);
        for (int k = 0; k <= n; ++k)
            laneLine[from + (to > from ? k : -k)] = laneValue (n == 0 ? b.y() : a.y() + (b.y() - a.y()) * k / n);
    };
    if (straight)                                    // Shift : une ligne droite depuis le depart
    {
        laneLine.clear();
        line (laneStart, p);
    }
    else
        line (laneLast, p);
    laneLast = p;
    const seq::Pattern pat = sequencer.pattern (state.group);
    // Plusieurs notes choisies : elles seules. Un accord suit le trait par sa note la plus forte et garde ses ecarts (choix A)
    struct Span { double from, to; QList<int> notes; };
    QMap<int, Span> spans;
    for (const LaneBar& b : laneBars (pat))
    {
        const bool chosen = std::any_of (b.pitches.begin(), b.pitches.end(), [&] (int n) { return sel.contains (key (b.row, n)); });
        if (sel.size() > 1 && ! chosen)
            continue;
        Span& s = spans.contains (b.row) ? spans[b.row] : *spans.insert (b.row, { b.x, b.x, {} });
        s.to = b.x + b.w;
        s.notes << b.pitches;
    }
    QHash<int, seq::Cell> wanted;
    for (auto it = spans.cbegin(); it != spans.cend(); ++it)
        if (it->to >= laneLine.firstKey() && it->from <= laneLine.lastKey())
        {
            const seq::Cell c = laneBefore.value (it.key(), pat.rows[(size_t) it.key()][(size_t) track()]);
            const int v = std::clamp ((int) std::lround (laneAt ((it->from + it->to) / 2)), 1, 127);
            wanted.insert (it.key(), raised (c, it->notes, v - loudest (c, it->notes)));
        }
    applyLane (wanted);
}

double PianoRollView::laneAt (double x) const
{
    // Moyenne du trait autour de x, de moins en moins forte en s'eloignant ; la meme distance des deux cotes : les bouts et
    // les lignes droites ne sont pas deformes
    const int first = laneLine.firstKey(), last = laneLine.lastKey();
    const int at = std::clamp ((int) std::lround (x), first, last);
    const double width = std::clamp (colWidth() * 0.6, 10.0, 40.0);
    const int reach = std::min ({ (int) (width * 2), at - first, last - at });
    double sum = 0, weight = 0;
    for (int d = -reach; d <= reach; ++d)
    {
        const double k = std::exp (-0.5 * d * d / (width * width));
        sum += k * laneLine.value (at + d, laneLine.value (at));
        weight += k;
    }
    return sum / weight;
}

int PianoRollView::snapRow (double x, bool step) const
{
    const seq::Pattern pat = sequencer.pattern (state.group);
    int row = (int) std::floor (rowAt (std::max ((double) kKeys, x)));
    if (! step)
        row -= ((row % 4) + 4) % 4;                  // Shift : cale sur le temps (sinon : au pas, 1 step)
    return std::clamp (row, 0, std::max (0, pat.length - 1));
}

void PianoRollView::mousePressEvent (QMouseEvent* e)
{
    if (e->button() == Qt::RightButton || (e->modifiers() & Qt::MetaModifier))
        return;                                      // clic secondaire : contextMenuEvent
    const QPointF p = e->position();
    if (p.y() < kHeader)                             // regle : curseur de lecture (glisser possible)
    {
        if (p.x() >= kKeys)
        {
            rulerDrag = snapRow (p.x(), ! (e->modifiers() & Qt::ShiftModifier));
            update();
        }
        return;
    }
    if (p.x() < kKeys)                               // clavier : ecouter
    {
        keyDown = pitchAt (p.y());
        emit keyPressed (keyDown);
        update();
        return;
    }
    pressPos = p;
    moved = false;
    if (laneH() > 0 && p.y() >= notesBottom())       // barres de velocite
    {
        laneBar = {};
        if (locked || p.x() < kKeys)                 // lot 4 : cadenas ferme
            return;
        laneBar = laneBarAt (p.x());                 // V6q : la barre sous la souris, gardee pendant le glisser (-1 : a cote)
        laneDrag = true;                             // E2b : on peut commencer un trait a cote d'une barre
        laneWide = laneTold = false;
        laneStart = laneLast = p;
        laneLine.clear();
        laneBefore.clear();
        setVelocityAt (p, e->modifiers() & Qt::AltModifier);
        return;
    }
    int row = 0, pitch = 0;
    bool edge = false;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    if (noteAt (p, row, pitch, edge) && shift && selectOn)   // Shift + clic : ajouter / retirer de la selection
    {
        const int k = key (row, pitch);
        sel.contains (k) ? (void) sel.remove (k) : (void) sel.insert (k);
        lastNote = k;
        update();
        return;
    }
    if (selectOn && ! noteAt (p, row, pitch, edge))   // dans le vide : cadre si on glisse
    {
        banding = true;
        bandBase = shift ? sel : QSet<int> {};
        if (! shift)
            sel.clear();
        bandRect = {};
        pendingNote = editOn && ! locked && ! shift;   // Edit : un simple clic posera une note
        update();
        return;
    }
    if (noteAt (p, row, pitch, edge))
    {
        if (! sel.contains (key (row, pitch)))       // autre note : la selection repart d'elle
        {
            sel.clear();
            if (selectOn)
                sel.insert (key (row, pitch));
        }
        lastNote = key (row, pitch);
        if (locked)                                  // lot 4 : choisie, mais elle ne bouge pas
        {
            update();
            return;
        }
        dragRow = targetRow = row;
        dragPitch = targetPitch = pitch;
        newLength = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track()].length;
        drag = edge ? Drag::Resize : Drag::Move;
        return;
    }
    // Case vide (ou accord a completer) : nouvelle note ; tirer = sa duree (mode Edit)
    sel.clear();
    if (! editOn || locked)
    {
        update();
        return;
    }
    const int r = std::clamp ((int) rowAt (p.x()), 0, sequencer.patternLength (state.group) - 1);
    const int y = pitchAt (p.y());
    seq::Cell c = sequencer.pattern (state.group).rows[(size_t) r][(size_t) track()];
    QList<int> notes = notesOf (c);
    if (notes.size() > seq::kChordExtra)
        return;                                      // accord complet (8 notes)
    emit aboutToEdit();
    if (c.empty())
        c = { y, state.velocity.load(), 1, 0 };
    notes << y;
    sequencer.setCell (state.group, r, track(), withNotes (c, notes));
    lastNote = key (r, y);
    emit keyPressed (y);                              // on entend la note posee
    keyDown = y;
    dragRow = r;
    dragPitch = y;
    newLength = c.length;
    drag = Drag::Resize;
    moved = true;
    emit edited();
    update();
}

void PianoRollView::mouseMoveEvent (QMouseEvent* e)
{
    if (rulerDrag >= 0 && (e->buttons() & Qt::LeftButton))   // curseur : glisser dans la regle
    {
        rulerDrag = snapRow (e->position().x(), ! (e->modifiers() & Qt::ShiftModifier));
        update();
        return;
    }
    const QPointF p = e->position();
    if (laneDrag)
    {
        drawLane (p, e->modifiers() & Qt::ShiftModifier, e->modifiers() & Qt::AltModifier);
        return;
    }
    if (banding && pendingNote && (p - pressPos).manhattanLength() < 5)
        return;                                      // pas encore un glisser
    pendingNote = false;
    if (banding)
    {
        bandRect = QRectF (pressPos, p).normalized();
        const seq::Pattern pat = sequencer.pattern (state.group);
        sel = bandBase;
        for (int r = 0; r < pat.length; ++r)
        {
            const seq::Cell& c = pat.rows[(size_t) r][(size_t) track()];
            for (int pitch : notesOf (c))
                if (noteBox (r, c, pitch).intersects (bandRect))
                    sel.insert (key (r, pitch));
        }
        update();
        return;
    }
    if (drag == Drag::None)
    {
        int row = 0, pitch = 0;
        bool edge = false;
        if (p.x() < kKeys && p.y() >= kHeader && p.y() < notesBottom())   // E1 : le nom de la touche sous la souris
            QToolTip::showText (e->globalPosition().toPoint(), session::noteName (pitchAt (p.y())), this);
        else if (QToolTip::isVisible())
            QToolTip::hideText();
        setCursor (p.x() < kKeys ? Qt::PointingHandCursor
                   : noteAt (p, row, pitch, edge) ? (edge ? Qt::SizeHorCursor : Qt::OpenHandCursor) : Qt::ArrowCursor);
        return;
    }
    if (! moved && (p - pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    moved = true;
    const int length = sequencer.patternLength (state.group);
    if (drag == Drag::Resize)
        newLength = std::clamp ((int) std::ceil (rowAt (p.x()) - dragRow), 1, length - dragRow);
    else
    {
        const int dr = (int) std::floor (rowAt (p.x())) - (int) std::floor (rowAt (pressPos.x()));
        targetRow = std::clamp (dragRow + dr, 0, length - 1);
        targetPitch = pitchAt (p.y());
        // V6q : Snap decoche, ou Cmd tenu : au 1/24 de ligne pres
        freeMove = ! snapOn || (e->modifiers() & Qt::ControlModifier);
        moveTicks = (int) std::lround ((rowAt (p.x()) - rowAt (pressPos.x())) * seq::kTiming);
        if (freeMove)
        {
            const seq::Cell c = sequencer.pattern (state.group).rows[(size_t) dragRow][(size_t) track()];
            int nr = 0, no = 0;
            freePlace (dragRow, c.offsetOf (dragPitch), moveTicks, nr, no);
            targetRow = std::clamp (nr, 0, length - 1);
        }
        setCursor (e->modifiers() & Qt::AltModifier ? Qt::DragCopyCursor : Qt::ClosedHandCursor);
    }
    update();
}

void PianoRollView::mouseReleaseEvent (QMouseEvent* e)
{
    if (rulerDrag >= 0)                              // curseur pose : la lecture va la
    {
        const int row = rulerDrag;
        rulerDrag = -1;
        cursorRow = row;
        emit cursorAt (row);
        update();
        return;
    }
    if (laneDrag)
    {
        laneDrag = laneWide = false;
        laneBar = {};
        QToolTip::hideText();
        laneLine.clear();
        laneBefore.clear();
        update();
        if (laneTold)
            emit edited();
        return;
    }
    if (pendingNote)                                 // clic simple dans le vide (Edit) : une note
    {
        pendingNote = false;
        banding = false;
        bandRect = {};
        const int r = std::clamp ((int) rowAt (pressPos.x()), 0, sequencer.patternLength (state.group) - 1);
        const int y = pitchAt (pressPos.y());
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) r][(size_t) track()];
        QList<int> notes = notesOf (c);
        if (notes.size() <= seq::kChordExtra && ! notes.contains (y))
        {
            emit aboutToEdit();
            if (c.empty())
                c = { y, state.velocity.load(), 1, 0 };
            notes << y;
            sequencer.setCell (state.group, r, track(), withNotes (c, notes));
            lastNote = key (r, y);
            emit keyPressed (y);                     // on l'entend, brievement
            QTimer::singleShot (150, this, [this, y] { emit keyReleased (y); });
            emit edited();
        }
        update();
        return;
    }
    if (keyDown >= 0)
    {
        emit keyReleased (keyDown);
        keyDown = -1;
    }
    if (drag == Drag::Resize && moved)
    {
        // La duree vaut pour toute la case (les notes d'un accord durent pareil)
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) dragRow][(size_t) track()];
        if (! c.empty() && c.length != newLength)
        {
            emit aboutToEdit();
            c.length = newLength;
            sequencer.setCell (state.group, dragRow, track(), c);
            emit edited();
        }
    }
    else if (drag == Drag::Move && moved && (targetRow != dragRow || targetPitch != dragPitch || (freeMove && moveTicks != 0))
             && sel.size() > 1 && sel.contains (key (dragRow, dragPitch)))
    {
        emit aboutToEdit();                          // toute la selection bouge
        moveNotes (sel.values(), targetRow - dragRow, targetPitch - dragPitch, e->modifiers() & Qt::AltModifier, freeMove, moveTicks);
        emit edited();
    }
    else if (drag == Drag::Move && moved && freeMove && moveTicks != 0)   // V6q : une note, hors grille
    {
        emit aboutToEdit();
        moveNotes ({ key (dragRow, dragPitch) }, 0, targetPitch - dragPitch, e->modifiers() & Qt::AltModifier, true, moveTicks);
        lastNote = key (targetRow, targetPitch);
        if (sel.size() <= 1)
            sel = { lastNote };
        emit edited();
    }
    else if (drag == Drag::Move && moved && (targetRow != dragRow || targetPitch != dragPitch))
    {
        const seq::Cell from = sequencer.pattern (state.group).rows[(size_t) dragRow][(size_t) track()];
        lastNote = key (targetRow, targetPitch);
        if (sel.size() == 1)
            sel = { lastNote };
        emit aboutToEdit();
        if (! (e->modifiers() & Qt::AltModifier))     // Option / Alt : copie
            removeNote (dragRow, dragPitch);
        seq::Cell to = sequencer.pattern (state.group).rows[(size_t) targetRow][(size_t) track()];
        QList<int> notes = notesOf (to);
        if (to.empty())
            to = { targetPitch, from.velocityOf (dragPitch), from.length, targetRow == dragRow ? from.offsetOf (dragPitch) : 0 };
        const bool added = ! notes.contains (targetPitch) && notes.size() <= seq::kChordExtra;
        if (added)
            notes << targetPitch;
        to = withNotes (to, notes);
        if (added)
            to.setVelocityOf (targetPitch, from.velocityOf (dragPitch));   // E2
        if (added && targetRow == dragRow)
            to.setOffsetOf (targetPitch, from.offsetOf (dragPitch));       // E2c
        sequencer.setCell (state.group, targetRow, track(), to);
        emit edited();
    }
    drag = Drag::None;
    moved = false;
    freeMove = false;
    moveTicks = 0;
    banding = false;
    bandRect = {};
    unsetCursor();
    update();
}

void PianoRollView::mouseDoubleClickEvent (QMouseEvent* e)
{
    int row = 0, pitch = 0;
    bool edge = false;
    if (editOn && ! locked && e->button() == Qt::LeftButton && noteAt (e->position(), row, pitch, edge))
    {
        emit aboutToEdit();
        removeNote (row, pitch);
        emit edited();
        drag = Drag::None;
        update();
    }
}

void PianoRollView::contextMenuEvent (QContextMenuEvent* e)
{
    int row = 0, pitch = 0;
    bool edge = false;
    // lot 2a (08/12) : le menu (Copy, Cut, Paste here, Delete, Quantize ; RC5e2 : Note Options...), avec la ligne et
    // la note cliquees ; RC5e2 : aussi en mode Edit (avant : le clic droit effacait la note ; effacer : double-clic)
    const bool onNote = noteAt (e->pos(), row, pitch, edge);
    emit menuRequested (e->globalPos(), onNote ? row : std::max (0, (int) std::floor (rowAt (e->pos().x()))), onNote ? pitch : -1);
}

void PianoRollView::wheelEvent (QWheelEvent* e)
{
    int row = 0, pitch = 0;
    bool edge = false;
    const int dy = e->angleDelta().y() != 0 ? e->angleDelta().y() : e->angleDelta().x();   // (Mac : Shift + molette arrive en horizontal)
    int step = dy > 0 ? 1 : dy < 0 ? -1 : 0;
    if (! step)
        return;
    // E1 (24/12) : Shift + molette sur une note : velocite (avant : sans Shift, donc changee sans le vouloir ; lot 4 : pas si cadenas)
    if (! locked && (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier)) == Qt::ShiftModifier
        && noteAt (e->position(), row, pitch, edge))
    {
        wheelAcc = wheelAcc * dy < 0 ? dy : wheelAcc + dy;   // un cran = 120 ; le trackpad envoie beaucoup de petits morceaux
        step = wheelAcc / 120;
        wheelAcc %= 120;
        if (! step)
            return;
        seq::Cell c = sequencer.pattern (state.group).rows[(size_t) row][(size_t) track()];
        emit aboutToEdit();
        c.setVelocityOf (pitch, c.velocityOf (pitch) + step * 5);   // E2 : cette note de l'accord seulement
        sequencer.setCell (state.group, row, track(), c);
        QToolTip::showText (e->globalPosition().toPoint(), QString ("%1 : %2").arg (session::noteName (pitch)).arg (c.velocityOf (pitch)), this);
        emit edited();
        update();
        return;
    }
    if (e->modifiers() & Qt::ControlModifier)        // Cmd (Ctrl) + molette : zoom horizontal
        setZoomX (zoomPercent * (step > 0 ? 5 : 4) / (step > 0 ? 4 : 5));
    else if (e->modifiers() & Qt::AltModifier)       // Option (Alt) + molette : zoom vertical
        setRowHeight (rowPx + step * 2);
    else if (e->modifiers() & Qt::ShiftModifier)     // Shift + molette : temps
        setScrollX (firstRowShown - step * std::max (1, visibleRows() / 8));
    else
        setTopPitch (topPitch + step * 2);
}

void PianoRollView::dragEnterEvent (QDragEnterEvent* e)
{
    if (! locked && ! session::midiFileIn (e->mimeData()->urls()).isEmpty())   // lot 4
        e->acceptProposedAction();
}

void PianoRollView::dropEvent (QDropEvent* e)
{
    const QString path = session::midiFileIn (e->mimeData()->urls());
    if (! path.isEmpty() && ! locked)
    {
        e->acceptProposedAction();
        emit midiDropped (path, state.sound);
    }
}

// V6q : la barre de velocite dessinee sous la souris (les notes jouees en avance ou en retard ont
// leur barre decalee : la ligne cliquee ne suffit pas)
PianoRollView::LaneBar PianoRollView::laneBarAt (double x) const
{
    LaneBar best;
    double bestDist = std::max (colWidth() * 0.6, 6.0);   // assez pres d'une barre
    for (const LaneBar& b : laneBars (sequencer.pattern (state.group)))
    {
        const double d = x < b.x ? b.x - x : x > b.x + b.w ? x - (b.x + b.w) : 0.0;
        if (d < bestDist || (d == 0.0 && bestDist == 0.0))
        {
            bestDist = d;
            best = b;
        }
    }
    return best;
}

void PianoRollView::setSelection (const QList<QPoint>& notes)
{
    sel.clear();
    for (const QPoint& n : notes)
        sel.insert (key (n.x(), n.y()));
    update();
}
