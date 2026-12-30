// Fuzzy VJing Player — voir output.h. Licence : GPLv3.
#include "output.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QSettings>
#include <QTimer>
#include <QWidget>

// Mac : pas le plein ecran du systeme. Selon les reglages de Mission Control, il peut noircir l'autre ecran, donc l'appli elle-meme.
// Une fenetre sans bord, de la taille du projecteur, au-dessus du menu et des notifications, et la meme dans tous les bureaux.
#if defined(__APPLE__)
#include <objc/message.h>
static void coverScreen (QWindow* w)
{
    const id window = reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (reinterpret_cast<id> (w->winId()), sel_registerName ("window"));
    if (window == nullptr) return;
    const auto set = reinterpret_cast<void (*) (id, SEL, long)> (objc_msgSend);
    set (window, sel_registerName ("setLevel:"), 1000);                                    // NSScreenSaverWindowLevel
    set (window, sel_registerName ("setCollectionBehavior:"), (1 << 0) | (1 << 4) | (1 << 8));   // tous les bureaux, immobile, meme a cote d'un plein ecran
}
#endif

OutputWindow::OutputWindow (Engine& e, bool framed) : engine (e)
{
#if QT_CONFIG(metal)
    setSurfaceType (QSurface::MetalSurface);
#else
    setSurfaceType (QSurface::OpenGLSurface);
#endif
    setTitle ("Fuzzy VJing Player - Output");
    if (! framed) setFlags (Qt::Window | Qt::FramelessWindowHint);
}
bool OutputWindow::event (QEvent* e)
{
    if (e->type() == QEvent::Close) { e->ignore(); emit closeAsked(); return true; }
    if (e->type() == QEvent::KeyPress) { emit key (static_cast<QKeyEvent*> (e)); return true; }
    return QWindow::event (e);
}
void OutputWindow::resizeEvent (QResizeEvent*) { engine.resized(); }
void OutputWindow::exposeEvent (QExposeEvent*) 
{
    if (isExposed()) engine.resized();                // d'abord la vraie taille, ensuite on dessine
    engine.setVisible (isExposed());
}

Output::Output (Engine& e, QWidget* m) : engine (e), main (m)
{
    connect (qGuiApp, &QGuiApplication::screenRemoved, this, [this] (QScreen* s)
    {
        if (window != nullptr && place == idOf (s))   // sans cela, la fenetre viendrait se poser sur l'ecran de l'appli
        {
            removeWindow();
            waiting = true;
            emit lost();
        }
        emit changed();
    });
    connect (qGuiApp, &QGuiApplication::screenAdded, this, [this] (QScreen*)
    {
        QTimer::singleShot (800, this, [this]         // le temps que le systeme range ses ecrans
        {
            if (waiting && QSettings().value ("output/comeBack", true).toBool() && screenOf (place) != nullptr)
            {
                choose (place);
                if (QString error; open (error)) emit back();
            }
            emit changed();
        });
    });
    connect (&engine, &Engine::outputNeedsResize, this, [this] { engine.resized(); });
    connect (&engine, &Engine::failed, this, [this] { close(); });
}
Output::~Output() { removeWindow(); }

QScreen* Output::screenOf (const QString& id) const
{
    for (QScreen* s : QGuiApplication::screens()) if (idOf (s) == id) return s;
    return nullptr;
}
QList<Output::Choice> Output::choices() const
{
    QList<Choice> l;
    for (QScreen* s : QGuiApplication::screens())
        if (s != main->screen())
        {
            const QSize z = s->size() * s->devicePixelRatio();
            l << Choice { idOf (s), s->name(), QString ("%1 × %2, %3 Hz").arg (z.width()).arg (z.height()).arg (qRound (s->refreshRate())) };
        }
    l << Choice { kWindow, tr ("In a window"), tr ("To try without a projector") };
    return l;
}
QString Output::chosen() const
{
    const QString saved = QSettings().value ("output/screen").toString();
    const auto all = choices();
    for (const auto& c : all) if (c.id == saved) return saved;
    return all.front().id;
}
void Output::choose (const QString& id) { QSettings().setValue ("output/screen", id); emit changed(); }

bool Output::open (QString& error)
{
    removeWindow();
    waiting = false;
    place = chosen();
    QScreen* s = place == kWindow ? nullptr : screenOf (place);
    window = new OutputWindow (engine, s == nullptr);
    connect (window, &OutputWindow::key, this, &Output::key);
    connect (window, &OutputWindow::closeAsked, this, &Output::close, Qt::QueuedConnection);
    setHideMouse (QSettings().value ("output/hideMouse", true).toBool());
    if (s != nullptr)
    {
        window->setScreen (s);
        window->setGeometry (s->geometry());
#if defined(__APPLE__)
        window->show();
        coverScreen (window);
#else
        window->showFullScreen();
#endif
    }
    else
    {
        window->resize (960, 540);
        window->show();
    }
    engine.setVisible (window->isExposed());          // sinon, au premier « expose »
    if (! engine.attach (window))
    {
        removeWindow();
        error = tr ("The graphics card refused this screen");
        emit changed();
        return false;
    }
    keepAwake (true);
    if (s != nullptr) QTimer::singleShot (300, main, [m = main] { m->raise(); m->activateWindow(); });   // le clavier reste a l'appli
    emit changed();
    return true;
}
void Output::removeWindow()
{
    if (window == nullptr) return;
    engine.setVisible (false);
    engine.detach();                                  // le fil de l'image lache la fenetre avant qu'elle disparaisse
    window->hide();
    window->deleteLater();
    window = nullptr;
}
void Output::close()
{
    removeWindow();
    waiting = false;
    keepAwake (false);
    emit changed();
}
QString Output::description() const
{
    if (waiting) return tr ("Screen unplugged");
    if (window == nullptr) return tr ("Not on a screen");
    for (const auto& c : choices()) if (c.id == place) return c.id == kWindow ? c.name : c.name + ", " + c.info.section (',', 0, 0);
    return {};
}
void Output::setHideMouse (bool on)
{
    if (window == nullptr) return;
    if (on && place != kWindow) window->setCursor (Qt::BlankCursor);
    else window->unsetCursor();
}
void Output::keepAwake (bool on)
{
#if defined(__APPLE__)                                // ni veille ni economiseur d'ecran tant que la sortie est allumee
    if (on && awake.state() == QProcess::NotRunning) awake.start ("/usr/bin/caffeinate", { "-d", "-i", "-w", QString::number (QCoreApplication::applicationPid()) });
    if (! on && awake.state() != QProcess::NotRunning) { awake.terminate(); awake.waitForFinished (500); }
#else
    (void) on;
#endif
}
