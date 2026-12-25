// Palette de patterns : voir palette_view.h
#include "palette_view.h"
#include "pattern_list.h"
#include "wheel_steps.h"

#include <QContextMenuEvent>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScrollBar>
#include <QTimer>

#include <algorithm>

using namespace session;

PaletteView::PaletteView (const seq::Sequencer& seqr, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (seqr), state (st)
{
    setFocusPolicy (Qt::NoFocus);
    setToolTip (tr ("Drag a pattern into a scene cell of its group (Edit on) · click = play it (Play on)"));
    setMouseTracking (true);
    bar = new QScrollBar (Qt::Vertical, this);
    bar->setSingleStep (kRowH);
    bar->hide();
    connect (bar, &QScrollBar::valueChanged, this, qOverload<> (&QWidget::update));
}

// ------------------------------------------------------------ en liste (L2)

void PaletteView::setList (bool on)
{
    if (on == list)
        return;
    list = on;
    seen = { -1, -1 };
    pressIndex = -1;
    refresh();
    emit listChanged (on);
}

void PaletteView::refresh()
{
    if (list)
    {
        const int g = state.group;
        patterns.clear();
        fresh = -1;
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (sequencer.hasPattern (g, i))
                patterns.push_back (i);
            else if (fresh < 0)
                fresh = i;
        place();
        const std::pair<int, int> now { g, sequencer.currentPattern (g) };
        if (now != seen && isVisible() && (! mayFollow || mayFollow()))
        {
            seen = now;
            if (const auto at = std::find (patterns.begin(), patterns.end(), now.second); at != patterns.end())
            {
                const int y = (int) (at - patterns.begin()) * kRowH, room = height() - 30;
                if (y < bar->value() || y + kRowH > bar->value() + room)
                    bar->setValue (y < bar->value() ? y - 4 : y + kRowH + 4 - room);
            }
        }
    }
    else
        bar->hide();
    update();
}

void PaletteView::place()
{
    const int room = std::max (0, height() - 30), need = ((int) patterns.size() + (fresh >= 0 ? 1 : 0)) * kRowH;
    bar->setGeometry (width() - 9, 30, 9, room);
    bar->setPageStep (room);
    bar->setRange (0, std::max (0, need - room));
    bar->setVisible (list && need > room);
}

QRectF PaletteView::rowRect (int n) const
{
    return QRectF (4, 31 + n * kRowH - bar->value(), width() - (bar->isVisibleTo (this) ? 16 : 8), 22);
}

void PaletteView::paintList (QPainter& p)
{
    const int g = state.group;
    p.save();
    p.setClipRect (QRectF (0, 30, width(), height() - 30));
    for (int n = 0; n < (int) patterns.size(); ++n)
        if (const QRectF r = rowRect (n); r.bottom() > 30 && r.top() < height() && sequencer.hasPattern (g, patterns[(size_t) n]))
            PatternRow::draw (p, r.adjusted (1, 1, -1, -1), PatternRow::of (sequencer, g, patterns[(size_t) n], groupColor (g)));
    if (fresh >= 0)
    {
        PatternRow::Look l;
        l.name = tr ("+ New pattern");
        l.color = groupColor (g);
        l.fresh = true;
        l.queued = fresh == sequencer.queuedPattern (g);
        PatternRow::draw (p, rowRect ((int) patterns.size()).adjusted (1, 1, -1, -1), l);
    }
    p.restore();
}

void PaletteView::wheelEvent (QWheelEvent* e)
{
    if (! list || bar->maximum() == 0)
        return QWidget::wheelEvent (e);
    if (const int n = wheelSteps (e, wheelRest, 2, kRowH))   // un cran : 2 lignes
        bar->setValue (bar->value() - n * kRowH);
    e->accept();
}

void PaletteView::resizeEvent (QResizeEvent*)
{
    place();
}

void PaletteView::showEvent (QShowEvent*)
{
    seen = { -1, -1 };                               // la mise en page d'abord : sa hauteur change encore
    QTimer::singleShot (0, this, [this] { refresh(); });
}

void PaletteView::leaveEvent (QEvent*)
{
    if (std::exchange (overButton, false))
        update();
}

QRectF PaletteView::square (int k) const
{
    return QRectF (4 + (k % 4) * kCell, 30 + (k / 4) * kCell, kCell - 4, kCell - 4);
}

int PaletteView::indexAt (const QPointF& p) const
{
    if (list)
    {
        for (int n = 0; p.y() >= 30 && n <= (int) patterns.size(); ++n)
            if (rowRect (n).contains (p))
                return n < (int) patterns.size() ? patterns[(size_t) n] : fresh;
        return -1;
    }
    for (int k = 0; k < 16; ++k)
        if (square (k).contains (p))
        {
            const int pad = 13 + k % 4 - 4 * (k / 4);   // comme les pads : 13 en haut a gauche
            return bank * 16 + pad - 1;
        }
    return -1;
}

void PaletteView::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.fillRect (rect(), QColor (14, 14, 18));
    const int g = state.group;
    const QColor color = groupColor (g);
    QFont f = font();
    f.setPixelSize (12);
    f.setBold (true);
    p.setFont (f);
    p.setPen (color);
    p.drawText (QRectF (6, 0, width() - 106, 28), Qt::AlignVCenter | Qt::AlignLeft,
                p.fontMetrics().elidedText (tr ("PALETTE %1").arg (groupTitle (state, g)), Qt::ElideRight, width() - 112));
    drawListIcon (p, listButton().center() - QPointF (6, 6), list, overButton ? QColor (255, 255, 255) : list ? QColor (252, 140, 40) : QColor (170, 170, 182));
    if (list)                                        // pas de pages : combien il y en a
    {
        f.setBold (false);
        p.setFont (f);
        p.setPen (QColor (160, 160, 172));
        p.drawText (QRectF (width() - 72, 0, 66, 28), Qt::AlignVCenter | Qt::AlignRight, patterns.size() == 1 ? tr ("1 pattern") : tr ("%1 patterns").arg (patterns.size()));
        paintList (p);
        return;
    }
    p.setPen (QColor (200, 200, 210));
    p.drawText (QRectF (width() - 48, 0, 22, 28), Qt::AlignCenter, QString::number (bank + 1));
    for (const bool left : { true, false })
    {
        const QRectF a = left ? bankLeft() : bankRight();
        p.setPen (Qt::NoPen);
        p.setBrush (QColor (44, 44, 54));
        p.drawRoundedRect (a, 3, 3);
        p.setPen (QColor (220, 220, 230));
        p.drawText (a, Qt::AlignCenter, left ? QString::fromUtf8 ("◀") : QString::fromUtf8 ("▶"));
    }
    f.setBold (false);
    f.setPixelSize (11);
    p.setFont (f);
    const int cur = sequencer.groupOff (g) ? -1 : sequencer.currentPattern (g);
    for (int k = 0; k < 16; ++k)
    {
        const int pad = 13 + k % 4 - 4 * (k / 4);
        const int i = bank * 16 + pad - 1;
        const QRectF r = square (k);
        const bool exists = sequencer.hasPattern (g, i);
        p.setPen (exists ? Qt::NoPen : QPen (QColor (44, 44, 52)));
        p.setBrush (i == cur ? color : exists ? color.darker (240) : QColor (20, 20, 25));
        p.drawRoundedRect (r, 5, 5);
        p.setPen (i == cur ? QColor (15, 15, 18) : exists ? QColor (235, 235, 242) : QColor (80, 80, 90));
        p.drawText (r.adjusted (5, 3, -3, -3), Qt::AlignTop | Qt::AlignLeft, QString::number (i + 1));
        if (exists)
        {
            QString name = QString::fromStdString (sequencer.patternName (g, i));
            if (name.isEmpty())
                name = QString ("Pat%1").arg (i + 1);
            p.drawText (r.adjusted (3, 14, -3, -3), Qt::AlignCenter | Qt::TextWordWrap, name);
        }
    }
}

void PaletteView::mousePressEvent (QMouseEvent* e)
{
    pressPos = e->position();
    pressIndex = -1;
    if (e->button() != Qt::LeftButton)
        return;
    if (listButton().contains (pressPos))
        return setList (! list);
    if (! list && (bankLeft().contains (pressPos) || bankRight().contains (pressPos)))
    {
        bank = (bank + (bankLeft().contains (pressPos) ? 3 : 1)) % 4;
        update();
        return;
    }
    const int i = indexAt (pressPos);
    if (i >= 0 && (list || sequencer.hasPattern (state.group, i)))   // liste : aussi « + New pattern »
        pressIndex = i;
}

void PaletteView::mouseMoveEvent (QMouseEvent* e)
{
    if (const bool over = listButton().contains (e->position()); over != overButton)
    {
        overButton = over;
        setToolTip (over ? (list ? tr ("List: click to show the squares") : tr ("Squares: click to show a list"))
                         : tr ("Drag a pattern into a scene cell of its group (Edit on) · click = play it (Play on)"));
        update();
    }
    if (pressIndex < 0 || ! sequencer.hasPattern (state.group, pressIndex) || ! (e->buttons() & Qt::LeftButton) || (e->position() - pressPos).manhattanLength() < 6)
        return;
    // Glisser : le carre suit la souris
    const int g = state.group, i = pressIndex;
    pressIndex = -1;
    auto* mime = new QMimeData;
    mime->setData ("application/x-fuzzy-pattern", QByteArray::number (g) + "," + QByteArray::number (i));
    auto* drag = new QDrag (this);
    drag->setMimeData (mime);
    QPixmap pix (kCell - 4, 30);
    pix.fill (groupColor (g));
    {
        QPainter q (&pix);
        q.setPen (QColor (15, 15, 18));
        QString name = QString::fromStdString (sequencer.patternName (g, i));
        q.drawText (pix.rect(), Qt::AlignCenter, QString ("%1%2").arg (groupName (g)).arg (name.isEmpty() ? QString ("P%1").arg (i + 1) : name));
    }
    drag->setPixmap (pix);
    drag->setHotSpot (QPoint (pix.width() / 2, pix.height() / 2));
    drag->exec (Qt::CopyAction);
}

void PaletteView::contextMenuEvent (QContextMenuEvent* e)
{
    const int i = indexAt (e->pos());
    if (i >= 0)
        emit squareMenu (i, e->globalPos());
}

void PaletteView::mouseReleaseEvent (QMouseEvent* e)
{
    if (pressIndex >= 0 && (e->position() - pressPos).manhattanLength() < 6)
    {
        if (sequencer.hasPattern (state.group, pressIndex))
            emit playRequested (state.group, pressIndex);   // simple clic : le jouer
        else if (indexAt (e->position()) == pressIndex)
            emit newRequested (pressIndex);
    }
    pressIndex = -1;
}
