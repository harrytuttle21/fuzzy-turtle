// Fuzzy VJing Player — un clip pret a partir, et sa lecture. Licence : GPLv3.
// Le depart est immediat : les premieres images de chaque clip attendent deja en memoire. Un fil a part ouvre le fichier et prend la suite.
// Le fil de l'image n'attend jamais le disque : si une image n'est pas prete, la precedente reste.
#pragma once
#include "camera.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace video
{
struct Clip
{
    QString path;
    Info info;
    QSize largest;
    std::vector<FramePtr> first;                      // les premieres images
    std::vector<FramePtr> last;                       // les dernieres, en partant de la fin : pour partir a l'envers (clip optimise seulement)
    bool reversible() const { return ! last.empty(); }
    bool complete = false;                            // tout le clip tient dans « first » (image fixe, clip tres court)
    camera::FeedPtr feed;                             // une webcam : ni fichier, ni debut, ni fin ; la derniere image recue
};
using ClipPtr = std::shared_ptr<const Clip>;
// Lit les premieres images (0,25 s, 8 images au plus) ; vide si le fichier ne se lit pas
ClipPtr prepare (const QString& path, QSize largest, QString& error, const std::atomic<bool>* stop = nullptr);

class Player
{
public:
    Player (ClipPtr clip, bool loop, double speed, bool reverse = false);
    ~Player();                                        // attend son fil : jamais depuis le fil de l'image (voir Engine)
    FramePtr advance (double seconds);                // le temps passe ; rend l'image a montrer
    void setLoop (bool on);
    void setSpeed (double s) { speed = s; }
    void setReverse (bool on);                        // repart de l'image qu'on voit ; sans effet si le clip n'est pas optimise
    void askStop();                                   // sans attendre
    bool stopped() const { return done; }
    bool late() const { return behind; }              // le fichier n'arrive pas assez vite
    bool failed() const { return broken; }            // lecture interrompue (disque retire) : la derniere image reste
    ClipPtr clip() const { return source; }
private:
    void run();
    void runDirect();                                 // clip optimise : image par image, dans les deux sens
    struct Item { FramePtr frame; double time; int number = 0; };     // heure sans retour a zero : les boucles se suivent
    ClipPtr source;
    std::atomic<bool> back { false };
    int turns = 0;                                    // demi-tours : une image lue avant est jetee
    std::atomic<bool> loop, stop { false }, done { false }, behind { false }, broken { false };
    std::atomic<double> speed;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Item> queue;                           // la premiere est celle qu'on montre
    bool ended = false;
    double position = 0;
    std::thread thread;
};
}
