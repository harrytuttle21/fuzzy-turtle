// Fuzzy DAW Pulses — vue Setlist : voir setlist_view.h. Licence : GPLv3.
#include "setlist_view.h"
#include "live_notes.h"

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QSettings>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace
{
const QColor kBack (15, 15, 19), kPanel (23, 23, 28), kRow (28, 28, 34), kButton (36, 36, 44), kInk (240, 240, 245), kSoft (180, 180, 192), kDim (143, 143, 156),
    kOrange (255, 102, 0), kOrangeLine (255, 133, 51), kDark (20, 20, 24), kRed (255, 107, 107), kAmber (255, 210, 122), kGreen (126, 224, 138);

QFont withPx (QFont f, double px, bool bold)
{
    f.setPixelSize (std::max (10, (int) std::lround (px)));
    f.setBold (bold);
    return f;
}
}

// ------------------------------------------------------------------------------ NEXT

HoldButton::HoldButton (QWidget* parent) : QPushButton (parent)
{
    setFocusPolicy (Qt::NoFocus);
    tick.setInterval (30);
    QObject::connect (&tick, &QTimer::timeout, this, [this]
    {
        if (since.elapsed() < kHoldMs)
        {
            update();
            return;
        }
        cancel();
        if (fired)
            fired();
    });
}

void HoldButton::setHold (bool on)
{
    if (hold == on)
        return;
    hold = on;
    cancel();                                        // la musique s'est arretee pendant l'appui : on recommence
}

void HoldButton::cancel()
{
    tick.stop();
    setDown (false);
    update();
}

void HoldButton::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || ! isEnabled())
        return;
    setDown (true);
    if (hold)
    {
        since.start();
        tick.start();
    }
}

void HoldButton::mouseReleaseEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || ! isDown())
        return;
    const bool in = rect().contains (e->position().toPoint()), was = tick.isActive();
    cancel();
    if (was ? (bool) tooShort : in && ! hold && fired)
        was ? tooShort() : fired();
}

void HoldButton::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect (QRectF (rect()).adjusted (0.5, 0.5, -0.5, -0.5), 8, 8);
    const bool on = isEnabled();
    p.fillPath (shape, ! on ? kButton : hold ? QColor (90, 42, 8) : isDown() ? kOrangeLine : kOrange);
    if (tick.isActive())
    {
        p.setClipRect (QRectF (0, 0, width() * std::min (1.0, since.elapsed() / double (kHoldMs)), height()));
        p.fillPath (shape, kOrange);
        p.setClipping (false);
    }
    p.setPen (! on ? kDim : hold ? QColor (255, 255, 255) : kDark);
    const bool two = ! under.isEmpty() && height() > px * 2.1;
    p.setFont (withPx (font(), px, true));
    const double big = p.fontMetrics().height(), word = p.fontMetrics().horizontalAdvance (text());
    if (two)
    {
        const QFont small = withPx (font(), std::max (11.0, px * 0.58), true);
        const double h = big + QFontMetricsF (small).height(), y = (height() - h) / 2;
        p.drawText (QRectF (0, y, width(), big), Qt::AlignCenter, text());
        p.setFont (small);
        p.drawText (QRectF (8, y + big, width() - 16, h - big), Qt::AlignCenter, p.fontMetrics().elidedText (under, Qt::ElideRight, width() - 16));
        return;
    }
    const QFont small = withPx (font(), std::max (11.0, px * 0.68), true);
    const double room = width() - word - 34, w = under.isEmpty() || room < 40 ? 0 : std::min (room, QFontMetricsF (small).horizontalAdvance (under) + 2) + 10;
    const double x = (width() - word - w) / 2;
    p.drawText (QRectF (x, 0, word + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (w > 0)
    {
        p.setFont (small);
        p.drawText (QRectF (x + word + 10, 0, w, height()), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText (under, Qt::ElideRight, (int) w - 8));
    }
}

// ------------------------------------------------------------------------------ la liste

TitleList::TitleList (QWidget* parent) : QWidget (parent)
{
    setMouseTracking (true);
    setFocusPolicy (Qt::NoFocus);
}

void TitleList::setRows (const std::vector<Row>& r)
{
    if (r == rows)
        return;
    if (r.size() != rows.size())
        pressed = drop = button = -1;
    rows = r;
    fit();
}

void TitleList::setEditing (bool on)
{
    editing = on;
    pressed = drop = button = -1;
    update();
}

void TitleList::setRowHeight (double h)
{
    high = h;
    fit();
}

void TitleList::fit()
{
    setMinimumHeight ((int) std::ceil (rows.size() * (high + 4)));
    update();
}

QRectF TitleList::rowRect (int i) const { return { 0, i * (high + 4), (double) width(), high }; }

int TitleList::rowAt (double y) const
{
    const int i = (int) std::floor (y / (high + 4));
    return i >= 0 && i < (int) rows.size() && rowRect (i).contains (1, y) ? i : -1;
}

int TitleList::dropAt (double y) const { return std::clamp ((int) std::floor (y / (high + 4)), 0, std::max (0, (int) rows.size() - 1)); }

QRectF TitleList::buttonRect (int i, Button b) const
{
    if (! editing || i < 0 || i >= (int) rows.size())
        return {};
    const Row& r = rows[(size_t) i];
    const double h = std::min (high - 8, 44.0), y = rowRect (i).center().y() - h / 2;
    double x = width() - 8.0;
    for (const auto& [which, wide, on] : { std::tuple { Remove, h, true }, std::tuple { Fix, 84.0, r.trouble != Trouble::None },
                                           std::tuple { Discard, 78.0, r.changed }, std::tuple { Keep, 60.0, r.changed } })
        if (on)
        {
            x -= wide;
            if (which == b)
                return { x, y, wide, h };
            x -= 6;
        }
    return {};
}

void TitleList::paintEvent (QPaintEvent* e)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    const double px = std::clamp (high * 0.36, 12.0, 60.0);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const QRectF r = rowRect (i);
        if (! e->region().intersects (r.toAlignedRect()))
            continue;
        const Row& row = rows[(size_t) i];
        const bool current = row.kind == Kind::Current && ! editing;
        QColor back = current ? kOrange : i == hover && ! editing ? kButton : kRow, ink = current ? kDark : row.kind == Kind::Played && ! editing ? kDim : kInk;
        QColor line = row.kind == Kind::Next && ! editing ? kOrangeLine : QColor();
        if (row.trouble == Trouble::NotFound)
            line = kRed, back = QColor (42, 26, 28), ink = kInk;
        else if (row.trouble == Trouble::Missing && ! current)
            line = kAmber, back = QColor (38, 34, 26);
        if (i == pressed && drop >= 0)
            p.setOpacity (0.45);
        p.setPen (line.isValid() ? QPen (line, 2) : QPen (Qt::NoPen));
        p.setBrush (back);
        p.drawRoundedRect (r.adjusted (1, 1, -1, -1), 6, 6);
        double x = 14;
        p.setFont (withPx (font(), px * 0.8, true));
        p.setPen (ink);
        if (editing)                                 // la poignee : on tire la ligne pour la ranger
        {
            p.setPen (QPen (kDim, 2));
            p.drawLine (QPointF (x, r.center().y() - 4), QPointF (x + 14, r.center().y() - 4));
            p.drawLine (QPointF (x, r.center().y() + 4), QPointF (x + 14, r.center().y() + 4));
            x += 26;
            p.setPen (kDim);
        }
        const double number = p.fontMetrics().horizontalAdvance ("00") + 12;
        p.drawText (QRectF (x, r.top(), number, r.height()), Qt::AlignVCenter | Qt::AlignLeft, QString::number (i + 1));
        x += number;
        double right = width() - 14.0;
        for (const Button b : { Remove, Fix, Discard, Keep })
        {
            const QRectF at = buttonRect (i, b);
            if (at.isEmpty())
                continue;
            right = at.left() - 10;
            const bool strong = b == Keep, down = pressed == i && button == (int) b;
            p.setPen (Qt::NoPen);
            p.setBrush (strong ? (down ? kOrangeLine : kOrange) : down ? QColor (70, 70, 84) : QColor (52, 52, 62));
            p.drawRoundedRect (at, 6, 6);
            p.setPen (strong ? kDark : kInk);
            p.setFont (withPx (font(), b == Remove ? 18 : 13, true));
            p.drawText (at, Qt::AlignCenter, b == Keep ? tr ("Keep") : b == Discard ? tr ("Discard") : b == Remove ? QString (QChar (0xd7))
                                                       : row.trouble == Trouble::NotFound ? tr ("Locate...") : tr ("Show"));
        }
        const QString note = row.trouble != Trouble::None || row.changed || ! editing ? row.right : QString();
        p.setFont (withPx (font(), px * 0.78, true));
        const double w = p.fontMetrics().horizontalAdvance (note) + 2.0, shown = std::min (w, (right - x) * 0.6);
        p.setPen (current ? kDark : row.trouble == Trouble::NotFound ? QColor (255, 156, 156) : row.trouble == Trouble::Missing || row.changed ? kAmber : ink);
        p.drawText (QRectF (right - shown, r.top(), shown, r.height()), Qt::AlignVCenter | Qt::AlignRight, p.fontMetrics().elidedText (note, Qt::ElideRight, (int) shown));
        p.setPen (ink);
        p.setFont (withPx (font(), px, true));
        const double room = right - shown - 10 - x;
        if (const double wide = p.fontMetrics().horizontalAdvance (row.name) + 2.0; wide > room)   // NOM1 : nom long : plus petit, puis coupe
            p.setFont (withPx (font(), px * std::max (0.68, 0.97 * room / wide), true));
        p.drawText (QRectF (x, r.top(), room, r.height()), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText (row.name, Qt::ElideRight, (int) room));
        p.setOpacity (1);
    }
    if (drop >= 0 && pressed >= 0 && drop != pressed)   // ou le titre se rangera
    {
        const double y = drop > pressed ? rowRect (drop).bottom() + 2 : rowRect (drop).top() - 2;
        p.setPen (QPen (kOrangeLine, 3));
        p.drawLine (QPointF (2, std::max (1.5, y)), QPointF (width() - 2, std::max (1.5, y)));
    }
}

void TitleList::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    pressed = rowAt (e->position().y());
    pressY = e->position().y();
    button = drop = -1;
    for (const Button b : { Keep, Discard, Fix, Remove })
        if (buttonRect (pressed, b).contains (e->position()))
            button = b;
    update();
}

void TitleList::mouseMoveEvent (QMouseEvent* e)
{
    const int over = rowAt (e->position().y());
    if (over != hover)
    {
        hover = over;
        update();
    }
    if (editing && pressed >= 0 && button < 0 && (e->buttons() & Qt::LeftButton) && (drop >= 0 || std::abs (e->position().y() - pressY) > 6))
    {
        drop = dropAt (e->position().y());
        update();
    }
}

void TitleList::mouseReleaseEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const int row = std::exchange (pressed, -1), b = std::exchange (button, -1), to = std::exchange (drop, -1);
    update();
    if (row < 0)
        return;
    if (b >= 0)
    {
        if (buttonRect (row, (Button) b).contains (e->position()) && press)
            press (row, (Button) b);
    }
    else if (to >= 0)
    {
        if (to != row && moved)
            moved (row, to);
    }
    else if (! editing && rowAt (e->position().y()) == row && pick)
        pick (row);
}

void TitleList::mouseDoubleClickEvent (QMouseEvent* e)
{
    const int row = rowAt (e->position().y());
    for (const Button b : { Keep, Discard, Fix, Remove })
        if (buttonRect (row, b).contains (e->position()))
        {
            mousePressEvent (e);                     // deux clics rapides sur un bouton : le bouton
            return;
        }
    pressed = -1;
    if (editing && row >= 0 && rename)
        QTimer::singleShot (0, this, [this, row] { if (rename) rename (row); });   // apres le clic : la fenetre bloque
}

void TitleList::contextMenuEvent (QContextMenuEvent* e)
{
    const int row = rowAt (e->pos().y());
    if (! editing || row < 0 || ! rename)
        return;
    QMenu menu (this);
    menu.addAction (tr ("Rename..."), this, [this, row] { rename (row); });
    menu.exec (e->globalPos());
}

void TitleList::leaveEvent (QEvent*)
{
    hover = -1;
    update();
}

bool TitleList::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)
    {
        const int i = rowAt (static_cast<QHelpEvent*> (e)->pos().y());
        QToolTip::showText (static_cast<QHelpEvent*> (e)->globalPos(), i >= 0 ? rows[(size_t) i].tip : QString(), this);
        return true;
    }
    return QWidget::event (e);
}

// ------------------------------------------------------------------------------ la vue

SetlistView::SetlistView (QWidget* parent) : QWidget (parent)
{
    setObjectName ("setlistView");
    setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
    const auto button = [this] (const QString& text, const char* name, const QString& tip)
    {
        auto* b = new QPushButton (text, this);
        b->setObjectName (name);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        return b;
    };
    setButton = button ({}, "setlistMenu", tr ("Choose, create, rename or delete a setlist"));
    notesButton = button (tr ("Notes"), "setlistNotes", tr ("Show the notes of the title, as in Live Notes"));
    smallerButton = button ("A-", "setlistSmaller", tr ("Smaller notes (or Cmd + mouse wheel)"));   // N3a
    biggerButton = button ("A+", "setlistBigger", tr ("Bigger notes (or Cmd + mouse wheel)"));
    listButton = button (tr ("List"), "setlistList", tr ("Show all the titles"));
    editButton = button (tr ("Edit"), "setlistEdit", tr ("Put the titles in order, add or remove titles, check them before the concert"));
    prevButton = button (tr ("PREV"), "setlistPrev", tr ("Open the title before (only when the music is stopped)"));
    playButton = button (tr ("PLAY"), "setlistPlay", tr ("Play / stop"));
    addButton = button (tr ("+ Add titles..."), "setlistAdd", {});
    checkButton = button (tr ("Check all titles"), "setlistCheck", tr ("Before the concert: looks for the projects, the samples and the plugins of every title"));
    newButton = button (tr ("+ New setlist..."), "setlistNew", {});
    waitButton = button (tr ("Wait for PLAY"), "setlistWait", {});
    autoButton = button (tr ("Play by itself"), "setlistAuto", tr ("The title starts as soon as its plugins are open"));
    stopLoops = button (tr ("Stop"), "setlistLoopsStop", {});
    keepLoops = button (tr ("Keep playing"), "setlistLoopsKeep", tr ("A loop fills the silence. STOP or PANIC cuts it"));
    nextButton = new HoldButton (this);
    nextButton->setObjectName ("setlistNext");
    nextButton->setText (tr ("NEXT"));
    nextButton->fired = [this] { if (next) next(); };
    nextButton->tooShort = [this] { if (tooShort) tooShort(); };
    connect (prevButton, &QPushButton::clicked, this, [this] { if (prev) prev(); });
    connect (playButton, &QPushButton::clicked, this, [this] { if (playStop) playStop(); });
    connect (setButton, &QPushButton::clicked, this, [this] { if (menu) menu(); });
    connect (newButton, &QPushButton::clicked, this, [this] { if (newSet) newSet(); });
    connect (addButton, &QPushButton::clicked, this, [this] { if (add) add(); });
    connect (checkButton, &QPushButton::clicked, this, [this] { if (check) check(); });
    connect (editButton, &QPushButton::clicked, this, [this] { setEditing (! edit); });
    for (const auto& [b, on] : { std::pair { waitButton, false }, std::pair { autoButton, true } })
        connect (b, &QPushButton::clicked, this, [this, on = on] { if (setAutoPlay) setAutoPlay (on); });
    for (const auto& [b, on] : { std::pair { stopLoops, false }, std::pair { keepLoops, true } })
        connect (b, &QPushButton::clicked, this, [this, on = on] { if (setKeepLoops) setKeepLoops (on); });
    QSettings s;
    wantNotes = s.value ("setlist/notes", true).toBool();
    wantList = s.value ("setlist/list", true).toBool();
    compactNotes = s.value ("setlist/smallNotes", false).toBool();
    // Dans la fenetre, il n'y a la place que pour l'un des deux
    const auto keep = [this]
    {
        QSettings().setValue ("setlist/smallNotes", compactNotes);
        QSettings().setValue ("setlist/notes", wantNotes);
        QSettings().setValue ("setlist/list", wantList);
        place();
    };
    connect (notesButton, &QPushButton::clicked, this, [this, keep]
    {
        compact() ? void (compactNotes = true) : void (wantNotes = ! wantNotes);
        keep();
    });
    connect (listButton, &QPushButton::clicked, this, [this, keep]
    {
        compact() ? void (compactNotes = false) : void (wantList = ! wantList);
        keep();
    });
    notes = new LiveNotes (this);
    notes->setZoomKey ("setlist/zoom");              // sa taille a elle
    notes->setTextOnly (true);
    notes->zoomed = [this] { paintButtons(); };
    connect (smallerButton, &QPushButton::clicked, this, [this] { notes->changeZoom (-1); });
    connect (biggerButton, &QPushButton::clicked, this, [this] { notes->changeZoom (1); });
    area = new QScrollArea (this);
    area->setFrameShape (QFrame::NoFrame);
    area->setWidgetResizable (true);
    area->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy (Qt::NoFocus);
    area->setStyleSheet ("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
    list = new TitleList;
    area->setWidget (list);
}

bool SetlistView::notesShown() const { return now.any && ! edit && (compact() ? compactNotes : wantNotes); }
bool SetlistView::listShown() const { return now.any && (edit || (compact() ? ! compactNotes : wantList)); }

void SetlistView::setEditing (bool on)
{
    edit = on;
    list->setEditing (on);
    place();
}

void SetlistView::setNow (const Now& n)
{
    if (n == now)
        return;
    const bool layout = n.any != now.any || n.title != now.title;
    now = n;
    if (layout)
        place();
    else
        paintButtons();
    update();
}

void SetlistView::setRows (const std::vector<TitleList::Row>& r)
{
    const auto current = [] (const std::vector<TitleList::Row>& rows)
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (rows[(size_t) i].kind == TitleList::Kind::Current)
                return i;
        return -1;
    };
    const int before = current (list->rows), at = current (r);
    list->setRows (r);
    if (at >= 0 && at != before)                     // le titre ouvert et le suivant restent visibles
        QTimer::singleShot (0, area, [this, at]
        {
            area->ensureVisible (0, (int) list->rowRect (at + 1).bottom(), 0, 0);
            area->ensureVisible (0, (int) list->rowRect (at).top(), 0, 0);
        });
}

double SetlistView::unit() const
{
    return compact() ? std::clamp (std::min (width() / 944.0, height() / 298.0), 0.6, 1.4) : std::clamp (std::min (width() / 1280.0, height() / 760.0), 0.55, 4.0);
}

QFont SetlistView::sized (double px, bool bold) const { return withPx (font(), px * unit(), bold); }

void SetlistView::resizeEvent (QResizeEvent*) { place(); }

void SetlistView::place()
{
    const bool small = compact();
    const double u = unit(), w = width(), h = height(), pad = (small ? 14 : 32) * u, gap = 10 * u;
    const double topH = small ? 34 * u : 52 * u, bh = topH - (small ? 8 : 16) * u;
    top = QRectF (0, 0, w, topH);
    const auto wide = [&] (QPushButton* b, double least)
    {
        return std::max (least * u, QFontMetricsF (withPx (font(), std::max (11.0, 14 * u), true)).horizontalAdvance (b->text()) + 28 * u);
    };
    const auto put = [] (QWidget* x, const QRectF& r) { x->setGeometry (r.toAlignedRect()); };
    const double by = (topH - bh) / 2;
    put (setButton, { pad, by, std::min (w * 0.35, wide (setButton, 120)), bh });
    double right = w - pad;
    for (auto* b : { editButton, listButton, notesButton })
    {
        const double bw = b == editButton ? std::max (70 * u, QFontMetricsF (withPx (font(), std::max (11.0, 14 * u), true)).horizontalAdvance (tr ("Done")) + 28 * u) : wide (b, 60);
        right -= bw;
        put (b, { right, by, bw, bh });
        right -= 8 * u;
        b->setVisible (now.any && (b == editButton || ! edit));
    }
    right -= 8 * u;
    for (auto* b : { biggerButton, smallerButton })
    {
        const double bw = wide (b, 40);
        right -= bw;
        put (b, { right, by, bw, bh });
        right -= 8 * u;
        b->setVisible (notesShown());
    }
    const QRectF body (0, topH, w, h - topH);
    const bool withNotes = notesShown(), withList = listShown();
    options = {};
    for (auto* b : { waitButton, autoButton, stopLoops, keepLoops, addButton, checkButton })
        b->setVisible (now.any && edit);
    for (auto* b : std::initializer_list<QWidget*> { prevButton, nextButton })
        b->setVisible (now.any && ! edit);
    playButton->setVisible (now.any && ! edit && ! small);
    newButton->setVisible (! now.any);
    notes->setVisible (withNotes);
    area->setVisible (withList);
    list->setRowHeight (edit ? std::max (36.0, (small ? 40 : 58) * u) : small ? 38 * u : 58 * u);
    if (! now.any)
        put (newButton, { w / 2 - 110 * std::max (1.0, u), body.center().y() + 14 * u, 220 * std::max (1.0, u), 44 * std::max (0.8, u) });
    else if (edit)
    {
        // A gauche la liste a ranger, a droite ce qui se passe quand un titre s'ouvre
        const double optW = std::clamp (w * 0.36, 190.0, 420 * std::max (1.0, u)), foot = (small ? 36 : 48) * u;
        const QRectF l (pad, body.top() + gap, w - optW - 3 * pad, body.height() - foot - 3 * gap);
        put (area, l);
        const double y = l.bottom() + gap;
        const double a = wide (addButton, 130), c = wide (checkButton, 130);
        put (addButton, { pad, y, a, foot });
        put (checkButton, { pad + a + gap, y, c, foot });
        options = QRectF (l.right() + pad, l.top(), optW, h - l.top() - gap);
        const double lh = 24 * u, oh = (small ? 36 : 50) * u, half = optW / 2;
        put (waitButton, { options.left(), options.top() + 2 * lh, half, oh });
        put (autoButton, { options.left() + half, options.top() + 2 * lh, half, oh });
        const double y2 = options.top() + 2 * lh + oh + (small ? 8 : 16) * u + lh;
        put (stopLoops, { options.left(), y2, half, oh });
        put (keepLoops, { options.left() + half, y2, half, oh });
    }
    else
    {
        double x2 = w;                               // fin de la partie gauche
        if (small)
        {
            const double side = withNotes ? w * 0.6 : w * 0.42;
            x2 = w - side - pad;
            const QRectF r (x2 + gap, body.top() + 8 * u, side - gap + pad - pad, body.height() - 16 * u);
            put (withNotes ? static_cast<QWidget*> (notes) : area, r);
        }
        else if (withList)
        {
            x2 = w - 340 * u;
            put (area, { x2 + 18 * u, body.top() + 18 * u, 340 * u - 36 * u, body.height() - 52 * u });
        }
        left = QRectF (pad, body.top(), x2 - 2 * pad, body.height());
        const double foot = (small ? 60 : 92) * u, y = h - foot - (small ? 14 : 24) * u;
        double x = left.left();
        put (prevButton, { x, y, (small ? 90 : 150) * u, foot });
        x += (small ? 90 : 150) * u + gap;
        if (! small)
        {
            put (playButton, { x, y, 190 * u, foot });
            x += 190 * u + gap;
        }
        put (nextButton, { x, y, left.right() - x, foot });
        if (! small && withNotes)
        {
            const double from = body.top() + 116 * u;
            put (notes, { left.left(), from, left.width(), std::max (40.0, y - 76 * u - from) });
        }
    }
    paintButtons();
    update();
}

void SetlistView::paintButtons()
{
    const double u = unit();
    const auto style = [] (QPushButton* b, const QColor& back, const QColor& ink, double px, const QString& more = {})
    {
        const QString s = QString ("QPushButton { background: %1; color: %2; border: 1px solid %1; border-radius: 6px; padding: 0 4px; font-size: %3px; font-weight: bold; %4 }"
                                   "QPushButton:hover { border-color: #6a6a76; } QPushButton:disabled { color: #6a6a74; }")
                              .arg (back.name(), ink.name()).arg ((int) std::lround (std::max (11.0, px))).arg (more);
        if (b->styleSheet() != s)
            b->setStyleSheet (s);
    };
    const auto say = [] (QPushButton* b, const QString& t) { if (b->text() != t) b->setText (t); };
    const auto lit = [&] (QPushButton* b, bool on, double px) { style (b, on ? kOrange : kButton, on ? kDark : kInk, px); };
    say (setButton, now.any ? now.set + QString::fromUtf8 (" ▾") : tr ("Setlists") + QString::fromUtf8 (" ▾"));
    style (setButton, kButton, kInk, 14 * u);
    lit (notesButton, notesShown(), 14 * u);
    lit (listButton, listShown(), 14 * u);
    for (const auto& [b, dir] : { std::pair { smallerButton, -1 }, std::pair { biggerButton, 1 } })
    {
        style (b, kButton, kInk, 14 * u);
        b->setEnabled (notes->canZoom (dir));
    }
    say (editButton, edit ? tr ("Done") : tr ("Edit"));
    lit (editButton, edit, 14 * u);
    style (prevButton, kButton, kInk, (compact() ? 16 : 20) * u);
    style (playButton, QColor (52, 52, 62), kInk, 24 * u);
    say (playButton, now.playing ? tr ("STOP") : tr ("PLAY"));
    style (addButton, kButton, kInk, 15 * u);
    style (checkButton, kButton, QColor (255, 156, 87), 15 * u);
    style (newButton, kOrange, kDark, 15 * std::max (0.9, u));
    for (const auto& [b, on] : { std::pair { waitButton, ! now.autoPlay }, std::pair { autoButton, now.autoPlay }, std::pair { stopLoops, ! now.keepLoops },
                                 std::pair { keepLoops, now.keepLoops } })
        lit (b, on, 14 * u);
    prevButton->setEnabled (now.canPrev);
    nextButton->setEnabled (now.canNext);
    nextButton->setHold (now.playing);
    if (nextButton->under != now.hint || std::abs (nextButton->px - (compact() ? 20 : 28) * u) > 0.01)
    {
        nextButton->under = now.hint;
        nextButton->px = (compact() ? 20 : 28) * u;
        nextButton->update();
    }
}

void SetlistView::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.fillRect (rect(), kBack);
    p.fillRect (top, kPanel);
    const double u = unit();
    const auto text = [&p] (const QRectF& r, const QString& s, const QFont& f, const QColor& c, int align = Qt::AlignLeft | Qt::AlignVCenter)
    {
        p.setFont (f);
        p.setPen (c);
        p.drawText (r, align | Qt::TextSingleLine, p.fontMetrics().elidedText (s, Qt::ElideRight, (int) r.width()));
        return std::min (r.width(), p.fontMetrics().horizontalAdvance (s) + 1.0);
    };
    if (! now.message.isEmpty())
    {
        const double x = setButton->geometry().right() + 14 * u, r = (edit ? editButton : notesShown() ? smallerButton : notesButton)->geometry().left() - 14 * u;
        text ({ x, top.top(), r - x, top.height() }, now.message, withPx (font(), std::max (12.0, 15 * u), true), kAmber, Qt::AlignCenter);
    }
    if (! now.any)
    {
        text ({ 10, top.bottom(), width() - 20.0, newButton->y() - top.bottom() - 6 }, tr ("The titles of a concert, one after the other"),
              withPx (font(), std::max (14.0, 24 * u), true), kInk, Qt::AlignHCenter | Qt::AlignBottom);
        return;
    }
    if (edit)
    {
        const double lh = 24 * u;
        const QFont head = withPx (font(), std::max (12.0, 16 * u), true), small = withPx (font(), std::max (11.0, 14 * u), true);
        text ({ options.left(), options.top(), options.width(), lh }, tr ("When a title opens"), head, kInk);
        text ({ options.left(), options.top() + lh, options.width(), lh }, tr ("Then"), small, kSoft);
        text ({ options.left(), stopLoops->y() - lh, options.width(), lh }, tr ("SP loops while it opens"), small, kSoft);
        if (list->rows.empty())
            text (QRectF (area->geometry()), tr ("Empty: click \"Add titles...\""), head, kSoft, Qt::AlignCenter);
        return;
    }
    if (! compact() && listShown())
    {
        const QRectF side (area->x() - 18 * u, top.bottom(), width(), height());
        p.fillRect (side, kPanel);
        text ({ (double) area->x(), (double) area->geometry().bottom() + 4 * u, (double) area->width(), 26 * u }, now.total, sized (14, true), kSoft, Qt::AlignRight | Qt::AlignVCenter);
    }
    const auto progress = [&] (double y, double h)
    {
        const QRectF r (left.left(), y, left.width(), h);
        p.fillRect (r, kButton);
        if (now.part >= 0)
            p.fillRect (QRectF (r.left(), r.top(), r.width() * std::clamp (now.part, 0.0, 1.0), h), now.playing ? kGreen : kSoft);
    };
    const auto bigTitle = [&] (const QRectF& r, double most)   // toute la place, sans etre coupe
    {
        double px = most * u;
        const QString shown = now.title;
        const double w = QFontMetricsF (withPx (font(), px, true)).horizontalAdvance (shown);
        if (w > r.width())
            px = std::max (14.0, 0.97 * px * r.width() / w);
        return text (r, shown, withPx (font(), px, true), kInk);
    };
    const bool withNotes = notesShown();
    const double buttons = nextButton->y();
    if (compact() || ! withNotes)
    {
        const double s = compact() ? 1 : 1.35, y0 = left.top() + (compact() ? 8 : 24) * u;
        const double countW = text ({ left.left(), y0, left.width(), 20 * s * u }, now.count, sized (14 * s, true), kSoft, Qt::AlignRight | Qt::AlignVCenter);
        text ({ left.left(), y0, left.width() - countW - 10, 20 * s * u }, now.state, sized (14 * s, true), now.stateColor);
        const double th = compact() ? 66 * u : std::min (170 * u, (buttons - y0) * 0.4);
        bigTitle ({ left.left(), y0 + 20 * s * u, left.width(), th }, compact() ? 58 : 128);
        double y = y0 + 20 * s * u + th;
        const double clockW = QFontMetricsF (sized (16 * s, true)).horizontalAdvance (now.clock) + 2;
        text ({ left.left(), y, left.width() - clockW - 12, 24 * s * u }, now.info, sized (16 * s, true), QColor (214, 214, 222));
        text ({ left.left(), y, left.width(), 24 * s * u }, now.clock, sized (16 * s, true), kInk, Qt::AlignRight | Qt::AlignVCenter);
        y += 30 * s * u;
        if (y + 8 * u < buttons)
            progress (y, (compact() ? 6 : 10) * u);
    }
    else
    {
        const double y0 = left.top() + 14 * u, rightW = text ({ left.left(), y0 + 26 * u, left.width(), 40 * u }, now.info + (now.clock.isEmpty() ? QString() : "    " + now.clock),
                                                                sized (17, true), QColor (214, 214, 222), Qt::AlignRight | Qt::AlignVCenter);
        const double w = bigTitle ({ left.left(), y0, std::max (60.0, (left.width() - rightW) * 0.62), 74 * u }, 62);
        text ({ left.left() + w + 20 * u, y0 + 26 * u, left.width() - w - rightW - 40 * u, 40 * u }, now.state, sized (17, true), now.stateColor);
        progress (y0 + 84 * u, 8 * u);
    }
    if (! compact())
    {
        const double y = buttons - 68 * u;
        double x = left.left();
        x += text ({ x, y, left.width(), 60 * u }, tr ("Next"), sized (18, true), kSoft) + 16 * u;
        x += text ({ x, y, left.right() - x, 60 * u }, now.next, sized (42, true), kInk) + 18 * u;
        if (left.right() - x > 40)
            text ({ x, y, left.right() - x, 60 * u }, now.nextInfo, sized (18, true), kSoft);
    }
}
