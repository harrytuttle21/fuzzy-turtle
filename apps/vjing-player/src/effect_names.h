// Fuzzy VJing Player — les douze effets : leur nom partout (projet, MIDI, fenetre, Maschine). Un effet en plus : une ligne ici,
// son numero dans Engine::Effect, son calcul dans shaders/effects.frag. Qt seulement. Licence : GPLv3.
#pragma once
#include "engine.h"

#include <QCoreApplication>

struct EffectName
{
    const char *id;                                   // MIDI : « A.vhs.on ». Ne jamais changer : garde dans les reglages
    const char *json;                                 // dans project.json. Ne jamais changer non plus
    const char *name, *what;                          // dans la fenetre ; ce que fait le curseur
    const char *maschine, *brief;                     // sur ses ecrans : 114 points, puis avec BEAT a cote
    double amount;                                    // au depart
    QString shown() const { return QCoreApplication::translate ("Effects", name); }
    QString tip() const { return QCoreApplication::translate ("Effects", what); }
};
inline constexpr int kRows = 6;                       // par page, comme les boutons et les encodeurs de la Maschine
inline constexpr EffectName kEffectList[Engine::kEffects]
{
    { "color", "color", QT_TRANSLATE_NOOP ("Effects", "Color"), QT_TRANSLATE_NOOP ("Effects", "Turns the colors"), "COLOR", "COLOR", 0.5 },
    { "negative", "negative", QT_TRANSLATE_NOOP ("Effects", "Negative"), QT_TRANSLATE_NOOP ("Effects", "In the middle: solarized. On the right: negative."), "NEGATIVE", "NEG", 1 },         // ces deux-la n'ont de sens qu'entiers
    { "mono", "blackAndWhite", QT_TRANSLATE_NOOP ("Effects", "Black and white"), QT_TRANSLATE_NOOP ("Effects", "Takes the colors away"), "B & W", "B & W", 1 },
    { "grain", "grain", QT_TRANSLATE_NOOP ("Effects", "Grain"), QT_TRANSLATE_NOOP ("Effects", "Film grain"), "GRAIN", "GRAIN", 0.5 },
    { "vhs", "vhs", QT_TRANSLATE_NOOP ("Effects", "VHS"), QT_TRANSLATE_NOOP ("Effects", "Old video tape"), "VHS", "VHS", 0.5 },
    { "kaleidoscope", "kaleidoscope", QT_TRANSLATE_NOOP ("Effects", "Kaleidoscope"), QT_TRANSLATE_NOOP ("Effects", "Fades in up to the middle, then comes closer"), "KALEIDO", "KAL", 0.5 },
    { "mirror", "mirror", QT_TRANSLATE_NOOP ("Effects", "Mirror"), QT_TRANSLATE_NOOP ("Effects", "Left: left and right. Middle: top and bottom. Right: both."), "MIRROR", "MIRR", 0.16 },
    { "split", "split", QT_TRANSLATE_NOOP ("Effects", "Split"), QT_TRANSLATE_NOOP ("Effects", "Left: columns. Middle: rows. Right: tiles. 2, 3 or 4 each."), "SPLIT", "SPLIT", 0.16 },
    { "zoom", "zoom", QT_TRANSLATE_NOOP ("Effects", "Zoom"), QT_TRANSLATE_NOOP ("Effects", "Up to three times closer"), "ZOOM", "ZOOM", 0.3 },
    { "echo", "echo", QT_TRANSLATE_NOOP ("Effects", "Echo"), QT_TRANSLATE_NOOP ("Effects", "Bright things leave a trail: how long"), "ECHO", "ECHO", 0.5 },
    { "pixels", "pixels", QT_TRANSLATE_NOOP ("Effects", "Pixels"), QT_TRANSLATE_NOOP ("Effects", "Size of the squares"), "PIXELS", "PIX", 0.4 },
    { "posterize", "posterize", QT_TRANSLATE_NOOP ("Effects", "Posterize"), QT_TRANSLATE_NOOP ("Effects", "Fewer and fewer colors"), "POSTER", "POST", 0.5 },
};
