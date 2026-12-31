// Fuzzy VJing Player — les webcams sous Linux (V4L2). Licence : GPLv3.
#include "camera_linux.h"

#include <QImage>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace camera
{
namespace v4l
{
Calls& calls()
{
    static Calls c { [] (const char* p) { return ::open (p, O_RDWR | O_NONBLOCK | O_CLOEXEC); }, [] (int f) { ::close (f); },
                     [] (int f, unsigned long what, void* arg) { int r; do r = ::ioctl (f, what, arg); while (r < 0 && errno == EINTR); return r; },
                     [] (int f, size_t n, long at) -> void* { void* m = ::mmap (nullptr, n, PROT_READ | PROT_WRITE, MAP_SHARED, f, at); return m == MAP_FAILED ? nullptr : m; },
                     [] (void* m, size_t n) { ::munmap (m, n); }, [] (int f, int ms) { pollfd p { f, POLLIN, 0 }; const int r = ::poll (&p, 1, ms); return r <= 0 ? r : p.revents & (POLLERR | POLLHUP | POLLNVAL) ? -1 : 1; } };
    return c;
}
video::FramePtr fromYuyv (const uchar* d, int w, int h, int step)
{
    auto f = std::make_shared<video::Frame>();
    w &= ~1; h &= ~1;
    f->kind = video::Frame::I420;
    f->width = w;
    f->height = h;
    f->bt601 = true;
    f->plane[0] = QByteArray (qsizetype (w) * h, Qt::Uninitialized);
    for (int k : { 1, 2 }) f->plane[k] = QByteArray (qsizetype (w / 2) * (h / 2), Qt::Uninitialized);
    auto *y = (uchar*) f->plane[0].data(), *u = (uchar*) f->plane[1].data(), *v = (uchar*) f->plane[2].data();
    for (int j = 0; j < h; ++j)
    {
        const uchar* s = d + qsizetype (j) * step;
        for (int i = 0; i < w; ++i) *y++ = s[2 * i];
        for (int i = 0; i < w / 2 && j % 2 == 0; ++i) { *u++ = s[4 * i + 1]; *v++ = s[4 * i + 3]; }
    }
    return f;
}
video::FramePtr fromJpeg (const uchar* d, int bytes)
{
    const QImage i = QImage::fromData (d, bytes, "JPG").convertToFormat (QImage::Format_RGBA8888);
    if (i.isNull()) return {};                        // image abimee en route : la precedente reste
    auto f = std::make_shared<video::Frame>();
    f->width = i.width();
    f->height = i.height();
    f->plane[0] = QByteArray ((const char*) i.constBits(), i.sizeInBytes());
    return f;
}
}
using v4l::calls;

static bool describe (int file, Device& d)
{
    v4l2_capability c {};
    if (calls().ioctl (file, VIDIOC_QUERYCAP, &c) < 0) return false;
    const auto can = c.capabilities & V4L2_CAP_DEVICE_CAPS ? c.device_caps : c.capabilities;
    d = { QString::fromUtf8 ((const char*) c.bus_info), QString::fromUtf8 ((const char*) c.card) };
    return (can & V4L2_CAP_VIDEO_CAPTURE) && (can & V4L2_CAP_STREAMING);
}
static QList<Device> devices()
{
    QList<Device> l;
    for (int n = 0; n < 64; ++n)
    {
        const int file = calls().open (QByteArray ("/dev/video" + QByteArray::number (n)).constData());
        if (file < 0) continue;
        Device d;
        if (describe (file, d) && std::none_of (l.begin(), l.end(), [&] (const Device& o) { return o.id == d.id; })) l << d;
        calls().close (file);
    }
    return l;
}
struct LinuxSource : Source
{
    int file = -1, width = 0, height = 0, step = 0;
    bool jpeg = false;
    std::vector<std::pair<void*, size_t>> maps;
    std::atomic<bool> stop { false };
    std::thread thread;
    Sink sink;
    ~LinuxSource() override
    {
        stop = true;
        if (thread.joinable()) thread.join();
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        calls().ioctl (file, VIDIOC_STREAMOFF, &type);
        for (const auto& [m, n] : maps) calls().munmap (m, n);
        calls().close (file);
    }
    bool ask (quint32 format, QSize s)
    {
        v4l2_format f {};
        f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        f.fmt.pix.width = (quint32) s.width();
        f.fmt.pix.height = (quint32) s.height();
        f.fmt.pix.pixelformat = format;
        f.fmt.pix.field = V4L2_FIELD_ANY;
        if (calls().ioctl (file, VIDIOC_S_FMT, &f) < 0 || f.fmt.pix.pixelformat != format) return false;
        width = (int) f.fmt.pix.width;
        height = (int) f.fmt.pix.height;
        step = std::max ((int) f.fmt.pix.bytesperline, width * 2);
        jpeg = format == V4L2_PIX_FMT_MJPEG;
        return width > 1 && height > 1;
    }
    bool start()
    {
        v4l2_streamparm rate {};
        rate.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        rate.parm.capture.timeperframe = { 1, 30 };
        calls().ioctl (file, VIDIOC_S_PARM, &rate);
        v4l2_requestbuffers r {};
        r.count = 4;
        r.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        r.memory = V4L2_MEMORY_MMAP;
        if (calls().ioctl (file, VIDIOC_REQBUFS, &r) < 0 || r.count == 0) return false;
        for (quint32 i = 0; i < r.count; ++i)
        {
            v4l2_buffer b = buffer (i);
            if (calls().ioctl (file, VIDIOC_QUERYBUF, &b) < 0) return false;
            void* m = calls().mmap (file, b.length, (long) b.m.offset);
            if (m == nullptr) return false;
            maps.push_back ({ m, b.length });
            if (calls().ioctl (file, VIDIOC_QBUF, &b) < 0) return false;
        }
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (calls().ioctl (file, VIDIOC_STREAMON, &type) < 0) return false;
        thread = std::thread ([this] { run(); });
        return true;
    }
    static v4l2_buffer buffer (quint32 i)
    {
        v4l2_buffer b {};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        return b;
    }
    void run()
    {
        while (! stop)
        {
            const int r = calls().poll (file, 200);
            if (r < 0) return;                        // debranchee
            if (r == 0) continue;
            v4l2_buffer b = buffer (0);
            if (calls().ioctl (file, VIDIOC_DQBUF, &b) < 0) { if (errno == EAGAIN) continue; return; }
            if (b.index < maps.size() && ! (b.flags & V4L2_BUF_FLAG_ERROR))
            {
                const auto* d = (const uchar*) maps[b.index].first;
                const size_t n = std::min<size_t> (b.bytesused, maps[b.index].second);
                if (jpeg) { if (const auto f = v4l::fromJpeg (d, (int) n)) sink (f); }
                else if (n >= size_t (step) * (size_t) height) sink (v4l::fromYuyv (d, width, height, step));
            }
            if (calls().ioctl (file, VIDIOC_QBUF, &b) < 0) return;
        }
    }
};
static std::unique_ptr<Source> open (const QString& id, QSize largest, Sink sink, QString& error)
{
    for (int n = 0; n < 64; ++n)
    {
        const int file = calls().open (QByteArray ("/dev/video" + QByteArray::number (n)).constData());
        if (file < 0) continue;
        auto s = std::make_unique<LinuxSource>();
        s->file = file;
        s->sink = sink;
        Device d;
        if (! describe (file, d) || d.id != id) continue;
        // En JPEG d'abord : sans compression, l'USB 2 ne passe pas 30 images par seconde en 720p
        if (! s->ask (V4L2_PIX_FMT_MJPEG, largest) && ! s->ask (V4L2_PIX_FMT_YUYV, largest)) { error = "its pictures are in an unknown format"; return {}; }
        if (! s->start()) { error = errno == EBUSY ? "another app is using it" : "it does not start"; return {}; }
        return s;
    }
    error = "it is not connected";
    return {};
}
System native() { return { devices, [] { return Access::Granted; }, [] (std::function<void (bool)> f) { f (true); }, open }; }
}
