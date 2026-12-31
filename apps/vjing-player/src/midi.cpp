// Fuzzy VJing Player — voir midi.h. Licence : GPLv3.
#include "midi.h"

#include "../../../libs/third-party/rtmidi/RtMidi.h"
#if defined(__APPLE__)
#include <CoreMIDI/CoreMIDI.h>
#endif

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>

namespace midi
{
// ------------------------------------------------------------------------------------------------ les messages
std::optional<Message> parse (const QString& device, const unsigned char* b, size_t size)
{
    if (size < 2 || b[0] < 0x80 || b[0] >= 0xF0 || b[1] > 127 || (size > 2 && b[2] > 127)) return {};
    Message m;
    m.device = device;
    m.channel = (b[0] & 15) + 1;
    m.number = b[1];
    const int kind = b[0] & 0xF0;
    if (kind == 0xC0) { m.kind = Message::Program; m.value = 1; m.down = true; return m; }
    if (size < 3) return {};
    if (kind == 0x90 || kind == 0x80) { m.down = kind == 0x90 && b[2] > 0; m.value = m.down ? b[2] / 127.0 : 0; return m; }
    if (kind == 0xB0 && b[1] < 120) { m.kind = Message::Control; m.value = b[2] / 127.0; return m; }      // 120 et plus : ordres generaux, pas des boutons
    if (kind == 0xE0) { m.kind = Message::Bend; m.number = 0; m.value = (b[1] | b[2] << 7) / 16383.0; return m; }
    return {};
}
QString Message::key() const { return QString ("%1|%2|%3|%4").arg (device).arg ("NCBP"[kind]).arg (channel).arg (number); }
QString nameOfNote (int n)
{
    static const char* const names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[n % 12] + QString::number (n / 12 - 2);
}
QString nameOfKey (const QString& key)
{
    const QString kind = key.section ('|', -3, -3), channel = key.section ('|', -2, -2);
    const int n = key.section ('|', -1).toInt();
    const QString what = kind == "N" ? Input::tr ("key %1 (%2)").arg (nameOfNote (n)).arg (n) : kind == "C" ? Input::tr ("control %1").arg (n) : kind == "B" ? Input::tr ("pitch bend") : Input::tr ("program %1").arg (n + 1);
    return key.section ('|', 0, -4) + ", " + what + (channel == "1" ? QString() : Input::tr (", channel %1").arg (channel));
}

// ------------------------------------------------------------------------------------------------ les appareils
Input::Input (QObject* parent) : QObject (parent) { chosen = QSettings().value ("midi/devices").toStringList(); wanted = chosen; }
Input::~Input()
{
    { const std::lock_guard g (lock); quit = true; }
    wake.notify_all();
    if (thread.joinable()) thread.join();
}
void Input::start() { if (! thread.joinable()) thread = std::thread ([this] { run(); }); }
QStringList Input::present() const { const std::lock_guard g (lock); return names; }
void Input::setListened (const QStringList& l)
{
    chosen = l;
    QSettings().setValue ("midi/devices", l);
    { const std::lock_guard g (lock); wanted = l; asked = true; }
    wake.notify_all();
    emit devicesChanged();
}
void Input::run()
{
    // Tout RtMidi vit dans ce fil : sur Mac, c'est a lui que le systeme annonce les branchements
    struct Port { Input* owner; QString name, identity; std::unique_ptr<RtMidiIn> in; };
    const auto heard = [] (double, std::vector<unsigned char>* bytes, void* p)
    {
        const auto* port = static_cast<Port*> (p);
        if (const int status = bytes->empty() ? 0 : bytes->front(); status == 0xF8 || status == 0xFA || status == 0xFB || status == 0xFC || (status == 0xF2 && bytes->size() > 2))
        {
            if (port->owner->onClock) port->owner->onClock (port->name, status, status == 0xF2 ? (*bytes)[1] | (*bytes)[2] << 7 : 0);
            return;
        }
        if (const auto m = parse (port->name, bytes->data(), bytes->size()))
            QMetaObject::invokeMethod (port->owner, [owner = port->owner, m = *m] { emit owner->received (m); }, Qt::QueuedConnection);
    };
    const auto quiet = [] (RtMidiError::Type, const std::string&, void*) {};
    std::unique_ptr<RtMidiIn> scan;
    try { scan = std::make_unique<RtMidiIn> (RtMidi::UNSPECIFIED, "Fuzzy VJing Player"); scan->setErrorCallback (quiet); }
    catch (const RtMidiError&) { return; }            // pas de MIDI sur cet ordinateur : tout le reste marche
    std::map<QString, std::unique_ptr<Port>> open;
    for (;;)
    {
        QStringList now;
        std::vector<QString> byNumber;
        QHash<QString, QString> identities;           // DAW Pulses relance refait son port « Fuzzy » : meme nom, mais l'ancienne liaison est muette
        for (unsigned i = 0, n = scan->getPortCount(); i < n; ++i)
        {
            QString name = QString::fromStdString (scan->getPortName (i));
#if defined(__APPLE__)
            const QString identity = QString::number (MIDIGetSource (i));
#else
            const QString identity = name;            // avec son numero
            static const QRegularExpression number (" \\d+:\\d+$");                    // Linux ajoute un numero qui change a chaque branchement
            name.remove (number);
#endif
            name = name.trimmed().replace ('|', '/');
            const QString plain = name;
            for (int k = 2; now.contains (name); ++k) name = plain + QString (" (%1)").arg (k);            // deux appareils du meme nom
            if (! name.isEmpty()) { now << name; identities[name] = identity; }
            byNumber.push_back (name);
        }
        QStringList want;
        bool changed = false;
        {
            const std::lock_guard g (lock);
            want = wanted;
            changed = names != now;
            names = now;
        }
        for (auto it = open.begin(); it != open.end(); )
        {
            if (now.contains (it->first) && want.contains (it->first) && identities[it->first] == it->second->identity) { ++it; continue; }
            const QString gone = it->first;
            it = open.erase (it);
            QMetaObject::invokeMethod (this, [this, gone] { emit lost (gone); }, Qt::QueuedConnection);
        }
        for (unsigned i = 0; i < byNumber.size(); ++i)
        {
            const QString& name = byNumber[i];
            if (name.isEmpty() || ! want.contains (name) || open.count (name) > 0) continue;
            try
            {
                auto p = std::make_unique<Port>();
                p->owner = this;
                p->name = name;
                p->identity = identities[name];
                p->in = std::make_unique<RtMidiIn> (RtMidi::UNSPECIFIED, "Fuzzy VJing Player");
                p->in->setErrorCallback (quiet);
                p->in->setCallback (heard, p.get());
                p->in->ignoreTypes (true, false, true);                                // pas de SysEx ; l'horloge, oui
                p->in->openPort (i, "Video controls");
                if (p->in->isPortOpen()) open[name] = std::move (p);
            }
            catch (const RtMidiError&) {}             // pris par un autre logiciel : nouvel essai dans une seconde
        }
        if (changed) QMetaObject::invokeMethod (this, [this] { emit devicesChanged(); }, Qt::QueuedConnection);
        std::unique_lock g (lock);
        wake.wait_for (g, std::chrono::seconds (1), [this] { return quit || asked; });
        asked = false;
        if (quit) return;
    }
}

// ------------------------------------------------------------------------------------------------ qui commande quoi
QString Map::commandOf (const Message& m) const
{
    if (const auto it = learned.find (m.key()); it != learned.end()) return *it;
    if (group && isPulses (m.device))
    {
        if (m.kind != Message::Note || (groupChannel > 0 && m.channel != groupChannel)) return {};
        for (int pad = 1; pad <= 16; ++pad) if (noteOfPad (pad) == m.number) return QString ("clip%1").arg (pad);
        return {};
    }
    if (notes && m.kind == Message::Note && m.number >= first && m.number < first + 16) return QString ("clip%1").arg (m.number - first + 1);
    return {};
}
int Map::noteOfPad (int pad)                          // les memes que drumfile::noteOf, apps/daw-pulses/src/drum_file.cpp
{
    static constexpr int all[16] { 36, 38, 42, 46, 39, 37, 41, 45, 48, 49, 51, 56, 54, 63, 64, 62 };
    return pad >= 1 && pad <= 16 ? all[pad - 1] : -1;
}
void Map::learn (const Message& m, const QString& command)
{
    for (auto it = learned.begin(); it != learned.end(); ) if (*it == command && it.key().section ('|', 0, -4) == m.device) it = learned.erase (it); else ++it;
    learned[m.key()] = command;
    states.remove (m.key());
}
void Map::forgetClips (const QString& device)
{
    for (auto it = learned.begin(); it != learned.end(); ) if (it->startsWith ("clip") && it.key().section ('|', 0, -4) == device) it = learned.erase (it); else ++it;
}
QString Map::keyOf (const QString& command) const
{
    QStringList l;
    for (auto it = learned.begin(); it != learned.end(); ++it) if (*it == command) l << it.key();
    l.sort();
    return l.isEmpty() ? QString() : l.front();
}
int Map::edge (const Message& m)
{
    if (m.kind == Message::Program) return 1;
    State& s = states[m.key()];
    const bool on = m.isKnob() ? m.value >= 0.5 : m.down;
    if (on == s.down && ! (on && m.kind == Message::Note)) return 0;                    // une touche rejouee compte toujours : le relachement a pu se perdre
    s.down = on;
    return on ? 1 : -1;
}
void Map::unplugged (const QString& device)
{
    for (auto it = states.begin(); it != states.end(); ) if (it.key().section ('|', 0, -4) == device) it = states.erase (it); else ++it;
}
bool Map::take (const Message& m, double now)
{
    State& s = states[m.key()];
    if (s.caught && std::abs (now - s.sent) > 0.03) s.caught = false;                  // la souris a change la valeur entre-temps
    if (! s.caught && (std::abs (m.value - now) < 0.025 || (s.last >= 0 && (s.last - now) * (m.value - now) <= 0))) s.caught = true;
    s.last = m.value;
    if (s.caught) s.sent = m.value;
    return s.caught;
}
void Map::load()
{
    const QSettings q;
    notes = q.value ("midi/notes", true).toBool();
    first = std::clamp (q.value ("midi/firstNote", 36).toInt(), 0, 112);
    group = q.value ("midi/group", true).toBool();
    groupChannel = std::clamp (q.value ("midi/groupChannel", 0).toInt(), 0, 16);
    clear();
    const QJsonObject o = QJsonDocument::fromJson (q.value ("midi/learned").toByteArray()).object();
    for (auto it = o.begin(); it != o.end(); ++it) if (it.key().count ('|') >= 3 && ! it->toString().isEmpty()) learned[it.key()] = it->toString();
}
void Map::save() const
{
    QSettings q;
    q.setValue ("midi/notes", notes);
    q.setValue ("midi/firstNote", first);
    q.setValue ("midi/group", group);
    q.setValue ("midi/groupChannel", groupChannel);
    QJsonObject o;
    for (auto it = learned.begin(); it != learned.end(); ++it) o[it.key()] = *it;
    q.setValue ("midi/learned", QJsonDocument (o).toJson (QJsonDocument::Compact));
}
}
