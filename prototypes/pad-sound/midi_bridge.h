// Fuzzy Turtle - prototype : MIDI du moteur audio (SETTINGS > MIDI de mk3_live.py).
//
// - MIDI IN  : les notes recues sont transmises a l'interface (OSC /fuzzy/proto/midi/in),
//              les controles (CC) aussi (/fuzzy/proto/midi/cc : canal, numero, valeur),
//              qui choisit le groupe et le son ; option Thru (renvoi vers la sortie).
// - MIDI OUT : notes envoyees par l'interface (/fuzzy/proto/midi/note), avec note-off
//              automatique apres une duree (gate) ou sur demande (/fuzzy/proto/midi/off).
// - Horloge  : Envoyer (24 impulsions par noire + Start/Stop) ou Recevoir (tempo mesure,
//              Start/Stop transmis a l'interface).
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
    // inName : un nom, ou plusieurs (un par ligne).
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
        if (outName != currentOut)
        {
            std::lock_guard<std::mutex> g (outLock);
            allNotesOffLocked();
            output.reset();
            currentOut = {};
            if (outName == kVirtual)
            {
               #if JUCE_MAC || JUCE_LINUX
                output = juce::MidiOutput::createNewDevice ("Fuzzy");
               #endif
            }
            else if (outName.isNotEmpty())
                for (const auto& d : juce::MidiOutput::getAvailableDevices())
                    if (d.name == outName) { output = juce::MidiOutput::openDevice (d.identifier); break; }
            if (output) currentOut = outName;
        }
    }

    // RC3 : ferme les ports dont l'appareil n'est plus la (eteint, debranche) : l'interface les rouvre a
    // son retour. Fil principal.
    void closeMissing()
    {
        if (ins.empty() && currentOut.isEmpty())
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
        if (output && currentOut != kVirtual && ! there (juce::MidiOutput::getAvailableDevices(), output->getIdentifier()))
        {
            pendingOffs.clear();
            output.reset();
            currentOut = {};
        }
    }

    // Entrees ouvertes (une par ligne)
    juce::String inputName() const
    {
        juce::StringArray names;
        for (const auto& in : ins) names.add (in.name);
        return names.joinIntoString ("\n");
    }
    juce::String outputName() const { return currentOut; }

    // Depuis n'importe quel fil (OSC) : note jouee vers l'exterieur. gateMs = 0 : attendre noteOff.
    void noteOut (int channel, int note, int velocity, int gateMs)
    {
        channel = juce::jlimit (1, 16, channel);
        note = juce::jlimit (0, 127, note);
        std::lock_guard<std::mutex> g (outLock);
        if (! output || silent) return;
        send (juce::MidiMessage::noteOn (channel, note, (juce::uint8) juce::jlimit (1, 127, velocity)));
        if (gateMs > 0)
            pendingOffs.push_back ({ now() + gateMs, channel, note });
    }

    // Mute general (26/12) : les instruments externes se taisent ; plus de nouvelle note jusqu'a la fin, l'horloge continue
    void setSilent (bool on)
    {
        std::lock_guard<std::mutex> g (outLock);
        if (silent == on) return;
        silent = on;
        if (! on || ! output) return;
        allNotesOffLocked();
        for (int ch = 1; ch <= 16; ++ch)                // aussi une note tenue par la pedale
            output->sendMessageNow (juce::MidiMessage::allSoundOff (ch));
    }
    bool passes (const juce::MidiMessage& m) const { return ! silent || ! m.isNoteOn(); }   // outLock tenu

    void noteOff (int channel, int note)
    {
        std::lock_guard<std::mutex> g (outLock);
        if (output) send (juce::MidiMessage::noteOff (juce::jlimit (1, 16, channel), juce::jlimit (0, 127, note)));
    }

    // PLAY / STOP et tempo de l'interface (pour Envoyer l'horloge et Start / Stop)
    void setTransport (bool isPlaying, double newBpm)
    {
        bpm = juce::jlimit (20.0, 300.0, newBpm);
        const bool was = playing.exchange (isPlaying);
        if (was == isPlaying || ! sendTransport) return;
        std::lock_guard<std::mutex> g (outLock);
        if (output) send (isPlaying ? juce::MidiMessage::midiStart() : juce::MidiMessage::midiStop());
    }

    double receivedBpm() const { return clockBpm.load(); }
    std::atomic<int> inCount { 0 }, outCount { 0 };   // activite (temoins de l'onglet MIDI)

private:
    struct Off { double due; int channel, note; };

    static double now() { return juce::Time::getMillisecondCounterHiRes(); }

    void send (const juce::MidiMessage& m)              // outLock tenu
    {
        output->sendMessageNow (m);
        outCount.fetch_add (1);
    }

    void allNotesOffLocked()
    {
        if (! output) return;
        for (const auto& o : pendingOffs)
            output->sendMessageNow (juce::MidiMessage::noteOff (o.channel, o.note));
        pendingOffs.clear();
        for (int ch = 1; ch <= 16; ++ch)
            output->sendMessageNow (juce::MidiMessage::allNotesOff (ch));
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
            if (output && passes (m) && ! (thruNoEcho && from == currentOut)) send (m);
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
            if (! output)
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
                    send (juce::MidiMessage::noteOff (pendingOffs[i].channel, pendingOffs[i].note));
                    pendingOffs.erase (pendingOffs.begin() + (long) i);
                }
                else
                    ++i;
        }
    }

    Sink toUi;
    std::mutex outLock;
    struct In { juce::String name; std::unique_ptr<juce::MidiInput> port; };
    std::vector<In> ins;                                // entrees ouvertes (fil principal)
    std::unique_ptr<juce::MidiOutput> output;
    juce::String currentOut;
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
