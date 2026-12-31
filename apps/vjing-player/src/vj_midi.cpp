// Fuzzy VJing Player — la fenetre et le MIDI : apprendre une commande, puis l'executer. Licence : GPLv3.
// Un controleur ne fait que ce que feraient la souris ou le clavier, et n'ouvre jamais de fenetre.
#include "effect_names.h"
#include "midi_dialog.h"
#include "style.h"
#include "views.h"
#include "vj_window.h"

#include <QAction>
#include <QButtonGroup>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

static constexpr int kLong = 400;                     // ms : au-dela, un appui ne vaut que tant qu'on tient

const QList<VjWindow::Command>& VjWindow::commands()
{
    static const QList<Command> all = []
    {
        using C = Command;
        QList<Command> l;
        for (int i = 1; i <= 16; ++i) l << C { QString ("clip%1").arg (i), tr ("Clip %1").arg (i), C::Button };
        l << C { "fader", tr ("Crossfader"), C::Knob } << C { "cutA", tr ("Cut to A"), C::Button } << C { "cutB", tr ("Cut to B"), C::Button }
          << C { "blend", tr ("Blend"), C::List } << C { "strobe", tr ("Strobe"), C::Toggle } << C { "strobeEvery", tr ("Strobe rate"), C::List }
          << C { "tap", tr ("Tap"), C::Button } << C { "panic", tr ("Panic"), C::Toggle }
          << C { "toAuto", tr ("A clip goes to Auto"), C::Button } << C { "toA", tr ("A clip goes to A"), C::Button } << C { "toB", tr ("A clip goes to B"), C::Button }
          << C { "topOff", tr ("Remove the shape over the video"), C::Button }
          << C { "bankBefore", tr ("Previous bank"), C::Button } << C { "bankAfter", tr ("Next bank"), C::Button };
        for (int i = 1; i <= Bank::kMost; ++i) l << C { QString ("bank%1").arg (i), tr ("Bank number %1").arg (i), C::Button };
        l << C { "loop", tr ("Loop or Once"), C::Toggle } << C { "speed", tr ("Speed"), C::Knob } << C { "reverse", tr ("Reverse"), C::Toggle };
        for (const char* layer : { "A", "B" })
        {
            for (int e = 0; e < Engine::kEffects; ++e)
            {
                const QString id = QString ("%1.%2.").arg (layer, kEffectList[e].id), name = kEffectList[e].shown();
                l << C { id + "on", tr ("%1 on %2").arg (name, layer), C::Toggle } << C { id + "amount", tr ("%1 on %2, amount").arg (name, layer), C::Knob } << C { id + "beat", tr ("%1 on %2, Beat").arg (name, layer), C::Toggle };
            }
            l << C { QString (layer) + ".off", tr ("All effects off on %1").arg (layer), C::Button };
        }
        return l;
    }();
    return all;
}
static const VjWindow::Command* commandNamed (const QString& id)
{
    for (const auto& c : VjWindow::commands()) if (c.id == id) return &c;
    return nullptr;
}
QString VjWindow::nameOf (const QString& id) { const auto* c = commandNamed (id); return c ? c->name : id; }

// ------------------------------------------------------------------------------------------------ apprendre
void VjWindow::buildMidi (QVBoxLayout* page)
{
    midiMap.load();
    learnBar = new QWidget;
    learnBar->setObjectName ("card");
    learnBar->setAttribute (Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout (learnBar);
    row->setContentsMargins (14, 0, 0, 0);
    row->setSpacing (8);
    learnText = new QLabel;
    T::dress (learnText, [] { return QString ("color: %1; font-size: 13px; font-weight: 600;").arg (T::css (T::text)); });
    learnText->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget (learnText, 1);
    const auto add = [&] (const QString& text, auto f)
    {
        auto* b = new QPushButton (text);
        b->setObjectName ("small");
        b->setFocusPolicy (Qt::NoFocus);
        connect (b, &QPushButton::clicked, this, f);
        row->addWidget (b);
        return b;
    };
    learnNext = add (tr ("The 15 others on the next keys"), [this] { nextClips(); });
    add (tr ("MIDI settings…"), [this] { midiSettings(); });
    add (tr ("Done"), [this] { setLearning (false); });
    learnBar->hide();
    page->addWidget (learnBar);
    connect (&midiIn, &midi::Input::received, this, &VjWindow::onMidi);
    connect (&midiIn, &midi::Input::lost, this, [this] (const QString& device)
    {
        midiMap.unplugged (device);
        letGo (device);
        if (midiIn.listened().contains (device) && ! midiIn.present().contains (device)) say (tr ("“%1” was unplugged").arg (device), true);
    });
}
void VjWindow::setLearning (bool on)
{
    if (on && locked()) return learnAction->setChecked (false);
    if (on && midiIn.listened().isEmpty())            // rien n'arriverait : d'abord cocher un appareil
    {
        learnAction->setChecked (false);
        midiSettings();
        return say (tr ("Check a MIDI device first, then learn"), true);
    }
    learning = on;
    pickedId.clear();
    nextFrom = -1;
    if (on && overlay == nullptr)
    {
        overlay = new LearnOverlay (*this, centralWidget());
        overlay->elsewhere = [this] (QPoint at)       // changer de couche montre les effets de l'autre
        {
            for (int l = 0; l < 2; ++l)
                if (const QWidget* b = fxLayer->button (l); QRect (b->mapTo (centralWidget(), QPoint()), b->size()).contains (at)) { showEffectsOf (l); overlay->update(); }
            for (int p = 0; p < 2; ++p)
                if (const QWidget* b = fxPage->button (p); QRect (b->mapTo (centralWidget(), QPoint()), b->size()).contains (at)) { showPage (p); overlay->update(); }
        };
        centralWidget()->installEventFilter (this);
    }
    showLearning();
}
void VjWindow::showLearning()
{
    learnAction->setChecked (learning);
    footer->setVisible (! learning);                  // l'un ou l'autre : la petite fenetre n'a pas la place des deux
    learnBar->setVisible (learning);
    if (overlay == nullptr) return;
    overlay->setVisible (learning);
    if (! learning) return;
    placeOverlay();
    learnNext->setVisible (nextFrom >= 0);
    if (! pickedId.isEmpty())
    {
        const auto* c = commandNamed (pickedId);
        learnText->setText (c->kind == Command::Knob ? tr ("“%1”: now turn a knob or move a slider of your controller").arg (c->name) : tr ("“%1”: now press a key or a button of your controller").arg (c->name));
    }
    else if (nextFrom < 0) learnText->setText (tr ("MIDI learn: click a control of the app, then touch your controller"));
}
void VjWindow::placeOverlay()                         // tout, sauf la barre de l'apprentissage et ce qui est dessous
{
    centralWidget()->layout()->activate();
    overlay->setGeometry (0, 0, centralWidget()->width(), learnBar->mapTo (centralWidget(), QPoint()).y() - 4);
    overlay->raise();
    overlay->update();
}
void VjWindow::pick (const QString& id)
{
    if (! learning || commandNamed (id) == nullptr) return;
    pickedId = pickedId == id ? QString() : id;       // un second clic annule
    nextFrom = -1;
    showLearning();
}
void VjWindow::nextClips()
{
    if (nextFrom < 0) return;
    const QString key = midiMap.keyOf ("clip1");
    midiMap.forgetClips (key.section ('|', 0, -4));
    midiMap.notes = true;
    midiMap.first = nextFrom;
    midiMap.save();
    if (midiDialog != nullptr) midiDialog->listLearned();
    const QString text = tr ("The 16 clips are on the keys %1 to %2").arg (midi::nameOfNote (nextFrom), midi::nameOfNote (nextFrom + 15));
    nextFrom = -1;
    showLearning();
    learnText->setText (text);
}
void VjWindow::midiSettings()
{
    if (locked()) return;
    if (midiDialog == nullptr) midiDialog = new MidiDialog (*this);
    midiDialog->listDevices();
    midiDialog->listLearned();
    midiDialog->show();                               // pas modale : on peut continuer a jouer
    midiDialog->raise();
    midiDialog->activateWindow();
}
QList<std::pair<QRect, QString>> VjWindow::learnTargets (const QWidget* in) const
{
    QList<std::pair<QRect, QString>> l;
    const QWidget* page = centralWidget();
    const auto place = [&] (const QWidget* w, QRect r, const QString& id) { l << std::pair (QRect (in->mapFrom (page, w->mapTo (page, r.topLeft())), r.size()), id); };
    const auto whole = [&] (const QWidget* w, const QString& id) { if (w->isVisible()) place (w, w->rect(), id); };
    for (int i = 0; i < Bank::kSlots; ++i) place (pads, pads->rectOf (i), QString ("clip%1").arg (i + 1));
    whole (fader, "fader");
    whole (cutA, "cutA");
    whole (cutB, "cutB");
    whole (blend, "blend");
    whole (strobe, "strobe");
    whole (strobeEvery, "strobeEvery");
    whole (tap, "tap");
    whole (panic, "panic");
    whole (topButton, "topOff");
    const char* const to[3] { "toAuto", "toA", "toB" };
    for (int i = 0; i < 3; ++i) whole (targets->button (i), to[i]);
    for (int b = 0; b < tabs->count(); ++b)
        if (const QRect r = tabs->tabRect (b).adjusted (0, 0, -6, 0) & tabs->rect(); r.width() > 20) place (tabs, r, QString ("bank%1").arg (b + 1));
    whole (loop, "loop");
    whole (once, "loop");
    whole (speed, "speed");
    whole (reverse, "reverse");
    const QString layer = fxLayer->checkedId() == 0 ? "A." : "B.";
    whole (allOff, layer + "off");
    for (int e = 0; e < kRows; ++e)
    {
        const QString one = layer + kEffectList[fxShown * kRows + e].id;
        whole (rows[e].on, one + ".on");
        whole (rows[e].amount, one + ".amount");
        whole (rows[e].beat, one + ".beat");
    }
    return l;
}

// ------------------------------------------------------------------------------------------------ jouer
void VjWindow::onMidi (const midi::Message& m)
{
    if (! midiIn.listened().contains (m.device)) return;             // decoche a l'instant
    const auto* wanted = learning ? commandNamed (pickedId) : nullptr;
    if (wanted == nullptr)
    {
        const QString id = midiMap.commandOf (m);
        if (midiDialog != nullptr && midiDialog->isVisible()) midiDialog->heard (m, id);
        if (! id.isEmpty()) act (id, m);
        return;
    }
    if (m.isKnob() ? m.value == 0 : ! m.down) return;                // le relachement de la touche d'avant
    if (wanted->kind == Command::Knob && ! m.isKnob()) return learnText->setText (tr ("“%1” needs a knob or a slider, not a key").arg (wanted->name));
    midiMap.learn (m, pickedId);
    midiMap.edge (m);                                                // cet appui-ci ne compte pas
    midiMap.save();
    nextFrom = pickedId == "clip1" && m.kind == midi::Message::Note && m.number <= 112 ? m.number : -1;
    const QString text = tr ("“%1”: %2. Click another control, or Done.").arg (wanted->name, midi::nameOfKey (m.key()));
    pickedId.clear();
    showLearning();
    learnText->setText (text);
    if (midiDialog != nullptr) midiDialog->listLearned();
}
void VjWindow::act (const QString& id, const midi::Message& m)
{
    const auto* c = commandNamed (id);
    if (c == nullptr) return;
    if (c->kind == Command::Knob)
    {
        if (! m.isKnob()) return;
        const double now = valueOf (id);
        if (midiMap.take (m, now)) setValueOf (id, m.value);
        else say (tr ("%1: turn it to %2% to take over (now at %3%)").arg (c->name).arg (qRound (now * 100)).arg (qRound (m.value * 100)));
        return;
    }
    if (c->kind == Command::List && m.isKnob()) return setValueOf (id, m.value);
    const int edge = midiMap.edge (m);
    if (edge < 0) release (id);
    else if (edge > 0) trigger (id, m.device, m.kind != midi::Message::Program);         // « Program » n'a pas de relachement
}
void VjWindow::trigger (const QString& id, const QString& device, bool holds)
{
    const auto* c = commandNamed (id);
    if (c == nullptr) return;
    if (c->kind == Command::Toggle)
    {
        const bool before = isOn (id);
        if (holds) { Held h { before, {}, device }; h.since.start(); held[id] = h; }
        return setOn (id, ! before);
    }
    if (c->kind == Command::List)
    {
        QComboBox* box = id == "blend" ? blend : strobeEvery;
        return box->setCurrentIndex ((box->currentIndex() + 1) % box->count());
    }
    if (id.startsWith ("clip")) return press (id.mid (4).toInt() - 1);
    if (id == "bankBefore") return showBank (bank.current() - 1);
    if (id == "bankAfter") return showBank (bank.current() + 1);
    if (id.startsWith ("bank")) return showBank (id.mid (4).toInt() - 1);
    if (id == "cutA") return setFade (0);
    if (id == "cutB") return setFade (100);
    if (id == "tap") return tapTempo();
    if (id == "topOff") return topOff();
    if (id.startsWith ("to")) return targets->button (id == "toAuto" ? 0 : id == "toA" ? 1 : 2)->setChecked (true);
    if (id.endsWith (".off")) return effectsOff (id[0] == 'A' ? 0 : 1);
}
void VjWindow::letGo (const QString& device) { for (const QString& id : held.keys()) if (held[id].device == device) release (id); }
void VjWindow::release (const QString& id)
{
    const auto it = held.constFind (id);
    if (it == held.constEnd()) return;
    const Held h = *it;
    held.erase (it);
    if (h.since.elapsed() >= kLong) setOn (id, h.before);
}

// « A.vhs.on » : la couche, l'effet
static bool effectOf (const QString& id, int& layer, int& effect)
{
    if (id.count ('.') != 2) return false;
    layer = id[0] == 'A' ? 0 : 1;
    const QString name = id.section ('.', 1, 1);
    for (effect = 0; effect < Engine::kEffects; ++effect) if (name == kEffectList[effect].id) return true;
    return false;
}
bool VjWindow::isOn (const QString& id) const
{
    if (int l, e; effectOf (id, l, e)) return id.endsWith (".on") ? effects[l][e].on : effects[l][e].beat;
    if (id == "strobe") return strobe->isChecked();
    if (id == "panic") return panic->isChecked();
    if (id == "loop") return bank.at (selected).loop;
    return id == "reverse" && bank.at (selected).reverse;
}
void VjWindow::setOn (const QString& id, bool on)
{
    if (int l, e; effectOf (id, l, e))
    {
        (id.endsWith (".on") ? effects[l][e].on : effects[l][e].beat) = on;
        engine.setEffect (l, (Engine::Effect) e, effects[l][e]);
        if (fxLayer->checkedId() == l) showEffectsOf (l);
        return touch();
    }
    if (id == "strobe") return setStrobe (on);
    if (id == "panic") return setPanic (on);
    const Slot& s = bank.at (selected);
    if (s.state == Slot::Empty || s.shape) return;
    if (id == "loop") { bank.setLoop (selected, on); return sendOptions(); }
    if (id != "reverse") return;
    if (! s.clip || ! s.clip->reversible()) return say (tr ("Reverse needs a copy optimized for live: right-click the clip, Optimize for live"), true);
    setReverse (on);
}
double VjWindow::valueOf (const QString& id) const
{
    if (int l, e; effectOf (id, l, e)) return effects[l][e].amount;
    if (id == "fader") return fader->value() / 100.0;
    const int v = speed->value();                     // 25 a 200 %, et 100 au milieu
    return v <= 100 ? (v - 25) / 150.0 : 0.5 + (v - 100) / 200.0;
}
void VjWindow::setValueOf (const QString& id, double v)
{
    if (int l, e; effectOf (id, l, e))
    {
        effects[l][e].amount = v;
        engine.setEffect (l, (Engine::Effect) e, effects[l][e]);
        if (fxLayer->checkedId() == l) showEffectsOf (l);
        return touch();
    }
    if (id == "fader") return setFade (qRound (v * 100));
    if (id == "blend" || id == "strobeEvery")
    {
        QComboBox* box = id == "blend" ? blend : strobeEvery;
        return box->setCurrentIndex (qRound (v * (box->count() - 1)));
    }
    if (id == "speed" && bank.at (selected).state != Slot::Empty && ! bank.at (selected).shape) speed->setValue (qRound (v <= 0.5 ? 25 + v * 150 : 100 + (v - 0.5) * 200));
}
