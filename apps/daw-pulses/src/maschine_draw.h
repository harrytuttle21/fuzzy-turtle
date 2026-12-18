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

// RC5a1 : bandeau avec les legendes des 4 boutons de cet ecran, comme le pilote et le menu REPEAT : chaque
// legende sous son bouton ; le titre prend les places libres, le texte de droite la derniere si elle est libre.
// Ce qui n'a pas de place est rendu dans `missing` : statusLine l'ecrit sur la ligne sous le bandeau.
struct BarFit { bool title = true, right = true; };

inline BarFit bar (fc::Canvas& c, const QString& title, const QString& right, const QStringList& names, int active, const QColor& acc)
{
    c.fill (fc::kBlack);
    c.fillRect (0, 0, 480, 26, rgb (acc));
    std::array<bool, 4> used {};
    for (int k = 0; k < 4; ++k)
        used[(size_t) k] = ! names.value (k).isEmpty();
    // Places libres qui se suivent : la 1re ou le titre tient, sinon la plus longue
    int bestStart = -1, bestLen = 0, fitStart = -1, fitLen = 0;
    for (int k = 0; k < 4;)
    {
        if (used[(size_t) k]) { ++k; continue; }
        int n = 0;
        while (k + n < 4 && ! used[(size_t) (k + n)])
            ++n;
        if (fitStart < 0 && n * 120 - 16 >= fc::Canvas::textWidth (title.toStdString()))
        {
            fitStart = k;
            fitLen = n;
        }
        if (n > bestLen)
        {
            bestStart = k;
            bestLen = n;
        }
        k += n;
    }
    if (fitStart < 0)
    {
        fitStart = bestStart;
        fitLen = bestLen;
    }
    BarFit fit;
    int titleEnd = 0;
    if (title.isEmpty())
        fit.title = true;
    else if (fitStart < 0)
        fit.title = false;
    else
    {
        const int room = (fitLen * 120 - 16) / 8;
        const std::string t = (title.size() <= room ? title : title.left (std::max (1, room - 1)) + ".").toStdString();
        titleEnd = fitStart * 120 + 8 + c.text (fitStart * 120 + 8, 5, t, fc::kBlack);
    }
    if (! right.isEmpty())                           // a droite, si la derniere place est libre et assez grande
    {
        int from = 4;
        while (from > 0 && ! used[(size_t) (from - 1)])
            --from;
        const int left = std::max (from * 120 + 8, titleEnd + 16), w = fc::Canvas::textWidth (right.toStdString());
        fit.right = from < 4 && 472 - w >= left;
        if (fit.right)
            c.text (472 - w, 5, right.toStdString(), fc::kBlack);
    }
    for (int k = 0; k < 4; ++k)                      // les legendes, dans le bandeau, sous leur bouton
    {
        if (! used[(size_t) k])
            continue;
        const bool on = active & (1 << k);
        c.fillRect (k * 120 + 4, 3, 112, 20, on ? fc::kWhite : rgb (acc.darker (290)));
        centered (c, k * 120 + 4, 112, 5, names[k], on ? fc::kBlack : fc::Rgb { 235, 235, 235 });
    }
    return fit;
}

// La ligne sous le bandeau : le titre et le texte de droite qui n'y ont pas trouve de place
inline void statusLine (fc::Canvas& c, BarFit fit, const QString& title, const QString& right, int y = 31)
{
    if (! fit.title)
        c.text (8, y, title.left (fit.right ? 58 : 34).toStdString(), fc::kWhite);
    if (! fit.right)
    {
        const std::string r = right.left (24).toStdString();
        c.text (472 - fc::Canvas::textWidth (r), y, r, kSoft);
    }
}
}
