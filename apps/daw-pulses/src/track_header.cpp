// Fuzzy DAW Pulses — F1 (26/12). Sorti de multi_view.cpp (V6a1, V6g, lot 3), dessin inchange. Licence : GPLv3.
#include "track_header.h"

#include <QDateTime>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace audio
{
QRectF TrackHeader::button (int which) const
{
    // M, S, R puis FX, sur une ligne sous le nom (comme dans les sequenceurs du commerce)
    if (which == Arm && ! withArm)
        return {};
    if (compact())                                   // AH1 : a droite du nom ; le reste se cache
        return which == Mute || which == Solo ? QRectF (h.right() - (which == Mute ? 49 : 30), h.top() + 2.5, 17, std::min (18.0, h.height() - 5)) : QRectF();
    const double w = which == Fx ? 26 : 20;
    return { h.left() + x0 + (which - (which == Fx && ! withArm ? 1 : 0)) * (withArm ? 24.0 : 22.0), std::min (h.top() + 22, h.bottom() - 22), w, 18 };
}

QRectF TrackHeader::pan() const
{
    if (compact())
        return {};
    const QRectF fx = button (Fx);
    return { fx.right() + (withArm ? 6 : 3), fx.top(), 18, 18 };
}

QRectF TrackHeader::sends() const
{
    if (! withSends || compact())
        return {};
    if (h.height() >= 40)                            // sur la ligne du nom
        return { h.right() - 41, h.top() + 3, 28, 14 };
    const QRectF p = pan();                          // piste basse : apres le pan, s'il y a la place
    return p.right() + 4 + 28 <= h.right() - 12 ? QRectF (p.right() + 4, p.top() + 1, 28, 15) : QRectF();
}

bool showSends (const session::State& st, int track)
{
    return track >= 0 && track < session::State::kMultiFxTracks && track < st.multi.size()
        && (st.showBuses || session::anySend (st.multi[track].sends));
}

QString sendsTip (const session::State& st, int track)
{
    QStringList lines;
    for (int b = 0; b < session::State::kBuses; ++b)
        if (const int v = st.multi[track].sends[(size_t) b]; v > 0)
            lines << QString ("%1: %2").arg (st.busTitle (b).toHtmlEscaped(), volumeText (v));
    return (lines.isEmpty() ? QStringLiteral ("Sends to the effect buses: none") : "Sends to the effect buses:<br>" + lines.join ("<br>")) + "<br>Click to change them";
}

QRectF TrackHeader::fader() const
{
    if (compact())
        return {};
    // Sous la ligne M S R FX ; cache si la piste est trop basse pour lui (Zoom V petit)
    const double y = button (Mute).bottom() + 5;
    if (y + 8 > h.bottom() - 3)
        return {};
    return { h.left() + x0 + 2, y, h.width() - x0 - 2 - 20, 8 };
}

QRectF TrackHeader::meter() const
{
    return { h.right() - 9, h.top() + 4, 4, std::max (4.0, h.height() - 8) };
}

TrackHeader::Part TrackHeader::partAt (const QPointF& p) const
{
    if (! compact() && pan().adjusted (-2, -2, 2, 2).contains (p))
        return Pan;
    if (sends().contains (p))                        // BUS2
        return Sends;
    if (const QRectF f = fader(); ! f.isEmpty() && f.adjusted (-4, -5, 4, 5).contains (p))
        return Fader;
    for (const Part k : { Mute, Solo, Arm, Fx })
        if (button (k).contains (p))
            return k;
    return None;
}

int TrackHeader::volumeAt (double x) const
{
    const QRectF r = fader();
    return r.isEmpty() ? 100 : std::clamp ((int) std::lround ((x - r.left()) / r.width() * 127.0), 0, 127);
}

void TrackHeader::paint (QPainter& g, const session::MultiTrack& tr, const Look& look) const
{
    const QFont f = g.font();
    const QRectF sb = sends();
    const double nameRight = compact() ? 53 : sb.isEmpty() || sb.top() > h.top() + 5 ? 8 : h.right() - sb.left() + 3;   // BUS2 : le nom s'arrete avant
    g.setPen (look.silent ? QColor (105, 105, 115) : QColor (225, 228, 235));
    g.drawText (h.adjusted (x0, compact() ? 0 : 4, -nameRight, 0), (compact() ? Qt::AlignVCenter : Qt::AlignTop) | Qt::AlignLeft,
                g.fontMetrics().elidedText (tr.out > 0 ? QString (tr.out > session::State::kBoth ? "%1  \u2192 + %2-%3" : "%1  \u2192 %2-%3").arg (tr.name).arg (2 * (tr.out % session::State::kBoth) + 1).arg (2 * (tr.out % session::State::kBoth) + 2) : tr.name,   // E3 : sortie separee
                                             Qt::ElideRight, (int) (h.width() - x0 - nameRight)));
    if (! sb.isEmpty())                              // BUS2 : 4 barres, aux couleurs des bus
    {
        g.setPen (QColor (60, 60, 70));
        g.setBrush (QColor (26, 26, 32));
        g.drawRoundedRect (sb, 3, 3);
        for (int b = 0; b < session::State::kBuses; ++b)
        {
            const double v = tr.sends[(size_t) b] / 127.0, high = v > 0 ? std::max (2.0, v * (sb.height() - 4)) : 1;
            g.fillRect (QRectF (sb.left() + 3 + b * 6, sb.bottom() - 2 - high, 4, high), v > 0 ? session::busColor (b) : QColor (90, 90, 100));
        }
    }
    QFont small = f;
    small.setPixelSize (10);
    g.setFont (small);
    for (int k = 0; k < 4; ++k)                          // M, S, R (ecriture), FX
    {
        const QRectF b = button (k);
        if (b.isEmpty())
            continue;
        const bool on = k == 0 ? tr.mute : k == 1 ? tr.solo : k == 2 ? tr.armed : false;
        g.setPen (QColor (60, 60, 70));
        // Mute : bleu fonce ; Solo : jaune ; R (ecriture) : rouge
        g.setBrush (on ? (k == 0 ? QColor (42, 76, 140) : k == 1 ? QColor (232, 192, 64) : QColor (200, 60, 60))
                       : QColor (26, 26, 32));
        g.drawRoundedRect (b, 3, 3);
        const int fxState = k == 3 && look.fxCount > 0 ? look.fxState : 0;   // lot 3
        g.setPen (on ? (k == 1 ? QColor (15, 15, 15) : QColor (232, 238, 248))
                     : fxState == 2 ? QColor (235, 70, 60)                     // tous coupes : rouge
                     : fxState == 1 ? QColor (252, 140, 40)                    // un en Bypass : orange
                     : k == 3 && look.fxCount > 0 ? QColor (150, 190, 230) : QColor (150, 150, 158));
        g.drawText (b, Qt::AlignCenter, k == 0 ? "M" : k == 1 ? "S" : k == 2 ? "R"
                                      : look.fxCount > 0 ? QString ("FX %1").arg (look.fxCount) : QString ("FX"));
    }
    if (! compact())
    {                                                    // lot 3 : bouton rond de pan
        const QRectF pr = pan();
        const double a = (tr.pan - 64) / 64.0 * 135.0;   // -135 (gauche) a +135 degres (droite)
        g.setPen (QPen (QColor (60, 60, 70), 1));
        g.setBrush (look.panHeld ? QColor (44, 44, 54) : QColor (26, 26, 32));
        g.drawEllipse (pr.adjusted (1, 1, -1, -1));
        if (tr.pan != 64)                                // arc du centre vers la position
        {
            g.setPen (QPen (QColor (96, 136, 210), 2));
            g.setBrush (Qt::NoBrush);
            g.drawArc (pr.adjusted (2, 2, -2, -2), 90 * 16, (int) std::lround (-a * 16));
        }
        const QPointF c = pr.center();
        const double rad = (90.0 - a) * 3.14159265358979 / 180.0;
        g.setPen (QPen (QColor (225, 228, 236), 2, Qt::SolidLine, Qt::RoundCap));
        g.drawLine (c, c + QPointF (std::cos (rad) * 6.5, -std::sin (rad) * 6.5));
    }
    if (const QRectF fr = fader(); ! fr.isEmpty())   // V6g : fader de volume (100 = trait)
    {
        const double x100 = fr.left() + fr.width() * 100.0 / 127.0;
        const double xv = fr.left() + fr.width() * tr.volume / 127.0;
        g.setPen (Qt::NoPen);
        g.setBrush (QColor (40, 40, 48));
        g.drawRoundedRect (QRectF (fr.left(), fr.center().y() - 2, fr.width(), 4), 2, 2);
        g.setBrush (look.silent ? QColor (80, 80, 90) : QColor (96, 136, 210));
        g.drawRoundedRect (QRectF (fr.left(), fr.center().y() - 2, xv - fr.left(), 4), 2, 2);
        g.setPen (QColor (110, 110, 120));
        g.drawLine (QPointF (x100, fr.top()), QPointF (x100, fr.top() + 2));
        g.setPen (QColor (20, 20, 25));
        g.setBrush (look.volumeHeld ? QColor (255, 255, 255) : QColor (215, 218, 226));
        g.drawRoundedRect (QRectF (xv - 4, fr.top(), 8, fr.height()), 2, 2);
    }
    if (look.meter)                                         // V6g : vumetre (echelle en dB, -60 a 0)
    {
        const QRectF mr = meter();
        g.fillRect (mr, QColor (28, 28, 34));
        auto frac = [] (float v) { return v <= 0.001f ? 0.0 : std::clamp ((20.0 * std::log10 (v) + 60.0) / 60.0, 0.0, 1.0); };
        const double lv = frac (look.level);
        if (lv > 0)
        {
            const double db = 20.0 * std::log10 (std::max (1e-6f, look.level));
            const QColor c = db > -3 ? QColor (230, 70, 60) : db > -12 ? QColor (230, 200, 60) : QColor (80, 200, 110);
            g.fillRect (QRectF (mr.left(), mr.bottom() - lv * mr.height(), mr.width(), lv * mr.height()), c);
        }
        const double hv = frac (look.hold);
        if (hv > 0)
            g.fillRect (QRectF (mr.left(), mr.bottom() - hv * mr.height(), mr.width(), 1.5), QColor (240, 240, 245));
    }
    g.setFont (f);
}

QString fineTime (double seconds)
{
    const long long cents = std::llround (std::max (0.0, seconds) * 100);
    return QString ("%1:%2.%3").arg (cents / 6000).arg (cents / 100 % 60, 2, 10, QChar ('0')).arg (cents % 100, 2, 10, QChar ('0'));
}

QRectF endFlag (double x, double top, double height) { return { x, top + 1, 36, height - 2 }; }

void paintEnd (QPainter& g, double x, double top, double height, double bottom, double seconds, bool held)
{
    const QColor c = held ? QColor (255, 150, 70) : QColor (255, 102, 0);
    g.save();
    g.fillRect (QRectF (x - 1, top, 2, bottom - top), c);
    QFont f = g.font();
    f.setPixelSize (11);
    f.setBold (true);
    g.setFont (f);
    const QRectF flag = endFlag (x, top, height);
    const QString text = held ? "END " + fineTime (seconds) : QStringLiteral ("END");   // l'heure pendant qu'on le tire
    g.fillRect (held ? QRectF (flag.left(), flag.top(), g.fontMetrics().horizontalAdvance (text) + 12, flag.height()) : flag, c);
    g.setPen (QColor (20, 20, 24));
    g.drawText (flag.adjusted (6, 0, 100, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
    g.restore();
}

void paintAudioLoop (QPainter& g, double x0, double x1, double top, double height, double bottom, double seconds, bool on)
{
    const QColor c = on ? QColor (143, 216, 255) : QColor (109, 127, 140);
    g.save();
    QColor veil = c;
    veil.setAlpha (on ? 30 : 12);
    g.fillRect (QRectF (x0, top + height, x1 - x0, bottom - top - height), veil);
    g.fillRect (QRectF (x0, top + 1, x1 - x0, height - 2), c);
    g.fillRect (QRectF (x0 - 1, top, 2, bottom - top), c);
    g.fillRect (QRectF (x1 - 1, top, 2, bottom - top), c);
    QFont f = g.font();
    f.setPixelSize (11);
    f.setBold (true);
    g.setFont (f);
    g.setPen (QColor (16, 16, 20));
    const QString text = "LOOP " + fineTime (seconds);
    if (x1 - x0 > 20)
        g.drawText (QRectF (x0 + 4, top, x1 - x0 - 8, height), Qt::AlignCenter, g.fontMetrics().horizontalAdvance (text) < x1 - x0 - 8 ? text : QStringLiteral ("LOOP"));
    g.restore();
}

void paintPicked (QPainter& g, const QRectF& box)
{
    g.save();
    g.setPen (QPen (QColor (252, 140, 40), 2));
    g.setBrush (Qt::NoBrush);
    g.drawRect (box.adjusted (1, 1, -2, -2));
    g.restore();
}

void paintHeightIcon (QPainter& g, const QRectF& box, bool tall, const QColor& color)
{
    const QPointF c = box.center();
    g.save();
    g.setRenderHint (QPainter::Antialiasing, true);
    g.setPen (QPen (color, 1.4));
    g.drawLine (QPointF (c.x() - 5, c.y()), QPointF (c.x() + 5, c.y()));
    g.setPen (Qt::NoPen);
    g.setBrush (color);
    for (const double side : { -1.0, 1.0 })
    {
        const double base = c.y() + side * (tall ? 2.4 : 6.6), tip = c.y() + side * (tall ? 6.6 : 2.4);
        g.drawPolygon (QPolygonF ({ QPointF (c.x() - 3.4, base), QPointF (c.x() + 3.4, base), QPointF (c.x(), tip) }));
    }
    g.restore();
}

QString volumeText (int volume)
{
    if (volume <= 0)
        return QStringLiteral ("0 (-inf dB)");
    const double db = 20.0 * std::log10 (volume / 100.0);
    return QString ("%1 (%2%3 dB)").arg (volume).arg (db > 0.05 ? "+" : "").arg (db, 0, 'f', 1);
}

QString panText (int pan)
{
    const int d = pan - 64;
    return d == 0 ? QString ("C") : d < 0 ? QString ("L%1").arg (-d) : QString ("R%1").arg (d);
}

QRectF fadeHandle (const QRectF& r, double fadeIn, double fadeOut, int side)
{
    const auto place = [&r] (double x)               // une poignee de 8 px, gardee dans le bloc
    {
        QRectF h (x - 4, r.top() + 1, 8, 8);
        if (h.left() < r.left() + 1)
            h.moveLeft (r.left() + 1);
        if (h.right() > r.right() - 1)
            h.moveRight (r.right() - 1);
        return h;
    };
    const double xIn = r.left() + fadeIn, xOut = r.right() - fadeOut;
    const QRectF in = place (xIn), out = place (xOut);
    if (out.left() - in.right() >= 2)
        return side == 0 ? in : out;
    // V6w : les 2 poignees se touchent (fondus qui remplissent le bloc) : cote a cote, debut a
    // gauche du point de rencontre, fin a droite (avant : l'une sur l'autre, seul le debut se prenait)
    const double left = std::clamp ((xIn + xOut) / 2 - 10, r.left() + 1, std::max (r.left() + 1, r.right() - 21));
    return QRectF (side == 0 ? left : left + 12, r.top() + 1, 8, 8);   // 4 px entre les deux
}

void paintFades (QPainter& g, const QRectF& r, double fadeIn, double fadeOut)
{
    for (int side = 0; side < 2; ++side)
    {
        const double w = side == 0 ? fadeIn : fadeOut;
        if (w < 1)
            continue;
        QPainterPath shade, curve;
        const int n = std::max (8, (int) std::min (w, 200.0));
        for (int k = 0; k <= n; ++k)
        {
            const double u = (double) k / n;                 // 0 = silence, 1 = plein
            const double gain = std::sin (1.5707963267948966 * u);   // pi / 2;
            const double x = side == 0 ? r.left() + u * w : r.right() - u * w;
            const QPointF pt (x, r.bottom() - gain * (r.height() - 2));
            if (k == 0)
                curve.moveTo (pt);
            else
                curve.lineTo (pt);
        }
        shade = curve;
        shade.lineTo (side == 0 ? r.left() + w : r.right() - w, r.top());
        shade.lineTo (side == 0 ? r.left() : r.right(), r.top());
        shade.closeSubpath();
        g.setPen (Qt::NoPen);
        g.setBrush (QColor (0, 0, 0, 95));
        g.drawPath (shade);
        g.setBrush (Qt::NoBrush);
        g.setPen (QPen (QColor (255, 255, 255, 190), 1.2));
        g.drawPath (curve);
    }
}

void paintFadeHandles (QPainter& g, const QRectF& r, double fadeIn, double fadeOut)
{
    if (r.width() < 24)
        return;
    for (int side = 0; side < 2; ++side)
    {
        g.setPen (QColor (30, 40, 55));
        g.setBrush (QColor (240, 242, 248));
        g.drawRect (fadeHandle (r, fadeIn, fadeOut, side));
    }
}

void Meters::set (const std::vector<float>& peaks)
{
    const long long now = QDateTime::currentMSecsSinceEpoch();
    for (size_t t = 0; t < level.size() && t < peaks.size(); ++t)
    {
        const float v = std::clamp (peaks[t], 0.0f, 4.0f);
        level[t] = std::max (level[t], v);
        if (v >= hold[t])
        {
            hold[t] = v;
            until[t] = now + 800;                    // crete tenue un court instant
        }
    }
}

bool Meters::fall()
{
    const long long now = QDateTime::currentMSecsSinceEpoch();
    bool any = false;
    for (size_t t = 0; t < level.size(); ++t)
    {
        level[t] *= 0.75f;
        if (level[t] < 0.001f)
            level[t] = 0;
        if (now > until[t])
            hold[t] = std::max (0.0f, hold[t] * 0.9f - 0.001f);
        any |= level[t] > 0 || hold[t] > 0;
    }
    return any;
}
}
