// Fuzzy VJing Player — voir title.h. Licence : GPLv3.
#include "title.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <algorithm>
#include <cmath>

static const char* const kMoveIds[Title::kMoves] { "still", "sideways", "up" };          // dans les projets : ne jamais changer
static const char* const kPlaceIds[Title::kPlaces] { "top", "middle", "bottom" };
static constexpr double kWide = 1600, kHigh = 900, kEdge = 48;
static constexpr int kPixels = 4096;                  // au-dela, certaines cartes graphiques refusent l'image

QString Title::clean (const QString& t) { return t.simplified().left (kLongest); }
QString Title::name() const { return text.isEmpty() ? QCoreApplication::translate ("Title", "Text") : text; }
bool Title::fontIsHere() const { return QFontDatabase::hasFamily (font); }
QJsonObject Title::toJson() const
{
    return { { "text", text }, { "font", font }, { "color", color.name() }, { "size", size }, { "speed", speed }, { "move", kMoveIds[move] }, { "place", kPlaceIds[place] }, { "beat", beat } };
}
Title Title::fromJson (const QJsonObject& o)
{
    Title t;
    t.text = clean (o["text"].toString());
    if (const QString f = o["font"].toString().left (100); ! f.isEmpty()) t.font = f;
    if (const QColor c (o["color"].toString()); c.isValid()) t.color = QColor (c.rgb());
    t.size = std::clamp (o["size"].toInt (50), 5, 100);
    t.speed = std::clamp (o["speed"].toInt (50), 5, 100);
    for (int i = 0; i < kMoves; ++i) if (o["move"].toString() == kMoveIds[i]) t.move = (Move) i;
    for (int i = 0; i < kPlaces; ++i) if (o["place"].toString() == kPlaceIds[i]) t.place = (Place) i;
    t.beat = o["beat"].toBool();
    return t;
}
Title::Drawn Title::draw (double scale) const
{
    if (text.isEmpty()) return {};
    const int flags = move == Sideways ? Qt::AlignCenter | Qt::TextSingleLine : Qt::AlignCenter | Qt::TextWordWrap;
    const QRectF room (0, 0, move == Sideways ? 1e6 : kWide * 0.92, 1e6);
    double points = 32 + 2.56 * size;
    QFont f (font);
    f.setBold (true);
    QRectF box;
    for (int turn = 0; turn < 60; ++turn)             // un mot plus large que l'ecran, ou trop de lignes : plus petit
    {
        f.setPixelSize (std::max (8, (int) std::lround (points)));
        box = QFontMetricsF (f).boundingRect (room, flags, text);
        if (move == Sideways || points < 12 || (box.width() <= room.width() && (move == Up || box.height() <= kHigh * 0.9))) break;
        points *= 0.93;
    }
    // Les lettres penchees et les accents depassent un peu de leur case
    const double side = 0.15 * points, w = box.width() + 2 * side, h = box.height() + 2 * side;
    scale = std::min ({ scale, kPixels / w, kPixels / h });
    Drawn d;
    d.width = w;
    d.height = h;
    d.image = QImage (std::max (1, (int) std::ceil (w * scale)), std::max (1, (int) std::ceil (h * scale)), QImage::Format_RGBA8888_Premultiplied);
    d.image.fill (Qt::transparent);
    QPainter p (&d.image);
    p.setRenderHints (QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.scale (d.image.width() / w, d.image.height() / h);
    p.setFont (f);
    p.setPen (color);
    p.drawText (QRectF (side, side, box.width() + 0.5, box.height() + 0.5), flags, text);
    return d;
}
QPointF Title::at (const Drawn& d, double travelled) const
{
    const double y = place == Top ? -kHigh / 2 + kEdge + d.height / 2 : place == Bottom ? kHigh / 2 - kEdge - d.height / 2 : 0;
    if (move == Sideways) return { (kWide + d.width) / 2 - std::fmod (travelled, kWide + d.width), y };       // entre a droite, sort a gauche, revient
    if (move == Up) return { 0, (kHigh + d.height) / 2 - std::fmod (travelled, kHigh + d.height) };
    return { 0, y };
}
QImage Title::picture (QSize s) const
{
    QImage out (s, QImage::Format_RGB32);
    out.fill (QColor (11, 11, 14));
    const Drawn d = draw (2.0 * s.height() / kHigh);
    if (d.image.isNull()) return out;
    QPainter p (&out);
    p.setRenderHints (QPainter::SmoothPixmapTransform);
    p.translate (s.width() / 2.0, s.height() / 2.0);
    p.scale (s.height() / kHigh, s.height() / kHigh);
    QPointF c = move == Up ? QPointF() : at (d, move == Sideways ? (kWide + d.width) / 2 : 0);
    // Une longue phrase qui defile : son debut, plutot que son milieu
    if (move == Sideways && d.width > kWide) c.setX ((d.width - kWide) / 2);
    p.drawImage (QRectF (c.x() - d.width / 2, c.y() - d.height / 2, d.width, d.height), d.image);
    return out;
}
