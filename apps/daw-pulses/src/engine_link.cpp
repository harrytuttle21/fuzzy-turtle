#include <QThread>
// Fuzzy John DAW Pulses — lien avec le moteur audio. Licence : GPLv3.
#include "engine_link.h"
#include "drum_file.h"

#include <algorithm>
#include "osc.h"
#include "plugins.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QNetworkDatagram>
#include <QUdpSocket>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <thread>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
const char* kEngineRelative = "prototypes/pad-sound/build/fuzzy_pad_sound_artefacts/Release/fuzzy_pad_sound";
}

EngineLink::EngineLink (QObject* parent) : QObject (parent)
{
    separatePlugins = plugins::separate();
    keptInside = plugins::keptInside();
    sendSocket = ::socket (AF_INET, SOCK_DGRAM, 0);
    // macOS : tampon d'envoi UDP de 9 Ko par defaut ; en rafale, les messages en trop sont
    // jetes (ENOBUFS). Une fin de note jetee = une note bloquee. On l'agrandit.
    const int size = 1 << 20;
    ::setsockopt (sendSocket, SOL_SOCKET, SO_SNDBUF, &size, sizeof (size));
    replies = new QUdpSocket (this);
    if (! replies->bind (QHostAddress::LocalHost, kReplyPort))
        lastError = tr ("Port %1 already in use (is the Python prototype still running?)").arg (kReplyPort);
    connect (replies, &QUdpSocket::readyRead, this, &EngineLink::readReplies);
    process.setProcessChannelMode (QProcess::ForwardedChannels);   // messages du moteur dans le terminal
    connect (&process, &QProcess::finished, this, [this] (int code, QProcess::ExitStatus status)
    {
        audio = {};
        const bool crash = ! stopping && (status == QProcess::CrashExit || code != 0);
        stopping = false;
        emit stopped (crash ? tr ("Audio engine crashed: restarting...") : tr ("Audio engine stopped (code %1)").arg (code));
        if (crash)
            emit crashed();
    });
}

EngineLink::~EngineLink()
{
    stop();
    if (sendSocket >= 0)
        ::close (sendSocket);
}

QString EngineLink::findEngine()
{
    const QString env = qEnvironmentVariable ("FUZZY_ENGINE");
    if (! env.isEmpty() && QFileInfo (env).isExecutable())
        return env;
    QDir dir (QCoreApplication::applicationDirPath());
    for (const char* inside : { "../Helpers/fuzzy_pad_sound", "helpers/fuzzy_pad_sound" })   // RC1 : range dans l'appli (Mac, Linux)
        if (const QString own = QDir::cleanPath (dir.filePath (inside)); QFileInfo (own).isExecutable())
            return own;
    // Sinon (appli compilee sans lui) : dans le depot, en remontant depuis l'appli
    for (int i = 0; i < 10; ++i)
    {
        const QString candidate = dir.filePath (kEngineRelative);
        if (QFileInfo (candidate).isExecutable())
            return candidate;
        if (! dir.cdUp())
            break;
    }
    return {};
}

QStringList EngineLink::startArguments (const QString& output) const
{
    QStringList args { "--osc", "--quiet", "--crash-note", plugins::loadingNoteFile() };   // RC5e3
    if (! output.isEmpty())
        args << "--output" << output;
    if (separatePlugins)                             // P3b
    {
        args << "--separate-plugins";
        for (const QString& name : keptInside)
            args << "--inside" << name;
    }
    return args;
}

bool EngineLink::start (const QString& output)
{
    if (running())
        return true;
    const QString program = findEngine();
    if (program.isEmpty())
    {
        lastError = tr ("Audio engine not found in the app: build DAW Pulses again (cmake --build apps/daw-pulses/build)");
        return false;
    }
    const QStringList args = startArguments (output);
#ifndef Q_OS_WIN
    // Un ancien moteur reste parfois en marche (appli plantee) : il garde le port, le nouveau
    // ne peut pas demarrer et les samples ne sont plus envoyes. On l'arrete d'abord.
    if (QProcess::execute ("pkill", { "-f", QFileInfo (program).fileName() + " --osc" }) == 0)
        QThread::msleep (300);
#endif
    process.start (program, args);
    if (! process.waitForStarted (3000))
    {
        lastError = tr ("Cannot start the audio engine: %1").arg (process.errorString());
        return false;
    }
    lastError.clear();
    return true;
}

void EngineLink::stop()
{
    if (process.state() == QProcess::NotRunning)
        return;
    stopping = true;
    panic();
    process.terminate();
    if (! process.waitForFinished (1500))
        process.kill();
}

bool EngineLink::running() const
{
    return process.state() == QProcess::Running;
}

void EngineLink::send (const QByteArray& packet) const
{
    if (sendSocket < 0)
        return;
    sockaddr_in to {};
    to.sin_family = AF_INET;
    to.sin_port = htons (kEnginePort);
    to.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    // Si macOS refuse un instant (tampon plein), on reessaie au lieu de perdre le message.
    for (int attempt = 0; attempt < 40; ++attempt)
    {
        if (::sendto (sendSocket, packet.constData(), (size_t) packet.size(), 0,
                      reinterpret_cast<const sockaddr*> (&to), sizeof (to)) >= 0)
            return;
        if (errno != ENOBUFS && errno != EAGAIN && errno != EWOULDBLOCK)
            return;                                  // moteur absent... : rien a faire
        std::this_thread::sleep_for (std::chrono::microseconds (200));
    }
    const int n = ++lost;
    qWarning ("[moteur] message perdu (%d en tout) : envois trop nombreux", n);
}

int EngineLink::drumNote (int group, int sound) const
{
    sound = std::clamp (sound, 1, 16);
    const int n = group >= 0 && group < 16 ? drumNotes[(size_t) (group * 16 + sound - 1)].load() : 0;
    return n > 0 ? n : drumfile::noteOf (sound);
}

void EngineLink::setDrumNotes (int group, const std::array<int, 16>& notes)
{
    for (int p = 0; p < 16 && group >= 0 && group < 16; ++p)
        drumNotes[(size_t) (group * 16 + p)] = notes[(size_t) p];
}

static thread_local int noMidiSound = -1;             // groupe x 16 + son - 1 (-1 : aucun)
static thread_local QString noMidiPort;               // 31/12 : la sortie sautee, s'il y en a d'autres
EngineLink::NoMidiOut::NoMidiOut (int group, int sound, const QString& port)
{
    noMidiSound = group * 16 + sound - 1;
    noMidiPort = port;
}
EngineLink::NoMidiOut::~NoMidiOut()
{
    noMidiSound = -1;
    noMidiPort.clear();
}

void EngineLink::midiQuiet (int channel) const { send (fuzzy::osc::message ("/fuzzy/proto/midi/quiet", { channel })); }

void EngineLink::hit (int sound, int velocity, int note, int group, bool adsr, int releaseMs,
                      int gateMs, int synth, int pan, int poly) const
{
    if (const int ch = midiOutChannel (group); ch > 0)   // groupe joue par un instrument MIDI externe
    {
        const int index = group * 16 + sound - 1;
        const bool echo = noMidiSound == index;      // la note vient d'une de nos sorties : pas renvoyee a celle-la
        if (velocity > 0 && (! echo || ! noMidiPort.isEmpty()))
        {
            QVariantList args { ch, midiOutNote (group, sound, note), velocity, gateMs > 0 ? gateMs : adsr ? 0 : 200 };
            if (echo)
                args << noMidiPort;
            send (fuzzy::osc::message ("/fuzzy/proto/midi/note", args));
        }
        // RC3 : « + App sounds » : le son interne joue aussi, s'il y en a un
        if (! midiPlusAppOn (group) || index < 0 || index >= 256 || ! appSound[(size_t) index])
            return;
    }
    send (fuzzy::osc::message ("/fuzzy/proto/hit",
                               { sound, velocity, note, group, adsr ? 1 : 0, releaseMs, gateMs, synth, pan, poly }));
}

void EngineLink::cut (int sound, int group) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/cut", { sound, group }));
}

void EngineLink::getParams (int kind, int a, int b, int first, int count) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/params/get", { kind, a, b, first, count }));
}

void EngineLink::setParam (int kind, int a, int b, int index, float value) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/params/set", { kind, a, b, index, value }));
}

void EngineLink::noteOff (int sound, int note, int group) const
{
    if (const int ch = midiOutChannel (group); ch > 0)
    {
        const bool echo = noMidiSound == group * 16 + sound - 1;
        if (! echo || ! noMidiPort.isEmpty())
        {
            QVariantList args { ch, midiOutNote (group, sound, note) };
            if (echo)
                args << noMidiPort;
            send (fuzzy::osc::message ("/fuzzy/proto/midi/off", args));
        }
        // (la fin de note va aussi aux sons internes, meme si « + App sounds » vient d'etre decoche)
    }
    send (fuzzy::osc::message ("/fuzzy/proto/off", { sound, note, group }));
}

void EngineLink::offLive() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/off_live"));
}

void EngineLink::click (bool accent, int volume) const
{
    const int vel = qBound (0, (accent ? 127 : 95) * volume / 127, 127);
    if (vel > 0)   // synthe 6 = Click du moteur, groupe -1 : jamais coupe par Mute / Solo
        send (fuzzy::osc::message ("/fuzzy/proto/hit", { 1, vel, accent ? 96 : 84, -1, 0, 50, 0, 6, 64 }));
}

void EngineLink::setAllMute (bool on, bool midiToo) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/mute", { on ? 1 : 0, midiToo ? 1 : 0 }));
}

void EngineLink::panic() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/panic"));
}

void EngineLink::exportStart (int bits, const QStringList& paths, bool normalize, bool turn) const
{
    QVariantList args { bits };
    for (int k = 0; k < std::max (33, (int) paths.size()); ++k)   // mix, groupes, pistes, bus
        args << (k < paths.size() ? paths[k] : QString());
    if (normalize || turn)                           // NOR1 : apres les chemins
        args << (normalize ? 1 : 0);
    if (turn)                                        // MA2 : un tour exact de la boucle audio
        args << 1;
    send (fuzzy::osc::message ("/fuzzy/proto/export/start", args));
}

void EngineLink::exportStop() const { send (fuzzy::osc::message ("/fuzzy/proto/export/stop")); }
void EngineLink::exportCancel() const { send (fuzzy::osc::message ("/fuzzy/proto/export/cancel")); }

void EngineLink::stopNotes() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/stop_notes"));
}

void EngineLink::setSample (int group, int sound, const QString& path, int rootNote, int maxSeconds) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sample", { group, sound, path, rootNote, maxSeconds }));
}

void EngineLink::setAudioMode (int group, int sound, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sample/audio", { group, sound, on ? 1 : 0 }));
}

void EngineLink::setSoundMuted (int group, int sound, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sound/mute", { group, sound, on ? 1 : 0 }));
}

void EngineLink::setSoundVolume (int group, int sound, int permille) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sound/volume", { group, sound, permille }));
}

void EngineLink::setOut (int kind, int index, int pair) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/out", { kind, index, pair }));
}

void EngineLink::setDisk (bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/disk/set", { on ? 1 : 0, 32 }));   // a partir de 32 Mo en memoire
}

void EngineLink::convert (int id, const QString& from, const QString& to, int bits, const QString& comment) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/convert", { id, from, to, bits, comment }));
}

void EngineLink::renderSound (int id, const session::SoundEdit& e, const QString& to, const QString& comment) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sound/render", { id, e.original, to, e.normalize ? 1 : 0, (float) e.from, (float) e.to,
                                                              (float) e.fadeIn, (float) e.fadeOut, comment,
                                                              (float) (e.sameLength() ? 1.0 : e.factor()), (float) e.tune, (float) e.limit }));   // ED2
}

void EngineLink::cueClips (const QList<double>& seconds) const
{
    QVariantList args;
    for (const double s : seconds)
        args << s;
    send (fuzzy::osc::message ("/fuzzy/proto/clip/cue", args));
}

void EngineLink::loadClip (int slot, const QString& file) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/load", { slot, file }));
}

// V6w1 : les nombres OSC sont en float32 (~0,1 ms d'erreur a 20 min). On envoie en plus, a la fin du
// message, le reste de chaque temps : float + reste = le temps exact. Un ancien moteur ignore les restes.
static double rest (double seconds)
{
    return seconds - (double) (float) seconds;
}

void EngineLink::setClipSpot (int track, int index, int slot, double start, double fileIn, double keep,
                              double fadeIn, double fadeOut, double rate) const
{
    // V6e : + entree dans le fichier et duree gardee (s) ; V6f : + fondus (s). Un ancien moteur les ignore.
    if (rate == 1.0)
        return send (fuzzy::osc::message ("/fuzzy/proto/clip/spot", { track, index, slot, start, fileIn, keep, fadeIn, fadeOut,
                                                                      rest (start), rest (fileIn), rest (keep), rest (fadeIn),
                                                                      rest (fadeOut) }));
    // T2 : + tempo du projet / tempo du bloc
    send (fuzzy::osc::message ("/fuzzy/proto/clip/spot", { track, index, slot, start, fileIn, keep, fadeIn, fadeOut,
                                                           rest (start), rest (fileIn), rest (keep), rest (fadeIn),
                                                           rest (fadeOut), rate }));
}

void EngineLink::clearClipSpots (int track) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/clear", { track }));
}

// lot 3 : 0 -> 0, 64 -> 0,5 (centre exact), 127 -> 1
static double panToEngine (int pan)
{
    pan = std::clamp (pan, 0, 127);
    return pan <= 64 ? pan / 128.0 : 0.5 + (pan - 64) / 126.0;
}

void EngineLink::setClipTrack (int track, bool mute, bool solo, double volume, int pan) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/track",
                               { track, mute ? 1 : 0, solo ? 1 : 0, volume / 100.0, panToEngine (pan) }));
}

void EngineLink::setSend (int kind, int index, int bus, int level) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/bus/send", { kind, index, bus, level / 100.0 }));
}

void EngineLink::setBus (int bus, bool mute, bool solo, int volume, int pan) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/bus/mix", { bus, mute ? 1 : 0, solo ? 1 : 0, volume / 100.0, panToEngine (pan) }));
}

void EngineLink::holdClips() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/hold"));
}

void EngineLink::playClips (double fromSeconds, double within) const
{
    if (within > 0)
        return send (fuzzy::osc::message ("/fuzzy/proto/clip/play", { fromSeconds, rest (fromSeconds), within }));
    send (fuzzy::osc::message ("/fuzzy/proto/clip/play", { fromSeconds, rest (fromSeconds) }));   // V6w1 : + reste
}

void EngineLink::stopClips() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/stop"));
}

void EngineLink::setClipLoop (double from, double to) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/loop", { from, to, rest (from), rest (to) }));   // V6w1 : + restes
}

void EngineLink::setLoop (int group, int sound, bool on, float start, float end) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sample/loop", { group, sound, on ? 1 : 0, start, end }));
}

void EngineLink::setReverse (int group, int sound, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sample/reverse", { group, sound, on ? 1 : 0 }));
}

void EngineLink::requestClipWave (int slot, int first) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/clip/wave", { slot, first }));
}

void EngineLink::requestPeaks (int group, int sound) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/sample/peaks", { group, sound }));
}

void EngineLink::setOutput (const QString& output) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/audio/set", { output, QString(), 0, 0 }));
}

void EngineLink::setMidi (const QString& input, const QString& output, int clock, bool startStop, bool thru, bool noEcho) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/midi/set", { input, output, clock, startStop ? 1 : 0, thru ? 1 : 0, noEcho ? 1 : 0 }));
}

void EngineLink::editPlugin (int group, int sound) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/edit", { group, sound }));
}

void EngineLink::setKeptWindows (int count, const QStringList& except) const
{
    QVariantList args { count };
    for (const QString& name : except)
        args << name;
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/windows", args));
}

void EngineLink::liveStrip (int fx, float x, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/live/strip", { fx, x, on ? 1 : 0 }));
}

void EngineLink::liveSet (int fx, int knob, float value) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/live/set", { fx, knob, value }));
}

void EngineLink::setPlaceNames (int group, const QStringList& names) const
{
    QVariantList args { group };
    for (const QString& name : names)
        args << name;
    send (fuzzy::osc::message ("/fuzzy/proto/names", args));
}

void EngineLink::setKeysInPlugins (bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/keys", { on ? 1 : 0 }));
}

void EngineLink::askKeptWindows() const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/windows/ask", {}));
}

void EngineLink::savePlugin (int group, int sound, const QString& file) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/save", { group, sound, file }));
}

void EngineLink::setFx (int chain, int slot, const QString& file) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/set", { chain, slot, file }));
}

void EngineLink::setFxBypass (int chain, int slot, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/bypass", { chain, slot, on ? 1 : 0 }));
}

void EngineLink::setFxChainOff (int chain, bool off) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/chain", { chain, off ? 1 : 0 }));
}

void EngineLink::setFxTails (bool ringOut) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/tails", { ringOut ? 1 : 0 }));
}

void EngineLink::moveFx (int chain, int from, int to) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/move", { chain, from, to }));
}

void EngineLink::copyPlugin (int kind, int a, int b, const QString& file) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/copy", { kind, a, b, file }));
}

void EngineLink::crashTest (int kind, int a, int b) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/crash", { kind, a, b }));
}

void EngineLink::editFx (int chain, int slot) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/edit", { chain, slot }));
}

void EngineLink::saveFx (int chain, int slot, const QString& file) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/fx/save", { chain, slot, file }));
}

void EngineLink::setTransport (bool playing, double bpm) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/transport", { playing ? 1 : 0, (float) bpm }));
}

void EngineLink::playRow (double bpm, int row, const std::array<GroupBar, 16>& bars) const
{
    QVariantList args { bpm, row };
    for (const GroupBar& b : bars)
        args << (b.num << 16 | b.den << 8 | b.inBar);
    send (fuzzy::osc::message ("/fuzzy/proto/transport/row", args));
}

void EngineLink::setPluginSync (int kind, int a, int b, bool on) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/plugin/sync", { kind, a, b, on ? 1 : 0 }));
}

void EngineLink::setAudio (const QString& output, const QString& input, int rate, int buffer) const
{
    send (fuzzy::osc::message ("/fuzzy/proto/audio/set", { output, input, rate, buffer }));
}

void EngineLink::readReplies()
{
    while (replies->hasPendingDatagrams())
    {
        const QNetworkDatagram d = replies->receiveDatagram();
        QString address;
        QVariantList a;
        if (! fuzzy::osc::parse (d.data(), address, a))
            continue;
        if (address == "/fuzzy/proto/audio/state" && a.size() >= 6)
        {
            audio.device = a[0].toString();
            audio.rate = a[1].toDouble();
            audio.buffer = a[2].toInt();
            audio.latencyMs = a[3].toDouble();
            audio.xruns = a[4].toInt();
            audio.outputs = a[5].toString().split ('\n', Qt::SkipEmptyParts);
            audio.cpu = a.size() >= 10 ? a[9].toDouble() : -1;
            audio.channels = a.size() >= 11 ? a[10].toString().split ('\n', Qt::SkipEmptyParts) : QStringList();   // E3
            const auto ints = [] (const QVariant& v)
            {
                QList<int> out;
                for (const auto& part : v.toString().split (',', Qt::SkipEmptyParts))
                    out << part.toInt();
                return out;
            };
            audio.rates = a.size() > 6 ? ints (a[6]) : QList<int>();
            audio.buffers = a.size() > 7 ? ints (a[7]) : QList<int>();
            audio.inputs = a.size() > 8 ? a[8].toString().split ('\n', Qt::SkipEmptyParts) : QStringList();
            emit stateChanged();
        }
        else if (address == "/fuzzy/proto/sample/peaks" && a.size() >= 3)
        {
            QList<float> peaks;
            for (int i = 3; i < a.size(); ++i)
                peaks.append ((float) a[i].toDouble());
            emit samplePeaks (a[0].toInt(), a[1].toInt(), a[2].toDouble(), peaks);
        }
        else if (address == "/fuzzy/proto/midi/state" && a.size() >= 7)
        {
            midi.inputs = a[0].toString().split ('\n', Qt::SkipEmptyParts);
            midi.outputs = a[1].toString().split ('\n', Qt::SkipEmptyParts);
            midi.input = a[2].toString();
            midi.output = a[3].toString();
            midi.inCount = a[4].toInt();
            midi.outCount = a[5].toInt();
            midi.clockBpm = a[6].toDouble();
            emit midiStateChanged();
        }
        else if (address == "/fuzzy/proto/plugin/loaded" && a.size() >= 4)
            emit pluginLoaded (a[0].toInt(), a[1].toInt(), a[2].toString(), a[3].toString());
        else if (address == "/fuzzy/proto/plugin/copied" && a.size() >= 5)   // P3e
            emit pluginCopied (a[3].toString(), a[4].toInt() != 0);
        else if (address == "/fuzzy/proto/plugin/window" && a.size() >= 4)
            emit pluginWindow (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt() != 0);
        else if (address == "/fuzzy/proto/fx/bypass/ask" && a.size() >= 2)   // BYP1
            emit fxBypassAsked (a[0].toInt(), a[1].toInt());
        else if (address == "/fuzzy/proto/plugin/windows" && a.size() >= 3)   // W1
            emit keptWindows (a[0].toInt(), a[1].toInt(), a[2].toInt());
        else if (address == "/fuzzy/proto/plugin/crashed" && a.size() >= 4)
            emit pluginCrashed (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toString(), a.size() >= 5 && a[4].toInt() != 0);
        else if (address == "/fuzzy/proto/params" && a.size() >= 5)   // V6z
        {
            QList<PluginParam> list;
            for (int k = 5; k + 3 < a.size(); k += 4)
                list.append ({ a[k].toString(), a[k + 2].toString(), (float) a[k + 1].toDouble(), a[k + 3].toInt() });
            emit paramsReceived (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt(), a[4].toInt(), list);
        }
        else if (address == "/fuzzy/proto/param" && a.size() >= 6)
            emit paramChanged (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt(), (float) a[4].toDouble(), a[5].toString());
        else if (address == "/fuzzy/proto/key" && a.size() >= 2)   // FX1a
            emit keyRelayed (a[0].toInt(), a[1].toInt() != 0);
        else if (address == "/fuzzy/proto/params/touched" && a.size() >= 7)
            emit paramTouched (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt(), a[4].toString(), (float) a[5].toDouble(), a[6].toString());
        else if (address == "/fuzzy/proto/plugin/saved" && a.size() >= 4)
            emit pluginSaved (a[0].toInt(), a[1].toInt(), a[2].toString(), a[3].toInt() != 0);
        else if (address == "/fuzzy/proto/clip/loaded" && a.size() >= 4)
        {
            QVector<float> peaks;
            for (int i = 4; i < a.size(); ++i)
                peaks.append ((float) a[i].toDouble());
            emit clipLoaded (a[0].toInt(), a[1].toString(), a[2].toDouble(), a[3].toString(), peaks);
        }
        else if (address == "/fuzzy/proto/disk" && a.size() >= 5)   // D1
        {
            disk = { a[0].toInt(), a[1].toDouble(), a[2].toInt(), a[3].toString().split ('\n', Qt::SkipEmptyParts), {}, {} };
            for (const QString& line : a[4].toString().split ('\n', Qt::SkipEmptyParts))   // D3 : chemin, tabulation, nombre d'echantillons
            {
                disk.compressed << line.section ('\t', 0, 0);
                disk.packedSamples.insert (disk.compressed.last(), line.section ('\t', 1, 1).toDouble());
            }
            emit diskChanged();
        }
        else if (address == "/fuzzy/proto/sound/render" && a.size() >= 5)   // ED1
            emit soundRendered (a[0].toInt(), a[1].toInt(), a[2].toDouble(), a[3].toDouble(), a[4].toString());
        else if (address == "/fuzzy/proto/convert" && a.size() >= 5)   // D3
            emit converting (a[0].toInt(), a[1].toInt(), a[2].toDouble(), a[3].toDouble(), a[4].toString());
        else if (address == "/fuzzy/proto/clip/wave" && a.size() >= 5)   // S2b
            emit clipWave (a[0].toInt(), a[1].toString(), a[2].toInt(), a[3].toInt(), a[4].toByteArray());
        else if (address == "/fuzzy/proto/sound/ended" && a.size() >= 2)
            emit soundEnded (a[0].toInt(), a[1].toInt());
        else if (address == "/fuzzy/proto/fx/loaded" && a.size() >= 4)
            emit fxLoaded (a[0].toInt(), a[1].toInt(), a[2].toString(), a[3].toString());
        else if (address == "/fuzzy/proto/fx/saved" && a.size() >= 4)
            emit fxSaved (a[0].toInt(), a[1].toInt(), a[2].toString(), a[3].toInt() != 0);
        else if (address == "/fuzzy/proto/instrument" && a.size() >= 6)
            emit instrumentLoaded (a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toDouble(),
                                   a[4].toString().split ('\n', Qt::SkipEmptyParts), a[5].toString());
        else if (address == "/fuzzy/proto/midi/in" && a.size() >= 3)
            emit midiNote (a[0].toInt(), a[1].toInt(), a[2].toInt(), a.value (3).toString());
        else if (address == "/fuzzy/proto/midi/cc" && a.size() >= 3)
            emit midiCc (a[0].toInt(), a[1].toInt(), a[2].toInt());
        else if (address == "/fuzzy/proto/clock/in" && ! a.isEmpty())
            emit midiClock (a[0].toDouble());
        else if (address == "/fuzzy/proto/transport/in" && ! a.isEmpty())
            emit midiTransport (a[0].toInt() != 0);
        else if (address == "/fuzzy/proto/sample/error" && ! a.isEmpty())
            emit sampleError (a[0].toString());
        else if (address == "/fuzzy/proto/meters" && a.size() >= 17)
        {
            std::array<float, 17> peaks {};
            for (size_t i = 0; i < 17; ++i)
                peaks[i] = (float) a[(int) i].toDouble();
            emit meters (peaks);
        }
        else if (address == "/fuzzy/proto/soundmeters" && a.size() >= 256)
        {
            std::vector<float> peaks (256);
            for (int i = 0; i < 256; ++i)
                peaks[(size_t) i] = (float) a[i].toDouble();
            emit soundMeters (peaks);
        }
        else if (address == "/fuzzy/proto/multimeters" && a.size() >= 16)   // V6g : pistes du Multi
        {
            std::vector<float> peaks (16);
            for (int i = 0; i < 16; ++i)
                peaks[(size_t) i] = (float) a[i].toDouble();
            emit multiMeters (peaks);
            if (a.size() > 16)                       // AV1
                emit multiMainMeter ((float) a[16].toDouble());
        }
        else if (address == "/fuzzy/proto/busmeters" && a.size() >= 4)   // BUS1
        {
            std::vector<float> peaks (4);
            for (int i = 0; i < 4; ++i)
                peaks[(size_t) i] = (float) a[i].toDouble();
            emit busMeters (peaks);
        }
        else if (address == "/fuzzy/proto/export/ready")                 // V6j
            emit exportReady (a.value (0).toDouble());
        else if (address == "/fuzzy/proto/export/normalize" && a.size() >= 3)   // NOR1
            emit exportNormalizing (a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
        else if (address == "/fuzzy/proto/export/done" && a.size() >= 4)
        {
            QStringList files;
            for (int i = 4; i < a.size(); ++i)
                files << a[i].toString();
            emit exportDone (a[0].toInt() != 0, a[1].toDouble(), a[2].toInt(), a[3].toDouble(), files);
        }
    }
}
