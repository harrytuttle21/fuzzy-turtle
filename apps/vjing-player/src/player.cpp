// Fuzzy VJing Player — voir player.h. Licence : GPLv3.
#include "player.h"

#include <algorithm>
#include <cmath>

namespace video
{
static constexpr size_t kAhead = 5;                   // images decodees d'avance

ClipPtr prepare (const QString& path, QSize largest, QString& error, const std::atomic<bool>* stop)
{
    Decoder decoder;
    if (! decoder.open (path, largest, error, stop)) return {};
    auto clip = std::make_shared<Clip>();
    clip->path = path;
    clip->largest = largest;
    while (clip->first.size() < 2 || (clip->first.size() < 8 && clip->first.back()->time < 0.25))
    {
        const FramePtr f = decoder.next();
        if (f == nullptr) break;
        clip->first.push_back (f);
    }
    if (clip->first.empty()) { error = "This video cannot be decoded"; return {}; }
    clip->complete = decoder.atEnd();
    clip->info = decoder.info();
    return clip;
}

Player::Player (ClipPtr c, bool l, double s) : source (std::move (c)), loop (l), speed (s)
{
    for (const FramePtr& f : source->first) queue.push_back ({ f, f->time });
    if (source->complete && source->first.size() == 1) done = true;       // image fixe : aucun travail
    else thread = std::thread ([this] { run(); done = true; });
}
Player::~Player()
{
    askStop();
    if (thread.joinable()) thread.join();
}
void Player::askStop()
{
    { const std::lock_guard g (lock); stop = true; }
    wake.notify_all();
}
void Player::setLoop (bool on)
{
    { const std::lock_guard g (lock); loop = on; }
    wake.notify_all();
}

FramePtr Player::advance (double seconds)
{
    const std::lock_guard g (lock);
    position += seconds * speed;
    bool moved = false;
    while (queue.size() > 1 && queue[1].time <= position + 1e-4) { queue.pop_front(); moved = true; }
    const Item& now = queue.front();
    const double end = now.time + now.frame->length;
    const bool starved = queue.size() == 1 && position > end;
    if (starved) position = end;                      // on repart d'ici, sans sauter d'images ensuite
    behind = starved && ! ended && ! done;
    if (moved) wake.notify_all();
    return now.frame;
}

void Player::run()
{
    // vrai si l'image est rangee ; faux si on arrete
    const auto push = [this] (const FramePtr& f, double time)
    {
        std::unique_lock g (lock);
        wake.wait (g, [this] { return stop || queue.size() < kAhead + 1; });
        if (stop) return false;
        queue.push_back ({ f, time });
        return true;
    };
    // A la fin : vrai s'il faut recommencer. En « Once », attend qu'on repasse en « Loop »
    const auto again = [this]
    {
        std::unique_lock g (lock);
        ended = ! loop;
        wake.wait (g, [this] { return stop || loop; });
        ended = false;
        return ! stop;
    };
    const auto lengthOf = [] (const FramePtr& last) { return last->time + std::max (last->length, 0.001); };

    double base = 0;
    if (source->complete)
    {
        while (again())
        {
            base += lengthOf (source->first.back());
            for (const FramePtr& f : source->first) if (! push (f, base + f->time)) return;
        }
        return;
    }
    Decoder decoder;
    QString error;
    if (! decoder.open (source->path, source->largest, error, &stop)) { broken = true; return; }
    for (size_t i = 0; i < source->first.size(); ++i) if (stop || ! decoder.skip()) { broken = true; return; }
    double end = lengthOf (source->first.back());
    int empty = 0;
    for (;;)
    {
        while (const FramePtr f = decoder.next())
        {
            empty = 0;
            end = lengthOf (f);
            if (! push (f, base + f->time)) return;
        }
        if (stop) return;
        if (! decoder.atEnd() || ++empty > 2) { broken = true; return; }
        if (! again()) return;
        base += end;
        if (! decoder.seek (0) && ! decoder.open (source->path, source->largest, error, &stop)) { broken = true; return; }
    }
}
}
