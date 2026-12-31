// Fuzzy VJing Player — allumer et eteindre les webcams, sans jamais faire attendre la fenetre ni l'image. Licence : GPLv3.
#pragma once
#include "camera.h"

#include <QHash>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>

class Cameras : public QObject
{
    Q_OBJECT
public:
    explicit Cameras (QObject* parent = nullptr);
    ~Cameras() override;
    // Une camera est designee par « key » : le numero qu'elle avait quand on l'a choisie
    const QList<camera::Device>& list() const { return known; }
    void lookNow();                                   // tout de suite (menu) ; sinon chaque seconde, a part, si « watch »
    void watch (bool on) { watching = on; }
    QString find (const camera::Device& d) const;     // son numero d'aujourd'hui, ou rien si elle n'est pas branchee
    camera::FeedPtr feed (const QString& key) const;  // vide si elle n'a jamais ete allumee
    bool isLive (const QString& key) const;           // allumee, et ses images arrivent
    bool isOn (const QString& key) const;
    void turnOn (const camera::Device& d);
    void prepare (const camera::Device& d);           // pareil, d'avance : un echec ne se dit pas, et il attend avant de recommencer
    bool hasLooked() const { return looked; }
    void keep (const QStringList& keys);              // celles qui servent ; les autres s'eteignent au bout d'un moment
    void setLargest (QSize s);
    int idle = 60;                                    // secondes
signals:
    void listChanged();
    void ready (const QString& key);                  // sa premiere image
    void failed (const QString& key, const QString& why);
    void lost (const QString& key, const QString& name);
    void back (const QString& key, const QString& name);
private:
    struct One
    {
        camera::Device device;
        camera::FeedPtr feed;
        std::shared_ptr<std::unique_ptr<camera::Source>> source;               // touche seulement dans « pool »
        enum { Off, On, Lost } state = Off;
        int ticket = 0;
        double used = 0, opened = 0, failed = -1e9;
        bool told = false;                            // « aucune image » : dit une fois
        bool quiet = false;
    };
    void tick();
    void take (const QList<camera::Device>& l);
    void open (One& o);
    void close (One& o);
    QHash<QString, One> all;
    QList<camera::Device> known;
    QThreadPool pool, looker;                         // un fil pour allumer et eteindre, dans l'ordre ; un pour regarder ce qui est branche
    QTimer timer;
    QSize largest { 1280, 720 };
    bool watching = false, looking = false, looked = false;
    int tickets = 0;
};
