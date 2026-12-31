// Fuzzy Hub — le style commun des applis Fuzzy, plus les listes de Settings. Licence : GPLv3.
#pragma once
#include <fuzzy/look.h>

inline QString hubStyle()
{
    return fuzzy::theme::sheet() + "QComboBox::drop-down { border: none; width: 28px; } QComboBox::down-arrow { image: url(:/icons/down.png); width: 14px; height: 14px; }";
}
