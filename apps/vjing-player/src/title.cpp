// Fuzzy VJing Player — voir title.h. Licence : GPLv3.
#include "title.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

static const char* const kMoveIds[Title::kMoves] { "still", "sideways", "up" };          // dans les projets : ne jamais changer
static const char* const kPlaceIds[Title::kPlaces] { "top", "middle", "bottom" };
static const char* const kSideIds[Title::kSides] { "left", "center", "right" };
static const char* const kStyleIds[Title::kStyles] { "none", "outline", "shadow", "neon", "wave", "glitch", "typewriter" };
static constexpr double kWide = 1600, kHigh = 900, kEdge = 48;
static constexpr int kPixels = 4096;                  // au-dela, certaines cartes graphiques refusent l'image

QString Title::clean (const QString& t) { return t.simplified().left (kLongest); }
QString Title::name() const { return text.isEmpty() ? QCoreApplication::translate ("Title", "Text") : text; }
bool Title::fontIsHere() const { return QFontDatabase::hasFamily (font); }
QJsonObject Title::toJson() const
{
    return { { "text", text }, { "font", font }, { "color", color.name() }, { "size", size }, { "speed", speed }, { "move", kMoveIds[move] }, { "place", kPlaceIds[place] }, { "beat", beat },
             { "side", kSideIds[side] }, { "writing", stacked ? "vertical" : "horizontal" }, { "angle", angle }, { "on", idOf (on) }, { "style", kStyleIds[style] }, { "amount", amount } };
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
    for (int i = 0; i < kStyles; ++i) if (o["style"].toString() == kStyleIds[i]) t.style = (Style) i;
    t.amount = std::clamp (o["amount"].toInt (50), 0, 100);
    return t;
}
// Le texte mis en page : des morceaux a ecrire, et la place de chaque lettre pour la machine a ecrire
namespace
{
struct Piece { QString text; double x, y; };          // le debut de sa ligne de base
struct Laid { std::vector<Piece> pieces; std::vector<std::array<double, 3>> letters; double width = 0, height = 0; };
}
static QStringList lettersOf (const QString& t)
{
    QStringList l;
    QTextBoundaryFinder f (QTextBoundaryFinder::Grapheme, t);
    for (qsizetype from = 0, to = f.toNextBoundary(); to > from; from = to, to = f.toNextBoundary()) l << t.mid (from, to - from);
    return l;
}
static Laid stack (const QFont& f, double points, const QString& text, double room, Title::Place place)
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
    Laid s;
    for (const Column& c : columns) { s.height = std::max (s.height, c.height); s.width += c.width + (s.width > 0 ? gap : 0); }
    double x = 0;
    for (const Column& c : columns)
    {
        double y = place == Title::Top ? 0 : place == Title::Bottom ? s.height - c.height : (s.height - c.height) / 2;
        for (const QString& one : c.letters)
        {
            if (one == " ") { y += space; continue; }
            s.pieces.push_back ({ one, x + (c.width - m.horizontalAdvance (one)) / 2, y + 0.07 * points - top });
            y += step;
            s.letters.push_back ({ x - gap / 2, x + c.width + gap / 2, y });
        }
        x += c.width + gap;
    }
    return s;
}
static Laid rows (const QFont& f, const QString& text, double room, Title::Side side)
{
    const QFontMetricsF m (f);
    QStringList lines;
    for (const QString& word : text.split (' ', Qt::SkipEmptyParts))
        if (lines.isEmpty() || m.horizontalAdvance (lines.back() + " " + word) > room) lines << word; else lines.back() += " " + word;
    Laid l;
    for (const QString& t : lines) l.width = std::max (l.width, m.horizontalAdvance (t));
    for (int i = 0; i < (int) lines.size(); ++i)
    {
        const QString& t = lines[i];
        const double left = l.width - m.horizontalAdvance (t), x = side == Title::Left ? 0 : side == Title::Right ? left : left / 2, y = i * m.lineSpacing();
        l.pieces.push_back ({ t, x, y + m.ascent() });
        QString done;
        for (const QString& c : lettersOf (t)) { done += c; if (c != " ") l.letters.push_back ({ y, y + m.lineSpacing(), x + m.horizontalAdvance (done) }); }
    }
    l.height = std::max (0.0, double (lines.size()) - 1) * m.lineSpacing() + m.height();
    return l;
}
// Un halo autour de ce qui est peint : le meme dessin en petit, floute trois fois, puis agrandi
static QImage halo (const QImage& ink, double radius, const QColor& c)
{
    const int by = 4, w = std::max (1, ink.width() / by), h = std::max (1, ink.height() / by), r = std::max (1, (int) std::lround (radius / by / 1.7));
    const QImage small = ink.scaled (w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat (QImage::Format_Alpha8);
    std::vector<int> a (size_t (w) * size_t (h)), b (a.size());
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) a[size_t (y * w + x)] = small.constScanLine (y)[x] * 256;
    const auto pass = [&] (int lines, int n, int line, int step)           // une moyenne glissante, dans un sens
    {
        for (int l = 0; l < lines; ++l)
        {
            const auto at = [&] (int i) -> int { return i < 0 || i >= n ? 0 : a[size_t (l * line + i * step)]; };
            long long sum = 0;
            for (int i = -r; i <= r; ++i) sum += at (i);
            for (int i = 0; i < n; ++i) { b[size_t (l * line + i * step)] = (int) (sum / (2 * r + 1)); sum += at (i + r + 1) - at (i - r); }
        }
        a.swap (b);
    };
    for (int turn = 0; turn < 3; ++turn) { pass (h, w, w, 1); pass (w, h, 1, w); }
    QImage out (w, h, QImage::Format_RGBA8888_Premultiplied);
    for (int y = 0; y < h; ++y)
    {
        uchar* p = out.scanLine (y);
        for (int x = 0; x < w; ++x, p += 4)
        {
            const int v = std::min (255, a[size_t (y * w + x)] * 2 / 256);                    // un flou seul serait trop pale
            p[0] = uchar (c.red() * v / 255);
            p[1] = uchar (c.green() * v / 255);
            p[2] = uchar (c.blue() * v / 255);
            p[3] = uchar (v);
        }
    }
    return out;
}
Title::Drawn Title::draw (double scale) const
{
    if (text.isEmpty()) return {};
    const double turn = angle * M_PI / 180, c = std::abs (std::cos (turn)), s = std::abs (std::sin (turn));
    const double mostWide = move == Sideways ? 1e6 : kWide * 0.92, mostHigh = move == Up ? 1e6 : kHigh * 0.9;
    const double along = stacked ? s : c, across = stacked ? c : s;                                 // de combien une ligne avance, de cote et de haut
    const double room = std::min ({ 1e6, mostWide / std::max (along, 1e-9), mostHigh / std::max (across, 1e-9) });
    double points = 32 + 2.56 * size;
    QFont f (font);
    f.setBold (true);
    Laid laid;
    for (int again = 0; again < 60; ++again)          // un mot plus large que l'ecran, ou trop de lignes : plus petit
    {
        f.setPixelSize (std::max (8, (int) std::lround (points)));
        laid = stacked ? stack (f, points, text, room, place) : rows (f, text, room, side);
        if (points < 12 || (laid.width * c + laid.height * s <= mostWide + 0.5 && laid.width * s + laid.height * c <= mostHigh + 0.5)) break;
        points *= 0.93;
    }
    // Les lettres penchees et les accents depassent un peu de leur case. Un style deborde en plus, sans compter dans la place du texte
    const double force = amount / 100.0, edge = 0.15 * points, pen = (0.02 + 0.1 * force) * points, far = (0.02 + 0.14 * force) * points, glow = (0.12 + 0.45 * force) * points;
    const double more = style == Outline ? pen / 2 : style == Shadow ? far : style == Neon ? 2 * glow : style == Glitch ? 3 * shift() * points : 0;
    const double swing = style == Wave ? waveHigh() * points : 0;
    const double left = edge + more + (stacked ? swing : 0), top = edge + more + (stacked ? 0 : swing), w = laid.width + 2 * left, h = laid.height + 2 * top;
    scale = std::min ({ scale, kPixels / w, kPixels / h });
    Drawn d;
    d.width = w;
    d.height = h;
    d.points = points;
    const double w0 = laid.width + 2 * edge, h0 = laid.height + 2 * edge;
    d.wide = w0 * c + h0 * s;
    d.high = w0 * s + h0 * c;
    d.spanWide = w * c + h * s;
    d.spanHigh = w * s + h * c;
    for (const auto& l : laid.letters)
        if (stacked) d.letters << Drawn::Cell { float ((left + l[0]) / w), float ((left + l[1]) / w), float ((top + l[2]) / h) };
        else d.letters << Drawn::Cell { float ((top + l[0]) / h), float ((top + l[1]) / h), float ((left + l[2]) / w) };
    d.image = QImage (std::max (1, (int) std::ceil (w * scale)), std::max (1, (int) std::ceil (h * scale)), QImage::Format_RGBA8888_Premultiplied);
    d.image.fill (Qt::transparent);
    const double sx = d.image.width() / w, sy = d.image.height() / h;
    const auto write = [&] (QPainter& p, const QColor& ink, double move)
    {
        p.setRenderHints (QPainter::Antialiasing | QPainter::TextAntialiasing);
        p.scale (sx, sy);
        p.setFont (f);
        p.setPen (ink);
        for (const Piece& l : laid.pieces) p.drawText (QPointF (left + l.x + move, top + l.y + move), l.text);
        p.resetTransform();
    };
    QPainter p (&d.image);
    if (style == Outline)
    {
        p.setRenderHint (QPainter::Antialiasing);
        p.scale (sx, sy);
        p.setPen (QPen (color, pen, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Lettre par lettre : bien plus rapide que le tout. Une police variable a des lettres faites de morceaux qui se croisent : chacune est nettoyee, une seule fois
        QHash<QString, QPainterPath> clean;
        const QFontMetricsF m (f);
        for (const Piece& l : laid.pieces)
        {
            if (l.text.isRightToLeft()) { QPainterPath path; path.addText (QPointF (left + l.x, top + l.y), f, l.text); p.drawPath (path); continue; }        // des lettres liees
            QString done;
            for (const QString& one : lettersOf (l.text))
            {
                if (! clean.contains (one)) { QPainterPath q; q.addText (QPointF(), f, one); clean[one] = q.simplified(); }
                p.drawPath (clean[one].translated (left + l.x + m.horizontalAdvance (done), top + l.y));
                done += one;
            }
        }
        return d;
    }
    if (style == Shadow) write (p, QColor (0, 0, 0, 190), far);
    if (style == Neon)
    {
        QImage ink (d.image.size(), QImage::Format_RGBA8888_Premultiplied);
        ink.fill (Qt::transparent);
        { QPainter q (&ink); write (q, Qt::white, 0); }
        p.setRenderHint (QPainter::SmoothPixmapTransform);
        for (const double radius : { glow, 0.07 * points }) p.drawImage (d.image.rect(), halo (ink, radius * sy, color));
        write (p, QColor ((color.red() + 3 * 255) / 4, (color.green() + 3 * 255) / 4, (color.blue() + 3 * 255) / 4), 0);          // le tube, presque blanc
        return d;
    }
    write (p, color, 0);
    return d;
}
Title::Drawn::Cell Title::written (const Drawn& d, double age) const
{
    const int n = (int) d.letters.size();
    if (style != Typewriter || n == 0) return { 2, 2, 2 };
    const double rate = 3 + 0.27 * amount;            // de 3 a 30 lettres par seconde
    const int seen = (int) std::floor (std::fmod (age, n / rate + 6) * rate);          // ecrit, reste 6 secondes, recommence
    if (seen <= 0) return { -1, -1, -1 };
    if (seen >= n) return { 2, 2, 2 };
    return d.letters[seen - 1];
}
QPointF Title::at (const Drawn& d, double travelled) const
{
    const double x = side == Left ? -kWide / 2 + kEdge + d.wide / 2 : side == Right ? kWide / 2 - kEdge - d.wide / 2 : 0;
    const double y = place == Top ? -kHigh / 2 + kEdge + d.high / 2 : place == Bottom ? kHigh / 2 - kEdge - d.high / 2 : 0;
    if (move == Sideways) return { (kWide + d.spanWide) / 2 - std::fmod (travelled, kWide + d.spanWide), y };         // entre a droite, sort a gauche, revient
    if (move == Up) return { x, (kHigh + d.spanHigh) / 2 - std::fmod (travelled, kHigh + d.spanHigh) };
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
    QPointF c = at (d, move == Sideways ? (kWide + d.spanWide) / 2 : move == Up ? (kHigh + d.spanHigh) / 2 : 0);
    // Une longue phrase qui defile : son debut, plutot que son milieu
    if (move == Sideways && d.wide > kWide) c.setX ((d.wide - kWide) / 2);
    if (move == Up && d.high > kHigh) c.setY ((d.high - kHigh) / 2);
    p.translate (c);
    p.rotate (angle);
    p.drawImage (QRectF (-d.width / 2, -d.height / 2, d.width, d.height), d.image);
    return out;
}
