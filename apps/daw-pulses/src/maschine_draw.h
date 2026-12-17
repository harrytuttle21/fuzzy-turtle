// Fuzzy John DAW Pulses — dessins communs des modes de la Maschine (bandeau, boutons au-dessus de l'ecran).
// Licence : GPLv3.
#pragma once
#include "main_window_local.h"

namespace maschinedraw
{
inline const fc::Rgb kGrey { 90, 90, 100 }, kSoft { 170, 170, 178 }, kAmber { 235, 190, 110 };

inline void centered (fc::Canvas& c, int x, int w, int y, const QString& t, fc::Rgb ink, int scale = 1)
{
    const std::string s = t.toStdString();
    c.text (x + (w - fc::Canvas::textWidth (s, scale)) / 2, y, s, ink, scale);
}

inline void header (fc::Canvas& c, const QString& title, const QString& right, const QColor& acc)
{
    c.fill (fc::kBlack);
    c.fillRect (0, 0, 480, 26, rgb (acc));
    c.text (8, 5, title.left (42).toStdString(), fc::kBlack);
    const std::string r = right.toStdString();
    c.text (480 - 8 - fc::Canvas::textWidth (r), 5, r, fc::kBlack);
}

// Les 4 boutons au-dessus d'un ecran : « » = rien
inline void softKeys (fc::Canvas& c, const QStringList& names, int active, const QColor& acc)
{
    for (int k = 0; k < 4; ++k)
    {
        if (names.value (k).isEmpty())
            continue;
        const bool on = active & (1 << k);
        c.fillRect (k * 120 + 4, 29, 112, 18, on ? rgb (acc) : fc::Rgb { 34, 34, 42 });
        centered (c, k * 120 + 4, 112, 30, names[k], on ? fc::kBlack : kSoft);
    }
}
}
