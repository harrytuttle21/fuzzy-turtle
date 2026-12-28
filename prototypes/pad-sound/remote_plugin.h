// Fuzzy Turtle - P3b, P3c (23/12) : un plugin (instrument ou effet) dans son propre processus, vu du moteur.
//
// RemotePlugin se presente comme un plugin ordinaire (juce::AudioPluginInstance) : PluginRack et le reste du moteur ne
// font presque pas la difference. Derriere, le vrai plugin tourne dans l'assistant (plugin_process.h, --plugin-process).
//   - Son (fil audio) : memoire partagee. begin() envoie notes et position, finish() prend le resultat. Entre les deux, le
//     moteur lance les autres : les instruments calculent en meme temps. En retard : silence pour lui seul, ses notes l'attendent.
//     Un effet recoit le son dans la meme memoire ; en retard ou plante (choix 1a), le son passe sans lui, en fondu.
//   - Commandes (fil principal) : une prise. Fenetre, parametres, reglages, frequence. Une reponse trop longue ne bloque
//     pas le moteur : apres un premier retard, on n'attend plus ce plugin jusqu'a ce qu'il donne des nouvelles.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "process_link.h"
#include <cmath>
#include <deque>
#include <type_traits>

namespace fzproc
{
constexpr int kMidiRing = 2048;                      // notes en attente (puissance de 2)
struct MidiEvent { std::uint8_t bytes[3] {}; std::uint8_t size = 0; std::int32_t at = 0; };
using Position = juce::AudioPlayHead::PositionInfo;
static_assert (std::is_trivially_copyable_v<Position>);   // copie telle quelle : les deux cotes sont le meme programme

struct PluginShared
{
    std::uint32_t magic = kMagic;
    alignas (64) Word request { 0 };
    alignas (64) Word reply { 0 };
    alignas (64) Word written { 0 };                 // notes posees par le moteur
    alignas (64) Word read { 0 };                    // notes prises par l'assistant
    Word lost { 0 };                                 // file pleine : l'assistant arrete toutes les notes
    std::uint32_t frames = 0;                        // (ecrits avant `request`, lus apres)
    bool hasPosition = false;
    bool effect = false;                             // P3c : `audio` contient d'abord le son a traiter
    alignas (Position) unsigned char position[sizeof (Position)] {};
    std::atomic<double> rate { 48000 };
    std::atomic<std::uint32_t> blockFrames { 128 };  // taille des blocs de la carte son (priorite du fil audio)
    std::atomic<std::int64_t> memory { 0 };
    std::atomic<bool> editorOpen { false };          // P3d : sa fenetre est ouverte (dit par l'assistant)
    std::atomic<bool> editorKept { false };          // W1 : cachee, prete a revenir
    std::atomic<bool> relayKeys { false };           // FX1a : sa fenetre renvoie les touches a l'appli (dit par le moteur)
    MidiEvent midi[kMidiRing] {};
    float audio[2][kMaxFrames] {};
};

enum Command : std::uint32_t
{
    Loaded = 1,      // -> moteur : erreur ("" = ouvert), nombre de parametres
    Save,            // -> plugin ; reponse : ses reglages
    Edit,            // -> plugin : titre, garder (W1 : la croix la cache) ; ouvre sa fenetre
    CloseEdit,       // -> plugin : detruit sa fenetre
    Param,           // -> plugin : numero ; reponse : trouve, nom, valeur, texte, crans, nombre de parametres
    SetParam,        // -> plugin : numero, valeur ; meme reponse
    Touched,         // -> moteur : numero du parametre touche dans la fenetre
    Prepare          // -> plugin : frequence ; reponse vide quand c'est fait
};
} // namespace fzproc

class RemotePlugin : public juce::AudioPluginInstance
{
public:
    explicit RemotePlugin (const juce::PluginDescription& d, bool isEffect = false)
        : juce::AudioPluginInstance (isEffect ? BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())
                                              : BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo())), effect (isEffect), what (d) {}
    const bool effect;
    ~RemotePlugin() override
    {
        channel.close();                             // il s'arrete des que la prise se ferme
        process.finish();
        if (! memoryName.empty())
            shm_unlink (memoryName.c_str());
    }

    // --- fil principal --------------------------------------------------------------------
    int paramMs = 250, saveMs = 20000, prepareMs = 20000, openMs = 120000;

    // P3d : un plugin dont le son ne repond plus pendant ce temps est arrete, comme s'il avait plante (choix 1a : 5 s).
    // Sa fenetre est ouverte : 30 s, car certains font attendre le son pendant qu'ils chargent un gros preset.
    double hangMs = 5000, hangOpenMs = 30000;

    // Lance l'assistant et attend qu'il ait ouvert le plugin avec ses reglages. "" ou l'erreur
    juce::String open (const juce::String& program, const juce::File& file, double sampleRate, int blockFrames)
    {
        auto error = start (program, file, sampleRate, blockFrames);
        while (error.isEmpty() && ! opened (error, 20)) {}
        return error;
    }

    // P3d : la meme chose sans attendre : start(), puis opened() de temps en temps jusqu'a « vrai » (error : "" = ouvert)
    juce::String start (const juce::String& program, const juce::File& file, double sampleRate, int blockFrames)
    {
        int mine = -1, other = -1;
        memoryName = fzproc::newName();
        if (! region.create (memoryName) || ! fzproc::Channel::pair (mine, other))
            return "the separate process could not be prepared";
        channel.set (mine);
        region.data->rate.store (sampleRate);
        region.data->blockFrames.store ((std::uint32_t) std::max (16, blockFrames));
        region.data->effect = effect;
        rate = sampleRate;
        const bool started = process.spawn ({ program.toStdString(), "--plugin-process", memoryName, file.getFullPathName().toStdString() }, other);
        ::close (other);
        if (! started)
            return "the separate process could not start";
        startedAt = fzproc::nowMs();
        return {};
    }
    bool opened (juce::String& error, int ms = 0)
    {
        fzproc::Packet p;
        if (! wait (fzproc::Loaded, 0, p, ms))
        {
            if (! channel.open())
                error = "crashed while opening";
            else if (fzproc::nowMs() - startedAt > openMs)
                error = "no answer while opening";
            return error.isNotEmpty();
        }
        juce::MemoryInputStream in (p.data, false);
        error = in.readString();
        params = in.readInt();
        if (error.isEmpty())
        {
            memoryName.clear();                      // (l'assistant a deja efface le nom)
            ready.store (true);
        }
        return true;
    }

    // A chaque tour de la boucle principale : nouvelles de l'assistant. Vrai une seule fois : il vient de disparaitre
    bool justCrashed()
    {
        fzproc::Packet p;
        while (channel.open() && channel.receive (p, 0))
            keep (p);
        if (ready.load() && hanging())
        {
            stopped = true;
            process.finish (0);                      // arrete net
            channel.close();
        }
        if (channel.open() || ! ready.exchange (false))
            return false;
        process.finish (50);
        return true;
    }
    bool stoppedAnswering() const { return stopped; }   // (apres justCrashed) il etait bloque, pas plante
    void crashNow() { if (process.pid > 0) kill (process.pid, SIGKILL); }   // bouton Crash Test
    bool running() const { return ready.load(); }
    pid_t pid() const { return process.pid; }
    std::int64_t memoryUsed() const { return ready.load() ? region.data->memory.load() : 0; }

    void showEditor (const juce::String& title, bool keep = false)
    {
        juce::MemoryOutputStream body;
        body.writeString (title);
        body.writeBool (keep);
        channel.send (fzproc::Edit, 0, body);
    }
    void relayKeys (bool on) { if (region.data != nullptr) region.data->relayKeys.store (on); }   // FX1a
    void hideEditor() { channel.send (fzproc::CloseEdit); }

    struct ParamInfo { juce::String name, text; float value = 0; int steps = 0; };
    int paramCount() const { return ready.load() ? params : -1; }
    bool paramInfo (int index, ParamInfo& out) { return askParam (fzproc::Param, index, 0, out); }
    bool setParam (int index, float value)
    {
        ParamInfo ignored;
        return askParam (fzproc::SetParam, index, value, ignored);
    }
    bool takeTouched (int& index)
    {
        if (touched < 0)
            return false;
        index = std::exchange (touched, -1);
        return true;
    }

    // Ses reglages, demandes a l'assistant. Il ne repond pas : faux. Il a plante : les derniers connus
    bool fetchState (juce::MemoryBlock& out)
    {
        if (ready.load())
        {
            fzproc::Packet p;
            if (! ask (fzproc::Save, {}, p, saveMs))
                if (channel.open())
                    return false;
            if (p.type == fzproc::Save)
                lastState = p.data;
        }
        out = lastState;
        return true;
    }
    // P3e : la meme chose sans attendre (copie automatique) : copySoon(), puis takeCopy() a chaque tour. La reponse arrive
    // par justCrashed() ou pendant une autre question ; les reglages sont alors dans lastSettings()
    bool copySoon()
    {
        if (! ready.load() || copyId != 0 || ! channel.send (fzproc::Save, ++lastId))
            return false;
        copyId = lastId;
        copyAt = fzproc::nowMs();
        return true;
    }
    bool takeCopy (bool& ok)
    {
        ok = std::exchange (copied, false);
        if (! ok && (copyId == 0 || (ready.load() && fzproc::nowMs() - copyAt < saveMs)))
            return false;
        copyId = 0;
        return true;
    }
    const juce::MemoryBlock& lastSettings() const { return lastState; }
    bool windowOpen() const { return ready.load() && region.data->editorOpen.load(); }
    bool windowKept() const { return ready.load() && region.data->editorKept.load(); }   // W1
    void rememberState (const juce::MemoryBlock& state) { lastState = state; }   // ceux du fichier ouvert

    void prepareToPlay (double sampleRate, int) override
    {
        if (sampleRate == rate || ! ready.load())
            return;
        rate = sampleRate;
        region.data->rate.store (sampleRate);
        juce::MemoryOutputStream body;
        body.writeDouble (sampleRate);
        fzproc::Packet p;
        ask (fzproc::Prepare, body, p, prepareMs);
    }
    void releaseResources() override {}
    void getStateInformation (juce::MemoryBlock& out) override { fetchState (out); }
    void setStateInformation (const void*, int) override {}   // l'assistant les a lus dans le fichier

    // --- fil audio ------------------------------------------------------------------------
    // Envoie les notes, la position (effet : et le son), et demande `n` echantillons. finish() ou finishFx() doit suivre
    void begin (const juce::MidiBuffer& notes, int n, const float* left = nullptr, const float* right = nullptr)
    {
        asked = false;
        if (! ready.load (std::memory_order_acquire))
            return;
        auto& s = *region.data;
        for (const auto m : notes)
        {
            const auto w = s.written.load (std::memory_order_relaxed);
            if (m.numBytes > 3)
                continue;
            if (w - s.read.load (std::memory_order_acquire) >= (std::uint32_t) fzproc::kMidiRing)
            {
                s.lost.store (1);                    // il ne suit plus du tout : a son reveil, toutes ses notes s'arretent
                continue;
            }
            auto& e = s.midi[w % (std::uint32_t) fzproc::kMidiRing];
            std::copy (m.data, m.data + m.numBytes, e.bytes);
            e.size = (std::uint8_t) m.numBytes;
            e.at = m.samplePosition;
            s.written.store (w + 1, std::memory_order_release);
        }
        const auto last = s.request.load (std::memory_order_relaxed);
        if (s.reply.load (std::memory_order_acquire) != last)
            return;                                  // le bloc d'avant n'est pas fini : il saute celui-ci
        s.frames = (std::uint32_t) std::min (n, fzproc::kMaxFrames);
        if (left != nullptr)
        {
            std::copy (left, left + s.frames, s.audio[0]);
            std::copy (right, right + s.frames, s.audio[1]);
        }
        const auto position = getPlayHead() != nullptr ? getPlayHead()->getPosition() : juce::Optional<fzproc::Position>();
        s.hasPosition = position.hasValue();
        if (s.hasPosition)
            std::memcpy (s.position, &*position, sizeof (fzproc::Position));
        s.request.store (last + 1, std::memory_order_release);
        fzproc::wake (s.request);
        asked = true;
    }

    // Prend le resultat, au plus tard a `untilMs` (fzproc::nowMs). Pas pret : le son s'eteint en douceur
    void finish (juce::AudioBuffer<float>& out, double untilMs)
    {
        const int n = std::min (out.getNumSamples(), fzproc::kMaxFrames), channels = std::min (2, out.getNumChannels());
        auto* s = region.data;
        const bool good = asked && fzproc::waitChange (s->reply, s->request.load (std::memory_order_relaxed) - 1, std::max (0.0, untilMs - fzproc::nowMs()));
        constexpr int kFade = 64;
        for (int c = 0; c < channels; ++c)
        {
            float* to = out.getWritePointer (c);
            if (good)
            {
                std::copy (s->audio[c], s->audio[c] + n, to);
                if (silent)                          // il revient : montee en 64 echantillons
                    for (int i = 0; i < std::min (kFade, n); ++i)
                        to[i] *= (float) i / kFade;
                tail[c] = n > 0 ? to[n - 1] : 0.0f;
            }
            else
            {
                for (int i = 0; i < n; ++i)
                    to[i] = i < kFade ? tail[c] * (1.0f - (float) (i + 1) / kFade) : 0.0f;
                tail[c] = 0;
            }
        }
        silent = ! good;
        if (asked && ! good)
            lateBlocks.fetch_add (1, std::memory_order_relaxed);
    }
    // P3c : un effet : left / right contiennent encore le son d'avant l'effet. Pas pret : il reste tel quel (fondu)
    void finishFx (float* left, float* right, int n, double untilMs)
    {
        n = std::min (n, fzproc::kMaxFrames);
        auto* s = region.data;
        const bool good = asked && fzproc::waitChange (s->reply, s->request.load (std::memory_order_relaxed) - 1, std::max (0.0, untilMs - fzproc::nowMs()));
        constexpr int kFade = 64;
        for (int c = 0; c < 2; ++c)
        {
            float* to = c == 0 ? left : right;
            if (good)
            {
                const int fade = silent ? std::min (kFade, n) : 0;   // il revient : du son d'avant vers le sien
                for (int i = 0; i < fade; ++i)
                    to[i] += (s->audio[c][i] - to[i]) * (float) i / kFade;
                std::copy (s->audio[c] + fade, s->audio[c] + n, to + fade);
                tail[c] = n > 0 ? to[n - 1] : 0.0f;
            }
            else if (! silent)                       // il vient de manquer : de sa derniere valeur vers le son d'avant
                for (int i = 0; i < std::min (kFade, n); ++i)
                    to[i] = tail[c] + (to[i] - tail[c]) * (float) (i + 1) / kFade;
        }
        silent = ! good;
        if (asked && ! good)
            lateBlocks.fetch_add (1, std::memory_order_relaxed);
    }
    std::atomic<int> lateBlocks { 0 };

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& notes) override   // seul (sans les autres)
    {
        begin (notes, audio.getNumSamples());
        finish (audio, fzproc::nowMs() + 600.0 * audio.getNumSamples() / rate);
    }

    // --- le reste d'un plugin ---------------------------------------------------------------
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = what; }
    const juce::String getName() const override { return what.name; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }   // sa fenetre est chez l'assistant (showEditor)
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

private:
    void keep (const fzproc::Packet& p)              // arrive sans avoir ete demande
    {
        lazy = false;                                // il donne des nouvelles : on peut de nouveau l'attendre
        if (p.type == fzproc::Touched)
            touched = juce::MemoryInputStream (p.data, false).readInt();
        if (p.type == fzproc::Save && p.id == copyId && copyId != 0)   // P3e
        {
            lastState = p.data;
            copyId = 0;
            copied = true;
        }
    }
    // P3d : un bloc demande et toujours pas de reponse. Regarde a chaque tour de la boucle principale ; si elle a ete
    // occupee ailleurs (plus d'une seconde sans regarder), le compte repart de zero
    bool hanging()
    {
        const double now = fzproc::nowMs();
        const auto asked32 = region.data->request.load(), answered = region.data->reply.load();
        if (asked32 == answered || answered != lastReply || now - lastLook > 1000)
            movedAt = now;
        lastReply = answered;
        lastLook = now;
        return now - movedAt > (region.data->editorOpen.load() || copyId != 0 ? std::max (hangMs, hangOpenMs) : hangMs);
    }
    bool wait (std::uint32_t type, std::uint32_t id, fzproc::Packet& out, int ms)
    {
        const double end = fzproc::nowMs() + ms;
        for (bool first = true; channel.open() && (first || fzproc::nowMs() < end); first = false)
        {
            fzproc::Packet p;
            if (! channel.receive (p, std::max (0, (int) std::ceil (end - fzproc::nowMs()))))
                continue;
            if (p.type == type && p.id == id)
            {
                lazy = false;
                out = std::move (p);
                return true;
            }
            keep (p);
        }
        return false;
    }
    bool ask (std::uint32_t type, const juce::MemoryOutputStream& body, fzproc::Packet& answer, int ms)
    {
        if (! channel.open() || ! channel.send (type, ++lastId, body))
            return false;
        if (wait (type, lastId, answer, ms))
            return true;
        lazy = true;
        return false;
    }
    bool askParam (std::uint32_t type, int index, float value, ParamInfo& out)
    {
        if (! ready.load() || (lazy && type == fzproc::Param))
            return false;
        juce::MemoryOutputStream body;
        body.writeInt (index);
        body.writeFloat (value);
        fzproc::Packet p;
        if (lazy)                                    // il traine : on envoie la valeur, sans attendre
            return channel.send (type, ++lastId, body), false;
        if (! ask (type, body, p, paramMs))
            return false;
        juce::MemoryInputStream in (p.data, false);
        const bool found = in.readBool();
        out.name = in.readString();
        out.value = in.readFloat();
        out.text = in.readString();
        out.steps = in.readInt();
        params = in.readInt();
        return found;
    }

    juce::PluginDescription what;
    fzproc::RegionOf<fzproc::PluginShared> region;
    std::string memoryName;
    fzproc::Process process;
    fzproc::Channel channel;
    std::atomic<bool> ready { false };
    double rate = 0;
    int params = 0, touched = -1;
    bool lazy = false, stopped = false;
    double startedAt = 0, movedAt = 0, lastLook = 0; // P3d
    std::uint32_t lastReply = 0;
    std::uint32_t copyId = 0;                        // P3e : copie demandee, pas encore recue
    double copyAt = 0;
    bool copied = false;
    std::uint32_t lastId = 0;
    juce::MemoryBlock lastState;
    bool asked = false, silent = true;               // fil audio
    float tail[2] {};
};
