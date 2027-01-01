// Fuzzy DAW Pulses — textes des ecrans de la Maschine : l'alphabet simple, et une longueur maximale. Licence : GPLv3.
#pragma once
#include <QString>

namespace maschinetext
{
// Les ecrans n'ont que l'alphabet simple : « Été » s'affiche « Ete »
inline QString plain (const QString& text)
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += c == QChar (0x2019) ? QChar ('\'') : QChar ('?');
    return out;
}

inline QString shortText (const QString& text, int n) { return text.size() <= n ? text : text.left (n - 2) + ".."; }
}
