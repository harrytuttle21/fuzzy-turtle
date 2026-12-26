// Fuzzy DAW Pulses — S2a (26/12) : l'audio de Multi Audio dans la timeline de Songs : une ligne AUDIO sous les blocs (toutes les
// pistes ensemble), qui se deplie en une ligne par piste ; on y deplace, rogne et depose des blocs, avec un trait de repere qui
// traverse les scenes et les patterns. La vue ne modifie rien elle-meme : elle demande (signaux). Licence : GPLv3.
#include "song_view.h"
#include "audio_blocks.h"
#include "pattern_bar.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <cmath>

using namespace session;

namespace
{
constexpr double kEdge = 6, kMinKeep = 0.05;         // comme Multi Audio : prise d'un bord ; un bloc garde au moins 50 ms
const QColor kBody (64, 104, 142), kBodySel (86, 132, 176), kWaves (190, 220, 245), kMuted (62, 66, 74), kMutedWave (120, 126, 136);
}

double SongView::rowSeconds() const { return 15.0 / (bpm ? std::max (20.0, bpm()) : 120.0); }   // une double croche
double SongView::xOfSec (double s) const { return labelW + 4 + s / rowSeconds() / seq::kRowsPerBar * barPx - scrollPx; }
double SongView::secOfX (double x) const { return std::max (0.0, rowOfX (x) * rowSeconds()); }
double SongView::snapSec (double s) const { return audio::snapped (s, audioSnap, bars(), rowSeconds()); }

bool SongView::audioShown() const
{
    if (columns)                                     // Columns : la largeur ne suit pas le temps
        return false;
    return dropFiles || std::any_of (state.multi.begin(), state.multi.end(), [] (const MultiTrack& t) { return ! t.clips.isEmpty(); });
}

double SongView::audioH() const
{
    if (! audioShown())
        return 0;
    return audioSplit() ? kAudioHead + state.multi.size() * kAudioLane : kAudioRow;
}

QRectF SongView::audioLane (int track) const
{
    const double top = kRulerH + songH();
    if (! audioShown() || track < 0 || track >= state.multi.size())
        return {};
    if (audioOpen)
        return QRectF (labelW, top + kAudioHead + track * kAudioLane, std::max (0, width() - labelW), kAudioLane);
    return state.multi.size() == 1 ? QRectF (labelW, top, std::max (0, width() - labelW), kAudioRow) : QRectF();   // une seule piste : la ligne repliee, c'est elle
}

int SongView::audioLaneAt (double y) const
{
    for (int t = 0; t < state.multi.size(); ++t)
        if (const QRectF r = audioLane (t); ! r.isNull() && y >= r.top() && y < r.bottom())
            return t;
    return -1;
}

QRectF SongView::audioMuteBox (int track, bool solo) const
{
    return QRectF (solo ? 26 : 4, audioLane (track).top() + (kAudioLane - 16) / 2, 19, 16);
}

QRectF SongView::audioSnapBox() const
{
    return QRectF (labelW - 54, kRulerH + songH(), 50, audioHeadH());
}

QRectF SongView::audioClipRect (int track, int index) const
{
    const Clip& c = state.multi[track].clips[index];
    const bool mine = track == audioTrack && index == audioClip;
    const double start = mine && (drag == Drag::AudioMove || drag == Drag::AudioTrim) ? audioStart : c.start;
    const double shown = mine && drag == Drag::AudioTrim ? audioKeep : c.shown();
    const QRectF lane = audioLane (mine && drag == Drag::AudioMove ? audioTo : track);
    return QRectF (xOfSec (start), lane.top() + 2, std::max (3.0, shown / rowSeconds() / seq::kRowsPerBar * barPx), lane.height() - 4);
}

bool SongView::audioClipAt (const QPointF& p, int& track, int& index) const
{
    const int t = p.x() >= labelW ? audioLaneAt (p.y()) : -1;
    if (t < 0)
        return false;
    for (int i = state.multi[t].clips.size() - 1; i >= 0; --i)   // le dernier pose est au-dessus
        if (audioClipRect (t, i).contains (p))
        {
            track = t;
            index = i;
            return true;
        }
    return false;
}

bool SongView::audioPicked() const
{
    return audioTrack >= 0 && audioTrack < state.multi.size() && audioClip >= 0 && audioClip < state.multi[audioTrack].clips.size();
}

bool SongView::inAudio (const QPointF& p) const
{
    return audioShown() && p.y() >= kRulerH + songH() && p.y() < lanesTop();
}

// ------------------------------------------------------------ souris

void SongView::audioPress (QMouseEvent* e)
{
    const QPointF p = e->position();
    audioTrack = audioClip = -1;
    update();
    if (p.x() < labelW)
    {
        const int t = audioOpen ? audioLaneAt (p.y()) : -1;
        if (t < 0)                                   // l'en-tete : l'aimantation, sinon plier / deplier
        {
            if (audioSnapBox().contains (p))
                emit audioSnapMenu (mapToGlobal (audioSnapBox().bottomLeft().toPoint()));
            else
            {
                audioOpen = ! audioOpen;
                emit audioOpened (audioOpen);
            }
            return;
        }
        for (const bool solo : { false, true })
            if (audioMuteBox (t, solo).contains (p))
                emit audioMuteSolo (t, solo);
        return;
    }
    int t = -1, i = -1;
    if (! audioClipAt (p, t, i))
        return;
    audioTrack = t;
    audioClip = i;
    const Clip& c = state.multi[t].clips[i];
    const QRectF r = audioClipRect (t, i);
    audioStart = c.start;
    audioIn = c.fileIn;
    audioKeep = c.shown();
    audioTo = t;
    audioGrab = secOfX (p.x()) - c.start;
    audioEdge = r.width() < 3 * kEdge ? -1 : p.x() <= r.left() + kEdge ? 0 : p.x() >= r.right() - kEdge ? 1 : -1;
    drag = audioEdge >= 0 ? Drag::AudioTrim : Drag::AudioPending;
}

void SongView::audioDrag (QMouseEvent* e)
{
    if (! audioPicked())                             // le projet a change sous la souris
    {
        drag = Drag::None;
        return;
    }
    const QPointF p = e->position();
    const Clip& c = state.multi[audioTrack].clips[audioClip];
    const bool free = e->modifiers() & Qt::ControlModifier;   // Cmd tenu : sans aimantation
    const auto place = [&] (double s) { return free ? std::max (0.0, s) : snapSec (s); };
    if (drag == Drag::AudioPending && (p - pressPos).manhattanLength() >= 5)
        drag = Drag::AudioMove;
    if (drag == Drag::AudioMove)
    {
        audioStart = place (secOfX (p.x()) - audioGrab);
        const int t = audioLaneAt (p.y());
        audioTo = t >= 0 ? t : audioTo;
        guide = audioStart;
    }
    else if (drag == Drag::AudioTrim)
    {
        const double at = place (secOfX (p.x())), shown = c.shown();
        if (audioEdge == 1)                          // la fin bouge
        {
            audioKeep = std::clamp (at - c.start, kMinKeep, std::max (kMinKeep, c.length > 0 ? c.length - c.fileIn : 1e9));
            guide = audioStart + audioKeep;
        }
        else                                         // le debut : la fin reste en place, l'entree dans le fichier suit
        {
            const double end = c.fileIn + shown;
            audioIn = std::clamp (c.fileIn + (at - c.start), std::max (0.0, c.fileIn - c.start), end - kMinKeep);
            audioStart = c.start + (audioIn - c.fileIn);
            audioKeep = end - audioIn;
            guide = audioStart;
        }
    }
    update();
}

void SongView::audioRelease()
{
    const Drag was = drag;
    drag = Drag::None;
    guide = -1;
    if (audioPicked())
    {
        const Clip c = state.multi[audioTrack].clips[audioClip];
        const int from = audioTrack, index = audioClip;
        if (was == Drag::AudioMove && (audioTo != from || std::abs (audioStart - c.start) > 1e-9))
        {
            const int to = audioTo;
            emit audioMoved (from, index, to, audioStart);
            if (to != from && to < state.multi.size())   // il est maintenant le dernier de sa nouvelle piste
            {
                audioTrack = to;
                audioClip = state.multi[to].clips.size() - 1;
            }
        }
        else if (was == Drag::AudioTrim && (std::abs (audioStart - c.start) > 1e-9 || std::abs (audioKeep - c.shown()) > 1e-9))
            emit audioTrimmed (from, index, audioStart, audioIn, audioKeep);
    }
    update();
}

void SongView::audioHover (const QPointF& p)
{
    int t = -1, i = -1;
    Qt::CursorShape shape = p.x() < labelW && audioLaneAt (p.y()) < 0 ? Qt::PointingHandCursor : Qt::ArrowCursor;
    if (audioClipAt (p, t, i))
    {
        const QRectF r = audioClipRect (t, i);
        shape = r.width() >= 3 * kEdge && (p.x() <= r.left() + kEdge || p.x() >= r.right() - kEdge) ? Qt::SizeHorCursor : Qt::OpenHandCursor;
    }
    setCursor (shape);
}

void SongView::audioMenuAt (const QPointF& p, const QPoint& global)
{
    const int t = audioLaneAt (p.y());
    int track = t, index = -1;
    if (p.x() >= labelW && t >= 0)
    {
        if (audioClipAt (p, track, index))
        {
            audioTrack = track;
            audioClip = index;
            update();
        }
        emit audioClipMenu (t, index, global);
    }
    else if (t >= 0)
        emit audioTrackMenu (t, global);
    else if (p.x() < labelW)
        emit audioSnapMenu (global);
}

void SongView::audioDoubleClick (const QPointF& p)
{
    int t = -1, i = -1;
    if (p.x() < labelW && audioLaneAt (p.y()) < 0)   // l'en-tete : deja plie / deplie par le premier clic
        return;
    audioClipAt (p, t, i);
    emit audioShow (t >= 0 ? t : audioLaneAt (p.y()), i, p.x() >= labelW ? secOfX (p.x()) : 0);
}

QString SongView::audioTip (const QPointF& p) const
{
    int t = -1, i = -1;
    if (audioClipAt (p, t, i))
    {
        const Clip& c = state.multi[t].clips[i];
        return tr ("<b>%1</b><br>Starts at %2<br>%3 s<br>Drag: move it (Cmd: free). Edges: shorten it. Double-click: Multi Audio")
            .arg (QFileInfo (c.file).fileName().toHtmlEscaped(), placeText (c.start).toHtmlEscaped()).arg (c.shown(), 0, 'f', 2);
    }
    if (p.x() < labelW && audioLaneAt (p.y()) < 0)
        return audioSnapBox().contains (p) ? tr ("Snap: where the audio blocks stick when you move them (same choice in Multi Audio)")
             : audioOpen ? tr ("Click: all the audio tracks on one line") : tr ("Click: one line per audio track, to move the blocks");
    if (! audioOpen && state.multi.size() > 1)
        return tr ("All the audio tracks together. Click the arrow to move the blocks. Double-click: Multi Audio");
    return {};
}

// « bar 13.3 · S3 Refrain » : mesure, temps, double croche ; + ms si ce n'est pas juste dessus
QString SongView::placeText (double seconds) const
{
    const double rowSec = rowSeconds();
    const int row = (int) std::floor (seconds / rowSec + 1e-6);
    const auto grid = bars();
    const auto at = grid.at (row);
    int inBeat = 0;
    for (int r = row; r > 0 && grid.at (r).inBar > 0 && grid.at (r - 1).beat == at.beat && grid.at (r - 1).bar == at.bar; --r)
        ++inBeat;
    QString text = tr ("bar %1").arg (at.bar + 1);
    if (at.beat > 0 || inBeat > 0)
        text += QString (".%1").arg (at.beat + 1);
    if (inBeat > 0)
        text += QString (".%1").arg (inBeat + 1);
    if (const int ms = (int) std::lround ((seconds - row * rowSec) * 1000); ms > 0)
        text += tr (" + %1 ms").arg (ms);
    const auto song = sequencer.song();
    for (int i = 0; i < (int) song.size() && i + 1 < (int) grid.rows.size(); ++i)
        if (row >= grid.rows[(size_t) i] && row < grid.rows[(size_t) i + 1])
            return text + QString::fromUtf8 (" · ") + PatternBar::sceneLabel (sequencer, song[(size_t) i].scene);
    return text;
}

// ------------------------------------------------------------ dessin

bool SongView::audioHeard (int track) const
{
    const auto& m = state.multi;
    return ! m[track].mute && (m[track].solo || std::none_of (m.begin(), m.end(), [] (const MultiTrack& t) { return t.solo; }));
}

double SongView::audioPeak (const Clip& c, double inBlock, double shown, double fileIn, double width) const
{
    double v = audio::level (c, fileIn + inBlock, fileIn + inBlock + width);   // S2b : l'onde detaillee
    if (c.fadeIn > 0 && inBlock < c.fadeIn)          // les fondus se voient sur l'onde
        v *= std::sin (1.5707963 * std::max (0.0, inBlock) / c.fadeIn);
    if (c.fadeOut > 0 && shown - inBlock < c.fadeOut)
        v *= std::sin (1.5707963 * std::max (0.0, shown - inBlock) / c.fadeOut);
    return v;
}

void SongView::paintAudioClip (QPainter& p, int track, int index)
{
    const Clip& c = state.multi[track].clips[index];
    const QRectF r = audioClipRect (track, index);
    if (r.right() < labelW || r.left() > width())
        return;
    const bool sel = track == audioTrack && index == audioClip, heard = audioHeard (track);
    const bool trimming = sel && drag == Drag::AudioTrim;
    const QColor body = ! c.error.isEmpty() ? QColor (140, 70, 70) : ! heard ? kMuted : sel ? kBodySel : kBody;
    p.setOpacity (sel && drag == Drag::AudioMove ? 0.8 : 1.0);
    p.setPen (sel ? QPen (Qt::white, 2) : QPen (body.lighter (135), 1));
    p.setBrush (body);
    p.drawRoundedRect (r, 4, 4);
    const bool named = r.height() >= 34 && r.width() >= 24;
    const double mid = r.center().y() + (named ? 5 : 0), half = (r.height() - (named ? 18 : 6)) / 2;
    const double pxPerSec = barPx / seq::kRowsPerBar / rowSeconds();
    const double shown = trimming ? audioKeep : c.shown(), fileIn = trimming ? audioIn : c.fileIn;
    p.setPen (heard ? kWaves : kMutedWave);
    for (double x = std::ceil (std::max (r.left() + 1, (double) labelW)) + 0.5; x < std::min (r.right() - 1, (double) width()); x += 1)
    {
        const double h = std::max (0.5, audioPeak (c, (x - 0.5 - r.left()) / pxPerSec, shown, fileIn, 1 / pxPerSec) * half);
        p.drawLine (QPointF (x, mid - h), QPointF (x, mid + h));
    }
    if (named)                                       // le nom reste visible quand le debut du bloc est sorti a gauche
    {
        QFont f = font();
        f.setPixelSize (10);
        p.setFont (f);
        p.setPen (QColor (235, 240, 248));
        const double x0 = std::max (r.left(), (double) labelW) + 6;
        p.drawText (QRectF (x0, r.top() + 1, std::max (0.0, r.right() - 4 - x0), 13), Qt::AlignVCenter | Qt::AlignLeft,
                    p.fontMetrics().elidedText (QFileInfo (c.file).completeBaseName(), Qt::ElideRight, (int) std::max (0.0, r.right() - 4 - x0)));
    }
    p.setOpacity (1.0);
}

void SongView::paintAudio (QPainter& p)
{
    if (! audioShown())
        return;
    const double top = kRulerH + songH();
    p.fillRect (QRectF (labelW, top, width() - labelW, audioH()), QColor (150, 190, 255, 10));   // leger : les mesures restent visibles
    if (audioSplit())
    {
        p.setPen (QColor (36, 38, 46));
        for (int t = 0; t < state.multi.size(); ++t)
        {
            const QRectF r = audioLane (t);
            if (dropFiles && dropLane == t)
                p.fillRect (r, QColor (255, 255, 255, 26));
            p.drawLine (r.bottomLeft(), r.bottomRight());
        }
    }
    else if (state.multi.size() > 1)                 // repliee : toutes les pistes qu'on entend, sur une ligne
    {
        const double mid = top + kAudioRow / 2.0, half = kAudioRow / 2.0 - 5;
        const double onePx = rowSeconds() * seq::kRowsPerBar / barPx;
        for (int x = labelW + 4; x < width(); ++x)
        {
            const double t = rowOfX (x) * rowSeconds();
            bool any = false;
            double v = 0;
            for (int k = 0; k < state.multi.size(); ++k)
                if (audioHeard (k))
                    for (const Clip& c : state.multi[k].clips)
                        if (const double shown = c.shown(); t >= c.start && t < c.start + shown)
                        {
                            any = true;
                            v = std::max (v, audioPeak (c, t - c.start, shown, c.fileIn, onePx) * state.multi[k].volume / 100.0);
                        }
            if (! any)
                continue;
            p.fillRect (QRectF (x, top + 2, 1, kAudioRow - 4), kBody);
            const double h = std::max (0.5, std::min (1.0, v) * half);
            p.fillRect (QRectF (x, mid - h, 1, 2 * h), kWaves);
        }
    }
    for (int t = 0; t < state.multi.size(); ++t)
        if (! audioLane (t).isNull())
            for (int i = 0; i < state.multi[t].clips.size(); ++i)
                if (! (t == audioTrack && i == audioClip))
                    paintAudioClip (p, t, i);
    if (audioPicked() && ! audioLane (audioTrack).isNull())   // le bloc choisi, ou tire, par-dessus
        paintAudioClip (p, audioTrack, audioClip);
    paintBeats (p, bars(), true);                    // S2b
    if (audioFollows && ! audioFollows() && ! dropFiles)   // Free run : il ne suit pas les boucles et les sauts de la Song
    {
        p.setPen (QColor (252, 170, 90));
        p.drawText (QRectF (labelW, top, width() - labelW - 8, audioSplit() ? kAudioHead : 16), Qt::AlignVCenter | Qt::AlignRight, tr ("Free run (Multi Audio)"));
    }
    if (dropFiles && dropLane < 0)
    {
        p.setPen (QColor (252, 170, 90));
        p.drawText (QRectF (labelW + 10, top, width() - labelW - 20, audioHeadH()),
                    Qt::AlignVCenter | Qt::AlignLeft, state.multi.isEmpty() || audioOpen ? tr ("Drop here: new audio track") : tr ("Drop here: first free audio track"));
    }
}

void SongView::paintAudioLabels (QPainter& p)
{
    if (! audioShown())
        return;
    const double top = kRulerH + songH(), headH = audioHeadH();
    p.fillRect (QRectF (0, top, labelW - 2, headH), QColor (26, 28, 36));
    p.setPen (Qt::NoPen);
    p.setBrush (QColor (252, 140, 40));
    const double cy = top + headH / 2;
    if (audioOpen)
        p.drawPolygon (QPolygonF ({ QPointF (8, cy - 4), QPointF (18, cy - 4), QPointF (13, cy + 4) }));
    else
        p.drawPolygon (QPolygonF ({ QPointF (9, cy - 5), QPointF (9, cy + 5), QPointF (17, cy) }));
    QFont f = font(), bold = f;
    f.setPixelSize (11);
    bold.setPixelSize (11);
    bold.setBold (true);
    p.setFont (bold);
    p.setPen (QColor (230, 230, 240));
    p.drawText (QRectF (24, top, 60, headH), Qt::AlignVCenter | Qt::AlignLeft, tr ("AUDIO"));
    p.setFont (f);
    p.setPen (QColor (170, 170, 184));
    p.drawText (audioSnapBox(), Qt::AlignVCenter | Qt::AlignRight, audio::snapNames()[audio::validSnap (audioSnap)] + QString::fromUtf8 (" ▾"));
    for (int t = 0; audioOpen && t < state.multi.size(); ++t)
    {
        const MultiTrack& m = state.multi[t];
        const QRectF lane = audioLane (t);
        for (const bool solo : { false, true })      // comme les groupes : M bleu, S jaune
        {
            const bool on = solo ? m.solo : m.mute;
            const QRectF b = audioMuteBox (t, solo);
            p.setPen (on ? Qt::NoPen : QPen (QColor (70, 70, 80)));
            p.setBrush (on ? (solo ? QColor (232, 192, 64) : QColor (42, 76, 140)) : QColor (22, 22, 27));
            p.drawRoundedRect (b, 3, 3);
            p.setPen (on ? (solo ? QColor (15, 15, 18) : QColor (232, 238, 248)) : QColor (110, 110, 120));
            p.drawText (b, Qt::AlignCenter, solo ? "S" : "M");
        }
        p.setFont (bold);
        p.setPen (audioHeard (t) ? QColor (190, 210, 235) : QColor (110, 110, 120));
        p.drawText (QRectF (50, lane.top(), labelW - 56, lane.height()), Qt::AlignVCenter | Qt::AlignLeft,
                    p.fontMetrics().elidedText (m.name, Qt::ElideRight, labelW - 56));
        p.setFont (f);
        p.setPen (QColor (36, 38, 46));
        p.drawLine (QPointF (0, lane.bottom()), QPointF (labelW - 2, lane.bottom()));
    }
}

// S2b : zoom assez grand : les temps, puis les doubles croches (seulement ce qui se voit). overAudio : par-dessus les blocs audio,
// pour voir si l'attaque d'un son tombe juste
void SongView::paintBeats (QPainter& p, const seq::SongBars& grid, bool overAudio)
{
    const bool steps = barPx >= 480;
    if (barPx < 160)
        return;
    int beat = -1;
    const double top = overAudio ? kRulerH + songH() + (audioSplit() ? kAudioHead : 0) : kRulerH, bottom = overAudio ? lanesTop() : height();
    for (int r = std::max (1, (int) std::floor (rowOfX (labelW))); xOfRow (r) < width(); ++r)
    {
        const auto at = grid.at (r);
        const bool starts = at.inBar > 0 && at.beat != (beat < 0 ? grid.at (r - 1).beat : beat);
        beat = at.beat;
        if ((at.inBar == 0 && ! overAudio) || (at.inBar > 0 && ! starts && ! steps) || xOfRow (r) < labelW)
            continue;                                // le debut de la mesure a deja son trait
        if (overAudio)
            p.setPen (QColor (10, 14, 24, at.inBar == 0 ? 170 : starts ? 110 : 50));
        else
            p.setPen (starts ? QColor (36, 36, 44) : QColor (24, 24, 30));
        p.drawLine (QPointF (xOfRow (r), top), QPointF (xOfRow (r), bottom));
    }
}

// S2b : les notes d'un pattern en petits traits, en bas de sa case, a l'endroit ou elles sonnent (decalage et Swing compris)
void SongView::paintTicks (QPainter& p, const QRectF& box, int startRow, int endRow, const std::vector<seq::Tick>& ticks, const QColor& color) const
{
    const double swing = state.swing.load() / 100.0 * 0.5, full = std::max (4.0, box.height() * 0.65);
    for (const seq::Tick& t : ticks)
    {
        const int near = (int) std::floor (t.row + 0.5);
        const double row = startRow + t.row + (near % 2 != 0 ? swing : 0.0), x = xOfRow (0) + row / seq::kRowsPerBar * barPx;
        if (startRow + t.row >= endRow)
            break;
        if (x < labelW || x > width())
            continue;
        const double h = std::max (2.0, full * t.velocity / 127.0);
        p.fillRect (QRectF (std::max (x, box.left()), box.bottom() - h, 2, h), color);
    }
}

// Pendant qu'on tire un bloc, un bord ou un fichier : un trait a travers les scenes et les patterns, et ou l'on est
void SongView::paintGuide (QPainter& p)
{
    if (guide < 0)
        return;
    const double x = xOfSec (guide);
    p.setPen (QPen (QColor (255, 255, 255), 1.5));
    p.drawLine (QPointF (x, kTop), QPointF (x, height()));
    QFont f = font();
    f.setPixelSize (12);
    f.setBold (true);
    p.setFont (f);
    const QString text = placeText (guide);
    const double w = p.fontMetrics().horizontalAdvance (text) + 14;
    const double left = x + 4 + w > width() ? std::max ((double) labelW, x - 4 - w) : x + 4;
    const QRectF box (left, kTop + 2, w, kRulerH - kTop - 4);
    p.setPen (Qt::NoPen);
    p.setBrush (QColor (255, 255, 255));
    p.drawRoundedRect (box, 4, 4);
    p.setPen (QColor (15, 15, 18));
    p.drawText (box, Qt::AlignCenter, text);
}
