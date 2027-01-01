// Fuzzy Quick Audio Editor — le style commun des applis Fuzzy, plus ce que la maquette ajoute. Licence : GPLv3.
#pragma once
#include <fuzzy/look.h>

// Les niveaux : 1 tout va bien, 2 fort, 3 trop fort
inline QColor meterColor (int zone)
{
    namespace T = fuzzy::theme;
    return zone == 3 ? T::pick ({ 255, 92, 92 }, { 224, 48, 52 }, { 255, 92, 92 }) : zone == 2 ? T::pick ({ 255, 133, 51 }, { 240, 100, 10 }, { 255, 158, 77 }) : T::pick ({ 76, 195, 138 }, { 34, 160, 104 }, { 90, 232, 160 });
}
inline QString editorStyle()
{
    namespace T = fuzzy::theme;
    return T::sheet()
        + QString ("QWidget#bar { background: %1; } QWidget#strip, QWidget#card { background: %2; } QWidget#card { border-radius: 8px; }"
                   "QMenu::item:disabled { color: %5; } QWidget#take { background: %9; } QPushButton#record { padding: 0; }"
                   "QWidget#tools { border-bottom: 1px solid %3; }"
                   "QWidget#drop { border: 2px dashed %5; border-radius: 10px; }"
                   "QWidget#tags { background: %2; border-radius: 8px; } QWidget#list { background: %1; border-radius: 8px; } QScrollArea { background: transparent; }"
                   "QWidget#segments { background: %1; border-radius: 8px; }"
                   "QPushButton { font-size: 13px; padding: 9px 13px; }"
                   "QPushButton[tool=\"true\"] { padding: 9px 11px; } QPushButton[bare=\"true\"] { padding: 0; }"
                   "QToolTip { background: %12; color: %13; border: none; padding: 5px 8px; font-size: 13px; }"
                   "QSlider::groove:horizontal { height: 4px; background: %5; border-radius: 2px; } QSlider::handle:horizontal { width: 16px; height: 16px; margin: -6px 0; border-radius: 8px; background: %6; }"
                   "QSlider::groove:vertical { width: 4px; background: %5; border-radius: 2px; } QSlider::handle:vertical { height: 16px; width: 30px; margin: 0 -13px; border-radius: 4px; background: %6; }"
                   "QPushButton:checked { background: %6; color: %10; }"
                   "QPushButton#arm:checked { background: #e5383b; color: white; } QPushButton#arm, QPushButton#mute, QPushButton#solo, QPushButton#fx { padding: 0; font-size: 12px; } QPushButton#mute:checked { background: #ffc83d; color: %10; } QPushButton#solo:checked { background: #4cc38a; color: %10; }"
                   "QPushButton#small { font-size: 12px; padding: 0 11px; } QFrame#popup { background: %2; border: 1px solid %5; }"
                   "QPushButton:disabled, QPushButton[main=\"true\"]:disabled { background: %11; color: %7; }"
                   "QPushButton[segment=\"true\"] { background: transparent; padding: 8px 12px; }"
                   "QPushButton[segment=\"true\"]:checked { background: %6; color: %10; }"
                   "QPushButton[card=\"true\"] { background: %2; text-align: left; padding: 8px 16px; }"
                   "QPushButton[card=\"true\"]:hover { background: %4; }"
                   "QPushButton#zoom { font-size: 18px; padding: 0; }"
                   "QPushButton#play { padding: 0; }"
                   "QPushButton#flat { background: transparent; color: %8; font-size: 12px; font-weight: 400; padding: 4px 8px; } QPushButton#flat:hover { background: %4; }"
                   "QScrollBar:horizontal { background: transparent; height: 14px; } QScrollBar::handle:horizontal { background: %5; border-radius: 4px; min-width: 40px; margin: 3px 0; }"
                   "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }"
                   "QComboBox::drop-down { border: none; width: 28px; } QComboBox::down-arrow { image: url(:/icons/down.png); width: 14px; height: 14px; }"
                   "QLineEdit, QDoubleSpinBox { background: %14; border: 1px solid %5; border-radius: 6px; padding: 7px 10px; font-weight: 600; selection-background-color: %6; selection-color: %10; }"
                   "QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; }"
                   "QLineEdit:focus, QDoubleSpinBox:focus { border-color: %6; }"
                   "QProgressBar { background: %1; border: none; border-radius: 5px; } QProgressBar::chunk { background: %6; border-radius: 5px; }")
              .arg (T::css (T::bar), T::css (T::panel), T::css (T::line), T::css (T::button), T::css (T::edge), T::css (T::orange), T::css (T::dim), T::css (T::soft),
                    T::css (T::pick ({ 58, 28, 32 }, { 251, 220, 220 }, { 90, 0, 8 })))
              .arg (T::css (T::onOrange), T::css (T::idle), T::css (T::pick ({ 240, 240, 245 }, { 38, 38, 46 }, { 255, 255, 255 })), T::css (T::pick ({ 20, 20, 24 }, { 240, 240, 245 }, { 0, 0, 0 })), T::css (T::pick ({ 20, 20, 24 }, { 255, 255, 255 }, { 0, 0, 0 })));
}
