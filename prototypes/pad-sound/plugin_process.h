// Fuzzy Turtle - P3b, P3c (23/12) : l'assistant d'un plugin (instrument ou effet) : fuzzy_pad_sound --plugin-process memoire son.fzplugin
//
// Lance par le moteur (remote_plugin.h). Il ouvre UN plugin avec le meme code que le moteur (PluginRack, emplacement 0),
// calcule un bloc chaque fois que le moteur le demande, et repond aux commandes (fenetre, parametres, reglages, frequence).
// Le moteur disparait, ou n'en veut plus : la prise se ferme et il s'arrete aussitot, sans fermer le plugin.
#pragma once
#include "plugin_host.h"
#include "process_bench.h"                           // startAudioThread
#include <functional>

class PluginProcess
{
public:
    // Ne revient pas. prepare : (tests) ajoute un format de faux plugin
    [[noreturn]] static void run (const juce::String& memory, const juce::File& file, const std::function<void (PluginRack&)>& prepare = {})
    {
        auto* self = new PluginProcess;              // jamais detruit : sortie immediate
        self->go (memory, file, prepare);
    }

private:
    [[noreturn]] void go (const juce::String& memory, const juce::File& file, const std::function<void (PluginRack&)>& prepare)
    {
        if (! region.open (memory.toStdString()))
            std::_Exit (3);
        fcntl (3, F_SETFD, FD_CLOEXEC);              // un programme lance par le plugin ne garde pas la prise
        channel.set (3);
        if (prepare)
            prepare (rack);
        reader.owner = this;
        reader.startThread();                        // des maintenant : le moteur peut disparaitre pendant l'ouverture
        auto& s = *region.data;
        juce::String name;
        const auto error = rack.load (0, file, s.rate.load(), 4096, name);
        if (error.isEmpty())
        {
            rack.get (0)->plugin->setPlayHead (&head);
            startAudio();
        }
        juce::MemoryOutputStream body;
        body.writeString (error);
        body.writeInt (rack.paramCount (0));
        send (fzproc::Loaded, 0, body);
        s.memory.store (fzproc::ownMemory());
        double next = 0;
        while (true)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // fenetre du plugin, et handle() ci-dessous
            for (int slot = 0, index = 0; rack.takeTouched (slot, index);)
            {
                juce::MemoryOutputStream touched;
                touched.writeInt (index);
                send (fzproc::Touched, 0, touched);
            }
            rack.keys.others = s.relayKeys.load();   // FX1a : ses touches vont droit a l'appli, sans passer par le moteur
            rack.tickKeys();
            s.editorOpen.store (rack.editorIsOpen (0));   // P3d
            s.editorKept.store (rack.editorIsKept (0));   // W1
            if (const double now = fzproc::nowMs(); now >= next)
            {
                next = now + 1000;
                s.memory.store (fzproc::ownMemory());
            }
        }
    }

    // --- les commandes, dans l'ordre, sur le fil principal
    void handle (const fzproc::Packet& p)
    {
        juce::MemoryInputStream in (p.data, false);
        switch (p.type)
        {
            case fzproc::Save:
            {
                juce::MemoryBlock state;
                if (auto* s = rack.get (0))
                    s->plugin->getStateInformation (state);
                const juce::ScopedLock l (sending);
                channel.send (fzproc::Save, p.id, state.getData(), state.getSize(), 20000);
                break;
            }
            case fzproc::Edit:
            {
                const auto title = in.readString();
                rack.keepWindows = in.readBool() ? 1 : 0;      // W1 : le moteur decide (nombre, exceptions) et detruit par CloseEdit
                rack.openEditor (0, title);
                break;
            }
            case fzproc::CloseEdit: rack.closeEditor (0); break;
            case fzproc::SetParam:
            case fzproc::Param:
            {
                const int index = in.readInt();
                const float value = in.readFloat();
                PluginRack::ParamInfo info;
                const bool found = (p.type == fzproc::Param || rack.setParam (0, index, value)) && rack.paramInfo (0, index, info);
                juce::MemoryOutputStream body;
                body.writeBool (found);
                body.writeString (info.name);
                body.writeFloat (info.value);
                body.writeString (info.text);
                body.writeInt (info.steps);
                body.writeInt (rack.paramCount (0));
                send (p.type, p.id, body);
                break;
            }
            case fzproc::Prepare:
                audio.stopThread (2000);
                rack.reprepare (in.readDouble(), 4096);
                startAudio();
                send (fzproc::Prepare, p.id, {});
                break;
            default: break;
        }
    }
    void send (std::uint32_t type, std::uint32_t id, const juce::MemoryOutputStream& body)
    {
        const juce::ScopedLock l (sending);
        channel.send (type, id, body);
    }

    struct Reader : juce::Thread
    {
        Reader() : juce::Thread ("Fuzzy plugin commands") {}
        void run() override
        {
            while (true)
            {
                fzproc::Packet p;
                if (owner->channel.receive (p, 60000))
                    juce::MessageManager::callAsync ([o = owner, p] { o->handle (p); });
                else if (! owner->channel.open())
                    std::_Exit (0);                  // le moteur a disparu, ou n'en veut plus
            }
        }
        PluginProcess* owner = nullptr;
    };

    // --- le son
    struct Head : juce::AudioPlayHead                // la position envoyee par le moteur (rien si Sync est eteint)
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            const juce::SpinLock::ScopedLockType l (lock);
            return now;
        }
        mutable juce::SpinLock lock;
        juce::Optional<PositionInfo> now;
    };

    struct Audio : juce::Thread
    {
        explicit Audio (PluginProcess& p) : juce::Thread ("Fuzzy plugin audio"), owner (p) { midi.ensureSize (8192); }
        void run() override
        {
            auto& s = *owner.region.data;
            const juce::ScopedNoDenormals noDenormals;
            while (! threadShouldExit())
            {
                const auto done = s.reply.load (std::memory_order_relaxed);
                if (! fzproc::waitChange (s.request, done, 100))
                    continue;
                const int n = (int) std::min (s.frames, (std::uint32_t) fzproc::kMaxFrames);
                {
                    const juce::SpinLock::ScopedLockType l (owner.head.lock);
                    if (s.hasPosition)
                    {
                        fzproc::Position p;
                        std::memcpy (&p, s.position, sizeof (p));
                        owner.head.now = p;
                    }
                    else
                        owner.head.now = juce::nullopt;
                }
                midi.clear();
                if (s.lost.exchange (0) != 0)
                    for (const auto& m : { juce::MidiMessage::controllerEvent (1, 64, 0), juce::MidiMessage::allNotesOff (1), juce::MidiMessage::allSoundOff (1) })
                        midi.addEvent (m, 0);
                for (auto r = s.read.load (std::memory_order_relaxed); r != s.written.load (std::memory_order_acquire); ++r)
                {
                    const auto& e = s.midi[r % (std::uint32_t) fzproc::kMidiRing];
                    midi.addEvent (e.bytes, e.size, juce::jlimit (0, std::max (0, n - 1), (int) e.at));
                    s.read.store (r + 1, std::memory_order_release);
                }
                const PluginRack::Block block (owner.rack);
                if (auto* slot = owner.rack.get (0))
                {
                    const int len = std::min (n, slot->buffer.getNumSamples()), channels = slot->buffer.getNumChannels();
                    slot->buffer.clear (0, len);
                    if (s.effect)                    // P3c : le son a traiter
                        for (int c = 0; c < std::min (2, channels); ++c)
                            slot->buffer.copyFrom (c, 0, s.audio[c], len);
                    juce::AudioBuffer<float> view (slot->buffer.getArrayOfWritePointers(), channels, len);
                    slot->plugin->processBlock (view, midi);
                    // les sorties 1 et 2 (le moteur n'utilise qu'elles) ; un effet mono sort a gauche et a droite
                    const bool mono = channels < 2 || (s.effect && slot->plugin->getTotalNumOutputChannels() < 2);
                    for (int c = 0; c < 2; ++c)
                    {
                        const float* from = slot->buffer.getReadPointer (mono ? 0 : c);
                        std::copy (from, from + len, s.audio[c]);
                        std::fill (s.audio[c] + len, s.audio[c] + n, 0.0f);
                    }
                }
                else if (! s.effect)                 // (un effet : le son ressort tel quel)
                    for (auto& c : s.audio)
                        std::fill (c, c + n, 0.0f);
                s.reply.store (done + 1, std::memory_order_release);
                fzproc::wake (s.reply);
            }
        }
        PluginProcess& owner;
        juce::MidiBuffer midi;
    };
    void startAudio() { startAudioThread (audio, (int) region.data->blockFrames.load(), region.data->rate.load()); }

    fzproc::RegionOf<fzproc::PluginShared> region;
    fzproc::Channel channel;
    juce::CriticalSection sending;
    PluginRack rack;
    Head head;
    Reader reader;
    Audio audio { *this };
};
