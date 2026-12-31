// Fuzzy VJing Player — voir bank.h. Licence : GPLv3.
#include "bank.h"

#include <QFileInfo>
#include <QPainter>
#include <QDir>
#include <QJsonObject>
#include <algorithm>
#include <tuple>

using video::Frame;

static const QStringList& endings()
{
    static const QStringList l { "mov", "mp4", "m4v", "mkv", "webm", "avi", "mpg", "mpeg", "ts", "mts", "m2ts", "gif", "png", "jpg", "jpeg" };
    return l;
}
bool Bank::isPicture (const QString& path) { return QStringList { "png", "jpg", "jpeg" }.contains (QFileInfo (path).suffix().toLower()); }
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
            if (f.kind == Frame::Bc1) { uchar p[3]; video::pixelOf (f, sx, sy, p); c = qRgb (p[0], p[1], p[2]); }
            else if (f.kind == Frame::Rgba) { const auto* p = p0 + (qsizetype (sy) * f.width + sx) * 4; c = qRgb (p[0] * p[3] / 255, p[1] * p[3] / 255, p[2] * p[3] / 255); }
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

Bank::Bank (QObject* parent) : QObject (parent)
{
    pool.setMaxThreadCount (2);
    sheets.push_back ({ tr ("Bank 1"), {}, ++stamps });
}
Bank::~Bank()
{
    pool.clear();
    for (Sheet& s : sheets) for (Slot& p : s.slots_) if (p.stop) *p.stop = true;
    pool.waitForDone();
}

// ------------------------------------------------------------------------------------------------ les banques
void Bank::show (int b)
{
    if (b < 0 || b >= count() || b == now) return;
    now = b;
    sheets[(size_t) b].seen = ++stamps;
    for (int i = 0; i < kSlots; ++i)
        if (const auto s = at (i).state; s == Slot::Resting || s == Slot::Loading) load (b, i);   // passe devant les autres
    emit banksChanged();
    for (int i = 0; i < kSlots; ++i) emit changed (i);
    trim();
}
int Bank::addBank (const QString& name)
{
    if (count() >= kMost) return -1;
    QString n = name;
    for (int k = count() + 1; n.isEmpty(); ++k)
    {
        n = tr ("Bank %1").arg (k);
        for (const Sheet& s : sheets) if (s.name == n) { n.clear(); break; }
    }
    sheets.push_back ({ n, {}, 0 });
    emit banksChanged();
    emit touched();
    return count() - 1;
}
void Bank::rename (int b, const QString& name)
{
    if (b < 0 || b >= count() || name.trimmed().isEmpty()) return;
    sheets[(size_t) b].name = name.trimmed().left (40);
    emit banksChanged();
    emit touched();
}
void Bank::removeBank (int b)
{
    if (b < 0 || b >= count() || count() == 1) return;
    for (Slot& p : sheets[(size_t) b].slots_) if (p.stop) *p.stop = true;
    const int next = b < now ? now - 1 : std::min (now, count() - 2);
    const bool same = b != now;
    sheets.erase (sheets.begin() + b);
    now = same ? next : -1;
    if (same)
        emit banksChanged();
    else
        show (next);
    emit touched();
}
bool Bank::isEmpty (int b) const { for (const Slot& s : sheets[(size_t) b].slots_) if (s.state != Slot::Empty) return false; return true; }
bool Bank::isEmpty() const { for (int b = 0; b < count(); ++b) if (! isEmpty (b)) return false; return true; }
int Bank::find (int id) const { for (int i = 0; id > 0 && i < kSlots; ++i) if (at (i).id == id) return i; return -1; }

// ------------------------------------------------------------------------------------------------ lire
void Bank::load (int b, int i)
{
    Slot& s = place (b, i);
    if (s.own() || s.camera) { if (b == now) emit changed (i); return; }          // rien a lire
    if (s.stop) *s.stop = true;
    s.stop = std::make_shared<std::atomic<bool>> (false);
    s.ticket = ++tickets;
    s.state = Slot::Loading;
    if (b == now) emit changed (i);
    pool.start ([this, ticket = s.ticket, stop = s.stop, path = s.path, known = s.size, copy = s.optimized, size = largest, folders = search, wantPicture = s.picture.isNull()]
    {
        if (*stop) return;
        QString error, real = path;
        bool there = QFileInfo (path).isFile();
        for (const QString& f : folders)              // il a bouge : meme nom, meme taille
        {
            if (there) break;
            const QFileInfo other (f + "/" + QFileInfo (path).fileName());
            if (other.isFile() && (known == 0 || other.size() == known)) { real = other.absoluteFilePath(); there = true; }
        }
        // La copie HAP d'abord. Plus la bonne si l'original a ete refait depuis ; inutile de l'avoir encore pour s'en servir
        const bool stale = ! copy.isEmpty() && there && known > 0 && QFileInfo (real).size() != known;
        video::ClipPtr clip;
        if (! copy.isEmpty() && ! stale && QFileInfo (copy).isFile()) clip = video::prepare (copy, size, error, stop.get());
        const bool fast = clip != nullptr;
        if (! fast && there) clip = video::prepare (real, size, error, stop.get());
        const QString& played = fast ? copy : real;
        QImage picture;
        if (clip && wantPicture && ! *stop)
        {
            video::FramePtr f = clip->first.back();
            // Au tiers du clip : la premiere image est souvent noire
            if (video::Decoder d; ! clip->complete && clip->info.length > 0.5 && d.open (played, { 640, 360 }, error, stop.get(), false) && d.seek (clip->info.length / 3))
            {
                // Depuis l'image cle qui precede, jusqu'au bon moment (90 images au plus)
                const double wanted = clip->info.length / 3;
                for (int k = 0; k < 90 && ! *stop; ++k)
                {
                    const auto better = d.next();
                    if (better == nullptr) break;
                    f = better;
                    if (f->time >= wanted) break;
                }
            }
            picture = pictureOf (*f);
        }
        const qint64 bytes = there ? QFileInfo (real).size() : 0;
        QMetaObject::invokeMethod (this, [this, ticket, there, stale, fast, clip, picture, error, real, bytes]
        {
            for (int bank = 0; bank < count(); ++bank)
                for (int n = 0; n < kSlots; ++n)
                {
                    Slot& p = place (bank, n);
                    if (p.ticket != ticket) continue;
                    const bool moved = there && real != p.path;
                    p.state = clip ? Slot::Ready : there ? Slot::Bad : Slot::Missing;
                    p.clip = clip;
                    p.fast = fast;
                    if (stale) { p.optimized.clear(); emit touched(); }
                    p.error = clip ? QString() : there ? error : tr ("The file is not there");
                    p.path = real;
                    if (there) p.size = bytes;
                    if (clip) p.length = clip->info.length;
                    if (! picture.isNull()) p.picture = picture;
                    const int id = p.id;
                    if (bank == now) emit changed (n);
                    if (moved) { emit foundAgain (id); emit touched(); }
                    emit loaded (id);
                    trim();
                    return;
                }
        });
    }, b == now ? 10 : 0);
}
static double weight (const Slot& s)
{
    qsizetype n = 0;
    if (s.clip) { for (const auto& f : s.clip->first) n += f->bytes(); for (const auto& f : s.clip->last) n += f->bytes(); }
    return double (n) / 1e6;
}
double Bank::megabytes() const { double n = 0; for (const Sheet& s : sheets) for (const Slot& p : s.slots_) n += weight (p); return n; }
void Bank::trim()                                     // la banque vue il y a le plus longtemps laisse sa place ; jamais celle qu'on voit
{
    double total = megabytes();
    while (total > budget)
    {
        int oldest = -1;
        for (int b = 0; b < count(); ++b)
        {
            const Sheet& s = sheets[(size_t) b];
            if (b == now || (oldest >= 0 && s.seen >= sheets[(size_t) oldest].seen)) continue;
            if (std::any_of (s.slots_.begin(), s.slots_.end(), [] (const Slot& p) { return p.clip != nullptr; })) oldest = b;
        }
        if (oldest < 0) return;
        for (Slot& p : sheets[(size_t) oldest].slots_)
            if (p.clip) { total -= weight (p); p.clip = nullptr; if (p.state == Slot::Ready) p.state = Slot::Resting; }
    }
}
void Bank::setLargest (QSize s)
{
    if (s == largest) return;
    largest = s;
    for (int step : { 0, 1 })                         // la banque affichee d'abord
        for (int b = 0; b < count(); ++b)
            for (int i = 0; i < kSlots; ++i)
                if ((b == now) == (step == 0) && at (b, i).state != Slot::Empty) load (b, i);
}
void Bank::retryMissing()
{
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots; ++i)
            if (const Slot& s = at (b, i); s.state == Slot::Missing && (QFileInfo (s.path).isFile() || (! s.optimized.isEmpty() && QFileInfo (s.optimized).isFile()))) load (b, i);
}
int Bank::lookIn (const QString& folder)
{
    int n = 0;
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots; ++i)
        {
            Slot& s = place (b, i);
            const QFileInfo f (folder + "/" + QFileInfo (s.path).fileName());
            if (s.state != Slot::Missing || ! f.isFile()) continue;
            s.path = f.absoluteFilePath();
            load (b, i);
            ++n;
        }
    if (n > 0) emit touched();
    return n;
}
int Bank::missing() const { int n = 0; for (const Sheet& s : sheets) for (const Slot& p : s.slots_) n += p.state == Slot::Missing && ! p.camera; return n; }
void Bank::changePaths (const QHash<QString, QString>& to)
{
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots; ++i)
        {
            Slot& s = place (b, i);
            const auto it = to.find (s.path), copy = to.find (s.optimized);
            if (s.state == Slot::Empty || (it == to.end() && copy == to.end())) continue;
            if (it != to.end()) s.path = *it;
            if (copy != to.end()) s.optimized = *copy;
            load (b, i);
        }
}

// ------------------------------------------------------------------------------------------------ ranger
void Bank::put (int b, int i, const QString& path, bool loop, int speed, bool reverse, const QString& optimized)
{
    Slot& s = place (b, i);
    if (s.stop) *s.stop = true;
    s = {};
    s.id = ++ids;
    s.path = QFileInfo (path).absoluteFilePath();
    s.name = QFileInfo (path).completeBaseName();
    s.loop = loop;
    s.speed = std::clamp (speed, 25, 200);
    s.reverse = reverse;
    s.optimized = optimized;
    load (b, i);
    emit touched();
}
static constexpr QSize kPicture (320, 180);
void Bank::dress (Slot& p)
{
    if (p.camera)                                     // un dessin de camera : elle est eteinte tant qu'on ne s'en sert pas
    {
        p.name = p.camera->name;
        p.picture = QImage (kPicture, QImage::Format_RGB32);
        p.picture.fill (QColor (24, 26, 34));
        QPainter q (&p.picture);
        q.setRenderHint (QPainter::Antialiasing);
        q.setPen (Qt::NoPen);
        q.setBrush (QColor (150, 154, 170));
        q.drawRoundedRect (QRectF (100, 56, 82, 68), 12, 12);
        q.drawPolygon (QPolygonF { { 190, 82 }, { 222, 62 }, { 222, 118 }, { 190, 98 } });
        return;
    }
    p.name = p.shape ? p.shape->name() : p.title->name();
    p.picture = p.shape ? p.shape->picture (kPicture) : p.title->picture (kPicture);
}
Slot& Bank::fresh (int b, int i)
{
    Slot& p = place (b, i);
    if (p.stop) *p.stop = true;
    p = {};
    p.id = ++ids;
    p.state = Slot::Ready;
    return p;
}
void Bank::putShape (int b, int i, const Shape& s)
{
    Slot& p = fresh (b, i);
    p.shape = s;
    dress (p);
    if (b == now) emit changed (i);
    emit touched();
}
void Bank::putTitle (int b, int i, const Title& t)
{
    Slot& p = fresh (b, i);
    p.title = t;
    dress (p);
    if (b == now) emit changed (i);
    emit touched();
}
void Bank::putCamera (int i, const camera::Device& d)
{
    Slot& p = fresh (now, i);
    p.camera = d;
    p.state = Slot::Loading;                          // jusqu'a ce qu'on sache si elle est branchee
    dress (p);
    emit changed (i);
    emit touched();
}
bool Bank::hasCameras() const { for (const Sheet& s : sheets) for (const Slot& p : s.slots_) if (p.camera) return true; return false; }
void Bank::setCameras (const std::function<bool (const camera::Device&)>& here)
{
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots; ++i)
        {
            Slot& p = place (b, i);
            if (! p.camera) continue;
            const auto state = here (*p.camera) ? Slot::Ready : Slot::Missing;
            if (state == p.state) continue;
            p.state = state;
            p.error = state == Slot::Ready ? QString() : tr ("not connected");
            if (b == now) emit changed (i);
            emit loaded (p.id);
        }
}
void Bank::setShape (int i, const Shape& s)
{
    Slot& p = place (now, i);
    if (! p.shape || *p.shape == s) return;
    p.shape = s;
    dress (p);
    emit changed (i);
    emit touched();
}
void Bank::setTitle (int i, const Title& t)
{
    Slot& p = place (now, i);
    if (! p.title || *p.title == t) return;
    p.title = t;
    dress (p);
    emit changed (i);
    emit touched();
}
int Bank::firstEmpty() const { for (int i = 0; i < kSlots; ++i) if (at (i).state == Slot::Empty) return i; return -1; }
bool Bank::has (int id) const { for (const Sheet& s : sheets) for (const Slot& p : s.slots_) if (id > 0 && p.id == id) return true; return false; }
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
void Bank::clear (int i)
{
    if (Slot& s = place (now, i); s.stop) *s.stop = true;
    place (now, i) = {};
    emit changed (i);
    emit touched();
}
void Bank::swap (int a, int b)
{
    std::swap (place (now, a), place (now, b));
    emit changed (a);
    emit changed (b);
    emit touched();
}
bool Bank::copyTo (int i, int b)
{
    const Slot& s = at (i);
    if (s.state == Slot::Empty || b < 0 || b >= count()) return false;
    for (int n = 0; n < kSlots; ++n)
        if (at (b, n).state == Slot::Empty) { if (s.shape) putShape (b, n, Shape (*s.shape)); else if (s.title) putTitle (b, n, Title (*s.title)); else if (s.camera) { const int id = ++ids; Slot& p = place (b, n); p = Slot (s); p.id = id; emit touched(); } else put (b, n, s.path, s.loop, s.speed, s.reverse, s.optimized); return true; }
    return false;
}
void Bank::setLoop (int i, bool on) { place (now, i).loop = on; emit changed (i); emit touched(); }
void Bank::setSpeed (int i, int percent) { place (now, i).speed = std::clamp (percent, 25, 200); emit changed (i); emit touched(); }
void Bank::setReverse (int i, bool on) { place (now, i).reverse = on; emit changed (i); emit touched(); }
int Bank::setOptimized (const QString& path, const QString& copy)
{
    int n = 0;
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots; ++i)
            if (Slot& s = place (b, i); s.state != Slot::Empty && s.path == path) { s.optimized = copy; load (b, i); ++n; }
    if (n > 0) emit touched();
    return n;
}

QJsonArray Bank::toJson() const
{
    QJsonArray all;
    for (const Sheet& s : sheets)
    {
        QJsonArray list;
        for (int i = 0; i < kSlots; ++i)
            if (const Slot& p = s.slots_[(size_t) i]; p.shape) list.append (QJsonObject { { "slot", i + 1 }, { "shape", p.shape->toJson() } });
            else if (p.camera) list.append (QJsonObject { { "slot", i + 1 }, { "camera", QJsonObject { { "id", p.camera->id }, { "name", p.camera->name } } } });
            else if (p.title) list.append (QJsonObject { { "slot", i + 1 }, { "text", p.title->toJson() } });
            else if (p.state != Slot::Empty)
            {
                QJsonObject o { { "slot", i + 1 }, { "path", p.path }, { "size", (double) p.size }, { "loop", p.loop }, { "speed", p.speed } };
                if (p.reverse) o["reverse"] = true;
                if (! p.optimized.isEmpty()) o["optimized"] = p.optimized;
                list.append (o);
            }
        all.append (QJsonObject { { "name", s.name }, { "slots", list } });
    }
    return all;
}
void Bank::fromJson (const QJsonArray& all, int which)
{
    pool.clear();
    for (Sheet& s : sheets) for (Slot& p : s.slots_) if (p.stop) *p.stop = true;
    sheets.clear();
    for (const QJsonValue b : all)
    {
        if (count() >= kMost) break;
        const QString n = b["name"].toString();
        Sheet s { n.isEmpty() ? tr ("Bank %1").arg (count() + 1) : n.left (40), {}, 0 };
        for (const QJsonValue v : b["slots"].toArray())
        {
            const int i = v["slot"].toInt() - 1;
            const QString path = v["path"].toString();
            if (const QJsonObject o = v["shape"].toObject(), t = v["text"].toObject(), c = v["camera"].toObject(); i >= 0 && i < kSlots && ! (o.isEmpty() && t.isEmpty() && c.isEmpty()))
            {
                Slot& p = s.slots_[(size_t) i];
                p.state = Slot::Ready;
                p.id = ++ids;
                if (! o.isEmpty()) p.shape = Shape::fromJson (o);
                else if (! t.isEmpty()) p.title = Title::fromJson (t);
                else { p.camera = camera::Device { c["id"].toString().left (200), c["name"].toString().left (100) }; p.state = Slot::Loading; }
                dress (p);
                continue;
            }
            if (i < 0 || i >= kSlots || path.isEmpty()) continue;
            Slot& p = s.slots_[(size_t) i];
            p.state = Slot::Loading;
            p.id = ++ids;
            p.path = QDir::cleanPath (path);
            p.name = QFileInfo (path).completeBaseName();
            p.size = (qint64) v["size"].toDouble();
            p.loop = v["loop"].toBool (true);
            p.speed = std::clamp (v["speed"].toInt (100), 25, 200);
            p.reverse = v["reverse"].toBool();
            if (const QString copy = v["optimized"].toString(); ! copy.isEmpty()) p.optimized = QDir::cleanPath (copy);
        }
        sheets.push_back (std::move (s));
    }
    if (sheets.empty()) sheets.push_back ({ tr ("Bank 1"), {}, 0 });
    now = std::clamp (which, 0, count() - 1);
    sheets[(size_t) now].seen = ++stamps;
    emit banksChanged();
    for (int i = 0; i < kSlots; ++i) if (at (i).state != Slot::Empty) load (now, i); else emit changed (i);
    for (int b = 0; b < count(); ++b)
        for (int i = 0; i < kSlots && b != now; ++i) if (at (b, i).state != Slot::Empty) load (b, i);
}
