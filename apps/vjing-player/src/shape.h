// Fuzzy VJing Player — les formes, par-dessus la video : rond, carre, triangle, etoile, croix, bandes. Rien a lire sur le disque :
// la carte graphique les dessine (shaders/shape.frag), et picture() refait la meme image, fixe, pour les vignettes. Licence : GPLv3.
// Mesures en « points » : l'image a 900 points de haut, quelle que soit sa taille ; 0,0 au centre.
#pragma once
#include "over.h"

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPainterPath>
#include <optional>

struct Shape
{
    enum Kind { Circle, Square, Triangle, Star, Cross, Bands, kKinds };
    static constexpr int kMost = 12;
    Kind kind = Circle;
    bool full = true, beat = false;                   // beat : grossit sur le temps
    QColor color { 255, 102, 0 };
    Over on = Over::Front;
    int size = 50, count = 1, spin = 0;               // pour cent ; combien ; vitesse, de -100 a 100 (0 : ne tourne pas)

    bool operator== (const Shape&) const = default;
    QString name() const;
    QJsonObject toJson() const;
    static Shape fromJson (const QJsonObject& o);     // une valeur absurde est ramenee dans ses bornes
    double turns() const { return spin / 480.0; }     // tours par seconde : 4,8 s le tour au plus vite

    static QPainterPath outlineOf (Kind k);           // d'environ 100 points de rayon
    QImage picture (QSize s) const;
};
