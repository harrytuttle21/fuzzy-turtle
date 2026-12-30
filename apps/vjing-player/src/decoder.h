// Fuzzy VJing Player — lire les images d'une video avec FFmpeg. Rien de FFmpeg ne sort d'ici. Licence : GPLv3.
#pragma once
#include <QByteArray>
#include <QSize>
#include <QString>
#include <atomic>
#include <memory>

namespace video
{
// Une image prete pour la carte graphique. Jamais modifiee apres sa creation : plusieurs lecteurs la partagent sans la copier
struct Frame
{
    enum Kind { Rgba = 0, Nv12 = 1, I420 = 2, Bc1 = 3 };        // Bc1 : HAP, compressee telle que la carte graphique la lit
    Kind kind = Rgba;
    int width = 0, height = 0;
    QByteArray plane[3];                              // sans bourrage : largeur x octets par ligne
    bool bt601 = false, fullRange = false;            // comment passer du YUV aux couleurs
    int quarter = 0;                                  // a tourner, en quarts de tour vers la droite (telephones)
    double pixelAspect = 1;
    double time = 0, length = 0;                      // en secondes, depuis le debut du clip
    double aspect() const { const double a = width * pixelAspect / height; return quarter % 2 ? 1 / a : a; }
    qsizetype bytes() const { return plane[0].size() + plane[1].size() + plane[2].size(); }
};
using FramePtr = std::shared_ptr<const Frame>;

struct Info
{
    int width = 0, height = 0;                        // comme on la voit (une fois tournee)
    double fps = 0, length = 0;
    QString codec;
    bool hardware = false;                            // decodee par la puce
    int frames = 0;                                   // connu seulement si « direct »
    bool direct = false;                              // HAP simple : chaque image se lit seule, sans calcul, dans les deux sens
};
// Une image Bc1 en RGBA (carte graphique qui ne la lit pas), et un seul de ses points
FramePtr unpacked (const Frame& f);
void pixelOf (const Frame& f, int x, int y, uchar rgb[3]);

class Decoder
{
public:
    Decoder();
    ~Decoder();
    // stop : devient vrai quand on n'en veut plus ; rend la main meme si le disque ne repond pas
    bool open (const QString& path, QSize largest, QString& error, const std::atomic<bool>* stop = nullptr, bool hardware = true, bool rgba = false);
    // rgba : toujours des couleurs simples, taille multiple de 4 (pour fabriquer du HAP)
    const Info& info() const;
    FramePtr next();                                  // l'image suivante ; vide a la fin ou en cas d'erreur (atEnd les distingue)
    bool skip();                                      // passe une image sans la convertir
    bool atEnd() const;
    FramePtr at (int number);                         // une image precise (« direct » seulement) ; les suivantes sont dans l'ordre
    bool seek (double seconds);                       // va a l'image cle qui precede ; 0 = le debut
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
}
