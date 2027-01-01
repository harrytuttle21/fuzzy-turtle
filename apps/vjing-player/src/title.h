// Fuzzy VJing Player — les textes, par-dessus la video et la forme : police, taille, couleur, fixes ou qui defilent. Licence : GPLv3.
// Qt ecrit le texte dans une image (draw), une fois ; la carte graphique la pose et la deplace (shaders/title.frag).
// Memes mesures que les formes : l'ecran a 900 points de haut et 1600 de large, 0,0 au centre.
#pragma once
#include "over.h"

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPointF>

struct Title
{
    enum Move { Still, Sideways, Up, kMoves };
    enum Place { Top, Middle, Bottom, kPlaces };
    enum Side { Left, Center, Right, kSides };
    static constexpr int kLongest = 200;
    QString text = "TITLE", font = "Helvetica Neue";
    QColor color { 255, 255, 255 };
    int size = 50, speed = 50;                        // pour cent
    Move move = Still;
    Place place = Middle;
    Side side = Center;
    bool stacked = false;                             // ecriture verticale : les lettres droites, l'une sous l'autre
    int angle = 0;                                    // degres, dans le sens d'une montre
    Over on = Over::Front;
    bool beat = false;                                // grossit sur le temps

    bool operator== (const Title&) const = default;
    QString name() const;                             // pour sa place
    QJsonObject toJson() const;
    static Title fromJson (const QJsonObject& o);     // une valeur absurde est ramenee dans ses bornes
    static QString clean (const QString& t);          // une ligne, pas trop longue
    bool fontIsHere() const;

    // Le texte seul, droit, sur du transparent. Coupe en lignes (ou en colonnes) entre deux mots, puis reduit, pour tenir dans l'ecran une
    // fois tourne ; sans limite dans le sens ou il defile. La carte graphique le tourne
    struct Drawn { QImage image; double width = 0, height = 0, wide = 0, high = 0; };       // en points ; wide, high : la place qu'il prend, tourne
    Drawn draw (double pixelsPerPoint) const;
    double velocity() const { return move == Still ? 0 : move == Up ? 30 + 3 * speed : 60 + 6 * speed; }      // points par seconde
    QPointF at (const Drawn& d, double travelled) const;                // son centre
    QImage picture (QSize s) const;                   // la vignette : a sa place, arrete
};
