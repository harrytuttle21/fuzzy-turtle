// Fuzzy VJing Player — voir engine.h. Licence : GPLv3.
#include "engine.h"
#include "pace.h"

#include <QFile>
#include <QFont>
#include <QOffscreenSurface>
#include <QPainter>
#include <QSemaphore>
#include <QWindow>
#include <rhi/qrhi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <utility>

// Mac : un fil a nous doit vider lui-meme les objets temporaires de Metal a chaque image, sinon la memoire monte sans fin
#if defined(__APPLE__)
extern "C" void* objc_autoreleasePoolPush (void);
extern "C" void objc_autoreleasePoolPop (void*);
struct Pool { void* p = objc_autoreleasePoolPush(); ~Pool() { objc_autoreleasePoolPop (p); } };
// Le systeme reveille ce fil a l'heure, au lieu de grouper les reveils pour economiser. Le son garde la main : ses fils passent avant
#include <pthread/qos.h>
static void wakeOnTime (bool on) { pthread_set_qos_class_self_np (on ? QOS_CLASS_USER_INTERACTIVE : QOS_CLASS_DEFAULT, 0); }
#else
struct Pool { ~Pool() {} };
static void wakeOnTime (bool) {}
#endif

using Clock = std::chrono::steady_clock;
using video::Frame;
using video::FramePtr;

static double seconds() { return beat::now(); }

static const QSize kPreview (640, 360);

// Tout ce qui vit dans la carte graphique. Cree, utilise et detruit par le fil de l'image
struct Engine::Gpu
{
    struct Uniforms { float place[4], p[4], q[4], r[4] {}, s[4] {}; };     // r et s : les effets seulement
    struct Target
    {
        std::unique_ptr<QRhiTexture> texture;
        std::unique_ptr<QRhiTextureRenderTarget> target;
    };
    struct Draw                                                    // un rectangle a dessiner
    {
        std::unique_ptr<QRhiBuffer> uniforms;
        std::unique_ptr<QRhiShaderResourceBindings> bindings;
    };
    struct Source { std::unique_ptr<QRhiTexture> plane[3]; FramePtr shown; Draw draw; };

    std::unique_ptr<QRhi> rhi;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiTexture> blank;
    std::unique_ptr<QRhiRenderPassDescriptor> pass, screenPass;
    std::unique_ptr<QRhiGraphicsPipeline> layerPipe, effectsPipe, mixPipe, shapePipe, titlePipe, copyPipe, screenPipe;
    Source source[2], still;                                       // still : image de secours ou mire
    int stillNumber = -1;
    std::unique_ptr<QRhiTexture> words;                            // le texte
    int wordsNumber = -1;
    Target raw[2], layer[2], trail[2], mix, small[3];              // raw : le clip seul, avant ses effets ; trail : la couche d'avant (Echo)
    Draw effectsDraw[2], mixDraw, shapeDraw, titleDraw, smallDraw[3], screenDraw;
    std::unique_ptr<QRhiSwapChain> chain;
    QSize size;
    QRhiReadbackResult reads[3];
    bool noCompressed = false;
    int directs = 0;
    int drawn[2] {};                                                // dessins de chaque couche
    int waiting = 0;                                               // lectures pas encore revenues
    std::function<void (const QImage&, const QImage&, const QImage&)> ready;

    float up() const { return rhi->isYUpInFramebuffer() == rhi->isYUpInNDC() ? -1.f : 1.f; }     // haut d'une image, dans une texture
    float screenUp() const { return rhi->isYUpInNDC() ? 1.f : -1.f; }

    static QShader shader (const char* name)
    {
        QFile f (QString (":/shaders/%1.qsb").arg (name));
        return f.open (QIODevice::ReadOnly) ? QShader::fromSerialized (f.readAll()) : QShader();
    }
    std::unique_ptr<QRhiGraphicsPipeline> pipeline (const char* fragment, const Draw& like, QRhiRenderPassDescriptor* into, bool over = false)
    {
        std::unique_ptr<QRhiGraphicsPipeline> p (rhi->newGraphicsPipeline());
        p->setTopology (QRhiGraphicsPipeline::TriangleStrip);
        p->setShaderStages ({ { QRhiShaderStage::Vertex, shader ("quad.vert") }, { QRhiShaderStage::Fragment, shader (fragment) } });
        p->setVertexInputLayout ({});
        p->setShaderResourceBindings (like.bindings.get());
        p->setRenderPassDescriptor (into);
        if (over)                                                  // par-dessus ce qui est deja la ; couleurs deja multipliees par leur transparence
        {
            QRhiGraphicsPipeline::TargetBlend b;
            b.enable = true;
            p->setTargetBlends ({ b });
        }
        if (! p->create()) p.reset();
        return p;
    }
    void bind (Draw& d, QRhiTexture* a, QRhiTexture* b, QRhiTexture* c)
    {
        if (d.uniforms == nullptr)
        {
            d.uniforms.reset (rhi->newBuffer (QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof (Uniforms)));
            d.uniforms->create();
            d.bindings.reset (rhi->newShaderResourceBindings());
        }
        using B = QRhiShaderResourceBinding;
        d.bindings->setBindings ({ B::uniformBuffer (0, B::VertexStage | B::FragmentStage, d.uniforms.get()),
                                   B::sampledTexture (1, B::FragmentStage, a, sampler.get()),
                                   B::sampledTexture (2, B::FragmentStage, b ? b : blank.get(), sampler.get()),
                                   B::sampledTexture (3, B::FragmentStage, c ? c : blank.get(), sampler.get()) });
        d.bindings->create();
    }
    bool make (Target& t, QSize s, bool readable)
    {
        t.target.reset();
        t.texture.reset (rhi->newTexture (QRhiTexture::RGBA8, s, 1, QRhiTexture::RenderTarget | (readable ? QRhiTexture::UsedAsTransferSource : QRhiTexture::Flags())));
        if (! t.texture->create()) return false;
        t.target.reset (rhi->newTextureRenderTarget ({ QRhiColorAttachment (t.texture.get()) }));
        if (pass == nullptr) pass.reset (t.target->newCompatibleRenderPassDescriptor());
        t.target->setRenderPassDescriptor (pass.get());
        return t.target->create();
    }

    QString create (QOffscreenSurface* surface)                    // vide si tout va bien
    {
        const QByteArray wanted = qgetenv ("FUZZY_VJ_RENDER");      // « null » : aucun dessin (tests)
        if (wanted == "null") { QRhiNullInitParams p; rhi.reset (QRhi::create (QRhi::Null, &p)); }
#if QT_CONFIG(metal)
        else { QRhiMetalInitParams p; rhi.reset (QRhi::create (QRhi::Metal, &p)); }
#elif QT_CONFIG(opengl)
        else { QRhiGles2InitParams p; p.fallbackSurface = surface; rhi.reset (QRhi::create (QRhi::OpenGLES2, &p)); }
#endif
        (void) surface;
        if (rhi == nullptr) return "The graphics card cannot be used";
        sampler.reset (rhi->newSampler (QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        blank.reset (rhi->newTexture (QRhiTexture::RGBA8, QSize (1, 1)));
        if (! sampler->create() || ! blank->create()) return "The graphics card has no memory left";
        for (Target& t : small) if (! make (t, kPreview, true)) return "The graphics card cannot draw pictures";
        for (Source* s : { &source[0], &source[1], &still }) bind (s->draw, blank.get(), nullptr, nullptr);
        layerPipe = pipeline ("layer.frag", source[0].draw, pass.get());
        effectsPipe = pipeline ("effects.frag", source[0].draw, pass.get());
        mixPipe = pipeline ("mix.frag", source[0].draw, pass.get());
        copyPipe = pipeline ("copy.frag", source[0].draw, pass.get());
        shapePipe = pipeline ("shape.frag", source[0].draw, pass.get(), true);
        titlePipe = pipeline ("title.frag", source[0].draw, pass.get(), true);
        return layerPipe && effectsPipe && mixPipe && copyPipe && shapePipe && titlePipe ? QString() : QString ("The graphics card refused the drawing programs");
    }
    bool setSize (QSize s)
    {
        if (s == size) return true;
        for (Target* t : { &raw[0], &raw[1], &trail[0], &trail[1], &mix }) if (! make (*t, s, false)) return false;
        for (Target& t : layer) if (! make (t, s, true)) return false;
        for (int i = 0; i < 2; ++i) bind (effectsDraw[i], raw[i].texture.get(), trail[i].texture.get(), nullptr);
        bind (shapeDraw, blank.get(), nullptr, nullptr);
        bind (mixDraw, layer[0].texture.get(), layer[1].texture.get(), nullptr);
        bind (screenDraw, mix.texture.get(), nullptr, nullptr);
        QRhiTexture* from[3] { layer[0].texture.get(), layer[1].texture.get(), mix.texture.get() };
        for (int i = 0; i < 3; ++i) bind (smallDraw[i], from[i], nullptr, nullptr);
        size = s;
        return true;
    }

    // Envoie une nouvelle image a la carte (rien si elle y est deja)
    void upload (Source& s, const FramePtr& given, QRhiResourceUpdateBatch* u)
    {
        if (given == s.shown) return;
        s.shown = given;
        if (given == nullptr) return;
        // HAP : tel quel. Sinon (Raspberry Pi) le processeur le deplie
        const bool plain = given->kind == Frame::Bc1 && (noCompressed || ! rhi->isTextureFormatSupported (QRhiTexture::BC1));
        const FramePtr f = plain ? video::unpacked (*given) : given;
        directs += f->kind == Frame::Bc1;
        const QSize whole (f->width, f->height), half ((f->width + 1) / 2, (f->height + 1) / 2);
        const QRhiTexture::Format one = rhi->isTextureFormatSupported (QRhiTexture::R8) ? QRhiTexture::R8 : QRhiTexture::RED_OR_ALPHA8;
        const QRhiTexture::Format formats[4][3] { { QRhiTexture::RGBA8, QRhiTexture::UnknownFormat, QRhiTexture::UnknownFormat },
                                                  { one, QRhiTexture::RG8, QRhiTexture::UnknownFormat }, { one, one, one },
                                                  { QRhiTexture::BC1, QRhiTexture::UnknownFormat, QRhiTexture::UnknownFormat } };
        bool changed = false;
        for (int i = 0; i < 3; ++i)
        {
            const auto format = formats[f->kind][i];
            const QSize z = i == 0 ? whole : half;
            auto& t = s.plane[i];
            if (format == QRhiTexture::UnknownFormat) { changed |= t != nullptr; if (t) t.release()->deleteLater(); continue; }
            if (t == nullptr || t->format() != format || t->pixelSize() != z)
            {
                if (t) t.release()->deleteLater();
                t.reset (rhi->newTexture (format, z));
                t->create();
                changed = true;
            }
            QRhiTextureSubresourceUploadDescription d (f->plane[i]);
            if (format != QRhiTexture::BC1) d.setDataStride (quint32 (f->plane[i].size() / z.height()));
            u->uploadTexture (t.get(), QRhiTextureUploadEntry (0, 0, d));
        }
        if (changed) bind (s.draw, s.plane[0].get(), s.plane[1].get(), s.plane[2].get());
    }
    // La plus grande taille sans deformer : bandes noires si le format n'est pas le meme
    static void fit (Uniforms& u, double picture, double room)
    {
        u.place[0] = picture < room ? float (picture / room) : 1.f;
        u.place[1] = picture < room ? 1.f : float (room / picture);
    }
    void quad (QRhiCommandBuffer* cb, QRhiGraphicsPipeline* pipe, const Draw& d, QSize s)
    {
        cb->setGraphicsPipeline (pipe);
        cb->setViewport ({ 0, 0, float (s.width()), float (s.height()) });
        cb->setShaderResources (d.bindings.get());
        cb->draw (4);
    }

    struct Order { FramePtr frame[2], still; float effect[2][kEffects] {}, keep[2] {}; double fade = 0, flash = 0, time = 0; Blend blend = Mix; std::optional<Shape> shape; double angle = 0, swell = 1; Title::Drawn words; int wordsNumber = 0; QPointF wordsAt; double titleSwell = 1, titleAngle = 0; int shapeOn = -1, wordsOn = -1; float moving[8] {}; bool panic = false, toScreen = false, previews = false, refuse = false, asleep[2] {};          // asleep : couche cachee par le crossfader, cette fois on ne la dessine pas
                   bool fills (int l) const { return frame[l] || (shape && shapeOn == l) || (! words.image.isNull() && wordsOn == l); } };          // quelque chose sur cette couche
    // Commence a dessiner sur l'ecran. Faux si le systeme n'a pas donne de surface : Qt abandonne alors sans le dire, et tout dessin
    // planterait (0.1.0, M2, 30/12/2026). Seul signe : Metal n'a pas de nouvel « encoder ». Il ne faut alors pas appeler endPass
    bool beginScreen (QRhiCommandBuffer* cb, bool refuse)
    {
        if (refuse) return false;
#if QT_CONFIG(metal)
        const bool metal = rhi->backend() == QRhi::Metal;
        const auto encoder = [&] () -> const void* { return metal ? (const void*) static_cast<const QRhiMetalCommandBufferNativeHandles*> (cb->nativeHandles())->encoder : nullptr; };
        const void* before = encoder();
        cb->beginPass (chain->currentFrameRenderTarget(), Qt::black, { 1.f, 0 });
        return ! metal || encoder() != before;
#else
        cb->beginPass (chain->currentFrameRenderTarget(), Qt::black, { 1.f, 0 });
        return true;
#endif
    }
    bool write (const Order& o, QRhiResourceUpdateBatch* u)        // le texte, dans la carte graphique, une fois par changement
    {
        if (wordsNumber == o.wordsNumber) return words != nullptr;
        wordsNumber = o.wordsNumber;
        if (words == nullptr || words->pixelSize() != o.words.image.size())
        {
            words.reset (rhi->newTexture (QRhiTexture::RGBA8, o.words.image.size()));
            if (! words->create()) { words.reset(); return false; }                    // plus de place : pas de texte, mais la video continue
            bind (titleDraw, words.get(), nullptr, nullptr);
        }
        u->uploadTexture (words.get(), o.words.image);
        return true;
    }
    bool draw (QRhiCommandBuffer* cb, const Order& o)              // faux si l'ecran a ete refuse (le reste est dessine)
    {
        QRhiResourceUpdateBatch* u = rhi->nextResourceUpdateBatch();
        const double room = size.width() / double (size.height());
        const auto set = [u] (const Draw& d, const Uniforms& v) { u->updateDynamicBuffer (d.uniforms.get(), 0, sizeof (v), &v); };
        const auto picture = [&] (Source& s, const FramePtr& f)
        {
            upload (s, f, u);
            if (f == nullptr) return;
            Uniforms v { { 1, 1, up(), 0 }, { f->kind == Frame::Bc1 ? 0.f : float (f->kind), f->bt601 ? 1.f : 0.f, f->fullRange ? 1.f : 0.f, float (f->quarter) }, {} };
            fit (v, f->aspect(), room);
            set (s.draw, v);
        };
        for (int i = 0; i < 2; ++i) if (! o.asleep[i]) picture (source[i], o.frame[i]);
        picture (still, o.still);
        set (mixDraw, { { 1, 1, up(), 0 }, {}, { float (o.fade), float (o.blend), float (o.flash), 0 } });
        bool busy[2] {};                                           // sans effet : le clip va droit dans sa couche, sans passe en plus
        for (int i = 0; i < 2; ++i)
        {
            const float* e = o.effect[i];
            busy[i] = ! o.asleep[i] && o.fills (i) && std::any_of (e, e + kEffects, [] (float v) { return v > 0; });
            if (busy[i]) set (effectsDraw[i], { { 1, 1, up(), 0 }, { e[Color], e[Negative], e[Mono], e[Grain] }, { e[Vhs], e[Kaleidoscope], float (o.time), float (room) }, { e[Mirror], e[Split], e[Zoom], e[Pixels] }, { e[Posterize], o.keep[i], 0, 0 } });
        }
        if (o.shape)
        {
            const Shape& s = *o.shape;
            set (shapeDraw, { { 1, 1, up(), 0 }, { float (s.kind), s.full ? 1.f : 0.f, float (s.size / 100.0), float (s.count) }, { float (o.angle), float (o.swell), float (room), o.shapeOn < 0 ? float (o.flash) : 0.f },
                              { float (s.color.redF()), float (s.color.greenF()), float (s.color.blueF()), 0 }, { 900.f / float (size.height()), 0, 0, 0 } });
        }
        const bool titled = ! o.words.image.isNull() && write (o, u);
        if (titled) set (titleDraw, { { 1, 1, up(), 0 }, { float (o.wordsAt.x()), float (o.wordsAt.y()), float (o.words.width), float (o.words.height) }, { float (o.titleSwell), o.wordsOn < 0 ? float (o.flash) : 0.f, float (room), float (o.titleAngle) },
                                            { o.moving[0], o.moving[1], o.moving[2], o.moving[3] }, { o.moving[4], o.moving[5], o.moving[6], o.moving[7] } });
        const auto over = [&] (int where)                          // -1 : devant les deux couches ; la forme, puis le texte
        {
            if (o.shape && o.shapeOn == where) quad (cb, shapePipe.get(), shapeDraw, size);
            if (titled && o.wordsOn == where) quad (cb, titlePipe.get(), titleDraw, size);
        };
        for (const Draw& d : smallDraw) set (d, { { 1, 1, up(), 0 }, {}, { 0.25f / float (kPreview.width()), 0.25f / float (kPreview.height()), 0, 0 } });
        const QSize screen = o.toScreen ? chain->currentPixelSize() : QSize();
        if (o.toScreen)
        {
            Uniforms v { { 1, 1, screenUp(), 0 }, {}, {} };
            fit (v, room, screen.width() / double (std::max (1, screen.height())));
            set (screenDraw, v);
        }
        for (int i = 0; i < 2; ++i)
        {
            if (o.asleep[i]) continue;
            ++drawn[i];
            cb->beginPass ((busy[i] ? raw : layer)[i].target.get(), Qt::black, { 1.f, 0 }, std::exchange (u, nullptr));          // les envois partent avec la premiere passe
            if (o.frame[i]) quad (cb, layerPipe.get(), source[i].draw, size);
            over (i);
            cb->endPass();
            if (! busy[i]) continue;
            cb->beginPass (layer[i].target.get(), Qt::black, { 1.f, 0 });
            quad (cb, effectsPipe.get(), effectsDraw[i], size);
            QRhiResourceUpdateBatch* after = nullptr;
            if (o.effect[i][Echo] > 0) (after = rhi->nextResourceUpdateBatch())->copyTexture (trail[i].texture.get(), layer[i].texture.get());
            cb->endPass (after);
        }
        cb->beginPass (mix.target.get(), Qt::black, { 1.f, 0 }, std::exchange (u, nullptr));
        if (o.still) quad (cb, layerPipe.get(), still.draw, size);
        else if (! o.panic)
        {
            quad (cb, mixPipe.get(), mixDraw, size);
            over (-1);
        }
        cb->endPass();
        const bool shown = ! o.toScreen || beginScreen (cb, o.refuse);
        if (o.toScreen && shown)
        {
            quad (cb, screenPipe.get(), screenDraw, screen);
            cb->endPass();
        }
        if (! o.previews || waiting > 0) return shown;
        for (int i = 0; i < 3; ++i)
        {
            cb->beginPass (small[i].target.get(), Qt::black, { 1.f, 0 });
            quad (cb, copyPipe.get(), smallDraw[i], kPreview);
            QRhiResourceUpdateBatch* r = rhi->nextResourceUpdateBatch();
            ++waiting;
            reads[i].completed = [this] { if (--waiting == 0) deliver(); };
            r->readBackTexture ({ small[i].texture.get() }, &reads[i]);
            cb->endPass (r);
        }
        return shown;
    }
    void deliver()
    {
        QImage images[3];
        for (int i = 0; i < 3; ++i)
        {
            const QRhiReadbackResult& r = reads[i];
            if (r.data.size() < qsizetype (r.pixelSize.width()) * r.pixelSize.height() * 4) return;
            images[i] = QImage ((const uchar*) r.data.constData(), r.pixelSize.width(), r.pixelSize.height(), r.pixelSize.width() * 4, QImage::Format_RGBX8888).copy();
        }
        if (ready) ready (images[0], images[1], images[2]);
    }

    // Sur Mac, une fenetre tout juste ouverte mesure 0 x 0 : sa taille n'est vraie qu'une fois affichee (« expose »). Sans elle, aucune surface
    // (0.1.0 plantait, 0.1.1 restait noire). On la relit donc a chaque « expose », et tant qu'elle manque
    bool fitScreen()
    {
        const QSize real = chain->surfacePixelSize();
        if (chain->currentPixelSize() != real || real.isEmpty()) return ! real.isEmpty() && chain->createOrResize() && ! chain->currentPixelSize().isEmpty();
        return true;
    }
    bool sized = false;
    bool openScreen (QWindow* w)
    {
        chain.reset (rhi->newSwapChain());
        chain->setWindow (w);
        screenPass.reset (chain->newCompatibleRenderPassDescriptor());
        chain->setRenderPassDescriptor (screenPass.get());
        if (! chain->createOrResize()) { closeScreen(); return false; }
        screenPipe = pipeline ("copy.frag", source[0].draw, screenPass.get());
        if (screenPipe == nullptr) { closeScreen(); return false; }
        sized = ! chain->currentPixelSize().isEmpty();
        return true;
    }
    void closeScreen()
    {
        rhi->finish();
        screenPipe.reset();
        chain.reset();
        screenPass.reset();
    }
};

// ------------------------------------------------------------------------------------------------ images fixes
static FramePtr frameOf (const QImage& image)
{
    if (image.isNull()) return {};
    QImage i = image.convertToFormat (QImage::Format_RGBA8888);
    if (i.width() > 1920 || i.height() > 1080) i = i.scaled (1920, 1080, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    auto f = std::make_shared<Frame>();
    f->width = i.width();
    f->height = i.height();
    f->plane[0] = QByteArray ((const char*) i.constBits(), i.sizeInBytes());
    return f;
}
static QImage testPattern()
{
    QImage i (1920, 1080, QImage::Format_RGB32);
    i.fill (QColor (20, 20, 24));
    QPainter p (&i);
    const QColor bars[] { Qt::white, Qt::yellow, Qt::cyan, Qt::green, Qt::magenta, Qt::red, Qt::blue };
    for (int k = 0; k < 7; ++k) p.fillRect (210 + k * 214, 330, 215, 420, bars[k]);
    p.setPen (QPen (Qt::white, 6));
    p.drawRect (3, 3, 1913, 1073);                                 // si ce cadre est coupe, le projecteur rogne l'image
    p.setRenderHint (QPainter::Antialiasing);
    p.setPen (QPen (QColor (255, 102, 0), 6));
    p.drawEllipse (QPoint (960, 540), 500, 500);                   // si ce rond est ovale, le format est mauvais
    return i;
}

// ------------------------------------------------------------------------------------------------ le moteur
Engine::Engine (QObject* parent) : QObject (parent) {}
Engine::~Engine() { stop(); }

void Engine::start (Power p)
{
    if (thread.joinable()) return;
    power = p;
    quit = false;
#if QT_CONFIG(opengl) && !QT_CONFIG(metal)
    fallback.reset (QRhiGles2InitParams::newFallbackSurface());    // doit naitre dans le fil de l'interface
#endif
    running = true;
    thread = std::thread ([this] { run(); });
}
void Engine::stop()
{
    if (thread.joinable())
    {
        detach();
        quit = true;
        wake.notify_all();
        thread.join();
    }
    fallback.reset();
    std::vector<std::shared_ptr<video::Player>> all;
    {
        const std::lock_guard g (lock);
        all.swap (old);
        for (auto& l : layer) if (l) all.push_back (std::move (l));
    }
    for (auto& p : all) p->askStop();
}
void Engine::post (std::function<void()> f)
{
    if (! running) return;
    auto done = std::make_shared<QSemaphore>();
    {
        const std::lock_guard g (lock);
        jobs.push_back ([f = std::move (f), done] { f(); done->release(); });
    }
    wake.notify_all();
    while (! done->tryAcquire (1, 50)) if (! running) return;
}
bool Engine::attach (QWindow* window)
{
    bool ok = false;
    post ([&] { ok = gpu != nullptr && gpu->openScreen (window); if (ok && lateSizeForTest) gpu->sized = false; });
    onScreen = ok;
    return ok;
}
void Engine::resized()
{
    if (onScreen) post ([this]
    {
        if (gpu == nullptr || gpu->chain == nullptr) return;
        gpu->sized = gpu->fitScreen();
        screenWidth = gpu->chain->currentPixelSize().width();
        screenHeight = gpu->chain->currentPixelSize().height();
    });
}
void Engine::detach()
{
    if (! onScreen) return;
    onScreen = false;
    post ([this] { if (gpu != nullptr && gpu->chain != nullptr) gpu->closeScreen(); });
}

void Engine::play (int l, const video::ClipPtr& clip, bool loop, double speed, bool reverse)
{
    if (l < 0 || l > 1 || clip == nullptr) return;
    auto next = std::make_shared<video::Player> (clip, loop, speed, reverse);
    std::vector<std::shared_ptr<video::Player>> finished;           // detruits ici, hors du verrou
    const std::lock_guard g (lock);
    if (layer[l]) { layer[l]->askStop(); old.push_back (std::move (layer[l])); }
    layer[l] = std::move (next);
    std::erase_if (old, [&] (auto& p) { if (! p->stopped()) return false; finished.push_back (std::move (p)); return true; });
}
void Engine::clear (int l)
{
    if (l < 0 || l > 1) return;
    const std::lock_guard g (lock);
    if (layer[l]) { layer[l]->askStop(); old.push_back (std::move (layer[l])); }
    layer[l].reset();
}
void Engine::setClipOptions (const QString& path, bool loop, double speed, bool reverse)
{
    const std::lock_guard g (lock);
    for (auto& l : layer) if (l && l->clip()->path == path) { l->setLoop (loop); l->setSpeed (speed); l->setReverse (reverse); }
}
void Engine::setEffect (int l, Effect e, EffectState s)
{
    if (l < 0 || l > 1 || e < 0 || e >= kEffects) return;
    s.amount = std::clamp (s.amount, 0.0, 1.0);
    const std::lock_guard g (lock);
    effects[l][e] = s;
}
void Engine::setTempo (double bpm) { const std::lock_guard g (lock); clock.setBpm (bpm, seconds()); }
std::optional<double> Engine::tap()
{
    const double now = seconds();
    const std::lock_guard g (lock);
    if (following && follow.locked (now))                           // le tempo vient d'ailleurs : ce coup place seulement le temps
    {
        follow.place (std::round (follow.beats (now)), now, true);
        return {};
    }
    if (onNet && netNow) return {};                                 // Link donne aussi le temps
    const auto bpm = taps.hit (now);
    if (bpm) clock.setBpm (*bpm, now);
    clock.align (now);
    return bpm;
}
void Engine::midiClock (const QString& device, int status, int position, double at)
{
    const std::lock_guard g (lock);
    if (clockFrom != device)                                        // deux appareils : le premier, tant qu'il parle
    {
        if (at - follow.heard() < 1) return;
        follow.clear();
        clockFrom = device;
        songPosition = -1;
    }
    if (status == 0xF8) follow.tick (at);
    else if (status == 0xF2) songPosition = position * 6;           // en doubles croches
    else if (status == 0xFA || status == 0xFB)
    {
        const int from = status == 0xFA ? 0 : songPosition;
        songPosition = -1;
        if (from < 0) return;                                       // reprend ou il en etait : on n'a pas cesse de compter
        follow.start (from);
        if (following) clock.sync (clock.bpm(), double (from) / beat::Follow::kPerBeat, at);
    }
}
void Engine::setSource (Source s)
{
    auto other = std::make_unique<TempoLink>();                    // ouvrir ou fermer le reseau peut durer : l'image n'attend pas
    other->setOn (s == Net);
    const std::lock_guard g (lock);
    following = s == Midi;
    onNet = s == Net;
    netNow.reset();
    net.swap (other);
}
Engine::Followed Engine::followed() const
{
    {
        const std::lock_guard g (lock);
        if (onNet) return { true, netNow.has_value(), true, netNow ? netNow->bpm : 0, "Ableton Link" };
    }
    return heardClock();
}
Engine::Followed Engine::heardClock() const
{
    const std::lock_guard g (lock);
    const bool locked = follow.locked (seconds());
    return { following, locked, follow.isSure(), locked ? follow.bpm() : 0, clockFrom };
}
void Engine::setShape (const std::optional<Shape>& s) { const std::lock_guard g (lock); shape = s; }
void Engine::setTitle (const std::optional<Title>& t, bool fresh)
{
    // 1080 pixels de haut pour 900 points : net sur la sortie. Ecrit ici, dans le fil de l'interface : l'image n'attend pas
    const auto look = [] (Title a) { a.speed = 0; a.beat = false; a.on = Over::Front; return a; };      // ce qui ne change pas les lettres
    bool same = false;
    { const std::lock_guard g (lock); same = title && t && look (*title) == look (*t); }
    const Title::Drawn d = t && ! same ? t->draw (1080 / 900.0) : Title::Drawn();
    const std::lock_guard g (lock);
    if (t && (fresh || ! title || title->text != t->text || title->style != t->style)) ++titleTexts;
    title = t;
    if (! same) { words = d; ++wordsNumber; }
    if (fresh) ++titleStarts;
}
bool Engine::hasClip (int l) const { const std::lock_guard g (lock); return layer[l] != nullptr; }
void Engine::setPanicPicture (const QImage& image)
{
    const QImage copy = image.copy();
    const std::lock_guard g (lock);
    picture = copy;
    ++pictureNumber;
}

void Engine::run()
{
    gpu = std::make_unique<Gpu>();
    const auto giveUp = [this] (const QString& why)
    {
        gpu.reset();
        onScreen = false;
        running = false;
        emit failed (why);
    };
    if (const QString e = gpu->create (fallback.get()); ! e.isEmpty()) return giveUp (e);
    backendName = gpu->rhi->backendName();
    gpu->ready = [this] (const QImage& a, const QImage& b, const QImage& o) { emit previews (a, b, o); };

    FramePtr still, mire;
    int stillNumber = 0, frames = 0, errors = 0;
    auto last = Clock::now(), counted = last, shown = last - std::chrono::seconds (1), due = last, retry = last;
    const auto began = last;
    Pace pace;                                                      // compte en secondes depuis « began »
    bool prompt = false, trailing[2] {};
    double since[2] {}, planned = 0;                                // depuis le dernier dessin de chaque couche ; images attendues depuis la derniere mesure
    int rate = rateOf (power);
    double angle = 0, travelled = 0, age = 0;
    int starts = 0, texts = 0;
    while (! quit)
    {
        const Pool pool;
        std::vector<std::function<void()>> now;
        std::shared_ptr<video::Player> playing[2];
        {
            std::unique_lock g (lock);
            const auto awake = [this] { return quit || ! jobs.empty(); };
            if (! awake()) wake.wait_until (g, due, awake);
            now.swap (jobs);
        }
        for (auto& f : now) f();
        if (quit) break;
        if (const int ms = wakeLateForTest; ms > 0 && Clock::now() >= due) std::this_thread::sleep_for (std::chrono::milliseconds (ms));
        const auto t = Clock::now();
        if (t < due) continue;                                      // reveille par une demande, pas par l'heure
        QImage newPicture;
        bool changed = false;
        Gpu::Order o;
        {
            const std::lock_guard g (lock);
            for (int i = 0; i < 2; ++i) playing[i] = layer[i];
            const double at = seconds();
            if (following && follow.locked (at))
            {
                if (! follow.isPlaced()) follow.place (clock.beats (at), at, false);       // pas de Start recu : le temps reste ou il etait
                clock.sync (follow.bpm(), follow.beats (at), at);
            }
            if (onNet && (netNow = net->read (at))) clock.sync (netNow->bpm, netNow->beats, at);
            clock.step (at, strobeEvery);
            const double beat = clock.pulse (at);
            pulseNow = beat;
            o.flash = strobe ? clock.flash (at) : 0;
            o.time = std::fmod (at, 314.15926535);                  // 100 pi : la rotation du kaleidoscope retombe juste
            for (int i = 0; i < 2; ++i)
                for (int e = 0; e < kEffects; ++e)
                {
                    const EffectState& s = effects[i][e];
                    if (! s.on) continue;
                    // Miroir et decoupe n'ont pas de milieu : au tempo, la moitie du temps. A zero, leur premiere forme
                    if (e == Mirror || e == Split) o.effect[i][e] = s.beat && beat < 0.25 ? 0.f : float (std::max (0.001, s.amount));
                    else o.effect[i][e] = float (s.amount * (s.beat ? beat : 1));
                }
            o.shape = shape;
            if (shape) o.shapeOn = layerOf (shape->on);
            if (shape && shape->beat) o.swell = 1 + 0.25 * beat;
            if (title)
            {
                o.words = words;
                o.wordsNumber = wordsNumber;
                if (starts != titleStarts) { starts = titleStarts; travelled = 0; }
                if (texts != titleTexts) { texts = titleTexts; age = 0; }          // un nouveau texte s'ecrit depuis le debut
                age += std::min (0.25, std::chrono::duration<double> (t - last).count());
                travelled += std::min (0.25, std::chrono::duration<double> (t - last).count()) * title->velocity();
                o.wordsAt = title->at (words, travelled);
                const double beats = clock.beats (at);
                const auto& [w, h, size] = std::tuple { words.width, words.height, words.points };
                o.moving[7] = title->stacked;
                if (w <= 0 || h <= 0) {}
                else if (title->style == Title::Wave)              // une vague passe en deux temps
                {
                    o.moving[0] = 1;
                    o.moving[1] = float (title->waveHigh() * size / (title->stacked ? w : h));
                    o.moving[2] = float (std::fmod (beats, 2) * M_PI);
                    o.moving[3] = float ((title->stacked ? h : w) / (size * 5));
                }
                else if (title->style == Title::Glitch)            // il saute un temps sur deux, en trois tirages ; il ne clignote jamais
                {
                    const double where = std::fmod (std::fmod (beats, 2) + 2, 2);
                    o.moving[0] = 2;
                    o.moving[1] = float (title->shift() * size / w);
                    o.moving[2] = float (std::fmod (std::floor (beats / 2) * 3 + std::floor (where * 6), 997));
                    o.moving[3] = where < 0.5;
                }
                else if (title->style == Title::Typewriter)
                {
                    const auto cell = title->written (words, age);
                    o.moving[0] = 3;
                    o.moving[4] = cell.from;
                    o.moving[5] = cell.to;
                    o.moving[6] = cell.end;
                }
                o.titleAngle = title->angle * M_PI / 180;
                o.wordsOn = layerOf (title->on);
                if (title->beat) o.titleSwell = 1 + 0.14 * beat;
            }
            if (stillNumber != pictureNumber) { newPicture = picture; stillNumber = pictureNumber; changed = true; }
        }
        if (changed) still = frameOf (newPicture);

        const Power p = power;
        bool toScreen = gpu->chain != nullptr && visible && t >= retry;
        if (toScreen && ! gpu->sized)                               // pas encore de taille : l'interface la relit (outputNeedsResize)
        {
            toScreen = false;
            retry = t + std::chrono::milliseconds (100);
            emit outputNeedsResize();
        }
        // Vers un ecran a 60 : un rien plus vite que lui, c'est sa synchro verticale qui donne l'heure exacte
        // Sortie eteinte ou cachee : les apercus en montrent 30 par seconde, en calculer 60 ne sert a personne
        const double real = std::chrono::duration<double> (t - last).count();
        planned += real * rate;                                    // avec la cadence d'avant : c'est elle qui a fixe l'heure de cette image
        rate = gpu->chain != nullptr && visible ? rateOf (p) : std::min (rateOf (p), 30);
        pace.next (std::chrono::duration<double> (t - began).count(), (toScreen && p == Full ? 0.995 : 1.0) / rate);
        due = began + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (pace.due));
        // Pas en « Share with sound » : a cote de DAW Pulses, la video reste au second rang
        if (const bool want = toScreen && p != Share; want != prompt) { prompt = want; wakeOnTime (want); }
        const double passed = std::min (0.25, real);
        last = t;

        o.fade = std::clamp (fade.load(), 0.0, 1.0);
        o.previews = t - shown >= std::chrono::milliseconds (25);         // 30 par seconde, meme si un reveil a un peu de retard
        for (int i = 0; i < 2; ++i)
        {
            if (playing[i]) o.frame[i] = playing[i]->advance (passed);
            // Le crossfader a fond de l'autre cote : seul l'apercu montre cette couche. Elle revient dans l'image meme ou il bouge
            o.asleep[i] = ! o.previews && (i == 0 ? o.fade >= 1 : o.fade <= 0);
            since[i] = std::min (0.25, since[i] + passed);
            if (o.asleep[i]) continue;
            const float e = o.fills (i) ? o.effect[i][Echo] : 0;       // la trainee dure pareil a 30 et a 60 images par seconde
            if (e > 0 && trailing[i]) o.keep[i] = float (std::exp (-since[i] / (0.05 + 1.2 * e)));
            trailing[i] = e > 0;
            since[i] = 0;
        }
        if (! o.shape || o.shape->spin == 0) angle = 0;             // arretee : bien droite
        else angle = std::fmod (angle + passed * o.shape->turns() * 2 * M_PI, 2 * M_PI);         // changer la vitesse ne la fait pas sauter
        o.angle = angle;
        gpu->noCompressed = noCompressedForTest;
        direct = gpu->directs;
        o.blend = blend;
        o.panic = panic;                                            // Panic et la mire cachent aussi le strobe
        if (o.panic) o.still = still;
        else if (pattern) { if (! mire) mire = frameOf (testPattern()); o.still = mire; }
        if (! gpu->setSize (sizeOf (p))) return giveUp ("The graphics card has no memory left");

        QRhi* rhi = gpu->rhi.get();
        QRhi::FrameOpResult r = QRhi::FrameOpError;
        if (toScreen)
        {
            r = rhi->beginFrame (gpu->chain.get());
            if (r == QRhi::FrameOpSuccess)
            {
                o.toScreen = true;
                o.refuse = refuseForTest;
                if (! gpu->draw (gpu->chain->currentFrameCommandBuffer(), o))
                {
                    ++refusals;                                    // une demande refusee peut bloquer une seconde : ne pas insister
                    retry = Clock::now() + std::chrono::milliseconds (500);
                    emit outputNeedsResize();                      // la taille a peut-etre change
                }
                else ++onScreenFrames;
                r = rhi->endFrame (gpu->chain.get());
            }
            if (r == QRhi::FrameOpSwapChainOutOfDate) { emit outputNeedsResize(); r = QRhi::FrameOpSuccess; o.previews = false; }
        }
        else
        {
            QRhiCommandBuffer* cb = nullptr;
            r = rhi->beginOffscreenFrame (&cb);
            if (r == QRhi::FrameOpSuccess) { gpu->draw (cb, o); r = rhi->endOffscreenFrame(); }
        }
        if (r == QRhi::FrameOpDeviceLost || (r != QRhi::FrameOpSuccess && ++errors > 120)) return giveUp ("The graphics card stopped answering");
        for (int i = 0; i < 2; ++i) drawnLayers[i] = gpu->drawn[i];
        if (r == QRhi::FrameOpSuccess) { errors = 0; ++frames; if (o.previews) shown = t; }
        if (const double s = std::chrono::duration<double> (t - counted).count(); s >= 1)
        {
            const auto late = [&] (int i) { return playing[i] && playing[i]->late(); };
            const auto broken = [&] (int i) { return playing[i] && playing[i]->failed(); };
            wantedRate = planned / s;
            planned = 0;
            emit measured (frames / s, late (0), late (1), broken (0), broken (1));
            frames = 0;
            counted = t;
        }
    }
    if (gpu->chain != nullptr) gpu->closeScreen();
    gpu->rhi->finish();
    gpu.reset();
    running = false;
}
