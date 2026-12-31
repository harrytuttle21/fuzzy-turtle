// Fuzzy VJing Player — le mode Live : ce qui sert sur scene en plus grand, le reste cache, et rien d'irreparable a portee de main. Licence : GPLv3.
// L'image, elle, ne sait rien de tout ca : entrer ou sortir du mode Live ne touche ni aux couches, ni aux effets, ni a la sortie.
#include "midi_dialog.h"
#include "output_dialog.h"
#include "shape_panel.h"
#include "style.h"
#include "title_panel.h"
#include "views.h"
#include "vj_window.h"

#include <QAction>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

static constexpr int kHold = 1000;                    // ms : eteindre la sortie en mode Live

// Au doigt : 48 points au moins. Cette feuille-ci passe avant celle de l'appli
static QString bigger()
{
    return "QPushButton { min-height: 52px; font-size: 16px; padding: 0 16px; }"
           "QPushButton#panic { min-height: 48px; min-width: 150px; font-size: 18px; }"
           "QPushButton#effect { min-height: 42px; min-width: 156px; max-width: 156px; font-size: 15px; padding: 0; }"
           "QPushButton#beat { min-height: 42px; min-width: 64px; max-width: 64px; font-size: 14px; padding: 0; }"
           "QPushButton#fxA, QPushButton#fxB, QPushButton#small { min-height: 46px; } QPushButton#fxA, QPushButton#fxB { min-width: 28px; padding: 0 8px; }"
           "QPushButton#topOff { min-height: 44px; min-width: 44px; font-size: 24px; padding: 0; }"
           "QPushButton#page { min-height: 46px; min-width: 36px; font-size: 14px; padding: 0 7px; } QPushButton#small { padding: 0 10px; } QPushButton#tiny { min-height: 38px; padding: 0; font-size: 13px; } QPushButton#update { min-height: 42px; }"
           "QTabBar#banks::tab { min-height: 50px; font-size: 16px; padding: 0 18px; }"
           "QComboBox { font-size: 15px; }"
           "QDoubleSpinBox { font-size: 24px; }"
           "QSlider::handle:horizontal { width: 28px; height: 28px; margin: -12px 0; border-radius: 14px; }"
           "QSlider#fader::handle:horizontal { width: 34px; height: 44px; margin: -18px 0; border-radius: 6px; }";
}

void VjWindow::buildLive()
{
    hold = new QTimer (this);
    hold->setSingleShot (true);
    hold->setInterval (kHold);
    connect (outButton, &QPushButton::pressed, this, [this] { holdDone = false; if (isLive() && (output.isOpen() || output.isWaiting())) hold->start(); });
    connect (outButton, &QPushButton::released, hold, &QTimer::stop);
    connect (hold, &QTimer::timeout, this, [this]
    {
        holdDone = true;                              // le doigt est encore dessus : son relachement ne doit pas rallumer
        output.close();
        showOutput();
        say (tr ("The output is off"));
    });
}
bool VjWindow::isLive() const { return live->isChecked(); }
bool VjWindow::locked()
{
    if (! isLive()) return false;
    say (tr ("Locked in Live mode: click Live to leave it first"), true);
    return true;
}
void VjWindow::setLive (bool on)
{
    if (on)
    {
        setLearning (false);
        if (dialog != nullptr) dialog->close();
        if (midiDialog != nullptr) midiDialog->close();
    }
    live->setChecked (on);
    liveAction->setChecked (on);
    for (QWidget* w : settings) w->setVisible (! on);
    for (QAction* a : risky) a->setEnabled (! on);
    centralWidget()->setStyleSheet (on ? bigger() : QString());
    topBar->setFixedHeight (on ? 76 : 60);
    tempo->setFixedSize (on ? 104 : 84, on ? 52 : 40);
    for (QWidget* w : std::initializer_list<QWidget*> { blend, strobeEvery }) w->setMinimumHeight (on ? 52 : 40);
    fader->setMinimumHeight (on ? 52 : 40);
    for (const auto& r : rows) r.amount->setMinimumHeight (on ? 42 : 24);
    pads->setLive (on);
    shapes->setLive (on);
    titles->setLive (on);
    showPanel();
    viewOut->placeCorner();
    parts->setStretch (0, on ? 4 : 5);                // les clips d'abord : les apercus cedent un peu de place
    parts->setStretch (2, on ? 9 : 6);
    if (on) say (tr ("Live mode: settings are hidden and locked. To turn the output off, hold its button for one second."));
    else messageTimer->start (0);
}
