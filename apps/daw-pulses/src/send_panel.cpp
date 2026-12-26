#include "send_panel.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

SendPanel::SendPanel (const QString& t, QWidget* parent) : QFrame (parent, Qt::Popup), title (t)
{
    setAttribute (Qt::WA_DeleteOnClose);
    setObjectName ("sendPanel");
    resize (sizeHint());
}

void SendPanel::setRow (int bus, const QString& name, const QColor& color, int level)
{
    rows[(size_t) bus] = { name, color, level };
    update();
}

void SendPanel::openAt (const QPoint& at)
{
    QPoint p = at + QPoint (0, 4);
    if (const QScreen* s = parentWidget() ? parentWidget()->screen() : screen())
    {
        const QRect all = s->availableGeometry();
        p.setX (std::clamp (p.x(), all.left() + 4, std::max (all.left() + 4, all.right() - width() - 4)));
        if (p.y() + height() > all.bottom())
            p.setY (std::max (all.top() + 4, at.y() - height() - 22));
    }
    move (p);
    show();
    setFocus();
}

QRectF SendPanel::barOf (int bus) const { return { 112, 34.0 + bus * kRow + 5, width() - 112 - 48.0, kRow - 10.0 }; }

int SendPanel::rowAt (const QPointF& p) const
{
    const int b = (int) std::floor ((p.y() - 34) / kRow);
    return b >= 0 && b < 4 ? b : -1;
}

void SendPanel::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing, true);
    g.setPen (QColor (85, 85, 94));
    g.setBrush (QColor (28, 28, 34));
    g.drawRect (rect().adjusted (0, 0, -1, -1));
    QFont f = font();
    f.setPixelSize (13);
    f.setBold (true);
    g.setFont (f);
    g.setPen (QColor (230, 232, 238));
    g.drawText (QRectF (12, 6, width() - 24, 24), Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (title, Qt::ElideRight, width() - 24));
    f.setBold (false);
    for (int b = 0; b < 4; ++b)
    {
        const Row& r = rows[(size_t) b];
        const QRectF bar = barOf (b);
        g.setFont (f);
        g.setPen (r.color.lightness() < 140 ? r.color.lighter (135) : r.color);
        g.drawText (QRectF (12, bar.top(), 96, bar.height()), Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (r.name, Qt::ElideRight, 96));
        g.setPen (QColor (60, 60, 70));
        g.setBrush (QColor (18, 18, 22));
        g.drawRoundedRect (bar, 3, 3);
        if (r.level > 0)
        {
            g.setPen (Qt::NoPen);
            g.setBrush (r.color.darker (b == held ? 115 : 135));
            g.drawRoundedRect (QRectF (bar.left() + 1, bar.top() + 1, std::max (3.0, (bar.width() - 2) * r.level / 127.0), bar.height() - 2), 3, 3);
        }
        const double x100 = bar.left() + bar.width() * 100 / 127.0;   // 100 : autant que le son de la piste
        g.setPen (QColor (130, 130, 142));
        g.drawLine (QPointF (x100, bar.top() + 1), QPointF (x100, bar.top() + 5));
        g.drawLine (QPointF (x100, bar.bottom() - 5), QPointF (x100, bar.bottom() - 1));
        g.setPen (r.level > 0 ? QColor (240, 244, 250) : QColor (120, 120, 132));
        g.drawText (QRectF (bar.right() + 4, bar.top(), 34, bar.height()), Qt::AlignVCenter | Qt::AlignRight, QString::number (r.level));
    }
    f.setPixelSize (11);
    g.setFont (f);
    g.setPen (QColor (130, 130, 142));
    g.drawText (QRectF (12, height() - 24, width() - 24, 18), Qt::AlignVCenter | Qt::AlignLeft, tr ("Double-click: zero. Esc or a click outside: close"));
}

void SendPanel::set (int bus, int level, bool done)
{
    level = std::clamp (level, 0, 127);
    if (! done && level == rows[(size_t) bus].level)
        return;
    rows[(size_t) bus].level = level;
    update();
    emit changed (bus, level, done);
}

static int levelAt (const QRectF& bar, double x) { return (int) std::lround ((x - bar.left()) / bar.width() * 127.0); }

void SendPanel::mousePressEvent (QMouseEvent* e)
{
    if (! rect().contains (e->position().toPoint()))
    {
        close();
        return;
    }
    const int b = rowAt (e->position());
    if (e->button() != Qt::LeftButton || b < 0 || ! barOf (b).adjusted (-6, -4, 6, 4).contains (e->position()))
        return;
    held = b;
    emit starting();
    set (b, levelAt (barOf (b), e->position().x()), false);
    update();
}

void SendPanel::mouseMoveEvent (QMouseEvent* e)
{
    if (held >= 0)
        set (held, levelAt (barOf (held), e->position().x()), false);
}

void SendPanel::mouseReleaseEvent (QMouseEvent*)
{
    if (const int b = std::exchange (held, -1); b >= 0)
        set (b, rows[(size_t) b].level, true);
    update();
}

void SendPanel::mouseDoubleClickEvent (QMouseEvent* e)
{
    held = -1;
    const int b = rowAt (e->position());
    if (b < 0 || e->button() != Qt::LeftButton || ! rect().contains (e->position().toPoint()))
        return;
    emit starting();
    set (b, 0, true);
}

void SendPanel::wheelEvent (QWheelEvent* e)          // dans cette fenetre, la molette seule suffit : rien ne defile derriere
{
    const int b = rowAt (e->position()), d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
    e->accept();
    if (b < 0 || d == 0 || held >= 0)
        return;
    wheelRest += d / 60.0;                           // un cran de souris : 2
    const int step = (int) wheelRest;
    wheelRest -= step;
    if (step == 0)
        return;
    emit starting();
    set (b, rows[(size_t) b].level + step, true);
}

void SendPanel::keyPressEvent (QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        close();
    else if (e->key() == Qt::Key_Space && ! e->isAutoRepeat())
        emit playPressed();
    else
        QFrame::keyPressEvent (e);
}
