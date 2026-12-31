// Fuzzy VJing Player — le style commun des applis Fuzzy, plus ce que la maquette ajoute. Licence : GPLv3.
#pragma once
#include <fuzzy/look.h>

namespace vj
{
// Les memes dans tous les themes : A et B comme sur la Maschine, Panic toujours rouge. Dessus, toujours T::onOrange (ou du blanc sur Panic)
inline const QColor colorA (92, 176, 255), colorB (255, 140, 196), panicOn (194, 38, 38), panicOff (92, 26, 32), panicLine (255, 112, 112), colorTop (255, 210, 63);        // colorTop : ce qui est par-dessus la video
// Leurs contours, poses sur le fond : plus fonces sur un fond clair
inline QColor lineA() { return fuzzy::theme::pick (colorA, { 14, 106, 200 }, colorA); }
inline QColor lineB() { return fuzzy::theme::pick (colorB, { 200, 40, 124 }, colorB); }
inline QColor lineTop() { return fuzzy::theme::pick (colorTop, { 150, 108, 0 }, colorTop); }
inline QColor emptyPlace() { return fuzzy::theme::pick ({ 32, 32, 39 }, { 230, 230, 236 }, { 10, 10, 13 }); }
inline QString style()
{
    namespace T = fuzzy::theme;
    const QString mine =
        QString ("QWidget#bar { background: %1; } QWidget#card { background: %2; border-radius: 8px; } QWidget#segments { background: %1; border-radius: 6px; }"
                   "QPushButton { font-size: 13px; padding: 0 14px; min-height: 40px; }"
                   "QPushButton:focus { border: none; padding: 0 14px; }"
                   "QDialog QPushButton:focus { border: 2px solid %7; padding: 0 12px; min-height: 36px; }"
                   "QPushButton:checked { background: %3; color: @ink; }"
                   "QPushButton:disabled { background: @idle; color: %4; }"
                   "QPushButton[segment=\"true\"] { background: transparent; } QPushButton[segment=\"true\"]:checked { background: %3; }"
                   "QPushButton#cutA { background: %5; color: @ink; font-weight: 700; } QPushButton#cutB { background: %6; color: @ink; font-weight: 700; }"
                   "QPushButton#panic { background: %8; border: 2px solid %9; color: white; font-weight: 700; min-width: 116px; min-height: 36px; }")
              .arg (T::css (T::bar), T::css (T::panel), T::css (T::orange), T::css (T::dim), T::css (colorA), T::css (colorB), T::css (T::orangeText), T::css (panicOff), T::css (panicLine))
        + QString ("QPushButton#panic:checked { background: %1; color: white; }"
                   "QPushButton#fxA, QPushButton#fxB { min-height: 32px; min-width: 20px; font-weight: 700; } QPushButton#fxA:checked { background: %6; } QPushButton#fxB:checked { background: %7; }"
                   "QPushButton#page { min-height: 32px; min-width: 32px; padding: 0 9px; background: transparent; } QPushButton#page:checked { background: %5; }"
                   "QPushButton#topOff { min-height: 30px; min-width: 30px; padding: 0; background: @top; color: @ink; font-size: 20px; font-weight: 700; }"
                   "QPushButton#small { min-height: 32px; } QPushButton#effect { min-height: 30px; min-width: 126px; max-width: 126px; padding: 0; } QPushButton#beat { min-height: 30px; min-width: 56px; max-width: 56px; padding: 0; font-size: 12px; }"
                   "QPushButton#beat:checked { background: %4; color: @bar; }"
                   "QProgressBar { background: %3; border: none; border-radius: 4px; } QProgressBar::chunk { background: %5; border-radius: 4px; }"
                   "QPushButton#more { min-width: 40px; max-width: 40px; padding: 0; font-size: 18px; }"
                   "QTabBar#banks { alignment: left; } QTabBar#banks::tab { background: %3; color: %4; font-size: 13px; font-weight: 600; min-height: 40px; padding: 0 14px; margin-right: 6px; border-radius: 6px; } QTabBar#banks::tear { width: 0; border: none; }"
                   "QTabBar#banks::tab:hover { background: @over; } QTabBar#banks::tab:selected { background: %5; color: @ink; }"
                   "QTabBar#banks QToolButton { background: %3; border: none; border-radius: 4px; } QTabBar#banks::scroller { width: 48px; }"
                   "QComboBox::drop-down { border: none; width: 24px; } QComboBox::down-arrow { image: url(:/icons/down.png); width: 12px; height: 12px; }"
                   "QDoubleSpinBox { background: %2; border: 1px solid @edge; border-radius: 6px; padding: 0 8px; font-size: 18px; font-weight: 700; } QDoubleSpinBox:focus { border: 2px solid %5; padding: 0 7px; }"
                   "QPushButton#tiny { min-height: 32px; padding: 0; font-size: 12px; }"
                   "QLineEdit#words { background: %2; color: %4; border: 1px solid @edge; border-radius: 6px; padding: 0 10px; font-size: 16px; font-weight: 600; } QLineEdit#words:focus { border: 2px solid %5; padding: 0 9px; }"
                   "QSpinBox { background: %2; color: %4; border: 1px solid @edge; border-radius: 6px; padding: 5px 8px; font-size: 13px; } QSpinBox:focus { border-color: %5; }"
                   "QPushButton#screen { text-align: left; background: %2; border: 2px solid %3; border-radius: 8px; padding: 10px 12px; min-height: 40px; }"
                   "QPushButton#screen:checked { color: %4; border-color: %5; }"
                   "QSlider::groove:horizontal { height: 4px; background: @edge; border-radius: 2px; }"
                   "QSlider::handle:horizontal { width: 18px; height: 18px; margin: -7px 0; border-radius: 9px; background: %5; }"
                   "QSlider#fader::groove:horizontal { height: 8px; border-radius: 4px; } QSlider#fader::handle:horizontal { width: 22px; height: 32px; margin: -12px 0; border-radius: 5px; }")
              .arg (T::css (panicOn), T::css (T::panel), T::css (T::button), T::css (T::text), T::css (T::orange), T::css (colorA), T::css (colorB));
    return T::sheet() + QString (mine).replace ("@ink", T::css (T::onOrange)).replace ("@top", T::css (colorTop)).replace ("@bar", T::css (T::bar)).replace ("@edge", T::css (T::edge)).replace ("@over", T::css (T::buttonOver)).replace ("@idle", T::css (T::idle));
}
}
