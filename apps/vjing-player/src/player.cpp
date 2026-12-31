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
    const int all = clip->info.frames, start = (int) clip->first.size();
    for (int k = 0; clip->info.direct && k < std::min (all, start); ++k)
    {
        const int n = all - 1 - k;
        const FramePtr f = n < start ? clip->first[(size_t) n] : decoder.at (n);
        if (f == nullptr) { clip->last.clear(); break; }                  // fichier coupe : il se lit au moins a l'endroit
        clip->last.push_back (f);
    }
    return clip;
}

Player::Player (ClipPtr c, bool l, double s, bool r) : source (std::move (c)), back (r && source->reversible()), loop (l), speed (s)
{
    int k = 0;
    if (back) for (const FramePtr& f : source->last) { queue.push_back ({ f, k * f->length, source->info.frames - 1 - k }); ++k; }
    else for (const FramePtr& f : source->first) queue.push_back ({ f, f->time, k++ });
    if (source->feed || (source->complete && source->first.size() == 1)) done = true;       // image fixe, webcam : aucun travail
    else thread = std::thread ([this] { if (source->reversible()) runDirect(); else run(); done = true; });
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
void Player::setReverse (bool on)
{
    {
        const std::lock_guard g (lock);
        if (! source->reversible() || on == back) return;
        back = on;
        queue.resize (1);                             // les images d'avance vont dans l'autre sens
        ++turns;
    }
    wake.notify_all();
}

FramePtr Player::advance (double seconds)
{
    if (source->feed) if (const FramePtr f = source->feed->now()) return f;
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

void Player::runDirect()
{
    const int count = source->info.frames;
    const auto kept = [&] (int n) -> FramePtr         // le debut et la fin sont deja en memoire
    {
        if (n < (int) source->first.size()) return source->first[(size_t) n];
        if (count - 1 - n < (int) source->last.size()) return source->last[(size_t) (count - 1 - n)];
        return {};
    };
    Decoder decoder;
    QString error;
    bool open = false;
    for (;;)
    {
        int n = 0, seen = 0;
        double time = 0;
        {
            std::unique_lock g (lock);
            wake.wait (g, [this] { return stop || queue.size() < kAhead + 1; });
            if (stop) return;
            const Item& tail = queue.back();
            seen = turns;
            n = tail.number + (back ? -1 : 1);
            time = tail.time + tail.frame->length;
            if (n < 0 || n >= count)
            {
                if (! loop)                           // « Once » : la derniere image reste, jusqu'a « Loop » ou un demi-tour
                {
                    ended = true;
                    wake.wait (g, [&] { return stop || loop || turns != seen; });
                    ended = false;
                    continue;
                }
                n = back ? count - 1 : 0;
            }
        }
        FramePtr f = kept (n);
        if (f == nullptr)
        {
            if (! open && ! (open = decoder.open (source->path, source->largest, error, &stop) && decoder.info().frames == count)) { broken = true; return; }
            f = decoder.at (n);
        }
        if (f == nullptr) { broken = ! stop; return; }
        const std::lock_guard g (lock);
        if (turns == seen) queue.push_back ({ f, time, n });
    }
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
