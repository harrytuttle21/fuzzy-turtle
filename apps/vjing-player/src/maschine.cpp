// Fuzzy VJing Player — voir maschine.h. Licence : GPLv3.
#include "maschine.h"

#include "fuzzy_control/calibration.h"
#include "fuzzy_control/maschine_mk3.h"
#include "fuzzy_control/ni_agent.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <chrono>
#include <vector>

using namespace fuzzy::control;
using Clock = std::chrono::steady_clock;

static constexpr auto kScreens = std::chrono::milliseconds (66);          // 15 envois par seconde au plus : ce trafic peut s'entendre dans sa carte son
static constexpr auto kSearch = std::chrono::seconds (2);

// Le reglage de luminosite de DAW Pulses (Settings > Hardware) vaut ici aussi
static void applyBrightness (Calibration& c)
{
    static constexpr int levels[4][4] { { 2, 4, 6, 25 }, { 4, 7, 12, 50 }, { 8, 24, 24, 90 }, { 16, 64, 40, 127 } };
    QFile f (QDir::homePath() + "/.config/fuzzy-turtle/hardware.json");
    if (! f.open (QIODevice::ReadOnly)) return;
    const int b = std::clamp (QJsonDocument::fromJson (f.readAll()).object()["brightness"].toInt (1), 0, 3);
    if (b == 1) return;                               // normale : la calibration telle quelle
    c.buttonDim = (uint8_t) levels[b][0];
    c.buttonBright = (uint8_t) levels[b][1];
    c.screenIdle = (uint8_t) levels[b][2];
    c.screenActive = (uint8_t) levels[b][3];
}

struct Maschine::Device                               // une Maschine ouverte, dans le fil USB
{
    MaschineMk3 usb;
    Mk3Lights lights;
    Mk3Display display;
    ~Device()
    {
        usb.stop();
        if (! usb.lost())
        {
            lights.clear();
            lights.send (usb);
            for (int i = 0; i < 2; ++i) display.screen (i).fill (kBlack);
            display.send (usb);
        }
        usb.close();
    }
};

Maschine::Maschine (QObject* parent) : QObject (parent) {}
Maschine::~Maschine() { stop(); }
void Maschine::stop()
{
    ++current;
    { const std::lock_guard g (lock); quit = true; }
    wake.notify_all();
    if (thread.joinable()) thread.join();
    quit = false;
    now = Off;
}
void Maschine::connectTo (Model m)
{
    if (now != Off && wanted == m) return;
    stop();
    wanted = m;
    now = Connecting;
    newLights = newScreens = true;
    thread = std::thread ([this, t = current, m] { run (t, m); });
    emit changed ({});
}
void Maschine::giveBack()
{
    if (now == Off && ! thread.joinable()) return;
    stop();
    emit changed ({});
}
void Maschine::show (const Lights& l)
{
    {
        const std::lock_guard g (lock);
        if (l == lights) return;
        lights = l;
        newLights = true;
    }
    wake.notify_all();
}
void Maschine::show (const Canvas& left, const Canvas& right)
{
    {
        const std::lock_guard g (lock);
        screens = { left, right };
        newScreens = true;
    }
    wake.notify_all();
}
void Maschine::tell (int ticket, State s, const QString& problem)
{
    QMetaObject::invokeMethod (this, [this, ticket, s, problem]
    {
        if (ticket != current || s == now) return;
        now = s;
        emit changed (problem);
    }, Qt::QueuedConnection);
}

void Maschine::run (int ticket, Model m)
{
    bool paused = false;                              // l'agent NI tient les ecrans sur Mac : en pause tant qu'on les a
    const auto open = [&] (QString& problem) -> std::unique_ptr<Device>
    {
        auto d = std::make_unique<Device>();
        std::string error;
        if (! d->usb.open (error, MaschineMk3::Access::Shared, m == Mk3 ? MaschineMk3::kProductMk3 : MaschineMk3::kProductPlus))
        {
            problem = tr ("No %1 found: is it plugged in and switched on?").arg (nameOf (m));
            return nullptr;
        }
        bool ours = d->usb.openDisplay (error);
        if (! ours && ni::agentRunning())
        {
            paused = ni::pauseAgent() || paused;
            ours = d->usb.openDisplay (error);
        }
        if (! ours)
        {
            problem = tr ("Another app is using this %1. In DAW Pulses: Settings, Hardware, give the controller back, then connect here again").arg (nameOf (m));
            d->usb.close();                           // sans rien y eteindre : elle est a l'autre appli
            return nullptr;
        }
        Calibration c = Calibration::defaultsFor (d->usb.productName());
        std::vector<std::string> warnings;
        c.load (defaultCalibrationPath (d->usb.productName()), warnings);
        applyBrightness (c);
        d->usb.decoder().applyCalibration (c);
        d->lights.applyCalibration (c);
        const auto heard = [this, ticket] (const Event& e)
        {
            QMetaObject::invokeMethod (this, [this, ticket, type = e.type, id = e.id, value = e.value, name = QString::fromUtf8 (e.name)]
            {
                if (ticket != current) return;
                if (type == Event::Type::PadOn || type == Event::Type::PadOff) emit pad (id, type == Event::Type::PadOn);
                else if (type == Event::Type::ButtonDown || type == Event::Type::ButtonUp) emit button (name, type == Event::Type::ButtonDown);
                else if (type == Event::Type::Knob) emit knob (id, value);
                else if (type == Event::Type::Jog) emit jog (value);
            }, Qt::QueuedConnection);
        };
        if (! d->usb.start (heard, error)) { problem = QString::fromStdString (error); d->usb.close(); return nullptr; }
        d->display.forceFullRedraw();
        return d;
    };

    QString problem;
    auto device = open (problem);
    if (device == nullptr)
    {
        if (paused) ni::resumeAgent();
        return tell (ticket, Off, problem);
    }
    tell (ticket, On, {});
    auto drawn = Clock::now() - kScreens;
    bool waitingScreens = true;
    { const std::lock_guard g (lock); newLights = true; }
    for (;;)
    {
        std::optional<Lights> l;
        std::optional<std::array<Canvas, 2>> s;
        {
            std::unique_lock g (lock);
            const auto next = device == nullptr ? kSearch : waitingScreens ? std::chrono::milliseconds (15) : std::chrono::milliseconds (50);
            wake.wait_for (g, next, [&] { return quit || (device && (newLights || (newScreens && ! waitingScreens))); });
            if (quit) break;
            if (device && newLights) { l = lights; newLights = false; }
            waitingScreens |= newScreens;
            if (device && waitingScreens && Clock::now() - drawn >= kScreens) { s = screens; newScreens = waitingScreens = false; }
        }
        if (device == nullptr)                        // debranchee : tout seul des qu'elle revient
        {
            if ((device = open (problem)) == nullptr) continue;
            { const std::lock_guard g (lock); newLights = newScreens = true; }
            tell (ticket, On, {});
            continue;
        }
        if (device->usb.lost())
        {
            device.reset();
            tell (ticket, Waiting, {});
            continue;
        }
        if (l)
        {
            for (int i = 0; i < 16; ++i) device->lights.setPad (i + 1, l->pads[(size_t) i].hue, l->pads[(size_t) i].shade);
            for (int i = 0; i < 8; ++i) device->lights.setGroup (i, l->groups[(size_t) i].hue, l->groups[(size_t) i].shade);
            for (const auto& [name, shade] : l->buttons) device->lights.setButton (name, shade);
            device->lights.send (device->usb);
        }
        if (s)
        {
            device->display.screen (0) = (*s)[0];
            device->display.screen (1) = (*s)[1];
            device->display.send (device->usb);
            drawn = Clock::now();
        }
    }
    device.reset();
    if (paused) ni::resumeAgent();                    // elle revient au logiciel NI
}
