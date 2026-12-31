// Fuzzy Turtle - prototype : MIDI du moteur audio (SETTINGS > MIDI de mk3_live.py).
//
// - MIDI IN  : les notes recues sont transmises a l'interface (OSC /fuzzy/proto/midi/in),
//              les controles (CC) aussi (/fuzzy/proto/midi/cc : canal, numero, valeur),
//              qui choisit le groupe et le son ; option Thru (renvoi vers la sortie).
// - MIDI OUT : notes envoyees par l'interface (/fuzzy/proto/midi/note), avec note-off
//              automatique apres une duree (gate) ou sur demande (/fuzzy/proto/midi/off).
// - Horloge  : Envoyer (24 impulsions par noire + Start/Stop) ou Recevoir (tempo mesure,
//              Start/Stop transmis a l'interface).
// - Plusieurs entrees (RC3) et plusieurs sorties (31/12) a la fois : tout part vers chaque sortie ouverte, le canal
//   MIDI fait le tri (un synthe sur le canal 2, la video sur le canal 1...).
// - Port virtuel "Fuzzy" (macOS / Linux) pour parler aux autres logiciels de l'ordinateur.
// Licence : GPLv3 (JUCE utilise sous AGPLv3).
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_osc/juce_osc.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class MidiBridge : private juce::MidiInputCallback
{
public:
    static constexpr const char* kVirtual = "Fuzzy (virtual)";
    enum ClockMode { ClockOff = 0, ClockSend = 1, ClockReceive = 2 };

    using Sink = std::function<void (const juce::OSCMessage&)>;

    explicit MidiBridge (Sink toInterface) : toUi (std::move (toInterface))
    {
        worker = std::thread ([this] { run(); });
    }

    ~MidiBridge() override
    {
        running = false;
        if (worker.joinable())
            worker.join();
        configure ({}, {}, ClockOff, false, false);
    }

    static juce::StringArray inputNames()
    {
        juce::StringArray names;
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            if (d.name != "Fuzzy") names.add (d.name);
       #if JUCE_MAC || JUCE_LINUX
        names.add (kVirtual);
       #endif
        return names;
    }

    static juce::StringArray outputNames()
    {
        juce::StringArray names;
        for (const auto& d : juce::MidiOutput::getAvailableDevices())
            if (d.name != "Fuzzy") names.add (d.name);
       #if JUCE_MAC || JUCE_LINUX
        names.add (kVirtual);
       #endif
        return names;
    }

    // A appeler depuis le fil principal (ouvre / ferme les ports). Nom vide = aucun port ;
    // inName, outName : un nom, ou plusieurs (un par ligne).
    void configure (const juce::String& inName, const juce::String& outName, int clock, bool transport, bool thru, bool noEcho = false)
    {
        clockMode = clock;
        sendTransport = transport;
        midiThru = thru;
        thruNoEcho = noEcho;
        // RC3 : plusieurs entrees a la fois (un nom par ligne) ; celles deja ouvertes ne sont pas touchees
        juce::StringArray wanted = juce::StringArray::fromLines (inName);
        wanted.removeEmptyStrings();
        wanted.removeDuplicates (false);
        for (size_t i = ins.size(); i-- > 0;)
            if (! wanted.contains (ins[i].name))
            {
                ins[i].port->stop();
                ins.erase (ins.begin() + (long) i);
            }
        for (const auto& name : wanted)
        {
            if (std::any_of (ins.begin(), ins.end(), [&] (const In& in) { return in.name == name; }))
                continue;
            std::unique_ptr<juce::MidiInput> port;
            if (name == kVirtual)
            {
               #if JUCE_MAC || JUCE_LINUX
                port = juce::MidiInput::createNewDevice ("Fuzzy", this);
               #endif
            }
            else
                for (const auto& d : juce::MidiInput::getAvailableDevices())
                    if (d.name == name) { port = juce::MidiInput::openDevice (d.identifier, this); break; }
            if (port)
            {
                port->start();
                ins.push_back ({ name, std::move (port) });
            }
        }
        // 31/12 : plusieurs sorties : celles deja ouvertes ne sont pas touchees (leurs notes continuent)
        juce::StringArray wantedOuts = juce::StringArray::fromLines (outName);
        wantedOuts.removeEmptyStrings();
        wantedOuts.removeDuplicates (false);
        std::lock_guard<std::mutex> g (outLock);
        for (size_t i = outs.size(); i-- > 0;)
            if (! wantedOuts.contains (outs[i].name))
            {
                allNotesOffLocked (outs[i]);
                outs.erase (outs.begin() + (long) i);
            }
        if (outs.empty()) pendingOffs.clear();
        for (const auto& name : wantedOuts)
        {
            if (std::any_of (outs.begin(), outs.end(), [&] (const Out& o) { return o.name == name; }))
                continue;
            std::shared_ptr<juce::MidiOutput> port;
            if (name == kVirtual)
            {
               #if JUCE_MAC || JUCE_LINUX
                port = juce::MidiOutput::createNewDevice ("Fuzzy");
               #endif
            }
            else
                for (const auto& d : juce::MidiOutput::getAvailableDevices())
                    if (d.name == name) { port = juce::MidiOutput::openDevice (d.identifier); break; }
            if (port)
                outs.push_back ({ name, port->getIdentifier(), [port] (const juce::MidiMessage& m) { port->sendMessageNow (m); } });
        }
    }

    // Pour les tests : une sortie sans appareil
    void addOutput (const juce::String& name, std::function<void (const juce::MidiMessage&)> to)
    {
        std::lock_guard<std::mutex> g (outLock);
        outs.push_back ({ name, {}, std::move (to) });
    }

    // RC3 : ferme les ports dont l'appareil n'est plus la (eteint, debranche) : l'interface les rouvre a
    // son retour. Fil principal.
    void closeMissing()
    {
        if (ins.empty() && outputName().isEmpty())
            return;
        const auto there = [] (const juce::Array<juce::MidiDeviceInfo>& list, const juce::String& id)
        {
            for (const auto& d : list)
                if (d.identifier == id) return true;
            return false;
        };
        const auto inList = juce::MidiInput::getAvailableDevices();
        for (size_t i = ins.size(); i-- > 0;)
            if (ins[i].name != kVirtual && ! there (inList, ins[i].port->getIdentifier()))
            {
                ins[i].port->stop();
                ins.erase (ins.begin() + (long) i);
            }
        std::lock_guard<std::mutex> g (outLock);
        const auto outList = juce::MidiOutput::getAvailableDevices();
        for (size_t i = outs.size(); i-- > 0;)
            if (outs[i].name != kVirtual && ! there (outList, outs[i].id))
                outs.erase (outs.begin() + (long) i);
        if (outs.empty()) pendingOffs.clear();
    }

    // Entrees ouvertes (une par ligne)
    juce::String inputName() const
    {
        juce::StringArray names;
        for (const auto& in : ins) names.add (in.name);
        return names.joinIntoString ("\n");
    }
    // Sorties ouvertes (une par ligne)
    juce::String outputName() const
    {
        std::lock_guard<std::mutex> g (outLock);
        juce::StringArray names;
        for (const auto& o : outs) names.add (o.name);
        return names.joinIntoString ("\n");
    }

    // Depuis n'importe quel fil (OSC) : note jouee vers l'exterieur. gateMs = 0 : attendre noteOff.
    // except : la sortie qui ne la recoit pas (« No echo » : l'appareil qui vient de la jouer)
    void noteOut (int channel, int note, int velocity, int gateMs, const juce::String& except = {})
    {
        channel = juce::jlimit (1, 16, channel);
        note = juce::jlimit (0, 127, note);
        std::lock_guard<std::mutex> g (outLock);
        if (outs.empty() || silent) return;
        send (juce::MidiMessage::noteOn (channel, note, (juce::uint8) juce::jlimit (1, 127, velocity)), except);
        if (gateMs > 0)
            pendingOffs.push_back ({ now() + gateMs, channel, note, except });
    }

    // Mute general (26/12) : les instruments externes se taisent ; plus de nouvelle note jusqu'a la fin, l'horloge continue
    void setSilent (bool on)
    {
        std::lock_guard<std::mutex> g (outLock);
        if (silent == on) return;
        silent = on;
        if (! on) return;
        for (const auto& o : outs)
        {
            allNotesOffLocked (o);
            for (int ch = 1; ch <= 16; ++ch)            // aussi une note tenue par la pedale
                o.to (juce::MidiMessage::allSoundOff (ch));
        }
        pendingOffs.clear();
    }

    // 31/12 : un groupe change de canal (reglage, autre morceau) : rien ne reste tenu sur l'ancien
    void quiet (int channel)
    {
        channel = juce::jlimit (1, 16, channel);
        std::lock_guard<std::mutex> g (outLock);
        for (size_t i = pendingOffs.size(); i-- > 0;)
            if (pendingOffs[i].channel == channel)
            {
                send (juce::MidiMessage::noteOff (channel, pendingOffs[i].note), pendingOffs[i].except);
                pendingOffs.erase (pendingOffs.begin() + (long) i);
            }
        send (juce::MidiMessage::allNotesOff (channel));
    }
    bool passes (const juce::MidiMessage& m) const { return ! silent || ! m.isNoteOn(); }   // outLock tenu

    void noteOff (int channel, int note, const juce::String& except = {})
    {
        std::lock_guard<std::mutex> g (outLock);
        send (juce::MidiMessage::noteOff (juce::jlimit (1, 16, channel), juce::jlimit (0, 127, note)), except);
    }

    // PLAY / STOP et tempo de l'interface (pour Envoyer l'horloge et Start / Stop)
    void setTransport (bool isPlaying, double newBpm)
    {
        bpm = juce::jlimit (20.0, 300.0, newBpm);
        const bool was = playing.exchange (isPlaying);
        if (was == isPlaying || ! sendTransport) return;
        std::lock_guard<std::mutex> g (outLock);
        send (isPlaying ? juce::MidiMessage::midiStart() : juce::MidiMessage::midiStop());
    }

    double receivedBpm() const { return clockBpm.load(); }
    std::atomic<int> inCount { 0 }, outCount { 0 };   // activite (temoins de l'onglet MIDI)

private:
    struct Off { double due; int channel, note; juce::String except; };
    struct Out { juce::String name, id; std::function<void (const juce::MidiMessage&)> to; };

    static double now() { return juce::Time::getMillisecondCounterHiRes(); }

    void send (const juce::MidiMessage& m, const juce::String& except = {})   // outLock tenu ; vers toutes les sorties
    {
        bool sent = false;
        for (const auto& o : outs)
            if (except.isEmpty() || o.name != except)
            {
                o.to (m);
                sent = true;
            }
        if (sent) outCount.fetch_add (1);               // un message compte une fois, meme parti vers deux sorties
    }

    void allNotesOffLocked (const Out& o)               // une sortie ; pendingOffs reste (les autres sorties en ont besoin)
    {
        for (const auto& p : pendingOffs)
            o.to (juce::MidiMessage::noteOff (p.channel, p.note));
        for (int ch = 1; ch <= 16; ++ch)
            o.to (juce::MidiMessage::allNotesOff (ch));
    }

    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& m) override
    {
        const juce::String name = source != nullptr ? source->getName() : juce::String();
        received (name == "Fuzzy" ? juce::String (kVirtual) : name, m);
    }

public:
    // Message recu de l'entree « from » (appele par JUCE ; public pour les tests)
    void received (const juce::String& from, const juce::MidiMessage& m)
    {
        inCount.fetch_add (1);
        if (midiThru && ! m.isMidiClock())
        {
            std::lock_guard<std::mutex> g (outLock);
            // RC3 : « No echo » : pas renvoye au port d'ou il vient (l'appareil jouerait la note deux fois)
            if (passes (m)) send (m, thruNoEcho ? from : juce::String());
        }
        std::unique_lock<std::mutex> clockGuard (clockLock);   // plusieurs entrees : peut-etre plusieurs fils
        // RC3 : deux appareils qui envoient l'horloge : on suit le premier tant qu'il parle
        const bool otherLeads = clockFrom.isNotEmpty() && clockFrom != from && now() - lastTick < 1000.0;
        if ((m.isMidiClock() || m.isMidiStart() || m.isMidiContinue() || m.isMidiStop()) && otherLeads)
            return;
        if (m.isMidiClock())
        {
            const double t = now();
            if (clockFrom != from)
            {
                clockFrom = from;
                ticks.clear();
                tickCount = 0;
            }
            lastTick = t;
            if (ticks.size() >= 25) ticks.erase (ticks.begin());
            ticks.push_back (t);
            if (++tickCount % 24 == 0 && ticks.size() == 25)
            {
                const double beatMs = ticks.back() - ticks.front();
                if (beatMs > 0)
                {
                    clockBpm = 60000.0 / beatMs;
                    juce::OSCMessage msg ("/fuzzy/proto/clock/in");
                    msg.addFloat32 ((float) clockBpm.load());
                    toUi (msg);
                }
            }
            return;
        }
        clockGuard.unlock();
        if (m.isMidiStart() || m.isMidiContinue() || m.isMidiStop())
        {
            juce::OSCMessage msg ("/fuzzy/proto/transport/in");
            msg.addInt32 (m.isMidiStop() ? 0 : 1);
            toUi (msg);
            return;
        }
        if (m.isController())                           // boutons / potentiometres (MIDI Learn de DAW Pulses)
        {
            juce::OSCMessage msg ("/fuzzy/proto/midi/cc");
            msg.addInt32 (m.getChannel());
            msg.addInt32 (m.getControllerNumber());
            msg.addInt32 (m.getControllerValue());
            toUi (msg);
            return;
        }
        if (m.isNoteOnOrOff())
        {
            juce::OSCMessage msg ("/fuzzy/proto/midi/in");
            msg.addInt32 (m.getChannel());
            msg.addInt32 (m.getNoteNumber());
            msg.addInt32 (m.isNoteOn() ? (int) m.getVelocity() : 0);
            msg.addString (from);                        // RC3 : l'appareil qui joue
            toUi (msg);
        }
    }

private:
    // Fil de travail (1 ms) : impulsions d'horloge et note-off programmes
    void run()
    {
        double nextTick = now();
        while (running)
        {
            std::this_thread::sleep_for (std::chrono::microseconds (500));
            const double t = now();
            std::lock_guard<std::mutex> g (outLock);
            if (outs.empty())
            {
                nextTick = t;
                continue;
            }
            if (clockMode == ClockSend)
            {
                const double interval = 60000.0 / (bpm.load() * 24.0);
                if (t >= nextTick)
                {
                    send (juce::MidiMessage::midiClock());
                    nextTick += interval;
                    if (t - nextTick > interval * 4) nextTick = t + interval;   // rattrapage
                }
            }
            else
                nextTick = t;
            for (size_t i = 0; i < pendingOffs.size();)
                if (pendingOffs[i].due <= t)
                {
                    send (juce::MidiMessage::noteOff (pendingOffs[i].channel, pendingOffs[i].note), pendingOffs[i].except);
                    pendingOffs.erase (pendingOffs.begin() + (long) i);
                }
                else
                    ++i;
        }
    }

    Sink toUi;
    mutable std::mutex outLock;
    struct In { juce::String name; std::unique_ptr<juce::MidiInput> port; };
    std::vector<In> ins;                                // entrees ouvertes (fil principal)
    std::vector<Out> outs;                              // sorties ouvertes (31/12 ; protegees par outLock)
    bool silent = false;                                // Mute general (protege par outLock)
    std::vector<Off> pendingOffs;
    std::atomic<int> clockMode { ClockOff };
    std::atomic<bool> sendTransport { false }, midiThru { false }, thruNoEcho { false }, playing { false }, running { true };
    std::atomic<double> bpm { 120.0 }, clockBpm { 0.0 };
    std::mutex clockLock;                               // garde les 4 suivants
    std::vector<double> ticks;
    int tickCount = 0;
    juce::String clockFrom;                             // l'appareil dont on suit l'horloge
    double lastTick = 0;
    std::thread worker;
};
