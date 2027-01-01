// Fuzzy DAW Pulses — F1 (26/12) : l'en-tete d'une piste audio (nom, M, S, R, FX, pan, volume, vumetre), le meme dans Multi Audio et
// dans la ligne AUDIO de Songs : une seule facon de le dessiner et de savoir ce qu'on touche. Licence : GPLv3.
#pragma once
#include "session.h"

#include <QPainter>
#include <QRectF>

#include <array>
#include <vector>

namespace audio
{
class TrackHeader
{
public:
    enum Part { None = -1, Mute = 0, Solo = 1, Arm = 2, Fx = 3, Pan, Fader, Sends };
    struct Look                                      // ce que la piste ne sait pas elle-meme
    {
        bool silent = false, panHeld = false, volumeHeld = false, meter = true;
        int fxCount = 0, fxState = 0;                // fxState : 1 = un effet en Bypass (orange), 2 = tous coupes (rouge)
        float level = 0, hold = 0;                   // vumetre (crête lineaire)
    };
    // arm : avec le bouton R (Multi Audio) ; left : marge a gauche
    // sends : avec le bouton des envois (BUS2)
    TrackHeader (const QRectF& box, bool arm, double left, bool sends = false) : h (box), withArm (arm), x0 (left), withSends (sends) {}
    QRectF button (int which) const;                 // Mute, Solo, Arm, Fx (vide : pas de R ici)
    QRectF sends() const;                            // BUS2 : a droite du nom, 4 barres (vide : pas d'envoi, ou pas la place)
    QRectF pan() const;                              // bouton rond, a droite de FX
    QRectF fader() const;                            // vide si la piste est trop basse
    QRectF meter() const;
    Part partAt (const QPointF& p) const;
    int volumeAt (double x) const;                   // 0-127
    void paint (QPainter& g, const session::MultiTrack& track, const Look& look) const;   // laisse la police de g
    static constexpr int kMinHeight = 18, kMaxHeight = 220, kNormal = 56;   // AH1 : 18 (avant : 32)
    bool compact() const { return h.height() < 32; } // AH1 : une seule ligne : le nom, M et S

private:
    QRectF h;
    bool withArm;
    double x0;
    bool withSends;
};

// BUS2 : les 16 premieres pistes envoient ; le bouton se voit avec les bus du Mixer, ou si la piste envoie deja quelque chose
bool showSends (const session::State& st, int track);
QString sendsTip (const session::State& st, int track);

QString volumeText (int volume);                     // « 85 (-1.4 dB) »
QString panText (int pan);                           // « C », « L20 », « R63 »

// F2 : fondus d'un bloc audio, les memes dans les deux vues. in, out : largeur de chaque fondu, en points
QRectF fadeHandle (const QRectF& block, double in, double out, int side);      // la poignee : 0 ouverture, 1 fermeture
void paintFades (QPainter& g, const QRectF& block, double in, double out);     // la zone attenuee, et la courbe
void paintFadeHandles (QPainter& g, const QRectF& block, double in, double out);

QString fineTime (double seconds);                    // MA2 : « 4:12.40 »
// MA2 : le repere END (un drapeau dans la regle, un trait dessous) et la zone de la boucle audio, les memes dans les deux vues
QRectF endFlag (double x, double top, double height);
void paintEnd (QPainter& g, double x, double top, double height, double bottom, double seconds, bool held);
void paintAudioLoop (QPainter& g, double x0, double x1, double top, double height, double bottom, double seconds, bool on);
void paintPicked (QPainter& g, const QRectF& box);   // MA1 : contour orange d'une piste choisie

// AH1 : pistes au plus court (deux fleches vers un trait) ou au plus haut (deux fleches qui s'en ecartent)
void paintHeightIcon (QPainter& g, const QRectF& box, bool tall, const QColor& color);

// Vumetres des 16 pistes : ils montent d'un coup, redescendent doucement ; la crete tient un instant
struct Meters
{
    std::array<float, 16> level {}, hold {};
    std::array<long long, 16> until {};
    void set (const std::vector<float>& peaks);
    bool fall();                                     // toutes les 50 ms ; faux : tout est retombe
};
}
