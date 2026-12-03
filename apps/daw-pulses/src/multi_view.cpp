// Fuzzy John DAW Pulses — onglet Multi (V6a). Licence : GPLv3.
#include "multi_view.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

using session::Clip;
using session::MultiTrack;

namespace
{
const QColor kBack { 24, 24, 29 };
const QColor kLane { 30, 30, 36 };
const QColor kLaneAlt { 27, 27, 33 };
const QColor kLine { 48, 48, 58 };
const QColor kBar { 70, 70, 84 };
const QColor kClip { 58, 92, 128 };
const QColor kClipSel { 86, 132, 176 };
const QColor kWave { 190, 220, 245 };
const QColor kPlayhead { 240, 170, 60 };
}

MultiView::MultiView (session::State& state, QWidget* parent) : QWidget (parent), st (state)
{
    setAcceptDrops (true);
    setFocusPolicy (Qt::StrongFocus);
    setMouseTracking (true);                             // curseur de redimensionnement au survol
    setMinimumHeight (140);
    // La tete de lecture avance en continu : sans ce rafraichissement elle sautait d'un coup a
    // l'autre, au gre des autres repeintures.
    playTimer.setInterval (33);
    connect (&playTimer, &QTimer::timeout, this, &MultiView::refreshPlayhead);
    playTimer.start();
}

void MultiView::refreshPlayhead()
{
    if (! playheadSeconds || trackCount() == 0 || ! isVisible())
        return;
    const double x = xOf (playheadSeconds());
    if (std::abs (x - lastPlayheadX) < 0.5)
        return;                                          // rien n'a bouge : pas de repeinture
    // On ne repeint que les deux fines bandes concernees, l'ancienne et la nouvelle
    const int h = (int) std::ceil (totalHeight());
    update (QRect ((int) lastPlayheadX - 2, 0, 5, h));
    update (QRect ((int) x - 2, 0, 5, h));
    lastPlayheadX = x;
}

// Le bas de l'en-tete d'une piste. Teste pour toutes les pistes : sur la ligne de separation, le
// point appartient deja a la piste suivante, et le reglage ne repondait donc pas une fois sur deux.
int MultiView::resizeBandAt (const QPointF& p) const
{
    if (p.x() >= kHeader)
        return -1;
    for (int t = 0; t < trackCount(); ++t)
        if (resizeRect (t).contains (p))
            return t;
    return -1;
}

void MultiView::setZoom (double pixelsPerSecond)
{
    const double z = std::clamp (pixelsPerSecond, 4.0, 400.0);
    if (z == pxPerSecond)
        return;
    pxPerSecond = z;
    update();
    emit zoomChanged();
}

void MultiView::setAllTrackHeights (int height)
{
    height = std::clamp (height, kMinHeight, kMaxHeight);
    bool moved = false;
    for (auto& tr : st.multi)
        if (tr.height != height)
        {
            tr.height = height;
            moved = true;
        }
    if (! moved)
        return;
    update();
    emit changed();
    emit zoomChanged();
}

int MultiView::commonTrackHeight() const
{
    return st.multi.empty() ? (int) kTrackH : (int) trackHeight (0);
}

double MultiView::trackHeight (int track) const
{
    return track >= 0 && track < trackCount()
         ? std::clamp ((double) st.multi[track].height, kMinTrackH, kMaxTrackH) : kTrackH;
}

double MultiView::trackTop (int track) const
{
    double y = kRuler;
    for (int t = 0; t < track && t < trackCount(); ++t)
        y += trackHeight (t);
    return y;
}

double MultiView::totalHeight() const
{
    return trackTop (trackCount());
}

QRectF MultiView::trackRect (int track) const
{
    return { 0, trackTop (track), (double) width(), trackHeight (track) };
}

QRectF MultiView::headerRect (int track) const
{
    return { 0, trackTop (track), kHeader, trackHeight (track) };
}

QRectF MultiView::laneRect (int track) const
{
    return { kHeader, trackTop (track), width() - kHeader, trackHeight (track) };
}

// Le bas de l'en-tete : on y tire pour regler la hauteur de cette piste
QRectF MultiView::resizeRect (int track) const
{
    const QRectF h = headerRect (track);
    return { h.left(), h.bottom() - 4, h.width(), 8 };
}

QRectF MultiView::clipRect (int track, int index) const
{
    if (track < 0 || track >= trackCount())
        return {};
    const QVector<Clip>& clips = st.multi[track].clips;
    if (index < 0 || index >= clips.size())
        return {};
    const Clip& c = clips[index];
    const double start = dragging && track == dragTrack && index == dragClip ? dragStart : c.start;
    const double len = std::max (0.05, c.length);
    const QRectF lane = laneRect (dragging && track == dragTrack && index == dragClip && dragToTrack >= 0
                                 ? dragToTrack : track);
    return { xOf (start), lane.top() + 3, len * pxPerSecond, lane.height() - 6 };
}

QRectF MultiView::buttonRect (int track, int which) const
{
    // M, S, R puis FX, sur une ligne sous le nom (comme dans les sequenceurs du commerce)
    const QRectF h = headerRect (track);
    const double w = which == 3 ? 26 : 20;
    const double y = std::min (h.top() + 22, h.bottom() - 22);
    return { h.left() + 8 + which * 24.0, y, w, 18 };
}

int MultiView::trackAt (double y) const
{
    double top = kRuler;
    for (int t = 0; t < trackCount(); ++t)
    {
        const double h = trackHeight (t);
        if (y >= top && y < top + h)
            return t;
        top += h;
    }
    return -1;
}

double MultiView::snapped (double seconds) const
{
    if (! snapToBar)
        return std::max (0.0, seconds);
    const double bar = barSeconds();
    return std::max (0.0, std::round (seconds / bar) * bar);
}

bool MultiView::clipAt (const QPointF& p, int& track, int& index) const
{
    const int t = trackAt (p.y());
    if (t < 0 || p.x() < kHeader)
        return false;
    const QVector<Clip>& clips = st.multi[t].clips;
    for (int i = clips.size() - 1; i >= 0; --i)              // le dernier pose est au-dessus
        if (clipRect (t, i).contains (p))
        {
            track = t;
            index = i;
            return true;
        }
    return false;
}

void MultiView::drawClip (QPainter& g, int track, int index, bool lifted) const
{
    const Clip& c = st.multi[track].clips[index];
    QRectF r = clipRect (track, index);
    if (r.right() < kHeader || r.left() > width())
        return;
    const bool sel = track == selTrack && index == selClip;
    g.save();
    g.setClipRect (QRectF (kHeader, r.top(), width() - kHeader, r.height()));
    QColor body = c.error.isEmpty() ? (sel ? kClipSel : kClip) : QColor (140, 70, 70);
    if (lifted)
        body.setAlpha (150);
    g.setPen (QPen (sel ? QColor (Qt::white) : body.lighter (135), sel ? 2.0 : 1.0));
    g.setBrush (body);
    g.drawRoundedRect (r, 4, 4);
    // la forme d'onde, une crête par colonne de pixels
    if (! c.peaks.isEmpty() && r.width() > 3)
    {
        g.setPen (kWave);
        const double mid = r.center().y() + 4;
        const double half = (r.height() - 20) / 2;
        const QRectF damaged = g.clipBoundingRect();
        const double x0 = std::max ({ r.left(), kHeader, damaged.left() });
        const double x1 = std::min ({ r.right(), (double) width(), damaged.right() });
        for (double x = x0; x < x1; x += 1.0)
        {
            const int k = std::clamp ((int) ((x - r.left()) / r.width() * c.peaks.size()), 0, (int) c.peaks.size() - 1);
            const double h = std::max (1.0, c.peaks[k] * half);
            g.drawLine (QPointF (x, mid - h), QPointF (x, mid + h));
        }
    }
    QFont f = g.font();
    f.setPixelSize (10);
    g.setFont (f);
    g.setPen (QColor (235, 240, 248));
    const QString label = c.error.isEmpty() ? QFileInfo (c.file).fileName()
                                            : QFileInfo (c.file).fileName() + "  (" + c.error + ")";
    const QRectF tr = r.adjusted (6, 2, -6, 0);
    g.drawText (tr, Qt::AlignTop | Qt::AlignLeft,
                g.fontMetrics().elidedText (label, Qt::ElideMiddle, (int) tr.width()));
    g.restore();
}

void MultiView::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing, true);
    g.fillRect (rect(), kBack);
    QFont f = font();
    f.setPixelSize (11);
    g.setFont (f);

    if (trackCount() == 0)
    {
        g.setPen (QColor (120, 120, 132));
        g.drawText (rect(), Qt::AlignCenter,
                    tr ("No track yet — press « + Track », then drop an audio file on it"));
        return;
    }

    // Regle : les mesures, et les secondes en petit
    const double bar = barSeconds();
    g.fillRect (QRectF (0, 0, (double) width(), kRuler), QColor (20, 20, 25));
    g.setPen (kLine);
    g.drawLine (QPointF (0, kRuler), QPointF ((double) width(), kRuler));
    const int firstBar = (int) std::floor (scrollSeconds / bar);
    for (int b = firstBar; ; ++b)
    {
        const double x = xOf (b * bar);
        if (x > width())
            break;
        if (x < kHeader - 1)
            continue;
        g.setPen (kBar);
        g.drawLine (QPointF (x, 2), QPointF (x, kRuler));
        g.setPen (QColor (150, 150, 162));
        g.drawText (QRectF (x + 3, 2, 60, kRuler - 3), Qt::AlignVCenter | Qt::AlignLeft, QString::number (b + 1));
    }

    for (int t = 0; t < trackCount(); ++t)
    {
        const MultiTrack& tr = st.multi[t];
        const QRectF lane = laneRect (t);
        g.fillRect (lane, t % 2 ? kLaneAlt : kLane);
        // traits de mesure dans la piste
        for (int b = firstBar; ; ++b)
        {
            const double x = xOf (b * bar);
            if (x > width()) break;
            if (x < kHeader) continue;
            g.setPen (QColor (42, 42, 52));
            g.drawLine (QPointF (x, lane.top()), QPointF (x, lane.bottom()));
        }
        if (t == dropTrack)                                  // piste survolee pendant un depot
        {
            g.setPen (QPen (QColor (240, 170, 60), 1, Qt::DashLine));
            g.setBrush (Qt::NoBrush);
            g.drawRect (lane.adjusted (1, 1, -1, -1));
            const double x = xOf (snapped (dropTime));
            g.setPen (QPen (kPlayhead, 2));
            g.drawLine (QPointF (x, lane.top() + 2), QPointF (x, lane.bottom() - 2));
        }
        for (int i = 0; i < tr.clips.size(); ++i)
            drawClip (g, t, i, dragging && t == dragTrack && i == dragClip);

        // En-tete : nom, puis M, S, R, FX (V6a1). Retirer la piste = clic droit.
        const QRectF h = headerRect (t);
        g.fillRect (h, QColor (18, 18, 23));
        g.setPen (kLine);
        g.drawLine (h.topRight(), h.bottomRight());
        g.drawLine (h.bottomLeft(), h.bottomRight());
        const bool silent = tr.mute || (! tr.solo && std::any_of (st.multi.begin(), st.multi.end(),
                                                                 [] (const MultiTrack& o) { return o.solo; }));
        g.setPen (silent ? QColor (105, 105, 115) : QColor (225, 228, 235));
        g.drawText (h.adjusted (8, 4, -8, 0), Qt::AlignTop | Qt::AlignLeft,
                    g.fontMetrics().elidedText (tr.name, Qt::ElideRight, (int) h.width() - 16));
        QFont small = f;
        small.setPixelSize (10);
        g.setFont (small);
        int fxCount = 0;
        if (trackFxName)
            for (int k = 0; k < 4; ++k)
                fxCount += trackFxName (t, k).isEmpty() ? 0 : 1;
        for (int k = 0; k < 4; ++k)                          // M, S, R (ecriture), FX
        {
            const QRectF b = buttonRect (t, k);
            const bool on = k == 0 ? tr.mute : k == 1 ? tr.solo : k == 2 ? tr.armed : false;
            g.setPen (QColor (60, 60, 70));
            // Mute : bleu fonce ; Solo : jaune ; R (ecriture) : rouge
            g.setBrush (on ? (k == 0 ? QColor (42, 76, 140) : k == 1 ? QColor (232, 192, 64) : QColor (200, 60, 60))
                           : QColor (26, 26, 32));
            g.drawRoundedRect (b, 3, 3);
            g.setPen (on ? (k == 1 ? QColor (15, 15, 15) : QColor (232, 238, 248))
                         : k == 3 && fxCount > 0 ? QColor (150, 190, 230) : QColor (150, 150, 158));
            g.drawText (b, Qt::AlignCenter, k == 0 ? "M" : k == 1 ? "S" : k == 2 ? "R"
                                          : fxCount > 0 ? QString ("FX %1").arg (fxCount) : QString ("FX"));
        }
        if (t == resizeTrack)                                // on regle la hauteur de cette piste
        {
            g.setPen (QPen (QColor (240, 170, 60), 2));
            g.drawLine (QPointF (h.left() + 2, h.bottom() - 1), QPointF (h.right() - 2, h.bottom() - 1));
        }
        g.setFont (f);
    }

    // Tete de lecture
    if (playheadSeconds)
    {
        const double x = xOf (playheadSeconds());
        if (x >= kHeader && x <= width())
        {
            g.setPen (QPen (kPlayhead, 1.5));
            g.drawLine (QPointF (x, 0), QPointF (x, totalHeight()));
        }
    }
}

void MultiView::mousePressEvent (QMouseEvent* e)
{
    setFocus();
    // V6b : clic sur la regle (la bande des mesures, tout en haut) : la tete de lecture s'y pose
    if (e->button() == Qt::LeftButton && e->position().y() < kRuler && e->position().x() >= kHeader)
    {
        emit playheadMoved (std::max (0.0, secondsOf (e->position().x())));
        return;
    }
    if (const int rt = resizeBandAt (e->position()); rt >= 0 && e->button() == Qt::LeftButton)
    {   // tirer le bas de l'en-tete : regler la hauteur de cette piste
        resizeTrack = rt;
        resizeFrom = e->position().y();
        resizeHeight = trackHeight (rt);
        return;
    }
    const int t = trackAt (e->position().y());
    if (t >= 0 && e->position().x() < kHeader)               // en-tete de piste
    {
        if (e->button() == Qt::RightButton)                  // V6a1 : retirer, renommer... par le menu
        {
            emit trackMenuRequested (t, e->globalPosition().toPoint());
            return;
        }
        for (int k = 0; k < 4; ++k)
            if (buttonRect (t, k).contains (e->position()))
            {
                if (k == 3)
                {
                    emit trackFxRequested (t, e->globalPosition().toPoint());
                    return;
                }
                (k == 0 ? st.multi[t].mute : k == 1 ? st.multi[t].solo : st.multi[t].armed) ^= true;
                emit trackMuteSoloChanged();
                emit changed();
                update();
                return;
            }
        return;
    }
    int ct = -1, ci = -1;
    if (e->button() == Qt::RightButton)                      // V6a1 : menu du bloc, ou coller sur la piste
    {
        if (t >= 0)
        {
            const bool onClip = clipAt (e->position(), ct, ci);
            selTrack = t;
            selClip = onClip ? ci : -1;
            update();
            emit clipMenuRequested (t, onClip ? ci : -1, e->globalPosition().toPoint());
        }
        return;
    }
    if (clipAt (e->position(), ct, ci))                      // un bloc : on le choisit, puis on peut le glisser
    {
        selTrack = ct;
        selClip = ci;
        dragTrack = ct;
        dragClip = ci;
        dragToTrack = ct;
        dragStart = st.multi[ct].clips[ci].start;
        dragGrabOffset = timeAt (e->position().x()) - dragStart;
        dragging = false;
        pressPos = e->position();
        update();
        return;
    }
    selTrack = selClip = -1;
    update();
}

void MultiView::mouseMoveEvent (QMouseEvent* e)
{
    if (resizeTrack < 0 && dragTrack < 0)                    // survol : montrer qu'on peut tirer
        setCursor (resizeBandAt (e->position()) >= 0 ? Qt::SizeVerCursor : Qt::ArrowCursor);
    if (resizeTrack >= 0)                                    // hauteur de la piste
    {
        st.multi[resizeTrack].height = (int) std::clamp (resizeHeight + e->position().y() - resizeFrom,
                                                         kMinTrackH, kMaxTrackH);
        update();
        return;
    }
    if (dragTrack < 0)
        return;
    if (! dragging && (e->position() - pressPos).manhattanLength() > 4)
        dragging = true;
    if (! dragging)
        return;
    dragStart = snapped (timeAt (e->position().x()) - dragGrabOffset);
    const int t = trackAt (e->position().y());
    dragToTrack = t >= 0 ? t : dragTrack;
    update();
}

void MultiView::mouseReleaseEvent (QMouseEvent*)
{
    if (resizeTrack >= 0)
    {
        resizeTrack = -1;
        emit changed();
        update();
        return;
    }
    if (dragTrack >= 0 && dragging)
    {
        const int from = dragTrack, index = dragClip, to = dragToTrack;
        const double start = dragStart;
        dragTrack = dragClip = dragToTrack = -1;
        dragging = false;
        emit clipMoved (from, index, to, start);
        emit changed();
    }
    dragTrack = dragClip = -1;
    dragging = false;
    update();
}

void MultiView::wheelEvent (QWheelEvent* e)
{
    const double steps = e->angleDelta().y() / 120.0;
    if (steps == 0)
        return;
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
    {   // Cmd + molette : zoom, en gardant sous la souris le moment qu'on regarde
        const double under = timeAt (e->position().x());
        setZoom (pxPerSecond * std::pow (1.2, steps));
        scrollSeconds = std::max (0.0, under - (e->position().x() - kHeader) / pxPerSecond);
    }
    else
        scrollSeconds = std::max (0.0, scrollSeconds - steps * 2.0);
    update();
}

void MultiView::keyPressEvent (QKeyEvent* e)
{
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && selTrack >= 0 && selClip >= 0)
    {
        const int t = selTrack, i = selClip;
        selTrack = selClip = -1;
        emit clipRemoved (t, i);
        emit changed();
        return;
    }
    QWidget::keyPressEvent (e);
}

static bool isAudioFile (const QString& path)
{
    static const QStringList kinds { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a", "caf", "aac" };
    return kinds.contains (QFileInfo (path).suffix().toLower());
}

void MultiView::dragEnterEvent (QDragEnterEvent* e)
{
    if (! e->mimeData()->hasUrls() || trackCount() == 0)
        return;
    for (const QUrl& u : e->mimeData()->urls())
        if (isAudioFile (u.toLocalFile()))
        {
            e->acceptProposedAction();
            return;
        }
}

void MultiView::dragMoveEvent (QDragMoveEvent* e)
{
    dropTrack = trackAt (e->position().y());
    dropTime = timeAt (e->position().x());
    if (dropTrack >= 0 && e->position().x() >= kHeader)
        e->acceptProposedAction();
    update();
}

void MultiView::dropEvent (QDropEvent* e)
{
    const int t = trackAt (e->position().y());
    dropTrack = -1;
    if (t < 0)
    {
        update();
        return;
    }
    double at = snapped (timeAt (e->position().x()));
    for (const QUrl& u : e->mimeData()->urls())              // plusieurs fichiers : l'un apres l'autre
    {
        const QString path = u.toLocalFile();
        if (! isAudioFile (path))
            continue;
        emit clipDropped (t, path, at);
        at += barSeconds();                                  // place provisoire, corrigee a l'arrivee
    }
    e->acceptProposedAction();
    emit changed();
    update();
}
