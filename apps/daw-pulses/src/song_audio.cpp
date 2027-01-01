// Fuzzy DAW Pulses — S2a (26/12) : l'audio de Multi Audio dans la timeline de Songs : une ligne AUDIO sous les blocs (toutes les
// pistes ensemble), qui se deplie en une ligne par piste ; on y deplace, rogne et depose des blocs, avec un trait de repere qui
// traverse les scenes et les patterns. La vue ne modifie rien elle-meme : elle demande (signaux). Licence : GPLv3.
#include "song_view.h"
#include "audio_blocks.h"
#include "pattern_bar.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QWheelEvent>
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
    return dropFiles || ! state.multi.isEmpty();     // F1 : des qu'il y a une piste, meme vide (« + Track » est sur cette ligne)
}

double SongView::audioH() const
{
    if (! audioShown())
        return 0;
    if (! audioSplit())
        return kAudioRow;
    double h = kAudioHead;
    for (int t = 0; t < state.multi.size(); ++t)
        h += audioTrackH (t);
    return h;
}

QRectF SongView::audioLane (int track) const
{
    const double top = kRulerH + songH();
    if (! audioShown() || track < 0 || track >= state.multi.size())
        return {};
    if (audioOpen)
    {
        double y = top + kAudioHead;
        for (int t = 0; t < track; ++t)
            y += audioTrackH (t);
        return QRectF (labelW, y, std::max (0, width() - labelW), audioTrackH (track));
    }
    return state.multi.size() == 1 ? QRectF (labelW, top, std::max (0, width() - labelW), kAudioRow) : QRectF();   // une seule piste : la ligne repliee, c'est elle
}

int SongView::audioLaneAt (double y) const
{
    for (int t = 0; t < state.multi.size(); ++t)
        if (const QRectF r = audioLane (t); ! r.isNull() && y >= r.top() && y < r.bottom())
            return t;
    return -1;
}

QRectF SongView::audioHeadRect (int track) const
{
    const QRectF lane = audioSplit() ? audioLane (track) : QRectF();
    return lane.isNull() ? lane : QRectF (0, lane.top(), labelW - 2, lane.height());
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
        audioLabelPress (e, t);
        return;
    }
    if (const int k = audioOptionAt (p); k >= 0)     // F1
    {
        emit audioOption (k);
        return;
    }
    if (const int k = audioMainAt (p); k >= 0)       // AV1 : volume general des pistes
    {
        if (k == audio::MainVolume::Fader)
        {
            drag = Drag::AudioMain;
            emit audioMain (audioMainVolume().volumeAt (p.x()), false);
        }
        else
            emit audioMainMuteSolo (k == audio::MainVolume::Solo);
        return;
    }
    int t = -1, i = -1;
    if (! audioClipAt (p, t, i))
    {
        emit audioTrackPicked (-1, false, false);    // MA1
        return;
    }
    audioTrack = t;
    audioClip = i;
    const Clip& c = state.multi[t].clips[i];
    if (int ft = -1, fi = -1; (fadeSide = audioFadeAt (p, ft, fi)) >= 0)   // F2 : une poignee du haut : le fondu
    {
        audioClipFades (t, i, fadeInNow, fadeOutNow);
        drag = Drag::AudioFade;
        return;
    }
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
    if (headTrack >= 0)                              // F1
        return audioLabelDrag (e->position());
    if (drag == Drag::AudioMain)                     // AV1
    {
        emit audioMain (audioMainVolume().volumeAt (e->position().x()), false);
        return;
    }
    if (! audioPicked())                             // le projet a change sous la souris
    {
        drag = Drag::None;
        return;
    }
    const QPointF p = e->position();
    const Clip& c = state.multi[audioTrack].clips[audioClip];
    const bool free = e->modifiers() & Qt::ControlModifier;   // Cmd tenu : sans aimantation
    const auto place = [&] (double s) { return free ? std::max (0.0, s) : snapSec (s); };
    if (drag == Drag::AudioFade)                     // F2 : libre, comme dans Multi Audio ; l'autre fondu reste
    {
        const double len = std::max (kMinKeep, c.shown()), at = secOfX (p.x());
        if (fadeSide == 0)
            fadeInNow = std::clamp (at - c.start, 0.0, len - fadeOutNow);
        else
            fadeOutNow = std::clamp (c.start + len - at, 0.0, len - fadeInNow);
        update();
        return;
    }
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
    if (headTrack >= 0)                              // F1
        return audioLabelRelease();
    const Drag was = drag;
    drag = Drag::None;
    if (was == Drag::AudioMain)                      // AV1
    {
        emit audioMain (state.audioVolume, true);
        update();
        return;
    }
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
        else if (was == Drag::AudioFade && (std::abs (fadeInNow - c.fadeIn) > 1e-9 || std::abs (fadeOutNow - c.fadeOut) > 1e-9))
            emit audioFades (from, index, fadeInNow, fadeOutNow);
        else if (was == Drag::AudioTrim && (std::abs (audioStart - c.start) > 1e-9 || std::abs (audioKeep - c.shown()) > 1e-9))
            emit audioTrimmed (from, index, audioStart, audioIn, audioKeep);
    }
    update();
}

void SongView::audioHover (const QPointF& p)
{
    int t = -1, i = -1;
    Qt::CursorShape shape = (p.x() < labelW && audioLaneAt (p.y()) < 0) || audioOptionAt (p) >= 0 || audioMainAt (p) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor;
    if (const int k = audioLaneAt (p.y()); p.x() < labelW && k >= 0 && audioSplit())   // F1
        shape = audioHeightAt (p) >= 0 ? Qt::SizeVerCursor : audioHeader (k).partAt (p) == audio::TrackHeader::None ? Qt::OpenHandCursor : Qt::ArrowCursor;
    if (audioFadeAt (p, t, i) >= 0)                  // F2
        shape = Qt::SizeHorCursor;
    else if (audioClipAt (p, t, i))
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
        emit audioClipMenu (t, index, global, secOfX (p.x()));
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
    if (const int k = audioLaneAt (p.y()); p.x() < labelW && k >= 0 && audioSplit())   // F1 : volume normal, pan au centre
    {
        const auto part = audioHeader (k).partAt (p);
        if (part == audio::TrackHeader::Fader)
            emit audioVolume (k, 100, true);
        else if (part == audio::TrackHeader::Pan)
            emit audioPan (k, 64, true);
        else if (part != audio::TrackHeader::None)   // M, S, FX : le 2e clic compte comme un clic
        {
            QMouseEvent again (QEvent::MouseButtonPress, p, mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            audioLabelPress (&again, k);
        }
        if (part != audio::TrackHeader::None || audioHeightAt (p) >= 0)
            return;
    }
    if (audioOptionAt (p) >= 0)
        return;
    if (const int k = audioMainAt (p); k >= 0)       // AV1
    {
        k == audio::MainVolume::Fader ? emit audioMain (100, true) : emit audioMainMuteSolo (k == audio::MainVolume::Solo);
        return;
    }
    audioClipAt (p, t, i);
    emit audioShow (t >= 0 ? t : audioLaneAt (p.y()), i, p.x() >= labelW ? secOfX (p.x()) : 0);
}

QString SongView::audioTip (const QPointF& p) const
{
    int t = -1, i = -1;
    if (audioClipAt (p, t, i))
    {
        const Clip& c = state.multi[t].clips[i];
        return tr ("<b>%1</b><br>Starts at %2<br>%3 s<br>Drag: move it (Cmd: free). Edges: shorten it. White squares: fade in, fade out. Double-click: Multi Audio")
            .arg (QFileInfo (c.sourceFile()).fileName().toHtmlEscaped() + (c.edited() ? tr (" (edited)") : QString()),   // ED3
                  placeText (c.start).toHtmlEscaped()).arg (c.shown(), 0, 'f', 2);
    }
    if (p.x() < labelW && audioLaneAt (p.y()) < 0)
        return audioSnapBox().contains (p) ? tr ("Snap: where the audio blocks stick when you move them (same choice in Multi Audio)")
             : audioOpen ? tr ("Click: all the audio tracks on one line") : tr ("Click: one line per audio track, to move the blocks");
    if (const int k = audioOptionAt (p); k >= 0)     // F1
    {
        static const char* const tips[] = {
            QT_TR_NOOP ("Add an audio track, then drop an audio file on it"),
            QT_TR_NOOP ("All audio tracks as short as possible: name, M and S. Click again: your heights come back"),
            QT_TR_NOOP ("All audio tracks as tall as possible. Click again: your heights come back"),
            QT_TR_NOOP ("Orange: the audio timeline runs straight on, even when the Song loops or jumps. Off: in Song mode, it stays locked to the scenes"),
            QT_TR_NOOP ("Orange: a solo anywhere (group, sound or audio track) silences everything else that is not solo. Off: pads and audio tracks have their own solos"),
            QT_TR_NOOP ("A/M: turn every muted audio track back on (blue = something is muted)"),
            QT_TR_NOOP ("A/S: clear the solo of every audio track (yellow = something is solo)") };
        return tr (tips[k]);
    }
    if (const int k = audioMainAt (p); k >= 0)       // AV1
        return audio::MainVolume::tip (state, (audio::MainVolume::Part) k);
    if (const int k = audioLaneAt (p.y()); p.x() < labelW && k >= 0 && audioSplit())
    {
        const MultiTrack& m = state.multi[k];
        switch (audioHeader (k).partAt (p))
        {
            case audio::TrackHeader::Fader: return tr ("Volume %1. Double-click: 100. Cmd + wheel: step by step").arg (audio::volumeText (m.volume));
            case audio::TrackHeader::Pan: return tr ("Pan %1. Drag up / down. Double-click: center").arg (audio::panText (m.pan));
            case audio::TrackHeader::Sends: return audio::sendsTip (state, k);
            case audio::TrackHeader::Mute: return tr ("Mute");
            case audio::TrackHeader::Solo: return tr ("Solo");
            case audio::TrackHeader::Fx:
            {
                QStringList names;
                for (int n = 0; n < 4 && trackFxName; ++n)
                    if (const QString name = trackFxName (k, n); ! name.isEmpty())
                        names << QString ("%1. %2").arg (n + 1).arg (name.toHtmlEscaped());
                return names.isEmpty() ? tr ("Effects of this track: none") : tr ("Effects of this track:") + "<br>" + names.join ("<br>");
            }
            default: return tr ("<b>%1</b><br>Drag: move the track. Bottom edge: its height. Cmd + click or Shift + click: select several tracks. Right-click: menu. Double-click: Multi Audio").arg (m.name.toHtmlEscaped());
        }
    }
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
    if (state.multiSilenced())                       // V6i : solo commun, un solo cote pads
        return false;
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
    const double perSec = pxPerSec();
    const double fileIn = trimming ? audioIn : c.fileIn;
    p.setPen (heard ? kWaves : kMutedWave);
    const double x1 = std::min ({ r.right() - 1, (double) width(), dirty.right() + 2 });   // F2 : seulement ce qui est a redessiner
    for (double x = std::ceil (std::max ({ r.left() + 1, (double) labelW, dirty.left() - 2 })) + 0.5; x < x1; x += 1)
    {
        const double at = fileIn + (x - 0.5 - r.left()) / perSec, h = std::max (0.5, audio::level (c, at, at + 1 / perSec) * half);
        p.drawLine (QPointF (x, mid - h), QPointF (x, mid + h));
    }
    double fi = 0, fo = 0;                           // F2 : les fondus, dessines comme dans Multi Audio
    audioClipFades (track, index, fi, fo);
    audio::paintFades (p, r, fi * perSec, fo * perSec);
    audio::paintFadeHandles (p, r, fi * perSec, fo * perSec);
    if (sel && drag == Drag::AudioFade)
    {
        const QRectF h = audio::fadeHandle (r, fi * perSec, fo * perSec, fadeSide);
        QFont small = font();
        small.setPixelSize (11);
        p.setFont (small);
        const QString text = tr ("%1 s").arg (fadeSide == 0 ? fi : fo, 0, 'f', 2);
        const double w = p.fontMetrics().horizontalAdvance (text) + 8;
        const QRectF box (fadeSide == 0 ? h.right() + 4 : h.left() - 4 - w, r.top() + 1, w, 15);
        p.fillRect (box, QColor (255, 255, 255));
        p.setPen (QColor (15, 15, 18));
        p.drawText (box, Qt::AlignCenter, text);
    }
    if (named)                                       // le nom reste visible quand le debut du bloc est sorti a gauche
    {
        QFont f = font();
        f.setPixelSize (10);
        p.setFont (f);
        p.setPen (QColor (235, 240, 248));
        const double x0 = std::max (r.left(), (double) labelW) + 12;   // F2 : apres la poignee
        if (! (sel && drag == Drag::AudioFade))
            p.drawText (QRectF (x0, r.top() + 1, std::max (0.0, r.right() - 12 - x0), 13), Qt::AlignVCenter | Qt::AlignLeft,
                    p.fontMetrics().elidedText (QFileInfo (c.sourceFile()).completeBaseName(), Qt::ElideRight, (int) std::max (0.0, r.right() - 12 - x0)));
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
        for (int x = std::max (labelW + 4, (int) dirty.left() - 2); x < std::min ((double) width(), dirty.right() + 2); ++x)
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
    if (const double x = audioHeadX(); x >= labelW)  // F2 : bleu clair ; l'orange est la tete du morceau
    {
        p.setPen (QPen (QColor (120, 210, 255), 2));
        p.drawLine (QPointF (x, top + (audioSplit() ? kAudioHead : 0)), QPointF (x, lanesTop()));
        p.setPen (Qt::NoPen);
        p.setBrush (QColor (120, 210, 255));
        const double y = top + (audioSplit() ? kAudioHead : 0);
        p.drawPolygon (QPolygonF ({ QPointF (x - 5, y), QPointF (x + 5, y), QPointF (x, y + 6) }));
    }
    if (audioSplit() && ! dropFiles)                 // F1
        paintAudioOptions (p);
    if (! audioSplit() && audioFollows && ! audioFollows() && ! dropFiles)   // Free run : il ne suit pas les boucles et les sauts de la Song
    {
        p.setPen (QColor (252, 170, 90));
        p.drawText (QRectF (labelW, top, width() - labelW - 8, 16), Qt::AlignVCenter | Qt::AlignRight, tr ("Free run"));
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
    for (int t = 0; audioSplit() && t < state.multi.size(); ++t)   // F1 : le meme en-tete que dans Multi Audio
    {
        audio::TrackHeader::Look look;
        look.silent = ! audioHeard (t);
        look.panHeld = drag == Drag::AudioPan && t == headTrack;
        look.volumeHeld = drag == Drag::AudioVolume && t == headTrack;
        look.meter = t < 16;
        for (int k = 0; k < 4 && trackFxName; ++k)
            look.fxCount += trackFxName (t, k).isEmpty() ? 0 : 1;
        look.fxState = look.fxCount > 0 && trackFxState ? trackFxState (t) : 0;
        if (t < 16)
        {
            look.level = meters.level[(size_t) t];
            look.hold = meters.hold[(size_t) t];
        }
        const QRectF head = audioHeadRect (t);
        p.fillRect (head, QColor (18, 18, 23));
        audioHeader (t).paint (p, state.multi[t], look);
        if (state.multi[t].picked)                   // MA1
            audio::paintPicked (p, head);
        p.setPen (drag == Drag::AudioHeight && t == headTrack ? QPen (QColor (240, 170, 60), 2) : QPen (QColor (48, 48, 58)));
        p.drawLine (head.bottomLeft(), head.bottomRight());
    }
    if (drag == Drag::AudioOrder && orderTo >= 0 && orderTo < state.multi.size() && headTrack < state.multi.size())   // ou la piste va arriver
    {
        const QRectF from = audioHeadRect (headTrack), to = audioHeadRect (orderTo);
        p.fillRect (from, QColor (245, 160, 60, 40));
        p.fillRect (QRectF (0, (orderTo > headTrack ? to.bottom() : to.top()) - 2, width(), 4), QColor (245, 160, 60));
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
    const double swing = state.swing.load() / 100.0 * 0.5, full = std::max (3.0, box.height() * 0.25);   // F1a : un quart de la case, pour laisser lire le nom
    for (const seq::Tick& t : ticks)
    {
        const int near = (int) std::floor (t.row + 0.5);
        const double row = startRow + t.row + (near % 2 != 0 ? swing : 0.0), x = xOfRow (0) + row / seq::kRowsPerBar * barPx;
        if (startRow + t.row >= endRow)
            break;
        if (x < labelW || x > width())
            continue;
        const double h = std::max (1.5, full * t.velocity / 127.0);
        p.fillRect (QRectF (std::max (x, box.left()), box.bottom() - h, 1.5, h), color);
    }
}

// ------------------------------------------------------------ F2 : fondus, tete de lecture de l'audio

void SongView::audioClipFades (int track, int index, double& in, double& out) const
{
    const Clip& c = state.multi[track].clips[index];
    const bool mine = track == audioTrack && index == audioClip;
    in = mine && drag == Drag::AudioFade ? fadeInNow : c.fadeIn;
    out = mine && drag == Drag::AudioFade ? fadeOutNow : c.fadeOut;
    const double len = std::max (kMinKeep, mine && drag == Drag::AudioTrim ? audioKeep : c.shown());
    out = std::clamp (out, 0.0, len);
    in = std::clamp (in, 0.0, len - out);
}

int SongView::audioFadeAt (const QPointF& p, int& track, int& index) const
{
    int t = -1, i = -1;
    if (! audioClipAt (p, t, i))
        return -1;
    const QRectF r = audioClipRect (t, i);
    if (r.width() < 24)
        return -1;
    double in = 0, out = 0;
    audioClipFades (t, i, in, out);
    int best = -1;
    double bestDist = 1e9;
    for (int side = 0; side < 2; ++side)
    {
        const QRectF h = audio::fadeHandle (r, in * pxPerSec(), out * pxPerSec(), side);
        if (const double d = std::abs (h.center().x() - p.x()); h.adjusted (-3, -3, 3, 3).contains (p) && d < bestDist)
        {
            best = side;
            bestDist = d;
        }
    }
    if (best >= 0)
    {
        track = t;
        index = i;
    }
    return best;
}

bool SongView::audioAlone() const                    // l'audio va son chemin : PLAY SONG eteint, Free run, ou pas de morceau
{
    return ! sequencer.songMode() || sequencer.song().empty() || (audioFollows && ! audioFollows());
}

double SongView::audioHeadX() const
{
    if (! audioShown() || ! audioSeconds || ! audioAlone())
        return -1;
    const double at = audioSeconds();
    if (at <= 0 && ! (isPlaying && isPlaying()))     // a l'arret, au debut : rien
        return -1;
    const double x = xOfSec (at);
    return x >= labelW && x <= width() ? x : -1;
}

void SongView::refreshAudioHead()
{
    if (! isVisible() || columns)
        return;
    const double x = audioHeadX();
    if (std::abs (x - lastHeadX) < 0.5)
        return;
    const int top = kRulerH + songH(), h = (int) audioH();
    for (const double at : { lastHeadX, x })         // deux fines bandes : l'ancienne place et la nouvelle
        if (at >= 0)
            update (QRect ((int) at - 7, top, 15, h));
    lastHeadX = x;
}

// ------------------------------------------------------------ F1 : en-tete des pistes, bande d'options

int SongView::audioHeightAt (const QPointF& p) const
{
    if (p.x() >= labelW || ! audioSplit())
        return -1;
    for (int t = 0; t < state.multi.size(); ++t)
        if (std::abs (p.y() - audioHeadRect (t).bottom()) <= (audioTrackH (t) < 32 ? 2 : 4))
            return t;
    return -1;
}

QRectF SongView::audioOptionRect (int which) const
{
    static constexpr int widths[] = { 58, 26, 26, 60, 98, 36, 36 };
    double x = labelW + 8;
    for (int k = 0; k < which; ++k)
        x += widths[k] + 6;
    return QRectF (x, kRulerH + songH() + 3, widths[which], kAudioHead - 6);
}

int SongView::audioOptionAt (const QPointF& p) const
{
    if (audioSplit() && audioShown() && ! dropFiles)
        for (int k = 0; k < kAudioOptions; ++k)
            if (audioOptionRect (k).contains (p))
                return k;
    return -1;
}

// AV1 : a droite des options, s'il y a la place
audio::MainVolume SongView::audioMainVolume() const
{
    const QRectF last = audioOptionRect (kAudioOptions - 1);
    return audio::MainVolume (QRectF (last.right() + 14, last.top(), audio::MainVolume::kWidth, last.height()));
}

int SongView::audioMainAt (const QPointF& p) const
{
    return audioSplit() && audioShown() && ! dropFiles ? (int) audioMainVolume().partAt (p) : -1;
}

bool SongView::audioOptionOn (int which) const
{
    const auto& m = state.multi;
    switch (which)
    {
        case Shortest: return std::all_of (m.begin(), m.end(), [] (const MultiTrack& t) { return t.height <= audio::TrackHeader::kMinHeight; });
        case Tallest: return std::all_of (m.begin(), m.end(), [] (const MultiTrack& t) { return t.height >= audio::TrackHeader::kMaxHeight; });
        case FreeRun: return audioFollows && ! audioFollows();
        case SoloAll: return state.soloAll;
        case UnMute: return std::any_of (m.begin(), m.end(), [] (const MultiTrack& t) { return t.mute; });
        case UnSolo: return std::any_of (m.begin(), m.end(), [] (const MultiTrack& t) { return t.solo; });
        default: return false;
    }
}

void SongView::paintAudioOptions (QPainter& p)
{
    static const char* const names[] = { "+ Track", "", "", "Free run", "Solo affects all", "A/M", "A/S" };
    p.fillRect (QRectF (labelW, kRulerH + songH(), width() - labelW, kAudioHead), QColor (26, 28, 36));
    QFont f = font();
    f.setPixelSize (11);
    p.setFont (f);
    for (int k = 0; k < kAudioOptions; ++k)
    {
        const bool on = audioOptionOn (k);
        const QRectF b = audioOptionRect (k);
        p.setPen (on ? Qt::NoPen : QPen (QColor (70, 70, 84)));   // comme ailleurs : orange allume, A/M bleu, A/S jaune
        p.setBrush (! on ? QColor (38, 38, 47) : k == UnMute ? QColor (42, 76, 140) : k == UnSolo ? QColor (232, 192, 64) : QColor (252, 100, 0));
        p.drawRoundedRect (b, 4, 4);
        p.setPen (! on ? (k >= UnMute ? QColor (120, 120, 132) : QColor (210, 210, 222)) : k == UnMute ? QColor (232, 238, 248) : QColor (15, 15, 18));
        if (k == Shortest || k == Tallest)           // AH1
            audio::paintHeightIcon (p, b, k == Tallest, p.pen().color());
        else
            p.drawText (b, Qt::AlignCenter, names[k]);
    }
    audioMainVolume().paint (p, state, drag == Drag::AudioMain);   // AV1
}

bool SongView::audioLabelPress (QMouseEvent* e, int track)
{
    const QPointF p = e->position();
    if (! audioSplit())
        return false;
    using H = audio::TrackHeader;
    const H head = audioHeader (track);
    if (const int t = audioHeightAt (p); t >= 0)
    {
        drag = Drag::AudioHeight;
        headTrack = t;
        headFrom = audioTrackH (t);
        return true;
    }
    switch (head.partAt (p))
    {
        case H::Mute: emit audioMuteSolo (track, false); return true;
        case H::Solo: emit audioMuteSolo (track, true); return true;
        case H::Fx: emit audioFx (track, e->globalPosition().toPoint()); return true;
        case H::Sends: emit audioSends (track, (e->globalPosition() - p + head.sends().bottomLeft()).toPoint()); return true;
        case H::Pan:
            drag = Drag::AudioPan;
            headFrom = state.multi[track].pan;
            break;
        case H::Fader:
            drag = Drag::AudioVolume;
            headTrack = track;
            emit audioVolume (track, head.volumeAt (p.x()), false);
            break;
        default:                                     // ailleurs : la piste se deplace
            if (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))   // MA1 : choisir plusieurs pistes
            {
                emit audioTrackPicked (track, e->modifiers() & Qt::ControlModifier, e->modifiers() & Qt::ShiftModifier);
                return true;
            }
            drag = Drag::AudioOrder;
            orderTo = -1;
            break;
    }
    headTrack = track;
    update();
    return true;
}

void SongView::audioLabelDrag (const QPointF& p)
{
    if (headTrack >= state.multi.size())             // la piste a disparu sous la souris
    {
        headTrack = orderTo = -1;
        drag = Drag::None;
        return;
    }
    const double dy = p.y() - pressPos.y();
    if (drag == Drag::AudioVolume)
        emit audioVolume (headTrack, audioHeader (headTrack).volumeAt (p.x()), false);
    else if (drag == Drag::AudioPan)
        emit audioPan (headTrack, std::clamp (headFrom + (int) std::lround (-dy), 0, 127), false);   // 1 point = 1 cran
    else if (drag == Drag::AudioHeight)
        emit audioHeight (headTrack, std::clamp (headFrom + (int) std::lround (dy), audio::TrackHeader::kMinHeight, audio::TrackHeader::kMaxHeight), false);
    else if (drag == Drag::AudioOrder && (orderTo >= 0 || std::abs (dy) > 4))
    {
        const int t = audioLaneAt (p.y());
        orderTo = t >= 0 ? t : p.y() < audioLane (0).top() ? 0 : (int) state.multi.size() - 1;
        setCursor (Qt::ClosedHandCursor);
    }
    update();
}

void SongView::audioLabelRelease()
{
    const Drag was = drag;
    const int t = headTrack, to = orderTo;
    drag = Drag::None;
    headTrack = orderTo = -1;
    unsetCursor();
    update();
    if (t >= state.multi.size())
        return;
    if (was == Drag::AudioVolume)
        emit audioVolume (t, state.multi[t].volume, true);
    else if (was == Drag::AudioPan)
        emit audioPan (t, state.multi[t].pan, true);
    else if (was == Drag::AudioHeight)
        emit audioHeight (t, state.multi[t].height, true);
    else if (was == Drag::AudioOrder && to >= 0 && to != t)
        emit audioOrder (t, to);
    else if (was == Drag::AudioOrder && to < 0)      // MA1 : simple clic : cette piste seule
        emit audioTrackPicked (t, false, false);
}

bool SongView::audioLabelWheel (QWheelEvent* e)      // Cmd + molette sur un fader : cran par cran, comme dans Multi Audio
{
    const QPointF p = e->position();
    if (audioMainAt (p) == audio::MainVolume::Fader && unstuck (p) == p)   // AV1
    {
        const int turn = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
        if (turn != 0)
            emit audioMain (std::clamp (state.audioVolume + (turn > 0 ? 1 : -1) * std::max (1, std::abs (turn) / 120), 0, 127), true);
        return true;
    }
    const int t = inAudio (p) && p.x() < labelW && audioSplit() ? audioLaneAt (p.y()) : -1;
    const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
    if (t < 0 || d == 0 || unstuck (p) != p || audioHeader (t).partAt (p) != audio::TrackHeader::Fader)
        return false;
    emit audioVolume (t, std::clamp (state.multi[t].volume + (d > 0 ? 1 : -1) * std::max (1, std::abs (d) / 120), 0, 127), true);
    return true;
}

// Les vumetres : seulement la colonne de gauche est redessinee, et seulement si la ligne AUDIO est depliee
void SongView::setMeters (const std::vector<float>& peaks)
{
    meters.set (peaks);
    if (! isVisible() || ! audioShown() || ! audioSplit())
        return;
    if (! meterTimer.isActive())
        meterTimer.start();
    update (audioHeadRect (0).united (audioHeadRect ((int) state.multi.size() - 1)).toRect());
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
