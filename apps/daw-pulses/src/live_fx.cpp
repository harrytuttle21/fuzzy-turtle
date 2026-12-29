// Fuzzy DAW Pulses — Live FX : voir live_fx.h. Licence : GPLv3.
#include "live_fx.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace L = fzfx::live;

namespace
{
const QColor kBack (16, 16, 20), kPanel (32, 32, 40), kDark (20, 20, 24), kButton (44, 44, 54), kRing (58, 58, 68), kText (240, 240, 245), kSoft (180, 180, 192), kGrey (102, 102, 112), kOrange (255, 102, 0);
constexpr int kMargin = 14, kGap = 6, kFamilyGap = 20, kLeds = 25;
constexpr double kTop = 26, kButtonH = 38, kHold = 78, kKnobW = 104, kKnobH = 112, kRow = 64;
const L::Info& info (int f) { return L::effects()[(size_t) f]; }
QString key (int f, int k) { return QString ("live/%1/%2").arg (info (f).id).arg (k); }
QFont sized (const QFont& base, int px, bool bold = false) { QFont f = base; f.setPixelSize (px); f.setBold (bold); return f; }
}

LiveFx::LiveFx (QWidget* parent) : QWidget (parent)
{
    setObjectName ("liveFx");
    setMouseTracking (false);
    setFocusPolicy (Qt::NoFocus);                    // Espace et les notes du clavier restent a l'appli
    QSettings s;
    const QString kept = s.value ("live/effect", info (fx).id).toString();
    for (int f = 0; f < L::kCount; ++f)
    {
        if (kept == info (f).id) fx = f;
        for (int k = 0; k < L::kKnobs; ++k)
            knobs[(size_t) f][(size_t) k] = std::clamp (s.value (key (f, k), info (f).knobs[(size_t) k].start).toFloat(), 0.0f, 1.0f);
    }
}

// ------------------------------------------------------------------------------------------------ les gestes
void LiveFx::choose (int f)
{
    if (f < 0 || f >= L::kCount || f == fx) return;
    on = sliding = false;
    fx = f;
    send();                                          // le premier est lache ; celui-ci ecoute deja (Stutter, Reverse)
    QSettings().setValue ("live/effect", info (fx).id);
    update();
}

void LiveFx::touch (float x)
{
    place = std::clamp (x, 0.0f, 1.0f);
    on = true;
    send();
    update();
}

void LiveFx::release()
{
    sliding = false;
    if (! on || hold) return;
    on = false;
    send();
    update();
}

void LiveFx::setHold (bool h)
{
    hold = h;
    if (! hold && ! sliding) release();
    update();
}

void LiveFx::letGo()
{
    hold = sliding = false;
    turning = -1;
    if (on)
    {
        on = false;
        send();
    }
    update();
}

void LiveFx::setKnob (int k, float v)
{
    float& now = knobs[(size_t) fx][(size_t) k];
    const int steps = info (fx).knobs[(size_t) k].steps;
    v = std::clamp (v, 0.0f, 1.0f);
    if (steps > 1) v = std::round (v * (float) (steps - 1)) / (float) (steps - 1);
    if (std::abs (v - now) < 1.0e-6f) return;
    now = v;
    QSettings().setValue (key (fx, k), v);
    if (set) set (fx, k, v);
    update();
}

void LiveFx::sendAll()
{
    for (int f = 0; f < L::kCount && set; ++f)
        for (int k = 0; k < L::kKnobs; ++k) set (f, k, knobs[(size_t) f][(size_t) k]);
    send();
}

// ------------------------------------------------------------------------------------------------ les places
// Une vue etroite : PITCH et MOD, puis PERFORM dessous (sinon les noms ne se lisent plus)
bool LiveFx::narrow() const { return width() < 620; }
QRectF LiveFx::effectRect (int f) const
{
    const bool two = narrow();
    const int from = two && f >= L::Stutter ? (int) L::Stutter : 0, count = two ? 4 : (int) L::kCount;
    const double hold = two && from > 0 ? 0 : kFamilyGap + kHold, gaps = two ? (from > 0 ? 3.0 * kGap : 2.0 * kGap + kFamilyGap) : 5.0 * kGap + 2 * kFamilyGap;
    const double one = std::max (20.0, (width() - 2.0 * kMargin - hold - gaps) / count);
    double x = kMargin;
    for (int k = from; k < f; ++k)
        x += one + (info (k).family != info (k + 1).family ? kFamilyGap : kGap);
    return { x, kTop + (from > 0 ? kRow : 0), one, kButtonH };
}
QRectF LiveFx::holdRect() const { return { width() - kMargin - kHold, kTop, kHold, kButtonH }; }
QRectF LiveFx::stripRect() const
{
    const double y = kTop + kButtonH + 40 + (narrow() ? kRow : 0);
    return { (double) kMargin, y, width() - 2.0 * kMargin, std::clamp (height() - y - kKnobH - 18, 44.0, 400.0) };
}
QRectF LiveFx::knobRect (int k) const
{
    const double one = std::min (kKnobW + 34, (width() - 2.0 * kMargin) / L::kKnobs), y = stripRect().bottom() + 14;
    return { (width() - one * L::kKnobs) / 2 + k * one, y, one, kKnobH };
}
float LiveFx::xAt (double px) const { const QRectF r = stripRect().adjusted (10, 0, -10, 0); return (float) std::clamp ((px - r.x()) / r.width(), 0.0, 1.0); }
int LiveFx::knobAt (const QPointF& p) const { for (int k = 0; k < L::kKnobs; ++k) if (knobRect (k).contains (p)) return k; return -1; }
int LiveFx::effectAt (const QPointF& p) const { for (int f = 0; f < L::kCount; ++f) if (effectRect (f).contains (p)) return f; return -1; }

// ------------------------------------------------------------------------------------------------ la souris
void LiveFx::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) return;
    last = e->position();
    if (stripRect().contains (last)) { sliding = true; touch (xAt (last.x())); }
    else if (holdRect().contains (last)) setHold (! hold);
    else if (const int f = effectAt (last); f >= 0) choose (f);
    else if (const int k = knobAt (last); k >= 0) { turning = k; exact = knobs[(size_t) fx][(size_t) k]; }
}
void LiveFx::mouseMoveEvent (QMouseEvent* e)
{
    if (sliding) touch (xAt (e->position().x()));
    else if (turning >= 0)
    {
        const QPointF d = e->position() - last;
        last = e->position();
        turn ((float) (d.x() - d.y()) / (e->modifiers() & Qt::ShiftModifier ? 1500.0f : 300.0f));   // comme les effets Fuzzy
    }
}
void LiveFx::mouseReleaseEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) return;
    turning = -1;
    if (sliding) release();
}
void LiveFx::mouseDoubleClickEvent (QMouseEvent* e)
{
    if (const int k = knobAt (e->position()); k >= 0 && e->button() == Qt::LeftButton) setKnob (k, info (fx).knobs[(size_t) k].start);
    else mousePressEvent (e);
}
void LiveFx::wheelEvent (QWheelEvent* e)
{
    const int k = knobAt (e->position());
    if (k < 0) { e->ignore(); return; }
    const float now = knobs[(size_t) fx][(size_t) k];
    const int steps = info (fx).knobs[(size_t) k].steps;
    if (turning != k || std::abs (exact - now) > 0.6f / (float) std::max (2, steps)) exact = now;
    turning = k;
    turn ((float) e->angleDelta().y() / 120.0f * (steps > 1 ? 1.0f / (float) (steps - 1) : e->modifiers() & Qt::ShiftModifier ? 0.01f : 0.05f));
    turning = k;
    e->accept();
}
void LiveFx::turn (float d)
{
    if (turning < 0) return;
    exact = std::clamp (exact + d, 0.0f, 1.0f);
    setKnob (turning, exact);
}
void LiveFx::hideEvent (QHideEvent* e)               // fermee, ou un autre onglet devant : le ruban est lache (HOLD garde l'effet)
{
    release();
    turning = -1;
    QWidget::hideEvent (e);
}
bool LiveFx::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)
    {
        auto* h = static_cast<QHelpEvent*> (e);
        const QString text = holdRect().contains (h->pos()) ? tr ("Hold: the effect stays when you let go of the strip. Click again: back to normal")
                             : stripRect().contains (h->pos()) ? QString (info (fx).note)
                             : knobAt (h->pos()) >= 0 ? tr ("Drag, or use the mouse wheel. Shift: finer. Double-click: default") : QString();
        text.isEmpty() ? QToolTip::hideText() : QToolTip::showText (h->globalPos(), text, this);
        return true;
    }
    return QWidget::event (e);
}

// ------------------------------------------------------------------------------------------------ le dessin
void LiveFx::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing, true);
    g.fillRect (rect(), kBack);
    const auto button = [&] (const QRectF& r, const QString& text, bool lit)
    {
        g.setPen (Qt::NoPen);
        g.setBrush (lit ? kOrange : kButton);
        g.drawRoundedRect (r, 6, 6);
        g.setPen (lit ? QColor (17, 17, 17) : kText);
        g.setFont (sized (font(), r.width() < 62 ? 11 : 13, true));
        g.drawText (r.adjusted (2, 0, -2, 0), Qt::AlignCenter, g.fontMetrics().elidedText (text, Qt::ElideRight, (int) r.width() - 4));
    };
    for (int f = 0; f < L::kCount; ++f)
    {
        const QRectF r = effectRect (f);
        if (f == 0 || info (f).family != info (f - 1).family)
        {
            g.setFont (sized (font(), 12, true));
            g.setPen (info (f).family == info (fx).family ? kOrange : kSoft);
            g.drawText (QRectF (r.x(), r.y() - 20, 160, 18), Qt::AlignLeft | Qt::AlignVCenter, L::kFamilies[info (f).family]);
        }
        button (r, info (f).name, f == fx);
    }
    button (holdRect(), "HOLD", hold);

    const QRectF s = stripRect(), track = s.adjusted (10, 0, -10, 0);
    const QRectF line (s.x(), s.y() - 34, s.width(), 30);
    g.setFont (sized (font(), 20, true));
    const QString said = on ? QString::fromStdString (L::say (fx, place, knobs[(size_t) fx][0])) : QStringLiteral ("Normal");
    g.setPen (on ? kOrange : kGrey);
    g.drawText (line, Qt::AlignLeft | Qt::AlignVCenter, said);
    const double left = g.fontMetrics().horizontalAdvance (said) + 20.0;
    g.setFont (sized (font(), 12));
    g.setPen (kSoft);
    g.drawText (line.adjusted (left, 0, 0, 0), Qt::AlignRight | Qt::AlignVCenter, g.fontMetrics().elidedText (info (fx).note, Qt::ElideRight, (int) std::max (0.0, line.width() - left)));
    g.setPen (QPen (kRing, 1));
    g.setBrush (kDark);
    g.drawRoundedRect (s.adjusted (0.5, 0.5, -0.5, -0.5), 8, 8);
    const bool middle = info (fx).middle;
    const int cells = L::cells (fx);                 // Stutter, Reverse : une case par longueur
    for (int i = 0; i < kLeds; ++i)                  // comme les 25 lumieres du ruban de la Maschine
    {
        const double c = (i + 0.5) / kLeds, one = track.width() / kLeds;
        const bool lit = on && (cells > 0 ? L::cell ((float) c, cells) == L::cell (place, cells) : middle ? i == kLeds / 2 || ((c - 0.5) * (place - 0.5) > 0 && std::abs (c - 0.5) <= std::abs (place - 0.5)) : c <= place + 0.02);
        g.setPen (Qt::NoPen);
        g.setBrush (lit ? kOrange : kButton);
        g.drawRoundedRect (QRectF (track.x() + i * one + 2, s.y() + 9, one - 4, 6), 2, 2);
    }
    g.setFont (sized (font(), 12));
    for (int c = 0; c < cells; ++c)
    {
        const double one = track.width() / cells, x = track.x() + c * one;
        g.setPen (QPen (kRing, 1));
        if (c > 0) g.drawLine (QPointF (x, s.y() + 22), QPointF (x, s.bottom() - 6));
        const bool lit = on && c == L::cell (place, cells);
        g.setPen (lit ? kOrange : kSoft);
        g.drawText (QRectF (x, s.bottom() - 22, one, 18), Qt::AlignCenter, L::cellName (fx, c));
    }
    for (int m = 0; m < L::kMarks && cells == 0; ++m)
    {
        const double x = track.x() + track.width() * m / (L::kMarks - 1);
        g.setPen (QPen (kRing, 1));
        g.drawLine (QPointF (x, s.y() + 22), QPointF (x, s.bottom() - 24));
        g.setPen (kSoft);
        const QRectF box (m == 0 ? x : m == L::kMarks - 1 ? x - 90 : x - 45, s.bottom() - 22, 90, 18);
        g.drawText (box, (m == 0 ? Qt::AlignLeft : m == L::kMarks - 1 ? Qt::AlignRight : Qt::AlignHCenter) | Qt::AlignVCenter, QString::fromStdString (L::mark (fx, m, knobs[(size_t) fx][0])));
    }
    if (on)
    {
        const double x = track.x() + track.width() * place;
        g.setPen (QPen (kOrange, 4, Qt::SolidLine, Qt::RoundCap));
        g.drawLine (QPointF (x, s.y() + 22), QPointF (x, s.bottom() - 24));
    }

    g.fillRect (QRectF (0, s.bottom() + 9, width(), height() - s.bottom()), kPanel);
    for (int k = 0; k < L::kKnobs; ++k)
    {
        const auto& about = info (fx).knobs[(size_t) k];
        const float v = knobs[(size_t) fx][(size_t) k];
        const QRectF r = knobRect (k);
        g.setFont (sized (font(), 13));
        g.setPen (kSoft);
        g.drawText (QRectF (r.x(), r.y(), r.width(), 18), Qt::AlignCenter, about.name);
        const QRectF ring (r.center().x() - 27, r.y() + 24, 54, 54);
        g.setBrush (Qt::NoBrush);
        g.setPen (QPen (kRing, 5, Qt::SolidLine, Qt::RoundCap));
        g.drawArc (ring, 225 * 16, -270 * 16);
        if (v > 0.004f)
        {
            g.setPen (QPen (kOrange, 5, Qt::SolidLine, Qt::RoundCap));
            g.drawArc (ring, 225 * 16, (int) std::lround (-270 * 16 * v));
        }
        g.setPen (Qt::NoPen);
        g.setBrush (kButton);
        g.drawEllipse (ring.adjusted (9, 9, -9, -9));
        const double a = (225 - 270.0 * v) * 3.14159265358979 / 180;
        const auto tip = [&] (double d) { return QPointF (ring.center().x() + d * std::cos (a), ring.center().y() - d * std::sin (a)); };
        g.setPen (QPen (kText, 3, Qt::SolidLine, Qt::RoundCap));
        g.drawLine (tip (5), tip (13));
        g.setFont (sized (font(), 13, true));
        g.setPen (kText);
        g.drawText (QRectF (r.x(), r.y() + 84, r.width(), 20), Qt::AlignCenter, QString::fromStdString (about.text (v)));
    }
}
