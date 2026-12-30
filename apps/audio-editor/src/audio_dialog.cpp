// Fuzzy Quick Audio Editor — les reglages audio (voir audio_dialog.h). Licence : GPLv3.
#include "audio_dialog.h"
#include "export_dialog.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <fuzzy/theme.h>

namespace T = fuzzy::theme;

QProgressBar* levelBar (QWidget* parent)
{
    auto* b = new QProgressBar (parent);
    b->setRange (0, 600);                             // -60 a 0 dB
    b->setTextVisible (false);
    b->setFixedHeight (8);
    return b;
}
void showLevel (QProgressBar* bar, QLabel* words, double peak)
{
    const double db = 20 * std::log10 (std::max (1e-6, peak));
    bar->setValue ((int) std::clamp (10 * (db + 60), 0.0, 600.0));
    const char* c = db > -0.3 ? "#ff5c5c" : db > -6 ? "#ff8533" : "#4cc38a";
    if (bar->property ("shade").toString() != c)
    {
        bar->setProperty ("shade", c);
        bar->setStyleSheet (QString ("QProgressBar::chunk { background: %1; border-radius: 4px; }").arg (c));
    }
    words->setText (db < -59 ? "-∞ dB" : db > -0.05 ? QObject::tr ("Too loud") : QString::number (db, 'f', 0) + " dB");
}

void AudioDialog::load (audio::Player& p)
{
    QSettings s;
    p.setOutput (s.value ("output").toString().toStdString(), s.value ("outputFirst").toInt());
    p.setInput ({ s.value ("input").toString().toStdString(), s.value ("inputFirst").toInt(), s.value ("inputChannels", 1).toInt() });
}
QString AudioDialog::summary (audio::Player& p)
{
    const auto shorter = [] (const std::string& n) { QString q = QString::fromStdString (n); return q.isEmpty() ? tr ("System") : q.size() > 22 ? q.left (21) + "…" : q; };
    const auto& i = p.input();
    return tr ("In: %1 · %2").arg (shorter (i.device), i.channels > 1 ? QString ("%1-%2").arg (i.first + 1).arg (i.first + 2) : QString::number (i.first + 1)) + "    "
         + tr ("Out: %1 · %2-%3").arg (shorter (p.output())).arg (p.outputFirst() + 1).arg (p.outputFirst() + 2);
}

AudioDialog::AudioDialog (audio::Player& p, QWidget* parent) : QDialog (parent), player (p)
{
    setWindowTitle (tr ("Audio Settings"));
    setMinimumWidth (600);
    auto* grid = new QGridLayout (this);
    grid->setContentsMargins (28, 22, 28, 22);
    grid->setHorizontalSpacing (20);
    grid->setVerticalSpacing (12);
    grid->setColumnStretch (1, 1);
    int row = 0;
    const auto head = [&] (const QString& t)
    {
        auto* l = new QLabel (t, this);
        l->setStyleSheet (QString ("color: %1; font-weight: 700;").arg (T::css (T::orangeText)));
        grid->addWidget (l, row++, 0, 1, 2);
    };
    const auto line = [&] (const QString& t, std::initializer_list<QWidget*> list)
    {
        auto* l = new QLabel (t, this);
        l->setStyleSheet (QString ("color: %1;").arg (T::css (T::soft)));
        grid->addWidget (l, row, 0);
        auto* h = new QHBoxLayout;
        h->setSpacing (10);
        for (QWidget* w : list) h->addWidget (w, qobject_cast<QComboBox*> (w) != nullptr || qobject_cast<QProgressBar*> (w) != nullptr ? 1 : 0);
        grid->addLayout (h, row++, 1);
    };
    for (auto** c : { &output, &pair, &input, &channel }) { *c = new QComboBox (this); (*c)->setMinimumWidth (120); (*c)->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed); }
    test = new QPushButton (tr ("Play Test Sound"), this);
    check = new QPushButton (tr ("Check Input"), this);
    check->setCheckable (true);
    check->setToolTip (tr ("Opens the input and shows its level. Nothing is recorded."));
    for (auto* b : { test, check }) b->setAutoDefault (false);
    level = levelBar (this);
    decibels = new QLabel (this);
    decibels->setMinimumWidth (74);
    decibels->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    card = new QLabel (this);
    card->setStyleSheet (QString ("color: %1;").arg (T::css (T::soft)));

    head (tr ("Output"));
    line (tr ("Device"), { output });
    line (tr ("Channels"), { pair, test });
    grid->setRowMinimumHeight (row++, 8);
    head (tr ("Input"));
    line (tr ("Device"), { input });
    line (tr ("Channels"), { segments ({ tr ("Mono"), tr ("Stereo") }, wide, this), channel });
    line (tr ("Level"), { check, level, decibels });
    grid->addWidget (card, row++, 0, 1, 2);
    auto* done = new QPushButton (tr ("Done"), this);
    done->setProperty ("main", true);
    done->setDefault (true);
    connect (done, &QPushButton::clicked, this, &QDialog::accept);
    grid->addWidget (done, row, 0, 1, 2, Qt::AlignRight);

    const auto fill = [] (QComboBox* c, const std::vector<std::string>& names, const std::string& now)
    {
        c->addItem (tr ("System default"), QString());
        for (const auto& n : names) c->addItem (QString::fromStdString (n), QString::fromStdString (n));
        int at = c->findData (QString::fromStdString (now));
        if (at < 0) { c->addItem (tr ("%1 (not connected)").arg (QString::fromStdString (now)), QString::fromStdString (now)); at = c->count() - 1; }
        c->setCurrentIndex (at);
    };
    fill (output, player.outputs(), player.output());
    fill (input, player.inputs(), player.input().device);
    wide->button (player.input().channels > 1 ? 1 : 0)->setChecked (true);
    fillPairs();
    fillChannels();
    showLevel (level, decibels, 0);
    connect (output, &QComboBox::activated, this, [this] { fillPairs(); applyOutput(); });
    connect (pair, &QComboBox::activated, this, &AudioDialog::applyOutput);
    connect (input, &QComboBox::activated, this, [this] { fillChannels(); applyInput(); });
    connect (channel, &QComboBox::activated, this, &AudioDialog::applyInput);
    connect (wide, &QButtonGroup::idToggled, this, [this] (int, bool set) { if (set) { fillChannels(); applyInput(); } });
    connect (test, &QPushButton::clicked, this, [this]
    {
        if (const auto e = player.testSound(); ! e.empty()) card->setText (tr ("Nothing to hear: %1").arg (QString::fromStdString (e)));
    });
    connect (check, &QPushButton::toggled, this, &AudioDialog::listen);
    auto* timer = new QTimer (this);
    connect (timer, &QTimer::timeout, this, &AudioDialog::tick);
    timer->start (40);
    listen (false);
}
AudioDialog::~AudioDialog() { player.unlisten(); }

void AudioDialog::fillPairs()
{
    pair->clear();
    const int have = player.outputChannels (output->currentData().toString().toStdString());
    for (int i = 0; i == 0 || i + 1 < have; i += 2) pair->addItem (QString ("%1-%2").arg (i + 1).arg (i + 2), i);
    pair->setCurrentIndex (std::max (0, pair->findData (player.outputFirst())));
}
void AudioDialog::fillChannels()
{
    channel->clear();
    const int have = std::max (1, player.inputChannels (input->currentData().toString().toStdString()));
    wide->button (1)->setEnabled (have > 1);
    if (have < 2 && wide->checkedId() == 1) wide->button (0)->setChecked (true);
    if (wide->checkedId() == 1) for (int i = 0; i + 1 < have; i += 2) channel->addItem (QString ("%1-%2").arg (i + 1).arg (i + 2), i);
    else for (int i = 0; i < have; ++i) channel->addItem (QString::number (i + 1), i);
    channel->setCurrentIndex (std::max (0, channel->findData (player.input().first)));
}
void AudioDialog::applyOutput()
{
    player.setOutput (output->currentData().toString().toStdString(), pair->currentData().toInt());
    QSettings s;
    s.setValue ("output", output->currentData().toString());
    s.setValue ("outputFirst", pair->currentData().toInt());
}
void AudioDialog::applyInput()
{
    player.setInput ({ input->currentData().toString().toStdString(), channel->currentData().toInt(), wide->checkedId() == 1 ? 2 : 1 });
    QSettings s;
    s.setValue ("input", input->currentData().toString());
    s.setValue ("inputFirst", channel->currentData().toInt());
    s.setValue ("inputChannels", wide->checkedId() == 1 ? 2 : 1);
    if (check->isChecked()) listen (true);
}
void AudioDialog::listen (bool yes)
{
    held = 0;
    silent = 0;
    if (! yes) player.unlisten();
    else if (const auto e = player.listen(); ! e.empty())
    {
        check->setChecked (false);
        card->setText (tr ("Input: %1").arg (QString::fromStdString (e)));
        return;
    }
    card->setText (yes ? tr ("Input at %1 kHz. The app never changes the rate of a card.").arg (player.inputRate() / 1000, 0, 'g', 5) : tr ("The app never changes the rate of a card."));
}
void AudioDialog::tick()
{
    if (! check->isChecked()) { showLevel (level, decibels, 0); return; }
    if (! player.listening()) { check->setChecked (false); card->setText (tr ("The input stopped. Is the audio interface still connected?")); return; }
    const double p = player.inputPeak();
    held = std::max (p, held * 0.88);
    showLevel (level, decibels, held);
    silent = p > 0 ? 0 : silent + 1;                  // zero exact : macOS n'a pas donne le droit, ou rien n'est branche
    if (silent == 75) card->setText (tr ("Only silence. Allow the microphone in System Settings > Privacy & Security > Microphone."));
}
