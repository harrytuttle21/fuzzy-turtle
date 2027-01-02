// Fuzzy Quick Audio Editor — la vue Mixer (voir mixer_view.h). Licence : GPLv3.
#include "mixer_view.h"
#include "fx_panel.h"
#include "plugin_dock.h"
#include "style.h"

#include <QContextMenuEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <fuzzy/look.h>

namespace T = fuzzy::theme;

namespace
{
constexpr int kWide = 104, kMaster = 120, kSteps = 1000, kHead = 30;
constexpr std::pair<double, double> kCurve[] { { 0.0, edit::kQuiet }, { 0.2, -30 }, { 0.5, -12 }, { 1.0, edit::kLoudest } };
}
double faderPlace (double db)
{
    for (size_t i = 1; i < std::size (kCurve); ++i)
        if (const auto [x, a] = kCurve[i - 1]; db <= kCurve[i].second) return std::max (0.0, x + (db - a) / (kCurve[i].second - a) * (kCurve[i].first - x));
    return 1;
}
double faderLevel (double place)
{
    for (size_t i = 1; i < std::size (kCurve); ++i)
        if (const auto [x, a] = kCurve[i - 1]; place <= kCurve[i].first) return a + (place - x) / (kCurve[i].first - x) * (kCurve[i].second - a);
    return edit::kLoudest;
}

// ------------------------------------------------------------------------------------------------ le vumetre
void TallMeter::show_ (float left, float right)
{
    const double now[2] { left, right };
    bool any = false;
    for (int c = 0; c < 2; ++c)
    {
        double to = std::max (now[c], held[c] * 0.88);
        if (to < 0.001) to = 0;
        any |= std::abs (to - held[c]) > 1e-6;
        held[c] = to;
    }
    if (any) update();
}
void TallMeter::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    g.setPen (Qt::NoPen);
    const double w = (width() - 2) / 2.0;
    for (int c = 0; c < 2; ++c)
    {
        const double db = 20 * std::log10 (std::max (1e-6, held[c])), h = std::clamp (faderPlace (db), 0.0, 1.0) * height();
        g.setBrush (T::bar);
        g.drawRoundedRect (QRectF (c * (w + 2), 0, w, height()), 2, 2);
        g.setBrush (meterColor (db > 0.02 ? 3 : db > -6 ? 2 : 1));
        if (db > -60) g.drawRoundedRect (QRectF (c * (w + 2), height() - h, w, h), 2, 2);
    }
}

// ------------------------------------------------------------------------------------------------ les envois (AE7b)
QColor busColor (size_t bus)
{
    static const QColor light[] = { { 84, 178, 208 }, { 34, 142, 200 }, { 16, 108, 172 }, { 30, 76, 146 } };
    static const QColor vivid[] = { { 214, 244, 252 }, { 140, 218, 250 }, { 84, 182, 242 }, { 80, 148, 228 } };
    static const QColor dark[] = { { 196, 238, 250 }, { 122, 206, 240 }, { 64, 160, 220 }, { 52, 118, 196 } };          // ceux de DAW Pulses
    return (T::look == T::Look::light ? light : T::look == T::Look::contrast ? vivid : dark)[bus % 4];
}
SendBar::SendBar (size_t b, QWidget* parent) : QWidget (parent), bus (b)
{
    setFixedHeight (16);
    setMinimumWidth (20);
    setCursor (Qt::SizeHorCursor);
}
void SendBar::show_ (float amount, const QString& n)
{
    if (held) return;
    now = amount;
    name = n;
    const QString mine = QObject::tr ("Bus %1").arg (bus + 1), words = tr ("To %1: %2 %. Drag sideways. Double-click: nothing").arg (name.isEmpty() || name == mine ? mine : mine + " “" + name + "”").arg (std::lround (100 * now));
    setToolTip (words);
    setAccessibleName (words);
    update();
}
void SendBar::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    QPainterPath all;
    all.addRoundedRect (rect(), 4, 4);
    g.setClipPath (all);
    g.fillRect (rect(), T::back);
    const int full = (int) std::lround (now * width());
    g.fillRect (QRect (0, 0, full, height()), busColor (bus));
    QFont f = font();
    f.setPixelSize (11);
    f.setWeight (QFont::DemiBold);
    g.setFont (f);
    const QString left = QString::number (bus + 1), right = now > 0 ? QString::number (std::lround (100 * now)) : QString();
    const QRect r = rect().adjusted (6, 0, -6, 0);
    const QColor onFill = T::look == T::Look::light && bus > 0 ? QColor (255, 255, 255) : QColor (20, 20, 24);
    for (const bool over : { false, true })           // la couleur du texte change la ou la barre le couvre
    {
        g.setClipRect (over ? QRect (0, 0, full, height()) : QRect (full, 0, width() - full, height()));
        g.setPen (over ? onFill : T::soft);
        g.drawText (r, Qt::AlignVCenter | Qt::AlignLeft, left);
        g.setPen (over ? onFill : T::text);
        g.drawText (r, Qt::AlignVCenter | Qt::AlignRight, right);
    }
}
void SendBar::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) return QWidget::mousePressEvent (e);
    held = true;
    turned = false;
    from = now;
    pressedX = e->position().x();
}
void SendBar::mouseMoveEvent (QMouseEvent* e)
{
    if (! held) return;
    const double by = e->position().x() - pressedX;
    if (! turned && std::abs (by) < 3) return;
    turned = true;
    now = (float) std::round (std::clamp (from + by / std::max (1, width()), 0.0, 1.0) * 100) / 100;
    QToolTip::showText (e->globalPosition().toPoint() + QPoint (14, -34), QString ("%1 %").arg (std::lround (100 * now)), this);
    update();
    emit moving (now);
}
void SendBar::mouseReleaseEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || ! std::exchange (held, false)) return;
    if (std::exchange (turned, false)) emit moved (now);
}
void SendBar::mouseDoubleClickEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) return;
    held = turned = false;
    if (now > 0) emit moved (0);
}

// ------------------------------------------------------------------------------------------------ une voie
MixerStrip::MixerStrip (Kind k, QWidget* parent, size_t b_) : QWidget (parent), kind (k), whole (k == theMaster), bus (b_)
{
    setFixedWidth (whole ? kMaster : kWide);
    setMinimumHeight (270);
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (8, kHead + 4, 8, 6);
    col->setSpacing (7);
    auto* fx = new QVBoxLayout;
    fx->setSpacing (3);
    for (int i = 0; i < (int) edit::kEffects; ++i)
    {
        auto* b = new QPushButton (this);
        b->setFocusPolicy (Qt::NoFocus);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect (b, &QPushButton::clicked, this, [this, i] { emit slotClicked (i); });
        slots_.push_back (b);
        fx->addWidget (b);
    }
    col->addLayout (fx);
    const auto key = [this] (const QString& t, const QString& tip, const char* id)
    {
        auto* b = new QPushButton (t, this);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (24);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        b->setToolTip (tip);
        b->setAccessibleName (tip);
        b->setObjectName (id);
        return b;
    };
    if (! whole)                                      // un bus n'envoie rien : la place reste, les faders sont a la meme hauteur
    {
        sendBox = new QWidget (this);
        sendGrid = new QGridLayout (sendBox);
        sendGrid->setContentsMargins (0, 0, 0, 0);
        sendGrid->setSpacing (3);
        if (kind == aTrack)
            for (size_t n = 0; n < edit::kBuses; ++n)
            {
                sends.push_back (new SendBar (n, sendBox));
                connect (sends.back(), &SendBar::moving, this, [this, n] (float x) { emit sending ((int) n, x); });
                connect (sends.back(), &SendBar::moved, this, [this, n] (float x) { emit sent ((int) n, x); });
            }
        col->addWidget (sendBox);
    }
    pan = new QSlider (Qt::Horizontal, this);
    pan->setRange (-100, 100);
    pan->setFixedHeight (18);
    pan->setMinimumWidth (30);
    pan->setAccessibleName (kind == aBus ? tr ("Bus pan") : tr ("Track pan"));
    arm = key ("R", tr ("Record on this track, whichever one is chosen"), "arm");
    mute = key ("M", kind == aBus ? tr ("Mute: this bus is not heard") : tr ("Mute: this track is not heard, and sends nothing"), "mute");
    solo = key ("S", kind == aBus ? tr ("Solo: only the Solo buses are heard, with what the tracks send them") : tr ("Solo: only the Solo tracks are heard"), "solo");
    if (! whole)
    {
        auto* side_ = new QHBoxLayout;
        side_->setSpacing (6);
        auto* l = new QLabel (tr ("Pan"), this);
        T::dress (l, [] { return QString ("color: %1; font-size: 11px;").arg (T::css (T::soft)); });
        l->setAttribute (Qt::WA_TransparentForMouseEvents);
        side_->addWidget (l);
        side_->addWidget (pan, 1);
        col->addLayout (side_);
        auto* keys = new QHBoxLayout;
        keys->setSpacing (4);
        for (auto* b : { mute, solo, arm }) keys->addWidget (b);
        if (kind == aBus) { keys->removeWidget (arm); arm->hide(); }
        col->addLayout (keys);
    }
    else for (QWidget* w : { (QWidget*) pan, (QWidget*) arm, (QWidget*) mute, (QWidget*) solo }) w->hide();
    volume = new QSlider (Qt::Vertical, this);
    volume->setRange (0, kSteps);
    volume->setMinimumSize (34, 40);
    volume->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
    volume->setAccessibleName (whole ? tr ("Master volume") : kind == aBus ? tr ("Bus volume") : tr ("Track volume"));
    meter = new TallMeter (this);
    meter->setFixedWidth (whole ? 20 : 14);
    auto* low = new QHBoxLayout;
    low->setContentsMargins (4, 2, 4, 2);
    low->setSpacing (8);
    low->addWidget (volume, 1);
    low->addWidget (meter);
    col->addLayout (low, 1);
    value = new QLabel (this);
    value->setAlignment (Qt::AlignCenter);
    value->setAttribute (Qt::WA_TransparentForMouseEvents);
    T::dress (value, [] { return QString ("color: %1; font-size: 12px;").arg (T::css (T::soft)); });
    col->addWidget (value);
    out = new QPushButton (this);
    out->setFocusPolicy (Qt::NoFocus);
    out->setFixedHeight (22);
    out->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect (out, &QPushButton::clicked, this, &MixerStrip::outWanted);
    col->addWidget (out);
    for (QSlider* s : { volume, pan })
    {
        s->setFocusPolicy (Qt::NoFocus);
        s->installEventFilter (this);
        connect (s, &QSlider::valueChanged, this, [this, s] { changed (s); });
        connect (s, &QSlider::sliderReleased, this, [this] { emit moved (db, side); });
    }
    connect (arm, &QPushButton::clicked, this, &MixerStrip::armed);
    connect (mute, &QPushButton::clicked, this, &MixerStrip::muted);
    connect (solo, &QPushButton::clicked, this, &MixerStrip::soloed);
    if (whole) name = tr ("Master");
    arrange();
}
void MixerStrip::showBus (const edit::Bus& b, int open)
{
    name = QString::fromStdString (edit::busTitle (b.name, bus));
    setToolTip (name == tr ("Bus %1").arg (bus + 1) ? QString() : tr ("Bus %1").arg (bus + 1));
    mute->setChecked (b.mute);
    solo->setChecked (b.solo);
    setLevel (b.volume, b.pan);
    showEffects (b.fx, open);
    update();
}
void MixerStrip::showSends (const edit::Track& t, const std::array<edit::Bus, edit::kBuses>& all, bool seen)
{
    sendBox->setVisible (seen);
    for (size_t n = 0; n < sends.size(); ++n) sends[n]->show_ (t.sends[n], QString::fromStdString (edit::busTitle (all[n].name, n)));
}
void MixerStrip::showOut (const QString& words, const QString& tip, bool other, bool missing)
{
    out->setText (words);
    out->setToolTip (tip);
    out->setAccessibleName (tip);
    T::dress (out, [other, missing] { return QString ("text-align: center; padding: 0 2px; font-size: 11px; font-weight: 600; border-radius: 4px; background: %1; color: %2;")
                                          .arg (T::css (other ? T::button : T::back), T::css (missing ? T::alert : other ? T::text : T::soft)); });
}
void MixerStrip::changed (QSlider* s)
{
    if (s == volume) db = volume->value() <= 0 ? edit::kQuiet : std::round (faderLevel (volume->value() / (double) kSteps) * 10) / 10;
    else side = pan->value() / 100.0;
    value->setText (decibelText (db));
    if (! s->isSliderDown()) { emit moved (db, side); return; }
    QToolTip::showText (QCursor::pos() + QPoint (14, -34), s == volume ? decibelText (db) : panName (side), s);
    emit moving (db, side);
}
void MixerStrip::setLevel (double v, double p)
{
    if (! volume->isSliderDown())
    {
        const QSignalBlocker quiet (volume);
        db = v;
        volume->setValue ((int) std::lround (faderPlace (v) * kSteps));
        value->setText (decibelText (v));
        volume->setToolTip (tr ("Volume %1. Double-click: 0 dB").arg (decibelText (v)));
    }
    if (! pan->isSliderDown())
    {
        const QSignalBlocker quiet (pan);
        side = p;
        pan->setValue ((int) std::lround (p * 100));
        pan->setToolTip (tr ("Pan: %1. Double-click: center").arg (panName (p)));
    }
}
void MixerStrip::showEffects (const std::vector<edit::Effect>& list, int open)
{
    for (size_t i = 0; i < slots_.size(); ++i)
    {
        auto* b = slots_[i];
        const bool full = i < list.size(), here = (int) i == open && full, off = full && ! list[i].on;
        const auto how = full && list[i].isPlugin() ? audio::PluginDock::get().state (list[i].id) : audio::PluginDock::ready;
        const bool bad = how != audio::PluginDock::ready && how != audio::PluginDock::opening;
        const QString words = full ? effectName (list[i]) : QString ("+");
        QFont f = font();
        f.setPixelSize (12);
        f.setWeight (QFont::DemiBold);
        b->setText (QFontMetrics (f).elidedText (words, Qt::ElideRight, width() - 31));
        b->setToolTip (! full ? tr ("Add an effect") : bad ? tr ("%1: not working, the sound goes on without it").arg (words) : off ? tr ("%1 (off)").arg (words) : words);
        b->setAccessibleName (b->toolTip());
        T::dress (b, [full, here, off, bad] { return QString ("text-align: left; padding: 0 7px; font-size: 12px; font-weight: %3; border-radius: 4px; background: %1; color: %2;")
                                                  .arg (T::css (here ? T::orange : full ? T::button : T::back), T::css (here ? T::onOrange : bad ? T::alert : ! full || off ? T::dim : T::text), full && ! off ? "600" : "400"); });
    }
}
void MixerStrip::show_ (const edit::Track& t, bool chosen_, bool one, bool ready, int open, bool together, bool aimed_)
{
    name = QString::fromStdString (t.name);
    shade = t.color;
    active = chosen_;
    picked = together;
    aimed = aimed_;
    arm->setChecked (ready);
    mute->setChecked (t.mute);
    solo->setChecked (t.solo);
    solo->setEnabled (! one || t.solo);
    setLevel (t.volume, t.pan);
    showEffects (t.fx, open);
    update();
}
void MixerStrip::showMaster (const edit::Song& s, int open)
{
    setLevel (s.master, 0);
    showEffects (s.masterFx, open);
}
void MixerStrip::resizeEvent (QResizeEvent*)
{
    arrange();
}
void MixerStrip::arrange()
{
    const int how = height() < 370 ? 2 : height() < 430 ? 1 : 0;                      // le panneau des effets est ouvert : la course du fader d'abord
    if (how == packed) return;
    packed = how;
    for (auto* b : slots_) b->setFixedHeight (how > 0 ? 19 : 24);
    out->setVisible (how < 2);
    if (sendBox == nullptr) return;
    sendBox->setFixedHeight (how > 0 ? 35 : 73);
    for (size_t n = 0; n < sends.size(); ++n) { sendGrid->removeWidget (sends[n]); how > 0 ? sendGrid->addWidget (sends[n], (int) n / 2, (int) n % 2) : sendGrid->addWidget (sends[n], (int) n, 0, 1, 2); }
}
void MixerStrip::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.fillRect (rect(), active && ! whole ? T::pick ({ 42, 42, 53 }, { 226, 226, 236 }, { 48, 48, 60 }) : T::panel);
    if (aimed) g.fillRect (rect(), aimColor());
    g.fillRect (QRect (0, 0, width(), 4), whole ? T::text : kind == aBus ? busColor (bus) : trackColor (shade));
    if (picked || aimed)
    {
        g.setPen (QPen (T::orange, 2));
        g.setBrush (Qt::NoBrush);
        g.drawRect (QRect (1, 1, width() - 2, height() - 2));
    }
    QFont f = font();
    f.setPixelSize (13);
    f.setWeight (QFont::DemiBold);
    g.setFont (f);
    g.setPen (T::text);
    const QRect r (9, 6, width() - 16, kHead - 6);
    g.drawText (r, Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (name, Qt::ElideRight, r.width()));
    // 0 dB, de chaque cote du fader
    const int y = volume->y() + (int) std::lround (8 + (1 - faderPlace (0)) * (volume->height() - 16)), x = volume->x() + volume->width() / 2;
    g.setPen (T::edge);
    g.drawLine (x - 16, y, x - 7, y);
    g.drawLine (x + 7, y, x + 16, y);
}
void MixerStrip::mousePressEvent (QMouseEvent* e) { if (e->button() == Qt::LeftButton) emit chosen (e->modifiers()); }
void MixerStrip::mouseDoubleClickEvent (QMouseEvent* e) { if (e->position().y() < kHead) emit rename(); }
void MixerStrip::contextMenuEvent (QContextMenuEvent* e) { emit menu (e->globalPos()); }
bool MixerStrip::eventFilter (QObject* o, QEvent* e)
{
    if (e->type() == QEvent::Wheel) { e->ignore(); return true; }                    // la molette fait defiler les voies
    if (e->type() == QEvent::MouseButtonDblClick)
    {
        auto* s = static_cast<QSlider*> (o);
        s->setSliderDown (false);
        s->setValue (s == volume ? (int) std::lround (faderPlace (0) * kSteps) : 0);
        return true;
    }
    return QWidget::eventFilter (o, e);
}

// ------------------------------------------------------------------------------------------------ toutes les voies
MixerPanel::MixerPanel (QWidget* parent) : QWidget (parent)
{
    col = new QVBoxLayout (this);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (0);
    auto* top = new QWidget (this);
    top->setObjectName ("tools");
    top->setAttribute (Qt::WA_StyledBackground);
    top->setFixedHeight (56);
    auto* t = new QHBoxLayout (top);
    t->setContentsMargins (24, 0, 24, 0);
    t->setSpacing (6);
    const auto push = [this] (const QString& n, const QString& tip)
    {
        auto* b = new QPushButton (n, this);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (36);
        b->setToolTip (tip);
        return b;
    };
    waves = push (tr ("Waves"), tr ("Back to the sounds  (X)"));
    here = push (tr ("Mixer"), {});
    here->setCheckable (true);
    here->setChecked (true);
    connect (here, &QPushButton::clicked, this, [this] { here->setChecked (true); });
    add = push (tr ("+ Track"), tr ("Add an empty track"));
    detach = push ({}, {});
    loud = new QLabel (this);
    t->addWidget (waves);
    t->addWidget (here);
    t->addWidget (detach);
    t->addSpacing (12);
    t->addWidget (add);
    t->addStretch();
    t->addWidget (loud);
    busButton = push (tr ("Buses"), tr ("Show or hide the four buses. They work in both cases."));
    busButton->setCheckable (true);
    t->addSpacing (16);
    t->addWidget (busButton);
    col->addWidget (top);
    auto* both = new QHBoxLayout;
    both->setSpacing (0);
    room = new QScrollArea (this);
    room->setFrameShape (QFrame::NoFrame);
    room->setWidgetResizable (true);
    room->setVerticalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    room->setFocusPolicy (Qt::NoFocus);
    rack = new QWidget;
    row = new QHBoxLayout (rack);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (2);
    row->addStretch();
    room->setWidget (rack);
    for (QWidget* w : { rack, room->viewport() }) w->setAutoFillBackground (false);              // le fond est celui du Mixer
    room->viewport()->installEventFilter (this);
    both->addWidget (room, 1);
    both->addSpacing (10);
    busBox = new QWidget (this);
    auto* four = new QHBoxLayout (busBox);
    four->setContentsMargins (0, 0, 2, 0);
    four->setSpacing (2);
    for (size_t b = 0; b < edit::kBuses; ++b) { buses.push_back (new MixerStrip (MixerStrip::aBus, busBox, b)); four->addWidget (buses.back()); }
    auto* fixed = new QHBoxLayout;
    fixed->setSpacing (0);
    fixed->addWidget (busBox);
    master = new MixerStrip (MixerStrip::theMaster, this);
    fixed->addWidget (master);
    both->addLayout (fixed);
    // La barre de defilement prend de la hauteur aux pistes : les bus gardent leurs faders en face
    connect (room->horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this, fixed] (int, int most) { fixed->setContentsMargins (0, 0, 0, most > 0 ? room->horizontalScrollBar()->sizeHint().height() : 0); });
    col->addLayout (both, 1);
    connect (waves, &QPushButton::clicked, this, &MixerPanel::wavesWanted);
    connect (add, &QPushButton::clicked, this, &MixerPanel::addWanted);
    connect (detach, &QPushButton::clicked, this, &MixerPanel::detachWanted);
    connect (busButton, &QPushButton::clicked, this, &MixerPanel::busesWanted);
    setBuses (true);
    setDetached (false);
}
void MixerPanel::setDetached (bool on)
{
    waves->setVisible (! on);
    here->setVisible (! on);
    detach->setText (on ? tr ("Put Back") : tr ("Detach"));
    detach->setToolTip (on ? tr ("Back in the main window, in place of the sounds") : tr ("In its own window: see the sounds too, or use a second screen"));
}
void MixerPanel::setBuses (bool yes)
{
    seenBuses = yes;
    busBox->setVisible (yes);
    busButton->setChecked (yes);
}
void MixerPanel::hold (QWidget* w) { col->addWidget (w); }
void MixerPanel::setSong (const edit::Song& s, int active, int armed, const std::set<int>& picked, bool aimed, int fx, int slot)
{
    while (strips.size() > s.tracks.size()) { strips.back()->hide(); strips.back()->deleteLater(); strips.pop_back(); }
    while (strips.size() < s.tracks.size())
    {
        strips.push_back (new MixerStrip (MixerStrip::aTrack, rack));
        row->insertWidget ((int) strips.size() - 1, strips.back());
        strips.back()->show();
        emit made (strips.back(), (int) strips.size() - 1);
    }
    for (size_t i = 0; i < strips.size(); ++i)
        strips[i]->show_ (s.tracks[i], (int) i == active, s.tracks.size() == 1, armed != 0 && s.tracks[i].id == armed, fx == (int) i ? slot : -1, picked.contains (s.tracks[i].id), aimed && ((int) i == active || picked.contains (s.tracks[i].id)));
    const auto out = [this] (MixerStrip* m, int n, bool all) { if (outName) { const OutName o = outName (n, all); m->showOut (o.words, o.tip, o.other, o.missing); } };
    for (size_t i = 0; i < strips.size(); ++i) { strips[i]->showSends (s.tracks[i], s.buses, seenBuses); out (strips[i], s.tracks[i].out, false); }
    for (size_t b = 0; b < buses.size(); ++b) { buses[b]->showBus (s.buses[b], fx == -10 - (int) b ? slot : -1); out (buses[b], s.buses[b].out, false); }
    out (master, 0, true);
    master->showMaster (s, fx == -1 ? slot : -1);
    if (seen != active && active >= 0 && active < (int) strips.size())
    {
        seen = active;
        QTimer::singleShot (0, this, [this] { if (seen >= 0 && seen < (int) strips.size()) room->ensureWidgetVisible (strips[(size_t) seen], 8, 0); });               // quand la voie a sa place
    }
}
void MixerPanel::showMeters (const std::vector<std::pair<float, float>>& tracks, const std::vector<std::pair<float, float>>& buses_, float left, float right, const QString& words)
{
    for (size_t b = 0; b < buses.size(); ++b) { const auto [l, r] = b < buses_.size() ? buses_[b] : std::pair { 0.0f, 0.0f }; buses[b]->meter->show_ (l, r); }
    for (size_t i = 0; i < strips.size(); ++i) { const auto [l, r] = i < tracks.size() ? tracks[i] : std::pair { 0.0f, 0.0f }; strips[i]->meter->show_ (l, r); }
    master->meter->show_ (left, right);
    if (loud->text() != words) loud->setText (words);
}
void MixerPanel::paintEvent (QPaintEvent*) { QPainter (this).fillRect (rect(), T::back); }
bool MixerPanel::eventFilter (QObject* o, QEvent* e)
{
    if (o == room->viewport() && e->type() == QEvent::Wheel)                          // la molette, meme verticale, fait defiler les voies
    {
        auto* w = static_cast<QWheelEvent*> (e);
        const QPoint d = w->pixelDelta().isNull() ? w->angleDelta() / 2 : w->pixelDelta();
        auto* b = room->horizontalScrollBar();
        b->setValue (b->value() - (std::abs (d.x()) > std::abs (d.y()) ? d.x() : d.y()));
        e->accept();
        return true;
    }
    return QWidget::eventFilter (o, e);
}
