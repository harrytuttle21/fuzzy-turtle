// Fuzzy John DAW Pulses — vue Arp (V6p). Licence : GPLv3.
#include "arp_view.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace
{
// Hauteurs relatives des lignes : les barres (force, transposition, chance) plus hautes
constexpr double kWeights[ArpView::kLanes] { 0.55, 1.4, 0.55, 1.2, 0.55, 1.0 };
}

ArpView::ArpView (session::State& s, QWidget* parent)
    : QWidget (parent), state (s)
{
    setMouseTracking (false);
    setFocusPolicy (Qt::NoFocus);
    poll.setInterval (40);                            // le pas en cours, pendant que l'arpege joue
    connect (&poll, &QTimer::timeout, this, [this]
    {
        const int now = playingStep ? playingStep() : -1;
        if (now != shownPlaying)
        {
            shownPlaying = now;
            update();
        }
    });
    poll.start();
}

int ArpView::soundIndex() const
{
    return state.index (std::clamp (state.group.load(), 0, session::kGroups - 1), std::clamp (state.sound.load(), 1, 16));
}

const char* ArpView::laneName (int lane)
{
    static const char* names[kLanes] { "On", "Velocity", "Length", "Transpose", "Ratchet", "Chance" };
    return names[std::clamp (lane, 0, kLanes - 1)];
}

int ArpView::value (const session::ArpStep& s, int lane)
{
    switch (lane)
    {
        case On: return s.on ? 1 : 0;
        case Velocity: return s.velocity;
        case Length: return s.length;
        case Transpose: return s.transpose;
        case Ratchet: return s.ratchet;
        default: return s.chance;
    }
}

void ArpView::setValue (session::ArpStep& s, int lane, int v)
{
    v = std::clamp (v, minValue (lane), maxValue (lane));
    switch (lane)
    {
        case On: s.on = v != 0; break;
        case Velocity: s.velocity = v; break;
        case Length: s.length = v; break;
        case Transpose: s.transpose = v; break;
        case Ratchet: s.ratchet = v; break;
        default: s.chance = v; break;
    }
}

int ArpView::minValue (int lane)
{
    return lane == Velocity ? 10 : lane == Transpose ? -24 : lane == Ratchet ? 1 : 0;
}

int ArpView::maxValue (int lane)
{
    return lane == On ? 1 : lane == Velocity ? 200 : lane == Length ? 2 : lane == Transpose ? 24 : lane == Ratchet ? 4 : 100;
}

int ArpView::defaultValue (int lane)
{
    return value (session::ArpStep {}, lane);
}

QString ArpView::valueText (const session::ArpStep& s, int lane)
{
    switch (lane)
    {
        case On: return s.on ? "ON" : "-";
        case Velocity: return QString::number (s.velocity);
        case Length: return QStringList { "Short", "Norm", "Tie" }.value (s.length);
        case Transpose: return s.transpose == 0 ? QString ("0") : QString::asprintf ("%+d", s.transpose);
        case Ratchet: return QString ("x%1").arg (s.ratchet);
        default: return QString ("%1%").arg (s.chance);
    }
}

double ArpView::colWidth() const
{
    return std::max (8.0, (width() - kLabelW - 6.0) / 16.0);
}

double ArpView::laneTop (int lane) const
{
    double total = 0, before = 0;
    for (int k = 0; k < kLanes; ++k)
    {
        total += kWeights[k];
        if (k < lane)
            before += kWeights[k];
    }
    const double h = height() - kTop - 4.0;
    return kTop + h * before / total;
}

QRectF ArpView::cellRect (int step, int lane) const
{
    const double top = laneTop (lane);
    const double bottom = lane + 1 < kLanes ? laneTop (lane + 1) : height() - 4.0;
    const double cw = colWidth();
    return QRectF (kLabelW + step * cw + 1, top + 1, cw - 2, bottom - top - 3);
}

int ArpView::stepAt (double x) const
{
    if (x < kLabelW)
        return -1;
    const int s = (int) std::floor ((x - kLabelW) / colWidth());
    return s >= 0 && s < 16 ? s : -1;
}

int ArpView::laneAt (double y) const
{
    for (int k = kLanes - 1; k >= 0; --k)
        if (y >= laneTop (k))
            return y <= height() - 4.0 ? k : -1;
    return -1;
}

int ArpView::valueFromY (int lane, double y) const
{
    const QRectF r = cellRect (0, lane);
    const double f = std::clamp ((r.bottom() - y) / std::max (1.0, r.height()), 0.0, 1.0);
    return (int) std::lround (minValue (lane) + f * (maxValue (lane) - minValue (lane)));
}

void ArpView::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing, false);
    g.fillRect (rect(), QColor (18, 18, 22));
    const int grp = std::clamp (state.group.load(), 0, session::kGroups - 1);
    const session::ArpPattern& pat = state.soundArp[(size_t) soundIndex()].pattern;   // V6s : le son choisi
    const QColor acc = session::groupColor (grp);
    QFont small = font();
    small.setPixelSize (11);
    g.setFont (small);
    const double cw = colWidth();
    // colonne en cours (arpege en marche)
    if (shownPlaying >= 0 && shownPlaying < 16)
        g.fillRect (QRectF (kLabelW + shownPlaying * cw, kTop, cw, height() - kTop - 4.0), QColor (255, 255, 255, 26));
    for (int lane = 0; lane < kLanes; ++lane)
    {
        const QRectF first = cellRect (0, lane);
        g.setPen (QColor (150, 150, 160));
        g.drawText (QRectF (6, first.top(), kLabelW - 10, first.height()), Qt::AlignVCenter | Qt::AlignLeft, laneName (lane));
        for (int st = 0; st < 16; ++st)
        {
            const QRectF r = cellRect (st, lane);
            const bool inside = st < pat.count;
            const session::ArpStep& s = pat.steps[(size_t) st];
            const bool live = inside && s.on;
            g.fillRect (r, inside ? (st / 4 % 2 ? QColor (34, 34, 40) : QColor (40, 40, 48)) : QColor (24, 24, 28));
            QColor bar = live ? (lane == Chance ? acc.darker (150) : acc) : QColor (90, 90, 100);   // Chance : plus doux
            if (! inside)
                bar = QColor (55, 55, 62);
            if (lane == On)
            {
                if (s.on)
                    g.fillRect (r.adjusted (3, 3, -3, -3), bar);
            }
            else if (lane == Velocity || lane == Chance)
            {
                const double f = double (value (s, lane) - minValue (lane)) / (maxValue (lane) - minValue (lane));
                g.fillRect (QRectF (r.left() + 3, r.bottom() - r.height() * f, r.width() - 6, r.height() * f), bar);
                if (lane == Velocity)                // 100 % : un repere
                {
                    const double y100 = r.bottom() - r.height() * (100.0 - 10.0) / 190.0;
                    g.setPen (QColor (255, 255, 255, 50));
                    g.drawLine (QPointF (r.left(), y100), QPointF (r.right(), y100));
                }
            }
            else if (lane == Transpose)
            {
                const double mid = r.center().y();
                const double f = s.transpose / 24.0;
                g.setPen (QColor (255, 255, 255, 40));
                g.drawLine (QPointF (r.left(), mid), QPointF (r.right(), mid));
                if (s.transpose != 0)
                    g.fillRect (QRectF (r.left() + 3, std::min (mid, mid - f * r.height() / 2), r.width() - 6, std::abs (f) * r.height() / 2), bar);
            }
            if (lane != On && (lane == Length || lane == Ratchet || r.width() >= 26))
            {
                g.setPen (live ? QColor (235, 235, 240) : QColor (120, 120, 130));
                const QRectF tr = lane == Length || lane == Ratchet ? r : QRectF (r.left(), r.top(), r.width(), 14);
                g.drawText (tr, Qt::AlignCenter, valueText (s, lane));
            }
        }
    }
    if (! isEnabled())                               // V6p2 : mode Repeat : grise, le motif reste visible
        g.fillRect (rect(), QColor (18, 18, 22, 150));
    // numeros des pas, en haut des colonnes « On »
    g.setPen (QColor (110, 110, 120));
    for (int st = 0; st < 16; ++st)
    {
        const QRectF r = cellRect (st, On);
        if (! pat.steps[(size_t) st].on)
            g.drawText (r, Qt::AlignCenter, QString::number (st + 1));
    }
}

void ArpView::applyAt (const QPointF& p, bool first)
{
    const int st = stepAt (p.x());
    if (st < 0 || dragLane < 0)
        return;
    if (! first && st == lastStep && (dragLane == On || dragLane == Length || dragLane == Ratchet))
        return;
    const int si = soundIndex();
    session::ArpStep& s = state.soundArp[(size_t) si].pattern.steps[(size_t) st];
    const session::ArpStep before = s;
    if (first)
        emit aboutToEdit (si);                       // V6s : un pas d'annulation par geste
    if (dragLane == On)
    {
        if (first)
            dragOnValue = s.on ? 0 : 1;              // 1er clic : inverse ; en glissant : la meme valeur
        setValue (s, On, dragOnValue);
    }
    else if (dragLane == Length || dragLane == Ratchet)
    {
        if (first)                                   // un clic : la valeur suivante (en boucle)
        {
            const int v = value (s, dragLane) + 1;
            setValue (s, dragLane, v > maxValue (dragLane) ? minValue (dragLane) : v);
            dragOnValue = value (s, dragLane);
        }
        else
            setValue (s, dragLane, dragOnValue);     // en glissant : la meme valeur sur les pas suivants
    }
    else
        setValue (s, dragLane, valueFromY (dragLane, p.y()));
    lastStep = st;
    if (! (s == before))
    {
        update();
        emit edited (si);
    }
}

void ArpView::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    dragLane = laneAt (e->position().y());
    lastStep = -1;
    if (e->modifiers() & Qt::AltModifier)            // Option + clic : valeur par defaut
    {
        const int st = stepAt (e->position().x());
        if (st >= 0 && dragLane >= 0)
        {
            const int si = soundIndex();
            emit aboutToEdit (si);
            setValue (state.soundArp[(size_t) si].pattern.steps[(size_t) st], dragLane, defaultValue (dragLane));
            update();
            emit edited (si);
        }
        dragLane = -1;
        return;
    }
    applyAt (e->position(), true);
}

void ArpView::mouseMoveEvent (QMouseEvent* e)
{
    if (dragLane >= 0 && (e->buttons() & Qt::LeftButton))
        applyAt (e->position(), false);
}

void ArpView::mouseReleaseEvent (QMouseEvent*)
{
    dragLane = -1;
    lastStep = -1;
}

void ArpView::mouseDoubleClickEvent (QMouseEvent* e)
{
    // double-clic sur une barre : valeur par defaut (On, Length, Ratchet : un clic de plus)
    const int lane = laneAt (e->position().y()), st = stepAt (e->position().x());
    if (lane < 0 || st < 0)
        return;
    if (lane == On || lane == Length || lane == Ratchet)
    {
        dragLane = lane;
        applyAt (e->position(), true);
        dragLane = -1;
        return;
    }
    const int si = soundIndex();
    emit aboutToEdit (si);
    setValue (state.soundArp[(size_t) si].pattern.steps[(size_t) st], lane, defaultValue (lane));
    update();
    emit edited (si);
}

void ArpView::wheelEvent (QWheelEvent* e)
{
    const int lane = laneAt (e->position().y()), st = stepAt (e->position().x());
    const int d = e->angleDelta().y() > 0 ? 1 : e->angleDelta().y() < 0 ? -1 : 0;
    if (lane < 0 || st < 0 || d == 0)
        return;
    const int si = soundIndex();
    emit aboutToEdit (si);                           // molette : regroupee en un pas d'annulation (fenetre)
    session::ArpStep& s = state.soundArp[(size_t) si].pattern.steps[(size_t) st];
    const int stepSize = lane == Velocity || lane == Chance ? 5 : 1;
    setValue (s, lane, value (s, lane) + d * stepSize);
    update();
    emit edited (si);
    e->accept();
}

// V6s2 : Randomize --------------------------------------------------------------------------
void ArpView::randomize (session::SoundArp& a, int lanes, int params, int amount,
                         const std::vector<int>& transposes, std::mt19937& rng)
{
    std::uniform_real_distribution<double> u (0.0, 1.0);
    const double p = std::clamp (amount, 0, 100) / 100.0;
    auto change = [&] { return u (rng) < p; };
    auto pick = [&] (std::initializer_list<std::pair<int, int>> valueWeight)   // valeur, poids
    {
        int total = 0;
        for (const auto& [v, w] : valueWeight) total += w;
        int r = (int) (u (rng) * total);
        for (const auto& [v, w] : valueWeight)
            if ((r -= w) < 0)
                return v;
        return valueWeight.begin()->first;
    };
    // reglages de l'Arp
    if ((params & PRate) && change())
        a.rate = pick ({ { 2, 2 }, { 3, 1 }, { 4, 4 }, { 5, 1 }, { 6, 1 } });   // 1/8 1/8T 1/16 1/16T 1/32
    if ((params & PDir) && change())
        a.dir = pick ({ { 0, 3 }, { 1, 2 }, { 2, 2 }, { 3, 1 }, { 4, 1 } });
    if ((params & POct) && change())
        a.octaves = pick ({ { -1, 1 }, { 0, 3 }, { 1, 3 }, { 2, 1 } });
    if ((params & PSteps) && change())
        a.pattern.count = pick ({ { 4, 1 }, { 5, 1 }, { 6, 1 }, { 7, 1 }, { 8, 3 }, { 12, 1 }, { 16, 3 } });
    // les 16 pas
    for (int k = 0; k < 16; ++k)
    {
        session::ArpStep& s = a.pattern.steps[(size_t) k];
        if ((lanes & (1 << On)) && change())
            s.on = u (rng) < 0.75;
        if ((lanes & (1 << Velocity)) && change())
            s.velocity = std::clamp (70 + (int) (u (rng) * 60) + (k % 4 == 0 ? 30 : 0), 10, 200);   // accent sur les temps
        if ((lanes & (1 << Length)) && change())
            s.length = pick ({ { 0, 30 }, { 1, 55 }, { 2, 15 } });
        if ((lanes & (1 << Transpose)) && change() && ! transposes.empty())
            s.transpose = u (rng) < 0.5 ? 0 : transposes[(size_t) (u (rng) * transposes.size()) % transposes.size()];
        if ((lanes & (1 << Ratchet)) && change())
            s.ratchet = u (rng) < 0.88 ? 1 : pick ({ { 2, 7 }, { 3, 2 }, { 4, 1 } });
        if ((lanes & (1 << Chance)) && change())
            s.chance = u (rng) < 0.7 ? 100 : pick ({ { 25, 1 }, { 50, 2 }, { 75, 3 }, { 90, 2 } });
    }
    // jouable : le pas 1 joue, et au moins la moitie des pas joues
    if (lanes & (1 << On))
    {
        session::ArpPattern& pt = a.pattern;
        pt.steps[0].on = true;
        const int count = std::clamp (pt.count, 1, 16);
        auto onCount = [&] { int n = 0; for (int k = 0; k < count; ++k) n += pt.steps[(size_t) k].on; return n; };
        while (onCount() < (count + 1) / 2)
            pt.steps[(size_t) (u (rng) * count) % (size_t) count].on = true;
    }
}
