// Vue Song (morceau) : voir song_view.h
#include "song_view.h"
#include "audio_blocks.h"
#include "pattern_bar.h"

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHelpEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <map>
#include <cmath>

using namespace session;

namespace {
QString shortPattern (int g, int index)              // AP1
{
    return groupName (g) + QString ("P%1").arg (index + 1);
}

int sceneFromMime (const QMimeData* m)
{
    return m && m->hasFormat ("application/x-fuzzy-scene") ? m->data ("application/x-fuzzy-scene").toInt() : -1;
}
}

SongView::SongView (const seq::Sequencer& seqr, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (seqr), state (st)
{
    setMouseTracking (true);
    setAcceptDrops (true);                           // scenes glissees (liste, vue Scenes)
    setFocusPolicy (Qt::NoFocus);
    setMinimumHeight (kRulerH + songH() + 3 * laneH);
    meterTimer.setInterval (50);                     // F1 : les vumetres redescendent
    connect (&meterTimer, &QTimer::timeout, this, [this]
    {
        if (! meters.fall())
            meterTimer.stop();
        if (audioShown() && audioSplit())
            update (audioHeadRect (0).united (audioHeadRect ((int) state.multi.size() - 1)).toRect());
    });
    headTimer.setInterval (40);                      // F2 : la tete de l'audio avance en continu
    connect (&headTimer, &QTimer::timeout, this, [this] { refreshAudioHead(); });
    headTimer.start();
}

QList<int> SongView::chosenList() const
{
    QList<int> out = chosen.values();
    const int n = (int) sequencer.song().size();
    out.erase (std::remove_if (out.begin(), out.end(), [n] (int i) { return i < 0 || i >= n; }), out.end());
    if (out.isEmpty() && selected >= 0 && selected < n)
        out << selected;
    std::sort (out.begin(), out.end());
    return out;
}

void SongView::selectOnly (int entry)
{
    selected = entry;
    chosen = { entry };
    audioTrack = audioClip = -1;                     // S2a : un seul choix a la fois
    update();
}

void SongView::zoomV (int dir)
{
    laneH = std::clamp (laneH + (dir > 0 ? 4 : -4), 16, 64);
    update();
}

void SongView::leaveEvent (QEvent*)
{
    hoverLane = hoverEdge = hoverLen = -1;
    update();
}

// S2b : zoomer garde l'endroit qu'on regarde : la souris (molette), sinon le bloc audio choisi, le curseur, ou le bord gauche
void SongView::setBarPx (double px, double anchorX)
{
    px = std::clamp (px, kBarMin, kBarMax);
    const auto seen = [this] (double x) { return x >= labelW && x <= width(); };
    if (anchorX < labelW)
    {
        const double clip = audioPicked() ? xOfSec (state.multi[audioTrack].clips[audioClip].start) : -1, cursor = xOfRow (sequencer.songCursorRow());
        anchorX = seen (clip) ? clip : seen (cursor) ? cursor : labelW + 4;
    }
    const double row = rowOfX (anchorX);
    barPx = px;
    scrollPx = std::max (0.0, row / seq::kRowsPerBar * barPx - (anchorX - labelW - 4));
    update();
}

void SongView::zoom (int dir, double anchorX)
{
    if (columns)
        colPx = std::clamp ((int) std::lround (colPx * (dir > 0 ? 1.15 : 0.87)), kColMin, kColMax);
    else
        setBarPx (barPx * (dir > 0 ? 1.25 : 0.8), anchorX);
    update();
    emit zoomChanged();
}

QString SongView::timeOf (int rows) const
{
    const double tempo = bpm ? std::max (1.0, bpm()) : 120.0;
    const int secs = (int) std::lround (rows / 4.0 * 60.0 / tempo);   // 4 lignes = 1 temps
    return QString ("%1:%2").arg (secs / 60).arg (secs % 60, 2, 10, QChar ('0'));
}

std::vector<int> SongView::startRows() const
{
    // Pendant qu'on tire le bord d'un bloc : sa nouvelle longueur, les suivants se decalent
    std::vector<int> rows { 0 };
    const auto song = sequencer.song();
    for (int i = 0; i < (int) song.size(); ++i)
        rows.push_back (rows.back() + (drag == Drag::Resize && i == pressEntry
                                           ? std::max (1, (int) std::lround (resizeBars * seq::kRowsPerBar))
                                           : sequencer.entryRows (song[(size_t) i])));
    return rows;
}

seq::SongBars SongView::bars() const
{
    seq::SongBars b = sequencer.songBars();
    b.rows = startRows();
    b.meters.resize (b.rows.size() - 1, seq::kMeter44);
    return b;
}

int SongView::entryAtX (double x) const
{
    const auto e = edges();
    const int n = (int) e.size() - 1;
    for (int k = 0; k < n; ++k)
        if (x < e[(size_t) k + 1])
            return k;
    return n - 1;
}

void SongView::followPlayhead()
{
    if (! follow || ! (isPlaying && isPlaying()) || ! sequencer.songMode())
        return;
    int e = -1, r = 0;
    sequencer.songPosition (e, r);
    if (columns)                                     // C5 : la colonne qui joue est entiere dans la vue
    {
        reveal (e);
        return;
    }
    const auto rows = startRows();
    if (e < 0 || e >= (int) rows.size() || (e == (int) rows.size() - 1 && sequencer.songTail() == 0))   // MA2 : aussi jusqu'a END
        return;
    const double x = xOfRow (rows[(size_t) e] + r);
    if (x > width() - 60 || x < labelW + 4)         // hors de vue : la page suit
    {
        scrollPx = std::max (0.0, scrollPx + x - (labelW + 40));
        update();
    }
}

std::vector<int> SongView::lanes() const
{
    // Les groupes qui jouent dans le morceau, et le groupe choisi (pour y mettre un pattern) ; A-H tous si on montre les vides
    std::vector<int> out;
    const auto song = sequencer.song();
    for (int g = 0; g < kGroups; ++g)
    {
        bool show = g < 8;
        if (! showEmpty && ! song.empty())           // C5 : groupes vides caches, sauf le groupe choisi ; S1 (1a) : la timeline aussi
            show = g == state.group;
        if (show || groupUsed (g))
            out.push_back (g);
    }
    return out;
}

QRectF SongView::muteBox (int lane, bool solo) const
{
    const double y = lanesTop() + lane * laneH;
    if (columns)                                     // C5 : plus grands
        return QRectF (solo ? 30 : 4, y + (laneH - std::min (24, laneH - 2)) / 2.0, 23, std::min (24, laneH - 2));
    return QRectF (solo ? 26 : 4, y + (laneH - 16) / 2.0, 19, 16);   // a gauche, comme la colonne des groupes
}

QRectF SongView::entryRect (int i) const
{
    const auto e = edges();
    if (i < 0 || i + 1 >= (int) e.size())
        return {};
    const double x0 = e[(size_t) i], x1 = e[(size_t) i + 1];
    return QRectF (x0 + 1, kRulerH + 3, std::max (6.0, x1 - x0 - 2), songH() - 6);
}

int SongView::entryAt (const QPointF& p) const
{
    const auto e = edges();
    for (int i = 0; i + 1 < (int) e.size(); ++i)
        if (p.x() >= e[(size_t) i] && p.x() <= std::max (e[(size_t) i] + 8, e[(size_t) i + 1]) && p.y() >= kRulerH)
            return i;
    return -1;
}

int SongView::insertIndexAt (double x) const
{
    const auto e = edges();
    const int n = (int) e.size() - 1;
    for (int i = 0; i < n; ++i)                      // avant le milieu d'un bloc : avant lui
        if (x < (e[(size_t) i] + e[(size_t) i + 1]) / 2)
            return i;
    return n;
}

void SongView::scrollFromOverview (double x)
{
    // L'apercu montre tout le morceau : on y centre la partie visible
    const auto e = edges();
    const double totalPx = std::max (1.0, e.back() - e.front());
    const QRectF ov = overview();
    const double visible = width() - labelW - 8;
    const double target = (x - ov.left()) / ov.width() * std::max (totalPx, visible) - visible / 2;
    scrollPx = std::clamp (target, 0.0, std::max (0.0, totalPx - visible / 2));
    update();
}

// ------------------------------------------------------------ F2 : la partie fixe en haut

double SongView::stuck() const
{
    const auto* view = parentWidget();
    return view && y() < 0 && view->height() > headHeight() + 40 ? -y() : 0;   // vue trop basse : tout defile, comme avant
}

QPointF SongView::unstuck (const QPointF& p) const
{
    const double down = stuck();
    return down > 0 && ! pressedBelow && p.y() >= down && p.y() < down + headHeight() ? QPointF (p.x(), p.y() - down) : p;
}

bool SongView::event (QEvent* e)
{
    // F2 : un point de la partie fixe est ramene a sa vraie place ; tout le reste de la vue l'ignore
    switch (e->type())
    {
        case QEvent::MouseButtonPress:
            if (static_cast<QMouseEvent*> (e)->button() == Qt::LeftButton)
                pressedBelow = false;                // reste d'un geste interrompu
            [[fallthrough]];
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        {
            auto* m = static_cast<QMouseEvent*> (e);
            const QPointF at = unstuck (m->position());
            const bool below = at == m->position();
            QMouseEvent moved (m->type(), at, m->scenePosition(), m->globalPosition(), m->button(), m->buttons(), m->modifiers(), m->pointingDevice());
            const bool done = QWidget::event (&moved);
            if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick)
                pressedBelow = below && stuck() > 0 && m->button() == Qt::LeftButton;
            else if (e->type() == QEvent::MouseButtonRelease)
                pressedBelow = false;
            e->setAccepted (moved.isAccepted());
            return done;
        }
        case QEvent::ContextMenu:
        {
            auto* c = static_cast<QContextMenuEvent*> (e);
            QContextMenuEvent moved (c->reason(), unstuck (c->pos()).toPoint(), c->globalPos(), c->modifiers());
            const bool done = QWidget::event (&moved);
            e->setAccepted (moved.isAccepted());
            return done;
        }
        case QEvent::DragMove:
        case QEvent::Drop:
            if (auto* d = static_cast<QDropEvent*> (e); unstuck (d->position()) != d->position())
            {
                const QPointF at = unstuck (d->position());
                const auto pass = [&] (QDropEvent& moved)
                {
                    moved.setDropAction (d->dropAction());
                    moved.setAccepted (d->isAccepted());
                    const bool done = QWidget::event (&moved);
                    d->setDropAction (moved.dropAction());
                    d->setAccepted (moved.isAccepted());
                    return done;
                };
                if (e->type() == QEvent::Drop)
                {
                    QDropEvent moved (at, d->possibleActions(), d->mimeData(), d->buttons(), d->modifiers());
                    return pass (moved);
                }
                QDragMoveEvent moved (at.toPoint(), d->possibleActions(), d->mimeData(), d->buttons(), d->modifiers());
                return pass (moved);
            }
            break;
        case QEvent::Move:                           // on a defile : la partie fixe est a redessiner
            update();
            break;
        default: break;
    }
    if (e->type() == QEvent::ToolTip)                // infobulle : scene, debut, longueur, repetitions
    {
        auto* h = static_cast<QHelpEvent*> (e);
        const QPoint at = unstuck (h->pos()).toPoint();   // F2
        if (inAudio (at))                            // S2a
        {
            const QString tip = audioTip (at);
            tip.isEmpty() ? QToolTip::hideText() : QToolTip::showText (h->globalPos(), tip, this);
            return true;
        }
        const int i = entryAt (at);
        const auto song = sequencer.song();
        if (i >= 0 && at.y() < kRulerH + songH())
        {
            const auto rows = startRows();
            const seq::SongEntry& en = song[(size_t) i];
            const seq::Scene sc = sequencer.scene (en.scene);
            const int len = rows[(size_t) i + 1] - rows[(size_t) i];
            const auto grid = bars();                // Song 3
            QToolTip::showText (h->globalPos(),
                QString ("<b>Block %1: S%2 %3</b><br>Starts bar %4 (%5)<br>Length %6 bars (%7)<br>%8")
                    .arg (i + 1).arg (en.scene + 1).arg (QString::fromStdString (sc.name).toHtmlEscaped())
                    .arg (grid.plain ? rows[(size_t) i] / double (seq::kRowsPerBar) + 1 : grid.at (rows[(size_t) i]).bar + 1.0).arg (timeOf (rows[(size_t) i]))
                    .arg (grid.plain ? len / double (seq::kRowsPerBar) : seq::round2 (grid.length (i))).arg (timeOf (len))
                    .arg (en.bars > 0 ? QString ("Fixed length") : QString ("Repeats x%1").arg (en.repeats))
                    + (grid.plain ? QString() : tr ("<br>Signature %1").arg (seq::kMeters[(size_t) grid.meters[(size_t) i]].name))
                    + (columns ? tr ("<br>Click the length to change it. Drag the right edge: column width (display only).") : QString()), this);
        }
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event (e);
}

void SongView::paintEvent (QPaintEvent* e)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    dirty = e->rect();
    headOnly = false;
    if (! columns && audioShown() && audioSplit() && ! e->rect().isEmpty()   // F1 : les vumetres seuls
        && e->rect().right() < labelW - 2 && e->rect().top() >= kRulerH + songH() + kAudioHead && e->rect().bottom() <= lanesTop())
        paintAudioLabels (p);
    else
        paintAll (p);
    if (const double down = stuck(); down > 0 && e->rect().top() < down + headHeight() + 3)   // F2 : la partie fixe, par-dessus
    {
        p.save();
        p.translate (0, down);
        p.fillRect (QRectF (0, headHeight(), width(), 3), QColor (0, 0, 0, 130));   // une ombre : le reste passe dessous
        p.setClipRect (QRectF (0, 0, width(), headHeight()));
        headOnly = true;
        dirty = QRectF (0, 0, width(), headHeight());
        paintAll (p);
        headOnly = false;
        p.restore();
    }
}

void SongView::paintAll (QPainter& p)
{
    p.fillRect (rect(), QColor (14, 14, 18));
    QFont f = font();
    f.setPixelSize (11);
    p.setFont (f);
    if (banner && ! headOnly)
        banner->update();
    if (columns)                                     // C5
    {
        paintColumns (p);
        return;
    }
    const auto song = sequencer.song();
    const auto rows = startRows();
    const auto groups = headOnly ? std::vector<int>() : lanes();   // F2
    const int totalRows = rows.back();
    const double laneTop = lanesTop();

    paintOverview (p, rows);

    // Regle des mesures (un numero toutes les n mesures si elles sont etroites, + le temps)
    p.fillRect (QRectF (0, kTop, width(), kRulerH - kTop), QColor (24, 24, 30));
    {
        int la = -1, lb = -1;                        // zone de boucle : orange pale
        sequencer.songLoopRange (la, lb);
        if (drag == Drag::Region)
        {
            la = std::min (regionA, regionB);
            lb = std::max (regionA, regionB);
        }
        if (la >= 0 && lb + 1 < (int) rows.size())
        {
            const double x0 = std::max<double> (labelW, xOfRow (rows[(size_t) la])), x1 = zoneEndX (lb);   // MA2a
            p.fillRect (QRectF (x0, kTop + 2, x1 - x0, kRulerH - kTop - 4), QColor (245, 201, 160, sequencer.songLoop() ? 150 : 70));
            p.fillRect (QRectF (x0, kRulerH, x1 - x0, height() - kRulerH), QColor (245, 201, 160, 18));
        }
    }
    const int every = barPx >= 40 ? 1 : barPx >= 20 ? 2 : 4;
    const bool showTime = barPx * every >= 64;
    // Song 3 : les mesures de chaque bloc ; tout en 4/4 : comme avant (un numero toutes les 1, 2 ou 4 mesures)
    const auto grid = bars();
    int lastRow = totalRows;                         // S2a : l'audio peut aller plus loin que les scenes
    if (audioShown())
        for (const auto& t : state.multi)
            for (const auto& c : t.clips)
                lastRow = std::max (lastRow, (int) std::ceil ((c.start + c.shown()) / rowSeconds()));
    lastRow = std::max (lastRow, totalRows + sequencer.songTail());   // MA2
    const std::vector<int> lines = grid.lines (std::max (8, (int) std::ceil (lastRow / double (seq::kRowsPerBar)) + 4) * seq::kRowsPerBar);
    paintBeats (p, grid);                            // S2b
    double freeX = -1e9;                             // autres signatures : un numero s'il y a la place
    for (int b = 0; b < (int) lines.size(); ++b)
    {
        const double x = xOfRow (lines[(size_t) b]);
        if (x < labelW || x > width())
            continue;
        p.setPen (QColor (44, 44, 54));
        p.drawLine (QPointF (x, kRulerH), QPointF (x, height()));
        const double room = b + every < (int) lines.size() ? xOfRow (lines[(size_t) (b + every)]) - x : barPx * every;
        if (grid.plain ? b % every == 0 : x >= freeX)
        {
            const bool withTime = grid.plain ? showTime : room >= 64;
            freeX = x + (withTime ? 60 : 30);
            p.setPen (QColor (225, 225, 232));
            p.drawText (QRectF (x + 3, kTop, 30, kRulerH - kTop), Qt::AlignVCenter | Qt::AlignLeft, QString::number (b + 1));
            if (withTime)
            {
                p.setPen (QColor (130, 130, 142));
                p.drawText (QRectF (x + 22, kTop, 50, kRulerH - kTop), Qt::AlignVCenter | Qt::AlignLeft, timeOf (lines[(size_t) b]));
            }
        }
    }
    if (! song.empty())                              // depart de la lecture (choisi par la regle)
    {
        const double x = xOfRow (std::min (sequencer.songCursorRow(), rows.back() + sequencer.songTail()));   // le curseur (libre)
        if (x >= labelW)
        {
            p.setPen (Qt::NoPen);
            p.setBrush (QColor (252, 140, 40));
            p.drawPolygon (QPolygonF ({ QPointF (x, kRulerH - 2), QPointF (x - 6, kRulerH - 12), QPointF (x + 6, kRulerH - 12) }));
            p.setPen (QPen (QColor (252, 140, 40, 150), 1, Qt::DashLine));   // le curseur, sur toute la hauteur
            p.drawLine (QPointF (x, kRulerH), QPointF (x, height()));
        }
    }

    paintLabels (p, groups);
    p.setFont (f);
    p.save();
    p.setClipRect (QRectF (labelW, kRulerH, width() - labelW, height() - kRulerH), Qt::IntersectClip);

    // Pendant un glisser de blocs : ils s'ecartent pour montrer ou ils vont tomber
    std::vector<double> shift (song.size() + 1, 0.0);
    double gapPx = 0;
    const QList<int> moving = drag == Drag::Move ? chosenList() : QList<int>();
    if (drag == Drag::Move && dropIndex >= 0)
    {
        for (int i : moving)
            gapPx += (rows[(size_t) i + 1] - rows[(size_t) i]) / double (seq::kRowsPerBar) * barPx;
        for (int i = 0; i < (int) song.size(); ++i)
        {
            double removed = 0;
            if (! copyDrag)
                for (int m : moving)
                    if (m < i)
                        removed += (rows[(size_t) m + 1] - rows[(size_t) m]) / double (seq::kRowsPerBar) * barPx;
            shift[(size_t) i] = (i >= dropIndex ? gapPx : 0) - removed;
        }
    }

    // Ligne SONG : un bloc par entree
    int playEntry = -1, playRow = 0;
    const bool playing = isPlaying && isPlaying() && sequencer.songMode();
    if (playing)
        sequencer.songPosition (playEntry, playRow);
    auto drawBlock = [&] (int i, QRectF r, bool ghost)
    {
        const auto& e = song[(size_t) i];
        const seq::Scene sc = sequencer.scene (e.scene);
        QColor c = sc.used ? seq::sceneColor (e.scene, sc.color) : QColor (70, 70, 78);
        const bool now = playing && i == playEntry;
        const bool picked = chosen.contains (i) || i == selected;
        p.setOpacity (ghost ? 0.6 : 1.0);
        p.setPen (picked ? QPen (Qt::white, 2) : QPen (c.darker (160), 1));
        p.setBrush (now ? c : c.darker (170));
        p.drawRoundedRect (r, 5, 5);
        p.setPen (now ? QColor (15, 15, 18) : QColor (240, 240, 245));
        const QString name = PatternBar::sceneLabel (sequencer, e.scene);   // RC4b2d : Names Only
        QString len = e.bars > 0 ? QString ("%1 bars").arg (e.bars) : QString::fromUtf8 ("×%1").arg (e.repeats);
        if (! grid.plain)                            // Song 3 : longueur en mesures du bloc, et sa signature
            len = (e.bars > 0 ? barsText (rows[(size_t) i + 1] - rows[(size_t) i], grid.meters[(size_t) i]) : len)
                  + QString::fromUtf8 (" · ") + seq::kMeters[(size_t) grid.meters[(size_t) i]].name;
        p.drawText (r.adjusted (6, 2, -4, -r.height() / 2), Qt::AlignLeft | Qt::AlignVCenter,
                    p.fontMetrics().elidedText (sc.used ? name : name + tr (" (empty)"), Qt::ElideRight, (int) r.width() - 10));
        p.drawText (r.adjusted (6, r.height() / 2, -4, -2), Qt::AlignLeft | Qt::AlignVCenter,
                    p.fontMetrics().elidedText (len, Qt::ElideRight, (int) r.width() - 10));
        p.setOpacity (1.0);
    };
    for (int i = 0; i < (int) song.size(); ++i)
    {
        if (drag == Drag::Move && dropIndex >= 0 && ! copyDrag && moving.contains (i))
            continue;                                // deplaces : dessines dans l'ecart
        drawBlock (i, entryRect (i).translated (shift[(size_t) i], 0), false);
    }
    if (drag == Drag::Move && dropIndex >= 0)        // les blocs deplaces, dans l'ecart
    {
        double x = xOfRow (rows[(size_t) std::min (dropIndex, (int) song.size())]) + shift[(size_t) std::min (dropIndex, (int) song.size())] - gapPx;
        if (dropIndex >= (int) song.size())
        {
            double removed = 0;
            if (! copyDrag)
                for (int m : moving)
                    removed += (rows[(size_t) m + 1] - rows[(size_t) m]) / double (seq::kRowsPerBar) * barPx;
            x = xOfRow (rows.back()) - removed;
        }
        for (int i : moving)
        {
            const double w = (rows[(size_t) i + 1] - rows[(size_t) i]) / double (seq::kRowsPerBar) * barPx;
            drawBlock (i, QRectF (x + 1, kRulerH + 3, std::max (6.0, w - 2), songH() - 6), true);
            x += w;
        }
    }

    if (! headOnly)
        paintAudio (p);                              // S2a
    p.setFont (f);

    // Une ligne par groupe : le pattern de chaque bloc, repete sur sa longueur
    std::map<std::pair<int, int>, std::vector<seq::Tick>> ticks;   // S2b : les notes de chaque pattern, lues une fois par dessin
    const bool showTicks = showNotes && barPx >= 48;              // plus petit : elles se toucheraient
    for (size_t k = 0; k < groups.size(); ++k)
    {
        const int g = groups[k];
        const double y = laneTop + k * laneH;
        if (y > dirty.bottom() || y + laneH < dirty.top())   // F2 : pas a redessiner
            continue;
        if (g == hoverLane)                          // groupe sous la souris : ligne eclaircie
            p.fillRect (QRectF (labelW, y, width() - labelW, laneH), QColor (255, 255, 255, 30));
        p.setPen (QColor (30, 30, 36));
        p.drawLine (QPointF (labelW, y + laneH), QPointF (width(), y + laneH));
        if (drag == Drag::Move)
            p.setOpacity (0.35);                     // pendant un glisser : les lignes s'effacent
        for (int i = 0; i < (int) song.size(); ++i)
        {
            const seq::Scene sc = sequencer.scene (song[(size_t) i].scene);
            if (! sc.used)
                continue;
            const int v = sc.pattern[(size_t) g];
            const int a = rows[(size_t) i], b = rows[(size_t) i + 1];
            if (v == seq::kFree)                     // libre : garde le pattern d'avant
            {
                p.setPen (QPen (groupColor (g).darker (200), 1, Qt::DotLine));
                p.setBrush (Qt::NoBrush);
                p.drawRect (QRectF (xOfRow (a) + 1, y + 4, xOfRow (b) - xOfRow (a) - 2, laneH - 8));
                continue;
            }
            if (v < 0)
                continue;                            // eteint : rien
            const int len = std::max (1, sequencer.patternShape (g, v).first);
            for (int s = a; s < b; s += len)         // une case par repetition du pattern
            {
                const double x0 = xOfRow (s), x1 = xOfRow (std::min (b, s + len));
                const QRectF r (x0 + 1, y + 3, std::max (2.0, x1 - x0 - 2), laneH - 6);
                // En lecture : le pattern qui joue (cette repetition) en vif avec un cadre blanc,
                // le reste du bloc en cours un peu moins, les autres blocs estompes
                const int at = a + playRow;
                const bool nowRep = playing && i == playEntry && at >= s && at < s + len;
                const bool nowBlock = playing && i == playEntry;
                p.setPen (nowRep ? QPen (Qt::white, 2) : QPen (Qt::NoPen));
                p.setBrush (nowRep ? groupColor (g) : groupColor (g).darker (playing ? (nowBlock ? 160 : 260)
                                                                                    : (s == a ? 140 : 200)));
                p.drawRoundedRect (r, 3, 3);
                if (showTicks && r.right() >= labelW && r.left() <= width())
                {
                    auto it = ticks.find ({ g, v });
                    if (it == ticks.end())
                        it = ticks.emplace (std::pair { g, v }, sequencer.patternTicks (g, v)).first;
                    paintTicks (p, r, s, std::min (b, s + len), it->second, QColor (255, 255, 255, nowRep ? 130 : 75));
                }
                if (s == a)
                {
                    QString label = QString::fromStdString (sequencer.patternName (g, v));
                    label = label.isEmpty() ? shortPattern (g, v) : PatternBar::namesOnly ? label : shortPattern (g, v) + " " + label;
                    p.setPen (QColor (240, 240, 245));
                    p.drawText (r.adjusted (4, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft,
                                p.fontMetrics().elidedText (label, Qt::ElideRight, (int) r.width() - 6));
                }
            }
        }
        p.setOpacity (1.0);
    }

    // Tete de lecture
    if (playing && playEntry >= 0 && (playEntry < (int) song.size() || (playEntry == (int) song.size() && sequencer.songTail() > 0)))   // MA2
    {
        const double x = xOfRow (rows[(size_t) playEntry] + playRow);
        p.setPen (QPen (QColor (252, 140, 40), 2));
        p.drawLine (QPointF (x, kTop), QPointF (x, height()));
    }
    // Une scene glissee depuis la liste : le trait d'insertion
    if (dropIndex >= 0 && drag != Drag::Move)
    {
        const double x = xOfRow (rows[(size_t) std::min (dropIndex, (int) rows.size() - 1)]);
        p.setPen (QPen (Qt::white, 3));
        p.drawLine (QPointF (x, kRulerH), QPointF (x, kRulerH + songH()));
    }
    p.restore();
    paintEnd (p);                                    // MA2
    paintGuide (p);                                  // S2a : aussi sur la regle
    if (headOnly)                                    // F2
        return;
    paintEmptyRow (p, (int) groups.size());
    // Hauteur : toutes les lignes de groupes (la fenetre defile verticalement)
    const int need = (int) lanesTop() + (int) groups.size() * laneH + (emptyGroups() > 0 ? kEmptyH : 0) + 4;
    if (minimumHeight() != need)
        QTimer::singleShot (0, this, [this, need] { if (! columns) setMinimumHeight (need); });
    if (song.empty())
    {
        p.setPen (QColor (130, 130, 140));
        p.drawText (QRectF (labelW + 10, kRulerH, width() - labelW - 20, songH() + (audioShown() ? 0 : 2 * laneH)), Qt::AlignCenter,
                    tr ("Empty song: drag a scene from the list on the left, or \"+ Scene\", or right-click here"));
    }
}

// ------------------------------------------------------------ MA2 : END, et la boucle de l'audio seul

bool SongView::zoneToEnd (int lb) const { return ! columns && lb + 1 == (int) sequencer.song().size() && sequencer.songTail() > 0; }

double SongView::zoneEndX (int lb) const
{
    if (zoneToEnd (lb) && songEnd)
        return xOfSec (drag == Drag::End ? endNow : songEnd());
    const auto rows = startRows();
    return xOfRow (rows[(size_t) std::clamp (lb + 1, 0, (int) rows.size() - 1)]);
}

QRectF SongView::endFlagRect() const
{
    const double at = ! columns && songEnd ? songEnd() : -1;
    return at < 0 || xOfSec (at) < labelW - 4 ? QRectF() : audio::endFlag (xOfSec (at), kTop, kRulerH - kTop);
}

void SongView::paintEnd (QPainter& p)
{
    const double at = drag == Drag::End ? endNow : songEnd ? songEnd() : -1, scenes = startRows().back() * rowSeconds();
    p.save();
    p.setClipRect (QRectF (labelW, kTop, width() - labelW, height() - kTop), Qt::IntersectClip);
    if (double from = 0, to = 0; audioLoop && audioLoop (from, to))
        audio::paintAudioLoop (p, xOfSec (from), xOfSec (to), kTop, kRulerH - kTop, lanesTop(), to - from, sequencer.songLoop());
    if (at >= 0)
    {
        if (at > scenes + 1e-3)
        {
            const QRectF r (xOfSec (scenes) + 1, kRulerH + 3, std::max (1.0, xOfSec (at) - xOfSec (scenes) - 3), songH() - 6);
            p.setPen (QPen (QColor (255, 133, 51), 1, Qt::DashLine));
            p.setBrush (QColor (14, 14, 18));
            p.drawRoundedRect (r, 5, 5);
            p.setPen (QColor (255, 176, 102));
            if (r.width() > 30)
                p.drawText (r.adjusted (6, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText (tr ("audio only"), Qt::ElideRight, (int) r.width() - 10));
        }
        audio::paintEnd (p, xOfSec (at), kTop, kRulerH - kTop, height(), at, drag == Drag::End);
    }
    p.restore();
}

void SongView::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    pressPos = e->position();
    if (pressPos.y() < kTop)                         // apercu : aller a cet endroit du morceau
    {
        drag = Drag::Overview;
        scrollFromOverview (pressPos.x());
        return;
    }
    if (onLabelEdge (pressPos))                      // 22/12 : largeur de la colonne des groupes
    {
        drag = Drag::Label;
        labelGrab = labelW - pressPos.x();
        return;
    }
    if (endFlagRect().adjusted (-3, 0, 2, 0).contains (pressPos))   // MA2
    {
        drag = Drag::End;
        endNow = songEnd();
        endAtSound = false;
        update();
        return;
    }
    if (pressPos.y() < kRulerH && pressPos.x() > labelW)   // regle : clic = jouer d'ici ; glisser = zone de boucle
    {
        if (sequencer.song().empty() || (pressPos.x() > xOfRow (bars().rows.back() + sequencer.songTail()) + 6 && audioShown() && audioAlone()))
        {                                            // F2 : hors du morceau : la tete de l'audio seul
            if (audioShown() && audioAlone())
                emit audioCursorAt (std::floor (std::max (0.0, rowOfX (pressPos.x()))) * rowSeconds());
            return;
        }
        int la = -1, lb = -1;                        // un bord de la zone : on le tire
        sequencer.songLoopRange (la, lb);
        const auto rows = startRows();
        edge = Edge::None;
        if (la >= 0 && lb + 1 < (int) rows.size())
        {
            if (std::abs (pressPos.x() - xOfRow (rows[(size_t) la])) <= 6)
                edge = Edge::Left;
            else if (std::abs (pressPos.x() - zoneEndX (lb)) <= (zoneToEnd (lb) ? 12 : 6))   // (a cote du drapeau END)
                edge = Edge::Right;
        }
        if (edge != Edge::None)
        {
            drag = Drag::Region;
            regionA = la;
            regionB = lb;
            return;
        }
        drag = Drag::Ruler;
        regionA = regionB = entryAtX (pressPos.x());
        return;
    }
    if (inAudio (pressPos))                          // S2a
    {
        audioPress (e);
        return;
    }
    audioTrack = audioClip = -1;
    emit audioTrackPicked (-1, false, false);        // MA1 : une scene ou un pattern : Suppr agit sur eux, pas de doute
    if (pressPos.y() >= lanesTop())                  // lignes des groupes
    {
        const auto groups = lanes();
        const int lane = (int) ((pressPos.y() - lanesTop()) / laneH);
        if (emptyGroups() > 0 && emptyRow ((int) groups.size()).contains (pressPos))
        {
            showEmpty = ! showEmpty;                 // C5 : « + 3 empty groups » ; S1 : le meme choix pour les deux vues, garde
            hoverLane = -1;
            emit showEmptyChanged (showEmpty);
            update();
            return;
        }
        if (lane < 0 || lane >= (int) groups.size())
            return;
        if (pressPos.x() < labelW)                  // M / S du groupe
        {
            for (const bool solo : { false, true })
                if (muteBox (lane, solo).contains (pressPos))
                {
                    emit laneMuteSolo (groups[(size_t) lane], solo);
                    update();
                    return;
                }
            emit laneSelected (groups[(size_t) lane]);   // clic sur le nom : choisir le groupe
            return;
        }
        const int i = entryAtX (pressPos.x());       // une case groupe x bloc : son pattern dans la scene
        if (i >= 0 && pressPos.x() < edges().back())
        {
            selectOnly (i);
            emit selectedChanged (i);
            emit cellClicked (i, groups[(size_t) lane], e->globalPosition().toPoint());
        }
        return;
    }
    if (columns)                                     // C5 : le bord droit d'une colonne : sa largeur a l'ecran
        if (const int i = columnEdgeAt (pressPos); i >= 0)
        {
            pressEntry = i;
            stretch = sequencer.song()[(size_t) i].width;
            drag = Drag::Column;
            return;
        }
    pressEntry = entryAt (pressPos);
    if (pressEntry < 0)
        return;
    const auto mods = e->modifiers();
    if (mods & Qt::ControlModifier)                  // Cmd + clic : ajouter / enlever ce bloc
    {
        if (chosen.isEmpty())
            chosen.insert (selected);
        chosen.contains (pressEntry) ? (void) chosen.remove (pressEntry) : (void) chosen.insert (pressEntry);
        selected = pressEntry;
    }
    else if (mods & Qt::ShiftModifier)               // Shift + clic : tous les blocs depuis le dernier
    {
        for (int k = std::min (selected, pressEntry); k <= std::max (selected, pressEntry); ++k)
            chosen.insert (k);
        selected = pressEntry;
    }
    else if (! chosen.contains (pressEntry))          // clic sur un autre bloc : lui seul
        selectOnly (pressEntry);
    else
        selected = pressEntry;
    emit selectedChanged (selected);
    const QRectF r = entryRect (pressEntry);
    const bool atEdge = ! columns && pressPos.y() < kRulerH + songH() && std::abs (pressPos.x() - r.right()) <= 6
                        && ! (mods & (Qt::ControlModifier | Qt::ShiftModifier));
    drag = atEdge ? Drag::Resize : Drag::Pending;
    resizeBars = r.width() / barPx;
    update();
}

void SongView::mouseMoveEvent (QMouseEvent* e)
{
    const QPointF pos = e->position();
    if (drag == Drag::None)                          // le bord droit d'un bloc : curseur de taille
    {
        const int lane = pos.y() >= lanesTop() ? (int) ((pos.y() - lanesTop()) / laneH) : -1;
        const auto groups = lanes();
        const int over = lane >= 0 && lane < (int) groups.size() ? groups[(size_t) lane] : -1;
        if (over != hoverLane)
        {
            hoverLane = over;
            update();
        }
        if (endFlagRect().adjusted (-3, 0, 2, 0).contains (pos))   // MA2
        {
            setCursor (Qt::SizeHorCursor);
            return;
        }
        if (inAudio (pos) && ! onLabelEdge (pos))    // S2a
        {
            audioHover (pos);
            return;
        }
        if (columns)
        {
            const int edgeNow = columnEdgeAt (pos), i = entryAt (pos);
            const int lenNow = edgeNow < 0 && i >= 0 && lengthRect (entryRect (i)).contains (pos) ? i : -1;
            if (edgeNow != hoverEdge || lenNow != hoverLen)
            {
                hoverEdge = edgeNow;
                hoverLen = lenNow;
                update();
            }
            const bool more = emptyGroups() > 0 && emptyRow ((int) groups.size()).contains (pos);
            setCursor (edgeNow >= 0 || onLabelEdge (pos) ? Qt::SizeHorCursor : lenNow >= 0 || more ? Qt::PointingHandCursor : Qt::ArrowCursor);
            return;
        }
        const bool more = emptyGroups() > 0 && emptyRow ((int) groups.size()).contains (pos);
        const int i = entryAt (pos);
        const bool atEdge = i >= 0 && pos.y() >= kRulerH && pos.y() < kRulerH + songH() && std::abs (pos.x() - entryRect (i).right()) <= 6;
        setCursor (atEdge || onLabelEdge (pos) ? Qt::SizeHorCursor : more ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return;
    }
    if (headTrack >= 0 || drag == Drag::AudioPending || drag == Drag::AudioMove || drag == Drag::AudioTrim || drag == Drag::AudioFade || drag == Drag::AudioMain)
    {
        audioDrag (e);
        return;
    }
    if (drag == Drag::End)                           // MA2 : jamais avant la fin des scenes ; colle a la fin de l'audio
    {
        const double low = startRows().back() * rowSeconds(), sound = lastSound ? lastSound() : 0;
        endAtSound = sound > low && std::abs (xOfSec (sound) - pos.x()) < 8;
        endNow = std::max (low, endAtSound ? sound : e->modifiers() & Qt::ControlModifier ? secOfX (pos.x()) : snapSec (secOfX (pos.x())));
        update();
        return;
    }
    if (drag == Drag::Label)
    {
        setLabelWidth ((int) std::lround (pos.x() + labelGrab));
        return;
    }
    if (drag == Drag::Column)
    {
        stretch = std::clamp ((pos.x() - edges()[(size_t) pressEntry]) / colPx, kWidthMin, kWidthMax);
        if (std::abs (stretch - 1) * colPx < 6)      // pres de la largeur normale : elle
            stretch = 1;
        update();
        return;
    }
    if (drag == Drag::Overview)
    {
        scrollFromOverview (pos.x());
        return;
    }
    if (drag == Drag::Ruler && std::abs (pos.x() - pressPos.x()) >= 6)
        drag = Drag::Region;
    if (drag == Drag::Region)
    {
        if (edge == Edge::Left)                      // bord gauche tire : le debut change
            regionA = std::min (entryAtX (pos.x() + 1), regionB);
        else if (edge == Edge::Right)                // bord droit : la fin
            regionB = std::max (entryAtX (pos.x() - 1), regionA);
        else
            regionB = entryAtX (pos.x());
        update();
        return;
    }
    if (drag == Drag::Resize)
    {
        const double raw = (pos.x() - entryRect (pressEntry).left()) / barPx;
        const auto grid = bars();                    // Song 3 : le pas : une vraie mesure du bloc (ou 1/2, 1/3, 1/4)
        const double by = grid.plain ? step : step * grid.steps (pressEntry) / seq::kRowsPerBar;
        resizeBars = std::max (by, std::round (raw / by) * by);
        update();
        return;
    }
    if (drag == Drag::Pending && (pos - pressPos).manhattanLength() >= 8)
        drag = Drag::Move;
    if (drag == Drag::Move)
    {
        copyDrag = e->modifiers() & Qt::AltModifier;  // Option : copie
        dropIndex = insertIndexAt (pos.x());
        update();
    }
}

void SongView::mouseReleaseEvent (QMouseEvent* e)
{
    if (headTrack >= 0 || drag == Drag::AudioPending || drag == Drag::AudioMove || drag == Drag::AudioTrim || drag == Drag::AudioFade || drag == Drag::AudioMain)   // S2a
    {
        audioRelease();
        return;
    }
    if (drag == Drag::Ruler)                         // simple clic : le curseur ici (au pas choisi ; la zone reste)
    {
        // Au step pres (une ligne) ; Shift + clic : cale sur le temps (1/4 de mesure), comme le Piano Roll
        const auto grid = bars();
        int row = (int) std::clamp (std::floor (rowOfX (pressPos.x())), 0.0, (double) std::max (0, grid.rows.back() + sequencer.songTail() - 1));   // MA2 : ou avant END
        if (e->modifiers() & Qt::ShiftModifier)      // Song 3 : le temps de la signature du bloc (4/4 : 4 lignes, comme avant)
            for (const int beat = grid.at (row).beat; grid.at (row).inBar > 0 && grid.at (row - 1).beat == beat && grid.at (row - 1).inBar < grid.at (row).inBar;)
                --row;
        emit cursorAt (row);
    }
    else if (drag == Drag::End)                      // MA2
    {
        if (std::abs (e->position().x() - pressPos.x()) > 2)
            emit songEndMoved (endNow, endAtSound);
    }
    else if (drag == Drag::Label)
        emit labelWidthChanged (labelW);
    else if (drag == Drag::Region)
        emit loopRegion (std::min (regionA, regionB), std::max (regionA, regionB));
    else if (drag == Drag::Resize && pressEntry >= 0)
        emit lengthChanged (pressEntry, resizeBars);
    else if (drag == Drag::Move && pressEntry >= 0 && dropIndex >= 0)
        emit moveEntries (chosenList(), dropIndex, e->modifiers() & Qt::AltModifier);
    else if (const auto song = sequencer.song(); drag == Drag::Column && pressEntry >= 0 && pressEntry < (int) song.size()
             && stretch != song[(size_t) pressEntry].width)
        emit columnStretched (pressEntry, stretch);
    const int length = columns && drag == Drag::Pending && ! (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
                       && lengthRect (entryRect (pressEntry)).contains (pressPos) ? pressEntry : -1;
    drag = Drag::None;
    edge = Edge::None;
    dropIndex = -1;
    pressEntry = -1;
    copyDrag = false;
    update();
    if (length >= 0)                                 // C5 : clic sur « x4 · 8 bars » : le menu des durees
        emit lengthClicked (length, mapToGlobal ((lengthRect (entryRect (length)).bottomLeft() + QPointF (0, stuck())).toPoint()));
}

void SongView::mouseDoubleClickEvent (QMouseEvent* e)
{
    if (onLabelEdge (e->position()))
    {
        setLabelWidth (kLabelDefault);
        emit labelWidthChanged (labelW);
        return;
    }
    if (inAudio (e->position()))                     // S2a
    {
        audioDoubleClick (e->position());
        return;
    }
    if (columns)
        if (const int k = columnEdgeAt (e->position()); k >= 0)   // C5 : bord d'une colonne : largeur normale
        {
            if (sequencer.song()[(size_t) k].width != 1)
                emit columnStretched (k, 1);
            return;
        }
    const int i = entryAt (e->position());
    if (i >= 0 && e->position().y() < kRulerH + songH())
        emit chooseScene (i, e->globalPosition().toPoint());
}

void SongView::contextMenuEvent (QContextMenuEvent* e)
{
    if (e->pos().y() < kRulerH)                      // regle : effacer la zone de boucle
    {
        emit rulerMenu (e->globalPos());
        return;
    }
    if (inAudio (e->pos()))                          // S2a
    {
        audioMenuAt (e->pos(), e->globalPos());
        return;
    }
    const int i = entryAt (e->pos());
    if (i >= 0)
    {
        if (! chosen.contains (i))
            selectOnly (i);
        emit selectedChanged (i);
        emit entryMenu (i, e->globalPos());
    }
    else
        emit emptyMenu (e->globalPos());
}

void SongView::wheelEvent (QWheelEvent* e)
{
    if ((e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) && audioLabelWheel (e))   // F1
        return;
    // Molette : avancer / reculer dans le morceau ; Cmd + molette : zoom
    const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
    if (e->modifiers() & Qt::ControlModifier)
        zoom (d > 0 ? 1 : -1, e->position().x());
    else
        scrollPx = std::max (0.0, scrollPx - d / 120.0 * (columns ? colPx : std::min (barPx, 320.0)));
    if (columns)                                     // C5 : pas plus loin que la derniere colonne
    {
        const auto x = edges();
        scrollPx = std::clamp (scrollPx, 0.0, std::max (0.0, x.back() - x.front() - (width() - labelW - 8)));
    }
    update();
}

void SongView::dragEnterEvent (QDragEnterEvent* e)
{
    if (sceneFromMime (e->mimeData()) >= 0)
        e->acceptProposedAction();
    else if (! columns && ! audio::files (e->mimeData()).isEmpty())   // S2a : des fichiers audio (Finder)
    {
        dropFiles = true;
        dropLane = -1;
        e->acceptProposedAction();
        update();
    }
}

void SongView::dragMoveEvent (QDragMoveEvent* e)
{
    if (dropFiles)                                   // S2a
    {
        dropLane = audioLaneAt (e->position().y());
        guide = snapSec (secOfX (e->position().x()));
        e->acceptProposedAction();
        update();
        return;
    }
    dropIndex = insertIndexAt (e->position().x());
    e->acceptProposedAction();
    update();
}

void SongView::dragLeaveEvent (QDragLeaveEvent*)
{
    dropFiles = false;
    guide = -1;
    dropIndex = -1;
    update();
}

void SongView::dropEvent (QDropEvent* e)
{
    if (dropFiles)                                   // S2a : sur une piste ; sur l'en-tete deplie : nouvelle piste ; ailleurs : la premiere libre
    {
        const double y = e->position().y(), top = kRulerH + songH();
        const int lane = audioLaneAt (y);
        const bool fresh = state.multi.isEmpty() || (audioOpen && y >= top && y < top + kAudioHead);
        const double at = snapSec (secOfX (e->position().x()));
        dropFiles = false;
        guide = -1;
        e->acceptProposedAction();
        emit audioFilesDropped (lane >= 0 ? lane : fresh ? -1 : 0, audio::files (e->mimeData()), at);
        update();
        return;
    }
    const int scene = sceneFromMime (e->mimeData());
    const int before = insertIndexAt (e->position().x());
    dropIndex = -1;
    update();
    if (scene >= 0)
    {
        e->acceptProposedAction();
        emit insertScene (scene, before);
    }
}
