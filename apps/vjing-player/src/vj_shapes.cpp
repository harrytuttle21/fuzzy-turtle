// Fuzzy VJing Player — la fenetre et les formes : les ranger, les regler, les montrer par-dessus la video. Licence : GPLv3.
#include "shape_panel.h"
#include "style.h"
#include "views.h"
#include "vj_window.h"

#include <QColorDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

// La tete du panneau de droite quand une forme est choisie : ses reglages, ou les effets des videos
QWidget* VjWindow::buildShape()
{
    ownHead = new QWidget;
    auto* row = new QHBoxLayout (ownHead);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (8);
    ownName = new QLabel;
    ownName->setStyleSheet ("font-size: 16px; font-weight: 700;");
    ownName->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget (ownName, 1);
    auto* band = new QWidget;
    band->setObjectName ("segments");
    band->setAttribute (Qt::WA_StyledBackground);
    auto* two = new QHBoxLayout (band);
    two->setContentsMargins (0, 0, 0, 0);
    two->setSpacing (0);
    const auto tab = [&] (const QString& text, bool own)
    {
        auto* b = new QPushButton (text);
        b->setObjectName ("small");
        b->setProperty ("segment", true);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        connect (b, &QPushButton::clicked, this, [this, own] { ownTab = own; showPanel(); });
        two->addWidget (b);
        return b;
    };
    tabOwn = tab (tr ("Shape"), true);
    tabEffects = tab (tr ("Effects"), false);
    row->addWidget (band);
    shapes = new ShapePanel;
    shapes->askColor = [this] (const QColor& was) { return QColorDialog::getColor (was, this, tr ("Color of the shape")); };
    connect (shapes, &ShapePanel::changed, this, &VjWindow::changeShape);
    return ownHead;
}
void VjWindow::showPanel()
{
    if (shapes == nullptr || fxBox == nullptr) return;
    const bool here = selected >= 0 && bank.at (selected).shape.has_value(), own = here && ownTab;
    if (here)
    {
        ownName->setText (bank.at (selected).name);
        shapes->show (*bank.at (selected).shape);
        tabOwn->setChecked (own);
        tabEffects->setChecked (! own);
    }
    ownHead->setVisible (here);
    clipCard->setVisible (! here && ! isLive());
    fxBox->setVisible (! own);
    shapes->setVisible (own);
}
void VjWindow::newShape (int i)
{
    if (locked()) return;
    if (i < 0) i = bank.firstEmpty();
    if (i < 0) return say (tr ("The 16 places are full"), true);
    if (bank.at (i).state != Slot::Empty) return;
    bank.putShape (i, {});
    ownTab = true;
    select (i);
    say (tr ("Set it up, then press its key to show it over the video"));
}
void VjWindow::changeShape (const Shape& s)
{
    if (selected < 0 || ! bank.at (selected).shape) return;
    bank.setShape (selected, s);
    if (bank.at (selected).id == topId) { engine.setShape (s); topName = s.name(); showTop(); }
}
void VjWindow::toggleTop (int i)
{
    const Slot& s = bank.at (i);
    if (! s.shape) return;
    if (s.id == topId) return topOff();
    topId = s.id;
    topName = s.name;
    engine.setShape (s.shape);
    showTop();
}
void VjWindow::topOff()
{
    if (topId == 0) return;
    topId = 0;
    engine.setShape ({});
    showTop();
}
void VjWindow::showTop()
{
    topButton->setAccessibleName (tr ("Remove “%1” from the output").arg (topName));
    topButton->setVisible (topId != 0);
    viewOut->placeCorner();
    showPlaying();
    showOutput();
}
