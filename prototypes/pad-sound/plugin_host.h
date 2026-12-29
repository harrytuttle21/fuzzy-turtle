// fuzzy : instruments plugins VST3 / AU (un par son : 16 groupes x 16 sons). V5a, 29/11/2026.
//
// Un son plugin est un petit fichier « .fzplugin » (XML) : la description du plugin (pour le
// recreer) et son etat (tous ses reglages, en base64). L'appli met ce chemin a la place d'un
// sample : copier, annuler, enregistrer un projet ou le pilote seul marchent comme pour un sample.
//
// Fils : charger, ouvrir la fenetre, enregistrer l'etat = fil principal (boucle de messages JUCE) ;
// notes et calcul du son = moteur audio. Un plugin remplace n'est detruit que 2 s plus tard.
//
// V5b (01/12/2026) : effets en insert. Apres les 256 instruments viennent les effets, ranges par
// chaine de 4 : emplacement = 256 + chaine x 4 + effet.
// V5g (01/12/2026) : chaque son a aussi sa chaine. Chaines : 0-15 les groupes, 16 le master,
// 17 et au-dela les 256 sons (17 + groupe x 16 + son - 1). Les effets se chargent, s'ouvrent et
// s'enregistrent comme les instruments (meme fichier .fzplugin).
#pragma once

#include <string_view>

#include <cstdio>
#include <cstdlib>

#include <juce_audio_processors/juce_audio_processors.h>
#include "play_clock.h"
#include "remote_plugin.h"
#include "fuzzy_effects.h"
#include "key_relay.h"
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

// V6z : quel parametre a ete touche dans la fenetre du plugin (pour LEARN). Les rappels peuvent venir de
// n'importe quel fil : seulement des atomiques ; le fil principal lit `seq` et `index` (PluginRack::takeTouched).
// Un changement venu de la Maschine (PluginRack::setParam) n'est pas compte : meme parametre dans les 500 ms.
struct ParamWatch : juce::AudioProcessorListener
{
    std::atomic<int> index { -1 }, seq { 0 }, ownIndex { -1 };
    std::atomic<juce::uint32> ownUntil { 0 };
    int reported = 0;                                 // fil principal : dernier seq envoye
    void note (int i)
    {
        if (i == ownIndex.load() && juce::Time::getMillisecondCounter() < ownUntil.load())
            return;
        index.store (i);
        seq.fetch_add (1);
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override { note (i); }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { note (i); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
};

struct PluginSlot
{
    ~PluginSlot()
    {
        if (plugin && watch)
            plugin->removeListener (watch.get());
    }
    SlotPlayHead head;                                // P2 (avant le plugin : detruite apres lui)
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    RemotePlugin* remote = nullptr;                  // P3b : le meme, s'il tourne dans son processus
    fuzzyfx::Effect* own = nullptr;                  // FX2 : le meme, si c'est un effet maison
    juce::File copyTo;                               // P3e : copie automatique demandee (vide : aucune)
    bool windowSeen = false;                         // P3e : sa fenetre etait ouverte au dernier tour
    double windowAt = 0;                             // W1 : derniere fois qu'elle a servi (-1 : detruite, l'assistant va le faire)
    std::unique_ptr<ParamWatch> watch;               // V6z (apres le preset : son chargement ne compte pas)
    juce::PluginDescription description;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    float gainL = 1, gainR = 1;                       // panoramique (derniere note)
    struct Off { int note = -1; int samplesLeft = 0; };
    std::array<Off, 256> offs {};                     // fins de note programmees (duree des notes ; 64 avant le 03/12)
    std::array<bool, 128> held {}, latched {};        // notes tenues (Loop SP : latched)
    float peak = 0;                                   // vumetre du son
    double rate = 0;
    double born = juce::Time::getMillisecondCounterHiRes();   // P1a : heure d'ouverture
    // P1a2 : remplace, en attente de fermeture : heure du remplacement, bloc audio en cours a ce moment-la, silence recu
    double retiredAt = 0, fedAt = 0;
    unsigned retiredBlock = 0;
    int fed = 0;
};

class PluginRack
{
public:
    static constexpr int kSounds = 256;              // instruments : groupe x 16 + son - 1
    static constexpr int kMasterChain = 16;
    static constexpr int kSoundChainBase = 17;       // V5g : une chaine d'effets par son
    static constexpr int kMultiChainBase = kSoundChainBase + kSounds;   // V6a1 : pistes de l'onglet Multi
    static constexpr int kMultiTracks = 16;
    static constexpr int kBusChainBase = kMultiChainBase + kMultiTracks;   // BUS1 : les 4 bus d'effets
    static constexpr int kBuses = 4;
    static constexpr int kFxChains = kBusChainBase + kBuses;
    static constexpr int kFxPerChain = 4;
    static constexpr int kSlots = kSounds + kFxChains * kFxPerChain;
    static int soundChain (int sound) { return kSoundChainBase + sound; }   // sound = groupe x 16 + son - 1
    static int multiChain (int track) { return kMultiChainBase + track; }   // V6a1
    static int busChain (int bus) { return kBusChainBase + bus; }           // BUS1
    static int fxSlot (int chain, int k) { return kSounds + chain * kFxPerChain + k; }
    static bool validFx (int chain, int k) { return chain >= 0 && chain < kFxChains && k >= 0 && k < kFxPerChain; }

    PluginRack() { juce::addDefaultFormatsToManager (formats); }
    KeyRelay keys;                                   // FX1a : le clavier de l'ordinateur, de nos fenetres vers l'appli (avant `windows`)
    void setKeysInOthers (bool on)                   // autres plugins que les Fuzzy (reglage)
    {
        keys.others = on;
        for (int i = 0; i < kSlots; ++i)
            if (auto* r = remoteAt (i))
                r->relayKeys (on);
    }
    // A chaque tour de la boucle principale
    void tickKeys()
    {
       #if JUCE_MAC
        if (keys.others)                             // le guetteur n'est pose que si on s'en sert
            keys.watchMac ([this] (id window)
            {
                for (const auto& w : windows)
                    if (w != nullptr && w->isVisible() && w->getPeer() != nullptr
                        && reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (static_cast<id> (w->getPeer()->getNativeHandle()), sel_registerName ("window")) == window)
                        return true;
                return false;
            });
       #endif
        keys.tick();
    }
    juce::AudioPluginFormatManager formats;

    // --- fil principal ------------------------------------------------------------------
    // Charge un .fzplugin sur le son (groupe x 16 + pad - 1). Renvoie "" ou l'erreur.
    juce::String load (int slot, const juce::File& file, double sampleRate, int maxBlock, juce::String& name)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("FUZZYPLUGIN"))
            return "not a Fuzzy plugin sound file";
        auto made = std::make_unique<PluginSlot>();
        if (auto* d = xml->getChildByName ("PLUGIN"); d == nullptr || ! made->description.loadFromXml (*d))
            return "plugin description missing";
        if (isSeparate (made->description))
            return loadSeparate (slot, file, *xml, std::move (made), sampleRate, maxBlock, name);
        note ("loading", slot, made->description.name, file);   // RC5e3 : s'il plante maintenant, l'appli le saura
        juce::String error;
       #if JUCE_MAC
        // Mac : le moteur devient une vraie application AVANT d'ouvrir un plugin. Sans cela, les plugins dont l'interface
        // utilise Qt (Kontakt, Battery, FM8 de Native Instruments...) ne trouvent pas l'ecran : leur fenetre plante ou
        // reste cachee. P1a4 : application « accessoire » (fenetres permises, mais pas d'icone « exec » dans le Dock).
        // FUZZY_ENGINE_DOCK=1 : comme avant, avec l'icone (si la fenetre d'un plugin ne s'ouvre plus)
        if (! madeForeground)
        {
            const char* dock = std::getenv ("FUZZY_ENGINE_DOCK");
            const bool icon = dock != nullptr && *dock == '1';
            if (! icon)                                  // sinon le Qt d'un plugin peut remettre l'icone
                ::setenv ("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1", 0);
            juce::Process::setDockIconVisible (icon);
            madeForeground = true;
        }
       #endif
        made->plugin = fuzzyfx::isBuiltIn (made->description) ? fuzzyfx::create (made->description, sampleRate, maxBlock, error)   // FX1
                                                              : formats.createPluginInstance (made->description, sampleRate, maxBlock, error);
        if (made->plugin == nullptr)
        {
            note ("done", slot, made->description.name, file);   // pas ouvert, mais pas plante
            return error.isEmpty() ? "the plugin could not be opened" : error;
        }
        attach (*made, slot);                        // P2 : tempo, lecture, position
        // Disposition des sorties : celle du plugin (ne pas la forcer : certains, comme Waldorf
        // Attack / PPG, ecrivent dans toutes leurs sorties et plantent s'il en manque)
        made->plugin->prepareToPlay (sampleRate, maxBlock);
        made->own = dynamic_cast<fuzzyfx::Effect*> (made->plugin.get());
        if (made->own != nullptr && slot >= fxSlot (kBusChainBase, 0))   // FX2 : avant l'etat du projet, qui a le dernier mot
            made->own->placedOnBus();
        if (auto* st = xml->getChildByName ("STATE"))
        {
            juce::MemoryBlock state;
            if (state.fromBase64Encoding (st->getAllSubText().trim()) && state.getSize() > 0)
                made->plugin->setStateInformation (state.getData(), (int) state.getSize());
        }
        made->buffer.setSize (std::max ({ 2, made->plugin->getTotalNumOutputChannels(), made->plugin->getTotalNumInputChannels() }), maxBlock);
        made->midi.ensureSize (2048);
        made->rate = sampleRate;
        name = made->description.name;
        files[(size_t) slot] = file;
        watch (*made);                               // V6z : apres le preset
        swap (slot, std::move (made));
        note ("done", slot, name, file);             // ouvert ET preset charge
        return {};
    }

    // P3b, P3c (choix 1a, 4a) : --separate-plugins : chaque plugin dans son processus (un plantage ne coupe que lui) ; sauf
    // ceux de `inside` (« format|nom », --inside : reglage du Manager).
    juce::String separateProgram;                    // "" : tous dans le moteur, comme avant
    juce::StringArray inside;
    int audioFrames = 128;                           // taille des blocs de la carte son
    bool isSeparate (const juce::PluginDescription& d) const
    {
        return separateProgram.isNotEmpty() && ! fuzzyfx::isBuiltIn (d) && ! inside.contains (d.pluginFormatName + "|" + d.name);
    }
    juce::String loadSeparate (int slot, const juce::File& file, const juce::XmlElement& xml, std::unique_ptr<PluginSlot> made,
                               double sampleRate, int maxBlock, juce::String& name)
    {
        name = made->description.name;
        auto remote = std::make_unique<RemotePlugin> (made->description, slot >= kSounds);
        remember (*remote, xml);
        const auto error = remote->open (separateProgram, file, sampleRate, audioFrames);
        if (error.isNotEmpty())
            return error;
        made->remote = remote.get();
        made->plugin = std::move (remote);
        install (slot, file, std::move (made), sampleRate, maxBlock);
        return {};
    }
    static void remember (RemotePlugin& remote, const juce::XmlElement& xml)   // s'il plante : ses derniers reglages connus
    {
        juce::MemoryBlock state;
        if (auto* st = xml.getChildByName ("STATE"))
            if (state.fromBase64Encoding (st->getAllSubText().trim()))
                remote.rememberState (state);
    }
    void install (int slot, const juce::File& file, std::unique_ptr<PluginSlot> made, double sampleRate, int maxBlock)
    {
        attach (*made, slot);
        made->buffer.setSize (2, maxBlock);
        made->midi.ensureSize (2048);
        made->rate = sampleRate;
        files[(size_t) slot] = file;
        swap (slot, std::move (made));
    }

    // --- P3d (24/12) : ouvrir sans attendre -------------------------------------------------------------------
    // Un plugin separe s'ouvre dans son coin : le moteur continue de repondre (relance en plein concert), et plusieurs
    // s'ouvrent en meme temps. Celui d'avant joue jusqu'a ce que le nouveau soit pret. later = vrai : la reponse viendra
    // par takeOpened(). Un plugin garde dans le moteur : tout de suite, comme replace().
    static constexpr int kOpenTogether = 4;
    juce::String openSoon (int slot, const juce::File& file, double sampleRate, int maxBlock, juce::String& name, bool& later)
    {
        later = false;
        cancelOpening (slot);
        auto xml = juce::XmlDocument::parse (file);
        auto made = std::make_unique<PluginSlot>();
        auto* d = xml != nullptr && xml->hasTagName ("FUZZYPLUGIN") ? xml->getChildByName ("PLUGIN") : nullptr;
        if (d == nullptr || ! made->description.loadFromXml (*d) || ! isSeparate (made->description))
            return replace (slot, file, sampleRate, maxBlock, name);
        name = made->description.name;
        auto remote = std::make_unique<RemotePlugin> (made->description, slot >= kSounds);
        remember (*remote, *xml);
        made->remote = remote.get();
        made->plugin = std::move (remote);
        openings.push_back ({ slot, file, std::move (made) });
        later = true;
        return {};
    }
    // A chaque tour de la boucle principale. Vrai : une ouverture est finie (error : "" = ouvert, sinon l'emplacement est vide)
    bool takeOpened (int& slot, juce::String& name, juce::String& error, double sampleRate, int maxBlock)
    {
        int busy = 0;
        for (size_t i = 0; i < openings.size(); ++i)
        {
            auto& o = openings[i];
            error.clear();
            bool done = false;
            if (! o.started && busy < kOpenTogether)
            {
                o.started = true;
                error = o.made->remote->start (separateProgram, o.file, sampleRate, audioFrames);
                done = error.isNotEmpty();
            }
            else if (o.started)
                done = o.made->remote->opened (error);
            busy += o.started && ! done ? 1 : 0;
            if (! done)
                continue;
            Opening ended = std::move (o);
            openings.erase (openings.begin() + (long) i);
            slot = ended.slot;
            name = ended.made->description.name;
            if (error.isNotEmpty())
            {
                clear (slot);
                return true;
            }
            ended.made->plugin->prepareToPlay (sampleRate, maxBlock);   // la frequence a pu changer entre-temps
            const auto title = ended.title;
            const bool sync = ended.sync;
            install (slot, ended.file, std::move (ended.made), sampleRate, maxBlock);
            setSync (slot, sync);
            if (title.isNotEmpty())
                openEditor (slot, title);
            return true;
        }
        return false;
    }
    bool isOpening (int slot) const { return std::any_of (openings.begin(), openings.end(), [slot] (const Opening& o) { return o.slot == slot; }); }
    void cancelOpening (int slot)
    {
        openings.erase (std::remove_if (openings.begin(), openings.end(), [slot] (const Opening& o) { return o.slot == slot; }), openings.end());
    }
    // Bouton Crash Test (P3d) : arrete net le processus de ce plugin. Faux : il est dans le moteur (on n'y touche pas)
    bool crashNow (int slot)
    {
        auto* r = remoteAt (slot);
        if (r == nullptr || ! r->running())
            return false;
        r->crashNow();
        return true;
    }

    // Un plugin separe vient de planter ? (fil principal, a chaque tour) L'emplacement reste : un instrument se tait, un
    // effet laisse passer le son
    bool takeCrashed (int& slot, juce::String& name, bool* stopped = nullptr)   // stopped : il ne repondait plus (P3d)
    {
        for (int i = 0; i < kSlots; ++i)
            if (PluginSlot* s = owned[(size_t) i].get(); s && s->remote && s->remote->justCrashed())
            {
                slot = i;
                name = s->description.name;
                if (stopped != nullptr)
                    *stopped = s->remote->stoppedAnswering();
                return true;
            }
        return false;
    }
    int separateCount() const
    {
        int n = 0;
        for (int i = 0; i < kSlots; ++i)
            n += owned[(size_t) i] && owned[(size_t) i]->remote && owned[(size_t) i]->remote->running() ? 1 : 0;
        return n;
    }

    // RC5e3 : --crash-note fichier. Avant d'ouvrir un plugin, une ligne « loading » ; une fois ouvert et son
    // preset charge, une ligne « done ». Si le moteur plante, l'appli lit ce fichier pour savoir quel plugin
    // est en cause. Ligne : quoi <tab> emplacement <tab> heure (ms) <tab> nom <tab> fichier. Rien si pas de fichier.
    juce::File loadingNote;
    void note (const char* what, int slot, const juce::String& name, const juce::File& file) const
    {
        if (loadingNote == juce::File())
            return;
        if (loadingNote.getSize() > 65536)
            loadingNote.deleteFile();                // jamais bien gros : on repart de zero
        const auto clean = [] (const juce::String& t) { return t.replaceCharacters ("\t\r\n", "   "); };
        if (std::FILE* f = std::fopen (loadingNote.getFullPathName().toRawUTF8(), "a"))
        {
            std::fprintf (f, "%s\t%d\t%lld\t%s\t%s\n", what, slot, (long long) juce::Time::currentTimeMillis(),
                          clean (name).toRawUTF8(), clean (file.getFullPathName()).toRawUTF8());
            std::fclose (f);                         // ecrit tout de suite : un plantage juste apres ne le perd pas
        }
    }

    // RC4b3 : load, et si le plugin ne s'ouvre pas l'emplacement est vide. Avant, l'ancien plugin restait : il jouait
    // a la place, et l'enregistrement du projet ecrivait SES reglages dans le fichier du plugin absent.
    juce::String replace (int slot, const juce::File& file, double sampleRate, int maxBlock, juce::String& name)
    {
        const auto error = load (slot, file, sampleRate, maxBlock, name);
        if (error.isNotEmpty())
            clear (slot);
        return error;
    }

    void clear (int slot)
    {
        cancelOpening (slot);                        // P3d
        if (slot < 0 || slot >= kSlots || slots[(size_t) slot].load() == nullptr) return;
        closeEditor (slot);
        files[(size_t) slot] = juce::File();
        swap (slot, nullptr);
    }

    // Ecrit description + etat actuel dans un .fzplugin (enregistrement du projet)
    bool save (int slot, const juce::File& file)
    {
        for (auto& o : openings)                     // P3d : pas encore ouvert : ses reglages sont ceux de son fichier
            if (o.slot == slot)
            {
                if (o.file != file && ! o.file.copyFileTo (file))
                    return false;
                if (! o.started)
                    o.file = file;
                return true;
            }
        PluginSlot* s = owned[(size_t) slot].get();
        if (s == nullptr || s->plugin == nullptr) return false;
        juce::MemoryBlock state;
        if (s->remote == nullptr)
            s->plugin->getStateInformation (state);
        else if (! s->remote->fetchState (state))    // P3b : il ne repond pas : pas de vieux reglages sans le dire
            return false;
        const bool ok = write (s->description, state, file);
        if (ok) files[(size_t) slot] = file;
        return ok;
    }
    static bool write (const juce::PluginDescription& d, const juce::MemoryBlock& state, const juce::File& file)
    {
        juce::XmlElement root ("FUZZYPLUGIN");
        root.setAttribute ("name", d.name);
        root.addChildElement (d.createXml().release());
        root.createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
        file.getParentDirectory().createDirectory();
        return root.writeTo (file);
    }

    // --- P3e (24/12) : copie automatique des reglages d'un plugin separe, dans un fichier a part, sans attendre. Faux :
    // pas possible (dans le moteur, plante, en train de s'ouvrir, ou une copie est deja en route)
    bool copySoon (int slot, const juce::File& file)
    {
        auto* r = isOpening (slot) ? nullptr : remoteAt (slot);
        if (r == nullptr || owned[(size_t) slot]->copyTo != juce::File() || ! r->copySoon())
            return false;
        owned[(size_t) slot]->copyTo = file;
        return true;
    }
    bool takeCopied (int& slot, juce::File& file, bool& ok)   // a chaque tour, apres takeCrashed
    {
        for (int i = 0; i < kSlots; ++i)
            if (PluginSlot* s = owned[(size_t) i].get(); s && s->remote && s->copyTo != juce::File() && s->remote->takeCopy (ok))
            {
                slot = i;
                file = std::exchange (s->copyTo, juce::File());
                ok = ok && write (s->description, s->remote->lastSettings(), file);
                return true;
            }
        return false;
    }
    bool takeWindow (int& slot, bool& open)          // la fenetre d'un plugin separe vient de s'ouvrir ou de se fermer
    {
        for (int i = 0; i < kSlots; ++i)
            if (PluginSlot* s = owned[(size_t) i].get(); s && s->remote && s->remote->running() && s->remote->windowOpen() != s->windowSeen)
            {
                slot = i;
                open = s->windowSeen = ! s->windowSeen;
                s->windowAt = fzproc::nowMs();       // W1
                return true;
            }
        return false;
    }

    bool has (int slot) const { return slot >= 0 && slot < kSlots && slots[(size_t) slot].load() != nullptr; }

    // --- V6z : parametres des plugins (fil principal) --------------------------------------
    // Emplacement <-> adresse des messages : kind 0 = instrument (a = groupe 0-15, b = son 1-16) ;
    // kind 1 = effet (a = chaine, b = effet 0-3). -1 : pas d'emplacement.
    static int slotOf (int kind, int a, int b)
    {
        if (kind == 0)
            return a >= 0 && a < 16 && b >= 1 && b <= 16 ? a * 16 + b - 1 : -1;
        return kind == 1 && validFx (a, b) ? fxSlot (a, b) : -1;
    }
    // BYP1, fil principal, a chaque tour : dit aux fenetres Fuzzy si leur effet est coupe ; rend les boutons Bypass presses
    template <typename F> void tickBypass (F&& asked)
    {
        for (int slot = kSounds; slot < kSlots; ++slot)
            if (PluginSlot* s = owned[(size_t) slot].get(); s != nullptr && s->own != nullptr)
            {
                s->own->cut = isBypassed (slot);
                if (std::exchange (s->own->cutAsked, false))
                    asked ((slot - kSounds) / kFxPerChain, (slot - kSounds) % kFxPerChain);
            }
    }
    static void whereIs (int slot, int& kind, int& a, int& b)
    {
        if (slot < kSounds) { kind = 0; a = slot / 16; b = slot % 16 + 1; return; }
        kind = 1;
        a = (slot - kSounds) / kFxPerChain;
        b = (slot - kSounds) % kFxPerChain;
    }
    // P2 : le groupe dont un plugin suit la signature ; -1 : master, pistes du Multi et bus (4/4)
    static int groupOf (int slot)
    {
        if (slot < kSounds) return slot / 16;
        const int chain = (slot - kSounds) / kFxPerChain;
        return chain < kMasterChain ? chain : chain >= kSoundChainBase && chain < kMultiChainBase ? (chain - kSoundChainBase) / 16 : -1;
    }
    PlayClock clock;
    void attach (PluginSlot& s, int slot)
    {
        s.head.clock = &clock;
        s.head.group = groupOf (slot);
        s.plugin->setPlayHead (&s.head);
    }
    // Bouton Sync (choix 3a) : eteint, le plugin ne recoit ni tempo ni lecture. Allume a chaque chargement (l'appli le redit)
    void setSync (int slot, bool on)
    {
        for (auto& o : openings)                     // P3d : pour celui qui s'ouvre
            if (o.slot == slot)
            {
                o.sync = on;
                return;
            }
        if (slot >= 0 && slot < kSlots && owned[(size_t) slot])
            owned[(size_t) slot]->head.on.store (on);
    }
    struct ParamInfo { juce::String name, text; float value = 0; int steps = 0; };   // steps : 0 = continu, sinon nombre de crans
    static void watch (PluginSlot& s)
    {
        if (! s.plugin || s.watch)
            return;
        s.watch = std::make_unique<ParamWatch>();
        s.plugin->addListener (s.watch.get());
    }
    juce::AudioProcessorParameter* param (int slot, int index) const
    {
        const PluginSlot* s = slot >= 0 && slot < kSlots ? owned[(size_t) slot].get() : nullptr;
        if (s == nullptr || s->plugin == nullptr) return nullptr;
        const auto& all = s->plugin->getParameters();
        return index >= 0 && index < all.size() ? all[index] : nullptr;
    }
    int paramCount (int slot) const
    {
        const PluginSlot* s = slot >= 0 && slot < kSlots ? owned[(size_t) slot].get() : nullptr;
        if (s && s->remote)
            return s->remote->paramCount();
        return s && s->plugin ? s->plugin->getParameters().size() : -1;   // -1 : pas de plugin ouvert
    }
    RemotePlugin* remoteAt (int slot) const { return slot >= 0 && slot < kSlots && owned[(size_t) slot] ? owned[(size_t) slot]->remote : nullptr; }
    bool paramInfo (int slot, int index, ParamInfo& out) const
    {
        if (auto* r = remoteAt (slot))               // P3b
        {
            RemotePlugin::ParamInfo i;
            if (index < 0 || index >= r->paramCount() || ! r->paramInfo (index, i))
                return false;
            out = { i.name, i.text, i.value, i.steps };
            return true;
        }
        auto* p = param (slot, index);
        if (p == nullptr) return false;
        out.name = p->getName (40);
        out.value = p->getValue();
        out.text = p->getCurrentValueAsText();
        const int n = p->getNumSteps();
        out.steps = (p->isDiscrete() || p->isBoolean()) && n > 1 && n < 10000 ? n : 0;
        return true;
    }
    bool setParam (int slot, int index, float value)
    {
        if (auto* r = remoteAt (slot))
            return index >= 0 && index < r->paramCount() && r->setParam (index, value);
        auto* p = param (slot, index);
        if (p == nullptr) return false;
        if (auto* w = owned[(size_t) slot]->watch.get())   // ce changement n'est pas un « touche » (LEARN)
        {
            w->ownIndex.store (index);
            w->ownUntil.store (juce::Time::getMillisecondCounter() + 500);
        }
        p->beginChangeGesture();
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        p->endChangeGesture();
        return true;
    }
    // Un parametre touche dans la fenetre d'un plugin depuis le dernier appel ? (le dernier, par plugin)
    bool takeTouched (int& slot, int& index)
    {
        for (int i = 0; i < kSlots; ++i)
            if (auto* r = remoteAt (i); r && r->takeTouched (index))
            {
                slot = i;
                return true;
            }
        for (int i = 0; i < kSlots; ++i)
            if (PluginSlot* s = owned[(size_t) i].get(); s && s->watch)
                if (const int q = s->watch->seq.load(); q != s->watch->reported)
                {
                    s->watch->reported = q;
                    slot = i;
                    index = s->watch->index.load();
                    if (index >= 0)
                        return true;
                }
        return false;
    }

    // Fenetre du plugin (son interface)
    // W1 (25/12) : fenetres gardees pretes. keepWindows > 0 : la croix cache la fenetre au lieu de la detruire (la rouvrir est
    // presque immediat) ; les plus anciennes sont detruites au-dela de ce nombre. closeForReal : « format|nom » ou nom des
    // plugins dont la fenetre est toujours detruite. Changer, retirer, recreer un plugin : closeEditor, detruite comme avant
    int keepWindows = 0;
    juce::StringArray closeForReal;
    bool keeps (const juce::PluginDescription& d) const
    {
        return keepWindows > 0 && ! closeForReal.contains (d.pluginFormatName + "|" + d.name) && ! closeForReal.contains (d.name);
    }
    void setWindowRules (int count, const juce::StringArray& names)
    {
        keepWindows = std::max (0, count);
        closeForReal = names;
        trimWindows();
    }
    bool editorIsOpen (int slot) const { return windows[(size_t) slot] != nullptr && windows[(size_t) slot]->isVisible(); }
    bool editorIsKept (int slot) const                       // cachee, prete a revenir
    {
        if (slot < 0 || slot >= kSlots)
            return false;
        if (const auto& w = windows[(size_t) slot]; w != nullptr)
            return ! w->isVisible();
        const PluginSlot* s = owned[(size_t) slot].get();
        return s != nullptr && s->remote != nullptr && s->windowAt >= 0 && s->remote->windowKept();
    }
    juce::DocumentWindow& windowAtForTest (int slot) { return *windows[(size_t) slot]; }   // (tests)
    int keptWindows() const { int n = 0; for (int i = 0; i < kSlots; ++i) n += editorIsKept (i) ? 1 : 0; return n; }
    std::int64_t separateMemory() const                      // memoire des plugins qui ont leur processus
    {
        std::int64_t sum = 0;
        for (const auto& s : owned)
            sum += s && s->remote ? s->remote->memoryUsed() : 0;
        return sum;
    }
    // La croix de la fenetre
    void dismissEditor (int slot)
    {
        if (slot < 0 || slot >= kSlots || windows[(size_t) slot] == nullptr)
            return;
        PluginSlot* s = owned[(size_t) slot].get();
        if (s == nullptr || ! keeps (s->description))
            return closeEditor (slot);
        windows[(size_t) slot]->setVisible (false);
        s->windowAt = fzproc::nowMs();
        trimWindows();
    }
    // A chaque tour de la boucle principale : detruit les fenetres cachees en trop, la plus ancienne d'abord
    void trimWindows()
    {
        std::vector<std::pair<double, int>> kept;
        for (int i = 0; i < kSlots; ++i)
            if (editorIsKept (i))
                kept.push_back ({ owned[(size_t) i] && keeps (owned[(size_t) i]->description) ? owned[(size_t) i]->windowAt : -1.0, i });
        std::sort (kept.begin(), kept.end());
        for (size_t k = 0; k < kept.size() && (kept[k].first < 0 || kept.size() - k > (size_t) keepWindows); ++k)
        {
            closeEditor (kept[k].second);
            if (PluginSlot* s = owned[(size_t) kept[k].second].get())
                s->windowAt = -1;
        }
    }
    void openEditor (int slot, const juce::String& title)
    {
        for (auto& o : openings)                     // P3d : des qu'il sera ouvert
            if (o.slot == slot)
            {
                o.title = title;
                return;
            }
        PluginSlot* s = owned[(size_t) slot].get();
        if (s == nullptr || s->plugin == nullptr) return;
        if (s->remote != nullptr)                    // P3b : sa fenetre est dans son processus
        {
            s->remote->relayKeys (keys.others);      // FX1a
            s->remote->showEditor (title, keeps (s->description));
            s->windowAt = fzproc::nowMs();
            return;
        }
        if (auto& w = windows[(size_t) slot]; w != nullptr)
        {
            if (! w->isVisible())                    // W1 : elle etait gardee : elle revient ou elle etait
            {
                w->setName (title + " - " + s->description.name);   // un effet a pu changer de place
                w->backOnScreen();
                juce::Process::makeForegroundProcess();
                w->setVisible (true);
            }
            w->toFront (true);
            return;
        }
        auto* editor = s->plugin->createEditorAndMakeActive();
        if (editor == nullptr)
            editor = new juce::GenericAudioProcessorEditor (*s->plugin);   // plugin sans interface : ses reglages
        juce::Process::makeForegroundProcess();          // la fenetre passe devant l'appli
        windows[(size_t) slot] = std::make_unique<Window> (title + " - " + s->description.name, editor, [this] (const Window* w)
        {
            for (int i = 0; i < kSlots; ++i)         // W1 : cherchee : un effet deplace a emporte sa fenetre
                if (w != nullptr && windows[(size_t) i].get() == w)
                    return dismissEditor (i);
        }, keys, fuzzyfx::isBuiltIn (s->description));
        windows[(size_t) slot]->toFront (true);
    }

    void closeEditor (int slot)
    {
        if (auto* r = remoteAt (slot))
            r->hideEditor();
        if (slot >= 0 && slot < kSlots && windows[(size_t) slot] != nullptr)
        {
            auto w = std::move (windows[(size_t) slot]);
            w->clearContentComponent();               // l'editeur est detruit avant le plugin
        }
    }

    // P1a : le fil audio signale chaque bloc (impair : bloc en cours). enterBlock / leaveBlock : fil audio seulement.
    // (la barriere : sur Apple Silicon, une lecture d'emplacement ne doit pas passer avant ce signal)
    void enterBlock() { blockStart = fzproc::nowMs(); blockState.fetch_add (1); std::atomic_thread_fence (std::memory_order_seq_cst); }
    void leaveBlock() { blockState.fetch_add (1); }
    struct Block { PluginRack& r; explicit Block (PluginRack& rack) : r (rack) { r.enterBlock(); } ~Block() { r.leaveBlock(); } };

    // P1a (choix 3a) : la frequence de la carte son a change. Chaque plugin est mis en pause, prepare a la nouvelle
    // frequence, puis relance : la meme instance (avant : detruit et recree), donc ses reglages, ses sons charges et sa
    // fenetre restent. Son silencieux pendant ce temps. Fil audio bloque dans un plugin : ancienne methode (recreer).
    void reprepare (double sampleRate, int maxBlock)
    {
        std::vector<int> todo;
        for (int i = 0; i < kSlots; ++i)
            if (const PluginSlot* s = owned[(size_t) i].get(); s != nullptr && s->plugin != nullptr && s->rate != sampleRate)
                todo.push_back (i);
        if (todo.empty())
            return;
        for (int i : todo)
            slots[(size_t) i].store (nullptr);       // le prochain bloc ne les voit plus
        std::atomic_thread_fence (std::memory_order_seq_cst);
        if (! waitForAudio())
        {
            for (int i : todo)
                recreate (i, sampleRate, maxBlock);
            return;
        }
        for (int i : todo)
        {
            PluginSlot& s = *owned[(size_t) i];
            note ("loading", i, s.description.name, files[(size_t) i]);   // s'il plante ici, l'appli saura lequel
            s.plugin->releaseResources();
            s.plugin->prepareToPlay (sampleRate, maxBlock);
            s.buffer.setSize (std::max ({ 2, s.plugin->getTotalNumOutputChannels(), s.plugin->getTotalNumInputChannels() }), maxBlock);
            s.rate = sampleRate;
            s.offs = {};
            s.held.fill (false);
            s.latched.fill (false);
            s.peak = 0;
            s.midi.clear();                          // rien ne reste bloque : pedale, notes
            s.midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);
            s.midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            slots[(size_t) i].store (&s);
            note ("done", i, s.description.name, files[(size_t) i]);
        }
    }

    // Plugins remplaces : detruits apres retireMs (le moteur ne les lit plus), mais jamais avant d'avoir ete ouverts
    // closeDelayMs (P1a, choix 2a : 20 s ; variable FUZZY_PLUGIN_CLOSE_DELAY) : un plugin tout juste ouvert charge
    // encore ses sons dans ses propres taches ; le detruire a ce moment-la peut faire planter le moteur.
    // P1a2 (23/12, Massive X) : jusque-la, il recoit du silence (feedRetired), et au moins closeBlocks blocs : un plugin
    // peut attendre un bloc audio pour finir de preparer son son, et attendre cette preparation pour se fermer. Sans
    // blocs, sa fermeture ne finissait jamais et le fil principal du moteur restait bloque.
    int retireMs = 2000, closeDelayMs = 20000, closeBlocks = 50;
    bool sayClosed = false;                          // une ligne dans le terminal a chaque plugin ferme
    void freeRetired()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (size_t i = 0; i < retired.size();)
        {
            PluginSlot& s = *retired[i];
            if (s.remote == nullptr)                 // (P3b : un processus s'arrete d'un coup : ni silence, ni attente)
                feedRetired (s, now);
            if (now - s.retiredAt < retireMs || (s.remote == nullptr && (now - s.born < closeDelayMs || s.fed < closeBlocks)))
            {
                ++i;
                continue;
            }
            const auto gone = std::move (retired[i]);
            retired.erase (retired.begin() + (long) i);
            if (sayClosed)
            {
                std::printf ("Plugin ferme : %s (ouvert depuis %.1f s)\n", s.description.name.toRawUTF8(), (now - s.born) / 1000.0);
                std::fflush (stdout);                // avant : s'il plante en se fermant, la derniere ligne dit lequel
            }
            if (gone->plugin) gone->plugin->releaseResources();
        }
    }
    int retiredCount() const { return (int) retired.size(); }

    // --- moteur audio -------------------------------------------------------------------
    // gateSamples > 0 : fin de note programmee ; 0 : attend noteOff ; < 0 : Loop SP (attend son /off)
    bool noteOn (int slot, int note, int velocity, int gateSamples, int pan)
    {
        PluginSlot* s = get (slot);
        if (s == nullptr) return false;
        note = juce::jlimit (0, 127, note);
        if (s->held[(size_t) note])                   // meme note rejouee : la precedente s'arrete
            s->midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        s->midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity)), 0);
        s->held[(size_t) note] = true;
        s->latched[(size_t) note] = gateSamples < 0;
        const float p = juce::jlimit (0, 127, pan) / 127.0f;
        s->gainL = std::min (1.0f, 2.0f * (1.0f - p));
        s->gainR = std::min (1.0f, 2.0f * p);
        for (auto& o : s->offs)
            if (o.note == note) o.note = -1;
        if (gateSamples > 0)
        {
            PluginSlot::Off* freeOff = nullptr;
            PluginSlot::Off* soonest = nullptr;                   // 03/12 : plus de place ? la fin la plus proche
            for (auto& o : s->offs)                   // arrive tout de suite, pour qu'aucune note ne reste bloquee
            {
                if (o.note < 0) { freeOff = &o; break; }
                if (soonest == nullptr || o.samplesLeft < soonest->samplesLeft) soonest = &o;
            }
            if (freeOff == nullptr && soonest != nullptr)
            {
                s->midi.addEvent (juce::MidiMessage::noteOff (1, soonest->note), 0);
                s->held[(size_t) soonest->note] = false;
                freeOff = soonest;
            }
            if (freeOff != nullptr)
                *freeOff = { note, gateSamples };
        }
        return true;
    }

    bool noteOff (int slot, int note)                 // note < 0 : toutes
    {
        PluginSlot* s = get (slot);
        if (s == nullptr) return false;
        for (int n = 0; n < 128; ++n)
            if (s->held[(size_t) n] && (note < 0 || n == note))
            {
                s->midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                s->held[(size_t) n] = s->latched[(size_t) n] = false;
            }
        return true;
    }

    // Plus aucun pad tenu : les notes tenues sans duree s'arretent (sauf Loop SP)
    void releaseUnheld()
    {
        for (int i = 0; i < 256; ++i)
            if (PluginSlot* s = get (i))
                for (int n = 0; n < 128; ++n)
                    if (s->held[(size_t) n] && ! s->latched[(size_t) n] && ! scheduled (*s, n))
                    {
                        s->midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                        s->held[(size_t) n] = false;
                    }
    }

    bool cut (int slot)                               // un autre pad coupe ce son
    {
        PluginSlot* s = get (slot);
        if (s == nullptr) return false;
        // 08/12 : une vraie fin de note pour chaque note qui sonne (tenue, Loop SP ou note du pattern
        // dont la fin etait programmee). Beaucoup de plugins ignorent « All Notes Off » (CC 123) :
        // avant, la fin programmee etait effacee et la note restait bloquee pour toujours.
        std::array<bool, 128> off {};
        for (int n = 0; n < 128; ++n)
            off[(size_t) n] = s->held[(size_t) n] || s->latched[(size_t) n];
        for (auto& o : s->offs)
            if (o.note >= 0) { off[(size_t) o.note] = true; o.note = -1; }
        for (int n = 0; n < 128; ++n)
            if (off[(size_t) n])
                s->midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        s->midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        s->held.fill (false);
        s->latched.fill (false);
        return true;
    }

    // Shift + MUTE : tout se tait. En plus des fins de note : pedale relachee (CC 64 = 0) et
    // « All Sound Off » (CC 120, coupe aussi les queues de son du plugin) (08/12)
    void panic()
    {
        tailLeft.fill (0);                            // V6u : les queues des effets coupes s'arretent aussi
        for (int i = kSounds; i < kSlots; ++i)        // FX2 : et les echos, la reverb des effets maison (Hold, Freeze compris)
            if (PluginSlot* s = get (i); s != nullptr && s->own != nullptr)
                s->own->core->silence.store (true, std::memory_order_relaxed);
        for (int i = 0; i < 256; ++i)
            if (cut (i))
                if (PluginSlot* s = get (i))
                {
                    s->midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);
                    s->midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
                }
    }

    // 03/12 : Stop du transport : les notes dont la fin etait programmee (notes du pattern) s'arretent
    // maintenant ; les notes tenues aux pads et les Loop SP continuent
    void stopScheduled()
    {
        for (int i = 0; i < 256; ++i)
            if (PluginSlot* s = get (i))
                for (auto& o : s->offs)
                    if (o.note >= 0)
                    {
                        s->midi.addEvent (juce::MidiMessage::noteOff (1, o.note), 0);
                        s->held[(size_t) o.note] = false;
                        o.note = -1;
                    }
    }

    // Calcule chaque plugin pour ce bloc. Renvoie les sons actifs (pour le melange).
    // P3b : les instruments separes sont lances d'abord, tous ensemble ; ceux du moteur sont calcules pendant ce temps ;
    // puis on prend les resultats (au plus tard a 60 % du bloc : un retardataire se tait, les autres jouent).
    int process (int numSamples, std::array<PluginSlot*, 256>& active)
    {
        int n = 0;
        bool separate = false;
        const double start = fzproc::nowMs();
        for (int i = 0; i < 256; ++i)
        {
            PluginSlot* s = get (i);
            if (s == nullptr) continue;
            for (auto& o : s->offs)                   // fins de note qui tombent dans ce bloc
                if (o.note >= 0)
                {
                    if (o.samplesLeft < numSamples)
                    {
                        s->midi.addEvent (juce::MidiMessage::noteOff (1, o.note), std::max (0, o.samplesLeft));
                        s->held[(size_t) o.note] = false;
                        o.note = -1;
                    }
                    else
                        o.samplesLeft -= numSamples;
                }
            active[(size_t) n++] = s;
            if (s->remote != nullptr)
            {
                separate = true;
                s->remote->begin (s->midi, std::min (numSamples, s->buffer.getNumSamples()));
                s->midi.clear();
            }
        }
        for (int k = 0; k < n; ++k)
            if (PluginSlot* s = active[(size_t) k]; s->remote == nullptr)
            {
                const int len = std::min (numSamples, s->buffer.getNumSamples());
                s->buffer.clear (0, len);
                juce::AudioBuffer<float> view (s->buffer.getArrayOfWritePointers(), s->buffer.getNumChannels(), len);
                s->plugin->processBlock (view, s->midi);
                s->midi.clear();
            }
        if (separate)
            for (int k = 0; k < n; ++k)
                if (PluginSlot* s = active[(size_t) k]; s->remote != nullptr)
                {
                    juce::AudioBuffer<float> view (s->buffer.getArrayOfWritePointers(), 2, std::min (numSamples, s->buffer.getNumSamples()));
                    s->remote->finish (view, start + 600.0 * numSamples / std::max (1.0, s->rate));
                }
        return n;
    }

    PluginSlot* get (int slot) const { return slot >= 0 && slot < kSlots ? slots[(size_t) slot].load (std::memory_order_acquire) : nullptr; }

    // --- effets en insert (V5b) ---------------------------------------------------------
    void setBypass (int slot, bool on) { if (slot >= kSounds && slot < kSlots) bypassed[(size_t) slot].store (on); }
    bool isBypassed (int slot) const { return slot >= kSounds && slot < kSlots && bypassed[(size_t) slot].load(); }

    // V5d : bypass de toute la chaine (bouton FX du groupe ou du master). Les effets restent
    // charges et gardent leurs reglages : le son les saute, sans coupure ni clic.
    void setChainOff (int chain, bool off) { if (chain >= 0 && chain < kFxChains) chainOff[(size_t) chain].store (off); }
    bool chainIsOff (int chain) const { return chain >= 0 && chain < kFxChains && chainOff[(size_t) chain].load(); }

    // V5d : change la place d'un effet dans sa chaine (glisser dans le Mixer, menu Move up / down).
    // Les plugins ne sont pas recrees : ils gardent leurs reglages, et le son ne se coupe pas.
    bool moveFx (int chain, int from, int to)
    {
        if (! validFx (chain, from) || ! validFx (chain, to) || from == to) return false;
        const int step = from < to ? 1 : -1;
        auto rotate = [&] (auto& array)
        {
            auto held = std::move (array[(size_t) fxSlot (chain, from)]);
            for (int k = from; k != to; k += step)
                array[(size_t) fxSlot (chain, k)] = std::move (array[(size_t) fxSlot (chain, k + step)]);
            array[(size_t) fxSlot (chain, to)] = std::move (held);
        };
        rotate (owned);
        rotate (files);
        rotate (windows);
        for (auto& o : openings)                     // P3d : celui qui s'ouvre change de place aussi
            for (int k = 0; k < kFxPerChain; ++k)
                if (o.slot == fxSlot (chain, k))
                {
                    const int now = k == from ? to : from < to && k > from && k <= to ? k - 1 : from > to && k >= to && k < from ? k + 1 : k;
                    o.slot = fxSlot (chain, now);
                    break;
                }
        const bool held = bypassed[(size_t) fxSlot (chain, from)].load();
        for (int k = from; k != to; k += step)
            bypassed[(size_t) fxSlot (chain, k)].store (bypassed[(size_t) fxSlot (chain, k + step)].load());
        bypassed[(size_t) fxSlot (chain, to)].store (held);
        for (int k = 0; k < kFxPerChain; ++k)             // le moteur audio voit la nouvelle suite
            slots[(size_t) fxSlot (chain, k)].store (owned[(size_t) fxSlot (chain, k)].get(), std::memory_order_release);
        return true;
    }

    // V6u : FX tails. Ring out (par defaut) : un effet qu'on coupe (bypass, ou bouton FX de sa chaine)
    // continue de tourner sans rien recevoir ; ce qu'il rend (queue de reverb, repetitions du delay)
    // s'ajoute au son, jusqu'au silence (0,5 s sous -80 dB) ou 20 s au plus. Cut : coupe net (avant).
    void setFxTails (bool ringOut) { fxTails.store (ringOut); }
    bool fxTailsOn() const { return fxTails.load(); }
    static constexpr float kTailQuiet = 1.0e-4f;     // -80 dB
    static constexpr double kTailQuietSeconds = 0.5, kTailMaxSeconds = 20.0;

    // Moteur audio : l'effet de cet emplacement tourne-t-il normalement (charge, pas en bypass,
    // chaine allumee) ?
    bool fxRunning (int chain, int k) const
    {
        const int slot = fxSlot (chain, k);
        return get (slot) != nullptr && ! isBypassed (slot) && ! chainIsOff (chain);
    }
    // V6u : queue en cours, ou a commencer (l'effet tournait au bloc d'avant et vient d'etre coupe)
    bool fxTailing (int chain, int k) const
    {
        if (! validFx (chain, k)) return false;
        const int slot = fxSlot (chain, k);
        const PluginSlot* s = get (slot);
        if (s == nullptr || s != tailPlugin[(size_t) slot]) return false;
        // (en Cut aussi : un dernier passage dans processChain note que l'effet ne tourne plus)
        return tailLeft[(size_t) slot] > 0 || wasRunning[(size_t) slot];
    }

    // Moteur audio : la chaine a-t-elle un effet qui travaille (charge et pas en bypass), ou une
    // queue qui sonne encore (V6u) ?
    bool chainActive (int chain) const
    {
        for (int k = 0; k < kFxPerChain; ++k)
            if (fxRunning (chain, k) || fxTailing (chain, k))
                return true;
        return false;
    }

    // SC1, moteur audio : les sons que les Compressor allumes attendent (Side-chain), chacun une fois. Au-dela de kKeySounds, les
    // derniers ne baissent pas (jamais vu : il faudrait 17 sons qui declenchent en meme temps)
    static constexpr int kKeySounds = 16;
    int keysWanted (std::array<int, kKeySounds>& out) const
    {
        int count = 0;
        for (int slot = kSounds; slot < kSlots; ++slot)
        {
            const PluginSlot* s = get (slot);
            if (s == nullptr || s->own == nullptr) continue;
            const int key = s->own->key(), chain = (slot - kSounds) / kFxPerChain;
            if (key <= 0 || isBypassed (slot) || chainIsOff (chain) || std::find (out.begin(), out.begin() + count, key) != out.begin() + count) continue;
            if (count < kKeySounds) out[(size_t) count++] = key;
        }
        return count;
    }
    // Le son de chacun, pour ce bloc (avant les effets) ; keyCount = 0 : aucun
    struct KeySound { int key; const float* left; const float* right; };
    std::array<KeySound, kKeySounds> keySounds {};
    int keyCount = 0;

    // FX3 (choix 1a) : le dernier effet allume du master est un Fuzzy Maximizer : l'arrondi de sortie ne sert plus sous 0 dB
    bool masterIsLimited() const { return limiterPlace() >= 0; }
    int limiterPlace() const                         // sa place dans le master ; -1 : non
    {
        for (int k = kFxPerChain; --k >= 0;)
            if (fxRunning (kMasterChain, k))
            {
                const PluginSlot* s = get (fxSlot (kMasterChain, k));
                return s != nullptr && s->own != nullptr && s->own->spec.id == std::string_view (fzfx::maxi::kId) ? k : -1;
            }
        return -1;
    }

    // Moteur audio : le bus stereo (L, R, n echantillons) passe dans les effets de la chaine, dans
    // l'ordre 1 -> 4. Un effet en bypass est saute. Un effet mono : sa sortie va a gauche et a droite.
    // V6u : la queue d'un effet coupe (entree silencieuse, plus les queues des effets d'avant) suit
    // la chaine ; un effet allume la recoit avec le son ; ce qui reste a la fin s'ajoute au son.
    // PF1 : `between` (Live FX) passe juste avant l'effet de la place `at` (le Maximizer)
    struct Between { int at = -1; std::function<void (float*, float*, int)> run; };
    void processChain (int chain, float* left, float* right, int n, const Between* between = nullptr)
    {
        if (chain < 0 || chain >= kFxChains) return;
        const int tn = std::min (n, (int) tailL.size());   // queues : taille de leur bus
        bool tail = false;                            // tailL / tailR : queues en route dans la chaine
        for (int k = 0; k < kFxPerChain; ++k)
        {
            if (between != nullptr && k == between->at)
            {
                if (tail)
                    for (int i = 0; i < tn; ++i) { left[i] += tailL[(size_t) i]; right[i] += tailR[(size_t) i]; }
                tail = false;
                between->run (left, right, n);
            }
            const int slot = fxSlot (chain, k);
            PluginSlot* s = get (slot);
            if (s != tailPlugin[(size_t) slot])        // effet change ou retire : pas de queue (coupe net)
            {
                tailPlugin[(size_t) slot] = s;
                tailLeft[(size_t) slot] = 0;
                wasRunning[(size_t) slot] = false;
            }
            if (s == nullptr) continue;
            const bool running = fxRunning (chain, k), was = wasRunning[(size_t) slot];
            if (! running && wasRunning[(size_t) slot] && fxTails.load())   // vient d'etre coupe : queue
                tailLeft[(size_t) slot] = (int) (kTailMaxSeconds * (s->rate > 0 ? s->rate : 48000.0));
            wasRunning[(size_t) slot] = running;
            if (s->own != nullptr && s->own->core->latency() > 0)   // FX3 : Maximizer : pas de queue, il fond lui-meme vers le son direct
            {
                auto& core = *s->own->core;
                core.wanted = running;
                tailLeft[(size_t) slot] = 0;
                if (running || core.leaving())
                {
                    if (tail)
                        for (int i = 0; i < tn; ++i) { left[i] += tailL[(size_t) i]; right[i] += tailR[(size_t) i]; }
                    tail = false;
                    runFx (*s, left, right, n);
                }
                wasRunning[(size_t) slot] = running || core.leaving();
                continue;
            }
            if (s->own != nullptr && s->own->fades() && running != was)   // BYP1 : coupe ou rallume : fondu sur ce bloc, sans clic
            {
                tailLeft[(size_t) slot] = 0;
                if (tail)
                    for (int i = 0; i < tn; ++i) { left[i] += tailL[(size_t) i]; right[i] += tailR[(size_t) i]; }
                tail = false;
                std::copy (left, left + tn, dryL.begin());
                std::copy (right, right + tn, dryR.begin());
                runFx (*s, left, right, n);
                for (int i = 0; i < tn; ++i)
                {
                    const float x = (float) (i + 1) / (float) tn, wet = running ? x : 1.0f - x;
                    left[i] = dryL[(size_t) i] + (left[i] - dryL[(size_t) i]) * wet;
                    right[i] = dryR[(size_t) i] + (right[i] - dryR[(size_t) i]) * wet;
                }
                continue;
            }
            if (! fxTails.load())
                tailLeft[(size_t) slot] = 0;
            if (running)
            {
                if (tail)                             // les queues d'avant passent dans cet effet
                    for (int i = 0; i < tn; ++i) { left[i] += tailL[(size_t) i]; right[i] += tailR[(size_t) i]; }
                tail = false;
                tailLeft[(size_t) slot] = 0;          // rallume : plus de queue, il tourne normalement
                runFx (*s, left, right, n);
                continue;
            }
            if (tailLeft[(size_t) slot] <= 0) continue;   // coupe, sans queue : saute
            if (! tail)
            {
                std::fill (tailL.begin(), tailL.begin() + tn, 0.0f);
                std::fill (tailR.begin(), tailR.begin() + tn, 0.0f);
                tail = true;
            }
            runFx (*s, tailL.data(), tailR.data(), tn);
            float peak = 0;
            for (int i = 0; i < tn; ++i)
                peak = std::max (peak, std::max (std::abs (tailL[(size_t) i]), std::abs (tailR[(size_t) i])));
            const double rate = s->rate > 0 ? s->rate : 48000.0;
            tailQuiet[(size_t) slot] = peak < kTailQuiet ? tailQuiet[(size_t) slot] + n : 0;
            tailLeft[(size_t) slot] -= n;
            if (tailQuiet[(size_t) slot] >= (int) (kTailQuietSeconds * rate))
                tailLeft[(size_t) slot] = 0;          // silence : l'effet s'arrete vraiment
        }
        if (tail)
            for (int i = 0; i < tn; ++i) { left[i] += tailL[(size_t) i]; right[i] += tailR[(size_t) i]; }
    }
    // P3c : plusieurs chaines independantes (les sons ; puis les groupes et les pistes) : leurs effets separes calculent en
    // meme temps, etage par etage (tous les 1ers effets, puis les 2es...). Meme resultat que processChain pour chacune.
    struct ChainRun { int chain; float* left; float* right; };
    void processChains (const ChainRun* runs, int count, int n)
    {
        bool separate = false;
        for (int r = 0; r < count && ! separate; ++r)
            for (int k = 0; k < kFxPerChain; ++k)
                if (const PluginSlot* s = get (fxSlot (runs[r].chain, k)); s != nullptr && s->remote != nullptr)
                    separate = true;
        int plain = 0;
        for (int r = 0; r < count; ++r)
        {
            if (! separate || ! simple (runs[r].chain))   // rien a gagner, ou une queue d'effet en route : une par une
                processChain (runs[r].chain, runs[r].left, runs[r].right, n);
            else if (plain < (int) together.size())
                together[(size_t) plain++] = runs[r];
        }
        for (int k = 0; k < kFxPerChain && plain > 0; ++k)
        {
            for (int pass = 0; pass < 3; ++pass)     // lancer les separes, calculer ceux du moteur, prendre les resultats
                for (int r = 0; r < plain; ++r)
                {
                    const ChainRun& run = together[(size_t) r];
                    PluginSlot* s = tailPlugin[(size_t) fxSlot (run.chain, k)];   // (celui vu par simple())
                    if (s == nullptr || ! wasRunning[(size_t) fxSlot (run.chain, k)] || (s->remote == nullptr) != (pass == 1))
                        continue;
                    const int len = std::min (n, s->buffer.getNumSamples());
                    if (pass == 0)
                    {
                        s->remote->begin (s->midi, len, run.left, run.right);
                        s->midi.clear();
                    }
                    else if (pass == 1)
                        runFx (*s, run.left, run.right, n);
                    else
                        s->remote->finishFx (run.left, run.right, len, fxDeadline (n, *s));
                }
        }
    }

    // un effet traite left / right sur place
    void runFx (PluginSlot& s, float* left, float* right, int n)
    {
        const int len = std::min (n, s.buffer.getNumSamples());
        if (s.remote != nullptr)                     // P3c
        {
            s.remote->begin (s.midi, len, left, right);
            s.midi.clear();
            s.remote->finishFx (left, right, len, fxDeadline (n, s));
            return;
        }
        const int chans = s.buffer.getNumChannels();
        s.buffer.clear (0, len);
        s.buffer.copyFrom (0, 0, left, len);
        if (chans > 1) s.buffer.copyFrom (1, 0, right, len);
        juce::AudioBuffer<float> view (s.buffer.getArrayOfWritePointers(), chans, len);
        if (s.own != nullptr)                        // SC1
        {
            const int key = s.own->key();
            s.own->core->keyLeft = s.own->core->keyRight = nullptr;
            for (int k = 0; k < keyCount && key > 0; ++k)
                if (keySounds[(size_t) k].key == key)
                {
                    s.own->core->keyLeft = keySounds[(size_t) k].left;
                    s.own->core->keyRight = keySounds[(size_t) k].right;
                }
        }
        s.plugin->processBlock (view, s.midi);
        s.midi.clear();
        const bool mono = s.plugin->getTotalNumOutputChannels() < 2 || chans < 2;
        std::copy (s.buffer.getReadPointer (0), s.buffer.getReadPointer (0) + len, left);
        std::copy (s.buffer.getReadPointer (mono ? 0 : 1), s.buffer.getReadPointer (mono ? 0 : 1) + len, right);
    }
    int slotOf (const PluginSlot* s) const
    {
        for (int i = 0; i < 256; ++i) if (slots[(size_t) i].load() == s) return i;
        return -1;
    }

private:
    // Une chaine sans queue d'effet (V6u) : note ce qui tourne dans ce bloc, comme processChain. Faux : elle a une queue
    bool simple (int chain)
    {
        for (int k = 0; k < kFxPerChain; ++k)
            if (fxTailing (chain, k) && ! (fxRunning (chain, k) && tailLeft[(size_t) fxSlot (chain, k)] <= 0))
                return false;
        for (int k = 0; k < kFxPerChain; ++k)            // BYP1 : un effet maison qui s'allume : son fondu est dans processChain
            if (const PluginSlot* s = get (fxSlot (chain, k)); s != nullptr && s->own != nullptr && s->own->fades() && fxRunning (chain, k) && ! wasRunning[(size_t) fxSlot (chain, k)])
                return false;
        for (int k = 0; k < kFxPerChain; ++k)
        {
            const size_t slot = (size_t) fxSlot (chain, k);
            tailPlugin[slot] = get ((int) slot);
            tailLeft[slot] = 0;
            wasRunning[slot] = tailPlugin[slot] != nullptr && ! isBypassed ((int) slot) && ! chainIsOff (chain);
            if (wasRunning[slot] && tailPlugin[slot]->own != nullptr)
                tailPlugin[slot]->own->core->wanted = true;
        }
        return true;
    }
    // Un effet separe est attendu jusqu'a 85 % du bloc ; et toujours un peu (10 %), meme si les autres ont pris du temps
    double fxDeadline (int n, const PluginSlot& s) const
    {
        const double block = 1000.0 * n / std::max (1.0, s.rate);
        return std::max (blockStart + 0.85 * block, fzproc::nowMs() + 0.1 * block);
    }

    struct Window : juce::DocumentWindow
    {
        Window (const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void (const Window*)> onClose, KeyRelay& relay, bool fuzzy)
            : DocumentWindow (title, juce::Colours::darkgrey, DocumentWindow::closeButton), closed (std::move (onClose)), keys (relay), ours (fuzzy)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            // sur l'ecran principal, au centre (avant d'etre affichee : la fenetre a deja un ecran)
            const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            setBounds (area.withSizeKeepingCentre (getWidth(), getHeight()));
            setAlwaysOnTop (true);                    // toujours au-dessus de DAW Pulses (sinon cachee dessous)
            setVisible (true);
        }
        ~Window() override { keys.releaseAll(); }
        // FX1a : les touches qui jouent vont a l'appli
        bool keyPressed (const juce::KeyPress& k) override { return (ours || keys.others) && keys.pressed (k) ? true : DocumentWindow::keyPressed (k); }
        bool keyStateChanged (bool down) override
        {
            if (! down)
                keys.check();
            return DocumentWindow::keyStateChanged (down);
        }
        void modifierKeysChanged (const juce::ModifierKeys& m) override
        {
            if (m.isCommandDown())                    // sur Mac, une touche lachee avec Cmd ne se voit pas
                keys.releaseAll();
            DocumentWindow::modifierKeysChanged (m);
        }
        void activeWindowStatusChanged() override
        {
            DocumentWindow::activeWindowStatusChanged();
            if (! isActiveWindow())
                keys.releaseAll();
        }
        void closeButtonPressed() override { juce::MessageManager::callAsync ([to = closed, w = this] { to (w); }); }
        // W1 : l'ecran ou elle etait n'est plus la (ecran externe debranche) : au centre du principal
        void backOnScreen()
        {
            const auto bar = getBounds().withHeight (40).reduced (std::min (40, getWidth() / 4), 0);
            for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
                if (d.userArea.intersects (bar))
                    return;
            setBounds (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea.withSizeKeepingCentre (getWidth(), getHeight()));
        }
        std::function<void (const Window*)> closed;
        KeyRelay& keys;
        const bool ours;
    };

    static bool scheduled (const PluginSlot& s, int note)
    {
        for (const auto& o : s.offs) if (o.note == note) return true;
        return false;
    }

    // P1a2 : un bloc de silence (10 ms) a un plugin remplace, depuis le fil principal : le fil audio, lui, ne s'en sert
    // plus (il a fini le bloc ou on l'a remplace). Ses notes s'arretent d'abord : presque rien a calculer.
    void feedRetired (PluginSlot& s, double now)
    {
        if (s.plugin == nullptr)
            s.fed = closeBlocks;
        if (s.plugin == nullptr || now - s.fedAt < 10.0 || (s.retiredBlock % 2 != 0 && blockState.load() == s.retiredBlock))
            return;
        s.fedAt = now;
        const juce::ScopedNoDenormals noDenormals;
        s.midi.clear();
        if (s.fed == 0)
            for (const auto& m : { juce::MidiMessage::controllerEvent (1, 64, 0), juce::MidiMessage::allNotesOff (1), juce::MidiMessage::allSoundOff (1) })
                s.midi.addEvent (m, 0);
        const int n = std::min (s.buffer.getNumSamples(), std::max (64, (int) (s.rate / 100.0)));
        juce::AudioBuffer<float> silence (s.buffer.getArrayOfWritePointers(), s.buffer.getNumChannels(), n);
        silence.clear();
        s.plugin->processBlock (silence, s.midi);
        ++s.fed;
    }

    // P1a : le bloc en cours est fini (les suivants ne voient plus les emplacements vides). Faux : toujours pas apres 2 s
    bool waitForAudio() const
    {
        const unsigned at = blockState.load();
        if (at % 2 == 0)
            return true;
        for (int ms = 0; ms < 2000; ++ms)
        {
            if (blockState.load() != at)
                return true;
            juce::Thread::sleep (1);
        }
        return false;
    }

    // L'ancienne methode : une nouvelle instance avec les memes reglages
    void recreate (int i, double sampleRate, int maxBlock)
    {
        const juce::File tmp = juce::File::createTempFile (".fzplugin");
        const juce::File original = files[(size_t) i];
        if (save (i, tmp))
        {
            juce::String name;
            closeEditor (i);
            const bool sync = owned[(size_t) i]->head.on.load();
            load (i, tmp, sampleRate, maxBlock, name);
            setSync (i, sync);
        }
        files[(size_t) i] = original;
        tmp.deleteFile();
    }

    void swap (int slot, std::unique_ptr<PluginSlot> made)
    {
        auto& own = owned[(size_t) slot];
        slots[(size_t) slot].store (made.get(), std::memory_order_release);
        if (own)
        {
            std::atomic_thread_fence (std::memory_order_seq_cst);   // (le fil audio ne le voit plus au prochain bloc)
            own->retiredAt = juce::Time::getMillisecondCounterHiRes();
            own->retiredBlock = blockState.load();
            if (own->remote != nullptr)
                own->remote->hideEditor();
            own->head.retired.store (true);
            retired.push_back (std::move (own));
        }
        own = std::move (made);
    }

    struct Opening                                       // P3d : un plugin separe qui s'ouvre
    {
        int slot;
        juce::File file;
        std::unique_ptr<PluginSlot> made;
        bool started = false, sync = true;
        juce::String title;                              // sa fenetre est demandee
    };
    std::vector<Opening> openings;
    std::array<std::atomic<PluginSlot*>, kSlots> slots {};
    std::array<std::unique_ptr<PluginSlot>, kSlots> owned;
    std::array<juce::File, kSlots> files;
    std::array<std::unique_ptr<Window>, kSlots> windows;
    std::array<std::atomic<bool>, kSlots> bypassed {};   // effets : bypass (garde au rechargement)
    std::array<std::atomic<bool>, kFxChains> chainOff {};   // V5d : chaine entiere court-circuitee
    // V6u : queues des effets coupes (fil audio seulement)
    std::atomic<bool> fxTails { true };                  // true = Ring out, false = Cut
    std::array<PluginSlot*, kSlots> tailPlugin {};       // l'effet que suivent les etats ci-dessous
    std::array<ChainRun, kFxChains> together {};         // P3c : chaines calculees ensemble
    double blockStart = 0;                               // P3c : heure du bloc en cours
    std::array<bool, kSlots> wasRunning {};              // il tournait au bloc d'avant
    std::array<int, kSlots> tailLeft {};                 // echantillons de queue qui restent (0 = aucune)
    std::array<int, kSlots> tailQuiet {};                // echantillons de silence d'affilee
    std::vector<float> tailL = std::vector<float> (8192), tailR = std::vector<float> (8192);
    std::vector<float> dryL = std::vector<float> (8192), dryR = std::vector<float> (8192);   // BYP1 : le son d'avant l'effet, le temps du fondu
    std::vector<std::unique_ptr<PluginSlot>> retired;    // remplaces, pas encore fermes
    std::atomic<unsigned> blockState { 0 };              // P1a : impair = le fil audio est dans un bloc
    bool madeForeground = false;
};

// --- Recherche des plugins (processus a part : un plugin qui plante n'arrete que la recherche) --
// fuzzy_pad_sound --scan-plugins liste.xml [--plugin-formats VST3,AudioUnit] [--plugin-paths "dossier;dossier"]
// Ecrit la liste (KnownPluginList) ; le fichier liste.xml.dead garde le plugin en cours : s'il plante,
// il est mis de cote (BLACKLISTED dans la liste) au lancement suivant.
inline int scanPlugins (const juce::File& out, const juce::String& formatsWanted = {}, const juce::String& extraPaths = {})
{
    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    juce::KnownPluginList list;
    if (auto old = juce::XmlDocument::parse (out))
        list.recreateFromXml (*old);
    const juce::File dead = out.getSiblingFile (out.getFileName() + ".dead");
    const juce::StringArray wanted = juce::StringArray::fromTokens (formatsWanted, ",", "");
    for (auto* format : formats.getFormats())
    {
        if (! wanted.isEmpty() && ! wanted.contains (format->getName()))
        {
            // format non voulu : ses plugins sortent de la liste
            for (const auto& t : list.getTypes())
                if (t.pluginFormatName == format->getName())
                    list.removeType (t);
            continue;
        }
        juce::FileSearchPath where = format->getDefaultLocationsToSearch();
        if (format->getName() == "VST3")             // dossiers ajoutes dans Settings > Plugins > Locations
            for (const auto& d : juce::StringArray::fromTokens (extraPaths, ";", ""))
                if (juce::File::isAbsolutePath (d) && juce::File (d).isDirectory())
                    where.add (juce::File (d));
        juce::PluginDirectoryScanner scanner (list, *format, where, true, dead, false);
        juce::String name;
        while (scanner.scanNextFile (true, name))
        {
            std::printf ("SCAN %s\n", name.toRawUTF8());
            std::fflush (stdout);
            if (auto xml = list.createXml()) xml->writeTo (out);   // apres chaque plugin (plantage = deja garde)
        }
        for (const auto& f : scanner.getFailedFiles())
            std::printf ("FAILED %s\n", f.toRawUTF8());
        // Plugins disparus (desinstalles, ou dossier retire des Locations) : sortent de la liste
        if (where.getNumPaths() > 0)
            for (const auto& t : list.getTypes())
                if (t.pluginFormatName == format->getName())
                {
                    const juce::File f (t.fileOrIdentifier);
                    bool inside = false;
                    for (int k = 0; k < where.getNumPaths(); ++k)
                        inside |= f.isAChildOf (where.getRawString (k)) || f == juce::File (where.getRawString (k));
                    if (! f.exists() || ! inside)
                        list.removeType (t);
                }
    }
    if (auto xml = list.createXml()) xml->writeTo (out);
    std::printf ("DONE %d\n", list.getNumTypes());
    return 0;
}
