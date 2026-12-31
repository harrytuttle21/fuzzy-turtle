// Fuzzy VJing Player — les webcams, vues par le systeme (camera_mac.mm : AVFoundation ; camera_linux.cpp : V4L2). Licence : GPLv3.
#pragma once
#include "decoder.h"

#include <QList>
#include <functional>
#include <mutex>

namespace camera
{
struct Device
{
    QString id, name;                                 // id : change parfois quand on la branche ailleurs ; le nom prend alors le relais
    bool operator== (const Device&) const = default;
};
// La derniere image d'une camera. Ecrite par le fil de la camera, lue par le fil de l'image : personne n'attend personne
class Feed
{
public:
    void push (video::FramePtr f);
    video::FramePtr now() const;                      // la derniere, meme vieille : debranchee, elle reste a l'ecran
    double age() const;                               // en secondes ; tres grand si rien n'est jamais arrive
private:
    mutable std::mutex lock;
    video::FramePtr last;
    double at = -1e9;
};
using FeedPtr = std::shared_ptr<Feed>;

struct Source { virtual ~Source() = default; };       // une camera allumee ; detruite : eteinte, et plus aucune image n'arrive
enum class Access { Granted, NotAsked, Denied };
using Sink = std::function<void (const video::FramePtr&)>;
struct System                                         // remplace par une fausse camera dans les tests
{
    std::function<QList<Device>()> devices;
    std::function<Access()> access;
    std::function<void (std::function<void (bool)>)> ask;                       // la question de macOS ; la reponse arrive dans un autre fil
    std::function<std::unique_ptr<Source> (const QString& id, QSize largest, Sink sink, QString& error)> open;       // lent : jamais dans le fil de l'interface
};
System& system();
System native();                                      // celui de cet ordinateur
}
