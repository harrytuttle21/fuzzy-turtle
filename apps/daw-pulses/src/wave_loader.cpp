// Fuzzy DAW Pulses — S2b (26/12). Licence : GPLv3.
#include "wave_loader.h"

#include <algorithm>
#include <cstring>

WaveLoader::WaveLoader (QObject* parent) : QObject (parent)
{
    timer.setInterval (500);
    connect (&timer, &QTimer::timeout, this, [this] { retry(); });
}

void WaveLoader::want (int slot, const QString& file)
{
    if (slot < 0 || file.isEmpty() || failed.contains (key (slot, file))
        || std::any_of (jobs.begin(), jobs.end(), [&] (const Job& j) { return j.file == file; }))
        return;
    jobs.append ({ slot, file });
    if (jobs.size() == 1)
        next();
}

void WaveLoader::forget (int slot, const QString& file)
{
    failed.remove (key (slot, file));
}

void WaveLoader::next()
{
    wave.clear();
    asked.clear();
    total = -1;
    tries = 0;
    if (jobs.isEmpty())
        return timer.stop();
    ask (false);
    timer.start();
}

void WaveLoader::ask (bool again)
{
    if (jobs.isEmpty() || ! request)
        return;
    const int parts = total < 0 ? 1 : (total + kChunk - 1) / kChunk;
    int waiting = 0;
    for (int k = 0; k < parts && waiting < kAhead; ++k)
    {
        const auto it = asked.constFind (k);
        if (it != asked.constEnd() && it.value())
            continue;                                // deja la
        ++waiting;
        if (it == asked.constEnd() || again)
        {
            asked[k] = false;
            request (jobs.first().slot, k * kChunk);
        }
    }
}

void WaveLoader::retry()
{
    if (++tries < kTries)
        return ask (true);
    giveUp();                                        // moteur arrete, ou bloc retire : l'onde grossiere reste
}

void WaveLoader::giveUp()
{
    if (! jobs.isEmpty())
    {
        const Job j = jobs.takeFirst();
        failed.insert (key (j.slot, j.file));
    }
    next();
}

void WaveLoader::received (int slot, const QString& file, int first, int all, const QByteArray& part)
{
    if (jobs.isEmpty() || jobs.first().file != file || jobs.first().slot != slot || first < 0 || first % kChunk != 0)
        return;
    if (all <= 0 || (total >= 0 && all != total))    // fichier vide, ou change entre-temps
        return giveUp();
    if (total < 0)
    {
        total = all;
        wave.fill ('\0', total);
    }
    if (first >= total || part.size() != std::min (kChunk, total - first))
        return;
    std::memcpy (wave.data() + first, part.constData(), (size_t) part.size());
    asked[first / kChunk] = true;
    tries = 0;
    timer.start();
    const int parts = (total + kChunk - 1) / kChunk;
    if (std::count (asked.cbegin(), asked.cend(), true) < parts)
        return ask (false);
    const QByteArray done = wave;
    jobs.removeFirst();
    next();
    emit ready (file, done);
}
