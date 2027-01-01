// Fuzzy VJing Player — voir views.h. Licence : GPLv3.
#include "views.h"
#include "style.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QHelpEvent>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QUrl>

namespace T = fuzzy::theme;
static const char kMove[] = "application/x-fuzzy-vj-slot";

Preview::Preview (const QColor& c, QWidget* parent) : QWidget (parent), line (c) { setMinimumSize (200, 112); }
QRect Preview::place() const { const QSize s = QSize (16, 9).scaled (size(), Qt::KeepAspectRatio); return { QPoint ((width() - s.width()) / 2, height() - s.height()), s }; }
void Preview::placeCorner()
{
    if (corner == nullptr) return;
    corner->adjustSize();
    const QRect r = place();
    const int beside = r.right() + 8, inside = r.right() - 8 - corner->width();
    const bool room = beside + corner->width() <= width();
    corner->move (room ? beside : inside, r.bottom() - corner->height() - (room ? 0 : 8));
}
void Preview::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHints (QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRect r = place();
    QPainterPath round;
    round.addRoundedRect (QRectF (r).adjusted (1, 1, -1, -1), 6, 6);
    // 30 fois par seconde : la decoupe ronde coute cher, on la garde pour les quatre coins. Le reste est un simple rectangle
    const auto picture = [&] { if (image.isNull()) p.fillRect (r, Qt::black); else p.drawImage (r, image); };
    const QRect in = r.adjusted (1, 1, -1, -1);
    const int c = 8;
    const QRect corners[4] { { in.left(), in.top(), c, c }, { in.right() + 1 - c, in.top(), c, c }, { in.left(), in.bottom() + 1 - c, c, c }, { in.right() + 1 - c, in.bottom() + 1 - c, c, c } };
    QRegion rest (in);
    for (const QRect& k : corners) rest -= k;
    p.setClipRegion (rest);
    picture();
    for (const QRect& k : corners)
    {
        QPainterPath square;
        square.addRect (k);
        p.setClipPath (round.intersected (square));
        picture();
    }
    p.setClipping (false);
    p.setPen (QPen (line, 2));
    p.drawPath (round);
}

Pads::Pads (Bank& b, QWidget* parent) : QWidget (parent), bank (b)
{
    setAcceptDrops (true);
    setMinimumSize (420, 4 * 64 + 3 * 8);
    connect (&bank, &Bank::changed, this, [this] (int i) { update (rectOf (i)); });
}
QRect Pads::rectOf (int slot) const
{
    const int cell = cellOf (slot), gap = 8;
    const double w = (width() - 3 * gap) / 4.0, h = (height() - 3 * gap) / 4.0;
    return QRectF ((cell % 4) * (w + gap), (cell / 4) * (h + gap), w, h).toRect();
}
int Pads::slotAt (QPoint p) const
{
    for (int i = 0; i < Bank::kSlots; ++i) if (rectOf (i).contains (p)) return i;
    return -1;
}
void Pads::setPlaying (int a, int b, int over, int words) { playing[0] = a; playing[1] = b; top = over; topText = words; update(); }

void Pads::paintEvent (QPaintEvent* e)
{
    QPainter p (this);
    p.setRenderHints (QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QFont f = font();
    f.setPixelSize (live ? 16 : 13);
    const int low = live ? 30 : 24, tag = live ? 26 : 20;     // la bande du nom, les reperes
    QFont bold = f;
    bold.setWeight (QFont::Bold);
    QFont tiny = bold;
    tiny.setPixelSize (11);
    for (int i = 0; i < Bank::kSlots; ++i)
    {
        const QRect r = rectOf (i);
        if (! e->rect().intersects (r)) continue;
        const Slot& s = bank.at (i);
        const bool a = playing[0] == i, b = playing[1] == i, over_ = top == i || topText == i, wrong = s.state == Slot::Missing || s.state == Slot::Bad;
        QPainterPath round;
        round.addRoundedRect (QRectF (r).adjusted (1.5, 1.5, -1.5, -1.5), 7, 7);
        p.save();
        p.setClipPath (round);
        p.fillRect (r, over == i ? T::buttonOver : vj::emptyPlace());
        if (s.own()) p.fillRect (r, QColor (11, 11, 14));
        const QRect strip (r.left(), r.bottom() - low + 1, r.width(), low);
        if (! s.picture.isNull())
        {
            const QRect room = r.adjusted (0, 0, 0, 1 - low);
            const QSize z = s.picture.size().scaled (room.size(), s.own() ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding);         // une forme se voit entiere
            p.setClipRect (room, Qt::IntersectClip);
            p.setOpacity (wrong ? 0.35 : 1);
            p.drawImage (QRect (room.center() - QPoint (z.width() / 2, z.height() / 2), z), s.picture);
            p.setOpacity (1);
            p.setClipPath (round);
        }
        if (s.state != Slot::Empty) p.fillRect (strip, T::bar);
        p.setFont (f);
        p.setPen (s.state == Slot::Empty ? T::dim : T::text);
        const QString mark = s.shape ? tr ("SHAPE") : s.title ? tr ("TEXT") : s.camera ? tr ("CAM") : s.fast || (s.clip && s.clip->reversible()) ? (s.reverse ? "REV" : "HAP") : "";       // une copie optimisee ; REV : a l'envers
        const int side = mark.isEmpty() ? 0 : QFontMetrics (tiny).horizontalAdvance (mark) + 8;
        const QString text = s.state != Slot::Empty ? s.name : live ? QString() : tr ("Drop a video");
        p.drawText (strip.adjusted (9, 0, -9, -1), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText (text, Qt::ElideRight, strip.width() - 18 - side));
        if (side > 0)
        {
            p.setFont (tiny);
            p.setPen (T::soft);
            p.drawText (strip.adjusted (9, 0, -9, -1), Qt::AlignVCenter | Qt::AlignRight, mark);
        }
        if (wrong || (s.state == Slot::Loading && s.picture.isNull()))
        {
            p.setFont (bold);
            p.setPen (wrong ? T::alert : T::soft);
            p.drawText (r.adjusted (36, 4, -8, -low), Qt::AlignCenter, s.state == Slot::Missing ? (s.camera ? tr ("Not connected") : tr ("Missing")) : s.state == Slot::Bad ? tr ("Unreadable") : tr ("Loading…"));
        }
        const auto badge = [&] (const QString& t, const QColor& back, const QColor& ink, bool right)
        {
            p.setFont (bold);
            const int w = p.fontMetrics().horizontalAdvance (t) + 14;
            const QRect z (right ? r.right() - 6 - w : r.left() + 7, r.top() + 7, w, tag);
            p.setPen (Qt::NoPen);
            p.setBrush (back);
            p.drawRoundedRect (z, 4, 4);
            p.setPen (ink);
            p.drawText (z, Qt::AlignCenter, t);
        };
        if (i < keys.size()) badge (QString (keys[i]), T::bar, T::text, false);
        if (a || b) badge (a && b ? "A B" : a ? "A" : "B", a ? vj::colorA : vj::colorB, T::onOrange, true);
        if (over_) badge (s.overMark(), vj::colorTop, T::onOrange, true);
        p.restore();
        p.setBrush (Qt::NoBrush);
        p.setPen (QPen (over_ ? vj::lineTop() : a ? vj::lineA() : b ? vj::lineB() : selected == i ? T::soft : T::button, a || b || over_ ? 3 : 2));
        p.drawPath (round);
    }
}
void Pads::mousePressEvent (QMouseEvent* e)
{
    grabbed = e->button() == Qt::LeftButton ? slotAt (e->position().toPoint()) : -1;
    pressedAt = e->position().toPoint();
    if (grabbed >= 0) emit pressed (grabbed);         // des l'appui, comme un pad
}
void Pads::mouseMoveEvent (QMouseEvent* e)
{
    // Loin et bouton tenu : on deplace le clip. Le seuil est large pour ne pas gener un clic rapide sur scene
    if (live || grabbed < 0 || ! (e->buttons() & Qt::LeftButton) || bank.at (grabbed).state == Slot::Empty) return;
    if ((e->position().toPoint() - pressedAt).manhattanLength() < 40) return;
    auto* data = new QMimeData;
    data->setData (kMove, QByteArray::number (grabbed));
    auto* drag = new QDrag (this);
    drag->setMimeData (data);
    drag->setPixmap (grab (rectOf (grabbed)));
    grabbed = -1;
    drag->exec (Qt::MoveAction);
}
void Pads::contextMenuEvent (QContextMenuEvent* e) { if (const int i = slotAt (e->pos()); i >= 0) emit menuAsked (i, e->globalPos()); }
static QStringList filesOf (const QMimeData* m)
{
    QStringList l;
    for (const QUrl& u : m->urls()) if (Bank::isVideo (u.toLocalFile())) l << u.toLocalFile();
    return l;
}
void Pads::dragEnterEvent (QDragEnterEvent* e) { if (e->mimeData()->hasFormat (kMove) || ! filesOf (e->mimeData()).isEmpty()) e->acceptProposedAction(); }
void Pads::dragMoveEvent (QDragMoveEvent* e)
{
    over = slotAt (e->position().toPoint());
    update();
    e->setAccepted (over >= 0);
}
void Pads::dragLeaveEvent (QDragLeaveEvent*) { over = -1; update(); }
void Pads::dropEvent (QDropEvent* e)
{
    const int to = slotAt (e->position().toPoint());
    over = -1;
    update();
    if (to < 0) return;
    e->acceptProposedAction();
    if (e->mimeData()->hasFormat (kMove)) emit moved (e->mimeData()->data (kMove).toInt(), to);
    else emit dropped (to, filesOf (e->mimeData()));
}
bool Pads::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)
    {
        auto* h = static_cast<QHelpEvent*> (e);
        const int i = slotAt (h->pos());
        if (i >= 0 && bank.at (i).state != Slot::Empty) QToolTip::showText (h->globalPos(), bank.at (i).own() ? (top == i || topText == i ? tr ("Shown now. Press again to remove it.") : tr ("Press to show it")) : bank.at (i).camera ? tr ("Camera: %1").arg (bank.at (i).camera->name) : bank.at (i).error.isEmpty() ? bank.at (i).path : bank.at (i).error + "\n" + bank.at (i).path, this, rectOf (i));
        else QToolTip::hideText();
        return true;
    }
    return QWidget::event (e);
}
