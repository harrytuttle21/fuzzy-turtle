// Fuzzy VJing Player — « Optimize for live » : une copie HAP d'une video. L'original n'est jamais touche. Licence : GPLv3.
// HAP garde chaque image a part, deja prete pour la carte graphique : presque rien a calculer pendant le concert, et la video se lit
// aussi a l'envers. En echange, le fichier est gros. Le .mov (HAP simple, sans seconde compression) se lit aussi dans les autres logiciels.
#pragma once
#include "decoder.h"

#include <atomic>

namespace optimize
{
inline constexpr QSize kLargest { 1920, 1080 };
inline constexpr double kFastest = 60;                // images par seconde
qint64 bytesFor (const video::Info& i);               // taille du fichier a venir, a peu pres

struct Job                                            // a lancer a part
{
    QString from, to;
    std::atomic<bool> stop { false }, paused { false };
    std::atomic<double> done { 0 };                   // de 0 a 1
    QString error;                                    // "" = le fichier est la ; sinon rien ne reste sur le disque
    void run();
};
}
