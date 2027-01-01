// Fuzzy VJing Player — ou se montre une forme ou un texte : devant les deux videos, ou pose sur celle d'une couche (il en prend alors les
// effets, et suit le crossfader). Licence : GPLv3.
#pragma once
#include <QString>

enum class Over { Front, A, B };
inline const char* idOf (Over o) { return o == Over::A ? "a" : o == Over::B ? "b" : "front"; }          // dans les projets : ne jamais changer
inline Over overOf (const QString& id) { return id == "a" ? Over::A : id == "b" ? Over::B : Over::Front; }       // un projet d'avant : devant
inline int layerOf (Over o) { return (int) o - 1; }   // -1 : devant
