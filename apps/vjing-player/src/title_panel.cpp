// Fuzzy VJing Player — voir title_panel.h. Licence : GPLv3.
#include "title_panel.h"
#include "style.h"

#include <QEvent>
#include <QFontComboBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

static QPushButton* button (const QString& text, bool checkable = true)
{
    auto* b = new QPushButton (text);
    b->setObjectName ("small");
    b->setCheckable (checkable);
    b->setFocusPolicy (Qt::NoFocus);
    return b;
}
TitlePanel::TitlePanel()
{
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (6);
    auto* first = new QHBoxLayout;
    first->setSpacing (8);
    line = new QLineEdit;
    line->setObjectName ("words");
    line->setMaxLength (Title::kLongest);
    line->setFocusPolicy (Qt::ClickFocus);
    line->setAccessibleName (tr ("Text"));
    line->installEventFilter (this);
    connect (line, &QLineEdit::textEdited, this, [this] (const QString& t) { drafts[slot] = t; say(); });
    send = button (tr ("Update"), false);
    send->setObjectName ("update");
    connect (send, &QPushButton::clicked, this, &TitlePanel::commit);
    first->addWidget (line, 1);
    first->addWidget (send);
    col->addLayout (first);
    info = new QLabel;
    info->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    col->addWidget (info);
    auto* second = new QHBoxLayout;
    second->setSpacing (8);
    font = new QFontComboBox;
    font->setEditable (false);
    font->setFocusPolicy (Qt::NoFocus);
    font->setAccessibleName (tr ("Font"));
    font->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect (font, &QComboBox::activated, this, [this] { const QString f = font->currentFont().family(); change ([f] (Title& t) { t.font = f; }); });
    beat = button (tr ("Beat"));
    beat->setObjectName ("beat");
    beat->setToolTip (tr ("It grows on the beat"));
    beat->setAccessibleName (tr ("The text on the beat"));
    connect (beat, &QPushButton::clicked, this, [this] (bool on) { change ([on] (Title& t) { t.beat = on; }); });
    second->addWidget (font, 1);
    second->addWidget (beat);
    col->addLayout (second);
    auto* third = new QHBoxLayout;
    third->setSpacing (8);
    const auto band = [&] (std::initializer_list<QString> names, QPushButton** into, auto pick)
    {
        auto* w = new QWidget;
        w->setObjectName ("segments");
        w->setAttribute (Qt::WA_StyledBackground);
        auto* l = new QHBoxLayout (w);
        l->setContentsMargins (0, 0, 0, 0);
        l->setSpacing (0);
        int i = 0;
        for (const QString& n : names)
        {
            auto* b = button (n);
            b->setObjectName ("tiny");
            b->setProperty ("segment", true);
            connect (b, &QPushButton::clicked, this, [this, pick, i] { change ([pick, i] (Title& t) { pick (t, i); }); });
            l->addWidget (b, 3 + (int) n.size());          // un mot long, plus de place
            into[i++] = b;
        }
        third->addWidget (w, 1);
    };
    band ({ tr ("Still"), tr ("Sideways"), tr ("Up") }, moves, [] (Title& t, int i) { t.move = (Title::Move) i; });
    band ({ tr ("Top"), tr ("Middle"), tr ("Bottom") }, places, [] (Title& t, int i) { t.place = (Title::Place) i; });
    col->addLayout (third);
    row = new ColorRow;
    connect (row, &ColorRow::picked, this, [this] (const QColor& c) { change ([c] (Title& t) { t.color = c; }); });
    col->addWidget (row);
    const auto slider = [&] (const QString& name, QLabel*& left, QLabel*& text)
    {
        auto* r = new QHBoxLayout;
        r->setSpacing (10);
        left = new QLabel (name);
        left->setFixedWidth (64);
        auto* s = new QSlider (Qt::Horizontal);
        s->setRange (5, 100);
        s->setFocusPolicy (Qt::NoFocus);
        s->setAccessibleName (name);
        text = new QLabel;
        text->setFixedWidth (48);
        text->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
        r->addWidget (left);
        r->addWidget (s, 1);
        r->addWidget (text);
        col->addLayout (r);
        return s;
    };
    QLabel* sizeName = nullptr;
    size = slider (tr ("Size"), sizeName, sizeText);
    speed = slider (tr ("Speed"), speedName, speedText);
    connect (size, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Title& t) { t.size = v; }); });
    connect (speed, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Title& t) { t.speed = v; }); });
    col->addStretch (1);
    setLive (false);
}
void TitlePanel::setLive (bool on)
{
    line->setFixedHeight (on ? 42 : 40);
    font->setFixedHeight (on ? 40 : 34);
    row->setLive (on);
    for (QSlider* s : { size, speed }) s->setMinimumHeight (on ? 30 : 26);
}
bool TitlePanel::isTyping() const { return line->hasFocus(); }
void TitlePanel::type() { line->setFocus(); line->selectAll(); }
bool TitlePanel::eventFilter (QObject* o, QEvent* e)
{
    if (o == line && e->type() == QEvent::KeyPress)
    {
        const int k = static_cast<QKeyEvent*> (e)->key();
        if (k == Qt::Key_Escape) { emit panicAsked(); return true; }
        if (k == Qt::Key_Return || k == Qt::Key_Enter) { commit(); return true; }
        if (k == Qt::Key_Tab || k == Qt::Key_Backtab) { line->clearFocus(); return true; }
        if (k == Qt::Key_Up || k == Qt::Key_Down) return true;          // sinon elles changeraient de banque
    }
    if (o == line && (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)) QMetaObject::invokeMethod (this, &TitlePanel::say, Qt::QueuedConnection);
    return QWidget::eventFilter (o, e);
}
void TitlePanel::commit()
{
    const QString t = Title::clean (line->text());
    drafts.remove (slot);
    line->clearFocus();                               // le clavier revient aux clips
    change ([t] (Title& n) { n.text = t; });
    line->setText (now.text);
    say();
}
void TitlePanel::change (const std::function<void (Title&)>& f)
{
    Title next = now;
    f (next);
    const bool same = next == now;
    show (slot, next, seen);
    if (! same) emit changed (next);
}
void TitlePanel::show (int id, const Title& t, bool onScreen)
{
    now = t;
    slot = id;
    seen = onScreen;
    if (const QString want = drafts.value (id, t.text); line->text() != want) line->setText (want);
    if (font->currentFont().family() != t.font) { const QSignalBlocker quiet (font); if (t.fontIsHere()) font->setCurrentFont (QFont (t.font)); else font->setCurrentIndex (-1); }
    beat->setChecked (t.beat);
    for (int i = 0; i < Title::kMoves; ++i) moves[i]->setChecked (i == t.move);
    for (int i = 0; i < Title::kPlaces; ++i) { places[i]->setChecked (i == t.place && t.move != Title::Up); places[i]->setEnabled (t.move != Title::Up); }
    row->show (t.color);
    for (const auto& [slider, v] : { std::pair { size, t.size }, { speed, t.speed } }) { const QSignalBlocker quiet (slider); slider->setValue (v); }
    sizeText->setText (QString ("%1%").arg (t.size));
    speedText->setText (QString ("%1%").arg (t.speed));
    for (QWidget* w : std::initializer_list<QWidget*> { speed, speedText, speedName }) w->setVisible (t.move != Title::Still);
    say();
}
void TitlePanel::say()
{
    const bool waiting = Title::clean (line->text()) != now.text;
    QString t = waiting ? (seen ? tr ("Still on the output: “%1”. Press Enter.").arg (now.text.size() > 14 ? now.text.left (13) + "…" : now.text) : tr ("Press Enter to keep this text"))
              : seen ? tr ("The audience sees this text") : tr ("Not on the output");
    if (! waiting && isTyping()) t += tr (". Enter: back to the clips");
    if (! waiting && ! isTyping() && ! now.fontIsHere()) t = tr ("“%1” is not on this computer").arg (now.font);
    info->setText (t);
    const bool bad = waiting;
    if (info->property ("bad").toBool() != bad || info->styleSheet().isEmpty())
    {
        info->setProperty ("bad", bad);
        T::dress (info, [bad] { return QString ("color: %1; font-size: 13px;").arg (T::css (bad ? T::orangeText : T::soft)); });
    }
    send->setEnabled (waiting);
    if (send->property ("main").toBool() != waiting) { send->setProperty ("main", waiting); T::dress (send, [waiting] { return waiting ? QString ("QPushButton { background: %1; color: %2; }").arg (T::css (T::orange), T::css (T::onOrange)) : QString(); }); }
}
