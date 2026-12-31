// Fuzzy Quick Audio Editor — le style commun des applis Fuzzy, plus ce que la maquette ajoute. Licence : GPLv3.
#pragma once
#include <fuzzy/theme.h>

inline QString editorStyle()
{
    namespace T = fuzzy::theme;
    return T::sheet()
        + QString ("QWidget#bar { background: %1; } QWidget#strip, QWidget#card { background: %2; } QWidget#card { border-radius: 8px; }"
                   "QWidget#take { background: #3a1c20; } QPushButton#record { padding: 0; }"
                   "QWidget#tools { border-bottom: 1px solid %3; }"
                   "QWidget#drop { border: 2px dashed %5; border-radius: 10px; }"
                   "QWidget#tags { background: %2; border-radius: 8px; } QWidget#list { background: %1; border-radius: 8px; } QScrollArea { background: transparent; }"
                   "QWidget#segments { background: %1; border-radius: 8px; }"
                   "QPushButton { font-size: 13px; padding: 9px 13px; }"
                   "QPushButton[tool=\"true\"] { padding: 9px 11px; } QPushButton[bare=\"true\"] { padding: 0; }"
                   "QToolTip { background: #f0f0f5; color: %1; border: none; padding: 5px 8px; font-size: 13px; }"
                   "QSlider::groove:horizontal { height: 4px; background: %5; border-radius: 2px; } QSlider::handle:horizontal { width: 16px; height: 16px; margin: -6px 0; border-radius: 8px; background: %6; }"
                   "QPushButton:checked { background: %6; color: %1; }"
                   "QPushButton#arm:checked { background: #e5383b; color: white; } QPushButton#arm, QPushButton#mute, QPushButton#solo, QPushButton#fx { padding: 0; font-size: 12px; } QPushButton#mute:checked { background: #ffc83d; color: %1; } QPushButton#solo:checked { background: #4cc38a; color: %1; }"
                   "QPushButton#small { font-size: 12px; padding: 0 11px; } QFrame#popup { background: %2; border: 1px solid %5; }"
                   "QPushButton:disabled, QPushButton[main=\"true\"]:disabled { background: %2; color: %7; }"
                   "QPushButton[segment=\"true\"] { background: transparent; padding: 8px 12px; }"
                   "QPushButton[segment=\"true\"]:checked { background: %6; color: %1; }"
                   "QPushButton[card=\"true\"] { background: %2; text-align: left; padding: 8px 16px; }"
                   "QPushButton[card=\"true\"]:hover { background: %4; }"
                   "QPushButton#zoom { font-size: 18px; padding: 0; }"
                   "QPushButton#play { padding: 0; }"
                   "QPushButton#flat { background: transparent; color: %8; font-size: 12px; font-weight: 400; padding: 4px 8px; } QPushButton#flat:hover { background: %4; }"
                   "QLineEdit, QDoubleSpinBox { background: %1; border: 1px solid %5; border-radius: 6px; padding: 7px 10px; font-weight: 600; selection-background-color: %6; selection-color: %1; }"
                   "QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; }"
                   "QLineEdit:focus, QDoubleSpinBox:focus { border-color: %6; }"
                   "QProgressBar { background: %1; border: none; border-radius: 5px; } QProgressBar::chunk { background: %6; border-radius: 5px; }")
              .arg (T::css (T::bar), T::css (T::panel), T::css (T::line), T::css (T::button), "#5a5a68", T::css (T::orange), T::css (T::dim), T::css (T::soft));
}
