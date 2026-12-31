// fuzzy-ui : les couleurs communes a toutes les applis Fuzzy (HUB1, 29/12/2026). Une nouvelle appli prend ses couleurs ici,
// jamais dans son propre code : changer l'orange ici le change partout. Qt 6, sans autre dependance. Licence : GPLv3.
#pragma once

#include <QColor>
#include <QString>

namespace fuzzy::theme
{
inline const QColor orange (255, 102, 0);            // la marque : ce qui est choisi, ce qui marche, le bouton principal
inline QColor orangeText (255, 133, 51);             // le meme, plus clair, pour un texte sur fond sombre
inline const QColor onOrange (20, 20, 24);           // un texte pose sur l'orange (jamais « bar » : elle change avec le theme)
inline const QColor red (224, 48, 48);               // attention, trop fort
inline QColor bar (20, 20, 24);                      // barres du haut et du bas
inline QColor back (28, 28, 34);                     // le fond d'une fenetre
inline QColor panel (36, 36, 44);                    // un cadre pose sur le fond
inline QColor button (52, 52, 62);
inline QColor buttonOver (68, 68, 80);
inline QColor idle (36, 36, 44);                     // un bouton grise : toujours moins visible qu'un bouton actif
inline QColor line (52, 52, 62);
inline QColor edge (90, 90, 104);                    // un contour qui doit se voir
inline QColor text (240, 240, 245);
inline QColor soft (180, 180, 192);                  // texte secondaire
inline QColor dim (160, 160, 172);                   // aide, choses pas encore pretes
inline QColor alert (255, 110, 110);                 // un texte rouge

// Les themes (31/12/2026). Une appli qui n'appelle pas apply() reste sombre, comme avant. Pour changer en direct : look.h
enum class Look { dark, light, contrast };
inline Look look = Look::dark;
inline void apply (Look l)
{
    struct Row { QColor& now; QColor dark, light, contrast; };
    static const Row rows[] = {                      // sombre : la valeur ecrite plus haut, lue ici avant tout changement
        { orangeText, orangeText, { 172, 62, 0 }, { 255, 158, 77 } },
        { bar, bar, { 226, 226, 233 }, { 0, 0, 0 } },
        { back, back, { 240, 240, 244 }, { 0, 0, 0 } },
        { panel, panel, { 251, 251, 253 }, { 18, 18, 22 } },
        { button, button, { 211, 211, 221 }, { 64, 64, 76 } },
        { buttonOver, buttonOver, { 195, 195, 207 }, { 84, 84, 98 } },
        { idle, idle, { 233, 233, 239 }, { 18, 18, 22 } },
        { line, line, { 205, 205, 215 }, { 120, 120, 136 } },
        { edge, edge, { 150, 150, 166 }, { 190, 190, 204 } },
        { text, text, { 26, 26, 32 }, { 255, 255, 255 } },
        { soft, soft, { 78, 78, 92 }, { 236, 236, 242 } },
        { dim, dim, { 104, 104, 118 }, { 184, 184, 198 } },
        { alert, alert, { 192, 26, 32 }, { 255, 140, 140 } } };
    for (const Row& r : rows) r.now = l == Look::dark ? r.dark : l == Look::light ? r.light : r.contrast;
    look = l;
}
// Une couleur propre a une appli : une valeur par theme
inline QColor pick (const QColor& dark, const QColor& light, const QColor& contrast) { return look == Look::dark ? dark : look == Look::light ? light : contrast; }

inline QString css (const QColor& c) { return c.name(); }

// Le style commun des fenetres et des boutons de Qt
inline QString sheet()
{
    return QString ("QWidget { color: %1; font-size: 14px; }"
                    "QMainWindow, QDialog, QScrollArea, QWidget#page { background: %2; border: none; }"
                    "QToolTip { color: %1; background: %3; border: 1px solid %4; padding: 4px; }"
                    "QPushButton { background: %4; border: none; border-radius: 6px; padding: 9px 16px; font-weight: 600; }"
                    "QPushButton:hover { background: %5; }"
                    "QPushButton:focus { border: 2px solid %6; padding: 7px 14px; }"
                    "QPushButton[main=\"true\"] { background: %7; color: %8; font-weight: 700; }"
                    "QPushButton:disabled { color: %9; }"
                    "QComboBox { background: %3; border: 1px solid %5; border-radius: 6px; padding: 7px 10px; }"
                    "QComboBox QAbstractItemView { background: %3; selection-background-color: %7; selection-color: %8; }"
                    "QCheckBox { spacing: 10px; }"
                    "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid %9; border-radius: 4px; background: %3; }"
                    "QCheckBox::indicator:checked { background: %7; border-color: %7; image: url(:/icons/check.png); }"
                    "QMenuBar, QMenu { background: %3; } QMenuBar::item:selected, QMenu::item:selected { background: %5; }"
                    "QScrollBar:vertical { background: transparent; width: 10px; } QScrollBar::handle:vertical { background: %5; border-radius: 4px; min-height: 30px; }"
                    "QScrollBar::add-line, QScrollBar::sub-line { height: 0; }")
        .arg (css (text), css (back), css (panel), css (button), css (buttonOver), css (orangeText), css (orange), css (onOrange), css (dim));
}
}
