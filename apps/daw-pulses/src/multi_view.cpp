// Fuzzy John DAW Pulses — onglet Multi (V6a). Licence : GPLv3.
#include "multi_view.h"
#include "audio_blocks.h"
#include <QHelpEvent>
#include <QToolTip>

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QDateTime>
#include <QResizeEvent>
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
    // V6e : barre verticale, a droite, sous la regle ; visible seulement si les pistes debordent
    vbar = new QScrollBar (Qt::Vertical, this);
    vbar->setCursor (Qt::ArrowCursor);
    vbar->hide();
    connect (vbar, &QScrollBar::valueChanged, this, [this] (int v)
    {
        scrollY = v;
        update();
    });
    // V6g : vumetres : ils redescendent doucement (et la crete tenue s'efface)
    meterTimer.setInterval (50);
    connect (&meterTimer, &QTimer::timeout, this, [this]
    {
        const bool any = meters.fall();
        update (QRect (0, 0, (int) kHeader, height()));      // seulement les en-tetes
        if (! any)
            meterTimer.stop();
    });
    // V6f : barre horizontale, sous les pistes : le temps, en centiemes de seconde
    hbar = new QScrollBar (Qt::Horizontal, this);
    hbar->setCursor (Qt::ArrowCursor);
    connect (hbar, &QScrollBar::valueChanged, this, [this] (int v)
    {
        scrollSeconds = v / 100.0;
        update();
    });
}

double MultiView::contentHeight() const
{
    double h = 0;
    for (int t = 0; t < trackCount(); ++t)
        h += trackHeight (t);
    return h;
}

void MultiView::updateScrollBar()
{
    // Verticale : seulement si les pistes debordent
    const double visible = std::max (0.0, laneBottom() - kTop);
    const double extra = std::max (0.0, contentHeight() - visible);
    scrollY = std::clamp (scrollY, 0.0, extra);
    const bool vOn = extra > 0.5;
    if (vbar)
    {
        const QSignalBlocker block (vbar);
        vbar->setGeometry (width() - 12, (int) kTop, 12, std::max (0, (int) (laneBottom() - kTop)));
        vbar->setRange (0, (int) std::ceil (extra));
        vbar->setPageStep ((int) visible);
        vbar->setSingleStep (20);
        vbar->setValue ((int) std::round (scrollY));
        vbar->setVisible (vOn);
    }
    // V6f : horizontale, toujours la : jusqu'a la fin du dernier bloc (ou la tete de lecture), plus
    // une demi-page de marge pour pouvoir poser plus loin
    if (hbar)
    {
        const double page = std::max (1.0, (width() - kHeader) / pxPerSecond);
        double end = scrollSeconds + page;
        for (const MultiTrack& tr : st.multi)
            for (const Clip& c : tr.clips)
                end = std::max (end, c.start + c.shown());
        if (playheadSeconds)
            end = std::max (end, playheadSeconds());
        end += page / 2;
        const QSignalBlocker block (hbar);
        hbar->setGeometry ((int) kHeader, (int) laneBottom(), std::max (0, width() - (int) kHeader - (vOn ? 12 : 0)), (int) kHBar);
        hbar->setRange (0, (int) std::ceil ((end - page) * 100));
        hbar->setPageStep ((int) (page * 100));
        hbar->setSingleStep (std::max (1, (int) (page * 10)));      // une fleche = 1/10 de page
        hbar->setValue ((int) std::round (scrollSeconds * 100));
        hbar->setVisible (trackCount() > 0);
    }
}

void MultiView::resizeEvent (QResizeEvent* e)
{
    QWidget::resizeEvent (e);
    updateScrollBar();
}

void MultiView::refreshPlayhead()
{
    if (trackCount() == 0 || ! isVisible())
        return;
    if (songEntryNow)                                    // V6h : le bloc surligne a change
        if (const int e = songEntryNow(); e != lastBandEntry)
        {
            lastBandEntry = e;
            update (QRect (0, (int) kRuler, width(), (int) kBand + 1));
        }
    if (! playheadSeconds)
        return;
    const double x = xOf (playheadSeconds());
    if (std::abs (x - lastPlayheadX) < 0.5)
        return;                                          // rien n'a bouge : pas de repeinture
    // On ne repeint que les deux fines bandes concernees, l'ancienne et la nouvelle
    const int h = height();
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
    updateScrollBar();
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
    updateScrollBar();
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
    double y = kTop - scrollY;                           // V6e : les pistes defilent sous la regle (V6h : et la bande)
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
    return h.height() < 32 ? QRectF (h.left(), h.bottom() - 2, h.width(), 4)   // AH1 : piste tres basse : laisser la place a M et S
                           : QRectF (h.left(), h.bottom() - 4, h.width(), 8);
}

QRectF MultiView::clipRect (int track, int index) const
{
    if (track < 0 || track >= trackCount())
        return {};
    const QVector<Clip>& clips = st.multi[track].clips;
    if (index < 0 || index >= clips.size())
        return {};
    const Clip& c = clips[index];
    const bool trim = trimming (track, index);
    const double start = trim ? trimStart : dragging && track == dragTrack && index == dragClip ? dragStart : c.start;
    const double len = std::max (kMinKeep, trim ? trimKeep : c.shown());
    const QRectF lane = laneRect (dragging && track == dragTrack && index == dragClip && dragToTrack >= 0
                                 ? dragToTrack : track);
    return { xOf (start), lane.top() + 3, len * pxPerSecond, lane.height() - 6 };
}

QRectF MultiView::buttonRect (int track, int which) const { return header (track).button (which); }

int MultiView::trackAt (double y) const
{
    if (y < kTop || y >= laneBottom())                       // la regle, la bande et la barre couvrent les pistes
        return -1;
    double top = kTop - scrollY;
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
    return audio::snapped (seconds, snap, songBars ? songBars() : seq::SongBars(), barSeconds() / 16.0);
}

void MultiView::reveal (int track, int index, double seconds)
{
    const bool there = track >= 0 && track < trackCount() && index >= 0 && index < st.multi[track].clips.size();
    selTrack = there ? track : -1;
    selClip = there ? index : -1;
    scrollSeconds = std::max (0.0, seconds - secondsShown() / 4);
    updateScrollBar();
    update();
}

std::vector<double> MultiView::barLines (double toSeconds) const
{
    const double rowSec = barSeconds() / 16.0;
    std::vector<double> out;
    for (const int row : (songBars ? songBars() : seq::SongBars()).lines ((int) std::ceil (toSeconds / rowSec)))
        out.push_back (row * rowSec);
    return out;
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

// V6g : volume et vumetre ------------------------------------------------------------
QString MultiView::volumeText (int volume) { return audio::volumeText (volume); }

void MultiView::setMeters (const std::vector<float>& peaks)
{
    meters.set (peaks);
    if (! meterTimer.isActive())
        meterTimer.start();
    update (QRect (0, 0, (int) kHeader, height()));
}

QRectF MultiView::faderRect (int track) const { return header (track).fader(); }
QRectF MultiView::panRect (int track) const { return header (track).pan(); }

QString MultiView::panText (int pan) { return audio::panText (pan); }

void MultiView::setPanBy (int track, double dy)
{
    if (track < 0 || track >= trackCount())
        return;
    const int v = std::clamp (panPressValue + (int) std::lround (-dy * 1.0), 0, 127);   // 1 px = 1 cran
    if (v == st.multi[track].pan)
        return;
    st.multi[track].pan = v;
    update (headerRect (track).toAlignedRect());
    emit trackPanChanged (track, false);
}

QRectF MultiView::meterRect (int track) const { return header (track).meter(); }

void MultiView::setVolumeAt (int track, double x)
{
    const QRectF r = faderRect (track);
    if (r.isEmpty() || track < 0 || track >= trackCount())
        return;
    const int v = header (track).volumeAt (x);
    if (v == st.multi[track].volume)
        return;
    st.multi[track].volume = v;
    update (headerRect (track).toAlignedRect());
    emit trackVolumeChanged (track, false);
}

void MultiView::mouseDoubleClickEvent (QMouseEvent* e)
{
    const int t = trackAt (e->position().y());
    if (t >= 0 && panRect (t).adjusted (-2, -2, 2, 2).contains (e->position()))   // lot 3 : pan au centre
    {
        emit mixStarting (t);
        st.multi[t].pan = 64;
        panTrack = -1;
        update();
        emit trackPanChanged (t, true);
        emit changed();
        return;
    }
    if (t >= 0 && ! faderRect (t).isEmpty() && faderRect (t).adjusted (-4, -5, 4, 5).contains (e->position()))
    {
        emit mixStarting (t);
        st.multi[t].volume = 100;                            // double-clic : volume normal
        volumeTrack = -1;
        update();
        emit trackVolumeChanged (t, true);
        emit changed();
        return;
    }
    mousePressEvent (e);
}

// V6e : un bord de bloc sous la souris ? (seulement si le bloc est assez large pour garder un milieu)
int MultiView::trimEdgeAt (const QPointF& p, int& track, int& index) const
{
    int t = -1, i = -1;
    if (! clipAt (p, t, i))
        return -1;
    const QRectF r = clipRect (t, i);
    if (r.width() < 3 * kEdge)
        return -1;
    track = t;
    index = i;
    if (p.x() <= r.left() + kEdge)
        return 0;
    if (p.x() >= r.right() - kEdge)
        return 1;
    return -1;
}

// V6f : les fondus tels qu'on les voit (pendant un geste : les valeurs proposees), tenus dans le bloc
void MultiView::clipFades (int track, int index, double& fadeIn, double& fadeOut) const
{
    const Clip& c = st.multi[track].clips[index];
    fadeIn = fading (track, index) ? fadeInNow : c.fadeIn;
    fadeOut = fading (track, index) ? fadeOutNow : c.fadeOut;
    const double len = std::max (kMinKeep, trimming (track, index) ? trimKeep : c.shown());
    fadeOut = std::clamp (fadeOut, 0.0, len);
    fadeIn = std::clamp (fadeIn, 0.0, len - fadeOut);
}

QRectF MultiView::fadeHandleRect (int track, int index, int side) const
{
    double fi = 0, fo = 0;
    clipFades (track, index, fi, fo);
    return audio::fadeHandle (clipRect (track, index), fi * pxPerSecond, fo * pxPerSecond, side);
}

int MultiView::fadeHandleAt (const QPointF& p, int& track, int& index) const
{
    int t = -1, i = -1;
    if (! clipAt (p, t, i) || clipRect (t, i).width() < 24)
        return -1;
    int best = -1;                                   // V6w : les 2 sous la souris : la plus proche
    double bestDist = 1e9;
    for (int side = 0; side < 2; ++side)
    {
        const QRectF h = fadeHandleRect (t, i, side);
        if (! h.adjusted (-3, -3, 3, 3).contains (p))
            continue;
        const double d = std::abs (h.center().x() - p.x());
        if (d < bestDist)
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

void MultiView::drawClip (QPainter& g, int track, int index, bool lifted) const
{
    const Clip& c = st.multi[track].clips[index];
    QRectF r = clipRect (track, index);
    if (r.right() < kHeader || r.left() > width())
        return;
    const bool sel = track == selTrack && index == selClip;
    g.save();
    g.setClipRect (QRectF (kHeader, r.top(), width() - kHeader, r.height()), Qt::IntersectClip);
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
        const bool low = r.height() < 24;            // AH1 : pas de nom : l'onde prend toute la hauteur
        const double mid = r.center().y() + (low ? 0 : 4);
        const double half = (r.height() - (low ? 3 : 20)) / 2;
        const QRectF damaged = g.clipBoundingRect();
        const double x0 = std::max ({ r.left(), kHeader, damaged.left() });
        const double x1 = std::min ({ r.right(), (double) width(), damaged.right() });
        // V6e : seule la partie gardee du fichier est dessinee
        const double fileIn = trimming (track, index) ? trimIn : c.fileIn;
        for (double x = std::floor (x0) + 0.5; x < x1; x += 1.0)   // S2b : au milieu du pixel (net), et l'onde detaillee
        {
            const double at = fileIn + (x - 0.5 - r.left()) / pxPerSecond;
            const double h = std::max (1.0, audio::level (c, at, at + 1 / pxPerSecond) * half);
            if (x < r.left())
                continue;
            g.drawLine (QPointF (x, mid - h), QPointF (x, mid + h));
        }
    }
    // V6f : fondus : la zone attenuee est assombrie, la courbe (puissance constante) par-dessus
    double fi = 0, fo = 0;
    clipFades (track, index, fi, fo);
    audio::paintFades (g, r, fi * pxPerSecond, fo * pxPerSecond);          // F2 : comme dans Songs
    audio::paintFadeHandles (g, r, fi * pxPerSecond, fo * pxPerSecond);
    QFont f = g.font();
    f.setPixelSize (10);
    g.setFont (f);
    g.setPen (QColor (235, 240, 248));
    const double project = bpmNow ? bpmNow() : bpm;
    const QString label = c.error.isEmpty() ? QFileInfo (c.sourceFile()).fileName()   // ED3 : le nom d'origine, sans « _edit ». T2 : son tempo, s'il n'est pas celui du projet
                                              + (c.bpm > 0 && std::abs (c.bpm - project) > 0.005 ? QString ("  \u00B7 %1 BPM").arg (c.bpm, 0, 'g', 5) : QString())
                                            : QFileInfo (c.sourceFile()).fileName() + "  (" + c.error + ")";
    const QRectF tr = r.adjusted (12, 2, -12, 0);              // V6f : entre les deux poignees
    if (r.height() >= 24)
        g.drawText (tr, Qt::AlignTop | Qt::AlignLeft,
                g.fontMetrics().elidedText (label, Qt::ElideMiddle, (int) tr.width()));
    g.restore();
}

bool MultiView::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)                // F1 : le bouton R attend l'enregistrement audio
    {
        auto* h = static_cast<QHelpEvent*> (e);
        const int t = trackAt (h->pos().y());
        const bool sends = t >= 0 && header (t).partAt (h->pos()) == audio::TrackHeader::Sends;   // BUS2
        sends ? QToolTip::showText (h->globalPos(), audio::sendsTip (st, t), this)
              : t >= 0 && buttonRect (t, 2).contains (h->pos()) ? QToolTip::showText (h->globalPos(), tr ("Soon"), this) : QToolTip::hideText();
        return true;
    }
    return QWidget::event (e);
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
                    tr ("No track yet — drop audio files here (one track per file), right-click to open one, or press « + Track »"));
        return;
    }

    updateScrollBar();
    const std::vector<double> lines = barLines (std::max (0.0, secondsOf (width())));   // Song 3 : les vraies mesures
    g.save();
    g.setClipRect (QRectF (0, kTop, (double) width(), laneBottom() - kTop));   // V6e : sous la regle (V6f : au-dessus de la barre)
    for (int t = 0; t < trackCount(); ++t)
    {
        const MultiTrack& tr = st.multi[t];
        const QRectF lane = laneRect (t);
        g.fillRect (lane, t % 2 ? kLaneAlt : kLane);
        // traits de mesure dans la piste
        for (const double line : lines)
        {
            const double x = xOf (line);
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
        audio::TrackHeader::Look look;                       // F1 : dessine comme dans Songs
        look.silent = tr.mute || (! tr.solo && std::any_of (st.multi.begin(), st.multi.end(), [] (const MultiTrack& o) { return o.solo; }))
                      || st.multiSilenced();                // V6i : solo commun, un solo cote pads
        look.panHeld = t == panTrack;
        look.volumeHeld = t == volumeTrack;
        look.meter = t < 16;
        if (trackFxName)
            for (int k = 0; k < 4; ++k)
                look.fxCount += trackFxName (t, k).isEmpty() ? 0 : 1;
        look.fxState = look.fxCount > 0 && trackFxState ? trackFxState (t) : 0;   // lot 3
        if (t < 16)
        {
            look.level = meters.level[(size_t) t];
            look.hold = meters.hold[(size_t) t];
        }
        header (t).paint (g, tr, look);
        if (tr.picked)                                       // MA1
            audio::paintPicked (g, h);
        if (t == resizeTrack)                                // on regle la hauteur de cette piste
        {
            g.setPen (QPen (QColor (240, 170, 60), 2));
            g.drawLine (QPointF (h.left() + 2, h.bottom() - 1), QPointF (h.right() - 2, h.bottom() - 1));
        }
        g.setFont (f);
    }
    g.restore();

    if (moveTrack >= 0 && moving && moveTo >= 0)             // V6l : ou la piste deplacee va arriver
    {
        g.save();
        g.setClipRect (QRectF (0, kTop, (double) width(), laneBottom() - kTop));
        const double top = trackTop (moveTrack);
        g.fillRect (QRectF (0, top, (double) width(), trackHeight (moveTrack)), QColor (245, 160, 60, 40));
        const double y = moveTo > moveTrack ? trackTop (moveTo) + trackHeight (moveTo) : trackTop (moveTo);
        g.fillRect (QRectF (0, y - 2, (double) width(), 4), QColor (245, 160, 60));
        g.restore();
    }
    drawSceneBand (g);                                       // V6h

    // Regle : les mesures, et les secondes en petit
    g.fillRect (QRectF (0, 0, (double) width(), kRuler), QColor (20, 20, 25));
    g.setPen (kLine);
    g.drawLine (QPointF (0, kRuler), QPointF ((double) width(), kRuler));
    for (int b = 0; b < (int) lines.size(); ++b)
    {
        const double x = xOf (lines[(size_t) b]);
        if (x > width())
            break;
        if (x < kHeader - 1)
            continue;
        g.setPen (kBar);
        g.drawLine (QPointF (x, 2), QPointF (x, kRuler));
        g.setPen (QColor (150, 150, 162));
        g.drawText (QRectF (x + 3, 2, 60, kRuler - 3), Qt::AlignVCenter | Qt::AlignLeft, QString::number (b + 1));
    }

    if (sceneBand)                                           // MA2 : END (PLAY SONG allume), ou la boucle de l'audio seul
    {
        const SceneBand band = sceneBand();
        const double bottom = std::min (laneBottom(), totalHeight());
        g.save();
        g.setClipRect (QRectF (kHeader - 1, 0, width() - kHeader + 1, height()));
        if (band.alone && band.audioTo > band.audioFrom && band.audioFrom >= 0)
            audio::paintAudioLoop (g, xOf (band.audioFrom), xOf (band.audioTo), 0, kRuler, bottom, band.audioTo - band.audioFrom, band.loop);
        if (band.active && (band.end >= 0 || endHeld))
            audio::paintEnd (g, xOf (endHeld ? endNow : band.end), 0, kRuler, bottom, endHeld ? endNow : band.end, endHeld);
        g.restore();
    }

    // Tete de lecture
    if (playheadSeconds)
    {
        const double x = xOf (playheadSeconds());
        if (x >= kHeader && x <= width())
        {
            g.setPen (QPen (kPlayhead, 1.5));
            g.drawLine (QPointF (x, 0), QPointF (x, std::min ((double) height(), totalHeight())));
        }
    }
}

double MultiView::scenesEnd (const SceneBand& band, double rowSeconds)
{
    double rows = 0;
    for (const SceneBlock& b : band.blocks)
        rows += b.rows;
    return rows * rowSeconds;
}

void MultiView::mousePressEvent (QMouseEvent* e)
{
    setFocus();
    if (e->position().y() < kTop && e->position().x() >= kHeader && sceneBand)   // MA2
    {
        if (e->button() == Qt::RightButton)
        {
            emit rulerMenuRequested (e->globalPosition().toPoint());
            return;
        }
        if (const SceneBand band = sceneBand(); e->button() == Qt::LeftButton && band.active && band.end >= 0
            && audio::endFlag (xOf (band.end), 0, kRuler).adjusted (-3, 0, 2, 0).contains (e->position()))
        {
            endHeld = true;
            endNow = band.end;
            endAtSound = false;
            pressPos = e->position();
            update();
            return;
        }
    }
    // V6b : clic sur la regle (la bande des mesures, tout en haut) : la tete de lecture s'y pose
    if (e->button() == Qt::LeftButton && e->position().y() < kRuler && e->position().x() >= kHeader)
    {
        emit playheadMoved (std::max (0.0, secondsOf (e->position().x())));
        return;
    }
    // V6h : clic sur la bande des scenes : la tete de lecture va au debut du bloc (ou la, hors des blocs)
    if (e->button() == Qt::LeftButton && e->position().y() < kTop && e->position().x() >= kHeader)
    {
        int entry = -1;
        const double at = sceneBlockAt (e->position().x(), entry);
        emit playheadMoved (at >= 0 ? at : std::max (0.0, secondsOf (e->position().x())));
        return;
    }
    if (e->position().y() < kTop)                            // V6h : l'en-tete de la bande : rien
        return;
    if (const int rt = resizeBandAt (e->position()); rt >= 0 && e->button() == Qt::LeftButton)
    {   // tirer le bas de l'en-tete : regler la hauteur de cette piste
        resizeTrack = rt;
        resizeFrom = e->position().y();
        resizeHeight = trackHeight (rt);
        return;
    }
    const int t = trackAt (e->position().y());
    if (t >= 0 && e->button() == Qt::LeftButton && panRect (t).adjusted (-2, -2, 2, 2).contains (e->position()))
    {   // lot 3 : bouton de pan : glisser vers le haut / le bas
        emit mixStarting (t);                                // F2
        panTrack = t;
        panPressY = e->position().y();
        panPressValue = st.multi[t].pan;
        update (headerRect (t).toAlignedRect());
        return;
    }
    if (t >= 0 && e->button() == Qt::LeftButton && ! faderRect (t).isEmpty()
        && faderRect (t).adjusted (-4, -5, 4, 5).contains (e->position()))
    {   // V6g : fader de volume
        emit mixStarting (t);
        volumeTrack = t;
        setVolumeAt (t, e->position().x());
        return;
    }
    if (t >= 0 && e->position().x() < kHeader)               // en-tete de piste
    {
        if (e->button() == Qt::RightButton)                  // V6a1 : retirer, renommer... par le menu
        {
            emit trackMenuRequested (t, e->globalPosition().toPoint());
            return;
        }
        if (e->button() == Qt::LeftButton && header (t).partAt (e->position()) == audio::TrackHeader::Sends)   // BUS2
        {
            emit trackSendsRequested (t, mapToGlobal (header (t).sends().bottomLeft()).toPoint());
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
        if (e->button() == Qt::LeftButton && e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))   // MA1 : choisir plusieurs pistes
        {
            selTrack = selClip = -1;                         // Suppr ne retire plus un bloc choisi avant
            emit trackPicked (t, e->modifiers() & Qt::ControlModifier, e->modifiers() & Qt::ShiftModifier);
            return;
        }
        if (e->button() == Qt::LeftButton)                   // V6l : ailleurs dans l'en-tete : on peut la deplacer
        {
            moveTrack = t;
            moveTo = t;
            moving = false;
            movePress = e->position();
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
            emit clipMenuRequested (t, onClip ? ci : -1, e->globalPosition().toPoint(), timeAt (e->position().x()));
        }
        else if (e->position().x() >= kHeader || trackCount() == 0)
            emit clipMenuRequested (-1, -1, e->globalPosition().toPoint(), 0);   // MA1 : sous les pistes
        return;
    }
    if (const int side = fadeHandleAt (e->position(), ct, ci); side >= 0 && e->button() == Qt::LeftButton)
    {   // V6f : tirer une poignee du haut = regler un fondu
        selTrack = ct;
        selClip = ci;
        double fi = 0, fo = 0;
        clipFades (ct, ci, fi, fo);
        fadeTrack = ct;
        fadeClip = ci;
        fadeSide = side;
        fadeInNow = fadeIn0 = fi;
        fadeOutNow = fadeOut0 = fo;
        update();
        return;
    }
    if (const int edge = trimEdgeAt (e->position(), ct, ci); edge >= 0)
    {   // V6e : tirer un bord = rogner le bloc (le fichier n'est pas touche)
        const Clip& c = st.multi[ct].clips[ci];
        selTrack = ct;
        selClip = ci;
        trimTrack = ct;
        trimClip = ci;
        trimEdge = edge;
        trimStart = trimStart0 = c.start;
        trimIn = trimIn0 = c.fileIn;
        trimKeep = trimShown0 = std::max (kMinKeep, c.shown());
        update();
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
    emit trackPicked (-1, false, false);                     // MA1 : a cote : plus aucune piste choisie
    update();
}

void MultiView::mouseMoveEvent (QMouseEvent* e)
{
    if (moveTrack >= 0)                                      // V6l : piste qu'on deplace
    {
        if (! moving && std::abs (e->position().y() - movePress.y()) > 4)
            moving = true;
        if (moving)
        {
            moveTo = moveTargetAt (e->position().y());
            setCursor (Qt::ClosedHandCursor);
            update();
        }
        return;
    }
    if (resizeTrack < 0 && dragTrack < 0 && trimTrack < 0 && fadeTrack < 0)   // survol : montrer qu'on peut tirer
    {
        int t = -1, i = -1;
        // V6l : main ouverte sur l'en-tete (hors boutons et fader) : la piste peut se deplacer
        bool grab = false;
        if (const int ht = trackAt (e->position().y()); ht >= 0 && e->position().x() < kHeader)
        {
            grab = ! faderRect (ht).adjusted (-4, -5, 4, 5).contains (e->position())
                   && ! panRect (ht).adjusted (-2, -2, 2, 2).contains (e->position());   // lot 3
            for (int k = 0; k < 4 && grab; ++k)
                grab = ! buttonRect (ht, k).contains (e->position());
        }
        if (e->position().y() < kRuler && e->position().x() >= kHeader && sceneBand)   // MA2
            if (const SceneBand band = sceneBand(); band.active && band.end >= 0 && audio::endFlag (xOf (band.end), 0, kRuler).adjusted (-3, 0, 2, 0).contains (e->position()))
            {
                setCursor (Qt::SizeHorCursor);
                return;
            }
        setCursor (resizeBandAt (e->position()) >= 0 ? Qt::SizeVerCursor
                   : fadeHandleAt (e->position(), t, i) >= 0 || trimEdgeAt (e->position(), t, i) >= 0
                     ? Qt::SizeHorCursor : grab ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }
    if (endHeld)                                             // MA2 : END : jamais avant la fin des scenes ; colle a la fin de l'audio
    {
        const SceneBand band = sceneBand();
        const double at = timeAt (e->position().x()), low = scenesEnd (band, barSeconds() / 16.0);
        endAtSound = band.sound > low && std::abs (xOf (band.sound) - e->position().x()) < 8;
        endNow = std::max (low, endAtSound ? band.sound : e->modifiers() & Qt::ControlModifier ? at : snapped (at));
        update();
        return;
    }
    if (volumeTrack >= 0)                                    // V6g : fader tire
    {
        setVolumeAt (volumeTrack, e->position().x());
        return;
    }
    if (panTrack >= 0)                                       // lot 3 : bouton de pan tire
    {
        setPanBy (panTrack, e->position().y() - panPressY);
        return;
    }
    if (fadeTrack >= 0)                                      // V6f : fondu en cours de reglage
    {
        const Clip& c = st.multi[fadeTrack].clips[fadeClip];
        const double len = std::max (kMinKeep, c.shown());
        const double at = timeAt (e->position().x());
        if (fadeSide == 0)
            fadeInNow = std::clamp (at - c.start, 0.0, len - fadeOut0);
        else
            fadeOutNow = std::clamp (c.start + len - at, 0.0, len - fadeIn0);
        update();
        return;
    }
    if (trimTrack >= 0)                                      // V6e : rognage en cours
    {
        const Clip& c = st.multi[trimTrack].clips[trimClip];
        const double at = snapped (timeAt (e->position().x()));
        const double fileLeft = c.length > 0 ? c.length : 1e9;   // duree inconnue : pas de limite
        if (trimEdge == 1)                                   // bord droit : la fin bouge
            trimKeep = std::clamp (at - trimStart0, kMinKeep, std::max (kMinKeep, fileLeft - trimIn0));
        else
        {   // bord gauche : la fin reste en place, l'entree dans le fichier suit le debut
            const double end = trimIn0 + trimShown0;         // fin, dans le fichier
            double in = trimIn0 + (at - trimStart0);
            in = std::clamp (in, std::max (0.0, trimIn0 - trimStart0), end - kMinKeep);
            trimIn = in;
            trimStart = trimStart0 + (in - trimIn0);
            trimKeep = end - in;
        }
        update();
        return;
    }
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

int MultiView::moveTargetAt (double y) const
{
    const int n = trackCount();
    if (n == 0) return -1;
    if (y < kTop) return 0;
    const int t = trackAt (y);
    return t >= 0 ? t : n - 1;                               // sous la derniere : a la fin
}

void MultiView::mouseReleaseEvent (QMouseEvent* e)
{
    if (endHeld)                                             // MA2
    {
        endHeld = false;
        if (std::abs (e->position().x() - pressPos.x()) > 2)
            emit songEndMoved (endNow, endAtSound);
        update();
        return;
    }
    if (moveTrack >= 0)                                      // V6l : piste lachee a sa nouvelle place
    {
        const int from = moveTrack, to = moveTo;
        const bool wasMoving = moving;
        moveTrack = moveTo = -1;
        moving = false;
        setCursor (Qt::ArrowCursor);
        update();
        if (wasMoving && to >= 0 && to != from)
        {
            emit trackMoved (from, to);
            emit changed();
        }
        else if (! wasMoving)                                // MA1 : simple clic : cette piste seule
        {
            selTrack = selClip = -1;
            emit trackPicked (from, false, false);
        }
        return;
    }
    if (panTrack >= 0)                                       // lot 3 : bouton de pan relache
    {
        const int t = panTrack;
        panTrack = -1;
        update (headerRect (t).toAlignedRect());
        emit trackPanChanged (t, true);
        emit changed();
        return;
    }
    if (volumeTrack >= 0)                                    // V6g : fader relache
    {
        const int t = volumeTrack;
        volumeTrack = -1;
        emit trackVolumeChanged (t, true);
        emit changed();
        return;
    }
    if (fadeTrack >= 0)                                      // V6f : fin du reglage d'un fondu
    {
        const int t = fadeTrack, i = fadeClip;
        const bool moved = std::abs (fadeInNow - fadeIn0) > 1e-9 || std::abs (fadeOutNow - fadeOut0) > 1e-9;
        fadeTrack = fadeClip = fadeSide = -1;
        if (moved)
        {
            emit clipFadesChanged (t, i, fadeInNow, fadeOutNow);
            emit changed();
        }
        update();
        return;
    }
    if (trimTrack >= 0)                                      // V6e : fin du rognage
    {
        const int t = trimTrack, i = trimClip;
        const bool moved = std::abs (trimStart - trimStart0) > 1e-9 || std::abs (trimIn - trimIn0) > 1e-9
                        || std::abs (trimKeep - trimShown0) > 1e-9;
        trimTrack = trimClip = trimEdge = -1;
        if (moved)
        {
            emit clipTrimmed (t, i, trimStart, trimIn, trimKeep);
            emit changed();
        }
        update();
        return;
    }
    if (resizeTrack >= 0)
    {
        resizeTrack = -1;
        updateScrollBar();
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
    // Sur Mac, Shift + molette arrive souvent comme un defilement horizontal : on prend l'axe qui bouge
    const QPoint d = e->angleDelta();
    const double steps = (d.y() != 0 ? d.y() : d.x()) / 120.0;
    if (steps == 0)
        return;
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
    {   // V6g : Cmd + molette sur un fader : volume, cran par cran
        const int t = trackAt (e->position().y());
        if (t >= 0 && ! faderRect (t).isEmpty() && faderRect (t).adjusted (-4, -6, 4, 6).contains (e->position()))
        {
            const int v = std::clamp (st.multi[t].volume + (steps > 0 ? 1 : -1) * std::max (1, (int) std::abs (steps)), 0, 127);
            if (v != st.multi[t].volume)
            {
                emit mixStarting (t);
                st.multi[t].volume = v;
                update (headerRect (t).toAlignedRect());
                emit trackVolumeChanged (t, true);
                emit changed();
            }
            return;
        }
    }
    if (e->modifiers() & Qt::ShiftModifier)
    {   // V6e : Shift + molette = monter / descendre dans les pistes
        scrollY -= steps * 40.0;
        updateScrollBar();
        update();
        return;
    }
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
    {   // Cmd + molette : zoom, en gardant sous la souris le moment qu'on regarde
        const double under = timeAt (e->position().x());
        setZoom (pxPerSecond * std::pow (1.2, steps));
        scrollSeconds = std::max (0.0, under - (e->position().x() - kHeader) / pxPerSecond);
    }
    else
        scrollSeconds = std::max (0.0, scrollSeconds - steps * 2.0);
    updateScrollBar();                                       // V6f : la barre horizontale suit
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

void MultiView::dragEnterEvent (QDragEnterEvent* e)
{
    if (! e->mimeData()->hasUrls())                  // V6k : aussi dans un Multi sans piste
        return;
    for (const QUrl& u : e->mimeData()->urls())
        if (audio::isFile (u.toLocalFile()))
        {
            e->acceptProposedAction();
            return;
        }
}

void MultiView::dragMoveEvent (QDragMoveEvent* e)
{
    dropTrack = trackAt (e->position().y());
    dropTime = timeAt (e->position().x());
    // V6k : sur une piste, ou plus bas (de nouvelles pistes seront creees) ; pas sur la regle
    if (e->position().x() >= kHeader && e->position().y() >= kTop && e->position().y() < laneBottom())
        e->acceptProposedAction();
    else
        e->ignore();
    update();
}

void MultiView::dropEvent (QDropEvent* e)
{
    const int t = trackAt (e->position().y());
    dropTrack = -1;
    if (e->position().x() < kHeader || e->position().y() < kTop || e->position().y() >= laneBottom())
    {
        update();
        return;
    }
    double at = snapped (timeAt (e->position().x()));
    // V6k : par defaut, un fichier par piste, tous au meme endroit (pistes creees si besoin) ;
    // Option (Alt) sur une piste : comme avant, les fichiers l'un apres l'autre sur cette piste
    if (! (e->modifiers() & Qt::AltModifier) || t < 0)
    {
        QStringList files;
        for (const QUrl& u : e->mimeData()->urls())
            if (audio::isFile (u.toLocalFile()))
                files << u.toLocalFile();
        if (! files.isEmpty())
            emit filesDropped (t, files, at);
        e->acceptProposedAction();
        emit changed();
        update();
        return;
    }
    emit dropStarting();                                     // V6m : une annulation pour tout le depot
    for (const QUrl& u : e->mimeData()->urls())              // Option : l'un apres l'autre sur la piste
    {
        const QString path = u.toLocalFile();
        if (! audio::isFile (path))
            continue;
        emit clipDropped (t, path, at);
        at += barSeconds();                                  // place provisoire, corrigee a l'arrivee
    }
    e->acceptProposedAction();
    emit changed();
    update();
}

// V6h : bande des scenes ---------------------------------------------------------------
double MultiView::sceneBlockAt (double x, int& entry) const
{
    entry = -1;
    if (! sceneBand)
        return -1;
    const SceneBand band = sceneBand();
    const double rowSec = barSeconds() / 16.0;
    const double t = secondsOf (x);
    double rows = 0;
    for (int i = 0; i < (int) band.blocks.size(); ++i)
    {
        const double a = rows * rowSec, b = (rows + band.blocks[(size_t) i].rows) * rowSec;
        if (t >= a && t < b)
        {
            entry = i;
            return a;
        }
        rows += band.blocks[(size_t) i].rows;
    }
    return -1;
}

void MultiView::drawSceneBand (QPainter& g) const
{
    const QRectF all (0, kRuler, (double) width(), kBand);
    g.fillRect (all, QColor (22, 22, 27));
    g.setPen (kLine);
    g.drawLine (QPointF (0, kTop), QPointF ((double) width(), kTop));
    g.drawLine (QPointF (kHeader, kRuler), QPointF (kHeader, kTop));
    const SceneBand band = sceneBand ? sceneBand() : SceneBand();
    QFont f = g.font();
    f.setPixelSize (10);
    g.setFont (f);
    g.setPen (band.active ? QColor (200, 200, 210) : QColor (110, 110, 120));
    g.drawText (QRectF (8, kRuler, kHeader - 12, kBand), Qt::AlignVCenter | Qt::AlignLeft,
                band.blocks.empty() ? tr ("Song: empty") : band.active ? tr ("Song") : tr ("Song (off)"));
    if (band.blocks.empty())
        return;
    g.save();
    g.setClipRect (QRectF (kHeader, kRuler, width() - kHeader, kBand));
    const double rowSec = barSeconds() / 16.0;
    const int playing = band.active && songEntryNow ? songEntryNow() : -1;
    double rows = 0;
    std::vector<double> starts;                              // debut de chaque bloc (lignes), et la fin
    for (int i = 0; i < (int) band.blocks.size(); ++i)
    {
        const SceneBlock& b = band.blocks[(size_t) i];
        starts.push_back (rows);
        const double x0 = xOf (rows * rowSec), x1 = xOf ((rows + b.rows) * rowSec);
        rows += b.rows;
        if (x1 < kHeader || x0 > width())
            continue;
        QColor c = b.used ? b.color : QColor (70, 70, 78);
        if (! band.active)                                   // Song eteinte : la bande est grise
        {
            const int grey = qGray (c.rgb());
            c = QColor (40 + grey / 4, 40 + grey / 4, 46 + grey / 4);
        }
        const QRectF r (x0 + 1, kRuler + 3, std::max (1.0, x1 - x0 - 2), kBand - 6);
        g.setPen (i == playing ? QPen (QColor (255, 255, 255), 1.5) : QPen (c.darker (140), 1));
        g.setBrush (i == playing ? c.lighter (125) : c);
        g.drawRoundedRect (r, 3, 3);
        if (r.width() > 18)
        {
            g.setPen (! band.active ? QColor (150, 150, 160) : qGray (c.rgb()) > 140 ? QColor (15, 15, 18) : QColor (235, 238, 245));
            g.drawText (r.adjusted (5, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        g.fontMetrics().elidedText (b.name, Qt::ElideRight, (int) r.width() - 8));
        }
    }
    starts.push_back (rows);
    if (const double to = endHeld ? endNow : band.end; band.active && to > rows * rowSec + 1e-3)   // MA2 : l'audio seul, jusqu'a END
    {
        const QRectF r (xOf (rows * rowSec) + 1, kRuler + 3, std::max (1.0, (to - rows * rowSec) * pxPerSecond - 3), kBand - 6);
        g.setPen (QPen (QColor (255, 133, 51), 1, Qt::DashLine));
        g.setBrush (Qt::NoBrush);
        g.drawRoundedRect (r, 3, 3);
        g.setPen (QColor (255, 176, 102));
        if (r.width() > 30)
            g.drawText (r.adjusted (5, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (tr ("audio only"), Qt::ElideRight, (int) r.width() - 8));
    }
    // Zone de boucle de la Song : un voile orange pale (plus marque si Loop est allume)
    int la = band.loopFrom, lb = band.loopTo;
    if ((la < 0 || lb < la) && band.loop)
    {
        la = 0;
        lb = (int) band.blocks.size() - 1;
    }
    if (band.active && la >= 0 && lb >= la && lb < (int) band.blocks.size())   // Song eteinte : pas de voile
    {
        const double x0 = xOf (starts[(size_t) la] * rowSec), last = endHeld ? endNow : band.end;
        const double x1 = xOf (lb + 1 == (int) band.blocks.size() ? std::max (rows * rowSec, last) : starts[(size_t) lb + 1] * rowSec);   // MA2a : jusqu'a END
        g.fillRect (QRectF (x0, kRuler + 1, x1 - x0, kBand - 2), QColor (245, 201, 160, band.loop ? 55 : 22));
        g.fillRect (QRectF (x0, kRuler + 1, x1 - x0, 2), QColor (245, 201, 160, band.loop ? 200 : 90));
    }
    g.restore();
}
