// Fuzzy Quick Audio Editor — la forme d'onde (voir wave_view.h). Licence : GPLv3.
#include "wave_view.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <fuzzy/theme.h>

#include <utility>

namespace T = fuzzy::theme;
static QColor violet() { return T::pick ({ 165, 107, 255 }, { 124, 58, 220 }, { 200, 160, 255 }); }              // la couleur de l'appli (son icone)
static QColor violetSoft() { return T::pick ({ 125, 85, 189 }, { 160, 122, 228 }, { 178, 130, 255 }); }
static const QColor markerBlue (92, 200, 255);                                       // avec un texte sombre, dans tous les themes
static constexpr int kBand = 36;

QString clockText (edit::Frames at, double rate, bool thousandths)
{
    const qint64 ms = std::llround ((double) at * 1000 / rate), s = ms / 1000;
    QString t = s >= 3600 ? QString ("%1:%2:%3").arg (s / 3600).arg (s / 60 % 60, 2, 10, QChar ('0')).arg (s % 60, 2, 10, QChar ('0'))
                          : QString ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QChar ('0'));
    return thousandths ? t + QString (".%1").arg (ms % 1000, 3, 10, QChar ('0')) : t;
}

QString partName (const edit::Part& p, size_t number) { return p.name.empty() ? QObject::tr ("Part %1").arg (number + 1) : QString::fromStdString (p.name); }

WaveView::WaveView (QWidget* parent) : QWidget (parent)
{
    setMouseTracking (true);
    setMinimumHeight (160);
    setFocusPolicy (Qt::ClickFocus);
    setAccessibleName (tr ("Waveform"));
}
void WaveView::setSong (const edit::Song& s, int which, bool every, const std::set<int>& picked)
{
    lanes.clear();
    lanes.resize (std::max<size_t> (1, s.tracks.size()));
    for (size_t i = 0; i < s.tracks.size(); ++i)
    {
        Lane& l = lanes[i];
        l.sound = s.tracks[i].sound;
        l.parts = edit::parts (l.sound);
        if (s.mixing) l.clips = edit::clips (l.sound);
        l.reader = std::make_unique<audio::Reader> (l.sound);
        l.quiet = ! edit::audible (s, i);
        l.name = QString::fromStdString (s.tracks[i].name);
        l.color = s.tracks[i].color;
        l.id = s.tracks[i].id;
        l.picked = s.mixing && picked.contains (l.id);
    }
    mixing = s.mixing;
    all = every && mixing;
    active = std::clamp (which, 0, laneCount() - 1);
    markers = s.tracks.empty() ? std::vector<edit::Marker>() : s.markers();
    rate = s.rate();
    length = s.length();
    dragSplit = 0;
    dragMarker = dragClip = -1;
    selA = std::min (selA, limit());
    selB = std::min (selB, limit());
    cursor = std::min (cursor, limit());
    setScroll (scroll);
    if (fitted) per = widest();
    setView (from, per);
}
double WaveView::base() const { return common > 0 ? common : std::clamp ((double) (height() - kHead) / std::max (1, laneCount()), 72.0, 98.0); }
double WaveView::laneHeight (int i) const
{
    if (i >= 0 && i < laneCount()) if (const auto it = own.find (lanes[(size_t) i].id); it != own.end()) return it->second;
    return base();
}
double WaveView::laneTop (int i) const
{
    double y = kHead - scroll;
    for (int k = 0; k < i; ++k) y += laneHeight (k);
    return y;
}
int WaveView::laneAt (double y) const
{
    if (y < kHead) return -1;
    for (int i = 0; i < laneCount(); ++i) if (y < laneTop (i + 1)) return i;
    return laneCount();
}
int WaveView::scrollMost() const { return mixing ? std::max (0, (int) std::ceil (laneTop (laneCount()) + scroll) - height()) : 0; }
void WaveView::heightsDone()
{
    setScroll (scroll);
    setView (from, per);                              // les tetes et la barre suivent
    emit heightsChanged();
}
void WaveView::setHeights (int h)
{
    common = h <= 0 ? 0 : std::clamp (h, kShortest, kTallest);
    own.clear();
    squeezed = 0;
    heightsDone();
}
void WaveView::setHeight (int lane, int h)
{
    if (lane < 0 || lane >= laneCount()) return;
    own[lanes[(size_t) lane].id] = std::clamp (h, kShortest, kTallest);
    squeezed = 0;
    heightsDone();
}
void WaveView::stretch (double by, double y)
{
    if (! mixing) return;
    const int lane = std::clamp (laneAt (y < 0 ? kHead : y), 0, laneCount() - 1);
    const double inside = y < 0 ? 0 : (y - laneTop (lane)) / laneHeight (lane);
    common = (int) std::clamp (std::lround (base() * by + (by > 1 ? 0.5 : -0.5)), (long) kShortest, (long) kTallest);
    for (auto& [id, h] : own) h = (int) std::clamp (std::lround (h * by), (long) kShortest, (long) kTallest);
    squeezed = 0;
    if (y >= 0) setScroll ((int) std::lround (laneTop (lane) + scroll + inside * laneHeight (lane) - y));
    heightsDone();
}
void WaveView::fitHeights (bool tall)
{
    const int want = tall ? 2 : 1;
    if (squeezed == want) { common = commonBefore; own = ownBefore; squeezed = 0; }
    else
    {
        if (squeezed == 0) { commonBefore = common; ownBefore = own; }
        common = tall ? kTallest : kShortest;
        own.clear();
        squeezed = want;
    }
    heightsDone();
}
double WaveView::zoomed() const
{
    const double most = std::log (widest());
    return most < 1e-6 ? 0 : std::clamp ((most - std::log (std::max (1.0, per))) / most, 0.0, 1.0);
}
void WaveView::setZoomed (double z) { zoom (std::pow (widest(), 1 - std::clamp (z, 0.0, 1.0)) / per); }
int WaveView::timeRoom() const { return (int) std::min (1e9, std::max (0.0, std::ceil ((double) total() / per - width() - 0.5))); }
void WaveView::setScroll (int y) { scroll = std::clamp (y, 0, scrollMost()); update(); }
QColor trackColor (int n)
{
    static const QColor light[] = { { 124, 58, 220 }, { 0, 118, 178 }, { 196, 82, 0 }, { 18, 130, 76 }, { 205, 48, 104 }, { 146, 106, 0 }, { 62, 92, 215 }, { 98, 112, 20 } };
    static const QColor vivid[] = { { 200, 160, 255 }, { 120, 214, 255 }, { 255, 158, 77 }, { 90, 232, 160 }, { 255, 150, 184 }, { 255, 224, 110 }, { 160, 184, 255 }, { 216, 228, 130 } };
    static const QColor dark[] = { { 165, 107, 255 }, { 92, 200, 255 }, { 255, 133, 51 }, { 76, 195, 138 }, { 255, 122, 162 }, { 255, 209, 92 }, { 120, 150, 255 }, { 190, 200, 120 } };
    return (T::look == T::Look::light ? light : T::look == T::Look::contrast ? vivid : dark)[(size_t) std::max (0, n) % 8];
}
double WaveView::widest() const { return std::max (1.0, (double) total() / std::max (1, width())); }
void WaveView::setView (double f, double p)
{
    per = std::clamp (p, std::min (1.0, widest()), std::max (widest(), takeFrames >= 0 ? rate * 30 / std::max (1, width()) : 0.0));
    if (takeFrames < 0) fitted = per >= widest() * 0.9999;
    from = std::clamp (f, 0.0, std::max (0.0, (double) total() - per * width()));
    refreshLanes();
    update();
    emit viewChanged();
}
void WaveView::showAll() { setView (0, widest()); }
void WaveView::zoomToSelection()
{
    if (! hasSelection()) return;
    const double p = std::max (1.0, (double) (selB - selA) / (width() * 0.8));
    setView (0.5 * (double) (selA + selB) - 0.5 * width() * p, p);
}
void WaveView::zoom (double by, double x)
{
    if (x < 0) x = xOf (cursor) >= 0 && xOf (cursor) <= width() ? xOf (cursor) : 0.5 * width();
    const double fixed = from + x * per, p = std::clamp (per * by, std::min (1.0, widest()), widest());
    setView (fixed - x * p, p);
}
edit::Frames WaveView::at (double x) const { return std::clamp<edit::Frames> (std::llround (from + x * per), 0, limit()); }
void WaveView::select (edit::Frames a, edit::Frames b)
{
    selA = std::clamp<edit::Frames> (std::min (a, b), 0, limit());
    selB = std::clamp<edit::Frames> (std::max (a, b), 0, limit());
    update();
}
void WaveView::setCursor (edit::Frames c, bool follow)
{
    cursor = std::clamp<edit::Frames> (c, 0, limit());
    if (follow && ! pressed && (xOf (cursor) < 0 || xOf (cursor) > width() * 0.97)) setView ((double) cursor - 0.05 * width() * per, per);
    update();
}

void WaveView::setTake (edit::Frames at, edit::Frames frames, double rate, const std::vector<float>* low, const std::vector<float>* high)
{
    const bool fresh = takeFrames < 0;
    takeAt = at;
    takeFrames = frames;
    takeRate = std::max (1.0, rate);
    takeLow = low;
    takeHigh = high;
    takeLong = frames <= 0 ? 0 : std::llround ((double) frames * rate / takeRate);
    pressed = false;
    if (frames < 0) { if (fitted) per = widest(); setView (from, per); return; }
    if (fresh && length <= 0) setView (0, rate * 30 / std::max (1, width()));
    const double tip = xOf (takeAt + takeLong);       // le bout de la prise reste visible
    if (tip > width() * 0.95 || tip < 0) setView ((double) (takeAt + takeLong) - 0.6 * width() * per, per);
    else if (fresh) setView (from, per);
    else update();
}
void WaveView::reveal (edit::Frames a, edit::Frames b)
{
    if (xOf (a) >= 0 && xOf (b) <= width()) return;
    const double p = std::max (per, (double) (b - a) / (width() * 0.8));
    setView ((double) a - 0.1 * width() * p, p);
}
void WaveView::resizeEvent (QResizeEvent*) { setScroll (scroll); setView (from, fitted ? widest() : per); }

void WaveView::drawTake (QPainter& g, double h)
{
    const int w = width();
        if (takeFrames < 0 || takeLow == nullptr) return;
        const double x1 = xOf (takeAt), x2 = std::max (x1 + 2, xOf (takeAt + takeLong)), mid = 0.5 * h;
        g.setRenderHint (QPainter::Antialiasing, false);
        g.fillRect (QRectF (x1, 0, x2 - x1, h), T::pick ({ 58, 24, 30 }, { 252, 220, 222 }, { 84, 0, 10 }));
        g.setPen (T::pick ({ 255, 122, 122 }, { 205, 40, 48 }, { 255, 160, 160 }));
        const double bins = per * takeRate / rate / edit::Peaks::kBin;          // cretes par point d'ecran
        const size_t have = std::min (takeLow->size(), takeHigh->size());
        for (int x = std::max (0, (int) x1); x < std::min ((double) w, x2); ++x)
        {
            const double p = (x - x1) * bins;
            float lo = 0, hi = 0;
            for (size_t k = (size_t) std::max (0.0, p), end = std::max (k + 1, (size_t) std::max (0.0, p + bins)); k < end && k < have; ++k) { lo = std::min (lo, (*takeLow)[k]); hi = std::max (hi, (*takeHigh)[k]); }
            g.drawLine (QPointF (x, mid - std::min (1.0f, hi) * 0.47 * h), QPointF (x, mid - std::max (-1.0f, lo) * 0.47 * h + 1));
        }
        g.fillRect (QRectF (x1 - 1, 0, 2, h), QColor (229, 56, 59));
        g.fillRect (QRectF (x2 - 1, 0, 2, h), T::text);
}
void WaveView::drawFade (QPainter& g, double h, const FadeLine& fadeLine)
{
    if (fadeLine.b > fadeLine.a)
    {
        g.setRenderHint (QPainter::Antialiasing);
        const double x1 = xOf (fadeLine.a), x2 = xOf (fadeLine.b);
        QPainterPath line;
        for (int i = 0; i <= 60; ++i)
        {
            const double t = i / 60.0, y = h - 4 - (h - 8) * edit::shape (fadeLine.out ? 1 - t : t, fadeLine.curve);
            i == 0 ? line.moveTo (x1, y) : line.lineTo (x1 + t * (x2 - x1), y);
        }
        g.setPen (QPen (T::text, 2));
        g.drawPath (line);
        g.setRenderHint (QPainter::Antialiasing, false);
    }
}
// Plusieurs pistes : chaque son est un cadre a la couleur de sa piste, le vide reste sombre
void WaveView::drawLanes (QPainter& g)
{
    g.resetTransform();
    const int w = width(), H = height();
    QFont strong = font();
    strong.setPixelSize (12);
    strong.setWeight (QFont::DemiBold);
    g.setFont (strong);
    g.setClipRect (0, kHead, w, H - kHead);
    const double a = xOf (selA), b = xOf (selB);
    for (int i = 0; i < laneCount(); ++i)
    {
        Lane& l = lanes[(size_t) i];
        const double y = laneTop (i), tall = laneHeight (i), h = tall - 2;
        if (y + tall < kHead || y > H) continue;
        const bool mine = i == active || all || l.picked;
        g.fillRect (QRectF (0, y, w, h), i == active ? T::pick ({ 24, 24, 30 }, { 234, 234, 241 }, { 0, 0, 0 }) : T::bar);
        if (l.stale) { l.cache = audio::columns (l.sound, from, per, w, l.reader.get()); l.stale = false; }
        QColor c = trackColor (l.color);
        if (l.quiet) c.setAlphaF (0.35f);
        for (size_t k = 0; k < l.clips.size(); ++k)
        {
            const edit::Part& p = l.clips[k].part;
            const double x1 = dragSplit > 0 && (int) k == dragSplit && i == active && moved ? dragX : xOf (p.a), x2 = (int) k + 1 == dragSplit && i == active && moved ? dragX : xOf (p.b);
            if (l.clips[k].empty || x2 < 0 || x1 > w) continue;
            const bool leaving = i == active && (int) k == dragClip && moved;
            g.setOpacity (leaving ? 0.35 : 1);
            const QRectF box (x1 + 0.5, y + 3.5, std::max (2.0, x2 - x1 - 1.5), h - 7);
            g.setRenderHint (QPainter::Antialiasing);
            g.setPen (Qt::NoPen);
            g.setBrush (T::pick ({ 31, 31, 39 }, { 252, 252, 254 }, { 20, 20, 26 }));
            g.drawRoundedRect (box, 5, 5);
            if (hasSelection() && mine) g.fillRect (QRectF (std::max (a, x1), box.top(), std::min (b, x2) - std::max (a, x1), box.height()).intersected (box), QColor (255, 102, 0, 41));
            g.setRenderHint (QPainter::Antialiasing, false);
            const double mid = box.center().y(), half = box.height() * 0.46;
            QVector<QLineF> plain, chosen;
            for (int x = std::max (0, (int) x1 + 1); x < std::min ({ (double) w, x2 - 1, (double) l.cache.size() }); ++x)
            {
                const auto& v = l.cache[(size_t) x];
                if (! v.any) continue;
                const double top = mid - std::clamp (std::max (v.high[0], v.high[1]), -1.0f, 1.0f) * half, low = mid - std::clamp (std::min (v.low[0], v.low[1]), -1.0f, 1.0f) * half;
                (hasSelection() && mine && x >= a && x < b ? chosen : plain) << QLineF (x, top, x, std::max (low, top + 1));
            }
            g.setPen (c);
            g.drawLines (plain);
            g.setPen (T::orangeText);
            g.drawLines (chosen);
            g.setRenderHint (QPainter::Antialiasing);
            const bool whole = i == active && selA == p.a && selB == p.b;
            g.setPen (QPen (whole ? QColor (T::orange) : c, whole ? 2 : 1));
            g.setBrush (Qt::NoBrush);
            g.drawRoundedRect (box, 5, 5);
            const QString n = p.name.empty() ? l.name : QString::fromStdString (p.name);
            const double left = std::max (0.0, x1) + 6, room = std::min ((double) w, x2) - left - 6;
            if (room > 26)
            {
                const QString words = g.fontMetrics().elidedText (n, Qt::ElideRight, (int) room - 12);
                g.setPen (Qt::NoPen);
                g.setBrush (whole ? QColor (T::orange) : T::pick ({ 20, 20, 24, 204 }, { 236, 236, 243, 225 }, { 0, 0, 0, 225 }));
                g.drawRoundedRect (QRectF (left, y + 7, g.fontMetrics().horizontalAdvance (words) + 12, 20), 4, 4);
                g.setPen (whole ? QColor (T::onOrange) : l.quiet ? QColor (T::dim) : QColor (T::text));
                g.drawText (QRectF (left + 6, y + 7, room, 20), Qt::AlignVCenter | Qt::AlignLeft, words);
            }
        }
        g.setOpacity (1);
        g.setRenderHint (QPainter::Antialiasing, false);
        if (hasSelection() && mine)
        {
            g.fillRect (QRectF (a, y, b - a, h), QColor (255, 102, 0, 20));
            for (double x : { a, b }) g.fillRect (QRectF (x - 1, y, 2, h), T::orange);
        }
        if (const auto f = fades.find (i); mine || f != fades.end()) { g.save(); g.translate (0, y); drawFade (g, h, f != fades.end() ? f->second : fadeLine); g.restore(); }
        if (i == active && takeFrames >= 0) { g.save(); g.translate (0, y); drawTake (g, h); g.restore(); }
    }
    g.setRenderHint (QPainter::Antialiasing, false);
    const double bottom = std::min ((double) H, laneTop (laneCount()));
    for (size_t i = 0; i < markers.size(); ++i)
    {
        const QRectF f = flag (i);
        g.fillRect (QRectF (f.left(), kHead, 2, f.bottom() - kHead), markerBlue);
        g.fillRect (f, markerBlue);
        g.setPen (T::onOrange);
        g.drawText (f.adjusted (7, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (QString::fromStdString (markers[i].name), Qt::ElideRight, (int) f.width() - 10));
    }
    g.fillRect (QRectF (xOf (cursor) - 1, kHead, 2, bottom - kHead), T::text);
    if (dragClip >= 0 && moved)
    {
        const Lane& l = lanes[(size_t) active];
        const edit::Part& p = parts()[(size_t) dragClip];
        const double x = xOf (clipTo), y = laneTop (clipLane), tall = laneHeight (clipLane), wide = std::max (4.0, (double) (p.b - p.a) / per), high = std::min (tall, H - y);
        g.setRenderHint (QPainter::Antialiasing);
        g.setPen (QPen (T::orange, 2));
        g.setBrush (QColor (255, 102, 0, 60));
        g.drawRoundedRect (QRectF (x + 1, y + 3, wide - 2, high - 8), 5, 5);
        const QString words = (p.name.empty() ? l.name : QString::fromStdString (p.name)) + "  " + clockText (clipTo, rate) + (clipLane >= laneCount() ? "  " + tr ("New track") : QString());
        const double box = g.fontMetrics().horizontalAdvance (words) + 16, left = std::clamp (x + 6, 0.0, std::max (0.0, w - box));
        g.setPen (Qt::NoPen);
        g.setBrush (T::orange);
        g.drawRoundedRect (QRectF (left, y + 7, box, 20), 4, 4);
        g.setPen (T::onOrange);
        g.drawText (QRectF (left + 8, y + 7, box, 20), Qt::AlignVCenter | Qt::AlignLeft, words);
    }
    if (dropPlace >= 0)
    {
        const double x = xOf (dropPlace), tall = laneHeight (dropTo), y = dropTo >= laneCount() ? std::min (laneTop (dropTo), H - 38.0) : laneTop (dropTo);       // une piste neuve : toujours en vue
        if (dropTo >= laneCount()) { g.setPen (QPen (T::orange, 2, Qt::DashLine)); g.drawRect (QRectF (1, y + 2, w - 2, std::max (30.0, std::min (tall, H - y) - 4))); }
        g.fillRect (QRectF (x - 2, y, 4, tall), T::orange);
        g.setRenderHint (QPainter::Antialiasing);
        const QString words = dropWords + "  " + clockText (dropPlace, rate, false);
        const double wide = g.fontMetrics().horizontalAdvance (words) + 24, left = x + 12 + wide > w ? x - 12 - wide : x + 12;
        g.setPen (Qt::NoPen);
        g.setBrush (T::orange);
        g.drawRoundedRect (QRectF (left, y + 6, wide, 26), 6, 6);
        g.setPen (T::onOrange);
        g.drawText (QRectF (left + 12, y + 6, wide, 26), Qt::AlignVCenter | Qt::AlignLeft, words);
    }
}
edit::Frames WaveView::snapped (edit::Frames start, edit::Frames size) const
{
    std::vector<edit::Frames> places { 0, cursor };
    for (const edit::Marker& m : markers) places.push_back (m.at);
    for (size_t i = 0; i < lanes.size(); ++i)
        for (size_t k = 0; k < lanes[i].clips.size(); ++k)
            if (! lanes[i].clips[k].empty && ! ((int) i == active && (int) k == dragClip)) { places.push_back (lanes[i].clips[k].part.a); places.push_back (lanes[i].clips[k].part.b); }
    double best = 8;
    edit::Frames found = start;
    for (edit::Frames p : places)
        for (edit::Frames to : { p, p - size })
            if (const double d = std::abs ((double) (to - start)) / per; to >= 0 && d < best) { best = d; found = to; }
    return found;
}
int WaveView::tagAt (QPointF p) const
{
    if (! mixing || laneAt (p.y()) != active) return -1;
    const double y = p.y() - laneTop (active);
    if (y < 5 || y > 29) return -1;
    QFont f = font();
    f.setPixelSize (12);
    f.setWeight (QFont::DemiBold);
    const Lane& l = lanes[(size_t) active];
    for (size_t k = 0; k < l.clips.size(); ++k)
    {
        const edit::Part& c = l.clips[k].part;
        const double left = std::max (0.0, xOf (c.a)) + 6, room = std::min ((double) width(), xOf (c.b)) - left - 6;
        if (l.clips[k].empty || room <= 26) continue;
        const double wide = std::min (room, QFontMetrics (f).horizontalAdvance (c.name.empty() ? l.name : QString::fromStdString (c.name)) + 12.0);
        if (p.x() >= left && p.x() <= left + wide) return (int) k;
    }
    return -1;
}

void WaveView::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    const int w = width(), h = height() - top();
    // la regle
    QFont f = font();
    f.setPixelSize (12);
    g.setFont (f);
    if (total() > 0)
    {
        static const double steps[] = { 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600 };
        double step = 3600;
        for (double s : steps) if (s * rate / per >= 90) { step = s; break; }
        for (qint64 i = (qint64) std::floor (from / rate / step); ; ++i)
        {
            const double x = (i * step * rate - from) / per;
            if (x > w || (i * step * rate > (double) total() && takeFrames < 0)) break;
            if (x < -90) continue;
            g.setPen (T::edge);
            g.drawLine (QPointF (x, 4), QPointF (x, ruler() - 2));
            g.setPen (T::soft);
            g.drawText (QPointF (x + 5, 17), clockText (std::llround (i * step * rate), rate, step < 1));
        }
    }
    g.setRenderHint (QPainter::Antialiasing);
    QFont strong = f;
    strong.setWeight (QFont::DemiBold);
    g.setFont (strong);
    if (top() > ruler())
        for (size_t i = 0; i < parts().size(); ++i)
        {
            const double x1 = std::max (0.0, xOf (parts()[i].a) + (parts()[i].a > 0 ? 1 : 0)), x2 = std::min ((double) w, xOf (parts()[i].b) - 1);
            if (x2 <= x1) continue;
            const bool chosen = selA == parts()[i].a && selB == parts()[i].b;
            g.setPen (Qt::NoPen);
            g.setBrush (chosen ? T::orange : T::button);
            g.drawRoundedRect (QRectF (x1, ruler(), x2 - x1, kBand - 4), 5, 5);
            g.setPen (chosen ? T::onOrange : T::text);
            if (x2 - x1 > 24) g.drawText (QRectF (x1 + 9, ruler(), x2 - x1 - 14, kBand - 4), Qt::AlignVCenter | Qt::AlignLeft,
                                          g.fontMetrics().elidedText (partName (parts()[i], i), Qt::ElideRight, (int) (x2 - x1 - 14)));
        }
    g.translate (0, top());
    QPainterPath frame;
    frame.addRoundedRect (QRectF (0, 0, w, h), 6, 6);
    g.fillPath (frame, T::bar);
    g.setClipPath (frame);
    if (mixing) return drawLanes (g);
    if (length <= 0) return drawTake (g, h);

    const double a = xOf (selA), b = xOf (selB);
    if (hasSelection()) g.fillRect (QRectF (a, 0, b - a, h), QColor (255, 102, 0, 41));
    const int sides = sound().channels > 1 ? 2 : 1;
    const double lane = (double) h / sides;
    Lane& only = lanes.front();
    const auto& cache = only.cache;
    if (only.stale) { only.cache = audio::columns (only.sound, from, per, w, only.reader.get()); only.stale = false; }
    g.setRenderHint (QPainter::Antialiasing, false);
    QVector<QLineF> plain, chosen;
    for (int c = 0; c < sides; ++c)
    {
        const double mid = (c + 0.5) * lane, half = 0.47 * lane;
        for (int x = 0; x < (int) cache.size() && x < w; ++x)
            if (const auto& k = cache[(size_t) x]; k.any)
            {
                const double top = mid - std::clamp (k.high[c], -1.0f, 1.0f) * half, low = mid - std::clamp (k.low[c], -1.0f, 1.0f) * half;
                (hasSelection() && x >= a && x < b ? chosen : plain) << QLineF (x, top, x, std::max (low, top + 1));
            }
    }
    g.setPen (violet());
    g.drawLines (plain);
    g.setPen (T::orangeText);
    g.drawLines (chosen);
    if (sides == 2) { g.setPen (T::line); g.drawLine (QPointF (0, lane), QPointF (w, lane)); }
    g.setPen (T::soft);
    g.setFont (strong);
    if (sides == 2) { g.drawText (QPointF (10, 18), "L"); g.drawText (QPointF (10, lane + 18), "R"); }

    g.setPen (QPen (T::text, 2, Qt::DashLine));
    for (size_t i = 1; i < parts().size(); ++i)
        if (const double x = (int) i == dragSplit && moved ? dragX : xOf (parts()[i].a); x >= 0 && x <= w) g.drawLine (QPointF (x, 0), QPointF (x, h));
    if (hasSelection())
    {
        g.setPen (QPen (T::orange, 2));
        for (double x : { a, b }) g.drawLine (QPointF (x, 0), QPointF (x, h));
    }
    drawFade (g, h, fadeLine);
    for (size_t i = 0; i < markers.size(); ++i)
    {
        const QRectF f = flag (i).translated (0, -top());
        g.fillRect (QRectF (f.left(), 0, 2, h), markerBlue);
        g.fillRect (f, markerBlue);
        g.setPen (T::onOrange);
        g.drawText (f.adjusted (7, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (QString::fromStdString (markers[i].name), Qt::ElideRight, (int) f.width() - 10));
    }
    g.fillRect (QRectF (xOf (cursor) - 1, 0, 2, h), T::text);
    drawTake (g, h);
    if (dropPlace >= 0)
    {
        const double x = xOf (dropPlace);
        g.fillRect (QRectF (x - 2, 0, 4, h), T::orange);
        g.setRenderHint (QPainter::Antialiasing);
        const QString time = clockText (dropPlace, rate, false);
        const double wide = std::max (g.fontMetrics().horizontalAdvance (dropWords), 80) + 28, left = x + 14 + wide > w ? x - 14 - wide : x + 14;
        g.setPen (Qt::NoPen);
        g.setBrush (T::orange);
        g.drawRoundedRect (QRectF (left, h * 0.34, wide, 50), 6, 6);
        g.setPen (T::onOrange);
        g.drawText (QPointF (left + 14, h * 0.34 + 21), dropWords);
        g.drawText (QPointF (left + 14, h * 0.34 + 39), QObject::tr ("at %1").arg (time));
    }
}

int WaveView::top() const { return mixing ? kHead : parts().size() > 1 || (! parts().empty() && ! parts().front().name.empty()) ? ruler() + kBand : ruler(); }
int WaveView::partAt (double x) const
{
    const edit::Frames p = at (x);
    int found = 0;
    for (size_t i = 0; i < parts().size(); ++i) if (parts()[i].a <= p) found = (int) i;
    return found;
}
int WaveView::splitAt (double x) const
{
    int found = 0;
    double best = 6;
    const auto& clips = lanes[(size_t) active].clips;
    for (size_t i = 1; i < parts().size(); ++i) if (const double d = std::abs (xOf (parts()[i].a) - x); d < best && ! (mixing && (clips[i].empty || clips[i - 1].empty))) { best = d; found = (int) i; }
    return found;
}
QRectF WaveView::flag (size_t i) const
{
    QFont f = font();
    f.setPixelSize (12);
    f.setWeight (QFont::DemiBold);
    const double x = (int) i == dragMarker && moved ? dragX : xOf (markers[i].at);
    const double w = std::min (160, QFontMetrics (f).horizontalAdvance (QString::fromStdString (markers[i].name)) + 16);
    return { x - 1, mixing ? std::min ((double) height(), laneTop (laneCount())) - 24 : (double) height() - 32, w, 22 };
}
int WaveView::markerAt (QPointF p) const
{
    for (int i = (int) markers.size() - 1; i >= 0; --i) if (flag ((size_t) i).contains (p)) return i;
    return -1;
}
void WaveView::contextMenuEvent (QContextMenuEvent* e)
{
    if ((length <= 0 && ! mixing) || pressed || takeFrames >= 0) return;
    emit touched();
    if (const int m = markerAt (e->pos()); m >= 0) { emit markerMenu (m, e->globalPos()); return; }
    if (mixing)
    {
        const int l = laneAt (e->pos().y());
        if (l < 0) return;
        if (l < laneCount() && l != active) emit laneChosen (l);
        if (l >= laneCount() || edit::inHole (sound(), at (e->pos().x()))) { emit emptyMenu (l, at (e->pos().x()), e->globalPos()); return; }
    }
    if (const int s = splitAt (e->pos().x()); s > 0) emit partMenu (s, parts()[(size_t) s].a, e->globalPos());
    else { const int p = partAt (e->pos().x()); emit partMenu (p, parts()[(size_t) p].a, e->globalPos()); }
}

int WaveView::edgeAt (double x) const
{
    if (! hasSelection()) return 0;
    const double a = std::abs (x - xOf (selA)), b = std::abs (x - xOf (selB));
    return std::min (a, b) > 6 ? 0 : a < b ? 1 : 2;
}
// Jusqu'ici : depuis le bord le plus loin de la selection, ou depuis le curseur
void WaveView::extend (edit::Frames p)
{
    anchor = ! hasSelection() ? cursor : p < (selA + selB) / 2 ? selB : selA;
    select (anchor, p);
    moved = true;
}
void WaveView::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || limit() <= 0 || takeFrames >= 0) return;
    emit touched();
    pressedX = e->position().x();
    pressed = true;
    moved = false;
    dragX = pressedX;
    dragMarker = markerAt (e->position());
    if (dragMarker >= 0) return;
    if (const int l = laneAt (e->position().y()); mixing && l >= 0 && l < laneCount() && l != active) emit laneChosen (l);     // les outils agissent sur elle
    body = panning = shifted = false;
    if (mode_ == move && (e->modifiers() & Qt::ShiftModifier)) { shifted = true; dragClip = -1; dragSplit = 0; anchor = at (pressedX); return; }
    const int tag = tagAt (e->position());
    const bool inBand = mixing ? tag >= 0 : e->position().y() < top() && top() > ruler() && e->position().y() >= ruler();
    dragClip = -1;
    if (tag >= 0)                                     // le nom d'un son : un clic le choisit, le glisser le deplace
    {
        dragClip = tag;
        dragSplit = 0;
        clipGrab = at (pressedX) - parts()[(size_t) tag].a;
        return;
    }
    const int edge = inBand ? 0 : edgeAt (pressedX);
    dragSplit = edge == 0 && ! (e->modifiers() & Qt::ShiftModifier) ? splitAt (pressedX) : 0;
    if (dragSplit > 0) { anchor = at (pressedX); return; }
    if (inBand)                                       // un clic sur le nom : toute la partie
    {
        const auto p = parts()[(size_t) (mixing ? tag : partAt (pressedX))];
        pressed = false;
        select (p.a, p.b);
        setCursor (p.a);
        emit cursorMoved();
        emit selected();
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier) { extend (at (pressedX)); emit selecting(); }
    else if (edge != 0) { anchor = edge == 1 ? selB : selA; moved = true; }
    else if (mode_ == move)
    {
        anchor = at (pressedX);
        panned = e->position();
        if (mixing && laneAt (e->position().y()) == active && ! edit::inHole (sound(), anchor))               // n'importe ou sur le son
        {
            body = true;
            dragClip = partAt (pressedX);
            clipGrab = anchor - parts()[(size_t) dragClip].a;
        }
        else panning = true;
    }
    else anchor = at (pressedX);
}
void WaveView::mouseMoveEvent (QMouseEvent* e)
{
    const double x = e->position().x();
    if (! pressed)
    {
        const int l = laneAt (e->position().y());
        const Qt::CursorShape plain = e->position().y() < top() ? Qt::ArrowCursor : mode_ == range ? Qt::IBeamCursor
                                    : mixing ? (l >= 0 && l < laneCount() && ! edit::inHole (lanes[(size_t) l].sound, at (x)) ? Qt::OpenHandCursor : Qt::ArrowCursor) : fitted ? Qt::ArrowCursor : Qt::OpenHandCursor;
        QWidget::setCursor (tagAt (e->position()) >= 0 ? Qt::OpenHandCursor : markerAt (e->position()) >= 0 ? Qt::PointingHandCursor : e->position().y() >= top() && edgeAt (x) != 0 ? Qt::SizeHorCursor
                            : e->position().y() >= ruler() && splitAt (x) > 0 ? Qt::SplitHCursor : plain);
        return;
    }
    if (! moved && std::abs (x - pressedX) < 4 && (dragClip < 0 || laneAt (e->position().y()) == active)) return;                               // une main qui tremble ne selectionne pas
    moved = true;
    if (panning)                                      // la vue suit la main
    {
        QWidget::setCursor (Qt::ClosedHandCursor);
        const QPointF by = e->position() - panned;
        panned = e->position();
        if (by.x() != 0) setView (from - by.x() * per, per);
        if (const int y = (int) std::lround (by.y()); y != 0) emit laneScroll (-y);
        return;
    }
    if (dragClip >= 0)
    {
        if (x < 0 || x > width()) setView (from + (x < 0 ? x : x - width()) * per * 0.2, per);
        const edit::Part& p = parts()[(size_t) dragClip];
        clipTo = std::max<edit::Frames> (0, std::llround (from + x * per) - clipGrab);
        if (! (e->modifiers() & Qt::ControlModifier)) clipTo = snapped (clipTo, p.b - p.a);                 // Cmd : sans coller
        clipLane = std::clamp (laneAt (e->position().y()), 0, std::min (laneCount(), edit::kTracks - 1));
        QWidget::setCursor (Qt::ClosedHandCursor);
        update();
        return;
    }
    if (dragMarker >= 0 || dragSplit > 0) { dragX = std::clamp (x, 0.0, (double) width()); update(); return; }
    if (x < 0 || x > width()) setView (from + (x < 0 ? x : x - width()) * per * 0.2, per);
    select (anchor, at (x));
    emit selecting();
}
void WaveView::mouseReleaseEvent (QMouseEvent* e)
{
    if (! pressed || e->button() != Qt::LeftButton) return;
    pressed = false;
    if (dragClip >= 0)
    {
        const int k = std::exchange (dragClip, -1);
        const edit::Part p = parts()[(size_t) k];
        const bool gone = std::exchange (moved, false);
        update();
        if (gone) { if (clipLane != active || clipTo != p.a) emit clipMoved (k, clipLane, clipTo); return; }
        if (body)                                     // un simple clic sur le son : le curseur, rien n'est choisi
        {
            select (0, 0);
            setCursor (anchor);
            emit cursorMoved();
            emit selected();
            return;
        }
        select (p.a, p.b);
        setCursor (p.a);
        emit cursorMoved();
        emit selected();
        return;
    }
    if (dragMarker >= 0 || dragSplit > 0)
    {
        const int m = std::exchange (dragMarker, -1), s = std::exchange (dragSplit, 0);
        const bool drop = std::exchange (moved, false);
        update();
        if (drop && m >= 0) { emit markerMoved (m, at (dragX)); return; }
        if (drop) { emit splitMoved (parts()[(size_t) s].a, at (dragX)); return; }
        if (m >= 0) anchor = markers[(size_t) m].at;                            // un simple clic : le curseur y va
    }
    if (panning && moved) { panning = false; return; }
    panning = false;
    if (shifted && ! moved) extend (at (pressedX));
    shifted = false;
    if (! moved) { select (0, 0); setCursor (anchor); }
    else if (hasSelection()) setCursor (selA);
    emit cursorMoved();
    emit selected();
}
void WaveView::mouseDoubleClickEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || length <= 0 || takeFrames >= 0) return;
    if (const int m = markerAt (e->position()); m >= 0) { emit renameMarker (m); return; }
    if (mixing)
    {
        if (const int t = tagAt (e->position()); t >= 0) { emit renamePart (t); return; }
        if (laneAt (e->position().y()) != active || edit::inHole (sound(), at (e->position().x()))) return;
    }
    if (top() > ruler() && e->position().y() >= ruler() && e->position().y() < top()) { emit renamePart (partAt (e->position().x())); return; }
    const auto [a, b] = edit::pieceAround (sound(), at (e->position().x()));
    select (a, b);
    setCursor (a);
    emit cursorMoved();
    emit selected();
}
// AE5a : la molette parcourt les pistes ; Shift, ou de cote : le temps ; Cmd : la largeur ; Option : la hauteur
void WaveView::wheelEvent (QWheelEvent* e)
{
    e->accept();
    if (limit() <= 0) return;
    const QPointF step = e->angleDelta(), px = e->pixelDelta().isNull() ? 0.5 * step : QPointF (e->pixelDelta());
    const bool side = std::abs (step.x()) > std::abs (step.y());
    const double turn = side ? step.x() : step.y();   // Shift ou Option : certains systemes echangent les deux axes
    if (e->modifiers() & Qt::ControlModifier) return zoom (std::pow (2.0, -turn / 240.0), e->position().x());
    if (e->modifiers() & Qt::AltModifier) return stretch (std::pow (2.0, turn / 480.0), e->position().y());
    if (side || (e->modifiers() & Qt::ShiftModifier) || ! mixing) return setView (from - (side ? px.x() : px.y()) * per, per);
    emit laneScroll ((int) -std::lround (px.y()));
}
bool WaveView::event (QEvent* e)
{
    if (e->type() == QEvent::NativeGesture)           // pincer sur un trackpad de Mac
        if (auto* g = static_cast<QNativeGestureEvent*> (e); g->gestureType() == Qt::ZoomNativeGesture)
        {
            zoom (1 / std::max (0.2, 1 + g->value()), g->position().x());
            return true;
        }
    return QWidget::event (e);
}

// ------------------------------------------------------------------------------------------------ le son entier
OverviewBar::OverviewBar (WaveView& w, QWidget* parent) : QWidget (parent), wave (w)
{
    setFixedHeight (44);
    setToolTip (tr ("The whole sound. Drag the frame to move around."));
    setAccessibleName (tr ("Whole sound"));
    connect (&w, &WaveView::viewChanged, this, QOverload<>::of (&QWidget::update));
}
void OverviewBar::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    QPainterPath frame;
    frame.addRoundedRect (rect(), 6, 6);
    g.fillPath (frame, T::bar);
    const double length = (double) sound.length();
    if (length <= 0) return;
    if ((int) cache.size() != width()) cache = audio::columns (sound, 0, length / width(), width(), nullptr);
    g.setRenderHint (QPainter::Antialiasing, false);
    g.setPen (violetSoft());
    for (int x = 0; x < width(); ++x)
        if (const auto& k = cache[(size_t) x]; k.any)
        {
            const float top = std::clamp (std::max (k.high[0], k.high[1]), 0.0f, 1.0f), low = std::clamp (std::min (k.low[0], k.low[1]), -1.0f, 0.0f);
            g.drawLine (QPointF (x, 22 - 20 * top), QPointF (x, 22 - 20 * low + 1));
        }
    g.setRenderHint (QPainter::Antialiasing);
    const double x = wave.viewFrom() / length * width(), w = std::max (8.0, wave.width() * wave.framesPerPixel() / length * width());
    g.setPen (QPen (T::text, 2));
    g.setBrush (T::pick ({ 240, 240, 245, 31 }, { 0, 0, 0, 20 }, { 255, 255, 255, 48 }));
    g.drawRoundedRect (QRectF (std::min (x, width() - w) + 1, 1, std::min (w, (double) width()) - 2, 42), 4, 4);
}
void OverviewBar::mousePressEvent (QMouseEvent* e)
{
    const double length = (double) sound.length(), wide = wave.width() * wave.framesPerPixel(), at = e->position().x() / width() * length;
    grab = at >= wave.viewFrom() && at <= wave.viewFrom() + wide ? at - wave.viewFrom() : wide / 2;
    mouseMoveEvent (e);
}
void OverviewBar::mouseMoveEvent (QMouseEvent* e)
{
    if (e->buttons() & Qt::LeftButton) wave.setView (e->position().x() / width() * (double) sound.length() - grab, wave.framesPerPixel());
}
