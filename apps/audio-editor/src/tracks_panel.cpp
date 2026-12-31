// Fuzzy Quick Audio Editor — tete des pistes et Master (voir tracks_panel.h). Licence : GPLv3.
#include "tracks_panel.h"

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QToolTip>
#include <QWheelEvent>
#include <fuzzy/theme.h>

namespace T = fuzzy::theme;

QString decibelText (double db) { return db <= edit::kQuiet ? QObject::tr ("Silent") : (db > 0.04 ? "+" : "") + QString::number (std::abs (db) < 0.05 ? 0.0 : db, 'f', 1) + " dB"; }
QString panName (double p) { const int n = (int) std::lround (p * 100); return n == 0 ? QObject::tr ("Center") : QString ("%1 %2").arg (std::abs (n)).arg (n < 0 ? "L" : "R"); }

static QSlider* slider (int low, int high, int wide, QWidget* parent)
{
    auto* s = new QSlider (Qt::Horizontal, parent);
    s->setRange (low, high);
    s->setFixedSize (wide, 20);
    s->setFocusPolicy (Qt::NoFocus);
    return s;
}
static QLabel* small (const QString& t, QWidget* parent)
{
    auto* l = new QLabel (t, parent);
    l->setStyleSheet (QString ("color: %1; font-size: 12px;").arg (T::css (T::soft)));
    l->setAttribute (Qt::WA_TransparentForMouseEvents);
    return l;
}
constexpr int kTenth = 10;                            // le volume va par dixiemes de dB

TrackHead::TrackHead (QWidget* parent) : QWidget (parent)
{
    const auto key = [this] (const QString& t, const QString& tip, const char* id)
    {
        auto* b = new QPushButton (t, this);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedSize (26, 26);
        b->setToolTip (tip);
        b->setAccessibleName (tip);
        b->setObjectName (id);
        return b;
    };
    arm = key ("R", tr ("Record on this track, whichever one is chosen"), "arm");
    mute = key ("M", tr ("Mute: this track is not heard"), "mute");
    solo = key ("S", tr ("Solo: only the Solo tracks are heard"), "solo");
    fx = key ("FX", tr ("Effects of this track"), "fx");
    fx->setFixedWidth (44);
    connect (fx, &QPushButton::clicked, this, &TrackHead::effects);
    volume = slider ((int) edit::kQuiet * kTenth, (int) edit::kLoudest * kTenth, 96, this);
    volume->setAccessibleName (tr ("Track volume"));
    pan = slider (-100, 100, 58, this);
    pan->setAccessibleName (tr ("Track pan"));
    for (QSlider* s : { volume, pan })
    {
        s->installEventFilter (this);
        connect (s, &QSlider::valueChanged, this, [this, s] { changed (s); });
        connect (s, &QSlider::sliderReleased, this, [this] { emit moved (volume->value() / (double) kTenth, pan->value() / 100.0); });
    }
    connect (arm, &QPushButton::clicked, this, &TrackHead::armed);
    connect (mute, &QPushButton::clicked, this, &TrackHead::muted);
    connect (solo, &QPushButton::clicked, this, &TrackHead::soloed);
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (16, 4, 12, 6);
    col->setSpacing (4);
    auto* up = new QHBoxLayout;
    up->setSpacing (5);
    up->addStretch();
    up->addWidget (arm);
    up->addWidget (mute);
    up->addWidget (solo);
    up->addWidget (fx);
    auto* low = new QHBoxLayout;
    low->setSpacing (8);
    low->addWidget (small (tr ("Vol"), this));
    low->addWidget (volume);
    low->addSpacing (4);
    low->addWidget (small (tr ("Pan"), this));
    low->addWidget (pan);
    low->addStretch();
    col->addStretch();
    col->addLayout (up);
    col->addLayout (low);
    col->addStretch();
}
void TrackHead::changed (QSlider* s)
{
    const double db = volume->value() / (double) kTenth, side = pan->value() / 100.0;
    s->setToolTip (s == volume ? tr ("Volume %1. Double-click: 0 dB").arg (decibelText (db)) : tr ("Pan: %1. Double-click: center").arg (panName (side)));
    if (! s->isSliderDown()) { emit moved (db, side); return; }
    QToolTip::showText (s->mapToGlobal (QPoint (s->width() / 2 - 20, -38)), s == volume ? decibelText (db) : panName (side), s);
    emit moving (db, side);
}
void TrackHead::show_ (const edit::Track& t, bool chosen_, bool one, bool ready, bool open)
{
    fx->setText (t.fx.empty() ? "FX" : QString ("FX %1").arg (t.fx.size()));
    fx->setChecked (open);
    name = QString::fromStdString (t.name);
    color = trackColor (t.color);
    active = chosen_;
    arm->setChecked (ready);
    mute->setChecked (t.mute);
    solo->setChecked (t.solo);
    solo->setEnabled (! one || t.solo);
    for (QSlider* s : { volume, pan })
        if (! s->isSliderDown())
        {
            const QSignalBlocker quiet (s);
            s->setValue (s == volume ? (int) std::lround (t.volume * kTenth) : (int) std::lround (t.pan * 100));
            s->setToolTip (s == volume ? tr ("Volume %1. Double-click: 0 dB").arg (decibelText (t.volume)) : tr ("Pan: %1. Double-click: center").arg (panName (t.pan)));
        }
    update();
}
void TrackHead::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.fillRect (rect().adjusted (0, 0, 0, -2), active ? QColor (42, 42, 53) : T::panel);
    g.fillRect (QRect (0, 0, 4, height() - 2), color);
    QFont f = font();
    f.setPixelSize (14);
    f.setWeight (QFont::DemiBold);
    g.setFont (f);
    g.setPen (T::text);
    const QRect r (16, arm->y(), arm->x() - 24, arm->height());
    g.drawText (r, Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (name, Qt::ElideRight, r.width()));
}
void TrackHead::mousePressEvent (QMouseEvent*) { emit chosen(); }
void TrackHead::mouseDoubleClickEvent (QMouseEvent*) { emit rename(); }
void TrackHead::contextMenuEvent (QContextMenuEvent* e) { emit chosen(); emit menu (e->globalPos()); }
bool TrackHead::eventFilter (QObject* o, QEvent* e)
{
    if (e->type() == QEvent::Wheel) { e->ignore(); return true; }                    // faire defiler les pistes ne regle rien
    if (e->type() == QEvent::MouseButtonDblClick) { static_cast<QSlider*> (o)->setSliderDown (false); static_cast<QSlider*> (o)->setValue (0); return true; }
    return QWidget::eventFilter (o, e);
}

TrackHeads::TrackHeads (WaveView& w, QWidget* t, QWidget* parent) : QWidget (parent), wave (w), top (t)
{
    setFixedWidth (264);
    area = new QWidget (this);
    top->setParent (this);
    connect (&w, &WaveView::viewChanged, this, &TrackHeads::place);
}
void TrackHeads::setSong (const edit::Song& s, int active, int armed, bool open)
{
    while (heads.size() > s.tracks.size()) { heads.back()->hide(); heads.back()->deleteLater(); heads.pop_back(); }
    while (heads.size() < s.tracks.size())
    {
        heads.push_back (new TrackHead (area));
        heads.back()->show();
        emit made (heads.back(), (int) heads.size() - 1);
    }
    for (size_t i = 0; i < heads.size(); ++i) heads[i]->show_ (s.tracks[i], (int) i == active, s.tracks.size() == 1, armed != 0 && s.tracks[i].id == armed, open && (int) i == active);
    place();
}
void TrackHeads::place()
{
    top->setGeometry (0, 0, width(), WaveView::kHead);
    area->setGeometry (0, WaveView::kHead, width(), std::max (0, height() - WaveView::kHead));
    for (size_t i = 0; i < heads.size(); ++i)
    {
        const int a = (int) std::lround (wave.laneTop ((int) i)), b = (int) std::lround (wave.laneTop ((int) i + 1));
        heads[i]->setGeometry (0, a - WaveView::kHead, width(), b - a);
    }
}
void TrackHeads::wheelEvent (QWheelEvent* e)
{
    emit wave.laneScroll (e->pixelDelta().isNull() ? -e->angleDelta().y() / 2 : -e->pixelDelta().y());
    e->accept();
}

// ------------------------------------------------------------------------------------------------ le Master
namespace
{
class Meter : public QWidget
{
public:
    using QWidget::QWidget;
    double level[2] { 0, 0 };
    void paintEvent (QPaintEvent*) override
    {
        QPainter g (this);
        g.setRenderHint (QPainter::Antialiasing);
        g.setPen (Qt::NoPen);
        for (int c = 0; c < 2; ++c)
        {
            const double y = height() / 2.0 - 10 + c * 12, db = 20 * std::log10 (std::max (1e-6, level[c]));
            g.setBrush (T::bar);
            g.drawRoundedRect (QRectF (0, y, width(), 8), 4, 4);
            g.setBrush (db > 0.02 ? QColor (255, 92, 92) : db > -6 ? QColor (T::orangeText) : QColor (76, 195, 138));
            if (db > -60) g.drawRoundedRect (QRectF (0, y, std::min (1.0, (db + 60) / 60) * width(), 8), 4, 4);
        }
    }
};
}
MasterStrip::MasterStrip (QWidget* parent) : QWidget (parent)
{
    setFixedHeight (60);
    auto* row = new QHBoxLayout (this);
    row->setContentsMargins (16, 0, 24, 0);
    row->setSpacing (12);
    auto* n = new QLabel (tr ("Master"), this);
    n->setStyleSheet ("font-weight: 700; font-size: 14px;");
    fx = new QPushButton ("FX", this);
    fx->setCheckable (true);
    fx->setFocusPolicy (Qt::NoFocus);
    fx->setFixedSize (46, 26);
    fx->setObjectName ("fx");
    fx->setToolTip (tr ("Effects of the Master"));
    volume = slider ((int) edit::kQuiet * kTenth, (int) edit::kLoudest * kTenth, 140, this);
    volume->setAccessibleName (tr ("Master volume"));
    volume->installEventFilter (this);
    value = new QLabel (this);
    value->setMinimumWidth (66);
    value->setStyleSheet ("font-weight: 600;");
    meter = new Meter (this);
    meter->setMinimumWidth (160);
    peak = new QLabel (this);
    peak->setMinimumWidth (112);
    loudness = new QLabel (this);
    loudness->setMinimumWidth (160);
    peak->setToolTip (tr ("The loudest instant since Play. Above 0 dB, the export would clip: lower the Master."));
    loudness->setToolTip (tr ("How loud it sounds since Play (-14 LUFS: usual for streaming)"));
    row->addWidget (n);
    row->addWidget (fx);
    row->addWidget (small (tr ("Vol"), this));
    row->addWidget (volume);
    row->addWidget (value);
    row->addWidget (meter, 1);
    row->addSpacing (4);
    row->addWidget (peak);
    row->addWidget (loudness);
    connect (volume, &QSlider::valueChanged, this, [this] (int v)
    {
        value->setText (decibelText (v / (double) kTenth));
        if (volume->isSliderDown()) emit moving (v / (double) kTenth); else emit moved (v / (double) kTenth);
    });
    connect (volume, &QSlider::sliderReleased, this, [this] { emit moved (volume->value() / (double) kTenth); });
    volume->setToolTip (tr ("Double-click: 0 dB"));
    setLevel (0);
    restart();
}
void MasterStrip::setLevel (double db)
{
    if (volume->isSliderDown()) return;
    const QSignalBlocker quiet (volume);
    volume->setValue ((int) std::lround (db * kTenth));
    value->setText (decibelText (db));
}
void MasterStrip::setEffects (int count, bool open)
{
    fx->setText (count == 0 ? "FX" : QString ("FX %1").arg (count));
    fx->setChecked (open);
}
void MasterStrip::restart()
{
    top = 0;
    showMeter (0, 0, -200, false);
}
void MasterStrip::showMeter (float l, float r, double lufs, bool playing)
{
    const double now[2] = { l, r };
    auto* m = static_cast<Meter*> (meter);
    bool any = false;
    for (int c = 0; c < 2; ++c)
    {
        held[c] = std::max (now[c], held[c] * 0.88);
        if (held[c] < 0.001) held[c] = 0;
        any |= std::abs (held[c] - m->level[c]) > 1e-6;
        m->level[c] = held[c];
        top = std::max (top, now[c]);
    }
    if (any) m->update();
    if (! playing && top > 0) return;                 // a l'arret : les dernieres valeurs restent
    const double db = 20 * std::log10 (std::max (1e-6, top));
    const auto text = [] (const QString& n, const QString& v, const QColor& c) { return QString ("<span style='color:%1'>%2</span> <b style='color:%3'>%4</b>").arg (T::css (T::soft), n, T::css (c), v); };
    peak->setText (text (tr ("Peak"), top <= 0 ? "–" : (db > 0.04 ? "+" : "") + QString::number (db, 'f', 1) + " dB", db > 0.02 ? QColor (255, 110, 110) : QColor (T::text)));
    loudness->setText (text (tr ("Loudness"), lufs < -100 ? "–" : QString::number (lufs, 'f', 1) + " LUFS", T::text));
}
void MasterStrip::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.fillRect (rect(), T::panel);
    g.fillRect (QRect (0, 0, 4, height()), T::text);
}
bool MasterStrip::eventFilter (QObject* o, QEvent* e)
{
    if (e->type() == QEvent::Wheel) { e->ignore(); return true; }
    if (e->type() == QEvent::MouseButtonDblClick) { volume->setSliderDown (false); volume->setValue (0); return true; }
    return QWidget::eventFilter (o, e);
}
