// Fuzzy John DAW Pulses — Pattern select en liste, et le bouton cases / liste. Licence : GPLv3.
#include "pattern_list.h"
#include "pattern_bar.h"

#include <QDockWidget>
#include <QEvent>
#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

void PatternRow::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    draw (g, QRectF (rect()).adjusted (1, 1, -1, -1), look, property ("dropHere").toBool());
}

void PatternRow::draw (QPainter& g, const QRectF& r, const Look& look, bool drop)
{
    g.setBrush (look.current ? look.color : look.fresh ? QColor (20, 20, 24) : look.color.darker (260));
    g.setPen (drop ? QPen (Qt::white, 2, Qt::DashLine) : look.queued ? QPen (QColor (252, 140, 40), 2, Qt::DashLine)
              : look.current ? QPen (Qt::white, 2) : QPen (look.fresh ? QColor (38, 38, 46) : look.color.darker (180), 1));
    g.drawRoundedRect (r, 4, 4);
    QFont f = g.font();
    f.setPixelSize (12);
    f.setBold (look.current);
    g.setFont (f);
    const QColor ink = look.current ? QColor (17, 17, 17) : look.fresh ? QColor (130, 130, 142) : QColor (240, 240, 245);
    double x = r.left() + 6, right = r.right() - 6;
    const QFontMetricsF fm (f);
    if (! look.info.isEmpty())                       // a droite : la longueur
    {
        const double w = fm.horizontalAdvance (look.info);
        g.setPen (look.current ? QColor (40, 40, 40) : QColor (160, 160, 172));
        g.drawText (QRectF (right - w, r.top(), w + 1, r.height()), Qt::AlignVCenter | Qt::AlignRight, look.info);
        right -= w + 8;
    }
    if (! look.number.isEmpty())
    {
        g.setPen (look.current ? QColor (40, 40, 40) : QColor (170, 170, 182));
        g.drawText (QRectF (x, r.top(), 30, r.height()), Qt::AlignVCenter | Qt::AlignLeft, look.number);
        x += fm.horizontalAdvance ("00") + 8;
    }
    g.setPen (ink);
    if (right > x)
        g.drawText (QRectF (x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText (look.name, Qt::ElideRight, right - x));
}

PatternRow::Look PatternRow::of (const seq::Sequencer& s, int g, int i, const QColor& color)
{
    const QString given = QString::fromStdString (s.patternName (g, i));
    const auto [length, meter] = s.patternShape (g, i);
    Look l;
    l.number = PatternBar::namesOnly && ! given.isEmpty() ? QString() : QString ("%1").arg (i + 1, 2, 10, QChar ('0'));
    l.name = given.isEmpty() ? PatternBar::patternName (s, g, i) : given;
    l.info = (meter != seq::kMeter44 ? QString (seq::kMeters[(size_t) meter].name) + "  " : QString()) + QString::number (length);
    l.color = color;
    l.current = ! s.groupOff (g) && i == s.currentPattern (g);
    l.queued = i == s.queuedPattern (g);
    return l;
}

PatternList::PatternList (const seq::Sequencer& s, PatternBar* bar, QWidget* parent) : QScrollArea (parent), sequencer (s)
{
    setObjectName ("patternList");
    setFrameShape (QFrame::NoFrame);
    setWidgetResizable (true);
    setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    setFocusPolicy (Qt::NoFocus);
    auto* page = new QWidget;
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (2);
    const auto make = [&]
    {
        auto* b = new PatternRow (page);
        b->setFixedHeight (kRowH);
        b->setMinimumWidth (0);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        b->setFocusPolicy (Qt::NoFocus);
        b->setContextMenuPolicy (Qt::CustomContextMenu);
        b->hide();
        bar->makeRowDraggable (b);
        b->installEventFilter (this);
        col->addWidget (b);
        return b;
    };
    for (int i = 0; i < seq::kPatternSlots; ++i)
    {
        rows[(size_t) i] = make();
        rows[(size_t) i]->setProperty ("patternIndex", i);   // cible des gestes et des raccourcis
    }
    fresh = make();
    col->addStretch (1);
    setWidget (page);
}

void PatternList::refresh (int g, const QColor& color)
{
    const int queued = sequencer.queuedPattern (g);
    freeIndex = -1;
    for (int i = 0; i < seq::kPatternSlots; ++i)
    {
        auto* b = rows[(size_t) i];
        const bool exists = sequencer.hasPattern (g, i);
        if (! exists && freeIndex < 0)
            freeIndex = i;
        if (exists)
        {
            const PatternRow::Look l = PatternRow::of (sequencer, g, i, color);
            b->setLook (l);
            b->setToolTip (tr ("%1 %2 (%3 lines) \u00B7 click = play \u00B7 drag = move \u00B7 right-click = more").arg (i + 1).arg (l.name).arg (sequencer.patternShape (g, i).first));
        }
        if (b->isHidden() == exists)
            b->setVisible (exists);
    }
    PatternRow::Look l;
    l.name = tr ("+ New pattern");
    l.color = color;
    l.fresh = true;
    l.queued = freeIndex >= 0 && freeIndex == queued;
    fresh->setLook (l);
    fresh->setProperty ("patternIndex", freeIndex);
    fresh->setToolTip (freeIndex < 0 ? QString() : tr ("New pattern, number %1").arg (freeIndex + 1));
    if (fresh->isHidden() == (freeIndex >= 0))
        fresh->setVisible (freeIndex >= 0);
}

void PatternList::reveal (int index)
{
    if (index < 0 || index >= seq::kPatternSlots || rows[(size_t) index]->isHidden())
        return;
    widget()->layout()->activate();                  // une ligne vient peut-etre d'apparaitre
    ensureWidgetVisible (rows[(size_t) index], 0, 4);
}

bool PatternList::eventFilter (QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::DragEnter)              // glisser vers une ligne du bord : la suivante se montre
        if (auto* b = qobject_cast<QWidget*> (watched); b && b != viewport())
            QTimer::singleShot (120, b, [this, b] { ensureWidgetVisible (b, 0, kRowH + 4); });
    return QScrollArea::eventFilter (watched, e);
}

// ------------------------------------------------------------------ bouton cases / liste

ListToggle::ListToggle (QDockWidget* d) : QToolButton (d), dock (d)
{
    setObjectName ("listToggle");
    setCheckable (true);
    setAutoRaise (true);
    setFocusPolicy (Qt::NoFocus);
    setFixedSize (20, 16);
    dock->installEventFilter (this);
    if (dock->widget())
        dock->widget()->installEventFilter (this);
    const auto tip = [this] { setToolTip (isChecked() ? tr ("List: click to show the squares") : tr ("Squares: click to show a list")); update(); };
    connect (this, &QToolButton::toggled, this, tip);
    connect (dock, &QDockWidget::topLevelChanged, this, [this] { QTimer::singleShot (150, this, [this] { place(); }); });   // apres la barre de titre des vues detachees
    tip();
    place();
}

void ListToggle::place()
{
    // Dans la barre de titre, a gauche des boutons « detacher » et « fermer » : aucune place prise au contenu
    const int title = dock->widget() ? dock->widget()->y() : 0;
    int right = dock->width() - 4;                   // sur Mac, ces boutons peuvent etre a gauche : alors tout a droite
    for (const char* name : { "qt_dockwidget_floatbutton", "qt_dockwidget_closebutton" })
        if (auto* b = dock->findChild<QAbstractButton*> (name); b && b->isVisibleTo (dock) && b->x() > dock->width() / 2)
            right = std::min (right, b->x() - 8);
    if (dock->titleBarWidget())                      // vue detachee : la barre de l'appli, avec son ×
        right = dock->width() - 32;
    move (right - width(), std::max (0, (title - height()) / 2));
    setVisible (title >= height() - 2);
    raise();
}

bool ListToggle::eventFilter (QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::Resize || e->type() == QEvent::Move || e->type() == QEvent::Show || e->type() == QEvent::LayoutRequest)
        QTimer::singleShot (0, this, [this] { place(); });
    return QToolButton::eventFilter (watched, e);
}

void drawListIcon (QPainter& g, const QPointF& at, bool list, const QColor& c)
{
    g.setPen (Qt::NoPen);
    g.setBrush (c);
    if (list)                                        // liste : 4 traits
        for (int k = 0; k < 4; ++k)
            g.drawRect (QRectF (at.x(), at.y() + k * 3.4, 12, 1.8));
    else                                             // cases : 3 x 3
        for (int k = 0; k < 9; ++k)
            g.drawRect (QRectF (at.x() + (k % 3) * 4.4, at.y() + (k / 3) * 4.4, 3.2, 3.2));
}

void ListToggle::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    drawListIcon (g, { 4, 2 }, isChecked(), underMouse() ? QColor (255, 255, 255) : isChecked() ? QColor (252, 140, 40) : QColor (170, 170, 182));
}
