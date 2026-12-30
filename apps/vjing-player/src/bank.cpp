// Fuzzy VJing Player — voir bank.h. Licence : GPLv3.
#include "bank.h"

#include <QFileInfo>
#include <QPainter>
#include <QSettings>
#include <algorithm>
#include <tuple>

using video::Frame;

static const QStringList& endings()
{
    static const QStringList l { "mov", "mp4", "m4v", "mkv", "webm", "avi", "mpg", "mpeg", "ts", "mts", "m2ts", "gif", "png", "jpg", "jpeg" };
    return l;
}
bool Bank::isVideo (const QString& path) { return endings().contains (QFileInfo (path).suffix().toLower()); }
QString Bank::filter() { return "*." + endings().join (" *."); }

// Une petite image pour la vignette (couleurs approchees : la vraie conversion est faite par la carte graphique)
static QImage pictureOf (const Frame& f)
{
    const int w = 320, h = 180;
    QImage out (w, h, QImage::Format_RGB32);
    out.fill (Qt::black);
    const double room = w / double (h), a = f.aspect();
    const int pw = a < room ? int (h * a) : w, ph = a < room ? h : int (w / a), px = (w - pw) / 2, py = (h - ph) / 2;
    const auto byte = [] (double v) { return (int) std::clamp (v, 0.0, 255.0); };
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x)
        {
            double u = (x + 0.5) / pw, v = (y + 0.5) / ph;
            if (f.quarter == 1) std::tie (u, v) = std::make_pair (v, 1 - u);
            else if (f.quarter == 2) { u = 1 - u; v = 1 - v; }
            else if (f.quarter == 3) std::tie (u, v) = std::make_pair (1 - v, u);
            const int sx = std::min (f.width - 1, int (u * f.width)), sy = std::min (f.height - 1, int (v * f.height));
            const auto* p0 = (const uchar*) f.plane[0].constData();
            QRgb c;
            if (f.kind == Frame::Rgba) { const auto* p = p0 + (qsizetype (sy) * f.width + sx) * 4; c = qRgb (p[0] * p[3] / 255, p[1] * p[3] / 255, p[2] * p[3] / 255); }
            else
            {
                const int cw = (f.width + 1) / 2;
                const qsizetype at = qsizetype (sy / 2) * cw + sx / 2;
                double Y = p0[qsizetype (sy) * f.width + sx];
                double U = f.kind == Frame::Nv12 ? (uchar) f.plane[1][at * 2] : (uchar) f.plane[1][at];
                double V = f.kind == Frame::Nv12 ? (uchar) f.plane[1][at * 2 + 1] : (uchar) f.plane[2][at];
                U -= 128; V -= 128;
                if (! f.fullRange) { Y = (Y - 16) * 255 / 219; U *= 255.0 / 224; V *= 255.0 / 224; }
                c = f.bt601 ? qRgb (byte (Y + 1.402 * V), byte (Y - 0.344 * U - 0.714 * V), byte (Y + 1.772 * U))
                            : qRgb (byte (Y + 1.5748 * V), byte (Y - 0.187 * U - 0.468 * V), byte (Y + 1.8556 * U));
            }
            out.setPixel (px + x, py + y, c);
        }
    return out;
}

Bank::Bank (QObject* parent) : QObject (parent) { pool.setMaxThreadCount (2); }
Bank::~Bank()
{
    closing = true;
    pool.clear();
    pool.waitForDone();
}

void Bank::load (int i)
{
    Slot& s = places[(size_t) i];
    s.ticket = ++tickets;
    s.state = Slot::Loading;
    emit changed (i);
    pool.start ([this, i, ticket = s.ticket, path = s.path, size = largest, wantPicture = s.picture.isNull()]
    {
        QString error;
        const bool there = QFileInfo (path).isFile();
        const video::ClipPtr clip = there ? video::prepare (path, size, error, &closing) : nullptr;
        QImage picture;
        if (clip && wantPicture && ! closing)
        {
            video::FramePtr f = clip->first.back();
            // Au tiers du clip : la premiere image est souvent noire
            if (video::Decoder d; ! clip->complete && clip->info.length > 0.5 && d.open (path, { 640, 360 }, error, &closing, false) && d.seek (clip->info.length / 3))
            {
                // Depuis l'image cle qui precede, jusqu'au bon moment (90 images au plus)
                const double wanted = clip->info.length / 3;
                for (int k = 0; k < 90 && ! closing; ++k)
                {
                    const auto better = d.next();
                    if (better == nullptr) break;
                    f = better;
                    if (f->time >= wanted) break;
                }
            }
            picture = pictureOf (*f);
        }
        QMetaObject::invokeMethod (this, [this, i, ticket, there, clip, picture, error]
        {
            Slot& now = places[(size_t) i];
            if (now.ticket != ticket) return;
            now.state = clip ? Slot::Ready : there ? Slot::Bad : Slot::Missing;
            now.clip = clip;
            now.error = clip ? QString() : there ? error : tr ("The file is not there");
            if (! picture.isNull()) now.picture = picture;
            emit changed (i);
        });
    });
}
void Bank::setLargest (QSize s)
{
    if (s == largest) return;
    largest = s;
    for (int i = 0; i < kSlots; ++i) if (at (i).state != Slot::Empty) load (i);
}
void Bank::put (int i, const QString& path, bool loop, int speed)
{
    Slot& s = places[(size_t) i];
    s = {};
    s.path = QFileInfo (path).absoluteFilePath();
    s.name = QFileInfo (path).completeBaseName();
    s.loop = loop;
    s.speed = std::clamp (speed, 25, 200);
    load (i);
}
int Bank::add (const QStringList& files, int from)
{
    int n = 0, i = from;
    for (const QString& f : files)
    {
        if (! isVideo (f)) continue;
        int tried = 0;
        while (tried < kSlots && at (i % kSlots).state != Slot::Empty) { ++i; ++tried; }
        if (tried == kSlots) break;
        put (i % kSlots, f);
        ++n;
    }
    return n;
}
void Bank::clear (int i) { places[(size_t) i] = {}; emit changed (i); }
void Bank::swap (int a, int b)
{
    std::swap (places[(size_t) a], places[(size_t) b]);
    for (int i : { a, b })
        if (at (i).state == Slot::Loading) load (i);  // sa reponse irait a l'ancienne place
        else emit changed (i);
}
void Bank::setLoop (int i, bool on) { places[(size_t) i].loop = on; emit changed (i); }
void Bank::setSpeed (int i, int percent) { places[(size_t) i].speed = std::clamp (percent, 25, 200); emit changed (i); }
void Bank::retryMissing() { for (int i = 0; i < kSlots; ++i) if (at (i).state == Slot::Missing && QFileInfo (at (i).path).isFile()) load (i); }

void Bank::save() const
{
    QSettings q;
    q.beginWriteArray ("bank", kSlots);
    for (int i = 0; i < kSlots; ++i)
    {
        q.setArrayIndex (i);
        q.setValue ("path", at (i).path);
        q.setValue ("loop", at (i).loop);
        q.setValue ("speed", at (i).speed);
    }
    q.endArray();
}
void Bank::restore()
{
    QSettings q;
    const int n = std::min (kSlots, q.beginReadArray ("bank"));
    for (int i = 0; i < n; ++i)
    {
        q.setArrayIndex (i);
        if (const QString path = q.value ("path").toString(); ! path.isEmpty()) put (i, path, q.value ("loop", true).toBool(), q.value ("speed", 100).toInt());
    }
    q.endArray();
}
