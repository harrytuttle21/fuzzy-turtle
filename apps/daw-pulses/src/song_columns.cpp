// C5 : vue Columns du morceau (une colonne par bloc, noms centres) et bandeau NOW / NEXT : voir song_view.h
#include "song_view.h"
#include "pattern_bar.h"

#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <set>

using namespace session;

namespace {
QFont sized (QFont f, int px, bool bold)
{
    f.setPixelSize (px);
    f.setBold (bold);
    return f;
}

QColor inkOn (const QColor& c)                       // texte lisible sur cette couleur
{
    return c.red() * 0.299 + c.green() * 0.587 + c.blue() * 0.114 > 125 ? QColor (15, 15, 18) : QColor (245, 245, 250);
}

QString elided (QPainter& p, const QString& text, double width)
{
    return p.fontMetrics().elidedText (text, Qt::ElideRight, std::max (0, (int) width));
}

QColor blockColor (const seq::Sequencer& s, int scene)
{
    const seq::Scene sc = s.scene (scene);
    return sc.used ? seq::sceneColor (scene, sc.color) : QColor (90, 90, 100);
}
}

// ------------------------------------------------------------ geometrie

void SongView::setColumns (bool on)
{
    if (on == columns)
        return;
    columns = on;
    std::swap (laneH, otherLaneH);                   // chaque vue garde son zoom V et sa position
    std::swap (scrollPx, otherScroll);
    hoverEdge = hoverLen = -1;
    if (columns)
        reveal (selected);
    update();
}

QString SongView::barsText (int rows, int meter)
{
    const double bars = std::round (rows / double (seq::kMeters[(size_t) meter].steps) * 100) / 100;
    return bars == 1 ? QString ("1 bar") : QString ("%1 bars").arg (bars);
}

std::vector<double> SongView::edges() const
{
    std::vector<double> x;
    if (! columns)
    {
        for (int row : startRows())
            x.push_back (xOfRow (row));
        return x;
    }
    x.push_back (labelW + 4 - scrollPx);
    const auto song = sequencer.song();
    for (int i = 0; i < (int) song.size(); ++i)
        x.push_back (x.back() + std::round (colPx * (drag == Drag::Column && i == pressEntry ? stretch : song[(size_t) i].width)));
    return x;
}

int SongView::columnEdgeAt (const QPointF& p) const
{
    if (! columns || p.y() < kRulerH || p.y() >= kRulerH + kHeadH || p.x() < labelW)
        return -1;
    const auto x = edges();
    for (int i = 0; i + 1 < (int) x.size(); ++i)
        if (std::abs (p.x() - x[(size_t) i + 1]) <= 6)
            return i;
    return -1;
}

QRectF SongView::lengthRect (const QRectF& head) const
{
    const double w = std::min (112.0, head.width() - 6);
    return QRectF (head.center().x() - w / 2, head.top() + 28, w, 19);
}

void SongView::reveal (int entry)
{
    const auto x = edges();
    if (! columns || entry < 0 || entry + 1 >= (int) x.size())
        return;
    const double left = labelW + 4, a = x[(size_t) entry], b = x[(size_t) entry + 1];
    if (a >= left && b <= std::max<double> (width(), left + (b - a)))
        return;                                      // deja en entier dans la vue
    const double visible = width() - labelW - 8;
    const double target = scrollPx + a - left - (b - a < visible / 2 ? std::min<double> (colPx, visible / 4) : 0);   // un peu de l'avant
    scrollPx = std::clamp (target, 0.0, std::max (0.0, x.back() - x.front() - visible));
    update();
}

bool SongView::groupUsed (int g) const
{
    for (const auto& e : sequencer.song())
        if (const seq::Scene sc = sequencer.scene (e.scene); sc.used && sc.pattern[(size_t) g] >= 0)
            return true;
    return false;
}

int SongView::emptyGroups() const
{
    int n = 0;
    for (int g = 0; g < 8; ++g)
        n += ! groupUsed (g) && g != state.group ? 1 : 0;
    return sequencer.song().empty() ? 0 : n;
}

QRectF SongView::emptyRow (int lanesShown) const
{
    return QRectF (0, lanesTop() + lanesShown * laneH, labelW - 4, kEmptyH);
}

void SongView::paintEmptyRow (QPainter& p, int lanesShown)
{
    const int hidden = emptyGroups();                // groupes sans pattern dans ce morceau
    if (hidden < 1)
        return;
    p.setFont (sized (font(), columns ? 12 : 11, false));
    p.setPen (QColor (150, 150, 162));
    const QRectF r = emptyRow (lanesShown).adjusted (8, 0, 0, 0);
    p.drawText (r, Qt::AlignVCenter | Qt::AlignLeft,
                elided (p, showEmpty ? tr ("Hide empty groups") : hidden == 1 ? tr ("+ 1 empty group") : tr ("+ %1 empty groups").arg (hidden), r.width()));
}

void SongView::fitRows (int lanesShown)
{
    // Zoom V pas encore touche : tous les groupes visibles si possible (lignes de 24 a 40)
    if (! autoRows || ! parentWidget() || lanesShown < 1)
        return;
    const int room = parentWidget()->height() - kRulerH - kHeadH - (emptyGroups() > 0 ? kEmptyH : 0) - 4;
    const int fit = std::clamp (room / lanesShown, 24, 40);
    if (fit == laneH)
        return;
    laneH = fit;
    QTimer::singleShot (0, this, [this] { emit zoomChanged(); });   // le curseur Zoom V suit
}

// ------------------------------------------------------------ parties communes aux deux vues

void SongView::paintOverview (QPainter& p, const std::vector<int>& rows)
{
    // Apercu de tout le morceau (en haut) : les blocs en petit, le cadre = la partie visible
    const auto song = sequencer.song();
    const auto x = edges();
    const QRectF ov = overview();
    p.fillRect (QRectF (0, 0, width(), kTop), QColor (18, 18, 23));
    const double visible = width() - labelW - 8;
    const double span = std::max ({ 1.0, x.back() - x.front(), visible });
    for (int i = 0; i < (int) song.size(); ++i)
    {
        const double a = x[(size_t) i] - x.front(), b = x[(size_t) i + 1] - x.front();
        const seq::Scene sc = sequencer.scene (song[(size_t) i].scene);
        p.fillRect (QRectF (ov.left() + a / span * ov.width(), ov.top() + 2, std::max (1.0, (b - a) / span * ov.width() - 1), ov.height() - 4),
                    sc.used ? seq::sceneColor (song[(size_t) i].scene, sc.color).darker (130) : QColor (70, 70, 78));
    }
    p.setPen (QPen (QColor (235, 235, 242), 1));
    p.setBrush (Qt::NoBrush);
    p.drawRect (QRectF (ov.left() + scrollPx / span * ov.width(), ov.top(), std::min (1.0, visible / span) * ov.width(), ov.height()));
    // Duree totale, a gauche
    p.setPen (QColor (200, 200, 210));
    p.drawText (QRectF (6, 0, labelW - 8, kTop), Qt::AlignVCenter | Qt::AlignLeft,
                QString ("%1 bars · %2").arg (sequencer.songBars().plain ? rows.back() / double (seq::kRowsPerBar) : seq::round2 (bars().total())).arg (timeOf (rows.back() + sequencer.songTail())));
}

void SongView::paintLabels (QPainter& p, const std::vector<int>& groups)
{
    // Colonne des noms (M / S a gauche de chaque groupe) ; plus grande dans la vue Columns
    const double laneTop = lanesTop();
    const QFont f = sized (font(), columns ? 13 : 11, false), bold = sized (font(), columns ? 13 : 11, true);
    p.fillRect (QRectF (0, kRulerH, labelW, height()), QColor (20, 20, 25));
    p.fillRect (QRectF (labelW - 2, kRulerH, 2, height()), QColor (52, 52, 62));   // 22/12 : le bord a glisser
    p.setFont (bold);
    p.setPen (QColor (230, 230, 240));
    p.drawText (QRectF (8, kRulerH, labelW - 10, songH()), Qt::AlignVCenter | Qt::AlignLeft, sequencer.songMode() ? tr ("SONG ▶") : tr ("SONG"));
    paintAudioLabels (p);                            // S2a
    p.setFont (bold);
    const double nameX = columns ? 58 : 48;
    for (size_t k = 0; k < groups.size(); ++k)
    {
        const int g = groups[k];
        if (g == hoverLane)
            p.fillRect (QRectF (0, laneTop + k * laneH, labelW, laneH), QColor (255, 255, 255, 30));
        // Nom dans une case de la couleur du groupe (comme la colonne des groupes)
        const QColor c = state.groupAudible (g) ? groupColor (g) : QColor (90, 90, 98);
        const double nh = std::min (columns ? 28.0 : 18.0, laneH - 2.0);
        const QRectF nameBox (nameX, laneTop + k * laneH + (laneH - nh) / 2.0, labelW - nameX - 4, nh);
        const bool chosenGroup = g == state.group;       // groupe choisi : case pleine, cadre blanc
        p.setPen (chosenGroup ? QPen (Qt::white, 2) : QPen (c.darker (200), 1));
        p.setBrush (chosenGroup ? c : c.darker (330));
        p.drawRoundedRect (nameBox, 3, 3);
        p.setPen (chosenGroup ? QColor (17, 17, 17) : c.lighter (130));
        p.setFont (bold);
        p.drawText (nameBox.adjusted (5, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, elided (p, groupTitle (state, g), nameBox.width() - 8));
        p.setFont (f);
        for (const bool solo : { false, true })      // M bleu = muet, S jaune = solo (norme de l'app)
        {
            const bool on = solo ? state.groupSolo[(size_t) g].load() : state.groupMute[(size_t) g].load();
            const QRectF b = muteBox ((int) k, solo);
            p.setPen (on ? Qt::NoPen : QPen (QColor (70, 70, 80)));
            p.setBrush (on ? (solo ? QColor (232, 192, 64) : QColor (42, 76, 140)) : QColor (22, 22, 27));
            p.drawRoundedRect (b, 3, 3);
            p.setPen (on ? (solo ? QColor (15, 15, 18) : QColor (232, 238, 248)) : QColor (110, 110, 120));
            p.drawText (b, Qt::AlignCenter, solo ? "S" : "M");
        }
    }
}

// ------------------------------------------------------------ la vue Columns

void SongView::paintColumns (QPainter& p)
{
    const auto song = sequencer.song();
    const auto rows = startRows();
    const auto groups = headOnly ? std::vector<int>() : lanes();   // F2
    const auto x = edges();
    const int n = (int) song.size();
    if (! headOnly)
        fitRows ((int) groups.size());
    const double laneTop = kRulerH + kHeadH, bottom = laneTop + (double) groups.size() * laneH;
    paintOverview (p, rows);

    int playEntry = -1, playRow = 0;
    const bool playing = isPlaying && isPlaying() && sequencer.songMode();
    if (playing)
        sequencer.songPosition (playEntry, playRow);
    const QList<int> moving = drag == Drag::Move ? chosenList() : QList<int>();

    // La regle : mesure et temps du debut de chaque bloc ; zone de boucle et curseur comme dans la Timeline
    p.fillRect (QRectF (0, kTop, width(), kRulerH - kTop), QColor (24, 24, 30));
    p.save();
    p.setClipRect (QRectF (labelW, kTop, width() - labelW, height() - kTop), Qt::IntersectClip);
    int la = -1, lb = -1;
    sequencer.songLoopRange (la, lb);
    if (drag == Drag::Region)
    {
        la = std::min (regionA, regionB);
        lb = std::max (regionA, regionB);
    }
    if (la >= 0 && lb < n)
    {
        const double a = x[(size_t) la], b = x[(size_t) lb + 1];
        p.fillRect (QRectF (a, kTop + 2, b - a, kRulerH - kTop - 4), QColor (245, 201, 160, sequencer.songLoop() ? 150 : 70));
        p.fillRect (QRectF (a, kRulerH, b - a, height() - kRulerH), QColor (245, 201, 160, 18));
    }
    const auto grid = bars();                        // Song 3
    for (int i = 0; i < n; ++i)
    {
        const double w = x[(size_t) i + 1] - x[(size_t) i];
        const bool looped = i >= la && i <= lb && la >= 0 && sequencer.songLoop();
        p.setFont (sized (font(), 12, true));
        p.setPen (looped ? QColor (17, 17, 17) : QColor (225, 225, 232));
        const QString bar = QString::number (grid.plain ? std::floor (rows[(size_t) i] / double (seq::kRowsPerBar) * 10) / 10 + 1 : grid.at (rows[(size_t) i]).bar + 1.0);
        const double bw = p.fontMetrics().horizontalAdvance (bar);
        p.drawText (QRectF (x[(size_t) i] + 6, kTop, w - 6, kRulerH - kTop), Qt::AlignVCenter | Qt::AlignLeft, bar);
        p.setFont (sized (font(), 11, false));
        if (w > bw + 46)
        {
            p.setPen (looped ? QColor (50, 40, 30) : QColor (140, 140, 152));
            p.drawText (QRectF (x[(size_t) i] + 12 + bw, kTop, w, kRulerH - kTop), Qt::AlignVCenter | Qt::AlignLeft, timeOf (rows[(size_t) i]));
        }
    }
    if (n > 0)                                       // le curseur : d'ou PLAY part
    {
        const double cx = xOfRow (std::min (sequencer.songCursorRow(), rows.back()));
        p.setPen (Qt::NoPen);
        p.setBrush (QColor (252, 140, 40));
        p.drawPolygon (QPolygonF ({ QPointF (cx, kRulerH), QPointF (cx - 6, kRulerH - 9), QPointF (cx + 6, kRulerH - 9) }));
    }

    // Les en-tetes : nom de la scene, durees, une marque par repetition (pleines = deja jouees)
    for (int i = 0; i < n; ++i)
    {
        const QRectF r = entryRect (i).adjusted (1, 0, -1, 0);
        if (r.right() < labelW || r.left() > width())
            continue;
        const auto& e = song[(size_t) i];
        const seq::Scene sc = sequencer.scene (e.scene);
        const bool nowBlock = playing && i == playEntry, picked = chosen.contains (i) || i == selected;
        const QColor c = blockColor (sequencer, e.scene);
        const QColor fill = playing && ! nowBlock ? c.darker (165) : c;
        p.setOpacity (moving.contains (i) ? 0.45 : 1.0);
        p.setPen (picked ? QPen (Qt::white, 3) : QPen (Qt::NoPen));
        p.setBrush (fill);
        p.drawRoundedRect (r, 6, 6);
        const QColor ink = inkOn (fill);
        p.setPen (ink);
        p.setFont (sized (font(), 15, true));
        const QString name = PatternBar::sceneLabel (sequencer, e.scene);
        p.drawText (QRectF (r.left() + 4, r.top() + 5, r.width() - 8, 22), Qt::AlignCenter,
                    elided (p, sc.used ? name : name + tr (" (empty)"), r.width() - 8));
        const QRectF len = lengthRect (entryRect (i));
        if (i == hoverLen)
        {
            p.setPen (Qt::NoPen);
            p.setBrush (QColor (ink.red(), ink.green(), ink.blue(), 45));
            p.drawRoundedRect (len, 4, 4);
            p.setPen (ink);
        }
        const int length = rows[(size_t) i + 1] - rows[(size_t) i];
        p.setFont (sized (font(), 12, false));
        const QString bars = barsText (length, grid.plain ? seq::kMeter44 : grid.meters[(size_t) i]);
        QString full = e.bars > 0 ? bars : QString::fromUtf8 ("×%1 · ").arg (e.repeats) + bars;
        if (! grid.plain)                            // Song 3 : la signature du bloc, s'il y a la place
            if (const QString more = full + QString::fromUtf8 (" · ") + seq::kMeters[(size_t) grid.meters[(size_t) i]].name;
                p.fontMetrics().horizontalAdvance (more) <= len.width())
                full = more;
        p.drawText (len, Qt::AlignCenter, p.fontMetrics().horizontalAdvance (full) <= len.width() ? full
                                          : elided (p, e.bars > 0 ? bars : QString::fromUtf8 ("×%1").arg (e.repeats), len.width()));
        // Les repetitions de la scene (16 marques au plus, sinon une seule barre)
        const int one = std::max (1, sequencer.sceneRows (e.scene));
        int marks = (int) std::ceil (length / double (one) - 0.001);
        const double room = r.width() - 16;
        if (marks > 16 || room / marks < 5)
            marks = 1;
        const double unit = marks == 1 ? length : one, mw = std::min (18.0, room / marks), wide = marks == 1 ? std::min (room, 70.0) : mw;
        double mx = r.center().x() - wide * marks / 2;
        p.setPen (Qt::NoPen);
        for (int k = 0; k < marks; ++k, mx += wide)
        {
            const QRectF m (mx + 1, r.bottom() - 11, wide - 2, 5);
            p.setBrush (QColor (ink.red(), ink.green(), ink.blue(), 70));
            p.drawRoundedRect (m, 2, 2);
            const double done = nowBlock ? std::clamp ((playRow + 1 - k * unit) / unit, 0.0, 1.0) : 0;
            if (done > 0)
            {
                p.setBrush (ink);
                p.drawRoundedRect (QRectF (m.left(), m.top(), std::max (2.0, m.width() * done), m.height()), 2, 2);
            }
        }
        p.setOpacity (1.0);
    }

    // Les cases : une par groupe et par bloc, le nom du pattern au milieu
    for (size_t k = 0; k < groups.size(); ++k)
    {
        const int g = groups[k];
        const double y = laneTop + k * laneH;
        if (g == hoverLane)
            p.fillRect (QRectF (labelW, y, width() - labelW, laneH), QColor (255, 255, 255, 22));
        for (int i = 0; i < n; ++i)
        {
            const QRectF r (x[(size_t) i] + 2, y + 2, x[(size_t) i + 1] - x[(size_t) i] - 4, laneH - 4);
            if (r.right() < labelW || r.left() > width())
                continue;
            const seq::Scene sc = sequencer.scene (song[(size_t) i].scene);
            const int v = sc.used ? sc.pattern[(size_t) g] : seq::kOff;
            p.setOpacity (moving.contains (i) ? 0.45 : 1.0);
            p.setPen (Qt::NoPen);
            if (v < 0)
            {
                p.setBrush (QColor (24, 24, 30));
                if (v == seq::kFree)                 // libre : garde le pattern d'avant (pointilles, comme la Timeline)
                    p.setPen (QPen (groupColor (g).darker (220), 1, Qt::DotLine));
                p.drawRoundedRect (r, 4, 4);
                p.setOpacity (1.0);
                continue;
            }
            const bool nowBlock = playing && i == playEntry;
            const QColor base = state.groupAudible (g) ? groupColor (g) : QColor (105, 105, 116);
            const QColor fill = nowBlock ? base : base.darker (playing ? 250 : 175);
            p.setBrush (fill);
            p.drawRoundedRect (r, 4, 4);
            QString label = QString::fromStdString (sequencer.patternName (g, v));
            const QString number = groupName (g) + QString ("P%1").arg (v + 1);
            label = label.isEmpty() ? number : PatternBar::namesOnly ? label : number + " " + label;
            p.setPen (inkOn (fill));
            p.setFont (sized (font(), std::clamp (laneH - 14, 11, 14), true));
            p.drawText (r, Qt::AlignCenter, elided (p, label, r.width() - 6));
            p.setOpacity (1.0);
        }
    }

    // La poignee : bord d'une colonne sous la souris, ou tire
    if (const int i = drag == Drag::Column ? pressEntry : hoverEdge; i >= 0 && i < n)
    {
        const QRectF grip (x[(size_t) i + 1] - 4, kRulerH + kHeadH / 2.0 - 16, 8, 32);
        p.setPen (QPen (QColor (15, 15, 18), 1.5));
        p.setBrush (Qt::white);
        p.drawRoundedRect (grip, 4, 4);
    }
    // Glisser des blocs, ou une scene de la liste : le trait ou ils vont tomber
    if (dropIndex >= 0)
    {
        const double at = x[(size_t) std::min (dropIndex, n)];
        p.setPen (QPen (Qt::white, 3));
        p.drawLine (QPointF (at, kRulerH), QPointF (at, std::max (bottom, laneTop + laneH)));
    }
    p.restore();

    paintLabels (p, groups);
    if (headOnly)                                    // F2
        return;
    paintEmptyRow (p, (int) groups.size());
    const int need = (int) bottom + (emptyGroups() > 0 ? kEmptyH : 0) + 4;
    if (minimumHeight() != need)
        QTimer::singleShot (0, this, [this, need] { if (columns) setMinimumHeight (need); });
    if (n == 0)
    {
        p.setPen (QColor (150, 150, 160));
        p.setFont (sized (font(), 13, false));
        p.drawText (QRectF (labelW + 10, kRulerH, width() - labelW - 20, kHeadH + 2 * laneH), Qt::AlignCenter | Qt::TextWordWrap,
                    tr ("Empty song: drag a scene from the list on the left, or \"+ Scene\", or right-click here"));
    }
}

// ------------------------------------------------------------ le bandeau NOW / NEXT

SongBanner::SongBanner (const seq::Sequencer& s, SongView* v, QWidget* parent)
    : QWidget (parent), sequencer (s), view (v)
{
    setFixedHeight (50);
    setMinimumWidth (0);
    setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
    view->banner = this;
}

SongBanner::Now SongBanner::now() const
{
    Now out;
    const auto song = sequencer.song();
    const int n = (int) song.size();
    if (n == 0)
        return out;
    std::vector<int> start { 0 };
    for (const auto& e : song)
        start.push_back (start.back() + sequencer.entryRows (e));
    const int tail = sequencer.songTail();           // MA2 : apres les scenes, l'audio seul jusqu'a END
    out.total = start.back() + tail;
    out.playing = sequencer.songMode() && view->isPlaying && view->isPlaying();
    if (out.playing)
        sequencer.songPosition (out.entry, out.row);
    const int cursorRow = sequencer.songCursorRow();
    if (const int into = out.playing ? (out.entry == n ? out.row : -1) : cursorRow - start.back(); tail > 0 && into >= 0)
    {
        out.tail = true;
        out.entry = n - 1;
        out.rows = tail;
        out.row = std::min (into, tail - 1);
        out.at = start.back() + out.row;
        int la = -1, lb = -1;                        // MA2a : la zone de boucle, si elle va jusqu'ici
        sequencer.songLoopRange (la, lb);
        out.next = ! sequencer.songLoop() ? -1 : la >= 0 && lb + 1 == n ? la : 0;
        return out;
    }
    if (! out.playing || out.entry < 0 || out.entry >= n)   // arrete (ou tout juste fini) : le curseur
    {
        const int cursor = std::clamp (cursorRow, 0, std::max (0, start.back() - 1));
        out.entry = 0;
        while (out.entry + 1 < n && cursor >= start[(size_t) out.entry + 1])
            ++out.entry;
        out.row = cursor - start[(size_t) out.entry];
    }
    out.rows = std::max (1, start[(size_t) out.entry + 1] - start[(size_t) out.entry]);
    out.row = std::clamp (out.row, 0, out.rows - 1);
    out.at = start[(size_t) out.entry] + out.row;
    // Le suivant : comme la lecture (zone de boucle, puis fin du morceau)
    int la = -1, lb = -1;
    sequencer.songLoopRange (la, lb);
    const bool loop = sequencer.songLoop();
    out.next = out.entry + 1;
    if (loop && la >= 0 && lb < n && out.next > lb)
        out.next = la;
    else if (out.next >= n)
        out.next = loop ? 0 : -1;
    return out;
}

void SongBanner::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    const Now at = now();
    const auto song = sequencer.song();
    const QFont small = sized (font(), 12, false);
    if (at.entry < 0 || at.entry >= (int) song.size())
    {
        p.fillRect (rect(), QColor (22, 22, 28));
        p.setFont (sized (font(), 14, false));
        p.setPen (QColor (150, 150, 160));
        p.drawText (rect().adjusted (12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, tr ("Empty song"));
        return;
    }
    const bool songOn = sequencer.songMode();
    const QColor grey (170, 170, 182), white (240, 240, 245);
    const int scene = song[(size_t) at.entry].scene;
    const QColor c = songOn ? blockColor (sequencer, scene) : QColor (130, 130, 142);
    p.fillRect (rect(), QColor (18 + c.red() / 12, 18 + c.green() / 12, 22 + c.blue() / 12));
    const double h = height();
    double x = 12, right = width() - 12;
    auto text = [&] (const QString& s, const QFont& f, const QColor& col, double maxW)
    {
        p.setFont (f);
        p.setPen (col);
        const QString shown = elided (p, s, maxW);
        const double w = p.fontMetrics().horizontalAdvance (shown);
        p.drawText (QRectF (x, 0, w + 2, h), Qt::AlignVCenter | Qt::AlignLeft, shown);
        x += w;
    };
    text (! songOn ? tr ("Song mode off") : at.playing ? tr ("Now") : tr ("Start"), small, grey, 100);
    x = std::max (x + 12, 64.0);
    // R1 (25/12) : chaque texte a une place fixe, celle du plus long du morceau : rien ne bouge avec les chiffres ni les noms
    const auto widest = [&p] (QString s)             // les chiffres n'ont pas tous la meme largeur : tous comme le plus large
    {
        QChar big = '0';
        for (char d = '1'; d <= '9'; ++d)
            if (p.fontMetrics().horizontalAdvance (QChar (d)) > p.fontMetrics().horizontalAdvance (big))
                big = QChar (d);
        for (QChar& ch : s)
            if (ch.isDigit())
                ch = big;
        return (double) p.fontMetrics().horizontalAdvance (s);
    };
    // A droite : le temps, puis le suivant ; la barre prend ce qui reste
    const QString total = view->timeOf (at.total), time = view->timeOf (at.at) + " / " + total;
    p.setFont (sized (font(), 16, true));
    const double timeW = widest (total + " / " + total);
    const bool showTime = width() > 560;
    if (showTime)
    {
        p.setPen (white);
        p.drawText (QRectF (right - timeW - 2, 0, timeW + 2, h), Qt::AlignVCenter | Qt::AlignRight, time);
        right -= timeW + 24;
    }
    const QString nextName = at.next < 0 ? tr ("END") : PatternBar::sceneLabel (sequencer, song[(size_t) at.next].scene);
    const QFont nameFont = sized (font(), 27, true), nextFont = sized (font(), 20, true), barFont = sized (font(), 17, true);
    const auto grid = sequencer.songBars();          // Song 3
    const auto barsOf = [&] (int entry, int rows, int& perBar)
    {
        perBar = grid.plain || entry < 0 || entry >= (int) grid.meters.size() ? seq::kRowsPerBar : grid.steps (entry);
        return (int) std::ceil (rows / double (perBar) - 0.001);
    };
    double nameW = 0, nextW = 0, barTextW = 0;
    {
        std::set<int> scenes;
        int most = 1, perBar = 0;
        for (int i = 0; i < (int) song.size(); ++i)
        {
            scenes.insert (song[(size_t) i].scene);
            most = std::max (most, barsOf (i, sequencer.entryRows (song[(size_t) i]), perBar));
        }
        const QFontMetrics nameM (nameFont), nextM (nextFont);
        nextW = nextM.horizontalAdvance (tr ("END"));
        for (const int s : scenes)
        {
            const QString label = PatternBar::sceneLabel (sequencer, s);
            nameW = std::max (nameW, (double) nameM.horizontalAdvance (label));
            nextW = std::max (nextW, (double) nextM.horizontalAdvance (label));
        }
        p.setFont (barFont);
        barTextW = widest (tr ("bar %1 of %2").arg (most).arg (most));
    }
    nameW = std::min (nameW + 2, width() * 0.3);
    nextW = std::min (nextW + 2, width() * 0.22);
    p.setFont (small);
    const double nextL = p.fontMetrics().horizontalAdvance (tr ("Next")) + 10;
    const auto roomForBar = [&] { return right - nextL - nextW - 24 - (x + nameW + 18 + barTextW + 20); };
    if (const double lack = 60 - roomForBar(); lack > 0)   // vue etroite : les noms cedent un peu de place a la barre
        nameW -= std::clamp (lack, 0.0, std::max (0.0, nameW - width() * 0.18));
    if (const double lack = 60 - roomForBar(); lack > 0)
        nextW -= std::clamp (lack, 0.0, std::max (0.0, nextW - width() * 0.12));
    const double barW = std::min (320.0, roomForBar());
    const double nameX = x;
    text (PatternBar::sceneLabel (sequencer, scene), nameFont, c, nameW);
    x = nameX + nameW + 18;
    int perBar = 0;
    const int bars = barsOf (at.entry, at.rows, perBar);
    const double barTextX = x;
    text (at.tail ? tr ("audio only") : tr ("bar %1 of %2").arg (at.row / perBar + 1).arg (bars), barFont, white, std::max (0.0, right - x));
    x = barTextX + barTextW + 20;
    barX = barW >= 60 ? x : -1;                      // (lu par les tests)
    if (barW >= 60)
    {
        p.setPen (Qt::NoPen);
        p.setBrush (QColor (c.red(), c.green(), c.blue(), 60));
        p.drawRoundedRect (QRectF (x, h / 2 - 5, barW, 10), 5, 5);
        p.setBrush (c);
        p.drawRoundedRect (QRectF (x, h / 2 - 5, std::max (10.0, barW * (at.playing ? at.row + 1 : at.row) / at.rows), 10), 5, 5);
        x += barW + 24;
    }
    if (x + nextL + 30 <= right)
    {
        text (tr ("Next"), small, grey, 100);
        x += 10;
        text (nextName, nextFont, at.next < 0 ? grey : songOn ? blockColor (sequencer, song[(size_t) at.next].scene) : c,
              std::max (0.0, std::min (right - x, nextW + 4)));
    }
}
