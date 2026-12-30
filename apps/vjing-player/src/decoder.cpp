// Fuzzy VJing Player — voir decoder.h. Licence : GPLv3.
#include "decoder.h"

#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace video
{
struct Decoder::Impl
{
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    AVFrame* plain = av_frame_alloc();                // copie en memoire d'une image decodee par la puce
    SwsContext* sws = nullptr;
    AVStream* stream = nullptr;
    AVPixelFormat hardwareFormat = AV_PIX_FMT_NONE;
    const std::atomic<bool>* stop = nullptr;
    QSize largest;
    Info info;
    int quarter = 0;
    bool rgba = false, raw = false;                   // raw : le paquet lu est deja une image Bc1
    int upcoming = 0;                                 // numero de l'image suivante (« direct »)
    double origin = 0, expected = 0;                  // debut du fichier ; heure attendue de l'image suivante
    bool originKnown = false, draining = false, end = false;

    ~Impl()
    {
        sws_freeContext (sws);
        av_frame_free (&plain);
        av_frame_free (&frame);
        av_packet_free (&packet);
        avcodec_free_context (&codec);
        avformat_close_input (&format);
    }
    static int interrupted (void* p) { const auto* s = static_cast<Impl*> (p)->stop; return s != nullptr && s->load() ? 1 : 0; }
    static AVPixelFormat pick (AVCodecContext* c, const AVPixelFormat* list)
    {
        const auto* me = static_cast<Impl*> (c->opaque);
        for (const AVPixelFormat* p = list; *p != AV_PIX_FMT_NONE; ++p)
            if (*p == me->hardwareFormat) return *p;
        for (const AVPixelFormat* p = list; *p != AV_PIX_FMT_NONE; ++p)          // la puce ne veut pas : le processeur s'en charge
            if (! (av_pix_fmt_desc_get (*p)->flags & AV_PIX_FMT_FLAG_HWACCEL)) return *p;
        return AV_PIX_FMT_NONE;
    }
    bool receive();                                   // la prochaine image decodee dans « frame », avec son heure
    double time = 0, length = 0;
    FramePtr convert();
    bool readDirect();
    bool jump (int n);
    const uint8_t* bc1() const;                       // les donnees de l'image dans « packet », ou rien
};

static QString said (int code)
{
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror (code, text, sizeof (text));
    return QString::fromUtf8 (text);
}

Decoder::Decoder() : d (std::make_unique<Impl>()) {}
Decoder::~Decoder() = default;
const Info& Decoder::info() const { return d->info; }
bool Decoder::atEnd() const { return d->end; }

bool Decoder::open (const QString& path, QSize largest, QString& error, const std::atomic<bool>* stop, bool hardware, bool rgba)
{
    static const bool quiet = [] { av_log_set_level (AV_LOG_FATAL); return true; }();
    (void) quiet;
    d = std::make_unique<Impl>();
    d->stop = stop;
    d->largest = largest;
    d->rgba = rgba;
    if (! QFileInfo (path).isFile()) { error = "The file is not there"; return false; }
    d->format = avformat_alloc_context();
    d->format->interrupt_callback = { &Impl::interrupted, d.get() };
    int r = avformat_open_input (&d->format, ("file:" + path).toUtf8().constData(), nullptr, nullptr);
    if (r < 0) { error = "Not a video that can be read (" + said (r) + ")"; return false; }
    r = avformat_find_stream_info (d->format, nullptr);
    const AVCodec* found = nullptr;
    const int index = r < 0 ? r : av_find_best_stream (d->format, AVMEDIA_TYPE_VIDEO, -1, -1, &found, 0);
    if (index < 0 || found == nullptr)
    {
        error = index == AVERROR_DECODER_NOT_FOUND ? "This video format is not supported" : "There is no picture in this file";
        return false;
    }
    for (unsigned i = 0; i < d->format->nb_streams; ++i) d->format->streams[i]->discard = (int) i == index ? AVDISCARD_DEFAULT : AVDISCARD_ALL;   // le son n'est pas lu
    d->stream = d->format->streams[index];
    const AVCodecParameters* par = d->stream->codecpar;
    d->codec = avcodec_alloc_context3 (found);
    if (d->codec == nullptr || avcodec_parameters_to_context (d->codec, par) < 0) { error = "Not enough memory"; return false; }
    d->codec->opaque = d.get();
    d->codec->pkt_timebase = d->stream->time_base;
    d->codec->thread_count = 4;
#if defined(__APPLE__)
    if (hardware)
        for (int i = 0; const AVCodecHWConfig* c = avcodec_get_hw_config (found, i); ++i)
            if (c->device_type == AV_HWDEVICE_TYPE_VIDEOTOOLBOX && (c->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
                && av_hwdevice_ctx_create (&d->codec->hw_device_ctx, c->device_type, nullptr, nullptr, 0) >= 0)
            {
                d->hardwareFormat = c->pix_fmt;
                d->codec->get_format = &Impl::pick;
                break;
            }
#else
    (void) hardware;
#endif
    r = avcodec_open2 (d->codec, found, nullptr);
    if (r < 0) { error = "This video cannot be decoded (" + said (r) + ")"; return false; }

    for (int i = 0; i < par->nb_coded_side_data; ++i)
        if (par->coded_side_data[i].type == AV_PKT_DATA_DISPLAYMATRIX)
        {
            const double turn = av_display_rotation_get (reinterpret_cast<const int32_t*> (par->coded_side_data[i].data));   // vers la gauche
            if (! std::isnan (turn)) d->quarter = (((int) std::lround (-turn / 90.0) % 4) + 4) % 4;
        }
    const AVRational rate = av_guess_frame_rate (d->format, d->stream, nullptr);
    d->info.fps = rate.num > 0 && rate.den > 0 ? av_q2d (rate) : 25;
    if (d->info.fps < 1 || d->info.fps > 480) d->info.fps = 25;
    d->info.length = d->stream->duration != AV_NOPTS_VALUE ? (double) d->stream->duration * av_q2d (d->stream->time_base)
                   : d->format->duration != AV_NOPTS_VALUE ? (double) d->format->duration / AV_TIME_BASE : 0;
    d->info.width = d->quarter % 2 ? par->height : par->width;
    d->info.height = d->quarter % 2 ? par->width : par->height;
    d->info.codec = QString::fromLatin1 (avcodec_get_name (par->codec_id)).toUpper();
    // HAP fait par « Optimize for live » : les paquets vont droit a la carte graphique
    const int entries = avformat_index_get_entries_count (d->stream);
    if (par->codec_id == AV_CODEC_ID_HAP && ! rgba && d->quarter == 0 && par->width % 4 == 0 && par->height % 4 == 0 && entries > 0
        && av_read_frame (d->format, d->packet) >= 0)
    {
        d->info.direct = d->packet->stream_index == index && d->bc1() != nullptr;
        av_packet_unref (d->packet);
        if (av_seek_frame (d->format, index, avformat_index_get_entry (d->stream, 0)->timestamp, AVSEEK_FLAG_BACKWARD) < 0) { error = "This video cannot be read"; return false; }
        if (d->info.direct)
        {
            d->info.frames = entries;
            d->origin = (double) avformat_index_get_entry (d->stream, 0)->timestamp * av_q2d (d->stream->time_base);
            d->originKnown = true;
        }
    }
    return true;
}

const uint8_t* Decoder::Impl::bc1() const             // une seule section, sans autre compression (type 0xAB)
{
    const uint8_t* p = packet->data;
    if (packet->size < 8) return nullptr;
    qint64 size = p[0] | p[1] << 8 | p[2] << 16;
    const int head = size == 0 ? 8 : 4;
    if (size == 0) size = p[4] | p[5] << 8 | p[6] << 16 | qint64 (p[7]) << 24;
    return p[3] == 0xAB && size == qint64 (stream->codecpar->width) * stream->codecpar->height / 2 && packet->size >= head + size ? p + head : nullptr;
}
bool Decoder::Impl::readDirect()
{
    raw = false;
    for (;;)
    {
        av_packet_unref (packet);
        const int got = av_read_frame (format, packet);
        if (got == AVERROR_EOF) { end = true; return false; }
        if (got < 0) return false;
        if (packet->stream_index == stream->index) break;
    }
    if (bc1() == nullptr) return false;
    raw = true;
    ++upcoming;
    length = 1 / info.fps;
    time = packet->pts != AV_NOPTS_VALUE ? std::max (0.0, (double) packet->pts * av_q2d (stream->time_base) - origin) : expected;
    expected = time + length;
    return true;
}
bool Decoder::Impl::jump (int n)
{
    if (av_seek_frame (format, stream->index, avformat_index_get_entry (stream, n)->timestamp, AVSEEK_FLAG_BACKWARD) < 0) return false;
    end = false;
    upcoming = n;
    return true;
}
FramePtr Decoder::at (int n)
{
    if (! d->info.direct || n < 0 || n >= d->info.frames || (n != d->upcoming && ! d->jump (n))) return {};
    return next();
}

// Un bloc BC1 : deux couleurs, et pour chacun des 16 points un melange des deux
static void colorsOf (const uint8_t* b, int c[4][3])
{
    const int k[2] { b[0] | b[1] << 8, b[2] | b[3] << 8 };
    for (int i = 0; i < 2; ++i)
    {
        const int r = k[i] >> 11, g = k[i] >> 5 & 63, v = k[i] & 31;
        c[i][0] = r << 3 | r >> 2;
        c[i][1] = g << 2 | g >> 4;
        c[i][2] = v << 3 | v >> 2;
    }
    for (int j = 0; j < 3; ++j)
    {
        c[2][j] = k[0] > k[1] ? (2 * c[0][j] + c[1][j]) / 3 : (c[0][j] + c[1][j]) / 2;
        c[3][j] = k[0] > k[1] ? (c[0][j] + 2 * c[1][j]) / 3 : 0;
    }
}
void pixelOf (const Frame& f, int x, int y, uchar rgb[3])
{
    const auto* b = (const uint8_t*) f.plane[0].constData() + (qsizetype (y / 4) * (f.width / 4) + x / 4) * 8;
    int c[4][3];
    colorsOf (b, c);
    for (int j = 0; j < 3; ++j) rgb[j] = (uchar) c[b[4 + y % 4] >> (x % 4 * 2) & 3][j];
}
FramePtr unpacked (const Frame& f)
{
    auto out = std::make_shared<Frame> (f);
    out->kind = Frame::Rgba;
    out->plane[0] = QByteArray (qsizetype (f.width) * f.height * 4, Qt::Uninitialized);
    const auto* b = (const uint8_t*) f.plane[0].constData();
    auto* to = (uint8_t*) out->plane[0].data();
    for (int by = 0; by < f.height; by += 4)
        for (int bx = 0; bx < f.width; bx += 4, b += 8)
        {
            int c[4][3];
            colorsOf (b, c);
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                {
                    const int* p = c[b[4 + y] >> (x * 2) & 3];
                    uint8_t* q = to + (qsizetype (by + y) * f.width + bx + x) * 4;
                    for (int j = 0; j < 3; ++j) q[j] = (uint8_t) p[j];
                    q[3] = 255;
                }
        }
    return out;
}

bool Decoder::Impl::receive()
{
    if (format == nullptr || codec == nullptr || end) return false;
    if (info.direct) return readDirect();
    int broken = 0;
    for (;;)
    {
        const int r = avcodec_receive_frame (codec, frame);
        if (r == 0) break;
        if (r == AVERROR_EOF) { end = true; return false; }
        if (r != AVERROR (EAGAIN) && ++broken > 50) return false;
        if (draining) { if (r != AVERROR (EAGAIN)) continue; end = true; return false; }
        const int got = av_read_frame (format, packet);
        if (got == AVERROR_EOF) { draining = true; avcodec_send_packet (codec, nullptr); continue; }
        if (got < 0) return false;                    // disque retire, ou on n'en veut plus
        if (packet->stream_index == stream->index && avcodec_send_packet (codec, packet) < 0 && ++broken > 50)
        {
            av_packet_unref (packet);
            return false;
        }
        av_packet_unref (packet);
    }
    const double unit = av_q2d (stream->time_base);
    const int64_t stamp = frame->best_effort_timestamp;
    if (! originKnown) { origin = stamp != AV_NOPTS_VALUE ? (double) stamp * unit : 0; originKnown = true; }
    length = frame->duration > 0 ? (double) frame->duration * unit : 1 / info.fps;
    time = stamp != AV_NOPTS_VALUE ? std::max (0.0, (double) stamp * unit - origin) : expected;
    expected = time + length;
    return true;
}

static QByteArray packed (const uint8_t* from, int stride, int bytes, int lines)
{
    QByteArray to (qsizetype (bytes) * lines, Qt::Uninitialized);
    for (int y = 0; y < lines; ++y) std::memcpy (to.data() + qsizetype (y) * bytes, from + ptrdiff_t (y) * stride, (size_t) bytes);
    return to;
}

FramePtr Decoder::Impl::convert()
{
    if (raw)
    {
        auto out = std::make_shared<Frame>();
        out->kind = Frame::Bc1;
        out->width = stream->codecpar->width;
        out->height = stream->codecpar->height;
        out->time = time;
        out->length = length;
        out->pixelAspect = stream->sample_aspect_ratio.num > 0 && stream->sample_aspect_ratio.den > 0 ? av_q2d (stream->sample_aspect_ratio) : 1;
        out->plane[0] = QByteArray ((const char*) bc1(), qsizetype (out->width) * out->height / 2);
        return out;
    }
    AVFrame* f = frame;
    if (f->format == hardwareFormat && hardwareFormat != AV_PIX_FMT_NONE)
    {
        av_frame_unref (plain);
        if (av_hwframe_transfer_data (plain, frame, 0) < 0) return {};
        info.hardware = true;
        f = plain;
    }
    auto out = std::make_shared<Frame>();
    out->time = time;
    out->length = length;
    out->quarter = quarter;
    const AVRational sar = frame->sample_aspect_ratio.num > 0 ? frame->sample_aspect_ratio : stream->sample_aspect_ratio;
    out->pixelAspect = sar.num > 0 && sar.den > 0 ? av_q2d (sar) : 1;
    out->fullRange = frame->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P;
    out->bt601 = frame->colorspace == AVCOL_SPC_SMPTE170M || frame->colorspace == AVCOL_SPC_BT470BG || frame->colorspace == AVCOL_SPC_FCC
              || (frame->colorspace == AVCOL_SPC_UNSPECIFIED && f->height < 720);

    // Trop grande pour la sortie : reduite ici, pour la memoire et pour la carte graphique
    int w = f->width, h = f->height;
    const QSize room = quarter % 2 ? largest.transposed() : largest;
    if (! room.isEmpty() && (w > room.width() || h > room.height()))
    {
        const double k = std::min (room.width() / double (w), room.height() / double (h));
        w = std::max (2, (int) std::lround (w * k / 2) * 2);
        h = std::max (2, (int) std::lround (h * k / 2) * 2);
        if (rgba) { w = std::max (4, (w + 2) / 4 * 4); h = std::max (4, (h + 2) / 4 * 4); }
        out->pixelAspect *= (f->width / double (f->height)) / (w / double (h));
    }
    else if (rgba && (w % 4 != 0 || h % 4 != 0))
    {
        w = std::max (4, (w + 2) / 4 * 4);
        h = std::max (4, (h + 2) / 4 * 4);
        out->pixelAspect *= (f->width / double (f->height)) / (w / double (h));
    }
    const auto kindOf = [] (int format) { return format == AV_PIX_FMT_NV12 ? 1 : format == AV_PIX_FMT_YUV420P || format == AV_PIX_FMT_YUVJ420P ? 2 : format == AV_PIX_FMT_RGBA ? 0 : -1; };
    int kind = kindOf (f->format);
    uint8_t* data[4] = { f->data[0], f->data[1], f->data[2], nullptr };
    int stride[4] = { f->linesize[0], f->linesize[1], f->linesize[2], 0 };
    uint8_t* made[4] = {};
    int madeStride[4] = {};
    if (rgba || kind < 0 || w != f->width || h != f->height)
    {
        const auto source = (AVPixelFormat) f->format;
        const AVPixFmtDescriptor* about = av_pix_fmt_desc_get (source);
        if (about == nullptr) return {};
        const bool rgb = (about->flags & (AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_PAL)) != 0;
        const AVPixelFormat target = rgb || rgba ? AV_PIX_FMT_RGBA : AV_PIX_FMT_YUV420P;
        sws = sws_getCachedContext (sws, f->width, f->height, source, w, h, target, rgba ? SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT : SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (sws == nullptr || av_image_alloc (made, madeStride, w, h, target, 32) < 0) return {};
        if (! rgb)                                    // garde la meme plage de valeurs : c'est la carte graphique qui convertit
        {
            const int* table = sws_getCoefficients (out->bt601 ? SWS_CS_ITU601 : SWS_CS_ITU709);
            sws_setColorspaceDetails (sws, table, out->fullRange, table, rgba ? 1 : out->fullRange, 0, 1 << 16, 1 << 16);
        }
        sws_scale (sws, f->data, f->linesize, 0, f->height, made, madeStride);
        kind = rgb || rgba ? 0 : 2;
        for (int i = 0; i < 4; ++i) { data[i] = made[i]; stride[i] = madeStride[i]; }
    }
    out->kind = (Frame::Kind) kind;
    out->width = w;
    out->height = h;
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    out->plane[0] = packed (data[0], stride[0], kind == 0 ? w * 4 : w, h);
    if (kind == 1) out->plane[1] = packed (data[1], stride[1], cw * 2, ch);
    if (kind == 2) for (int i : { 1, 2 }) out->plane[i] = packed (data[i], stride[i], cw, ch);
    av_freep (&made[0]);
    return out;
}

FramePtr Decoder::next() { return d->receive() ? d->convert() : nullptr; }
bool Decoder::skip() { return d->receive(); }
bool Decoder::seek (double seconds)
{
    if (d->format == nullptr || d->codec == nullptr) return false;
    if (d->info.direct) return d->jump (std::clamp ((int) std::lround (seconds * d->info.fps), 0, d->info.frames - 1));
    const int64_t at = (int64_t) std::llround ((seconds + (d->originKnown ? d->origin : 0)) / av_q2d (d->stream->time_base));
    int r = av_seek_frame (d->format, d->stream->index, at, AVSEEK_FLAG_BACKWARD);
    if (r < 0) r = av_seek_frame (d->format, d->stream->index, 0, AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY);
    avcodec_flush_buffers (d->codec);
    d->draining = d->end = false;
    d->expected = seconds;
    return r >= 0;
}
}
