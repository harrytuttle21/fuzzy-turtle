// Fuzzy John DAW Pulses — Drums 2a (22/12) : les 22 styles de la boite a rythmes, chacun A / B / Fill.
// Rythmes ecrits pour l'appli, sur la disposition fixe des pads (1 Kick, 2 Snare, 3 Closed HH... : DrumsView::roleName).
// Seulement les pads 1 a 14 : les kits a roles fixes sur 15 et 16 viennent avec la Drums 2c. Licence : GPLv3.
#pragma once
#include "sequencer.h"

#include <functional>
#include <vector>

namespace drumstyles
{
enum Variant { A = 0, B = 1, Fill = 2 };

struct Line { int pad; const char* steps; };         // X accent 127, x 100, m 80, o 55 (note legere), . rien

struct Style
{
    const char* name;                                // 11 lettres au plus (« NOM Fill » : 16)
    int bpm;                                         // tempo conseille (celui du projet ne change pas)
    bool triplet;                                    // 3 cases par noire (croches ternaires) au lieu de 4
    int swing;                                       // retard des doubles croches paires, en 1/24 de ligne (choix S2a)
    std::array<std::vector<Line>, 3> parts;          // A, B, Fill
    int meter = seq::kMeter44;                       // Drums 2d ; triplet : 3 cases par noire
    bool swung() const { return triplet || swing > 0; }
};

const std::vector<Style>& all();
int find (const std::string& name);                  // -1 : pas un style de l'appli
// Le pattern ; noteOf : la note de chaque pad dans le groupe
// padOf (Drums 2c1) : le pad qui tient un role fixe (0 : aucun, la ligne est laissee de cote) ; absent : pad = role
seq::Pattern make (const Style& s, int variant, const std::function<int (int pad)>& noteOf,
                   const std::function<int (int role)>& padOf = {});
std::string patternName (const std::string& base, int variant);          // « Funk A », « Funk B », « Funk Fill »
bool split (const std::string& name, std::string& base, int& variant);   // l'inverse ; faux si ce n'est pas un A / B / Fill
}
