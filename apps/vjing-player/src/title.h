// Fuzzy VJing Player — les textes, par-dessus la video et la forme : police, taille, couleur, fixes ou qui defilent. Licence : GPLv3.
// Qt ecrit le texte dans une image (draw), une fois ; la carte graphique la pose et la deplace (shaders/title.frag).
// Memes mesures que les formes : l'ecran a 900 points de haut et 1600 de large, 0,0 au centre.
#pragma once
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPointF>

struct Title
{
    enum Move { Still, Sideways, Up, kMoves };
    enum Place { Top, Middle, Bottom, kPlaces };
    static constexpr int kLongest = 200;
    QString text = "TITLE", font = "Helvetica Neue";
    QColor color { 255, 255, 255 };
    int size = 50, speed = 50;                        // pour cent
    Move move = Still;
    Place place = Middle;
    bool beat = false;                                // grossit sur le temps

    bool operator== (const Title&) const = default;
    QString name() const;                             // pour sa place
    QJsonObject toJson() const;
    static Title fromJson (const QJsonObject& o);     // une valeur absurde est ramenee dans ses bornes
    static QString clean (const QString& t);          // une ligne, pas trop longue
    bool fontIsHere() const;

    // Le texte seul, sur du transparent. Fixe ou vers le haut : coupe en lignes ; trop grand : reduit. De cote : une seule ligne
    struct Drawn { QImage image; double width = 0, height = 0; };       // en points
    Drawn draw (double pixelsPerPoint) const;
    double velocity() const { return move == Still ? 0 : move == Up ? 30 + 3 * speed : 60 + 6 * speed; }      // points par seconde
    QPointF at (const Drawn& d, double travelled) const;                // son centre
    QImage picture (QSize s) const;                   // la vignette : a sa place, arrete
};
