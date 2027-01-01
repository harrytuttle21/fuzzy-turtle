// Fuzzy VJing Player — voir shape.h. Licence : GPLv3.
#include "shape.h"

#include <QCoreApplication>
#include <QPainter>
#include <algorithm>
#include <cmath>

static const char* const kIds[Shape::kKinds] { "circle", "square", "triangle", "star", "cross", "bands" };       // dans les projets : ne jamais changer
static const char* const kNames[Shape::kKinds] { QT_TRANSLATE_NOOP ("Shape", "Circle"), QT_TRANSLATE_NOOP ("Shape", "Square"), QT_TRANSLATE_NOOP ("Shape", "Triangle"), QT_TRANSLATE_NOOP ("Shape", "Star"), QT_TRANSLATE_NOOP ("Shape", "Cross"), QT_TRANSLATE_NOOP ("Shape", "Bands") };

QString Shape::name() const { return QCoreApplication::translate ("Shape", kNames[kind]); }
QJsonObject Shape::toJson() const
{
    return { { "kind", kIds[kind] }, { "full", full }, { "color", color.name() }, { "size", size }, { "count", count }, { "spin", spin }, { "beat", beat }, { "on", idOf (on) } };
}
Shape Shape::fromJson (const QJsonObject& o)
{
    Shape s;
    for (int k = 0; k < kKinds; ++k) if (o["kind"].toString() == kIds[k]) s.kind = (Kind) k;
    s.full = o["full"].toBool (true);
    if (const QColor c (o["color"].toString()); c.isValid()) s.color = QColor (c.rgb());
    s.size = std::clamp (o["size"].toInt (50), 5, 100);
    s.count = std::clamp (o["count"].toInt (1), 1, kMost);
    s.spin = std::clamp (o["spin"].toInt (0), -100, 100);
    s.beat = o["beat"].toBool();
    s.on = overOf (o["on"].toString());
    return s;
}
QPainterPath Shape::outlineOf (Kind k)
{
    QPainterPath p;
    if (k == Circle) p.addEllipse (QPointF(), 100, 100);
    else if (k == Square) p.addRect (-88, -88, 176, 176);
    else if (k == Triangle) p.addPolygon (QPolygonF { { 0, -108 }, { 104, 72 }, { -104, 72 } });
    else if (k == Star)
    {
        QPolygonF l;
        for (int i = 0; i < 10; ++i) { const double a = i * M_PI / 5 - M_PI / 2, r = i % 2 ? 46 : 110; l << QPointF (r * std::cos (a), r * std::sin (a)); }
        p.addPolygon (l);
    }
    else if (k == Cross) p.addPolygon (QPolygonF { { -34, -100 }, { 34, -100 }, { 34, -34 }, { 100, -34 }, { 100, 34 }, { 34, 34 }, { 34, 100 }, { -34, 100 }, { -34, 34 }, { -100, 34 }, { -100, -34 }, { -34, -34 } });
    else for (int i = -1; i < 2; ++i) p.addRect (-105, i * 62 - 19, 210, 38);           // trois, pour son bouton
    p.closeSubpath();
    return p;
}
QImage Shape::picture (QSize s) const
{
    QImage out (s, QImage::Format_RGB32);
    out.fill (QColor (11, 11, 14));
    QPainter p (&out);
    p.setRenderHint (QPainter::Antialiasing);
    p.translate (s.width() / 2.0, s.height() / 2.0);
    p.scale (s.height() / 900.0, s.height() / 900.0);
    p.setBrush (full ? QBrush (color) : QBrush (Qt::NoBrush));
    p.setPen (full ? QPen (Qt::NoPen) : QPen (color, 28, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin));
    if (kind == Bands)
    {
        const double step = 900.0 / count, thick = step * size / 100;
        for (int i = count == 1 ? 0 : -1; i < (count == 1 ? 1 : count + 1); ++i) p.drawRect (QRectF (-2000, -450 + i * step + (step - thick) / 2, 4000, thick));
        return out;
    }
    const double k = size / 100.0 * (count == 1 ? 4 : 2.2);
    const QPainterPath one = QTransform::fromScale (k, k).map (outlineOf (kind));
    for (int i = 0; i < count; ++i)
    {
        const double a = 2 * M_PI * i / count - M_PI / 2, far = count == 1 ? 0 : 290;
        p.drawPath (one.translated (far * std::cos (a), far * std::sin (a)));
    }
    return out;
}
