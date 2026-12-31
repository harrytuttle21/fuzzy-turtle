// Fuzzy Quick Audio Editor — les petites icones des outils, dessinees sur une grille de 24 (sans Qt SVG). Licence : GPLv3.
#pragma once
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <fuzzy/theme.h>

enum class Tool { cut, copy, paste, remove, trim, split, marker, duplicate, silence, reverse, channels, fadeIn, fadeOut, volume, normalize };

inline void drawTool (QPainter& g, Tool t)
{
    const auto line = [&] (std::initializer_list<QPointF> p) { g.drawPolyline (QPolygonF (QList<QPointF> (p))); };
    const auto wave = [&] (double y) { line ({ { 3, y }, { 5, y }, { 7, y - 3 }, { 10, y + 3 }, { 13, y - 3 }, { 16, y + 3 }, { 18, y }, { 21, y } }); };
    switch (t)
    {
        case Tool::cut:
            g.drawEllipse (QPointF (6, 6), 2.6, 2.6);
            g.drawEllipse (QPointF (6, 18), 2.6, 2.6);
            line ({ { 8.2, 7.6 }, { 20, 17 } });
            line ({ { 8.2, 16.4 }, { 20, 7 } });
            break;
        case Tool::copy:
            g.drawRoundedRect (QRectF (9, 9, 11, 11), 2, 2);
            line ({ { 5.5, 15 }, { 4, 15 }, { 4, 4 }, { 15, 4 }, { 15, 5.5 } });
            break;
        case Tool::paste:
            g.drawRoundedRect (QRectF (5, 5, 14, 16), 2, 2);
            line ({ { 9, 5 }, { 9, 3 }, { 15, 3 }, { 15, 5 } });
            line ({ { 9, 11 }, { 15, 11 } });
            line ({ { 9, 15.5 }, { 15, 15.5 } });
            break;
        case Tool::remove:
            line ({ { 4, 7 }, { 20, 7 } });
            line ({ { 9, 7 }, { 9, 4 }, { 15, 4 }, { 15, 7 } });
            line ({ { 6, 7 }, { 7, 20 }, { 17, 20 }, { 18, 7 } });
            line ({ { 10, 11 }, { 10, 16 } });
            line ({ { 14, 11 }, { 14, 16 } });
            break;
        case Tool::trim:
            line ({ { 7, 4 }, { 4, 4 }, { 4, 20 }, { 7, 20 } });
            line ({ { 17, 4 }, { 20, 4 }, { 20, 20 }, { 17, 20 } });
            line ({ { 8.5, 11 }, { 8.5, 13 } });
            line ({ { 12, 8 }, { 12, 16 } });
            line ({ { 15.5, 10 }, { 15.5, 14 } });
            break;
        case Tool::split:
            line ({ { 12, 3 }, { 12, 21 } });
            line ({ { 8, 8 }, { 4, 12 }, { 8, 16 } });
            line ({ { 16, 8 }, { 20, 12 }, { 16, 16 } });
            break;
        case Tool::marker: line ({ { 6, 21 }, { 6, 4 }, { 18, 4 }, { 15, 8 }, { 18, 12 }, { 6, 12 } }); break;
        case Tool::duplicate:
        {
            g.drawRoundedRect (QRectF (3, 7, 8, 10), 1.5, 1.5);
            QPen p = g.pen();
            p.setDashPattern ({ 0.9, 1.7 });
            g.setPen (p);
            g.drawRoundedRect (QRectF (13.5, 7, 8, 10), 1.5, 1.5);
            break;
        }
        case Tool::silence:                           // une onde barree
            line ({ { 3, 11 }, { 3, 13 } });
            line ({ { 7.5, 8 }, { 7.5, 16 } });
            line ({ { 12, 5 }, { 12, 19 } });
            line ({ { 16.5, 8 }, { 16.5, 16 } });
            line ({ { 21, 11 }, { 21, 13 } });
            line ({ { 4, 20 }, { 20, 4 } });
            break;
        case Tool::reverse:
            line ({ { 20, 12 }, { 5, 12 } });
            line ({ { 10, 6 }, { 4, 12 }, { 10, 18 } });
            line ({ { 20, 6 }, { 20, 18 } });
            break;
        case Tool::channels: wave (7.5); wave (16.5); break;
        case Tool::fadeIn: g.drawPolygon (QPolygonF ({ { 3, 19 }, { 21, 5 }, { 21, 19 } })); break;
        case Tool::fadeOut: g.drawPolygon (QPolygonF ({ { 21, 19 }, { 3, 5 }, { 3, 19 } })); break;
        case Tool::volume:
            g.drawPolygon (QPolygonF ({ { 4, 9 }, { 8, 9 }, { 13, 5 }, { 13, 19 }, { 8, 15 }, { 4, 15 } }));
            g.drawArc (QRectF (12, 8, 8, 8), -50 * 16, 100 * 16);
            g.drawArc (QRectF (9, 4.5, 15, 15), -50 * 16, 100 * 16);
            break;
        case Tool::normalize:                         // des barres sous une limite
            line ({ { 3, 4 }, { 21, 4 } });
            line ({ { 6, 20 }, { 6, 14 } });
            line ({ { 10, 20 }, { 10, 8 } });
            line ({ { 14, 20 }, { 14, 11 } });
            line ({ { 18, 20 }, { 18, 8 } });
            break;
    }
}
inline QPixmap toolPixmap (Tool t, const QColor& c)
{
    QPixmap p (60, 60);
    p.fill (Qt::transparent);
    QPainter g (&p);
    g.setRenderHint (QPainter::Antialiasing);
    g.scale (2.5, 2.5);
    g.setPen (QPen (c, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    g.setBrush (Qt::NoBrush);
    drawTool (g, t);
    g.end();
    p.setDevicePixelRatio (3);                        // 20 points, net sur un ecran Retina
    return p;
}
inline QIcon toolIcon (Tool t)
{
    namespace T = fuzzy::theme;
    QIcon i;
    for (const auto state : { QIcon::Off, QIcon::On })
        for (const auto mode : { QIcon::Normal, QIcon::Active, QIcon::Selected, QIcon::Disabled })
            i.addPixmap (toolPixmap (t, mode == QIcon::Disabled ? T::dim : state == QIcon::On ? T::onOrange : T::text), mode, state);
    return i;
}
