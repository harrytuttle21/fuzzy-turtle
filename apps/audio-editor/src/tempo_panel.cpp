// Fuzzy Quick Audio Editor — tempo et metronome (voir tempo_panel.h). Licence : GPLv3.
#include "tempo_panel.h"
#include "export_dialog.h"

#include <QButtonGroup>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <fuzzy/look.h>

namespace T = fuzzy::theme;

ClickSettings ClickSettings::load()
{
    QSettings s;
    return { s.value ("click").toBool(), s.value ("clickAlways").toBool(), std::clamp (s.value ("clickBars", 1).toInt(), 0, 2), std::clamp (s.value ("clickVolume", 0.6).toDouble(), 0.0, 1.0), edit::validOut (s.value ("clickOut").toInt()) };
}
void ClickSettings::save() const
{
    QSettings s;
    s.setValue ("click", on);
    s.setValue ("clickAlways", always);
    s.setValue ("clickBars", bars);
    s.setValue ("clickVolume", volume);
    s.setValue ("clickOut", out);
}

TempoPanel::TempoPanel (QWidget* parent) : QFrame (parent, Qt::Popup)
{
    setObjectName ("popup");
    setAttribute (Qt::WA_StyledBackground);
    auto* grid = new QGridLayout (this);
    grid->setContentsMargins (20, 16, 20, 16);
    grid->setHorizontalSpacing (18);
    grid->setVerticalSpacing (12);
    int row = 0;
    const auto line = [&] (const QString& t, QWidget* w, QWidget* more = nullptr)
    {
        auto* l = new QLabel (t, this);
        T::dress (l, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
        grid->addWidget (l, row, 0);
        auto* h = new QHBoxLayout;
        h->setSpacing (10);
        h->addWidget (w);
        if (more != nullptr) h->addWidget (more);
        if (w != volume) h->addStretch();
        grid->addLayout (h, row++, 1);
    };
    auto* head = new QLabel (tr ("Tempo and metronome"), this);
    T::dress (head, [] { return QString ("color: %1; font-weight: 700;").arg (T::css (T::orangeText)); });
    grid->addWidget (head, row++, 0, 1, 2);
    tempo = new QDoubleSpinBox (this);
    tempo->setRange (20, 300);
    tempo->setDecimals (1);
    tempo->setSuffix (" BPM");
    tempo->setMinimumWidth (120);
    tempo->setKeyboardTracking (false);
    tap = new QPushButton (tr ("Tap"), this);
    tap->setAutoDefault (false);
    tap->setToolTip (tr ("Click at least four times, in time"));
    line (tr ("Tempo"), tempo, tap);
    line (tr ("Time"), segments ({ "4/4", "3/4", "6/8" }, times, this));
    line (tr ("Count-in"), segments ({ tr ("Off"), tr ("1 bar"), tr ("2 bars") }, bars, this));
    line (tr ("Click"), segments ({ tr ("When recording"), tr ("Always") }, when, this));
    volume = new QSlider (Qt::Horizontal, this);
    volume->setRange (0, 100);
    line (tr ("Volume"), volume);
    out = new QPushButton (this);
    out->setAutoDefault (false);
    out->setToolTip (tr ("Where the click is heard: with the Master, or only in headphones on other outputs"));
    connect (out, &QPushButton::clicked, this, [this] { emit outWanted (out->mapToGlobal (QPoint (0, out->height() + 2))); });
    line (tr ("Output"), out);
    auto* note = new QLabel (tr ("Beat 1 is at 0:00. The click is only heard:\nit is never recorded nor exported. Use headphones."), this);
    T::dress (note, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    grid->addWidget (note, row, 0, 1, 2);
    connect (tempo, &QDoubleSpinBox::valueChanged, this, &TempoPanel::tempoChanged);
    connect (times, &QButtonGroup::idToggled, this, [this] (int id, bool set) { if (set) emit timeChanged (id); });
    const auto click = [this] { emit clickChanged (bars->checkedId(), when->checkedId() == 1, volume->value() / 100.0); };
    for (auto* g : { bars, when }) connect (g, &QButtonGroup::idToggled, this, [click] (int, bool set) { if (set) click(); });
    connect (volume, &QSlider::valueChanged, this, click);
    age.start();
    connect (tap, &QPushButton::pressed, this, [this] { tapAt (age.elapsed()); });
}
void TempoPanel::show_ (double bpm, int time, const ClickSettings& c)
{
    const QSignalBlocker q1 (tempo), q2 (times), q3 (bars), q4 (when), q5 (volume);
    if (! tempo->hasFocus() || ! isVisible()) tempo->setValue (bpm);
    times->button (std::clamp (time, 0, 2))->setChecked (true);
    bars->button (c.bars)->setChecked (true);
    when->button (c.always ? 1 : 0)->setChecked (true);
    volume->setValue ((int) std::lround (c.volume * 100));
    if (outName) out->setText (outName (c.out) + " ▾");
}
void TempoPanel::tapAt (qint64 ms)
{
    if (! taps.empty() && ms - taps.back() > 2500) taps.clear();
    taps.push_back (ms);
    if (taps.size() > 8) taps.erase (taps.begin());
    if (taps.size() < 4) return;
    tempo->clearFocus();
    tempo->setValue (std::round (60000.0 * (double) (taps.size() - 1) / (double) (taps.back() - taps.front()) * 2) / 2);              // au demi-BPM
}
