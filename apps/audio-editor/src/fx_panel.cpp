// Fuzzy Quick Audio Editor — le panneau des effets (voir fx_panel.h). Licence : GPLv3.
#include "fx_panel.h"
#include "wave_view.h"

#include <QAction>
#include <QEvent>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSlider>
#include <fuzzy/effects.h>
#include <fuzzy/look.h>

namespace T = fuzzy::theme;

QString effectName (const std::string& kind)
{
    const fzfx::Spec* s = fzfx::find (kind);
    return s == nullptr ? QString() : QString (s->name).remove ("Fuzzy ");
}
edit::Effect freshEffect (const std::string& kind, int id)
{
    edit::Effect e { id, kind, {}, true, 0 };
    if (const fzfx::Spec* s = fzfx::find (kind)) for (const fzfx::Param& p : s->params) e.values.push_back (p.start);
    return e;
}
static std::vector<const fzfx::Spec*> kinds()
{
    std::vector<const fzfx::Spec*> list;
    for (const fzfx::Spec& s : fzfx::all()) if (! s.instrument) list.push_back (&s);
    return list;
}

void FxSlot::mousePressEvent (QMouseEvent* e) { from = e->pos(); dragging = false; QPushButton::mousePressEvent (e); }
void FxSlot::mouseMoveEvent (QMouseEvent* e)
{
    if (e->buttons() & Qt::LeftButton && (e->pos() - from).manhattanLength() > 8) { dragging = true; setCursor (Qt::ClosedHandCursor); }
    QPushButton::mouseMoveEvent (e);
}
void FxSlot::mouseReleaseEvent (QMouseEvent* e)
{
    unsetCursor();
    if (! dragging) return QPushButton::mouseReleaseEvent (e);
    dragging = false;
    setDown (false);
    emit dropped (e->globalPosition().toPoint());
}

FxPanel::FxPanel (QWidget* parent) : QWidget (parent)
{
    setFixedHeight (226);
    menu = [] (QWidget* near, const QStringList& names, int current)
    {
        QMenu m (near);
        for (int i = 0; i < names.size(); ++i)
        {
            QAction* a = m.addAction (QString (names[i]).replace ('&', "&&"));
            a->setCheckable (current >= 0);
            a->setChecked (i == current);
        }
        QAction* got = m.exec (near->mapToGlobal (QPoint (0, near->height() + 2)));
        return got == nullptr ? -1 : (int) m.actions().indexOf (got);
    };
    auto* row = new QHBoxLayout (this);
    row->setContentsMargins (24, 14, 24, 12);
    row->setSpacing (24);
    auto* left = new QVBoxLayout;
    left->setSpacing (6);
    title = new QLabel (this);
    title->setStyleSheet ("font-weight: 700; font-size: 14px;");
    title->setFixedHeight (24);
    left->addWidget (title);
    for (int i = 0; i < (int) edit::kEffects; ++i)
    {
        auto* b = new FxSlot (this);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedSize (220, 36);
        connect (b, &QPushButton::clicked, this, [this, i]
        {
            if (i < (int) list.size()) return choose (i);
            addMenu ({});
        });
        connect (b, &FxSlot::dropped, this, [this, i] (QPoint p)
        {
            for (int k = 0; k < (int) list.size(); ++k)
                if (k != i && i < (int) list.size() && slots_[(size_t) k]->rect().contains (slots_[(size_t) k]->mapFromGlobal (p))) { slot = k; emit moved (i, k); return; }
        });
        slots_.push_back (b);
        left->addWidget (b);
    }
    left->addStretch();
    row->addLayout (left);
    auto* right = new QVBoxLayout;
    right->setSpacing (10);
    auto* head = new QHBoxLayout;
    head->setSpacing (6);
    name = new QLabel (this);
    T::dress (name, [] { return QString ("color: %1; font-weight: 700; font-size: 14px;").arg (T::css (T::orangeText)); });
    const auto push = [this] (const QString& t, const QString& tip)
    {
        auto* b = new QPushButton (t, this);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (30);
        b->setObjectName ("small");
        b->setToolTip (tip);
        return b;
    };
    preset = push ({}, tr ("Ready-made settings"));
    key = push ({}, tr ("The track that commands this Compressor: when it sounds, this one goes down"));
    hint = new QLabel (this);
    T::dress (hint, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    bypass = push (tr ("Bypass"), tr ("Hear without this effect"));
    bypass->setCheckable (true);
    drop = push (tr ("Remove"), tr ("Remove this effect"));
    close = push (tr ("Close"), tr ("Close this panel. The effects stay on."));
    head->addWidget (name);
    head->addSpacing (10);
    head->addWidget (preset);
    head->addWidget (key);
    head->addSpacing (6);
    head->addWidget (hint, 1);
    for (auto* b : { bypass, drop, close }) head->addWidget (b);
    right->addLayout (head);
    area = new QWidget (this);
    right->addWidget (area, 1);
    row->addLayout (right, 1);
    connect (close, &QPushButton::clicked, this, &FxPanel::closed);
    connect (drop, &QPushButton::clicked, this, [this] { if (now() != nullptr) emit removed (slot); });
    connect (bypass, &QPushButton::clicked, this, [this] (bool off)
    {
        if (now() == nullptr) return;
        edit::Effect e = *now();
        e.on = ! off;
        emit changed (slot, e, off ? tr ("Bypass %1").arg (effectName (e.kind)) : tr ("%1 On").arg (effectName (e.kind)));
    });
    connect (preset, &QPushButton::clicked, this, [this]
    {
        if (now() == nullptr) return;
        QStringList names;
        for (const auto& p : fzfx::find (now()->kind)->presets) names << p.name;
        pickPreset (menu (preset, names, -1));
    });
    connect (key, &QPushButton::clicked, this, [this]
    {
        if (now() == nullptr) return;
        QStringList names { tr ("Off (its own sound)") };
        int at = 0;
        for (const auto& [id, n] : tracks) { names << n; if (id == now()->key) at = (int) names.size() - 1; }
        const int got = menu (key, names, at);
        if (got < 0 || got == at) return;
        edit::Effect e = *now();
        e.key = got == 0 ? 0 : tracks[(size_t) got - 1].first;
        emit changed (slot, e, tr ("Side-chain"));
    });
}
void FxPanel::addMenu (QPoint)
{
    if (list.size() >= edit::kEffects) return;
    QStringList names;
    for (const auto* s : kinds()) names << effectName (s->id);
    const int got = menu (slots_[list.size()], names, -1);
    if (got < 0 || got >= names.size()) return;
    slot = (int) list.size();
    emit added (kinds()[(size_t) got]->id);
}
void FxPanel::pickPreset (int n)
{
    if (now() == nullptr) return;
    const fzfx::Spec& s = *fzfx::find (now()->kind);
    if (n < 0 || n >= (int) s.presets.size()) return;
    edit::Effect e = *now();
    const auto& v = s.presets[(size_t) n].values;
    for (size_t i = 0; i < std::min (v.size(), e.values.size()); ++i) if (! s.params[i].place && ! s.params[i].listening) e.values[i] = v[i];
    emit changed (slot, e, tr ("Preset %1").arg (s.presets[(size_t) n].name));
}
void FxPanel::choose (int n)
{
    slot = std::clamp (n, 0, std::max (0, (int) list.size() - 1));
    values();
}
void FxPanel::show_ (const edit::Song& s, int which)
{
    if (track != which) slot = 0;
    track = which;
    list = which < 0 ? s.masterFx : s.tracks[(size_t) which].fx;
    tracks.clear();
    if (s.mixing) for (size_t i = 0; i < s.tracks.size(); ++i) if ((int) i != which) tracks.push_back ({ s.tracks[i].id, QString::fromStdString (s.tracks[i].name) });
    shade = which < 0 ? -1 : s.tracks[(size_t) which].color;
    title->setText (! s.mixing ? tr ("Effects") : fontMetrics().elidedText (tr ("Effects of %1").arg (which < 0 ? tr ("the Master") : QString::fromStdString (s.tracks[(size_t) which].name)), Qt::ElideRight, 210));
    choose (slot);
    update();
}
void FxPanel::build()
{
    knobs.clear();
    for (QObject* o : area->children()) if (o->isWidgetType()) { static_cast<QWidget*> (o)->hide(); o->deleteLater(); }
    delete area->layout();
    grid = new QGridLayout (area);
    grid->setContentsMargins (0, 0, 0, 0);
    grid->setVerticalSpacing (14);
    built = now() == nullptr ? 0 : now()->id;
    if (now() == nullptr)
    {
        auto* l = new QLabel (tr ("Add an effect: you hear it at once. It is written only when you export, never in your sounds."), area);
        T::dress (l, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
        grid->addWidget (l, 0, 0, Qt::AlignTop);
        return;
    }
    const fzfx::Spec& s = *fzfx::find (now()->kind);
    std::vector<int> seen;
    for (int i = 0; i < (int) s.params.size(); ++i) if (! s.params[(size_t) i].place && ! s.params[(size_t) i].listening) seen.push_back (i);
    const int across = std::max (4, ((int) seen.size() + 1) / 2);
    const int text = across > 5 ? 12 : 13;
    grid->setHorizontalSpacing (across > 5 ? 14 : 24);
    for (int n = 0; n < (int) seen.size(); ++n)
    {
        const fzfx::Param& p = s.params[(size_t) seen[(size_t) n]];
        auto* box = new QWidget (area);
        auto* col = new QVBoxLayout (box);
        col->setContentsMargins (0, 0, 0, 0);
        col->setSpacing (4);
        auto* words = new QHBoxLayout;
        words->setSpacing (4);
        auto* l = new QLabel (p.name, box);
        T::dress (l, [text] { return QString ("color: %1; font-size: %2px;").arg (T::css (T::soft)).arg (text); });
        l->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
        Knob k;
        k.param = seen[(size_t) n];
        words->addWidget (l, 1);
        const int at = (int) knobs.size();
        if (p.steps == 2)
        {
            auto* b = new QPushButton (box);
            b->setCheckable (true);
            b->setFocusPolicy (Qt::NoFocus);
            b->setObjectName ("small");
            b->setFixedHeight (28);
            b->setAccessibleName (p.name);
            connect (b, &QPushButton::clicked, this, [this, at] { turn (at); });
            k.set = b;
        }
        else
        {
            k.value = new QLabel (box);
            k.value->setStyleSheet (QString ("font-weight: 600; font-size: %1px;").arg (text));
            words->addWidget (k.value);
            auto* q = new QSlider (Qt::Horizontal, box);
            q->setRange (0, p.steps > 2 ? p.steps - 1 : 1000);
            q->setFocusPolicy (Qt::NoFocus);
            q->setFixedHeight (22);
            q->setAccessibleName (p.name);
            q->setToolTip (tr ("Double-click: default value"));
            q->installEventFilter (this);
            q->setProperty ("start", p.start);
            connect (q, &QSlider::valueChanged, this, [this, at] { turn (at); });
            connect (q, &QSlider::sliderReleased, this, [this, at] { turn (at); });
            k.set = q;
        }
        col->addLayout (words);
        col->addWidget (k.set);
        knobs.push_back (k);
        grid->addWidget (box, n / across, n % across, Qt::AlignTop);
        grid->setColumnStretch (n % across, 1);
        box->show();
    }
    for (int i = 0; i < across; ++i) { grid->setColumnStretch (i, 1); grid->setColumnMinimumWidth (i, 80); }
    grid->setRowStretch (2, 1);
}
void FxPanel::values()
{
    if (built != (now() == nullptr ? 0 : now()->id) || (now() == nullptr && area->layout() == nullptr)) build();
    for (int i = 0; i < (int) slots_.size(); ++i)
    {
        FxSlot* b = slots_[(size_t) i];
        const bool full = i < (int) list.size();
        b->setText (full ? effectName (list[(size_t) i].kind) + (list[(size_t) i].on ? QString() : tr ("  (off)")) : tr ("+ Add effect"));
        b->setEnabled (i <= (int) list.size());
        b->setToolTip (full ? tr ("Drag it onto another one to change the order") : QString());
        T::dress (b, [full, here = full && i == slot] { return QString ("text-align: left; padding: 0 13px; background: %1; color: %2;").arg (T::css (here ? T::orange : full ? T::button : T::back), T::css (here ? T::onOrange : full ? T::text : T::soft)); });
    }
    const edit::Effect* e = now();
    for (QWidget* w : { (QWidget*) preset, (QWidget*) bypass, (QWidget*) drop, (QWidget*) name }) w->setVisible (e != nullptr);
    key->setVisible (e != nullptr && e->kind == "fuzzy.compressor" && ! tracks.empty());
    hint->clear();
    if (e == nullptr) return;
    const fzfx::Spec& s = *fzfx::find (e->kind);
    name->setText (effectName (e->kind));
    bypass->setChecked (! e->on);
    QString found = tr ("Custom");
    for (const auto& p : s.presets)
    {
        bool same = true;
        for (size_t i = 0; i < std::min (p.values.size(), e->values.size()); ++i) if (! s.params[i].place && ! s.params[i].listening) same = same && std::abs (p.values[i] - e->values[i]) < 0.0006f;
        if (same) { found = p.name; break; }
    }
    preset->setText (tr ("Preset: %1 ▾").arg (found));
    QString who = tr ("Off");
    for (const auto& [id, n] : tracks) if (id == e->key) { who = fontMetrics().elidedText (n, Qt::ElideRight, 140); hint->setText (tr ("When “%1” sounds, this one goes down").arg (who)); }
    key->setText (tr ("Side-chain: %1 ▾").arg (who));
    for (const Knob& k : knobs)
    {
        const float v = e->values[(size_t) k.param];
        const int steps = s.params[(size_t) k.param].steps;
        const QString words = QString::fromStdString (s.text (k.param, v));
        const QSignalBlocker quiet (k.set);
        if (k.value == nullptr) { auto* b = static_cast<QPushButton*> (k.set); b->setChecked (v >= 0.5f); b->setText (words); continue; }
        auto* q = static_cast<QSlider*> (k.set);
        if (! q->isSliderDown()) q->setValue ((int) std::lround (v * (float) (steps > 2 ? steps - 1 : 1000)));
        k.value->setText (words);
    }
}
void FxPanel::turn (int n)
{
    if (now() == nullptr || n >= (int) knobs.size()) return;
    const Knob& k = knobs[(size_t) n];
    const fzfx::Spec& s = *fzfx::find (now()->kind);
    edit::Effect e = *now();
    bool held = false;
    if (k.value == nullptr) e.values[(size_t) k.param] = static_cast<QPushButton*> (k.set)->isChecked() ? 1.0f : 0.0f;
    else
    {
        auto* q = static_cast<QSlider*> (k.set);
        held = q->isSliderDown();
        const float was = e.values[(size_t) k.param];
        const int most = q->maximum();
        if ((int) std::lround (was * (float) most) != q->value()) e.values[(size_t) k.param] = (float) q->value() / (float) most;                  // un clic sans bouger garde la valeur exacte
        k.value->setText (QString::fromStdString (s.text (k.param, e.values[(size_t) k.param])));
    }
    if (held) emit moving (slot, e);
    else emit changed (slot, e, effectName (e.kind) + " " + s.params[(size_t) k.param].name);
}
void FxPanel::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.fillRect (rect(), T::panel);
    g.fillRect (QRect (0, 0, width(), 2), shade < 0 ? T::text : trackColor (shade));
}
bool FxPanel::eventFilter (QObject* o, QEvent* e)
{
    if (e->type() == QEvent::Wheel) { e->ignore(); return true; }
    if (e->type() == QEvent::MouseButtonDblClick)
    {
        auto* q = static_cast<QSlider*> (o);
        q->setSliderDown (false);
        q->setValue ((int) std::lround (q->property ("start").toFloat() * (float) q->maximum()));
        return true;
    }
    return QWidget::eventFilter (o, e);
}
