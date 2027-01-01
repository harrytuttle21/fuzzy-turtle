// Fuzzy VJing Player — voir title_panel.h. Licence : GPLv3.
#include "title_panel.h"
#include "style.h"

#include <QEvent>
#include <QFontComboBox>
#include <QGridLayout>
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
    auto* all = new QVBoxLayout (this);
    all->setContentsMargins (0, 0, 0, 0);
    QVBoxLayout* cols[2];
    for (int i = 0; i < 2; ++i)
    {
        all->addWidget (pages[i] = new QWidget);
        cols[i] = new QVBoxLayout (pages[i]);
        cols[i]->setContentsMargins (0, 0, 0, 0);
        cols[i]->setSpacing (6);
    }
    const auto line2 = [] (QVBoxLayout* col, QWidget* a, QWidget* b, int wide = 1)
    {
        auto* l = new QHBoxLayout;
        l->setSpacing (8);
        l->addWidget (a, 1);
        l->addWidget (b, wide);
        col->addLayout (l);
    };
    const auto slider = [] (QVBoxLayout* col, const QString& name, int from, int to, QLabel*& left, QLabel*& text)
    {
        auto* r = new QHBoxLayout;
        r->setSpacing (10);
        left = new QLabel (name);
        left->setFixedWidth (64);
        auto* s = new QSlider (Qt::Horizontal);
        s->setRange (from, to);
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

    // Text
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
    line2 (cols[0], line, send, 0);
    info = new QLabel;
    info->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    cols[0]->addWidget (info);
    over = new OverRow ([this] (Over o) { change ([o] (Title& t) { t.on = o; }); });
    cols[0]->addWidget (over);
    line2 (cols[0], segments (tr ("Writing"), { tr ("Horizontal"), tr ("Vertical") }, writings, [this] (int i) { change ([i] (Title& t) { t.stacked = i == 1; }); }),
           segments (tr ("Movement"), { tr ("Still"), tr ("Sideways"), tr ("Up") }, moves, [this] (int i) { change ([i] (Title& t) { t.move = (Title::Move) i; }); }));
    line2 (cols[0], segments (tr ("Place, left to right"), { tr ("Left"), tr ("Center"), tr ("Right") }, sides, [this] (int i) { change ([i] (Title& t) { t.side = (Title::Side) i; }); }),
           segments (tr ("Place, top to bottom"), { tr ("Top"), tr ("Middle"), tr ("Bottom") }, places, [this] (int i) { change ([i] (Title& t) { t.place = (Title::Place) i; }); }));
    QLabel* name = nullptr;
    angle = slider (cols[0], tr ("Angle"), -180, 180, name, angleText);
    speed = slider (cols[0], tr ("Speed"), 5, 100, speedName, speedText);
    connect (angle, &QSlider::valueChanged, this, [this] (int v)
    {
        const int near = qRound (v / 45.0) * 45;      // droit, en biais, debout : faciles a trouver
        change ([v = std::abs (v - near) < 4 ? near : v] (Title& t) { t.angle = v; });
    });
    connect (speed, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Title& t) { t.speed = v; }); });

    // Look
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
    line2 (cols[1], font, beat, 0);
    auto* grid = new QGridLayout;
    grid->setSpacing (6);
    const QString names[Title::kStyles] { tr ("None"), tr ("Outline"), tr ("Shadow"), tr ("Neon"), tr ("Wave"), tr ("Glitch"), tr ("Typewriter") };
    const QString tips[Title::kStyles] { tr ("No text effect"), tr ("Only the edge of the letters"), tr ("A dark shadow: to read it on a busy video"), tr ("A glow in the chosen color"), tr ("The letters move like water, with the tempo"),
                                         tr ("Shifted colors, and jumps with the tempo. It never flashes"), tr ("It writes itself, stays 6 seconds, and starts again") };
    for (int i = 0; i < Title::kStyles; ++i)
    {
        auto* b = button (names[i]);
        b->setObjectName ("tiny");
        b->setToolTip (tips[i]);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect (b, &QPushButton::clicked, this, [this, i] { change ([i] (Title& t) { t.style = (Title::Style) i; }); });
        grid->addWidget (styles[i] = b, i / 4, i % 4);
    }
    cols[1]->addLayout (grid);
    row = new ColorRow;
    connect (row, &ColorRow::picked, this, [this] (const QColor& c) { change ([c] (Title& t) { t.color = c; }); });
    cols[1]->addWidget (row);
    amount = slider (cols[1], tr ("Strength"), 0, 100, amountName, amountText);
    connect (amount, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Title& t) { t.amount = v; }); });
    size = slider (cols[1], tr ("Size"), 5, 100, name, sizeText);
    connect (size, &QSlider::valueChanged, this, [this] (int v) { change ([v] (Title& t) { t.size = v; }); });
    for (QVBoxLayout* c : cols) c->addStretch (1);
    setPage (false);
    setLive (false);
}
void TitlePanel::setPage (bool look)
{
    if (look) line->clearFocus();
    pages[0]->setVisible (! look);
    pages[1]->setVisible (look);
}
void TitlePanel::setLive (bool on)
{
    line->setFixedHeight (on ? 42 : 40);
    font->setFixedHeight (on ? 40 : 34);
    row->setLive (on);
    for (QSlider* s : { size, speed, angle, amount }) s->setMinimumHeight (on ? 30 : 26);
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
    if (font->currentIndex() < 0 && t.fontIsHere()) { const QSignalBlocker quiet (font); font->setCurrentIndex (font->findText (t.font)); }      // apres une police absente, la meme qu'avant
    beat->setChecked (t.beat);
    for (int i = 0; i < Title::kMoves; ++i) moves[i]->setChecked (i == t.move);
    for (int i = 0; i < Title::kPlaces; ++i) { places[i]->setChecked (i == t.place && t.move != Title::Up); places[i]->setEnabled (t.move != Title::Up); }
    for (int i = 0; i < Title::kSides; ++i) { sides[i]->setChecked (i == t.side && t.move != Title::Sideways); sides[i]->setEnabled (t.move != Title::Sideways); }
    for (int i = 0; i < 2; ++i) writings[i]->setChecked (i == (int) t.stacked);
    over->show (t.on);
    row->show (t.color);
    for (const auto& [slider, v] : { std::pair { size, t.size }, { speed, t.speed }, { angle, t.angle }, { amount, t.amount } }) { const QSignalBlocker quiet (slider); slider->setValue (v); }
    sizeText->setText (QString ("%1%").arg (t.size));
    for (int i = 0; i < Title::kStyles; ++i) styles[i]->setChecked (i == t.style);
    const QString what[Title::kStyles] { {}, tr ("Width"), tr ("Distance"), tr ("Glow"), tr ("Height"), tr ("Strength"), tr ("Speed") };
    amountName->setText (what[t.style]);
    amount->setAccessibleName (what[t.style]);
    amountText->setText (QString ("%1%").arg (t.amount));
    for (QWidget* w : std::initializer_list<QWidget*> { amount, amountText, amountName }) w->setVisible (t.style != Title::Plain);
    angleText->setText (QString::number (t.angle) + QString::fromUtf8 ("°"));
    speedText->setText (QString ("%1%").arg (t.speed));
    for (QWidget* w : std::initializer_list<QWidget*> { speed, speedText, speedName }) w->setVisible (t.move != Title::Still);
    say();
}
void TitlePanel::say()
{
    const bool waiting = Title::clean (line->text()) != now.text;
    QString t = waiting ? (seen ? tr ("Still on the output: “%1”. Press Enter.").arg (now.text.size() > 14 ? now.text.left (13) + "…" : now.text) : tr ("Press Enter to keep this text"))
              : seen ? (now.on == Over::Front ? tr ("The audience sees this text") : now.on == Over::A ? tr ("On the video of A, with its effects") : tr ("On the video of B, with its effects")) : tr ("Not on the output");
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
