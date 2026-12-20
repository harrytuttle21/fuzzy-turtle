#include "dock_title_bar.h"

#include <QContextMenuEvent>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>

DockTitleBar::DockTitleBar (QDockWidget* d) : QWidget (d), dock (d)
{
    setObjectName ("dockTitleBar");
    setToolTip (tr ("Double-click: maximize / previous size. Right-click: Maximize, Previous size, Put back in the window. "
                    "Drag to move it (or onto the window to put it back)."));
    auto* row = new QHBoxLayout (this);
    row->setContentsMargins (10, 0, 4, 0);
    row->setSpacing (6);
    title = new QLabel (dock->windowTitle());
    title->setStyleSheet ("QLabel { color: #d8d8e0; font-weight: bold; background: transparent; }");
    title->setAttribute (Qt::WA_TransparentForMouseEvents);   // les appuis vont au panneau (glisser de Qt)
    row->addWidget (title, 1);
    auto* close = new QToolButton;
    close->setText (QStringLiteral ("\u00d7"));
    close->setAutoRaise (true);
    close->setFocusPolicy (Qt::NoFocus);
    close->setToolTip (tr ("Close this view (menu View brings it back)"));
    close->setFixedSize (20, 20);
    connect (close, &QToolButton::clicked, dock, &QDockWidget::close);
    row->addWidget (close);
    connect (dock, &QDockWidget::windowTitleChanged, title, &QLabel::setText);
}

QSize DockTitleBar::sizeHint() const
{
    return { 120, 24 };
}

void DockTitleBar::mouseDoubleClickEvent (QMouseEvent* e)
{
    e->accept();                                     // pas le double-clic de Qt (il remettait la vue dans la fenetre)
    if (doubleClicked)
        doubleClicked();
}

void DockTitleBar::contextMenuEvent (QContextMenuEvent* e)
{
    e->accept();
    if (menuWanted)
        menuWanted (e->globalPos());
}

void DockTitleBar::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.fillRect (rect(), QColor (32, 32, 38));
    p.setPen (QColor (52, 52, 62));
    p.drawLine (rect().bottomLeft(), rect().bottomRight());
}
