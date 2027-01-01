// Fuzzy VJing Player — voir shape_panel.h. Licence : GPLv3.
#include "shape_panel.h"
#include "style.h"

#include <QButtonGroup>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

Tile::Tile (What w, int k, const QColor& c, const QString& name) : what (w), kind (k), color (c)
{
    setCheckable (true);
    setFocusPolicy (Qt::NoFocus);
    setAccessibleName (name);
    setToolTip (name);
    setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed);
}
void Tile::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.setPen (Qt::NoPen);
    if (what == Color)
    {
        const QRectF r = QRectF (rect()).adjusted (1.5, 1.5, -1.5, -1.5);
        if (isChecked()) { p.setPen (QPen (T::text, 3)); p.setBrush (Qt::NoBrush); p.drawRoundedRect (r, 8, 8); p.setPen (Qt::NoPen); }
        p.setBrush (color);
        p.drawRoundedRect (r.adjusted (3, 3, -3, -3), 5, 5);
        return;
    }
    p.setBrush (isChecked() ? T::orange : underMouse() ? T::buttonOver : T::button);
    p.drawRoundedRect (rect(), 6, 6);
    p.translate (width() / 2.0, height() / 2.0);
    const double k = std::min (width(), height()) * 0.3 / 100;
    p.scale (k, k);
    p.setBrush (isChecked() ? T::onOrange : T::text);
    p.drawPath (Shape::outlineOf ((Shape::Kind) kind));
}

static QPushButton* button (const QString& text)
{
    auto* b = new QPushButton (text);
    b->setObjectName ("small");
    b->setCheckable (true);
    b->setFocusPolicy (Qt::NoFocus);
    return b;
}
QWidget* segments (const QString& name, const QStringList& texts, QPushButton** into, std::function<void (int)> pick)
{
    auto* w = new QWidget;
    w->setObjectName ("segments");
    w->setAttribute (Qt::WA_StyledBackground);
    w->setAccessibleName (name);
    auto* l = new QHBoxLayout (w);
    l->setContentsMargins (0, 0, 0, 0);
    l->setSpacing (0);
    for (int i = 0; i < (int) texts.size(); ++i)
    {
        auto* b = button (texts[i]);
        b->setObjectName ("tiny");
        b->setProperty ("segment", true);
        b->setToolTip (name);
        QObject::connect (b, &QPushButton::clicked, w, [pick, i] { pick (i); });
        l->addWidget (b, 3 + (int) texts[i].size());  // un mot long, plus de place
        into[i] = b;
    }
    return w;
}
OverRow::OverRow (std::function<void (Over)> pick)
{
    auto* l = new QHBoxLayout (this);
    l->setContentsMargins (0, 0, 0, 0);
    l->setSpacing (10);
    auto* name = new QLabel (tr ("Show on"));
    name->setFixedWidth (64);
    l->addWidget (name);
    l->addWidget (segments (tr ("Show on"), { tr ("Front"), tr ("On A"), tr ("On B") }, on, [pick] (int i) { pick ((Over) i); }), 1);
    const QColor colors[3] { vj::colorTop, vj::colorA, vj::colorB };
    for (int i = 0; i < 3; ++i) on[i]->setStyleSheet ("QPushButton:checked { background: " + colors[i].name() + "; color: #141418; }");
    on[0]->setToolTip (tr ("In front of both videos. The effects of A and B do not touch it"));
    on[1]->setToolTip (tr ("On the video of A: it takes its effects, and follows the crossfader"));
    on[2]->setToolTip (tr ("On the video of B: it takes its effects, and follows the crossfader"));
}
void OverRow::show (Over o) { for (int i = 0; i < 3; ++i) on[i]->setChecked (i == (int) o); }

ColorRow::ColorRow()
{
    auto* line = new QHBoxLayout (this);
    line->setContentsMargins (0, 0, 0, 0);
    line->setSpacing (4);
    const std::pair<QString, QColor> all[] { { tr ("White"), { 255, 255, 255 } }, { tr ("Orange"), { 255, 102, 0 } }, { tr ("Yellow"), { 255, 210, 63 } }, { tr ("Green"), { 28, 255, 138 } },
        { tr ("Blue"), { 24, 160, 255 } }, { tr ("Violet"), { 160, 75, 255 } }, { tr ("Pink"), { 255, 61, 154 } }, { tr ("Red"), { 255, 43, 61 } } };
    for (const auto& [name, c] : all)
    {
        auto* t = new Tile (Tile::Color, 0, c, name);
        colors << t;
        line->addWidget (t);
        connect (t, &Tile::clicked, this, [this, c = c] { show (c); emit picked (c); });
    }
    other = button (tr ("Other…"));
    connect (other, &QPushButton::clicked, this, [this]
    {
        const QColor c = askColor ? askColor (now) : QColor();
        show (c.isValid() ? QColor (c.rgb()) : now);
        if (c.isValid()) emit picked (now);
    });
    line->addWidget (other);
    setLive (false);
}
void ColorRow::show (const QColor& c)
{
    now = c;
    bool known = false;
    for (Tile* t : colors) { t->setChecked (t->color == c); known |= t->isChecked(); }
    other->setChecked (! known);
}
void ColorRow::setLive (bool on)
{
    for (Tile* t : colors) t->setFixedHeight (on ? 40 : 34);
    other->setVisible (! on);
}

ShapePanel::ShapePanel()
{
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (6);
    auto* first = new QHBoxLayout;
    first->setSpacing (6);
    for (int k = 0; k < Shape::kKinds; ++k)
    {
        Shape s;
        s.kind = (Shape::Kind) k;
        kinds[k] = new Tile (Tile::Form, k, {}, s.name());
        first->addWidget (kinds[k]);
        connect (kinds[k], &Tile::clicked, this, [this, k] { change ([k] (Shape& n) { n.kind = (Shape::Kind) k; }); });
    }
    col->addLayout (first);
    over = new OverRow ([this] (Over o) { change ([o] (Shape& n) { n.on = o; }); });
    col->addWidget (over);
    auto* second = new QHBoxLayout;
    auto* band = new QWidget;
    band->setObjectName ("segments");
    band->setAttribute (Qt::WA_StyledBackground);
    auto* two = new QHBoxLayout (band);
    two->setContentsMargins (0, 0, 0, 0);
    two->setSpacing (0);
    full = button (tr ("Full"));
    outline = button (tr ("Outline"));
    for (QPushButton* b : { full, outline }) { b->setObjectName ("tiny"); b->setMinimumWidth (b->fontMetrics().horizontalAdvance (b->text()) + 32); b->setProperty ("segment", true); two->addWidget (b); }
    connect (full, &QPushButton::clicked, this, [this] { change ([] (Shape& n) { n.full = true; }); });
    connect (outline, &QPushButton::clicked, this, [this] { change ([] (Shape& n) { n.full = false; }); });
    second->addWidget (band);
    second->addStretch (1);
    beat = button (tr ("Beat"));
    beat->setObjectName ("beat");
    beat->setToolTip (tr ("It grows on the beat"));
    beat->setAccessibleName (tr ("The shape on the beat"));
    connect (beat, &QPushButton::clicked, this, [this] (bool on) { change ([on] (Shape& n) { n.beat = on; }); });
    second->addWidget (beat);
    col->addLayout (second);
    row = new ColorRow;
    connect (row, &ColorRow::picked, this, [this] (const QColor& c) { change ([c] (Shape& n) { n.color = c; }); });
    col->addWidget (row);
    const auto line = [&] (const QString& name, int from, int to, QLabel*& text)
    {
        auto* row = new QHBoxLayout;
        row->setSpacing (10);
        auto* l = new QLabel (name);
        l->setFixedWidth (64);
        auto* s = new QSlider (Qt::Horizontal);
        s->setRange (from, to);
        s->setFocusPolicy (Qt::NoFocus);
        s->setAccessibleName (name);
        text = new QLabel;
        text->setFixedWidth (48);
        text->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget (l);
        row->addWidget (s, 1);
        row->addWidget (text);
        col->addLayout (row);
        return s;
    };
    size = line (tr ("Size"), 5, 100, sizeText);
    count = line (tr ("Number"), 1, Shape::kMost, countText);
    spin = line (tr ("Rotation"), -100, 100, spinText);
    connect (size, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Shape& n) { n.size = v; }); });
    connect (count, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Shape& n) { n.count = v; }); });
    connect (spin, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Shape& n) { n.spin = std::abs (v) < 5 ? 0 : v; }); });      // facile de l'arreter
    col->addStretch (1);
    setLive (false);
    show (now);
}
void ShapePanel::setLive (bool on)
{
    for (Tile* t : kinds) t->setFixedHeight (on ? 40 : 46);
    row->setLive (on);
    if (on) for (Tile* t : row->colors) t->setFixedHeight (36);           // une rangee de plus que le texte
    for (QSlider* s : { size, count, spin }) s->setMinimumHeight (on ? 30 : 26);
    layout()->setSpacing (on ? 4 : 6);
}
void ShapePanel::change (const std::function<void (Shape&)>& f)
{
    Shape next = now;
    f (next);
    const bool same = next == now;
    show (next);                                      // meme si rien n'a change : le bouton clique doit rester allume
    if (! same) emit changed (next);
}
void ShapePanel::show (const Shape& s)
{
    now = s;
    for (int k = 0; k < Shape::kKinds; ++k) kinds[k]->setChecked (k == s.kind);
    full->setChecked (s.full);
    outline->setChecked (! s.full);
    beat->setChecked (s.beat);
    over->show (s.on);
    row->show (s.color);
    for (const auto& [slider, v] : { std::pair { size, s.size }, { count, s.count }, { spin, s.spin } }) { const QSignalBlocker quiet (slider); slider->setValue (v); }
    sizeText->setText (QString ("%1%").arg (s.size));
    countText->setText (QString::number (s.count));
    spinText->setText (s.spin == 0 ? tr ("Still") : QString (s.spin > 0 ? "+%1" : "%1").arg (s.spin));
}
