// Fuzzy VJing Player — voir cameras.h et camera.h. Licence : GPLv3.
#include "cameras.h"

#include <chrono>

static double clockNow() { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

namespace camera
{
void Feed::push (video::FramePtr f) { const std::lock_guard g (lock); last.swap (f); at = clockNow(); }
video::FramePtr Feed::now() const { const std::lock_guard g (lock); return last; }
double Feed::age() const { const std::lock_guard g (lock); return clockNow() - at; }
System& system() { static System s = native(); return s; }
}

Cameras::Cameras (QObject* parent) : QObject (parent)
{
    pool.setMaxThreadCount (1);
    looker.setMaxThreadCount (1);
    connect (&timer, &QTimer::timeout, this, &Cameras::tick);
    timer.start (1000);
}
Cameras::~Cameras()
{
    timer.stop();
    for (One& o : all) close (o);
    looker.waitForDone();
    pool.waitForDone();
}
QString Cameras::find (const camera::Device& d) const
{
    for (const auto& k : known) if (k.id == d.id) return k.id;
    for (const auto& k : known) if (k.name == d.name) return k.id;             // branchee sur une autre prise, ou un autre ordinateur
    return {};
}
camera::FeedPtr Cameras::feed (const QString& key) const { return all.value (key).feed; }
bool Cameras::isOn (const QString& key) const { return all.value (key).state == One::On; }
bool Cameras::isLive (const QString& key) const { const One o = all.value (key); return o.state == One::On && o.feed->now() != nullptr && o.feed->age() < 1; }
void Cameras::lookNow() { take (camera::system().devices()); }
void Cameras::take (const QList<camera::Device>& l)
{
    if (l != known || ! looked) { known = l; looked = true; emit listChanged(); }
    for (const QString& key : all.keys())
    {
        One& o = all[key];
        const bool here = ! find (o.device).isEmpty();
        if (o.state == One::On && ! here)
        {
            close (o);
            o.state = One::Lost;
            emit lost (key, o.device.name);
        }
        else if (o.state == One::Lost && here)
        {
            open (o);
            emit back (key, o.device.name);
        }
    }
}
void Cameras::turnOn (const camera::Device& d)
{
    One& o = all[d.id];
    o.device = d;
    o.used = clockNow();
    if (o.feed == nullptr) o.feed = std::make_shared<camera::Feed>();
    o.quiet = false;
    if (o.state != One::On) open (o);
}
void Cameras::prepare (const camera::Device& d)
{
    const One was = all.value (d.id);
    if (was.state != One::Off || find (d).isEmpty() || clockNow() - was.failed < 10) return;
    turnOn (d);
    all[d.id].quiet = true;
}
void Cameras::keep (const QStringList& keys) { for (const QString& k : keys) if (const auto it = all.find (k); it != all.end()) it->used = clockNow(); }
void Cameras::setLargest (QSize s)
{
    if (s == largest) return;
    largest = s;
    for (One& o : all) if (o.state == One::On) open (o);
}
void Cameras::open (One& o)
{
    close (o);
    o.state = One::On;
    o.ticket = ++tickets;
    o.opened = clockNow();
    o.source = std::make_shared<std::unique_ptr<camera::Source>>();
    pool.start ([this, key = o.device.id, id = find (o.device), size = largest, feed = o.feed, hold = o.source, ticket = o.ticket]
    {
        QString error;
        auto first = std::make_shared<std::atomic<bool>> (true);
        *hold = camera::system().open (id, size, [this, feed, first, key, ticket] (const video::FramePtr& f)
        {
            feed->push (f);
            if (first->exchange (false)) QMetaObject::invokeMethod (this, [this, key, ticket] { if (all[key].ticket == ticket) { all[key].told = false; emit ready (key); } });
        }, error);
        if (*hold == nullptr) QMetaObject::invokeMethod (this, [this, key, ticket, error] { if (One& one = all[key]; one.ticket == ticket) { one.state = One::Off; one.failed = clockNow(); if (! one.quiet) emit failed (key, error); } });
    });
}
void Cameras::close (One& o)
{
    if (o.source != nullptr) pool.start ([hold = o.source] { hold->reset(); });
    o.source = nullptr;
    o.ticket = ++tickets;
    o.state = One::Off;
}
void Cameras::tick()
{
    const double now = clockNow();
    for (const QString& key : all.keys())
    {
        One& o = all[key];
        if (o.state == One::Off) continue;
        if (now - o.used > idle) { close (o); continue; }
        // Allumee, branchee, mais muette (prise par une autre appli, capot ferme) : on le dit une fois, et on reessaie
        if (o.state != One::On || now - o.opened < 5 || o.feed->age() < 3) continue;
        const bool say = ! o.told;
        o.told = true;
        open (o);
        if (say && ! o.quiet) emit failed (key, tr ("it gives no picture"));
    }
    if (! watching || looking) return;
    looking = true;
    looker.start ([this] { const auto l = camera::system().devices(); QMetaObject::invokeMethod (this, [this, l] { looking = false; take (l); }); });
}
