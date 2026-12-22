// Fuzzy John DAW Pulses — la Maschine dans l'app Qt. Licence : GPLv3.
#include "maschine_link.h"
#include <cstdio>
#include <QElapsedTimer>

#include "fuzzy_control/calibration.h"
#include "fuzzy_control/ni_agent.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cstdlib>

using namespace fuzzy::control;

MaschineLink::MaschineLink (QObject* parent) : QObject (parent)
{
    timer.setInterval (33);                          // 30 fois par seconde au plus
    connect (&timer, &QTimer::timeout, this, &MaschineLink::poll);
    searchTimer.setInterval (2000);
    connect (&searchTimer, &QTimer::timeout, this, &MaschineLink::search);
}

MaschineLink::~MaschineLink()
{
    close();
}

bool MaschineLink::open()
{
    if (! quiet)
        givenBack = false;                           // Connect : l'appli la reprend
    if (isOpen())
        return true;
    device = std::make_unique<MaschineMk3>();
    std::string error;
    if (! device->open (error, MaschineMk3::Access::Shared))
    {
        device.reset();
        if (! quiet)                                 // RC2 : recherche toute seule : pas de message d'erreur
        {
            statusText = automatic ? tr ("No controller: it connects by itself when you plug it in")
                                   : tr ("Maschine: %1").arg (QString::fromStdString (error));
            emit statusChanged();
            updateSearch();
        }
        return false;
    }
    productName = QString::fromStdString (device->productName());

    // Ecrans : sur macOS l'agent NI les tient -> pause, relance a la fermeture
    openScreens();

    // Calibration : valeurs du modele, puis le fichier de l'utilisateur s'il existe
    cal = std::make_unique<Calibration> (Calibration::defaultsFor (device->productName()));
    std::vector<std::string> warnings;
    cal->load (defaultCalibrationPath (device->productName()), warnings);
    Calibration used = *cal;                         // + Settings > Hardware
    used.velocityExponent = hw.curve;
    applyLevels (used);
    minVelocity = hw.minVelocity;
    device->decoder().applyCalibration (used);
    lights = std::make_unique<Mk3Lights> (used);

    if (! device->start ([this] (const Event& e)
        {
            // Tache des pads : le son part tout de suite, l'interface suit.
            Event ev = e;
            if (ev.type == Event::Type::PadOn)            // Settings > Hardware : velocite minimale
                ev.value = std::max (ev.value, minVelocity.load());
            if ((ev.type == Event::Type::PadOn || ev.type == Event::Type::PadOff) && padHandler)
                padHandler (ev.id, ev.value, ev.type == Event::Type::PadOn);
            std::lock_guard<std::mutex> g (lock);
            pending.push_back (ev);
        }, error))
    {
        statusText = tr ("Maschine: %1").arg (QString::fromStdString (error));
        close();
        return false;
    }
    statusText = tr ("%1 connected%2").arg (productName, screens ? "" : tr (" (no screens)"));
    lightsDirty = screensDirty = true;
    display.forceFullRedraw();
    timer.start();
    updateSearch();
    emit statusChanged();
    return true;
}

bool MaschineLink::openScreens()
{
    std::string error;
    screens = device->openDisplay (error);
    if (! screens && ni::agentRunning())
    {
        niPaused = ni::pauseAgent() || niPaused;     // RC2 : deja en pause avant le debranchement : le rester
        screens = device->openDisplay (error);
    }
    return screens;
}

// ------------------------------------------------------------ RC2 : debranchee, rebranchee
void MaschineLink::setAutoConnect (bool on)
{
    automatic = on;
    if (on)
        givenBack = false;
    else if (! isOpen() && niPaused)                 // elle etait attendue : le logiciel NI repart
    {
        ni::resumeAgent();
        niPaused = false;
    }
    updateSearch();
}

void MaschineLink::giveBack()
{
    givenBack = true;
    close();
    updateSearch();
}

void MaschineLink::updateSearch()
{
    const bool wanted = automatic && ! givenBack && (! isOpen() || (! screens && screenTries > 0));
    if (! wanted)
    {
        searchTimer.stop();
        watch.reset();
        openTries = 0;
    }
    else if (! searchTimer.isActive())
        searchTimer.start();
}

void MaschineLink::lostDevice()
{
    timer.stop();
    release();                                       // (l'agent NI reste en pause : elle va revenir)
    statusText = automatic ? tr ("%1 unplugged: it reconnects by itself").arg (productName)
                           : tr ("%1 unplugged: plug it in, then Connect").arg (productName);
    if (! automatic && niPaused)                     // Manual : rien ne la reprendra toute seule
    {
        ni::resumeAgent();
        niPaused = false;
    }
    updateSearch();
    emit unplugged();
    emit statusChanged();
}

void MaschineLink::search()
{
    if (isOpen())                                    // rebranchee : ses ecrans arrivent parfois apres les pads
    {
        --screenTries;
        if (openScreens())
        {
            statusText = tr ("%1 connected%2").arg (productName, QString());
            display.forceFullRedraw();
            screensDirty = true;
            emit statusChanged();
        }
        updateSearch();
        return;
    }
    if (! watch)
        watch = std::make_unique<DeviceWatch>();
    if (! watch->present())
    {
        openTries = 0;
        return;
    }
    if (openTries >= 5)                              // la, mais impossible a ouvrir : attendre qu'on la rebranche
        return;
    ++openTries;
    quiet = true;
    screenTries = 3;
    const bool ok = open();
    quiet = false;
    if (ok)
        emit reconnected();
}

void MaschineLink::release()
{
    if (device)
        device->close();
    device.reset();
    screens = false;
}

void MaschineLink::close()
{
    timer.stop();
    screenTries = 0;
    if (device)
    {
        device->stop();
        if (lights)
        {
            lights->clear();
            lights->send (*device);
        }
        if (screens)
        {
            display.screen (0).fill (kBlack);
            display.screen (1).fill (kBlack);
            display.send (*device);
        }
        release();
    }
    if (niPaused)
        ni::resumeAgent();                           // la Maschine revient au logiciel NI
    niPaused = screens = false;
}

// RC5f, mesure : FUZZY_SCREEN_TIMING=1 : toutes les 2 s, dans le terminal
static void noteScreenTiming (qint64 us, long bytes, bool part)
{
    static const bool timing = qEnvironmentVariableIsSet ("FUZZY_SCREEN_TIMING");
    if (! timing)
        return;
    static QElapsedTimer since;
    static int frames = 0, parts = 0;
    static qint64 totalUs = 0, maxUs = 0, totalBytes = 0;
    if (! since.isValid())
        since.start();
    ++frames;
    parts += part;
    totalUs += us;
    maxUs = std::max (maxUs, us);
    totalBytes += std::max (0L, bytes);
    if (since.elapsed() < 2000)
        return;
    std::printf ("[screens] %d envois (dont %d bouts) en %.1f s : %.2f ms en moyenne, %.2f ms au plus, %lld Ko par envoi\n",
                 frames, parts, since.elapsed() / 1000.0, totalUs / 1000.0 / frames, maxUs / 1000.0,
                 (long long) (totalBytes / frames / 1024));
    std::fflush (stdout);
    since.restart();
    frames = parts = 0;
    totalUs = maxUs = totalBytes = 0;
}

void MaschineLink::poll()
{
    std::vector<Event> events;
    {
        std::lock_guard<std::mutex> g (lock);
        events.swap (pending);
    }
    for (const auto& e : events)
    {
        switch (e.type)
        {
            case Event::Type::PadOn:      emit pad (e.id, e.value, true); break;
            case Event::Type::PadOff:
                if (std::string (e.name) == "missed")    // relachement perdu, rattrape par la garde
                    qWarning ("[maschine] pad %d : relachement perdu, note arretee "
                              "(plus grand ecart normal entre deux pressions : %d ms)",
                              e.id, device ? device->decoder().maxPadGapMs() : 0);
                emit pad (e.id, 0, false);
                break;
            case Event::Type::ButtonDown: emit button (QString::fromUtf8 (e.name), true); break;
            case Event::Type::ButtonUp:   emit button (QString::fromUtf8 (e.name), false); break;
            case Event::Type::Knob:       emit knob (e.id, e.value); break;
            case Event::Type::Jog:        emit jog (e.value); break;
            default: break;
        }
    }
    if (! device)
        return;
    if (device->lost())                              // RC2 : debranchee (les PadOff viennent d'etre traites)
    {
        // un dernier passage : des PadOff ont pu arriver entre la lecture de la file et ce test
        std::vector<Event> last;
        {
            std::lock_guard<std::mutex> g (lock);
            last.swap (pending);
        }
        for (const auto& e : last)
            if (e.type == Event::Type::PadOff)
                emit pad (e.id, 0, false);
        lostDevice();
        return;
    }
    if (lightsDirty && lights && paintLights)
    {
        lightsDirty = false;
        paintLights (*lights);
        lights->send (*device);                      // seulement ce qui a change
    }
    if (screensDirty && screens && paintScreens)
    {
        screensDirty = false;
        QElapsedTimer t;
        t.start();
        paintScreens (display.screen (0), display.screen (1));
        if (screenParts)                             // C1 : le clavier dessine : par petits bouts
        {
            if (! partWaiting)
                sendScreenPart();
            return;
        }
        const long bytes = display.send (*device);   // seulement les lignes qui ont change
        noteScreenTiming (t.nsecsElapsed() / 1000, bytes, false);
    }
}

void MaschineLink::sendScreenPart()
{
    partWaiting = false;
    if (! device || device->lost() || ! screens)
        return;
    QElapsedTimer t;
    t.start();
    const long bytes = display.sendPart (*device, kPartRows);
    if (bytes <= 0)                                  // tout est envoye (ou erreur : au prochain dessin)
        return;
    noteScreenTiming (t.nsecsElapsed() / 1000, bytes, true);
    partWaiting = true;
    QTimer::singleShot (0, this, &MaschineLink::sendScreenPart);
}

// --- Settings > Hardware ---------------------------------------------------------------
static QString hardwareFile()
{
    return QDir::homePath() + "/.config/fuzzy-turtle/hardware.json";
}

MaschineLink::Hardware MaschineLink::loadHardware()
{
    Hardware h;
    QFile f (hardwareFile());
    if (f.open (QIODevice::ReadOnly))
    {
        const QJsonObject o = QJsonDocument::fromJson (f.readAll()).object();
        h.curve = std::clamp (o["curve"].toDouble (0.5), 0.2, 3.0);
        h.minVelocity = std::clamp (o["min_velocity"].toInt (1), 1, 127);
        h.brightness = std::clamp (o["brightness"].toInt (1), 0, 3);
    }
    return h;
}

bool MaschineLink::saveHardware (const Hardware& h)
{
    QDir().mkpath (QDir::homePath() + "/.config/fuzzy-turtle");
    QFile f (hardwareFile());
    if (! f.open (QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write (QJsonDocument (QJsonObject { { "curve", h.curve }, { "min_velocity", h.minVelocity },
                                          { "brightness", h.brightness } }).toJson());
    return true;
}

void MaschineLink::applyLevels (fuzzy::control::Calibration& c) const
{
    // niveaux des boutons a une couleur (doux / vif) et des boutons d'ecran (repos / actif)
    static constexpr int kLevels[4][4] { { 2, 4, 6, 25 }, { 4, 7, 12, 50 }, { 8, 24, 24, 90 }, { 16, 64, 40, 127 } };
    if (hw.brightness == 1)
        return;                                      // normale : la calibration telle quelle
    const auto& l = kLevels[std::clamp (hw.brightness, 0, 3)];
    c.buttonDim = (uint8_t) l[0];
    c.buttonBright = (uint8_t) l[1];
    c.screenIdle = (uint8_t) l[2];
    c.screenActive = (uint8_t) l[3];
}

void MaschineLink::setHardware (const Hardware& h)
{
    hw = h;
    saveHardware (h);
    minVelocity = h.minVelocity;
    if (! isOpen() || ! cal || ! lights)
        return;
    fuzzy::control::Calibration used = *cal;
    used.velocityExponent = h.curve;
    applyLevels (used);
    device->decoder().setVelocityExponent (h.curve);
    lights->applyCalibration (used);
    lights->forceResend();
    lightsDirty = true;
}
