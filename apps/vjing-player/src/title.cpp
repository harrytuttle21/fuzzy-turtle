// Fuzzy VJing Player — voir title.h. Licence : GPLv3.
#include "title.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <cmath>
#include <vector>

static const char* const kMoveIds[Title::kMoves] { "still", "sideways", "up" };          // dans les projets : ne jamais changer
static const char* const kPlaceIds[Title::kPlaces] { "top", "middle", "bottom" };
static const char* const kSideIds[Title::kSides] { "left", "center", "right" };
static constexpr double kWide = 1600, kHigh = 900, kEdge = 48;
static constexpr int kPixels = 4096;                  // au-dela, certaines cartes graphiques refusent l'image

QString Title::clean (const QString& t) { return t.simplified().left (kLongest); }
QString Title::name() const { return text.isEmpty() ? QCoreApplication::translate ("Title", "Text") : text; }
bool Title::fontIsHere() const { return QFontDatabase::hasFamily (font); }
QJsonObject Title::toJson() const
{
    return { { "text", text }, { "font", font }, { "color", color.name() }, { "size", size }, { "speed", speed }, { "move", kMoveIds[move] }, { "place", kPlaceIds[place] }, { "beat", beat },
             { "side", kSideIds[side] }, { "writing", stacked ? "vertical" : "horizontal" }, { "angle", angle }, { "on", idOf (on) } };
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
    for (int i = 0; i < kSides; ++i) if (o["side"].toString() == kSideIds[i]) t.side = (Side) i;
    t.stacked = o["writing"].toString() == "vertical";
    t.angle = std::clamp (o["angle"].toInt (0), -180, 180);
    t.on = overOf (o["on"].toString());
    return t;
}
// Ecriture verticale : des colonnes de lettres
namespace
{
struct Letter { QString text; double x, y; };         // le debut de sa ligne de base
struct Stack { std::vector<Letter> letters; double width = 0, height = 0; };
}
static QStringList lettersOf (const QString& t)
{
    QStringList l;
    QTextBoundaryFinder f (QTextBoundaryFinder::Grapheme, t);
    for (qsizetype from = 0, to = f.toNextBoundary(); to > from; from = to, to = f.toNextBoundary()) l << t.mid (from, to - from);
    return l;
}
static Stack stack (const QFont& f, double points, const QString& text, double room, Title::Place place)
{
    const QFontMetricsF m (f);
    double top = 0, bottom = 0;                       // du plus haut accent a la plus basse jambe : des capitales seules se serrent
    for (const QString& c : lettersOf (text)) if (c != " ") { const QRectF r = m.tightBoundingRect (c); top = std::min (top, r.top()); bottom = std::max (bottom, r.bottom()); }
    const double step = bottom - top + 0.14 * points, space = 0.45 * points, gap = 0.35 * points;
    struct Column { QStringList letters; double height = 0, width = 0; };
    std::vector<Column> columns;
    for (const QString& word : text.split (' ', Qt::SkipEmptyParts))
    {
        const QStringList l = lettersOf (word);
        const double high = double (l.size()) * step;
        if (columns.empty() || columns.back().height + space + high > room) columns.push_back ({});
        Column& c = columns.back();
        if (! c.letters.isEmpty()) { c.letters << " "; c.height += space; }
        c.letters << l;
        c.height += high;
        for (const QString& one : l) c.width = std::max (c.width, m.horizontalAdvance (one));
    }
    Stack s;
    for (const Column& c : columns) { s.height = std::max (s.height, c.height); s.width += c.width + (s.width > 0 ? gap : 0); }
    double x = 0;
    for (const Column& c : columns)
    {
        double y = place == Title::Top ? 0 : place == Title::Bottom ? s.height - c.height : (s.height - c.height) / 2;
        for (const QString& one : c.letters)
        {
            if (one == " ") { y += space; continue; }
            s.letters.push_back ({ one, x + (c.width - m.horizontalAdvance (one)) / 2, y + 0.07 * points - top });
            y += step;
        }
        x += c.width + gap;
    }
    return s;
}
Title::Drawn Title::draw (double scale) const
{
    if (text.isEmpty()) return {};
    const double turn = angle * M_PI / 180, c = std::abs (std::cos (turn)), s = std::abs (std::sin (turn));
    const double mostWide = move == Sideways ? 1e6 : kWide * 0.92, mostHigh = move == Up ? 1e6 : kHigh * 0.9;
    const double along = stacked ? s : c, across = stacked ? c : s;                                 // de combien une ligne avance, de cote et de haut
    const double room = std::min ({ 1e6, mostWide / std::max (along, 1e-9), mostHigh / std::max (across, 1e-9) });
    const int flags = (side == Left ? Qt::AlignLeft : side == Right ? Qt::AlignRight : Qt::AlignHCenter) | Qt::AlignVCenter | Qt::TextWordWrap;
    double points = 32 + 2.56 * size;
    QFont f (font);
    f.setBold (true);
    QRectF box;
    Stack letters;
    for (int again = 0; again < 60; ++again)          // un mot plus large que l'ecran, ou trop de lignes : plus petit
    {
        f.setPixelSize (std::max (8, (int) std::lround (points)));
        if (stacked) { letters = stack (f, points, text, room, place); box = QRectF (0, 0, letters.width, letters.height); }
        else box = QFontMetricsF (f).boundingRect (QRectF (0, 0, room, 1e6), flags, text);
        if (points < 12 || (box.width() * c + box.height() * s <= mostWide + 0.5 && box.width() * s + box.height() * c <= mostHigh + 0.5)) break;
        points *= 0.93;
    }
    // Les lettres penchees et les accents depassent un peu de leur case
    const double edge = 0.15 * points, w = box.width() + 2 * edge, h = box.height() + 2 * edge;
    scale = std::min ({ scale, kPixels / w, kPixels / h });
    Drawn d;
    d.width = w;
    d.height = h;
    d.wide = w * c + h * s;
    d.high = w * s + h * c;
    d.image = QImage (std::max (1, (int) std::ceil (w * scale)), std::max (1, (int) std::ceil (h * scale)), QImage::Format_RGBA8888_Premultiplied);
    d.image.fill (Qt::transparent);
    QPainter p (&d.image);
    p.setRenderHints (QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.scale (d.image.width() / w, d.image.height() / h);
    p.setFont (f);
    p.setPen (color);
    if (stacked) for (const Letter& l : letters.letters) p.drawText (QPointF (edge + l.x, edge + l.y), l.text);
    else p.drawText (QRectF (edge, edge, box.width() + 0.5, box.height() + 0.5), flags, text);
    return d;
}
QPointF Title::at (const Drawn& d, double travelled) const
{
    const double x = side == Left ? -kWide / 2 + kEdge + d.wide / 2 : side == Right ? kWide / 2 - kEdge - d.wide / 2 : 0;
    const double y = place == Top ? -kHigh / 2 + kEdge + d.high / 2 : place == Bottom ? kHigh / 2 - kEdge - d.high / 2 : 0;
    if (move == Sideways) return { (kWide + d.wide) / 2 - std::fmod (travelled, kWide + d.wide), y };         // entre a droite, sort a gauche, revient
    if (move == Up) return { x, (kHigh + d.high) / 2 - std::fmod (travelled, kHigh + d.high) };
    return { x, y };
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
    QPointF c = at (d, move == Sideways ? (kWide + d.wide) / 2 : move == Up ? (kHigh + d.high) / 2 : 0);
    // Une longue phrase qui defile : son debut, plutot que son milieu
    if (move == Sideways && d.wide > kWide) c.setX ((d.wide - kWide) / 2);
    if (move == Up && d.high > kHigh) c.setY ((d.high - kHigh) / 2);
    p.translate (c);
    p.rotate (angle);
    p.drawImage (QRectF (-d.width / 2, -d.height / 2, d.width, d.height), d.image);
    return out;
}
