// Fuzzy VJing Player — la fenetre et les formes, et les textes : les ranger, les regler, les montrer par-dessus la video. Licence : GPLv3.
#include "shape_panel.h"
#include "style.h"
#include "title_panel.h"
#include "views.h"
#include "vj_window.h"

#include <QColorDialog>
#include <QFontDatabase>
#include <QFontInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

// La tete du panneau de droite quand une forme ou un texte est choisi : ses reglages, ou les effets des videos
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
    const auto tab = [&] (const QString& text, bool own, bool look)
    {
        auto* b = new QPushButton (text);
        b->setObjectName ("small");
        b->setProperty ("segment", true);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        connect (b, &QPushButton::clicked, this, [this, own, look] { ownTab = own; lookTab = look; showPanel(); });
        two->addWidget (b);
        return b;
    };
    tabOwn = tab (tr ("Shape"), true, false);
    tabLook = tab (tr ("Look"), true, true);
    tabEffects = tab (tr ("Effects"), false, false);
    row->addWidget (band);
    shapes = new ShapePanel;
    shapes->row->askColor = [this] (const QColor& was) { return QColorDialog::getColor (was, this, tr ("Color of the shape")); };
    connect (shapes, &ShapePanel::changed, this, &VjWindow::changeShape);
    titles = new TitlePanel;
    titles->row->askColor = [this] (const QColor& was) { return QColorDialog::getColor (was, this, tr ("Color of the text")); };
    connect (titles, &TitlePanel::changed, this, &VjWindow::changeTitle);
    connect (titles, &TitlePanel::panicAsked, this, [this] { setPanic (! panic->isChecked()); });
    return ownHead;
}
void VjWindow::showPanel()
{
    if (shapes == nullptr || fxBox == nullptr) return;
    const Slot* s = selected >= 0 && bank.at (selected).own() ? &bank.at (selected) : nullptr;
    const bool here = s != nullptr, own = here && ownTab;
    if (here)
    {
        ownName->setText (s->name);
        if (s->shape) shapes->show (*s->shape);
        else titles->show (s->id, *s->title, s->id == topId[1]);
        tabOwn->setText (s->shape ? tr ("Shape") : tr ("Text"));
        const bool look = own && s->title && lookTab;
        tabOwn->setChecked (own && ! look);
        tabLook->setVisible (s->title.has_value());
        tabLook->setChecked (look);
        titles->setPage (look);
        tabEffects->setChecked (! own);
    }
    if (! own || s->shape) titles->line->clearFocus();         // cache : les touches reviennent aux clips
    ownHead->setVisible (here);
    clipCard->setVisible (! here && ! isLive());
    fxBox->setVisible (! own);
    shapes->setVisible (own && s->shape);
    titles->setVisible (own && s->title);
}
int VjWindow::emptyFor (int i)
{
    if (locked()) return -1;
    if (i < 0) i = bank.firstEmpty();
    if (i < 0) say (tr ("The 16 places are full"), true);
    return i >= 0 && bank.at (i).state == Slot::Empty ? i : -1;
}
void VjWindow::newShape (int i)
{
    if (i = emptyFor (i); i < 0) return;
    bank.putShape (i, {});
    ownTab = true;
    lookTab = false;
    select (i);
    say (tr ("Set it up, then press its key to show it"));
}
void VjWindow::newTitle (int i)
{
    if (i = emptyFor (i); i < 0) return;
    Title t;
    if (! t.fontIsHere()) t.font = QFontInfo (QFontDatabase::systemFont (QFontDatabase::GeneralFont)).family();
    bank.putTitle (i, t);
    ownTab = true;
    lookTab = false;
    select (i);
    titles->type();
    say (tr ("Type your text, Enter, then press its key to show it"));
}
void VjWindow::changeShape (const Shape& s)
{
    if (selected < 0 || ! bank.at (selected).shape) return;
    bank.setShape (selected, s);
    if (bank.at (selected).id == topId[0]) { engine.setShape (s); topName[0] = s.name(); topOn[0] = s.on; showTop(); }
}
void VjWindow::changeTitle (const Title& t)
{
    if (selected < 0 || ! bank.at (selected).title) return;
    const bool words = bank.at (selected).title->text != t.text, seen = bank.at (selected).id == topId[1];
    bank.setTitle (selected, t);
    if (seen) { engine.setTitle (t); topName[1] = t.name(); topOn[1] = t.on; showTop(); }
    if (words) say (seen ? tr ("The audience now sees the new text") : tr ("Ready: press its key to show it"));
}
void VjWindow::emptyLayer (int l)
{
    if (pendingLayer == l) pendingId = 0;             // celle qui allait y partir aussi
    if (playingId[l] == 0) return;
    engine.clear (l);
    playingId[l] = 0;
    playingCamera[l] = {};
    shownName[l].clear();
    playingPicture[l] = {};
    showPlaying();
    showNames();
    say (tr ("No video on %1 any more").arg (l == 0 ? "A" : "B"));
}
void VjWindow::toggleTop (int i)
{
    const Slot& s = bank.at (i);
    if (! s.own()) return;
    const int k = s.shape ? 0 : 1;
    if (s.id == topId[k]) lower (k);
    else
    {
        topId[k] = s.id;
        topName[k] = s.name;
        topOn[k] = s.over();
        if (k == 0) engine.setShape (s.shape); else engine.setTitle (s.title, true);
    }
    showTop();
}
void VjWindow::lower (int k)
{
    topId[k] = 0;
    if (k == 0) engine.setShape ({}); else engine.setTitle ({});
}
void VjWindow::topOff()
{
    if (topId[0] == 0 && topId[1] == 0) return;
    for (int k = 0; k < 2; ++k) lower (k);
    showTop();
}
void VjWindow::showTop()
{
    topButton->setAccessibleName (tr ("Remove what is over the video"));
    topButton->setVisible (topId[0] != 0 || topId[1] != 0);
    viewOut->placeCorner();
    showPlaying();
    showOutput();
    showPanel();                                      // « le public voit ce texte »
}
