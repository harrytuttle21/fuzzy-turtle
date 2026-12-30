// Fuzzy VJing Player — voir optimize.h. Licence : GPLv3.
#include "optimize.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_DXT_STATIC
#define STB_DXT_IMPLEMENTATION
#include "../../../libs/third-party/stb/stb_dxt.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace optimize
{
static QString say (const char* t) { return QCoreApplication::translate ("Optimize", t); }

// La cadence en fraction : 29.97 = 30000 / 1001
struct Rate { int scale = 25000, step = 1000; double fps() const { return scale / double (step); } };
static Rate rateOf (double fps)
{
    const double r = std::clamp (fps, 1.0, kFastest);
    const int whole = (int) std::lround (r);
    if (std::abs (r - whole * 1000 / 1001.0) < 0.004 && std::abs (r - whole) > 0.004) return { whole * 1000, 1001 };
    return { (int) std::lround (r * 1000), 1000 };
}
qint64 bytesFor (const video::Info& i)
{
    if (i.width <= 0 || i.height <= 0) return 0;
    const double k = std::min ({ 1.0, kLargest.width() / double (i.width), kLargest.height() / double (i.height) });
    return qint64 (i.width * k * i.height * k / 2 * i.length * std::min (i.fps, kFastest));
}

// ------------------------------------------------------------------------------------------------ l'image
// Des couleurs simples, debout, sans transparence
static std::vector<uint8_t> upright (const video::Frame& f, int& w, int& h)
{
    const bool lying = f.quarter % 2 != 0;
    w = lying ? f.height : f.width;
    h = lying ? f.width : f.height;
    std::vector<uint8_t> out (size_t (w) * (size_t) h * 4);
    const auto* in = (const uint8_t*) f.plane[0].constData();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            int sx = x, sy = y;
            if (f.quarter == 1) { sx = y; sy = f.height - 1 - x; }
            else if (f.quarter == 2) { sx = f.width - 1 - x; sy = f.height - 1 - y; }
            else if (f.quarter == 3) { sx = f.width - 1 - y; sy = x; }
            const uint8_t* p = in + (size_t (sy) * (size_t) f.width + (size_t) sx) * 4;
            uint8_t* q = &out[(size_t (y) * (size_t) w + (size_t) x) * 4];
            for (int j = 0; j < 3; ++j) q[j] = p[3] == 255 ? p[j] : (uint8_t) ((p[j] * p[3] + 127) / 255);
            q[3] = 255;
        }
    return out;
}
static QByteArray compressed (const std::vector<uint8_t>& rgba, int w, int h, int threads)
{
    QByteArray out (qsizetype (w) * h / 2, Qt::Uninitialized);
    auto* to = (uint8_t*) out.data();
    const auto band = [&] (int first, int last)       // des lignes de blocs
    {
        uint8_t block[64];
        for (int by = first; by < last; ++by)
            for (int bx = 0; bx < w / 4; ++bx)
            {
                for (int y = 0; y < 4; ++y) std::memcpy (block + 16 * y, &rgba[(size_t (by * 4 + y) * (size_t) w + (size_t) bx * 4) * 4], 16);
                stb_compress_dxt_block (to + (size_t (by) * size_t (w / 4) + (size_t) bx) * 8, block, 0, STB_DXT_HIGHQUAL);
            }
    };
    const int rows = h / 4, n = std::clamp (threads, 1, rows);
    std::vector<std::thread> others;
    for (int i = 1; i < n; ++i) others.emplace_back (band, rows * i / n, rows * (i + 1) / n);
    band (0, rows / n);
    for (auto& t : others) t.join();
    return out;
}

// ------------------------------------------------------------------------------------------------ le fichier .mov
struct Box                                            // une boite du format QuickTime : sa taille, son nom, son contenu
{
    QByteArray d;
    Box& u8 (int v) { d.append ((char) v); return *this; }
    Box& u16 (int v) { return u8 (v >> 8 & 255).u8 (v & 255); }
    Box& u32 (qint64 v) { return u16 (int (v >> 16 & 0xFFFF)).u16 (int (v & 0xFFFF)); }
    Box& u64 (qint64 v) { return u32 (v >> 32 & 0xFFFFFFFFLL).u32 (v & 0xFFFFFFFFLL); }
    Box& text (const char* four) { d.append (four, 4); return *this; }
    Box& zeros (int n) { d.append (QByteArray (n, '\0')); return *this; }
    Box& add (const char* name, const Box& b) { u32 (b.d.size() + 8).text (name); d.append (b.d); return *this; }
    Box& matrix() { return u32 (0x10000).zeros (12).u32 (0x10000).zeros (12).u32 (0x40000000); }
};
static QByteArray header (int w, int h, double pixelAspect, Rate rate, qint64 frames, qint64 sample, qint64 start)
{
    const qint64 length = frames * rate.step;
    Box entry;                                        // le format : Hap1
    entry.zeros (6).u16 (1).zeros (4).text ("FZZY").zeros (4).u32 (512).u16 (w).u16 (h).u32 (72 << 16).u32 (72 << 16).zeros (4).u16 (1)
         .u8 (3).text ("Hap ").zeros (27).u16 (24).u16 (0xFFFF);
    if (std::abs (pixelAspect - 1) > 1e-4) entry.add ("pasp", Box().u32 (std::lround (pixelAspect * 10000)).u32 (10000));
    Box offsets;
    offsets.u32 (0).u32 (frames);
    for (qint64 i = 0; i < frames; ++i) offsets.u64 (start + i * sample);
    Box table;
    table.add ("stsd", Box().u32 (0).u32 (1).add ("Hap1", entry))
         .add ("stts", Box().u32 (0).u32 (1).u32 (frames).u32 (rate.step))
         .add ("stsc", Box().u32 (0).u32 (1).u32 (1).u32 (1).u32 (1))
         .add ("stsz", Box().u32 (0).u32 (sample).u32 (frames))
         .add ("co64", offsets);
    const Box info = Box().add ("vmhd", Box().u32 (1).u16 (0x40).u16 (0x8000).u16 (0x8000).u16 (0x8000))
                          .add ("hdlr", Box().u32 (0).text ("dhlr").text ("url ").zeros (12).u8 (0))
                          .add ("dinf", Box().add ("dref", Box().u32 (0).u32 (1).add ("url ", Box().u32 (1))))
                          .add ("stbl", table);
    const Box media = Box().add ("mdhd", Box().u32 (0).zeros (8).u32 (rate.scale).u32 (length).u16 (0x7FFF).u16 (0))
                           .add ("hdlr", Box().u32 (0).text ("mhlr").text ("vide").zeros (12).u8 (0))
                           .add ("minf", info);
    const Box track = Box().add ("tkhd", Box().u32 (0xF).zeros (8).u32 (1).zeros (4).u32 (length).zeros (8).u16 (0).u16 (0).u16 (0).u16 (0).matrix()
                                              .u32 (std::lround (w * pixelAspect * 65536)).u32 (qint64 (h) << 16))
                           .add ("mdia", media);
    const Box movie = Box().add ("mvhd", Box().u32 (0).zeros (8).u32 (rate.scale).u32 (length).u32 (0x10000).u16 (0x100).zeros (10).matrix().zeros (24).u32 (2))
                           .add ("trak", track);
    return Box().add ("moov", movie).d;
}

// ------------------------------------------------------------------------------------------------ le travail
void Job::run()
{
    const QString part = to + ".part";
    QFile out (part);
    const auto giveUp = [&] (const QString& why) { out.close(); QFile::remove (part); error = why; };
    video::Decoder decoder;
    QString why;
    if (! decoder.open (from, kLargest, why, &stop, true, true)) return giveUp (stop ? "stopped" : why);
    if (! QDir().mkpath (QFileInfo (to).absolutePath()) || ! out.open (QIODevice::WriteOnly)) return giveUp (say ("cannot write in the folder"));
    const Rate rate = rateOf (decoder.info().fps);
    const double fps = rate.fps(), expected = std::max (0.001, decoder.info().length);
    const int threads = std::clamp ((int) std::thread::hardware_concurrency() - 2, 1, 8);       // l'appli reste souple pendant ce temps
    const QByteArray start = Box().add ("ftyp", Box().text ("qt  ").u32 (0x20050300).text ("qt  ")).u32 (1).text ("mdat").d;
    out.write (start + QByteArray (8, '\0'));         // la taille des images : ecrite a la fin
    const qint64 first = out.pos();

    int w = 0, h = 0;
    double aspect = 1;
    qint64 frames = 0;
    QByteArray sample;                                // l'image compressee en cours
    video::FramePtr now = decoder.next(), next = now ? decoder.next() : nullptr;
    if (now == nullptr) return giveUp (stop ? QString ("stopped") : say ("this video cannot be decoded"));
    for (bool fresh = true; now != nullptr; )
    {
        while (paused && ! stop) std::this_thread::sleep_for (std::chrono::milliseconds (50));
        if (stop) return giveUp ("stopped");
        // Cadence fixe : la video d'un telephone varie, une image manquante est remplacee par la precedente
        const double t = double (frames) / fps;
        while (next != nullptr && next->time <= t + 0.25 / fps) { now = next; next = decoder.next(); fresh = true; }
        if (next == nullptr)
        {
            if (! stop && ! decoder.atEnd()) return giveUp (say ("the video stops being readable before its end"));
            if (frames > 0 && t >= now->time + now->length - 0.25 / fps) break;
        }
        if (fresh)
        {
            int fw = 0, fh = 0;
            const auto picture = upright (*now, fw, fh);
            if (frames == 0) { w = fw; h = fh; aspect = now->quarter % 2 ? 1 / now->pixelAspect : now->pixelAspect; }
            if (fw != w || fh != h) return giveUp (say ("the size of the picture changes during the video"));
            const QByteArray blocks = compressed (picture, w, h, threads);
            const auto n = (quint32) blocks.size();   // au plus 1 Mo : tient dans 24 bits
            const char head[4] { char (n & 255), char (n >> 8 & 255), char (n >> 16 & 255), char (0xAB) };
            sample = QByteArray (head, 4) + blocks;
            fresh = false;
        }
        if (out.write (sample) != sample.size()) return giveUp (say ("the disk is full"));
        ++frames;
        done = std::min (0.999, double (frames) / fps / expected);
    }
    if (stop) return giveUp ("stopped");
    const qint64 end = out.pos();
    const QByteArray moov = header (w, h, aspect, rate, frames, sample.size(), first);
    const Box size = Box().u64 (end - first + 16);
    if (out.write (moov) != moov.size() || ! out.seek (first - 8) || out.write (size.d) != 8 || ! out.flush()) return giveUp (say ("the disk is full"));
    out.close();
    if (out.error() != QFileDevice::NoError || ! QFile::rename (part, to)) return giveUp (say ("cannot write in the folder"));
    done = 1;
}
}
