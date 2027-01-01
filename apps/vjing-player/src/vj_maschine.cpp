// Fuzzy VJing Player — la fenetre et la Maschine : pads, boutons, encodeurs, lumieres, ecrans. Licence : GPLv3.
// Disposition validee sur la maquette (ecran 5). Comme le MIDI, elle n'ouvre jamais de fenetre ; et elle n'allume ni n'eteint jamais la sortie.
#include "effect_names.h"
#include "vj_window.h"

#include <QAction>
#include <QButtonGroup>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QIODevice>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QTimer>
#include <cmath>

namespace fc = fuzzy::control;
using Shade = fc::Shade;

static const QString kDevice = "Maschine";
static constexpr int kBlueHue = 9, kPinkHue = 14, kOrangeHue = 2, kRedHue = 1, kYellowHue = 5;
static constexpr fc::Rgb kBlue { 92, 176, 255 }, kPink { 255, 140, 196 }, kOrange { 255, 102, 0 }, kDark { 34, 34, 42 }, kSoft { 170, 170, 178 }, kLine { 60, 60, 70 }, kRed { 194, 38, 38 }, kYellow { 255, 210, 63 };

// ------------------------------------------------------------------------------------------------ connecter
void VjWindow::buildMaschine (QMenu* m)
{
    QAction* model[2];
    for (const auto k : { Maschine::Mk3, Maschine::Plus })
    {
        model[k] = m->addAction (tr ("Connect the %1").arg (Maschine::nameOf (k)));
        model[k]->setCheckable (true);
        connect (model[k], &QAction::triggered, this, [this, k] { connectMaschine (k); });
    }
    m->addSeparator();
    auto* back = m->addAction (tr ("Give it back"));
    connect (back, &QAction::triggered, this, [this] { maschine.giveBack(); });
    connect (&maschine, &Maschine::pad, this, &VjWindow::onPad);
    connect (&maschine, &Maschine::button, this, &VjWindow::onButton);
    connect (&maschine, &Maschine::knob, this, &VjWindow::onKnob);
    connect (&maschine, &Maschine::jog, this, &VjWindow::onJog);
    const auto follow = [this, first = model[0], second = model[1], back] (const QString& problem)
    {
        const auto s = maschine.state();
        const QString name = Maschine::nameOf (maschine.model());
        for (auto* a : { first, second }) a->setChecked (s != Maschine::Off && a == (maschine.model() == Maschine::Mk3 ? first : second));
        back->setEnabled (s != Maschine::Off);
        maschineText->setText (s == Maschine::Waiting ? tr ("%1 unplugged").arg (name) : name);
        maschineText->setVisible (s == Maschine::On || s == Maschine::Waiting);
        if (s != Maschine::On) { letGo (kDevice); pressed.clear(); shiftDown = selectDown = tempoDown = false; }
        drawnMaschine.clear();
        if (! problem.isEmpty()) say (problem, true);
        else if (s == Maschine::Connecting) say (tr ("Connecting the %1…").arg (name));
        else if (s == Maschine::On) say (tr ("%1 connected").arg (name));
        else if (s == Maschine::Waiting) say (tr ("%1 unplugged: it comes back by itself when you plug it in").arg (name), true);
        else say (tr ("%1 given back").arg (name));
        showMaschine();
    };
    connect (&maschine, &Maschine::changed, this, follow);
    back->setEnabled (false);
    auto* tick = new QTimer (this);
    connect (tick, &QTimer::timeout, this, &VjWindow::showMaschine);
    tick->start (50);
}
void VjWindow::connectMaschine (Maschine::Model m) { maschine.connectTo (m); }

// ------------------------------------------------------------------------------------------------ jouer
void VjWindow::onPad (int pad, bool down)
{
    if (! down || pad < 1 || pad > 16) return;
    if (selectDown) select (pad - 1);
    else press (pad - 1);
    showMaschine();
}
void VjWindow::onButton (const QString& name, bool down)
{
    if (name == "shift") { shiftDown = down; return showMaschine(); }
    if (name == "select") { selectDown = down; return showMaschine(); }
    if (name == "tempo") { tempoDown = down; return showMaschine(); }
    if (! down)
    {
        if (const QString id = pressed.take (name); ! id.isEmpty()) release (id);
        return showMaschine();
    }
    const int layer = fxLayer->checkedId();
    QString id;
    if (name.startsWith ("screen_"))
    {
        const int n = name.mid (7).toInt();
        if (n >= 1 && n <= kRows) id = QString (layer == 0 ? "A.%1.%2" : "B.%1.%2").arg (kEffectList[fxShown * kRows + n - 1].id, shiftDown ? "beat" : "on");
        else if (n == 7) showEffectsOf (1 - layer);
        else if (n == 8) id = fader->value() < 50 ? "cutB" : "cutA";
    }
    else if (name.startsWith ("group_") && name.size() == 7)
    {
        const int b = name[6].toLatin1() - 'a' + (shiftDown ? 8 : 0);
        if (b < bank.count()) id = QString ("bank%1").arg (b + 1);
        else say (tr ("There is no bank number %1 yet").arg (b + 1));
    }
    else if (name == "play" && ! shiftDown) { if (selected >= 0 && bank.at (selected).state != Slot::Empty) press (selected); }
    else if (name == "nav_click") { if (selected >= 0) press (selected); }
    else if (name == "plug_in") showPage (1 - fxShown);              // effets 1 a 6, ou 7 a 12
    else if (name == "mute" && shiftDown) topOff();                // ce qui est par-dessus la video
    else if (name == "mute") id = layer == 0 ? "A.off" : "B.off";
    else
    {
        static const QHash<QString, QString> fixed { { "stop", "panic" }, { "note_repeat", "strobe" }, { "tap", "tap" }, { "restart", "loop" }, { "play", "reverse" },
            { "nav_prev", "bankBefore" }, { "nav_next", "bankAfter" }, { "nav_left", "toA" }, { "nav_right", "toB" }, { "nav_up", "toAuto" } };
        id = fixed.value (name);
        if ((id == "loop" || id == "reverse") && selected < 0) id.clear();
    }
    if (! id.isEmpty())
    {
        pressed[name] = id;
        trigger (id, kDevice, true);
    }
    showMaschine();
}
void VjWindow::onKnob (int n, int delta)
{
    if (n < 1 || n > 8) return;
    const QString id = n <= kRows ? QString (fxLayer->checkedId() == 0 ? "A.%1.amount" : "B.%1.amount").arg (kEffectList[fxShown * kRows + n - 1].id) : n == 7 ? "speed" : "fader";
    if (n == 7 && (selected < 0 || bank.at (selected).state == Slot::Empty || bank.at (selected).shape)) return;
    double& v = fine[n - 1];
    const double now = valueOf (id);
    if (std::abs (v - now) > 0.03) v = now;           // change ailleurs : on repart de ce qu'on voit
    v = std::clamp (v + delta / 1000.0, 0.0, 1.0);    // un tour complet : de 0 a 100 %
    setValueOf (id, v);
}
void VjWindow::onJog (int delta)
{
    if (tempoDown && clockShown == 2) return say (tr ("The tempo follows the clock: turn “%1” off to change it").arg (clockButton->text()));
    if (tempoDown) return tempo->setValue (std::round (tempo->value()) + delta);
    int at = selected;
    for (int k = 0; k < Bank::kSlots; ++k)            // la place suivante qui a un clip
    {
        at = (at + (delta > 0 ? 1 : -1) + Bank::kSlots) % Bank::kSlots;
        if (bank.at (at).state == Slot::Empty) continue;
        select (at);
        break;
    }
    showMaschine();
}

// ------------------------------------------------------------------------------------------------ les lumieres
Maschine::Lights VjWindow::maschineLights() const
{
    Maschine::Lights l;
    const int a = bank.find (playingId[0]), b = bank.find (playingId[1]), layer = fxLayer->checkedId();
    for (int i = 0; i < Bank::kSlots; ++i)
    {
        const auto state = bank.at (i).state;
        auto& p = l.pads[(size_t) i];
        if (i == topSlot() || i == topSlot (1)) p = { kYellowHue, Shade::Bright };
        else if (i == a || i == b) p = { i == a ? kBlueHue : kPinkHue, i == a && i == b ? Shade::Pale : Shade::Bright };
        else if (state == Slot::Missing || state == Slot::Bad) p = { kRedHue, Shade::Dim };
        else if (bank.at (i).own()) p = { kYellowHue, Shade::Dim };
        else if (state != Slot::Empty) p = { fc::kWhiteHue, i == selected ? Shade::Bright : Shade::Dim };
    }
    for (int g = 0; g < 8; ++g)
    {
        const int n = g + (shiftDown ? 8 : 0);
        l.groups[(size_t) g] = { kOrangeHue, n == bank.current() ? Shade::Bright : n < bank.count() ? Shade::Dim : Shade::Off };
    }
    const auto lit = [&] (const char* name, bool on, bool usable = true) { l.buttons[name] = on ? Shade::Bright : usable ? Shade::Dim : Shade::Off; };
    static const char* const screens[8] { "screen_1", "screen_2", "screen_3", "screen_4", "screen_5", "screen_6", "screen_7", "screen_8" };
    for (int e = 0; e < kRows; ++e) lit (screens[e], shiftDown ? effects[layer][fxShown * kRows + e].beat : effects[layer][fxShown * kRows + e].on);
    lit (screens[6], true);
    lit (screens[7], false);
    const bool some = selected >= 0 && bank.at (selected).file();
    lit ("stop", panic->isChecked());
    lit ("note_repeat", strobe->isChecked());
    lit ("tap", litBeat);
    lit ("tempo", tempoDown);
    lit ("select", selectDown);
    lit ("shift", shiftDown);
    lit ("mute", false);
    lit ("plug_in", fxShown == 1);
    lit ("restart", some && bank.at (selected).loop, some);
    lit ("play", some && bank.at (selected).reverse, some);
    lit ("nav_prev", false, bank.current() > 0);
    lit ("nav_next", false, bank.current() + 1 < bank.count());
    return l;
}

// ------------------------------------------------------------------------------------------------ les ecrans
// Sa police n'a que l'ASCII : les accents tombent, le reste devient « ? »
static std::string plain (const QString& s, int most)
{
    std::string out;
    for (const QChar c : s.normalized (QString::NormalizationForm_KD))
    {
        if (c.isMark()) continue;
        out += c.unicode() >= 32 && c.unicode() < 127 ? c.toLatin1() : '?';
        if ((int) out.size() == most) break;
    }
    return out;
}
static void centered (fc::Canvas& c, int x, int w, int y, const std::string& t, fc::Rgb ink, int scale = 1) { c.text (x + (w - fc::Canvas::textWidth (t, scale)) / 2, y, t, ink, scale); }
const std::vector<fc::Rgb>& VjWindow::thumb (const QImage& i, int w, int h)
{
    const qint64 key = i.cacheKey() * 4 + (w > 120);
    if (const auto it = thumbs.constFind (key); it != thumbs.constEnd()) return *it;
    if (thumbs.size() > 200) thumbs.clear();
    std::vector<fc::Rgb> p ((size_t) (w * h));
    if (! i.isNull())                                 // remplit la case, et coupe ce qui depasse
    {
        const QImage s = i.scaled (w, h, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).convertToFormat (QImage::Format_RGB32);
        const int dx = (s.width() - w) / 2, dy = (s.height() - h) / 2;
        for (int y = 0; y < h; ++y)
        {
            const auto* line = reinterpret_cast<const QRgb*> (s.constScanLine (y + dy)) + dx;
            for (int x = 0; x < w; ++x) p[(size_t) (y * w + x)] = { (uint8_t) qRed (line[x]), (uint8_t) qGreen (line[x]), (uint8_t) qBlue (line[x]) };
        }
    }
    return *thumbs.insert (key, std::move (p));
}
void VjWindow::drawMaschine (fc::Canvas& left, fc::Canvas& right)
{
    fc::Canvas* both[2] { &left, &right };
    const int layer = fxLayer->checkedId();
    const fc::Rgb mine = layer == 0 ? kBlue : kPink;
    const auto column = [] (int k) { return 3 + k * 120; };
    left.fill (fc::kBlack);
    right.fill (fc::kBlack);

    // En haut : ce que fait chaque bouton ; en bas : ce que regle chaque encodeur
    const auto key = [&] (int k, const std::string& t, fc::Rgb back, fc::Rgb ink) { both[k / 4]->fillRect (column (k % 4), 3, 114, 22, back); centered (*both[k / 4], column (k % 4), 114, 6, t, ink); };
    const auto knob = [&] (int k, const std::string& name, const std::string& value, double part, bool on)
    {
        fc::Canvas& c = *both[k / 4];
        const int x = column (k % 4);
        c.text (x, 234, name, on ? fc::kWhite : kSoft);
        c.text (x + 114 - fc::Canvas::textWidth (value), 234, value, on ? fc::kWhite : kSoft);
        c.fillRect (x, 254, 114, 8, kLine);
        c.fillRect (x, 254, (int) std::lround (114 * part), 8, on ? kOrange : kSoft);
    };
    for (int e = 0; e < kRows; ++e)
    {
        const auto& f = effects[layer][fxShown * kRows + e];
        const EffectName& n = kEffectList[fxShown * kRows + e];
        const bool on = shiftDown ? f.beat : f.on;
        key (e, shiftDown ? std::string (n.brief) + " BEAT" : n.maschine, on ? kOrange : kDark, on ? fc::kBlack : kSoft);
        knob (e, n.maschine, std::to_string ((int) std::lround (f.amount * 100)) + (f.beat ? "%*" : "%"), f.amount, f.on);
    }
    const bool toB = fader->value() < 50, some = selected >= 0 && bank.at (selected).file();
    key (6, layer == 0 ? "LAYER A" : "LAYER B", mine, fc::kBlack);
    key (7, toB ? "CUT TO B" : "CUT TO A", kDark, toB ? kPink : kBlue);
    knob (6, "SPEED", some ? std::to_string (bank.at (selected).speed) + "%" : "-", some ? valueOf ("speed") : 0, some);
    knob (7, "FADER", std::to_string (fader->value()) + "%", fader->value() / 100.0, true);

    // A gauche : les 16 places, comme les pads
    const int a = bank.find (playingId[0]), b = bank.find (playingId[1]);
    for (int i = 0; i < Bank::kSlots; ++i)
    {
        const Slot& s = bank.at (i);
        const int x = column (i % 4), y = 32 + (3 - i / 4) * 50, w = 114, h = 46;
        const std::string number = std::to_string (i + 1);
        if (s.state == Slot::Empty) { left.fillRect (x, y, w, h, { 16, 16, 20 }); left.text (x + 6, y + h - 20, number, kSoft); }
        else
        {
            left.image (x, y, w, h, thumb (s.picture, w, h).data());
            const bool lost = s.state == Slot::Missing || s.state == Slot::Bad;
            left.fillRect (x, y + h - 21, w, 21, lost ? kRed : fc::kBlack);
            left.text (x + 5, y + h - 20, number + " " + plain (s.name, 13 - (int) number.size() - 1), fc::kWhite);
        }
        const bool top = i == topSlot() || i == topSlot (1);
        if (i != a && i != b && i != selected && ! top) continue;
        const fc::Rgb ink = top ? kYellow : i == a ? kBlue : i == b ? kPink : fc::kWhite;
        left.frameRect (x, y, w, h, ink, 3);
        if (i != a && i != b && ! top) continue;
        const std::string on = top ? bank.at (i).overMark() : i == a && i == b ? "AB" : i == a ? "A" : "B";
        const int wide = fc::Canvas::textWidth (on) + 8;
        left.fillRect (x + w - wide, y, wide, 18, ink);
        left.text (x + w - wide + 4, y + 1, on, fc::kBlack);
    }

    // A droite : ce qui joue
    for (int l = 0; l < 2; ++l)
    {
        const int x = l == 0 ? 6 : 312, w = 162, h = 91;
        if (playingId[l] != 0) right.image (x, 34, w, h, thumb (playingPicture[l], w, h).data());
        right.frameRect (x, 34, w, h, l == 0 ? kBlue : kPink, 3);
        right.text (x, 130, l == 0 ? "A" : "B", l == 0 ? kBlue : kPink);
        right.text (x + 16, 130, playingId[l] != 0 ? plain (shownName[l], 18) : "-", fc::kWhite);
    }
    const double bpm = tempo->value();
    centered (right, 174, 132, 34, QString::number (bpm, 'f', std::abs (bpm - std::round (bpm)) < 0.05 ? 0 : 1).toStdString(), fc::kWhite, 2);
    centered (right, 174, 132, 66, clockShown == 2 ? onLink() ? "BPM, LINK" : "BPM, CLOCK" : clockShown == 1 ? onLink() ? "BPM, NO LINK" : "BPM, NO CLOCK" : "BPM", clockShown == 1 ? kRed : kSoft);
    right.fillRect (180, 86, 120, 20, strobe->isChecked() ? kOrange : kDark);
    centered (right, 180, 120, 88, "STROBE", strobe->isChecked() ? fc::kBlack : kSoft);
    centered (right, 174, 132, 109, plain (bank.nameOf (bank.current()), 16), fc::kWhite);

    std::string info;
    const bool black = panic->isChecked();
    if (black) info = QSettings().value ("output/panicPicture").toString().isEmpty() ? "PANIC: THE OUTPUT IS BLACK" : "PANIC: YOUR PICTURE IS SHOWN";
    else if (selectDown) info = "PRESS A PAD TO CHOOSE A CLIP";
    else if (tempoDown) info = "TURN THE BIG WHEEL TO CHANGE THE TEMPO";
    else if (selected >= 0 && bank.at (selected).own()) info = plain (bank.at (selected).name, 26) + (selected == topSlot() || selected == topSlot (1) ? ", over the video" : bank.at (selected).shape ? ", a shape: press to show it" : ", a text: press to show it");
    else if (selected >= 0 && bank.at (selected).camera) info = plain (bank.at (selected).name, 26) + (bank.at (selected).state == Slot::Ready ? ", camera" : ", not connected");
    else if (! some) info = selected < 0 ? "NO CLIP CHOSEN" : "EMPTY PLACE " + std::to_string (selected + 1);
    else
    {
        const Slot& s = bank.at (selected);
        const int to = targets->checkedId();
        info = plain (s.name, 26) + (s.loop ? ", loop" : ", once") + (s.reverse ? ", reverse" : "") + (to == ToA ? ", to A" : to == ToB ? ", to B" : ", to Auto");
    }
    right.fillRect (6, 154, 468, 24, black ? kRed : kDark);
    right.text (12, 158, info, fc::kWhite);
    right.text (6, 194, "A", kBlue);
    right.fillRect (20, 190, 440, 24, kLine);
    right.fillRect (20 + (int) std::lround (fader->value() * 4.28), 190, 12, 24, kOrange);
    right.text (466, 194, "B", kPink);
}
void VjWindow::showMaschine()
{
    if (maschine.state() != Maschine::On) return;
    maschine.show (maschineLights());
    QByteArray now;                                   // tout ce que les ecrans montrent : redessines seulement si quelque chose change
    QDataStream d (&now, QIODevice::WriteOnly);
    const int layer = fxLayer->checkedId();
    d << layer << topId[0] << topId[1] << fxShown << clockShown << shiftDown << selectDown << tempoDown << selected << fader->value() << tempo->value() << strobe->isChecked() << panic->isChecked() << targets->checkedId()
      << bank.current() << bank.nameOf (bank.current()) << playingId[0] << playingId[1] << shownName[0] << shownName[1] << playingPicture[0].cacheKey() << playingPicture[1].cacheKey();
    for (const auto& e : effects[layer]) d << e.on << e.beat << e.amount;
    for (int i = 0; i < Bank::kSlots; ++i) { const Slot& s = bank.at (i); d << int (s.state) << s.id << s.name << s.picture.cacheKey() << s.loop << s.reverse << s.speed; }
    if (now == drawnMaschine) return;
    drawnMaschine = now;
    fc::Canvas left, right;
    drawMaschine (left, right);
    maschine.show (left, right);
}
