// Fuzzy Quick Audio Editor — les plugins VST3 et AU (voir plugin_dock.h). Licence : GPLv3.
#include "plugin_dock.h"
#include "desk.h"

// Le code de DAW Pulses, tel quel : ouvrir, fenetre, reglages, processus a part. Une correction la-bas sert aussi ici
#include <plugin_process.h>

#include <cstdlib>
#include <map>
#include <set>

namespace audio
{
extern std::function<void (juce::AudioPluginFormatManager&)> extraFormats;
std::function<void (juce::AudioPluginFormatManager&)> extraFormats;                     // (tests) de faux plugins
namespace
{
constexpr int kBlock = 4096;
constexpr double kPatience = 6000;                    // ms : l'export attend un plugin au plus ce temps
double nowMs() { return fzproc::nowMs(); }

// Ce que DAW Pulses ne demande pas a ses plugins : le retard, « pour un export », et couper les echos
struct Link
{
    std::uint32_t magic = fzproc::kMagic;
    alignas (64) fzproc::Word asked { 0 };            // une demande : couper les echos, avec `offline`
    alignas (64) fzproc::Word done { 0 };
    std::atomic<bool> offline { false }, restore { false };              // restore : ses reglages sont a relire, dans le fichier a cote du sien
    std::atomic<int> latency { 0 };
};

struct Turn                                           // le fil audio n'attend jamais ; l'export et la fenetre, si
{
    std::atomic<bool> held { false };
    bool tryTake() { return ! held.exchange (true, std::memory_order_acquire); }
    void take() { while (! tryTake()) std::this_thread::sleep_for (std::chrono::microseconds (100)); }
    void give() { held.store (false, std::memory_order_release); }
};
struct Mine { Turn& t; explicit Mine (Turn& x) : t (x) { t.take(); } ~Mine() { t.give(); } };

struct Head : juce::AudioPlayHead                     // le tempo et la place, pour tous
{
    juce::Optional<PositionInfo> getPosition() const override { return now; }
    juce::Optional<PositionInfo> now;
};

juce::String read (const std::string& s) { return juce::String::fromUTF8 (s.c_str(), (int) s.size()); }
std::string write (const juce::String& s) { return s.toStdString(); }
}

struct PluginDock::Inside
{
    std::unique_ptr<PluginRack> rack;                 // seulement si le montage a un plugin
    juce::StringArray inside;
    PluginRack& ready_()
    {
        if (rack == nullptr)
        {
            rack = std::make_unique<PluginRack>();
            if (extraFormats) extraFormats (rack->formats);
        }
        rack->audioFrames = kChunk;
        rack->separateProgram = own ? juce::String::fromUTF8 (helper.c_str()) : juce::String();
        rack->inside = inside;
        return *rack;
    }
    Turn turn;
    Head head;
    juce::MidiBuffer noNotes;
    juce::AudioBuffer<float> work { 2, kBlock };
    std::map<int, std::shared_ptr<One>> all;          // par numero d'effet
    std::string helper;
    bool own = true;
    juce::File folder;
    int files = 0;
    double rate = 48000;
};

struct PluginDock::One : Plugged
{
    explicit One (Inside& i) : in (i) {}
    ~One() override { file.deleteFile(); beside().deleteFile(); }
    juce::File beside() const { return file.withFileExtension ("state"); }
    Inside& in;
    int id = 0, slot = -1;
    std::shared_ptr<const edit::Plug> plug;
    std::shared_ptr<const std::string> given;         // les reglages deja dans le montage
    std::shared_ptr<const std::string> asked;         // ceux avec lesquels on l'a ouvert (rien : neuf)
    bool changed = false;                             // ils ont pu changer depuis
    bool turned = false, settling = false, known = false, fixed = false;                       // known : `given` vient de lui ; fixed : un Undo les a choisis
    double deaf = 0;                                  // apres un Undo, ce qu'il annonce n'est pas un geste
    State state = opening;
    std::string error;
    double gone = 0;                                  // plus dans le montage depuis...
    juce::File file;
    fzproc::RegionOf<Link> link;                      // seulement s'il est dans son processus
    std::string linkName;
    std::atomic<bool> live { false }, missed { false };
    std::atomic<int> late { 0 };

    PluginSlot* mine() const { return in.rack->get (slot); }

    int latency() const override { return live ? late.load() : 0; }
    std::string trouble() const override { return missed ? "the plugin “" + plug->name + "” stopped answering" : std::string(); }

    void restart (bool offline) override
    {
        missed = false;
        if (! live) return;
        const Mine t (in.turn);
        PluginSlot* s = mine();
        if (s == nullptr || s->plugin == nullptr) return;
        if (s->remote == nullptr)
        {
            s->plugin->setNonRealtime (offline);
            s->plugin->reset();
            late = s->plugin->getLatencySamples();
            return;
        }
        catchUp (*s);
        if (link.data == nullptr) return;
        link.data->offline = offline;
        call (1000);
        late = link.data->latency.load();
    }
    // Un bloc muet ou deux : il rattrape un retard, et ne commencera pas par un fondu
    void catchUp (PluginSlot& s)
    {
        float l[64] {}, r[64] {};
        for (int k = 0; k < 2; ++k)
        {
            const PluginRack::Block block (*in.rack);
            s.remote->begin (in.noNotes, 64, l, r);
            s.remote->finishFx (l, r, 64, nowMs() + 500);
            std::fill (l, l + 64, 0.0f);
            std::fill (r, r + 64, 0.0f);
        }
    }
    bool call (double patience)                       // a notre petit programme ; vrai : il l'a fait
    {
        const auto want = link.data->asked.fetch_add (1) + 1;
        fzproc::wake (link.data->asked);
        for (const double end = nowMs() + patience; link.data->done.load() != want && nowMs() < end;)
            fzproc::waitChange (link.data->done, link.data->done.load(), 20);
        return link.data->done.load() == want;
    }
    // Ses reglages, sans le fermer. Pendant ce temps le son passe sans lui, et les autres ne s'arretent pas
    bool restore (const juce::MemoryBlock& data)
    {
        PluginSlot* s = mine();
        if (s == nullptr || s->plugin == nullptr) return false;
        live = false;
        bool done = false;
        {
            const Mine t (in.turn);                   // plus personne ne lui parle
            if (s->remote == nullptr) { s->plugin->setStateInformation (data.getData(), (int) data.getSize()); done = true; }
            else if (link.data != nullptr) catchUp (*s);
        }
        if (! done && link.data != nullptr && beside().replaceWithData (data.getData(), data.getSize()))
        {
            link.data->restore = true;
            done = call (5000);
            link.data->restore = false;
        }
        live = true;
        return done;
    }

    void run (const float* inL, const float* inR, float* l, float* r, int n, const Moment& now) override
    {
        const bool waits = now.until <= 0;
        if (! live || (waits && missed)) return;      // l'export est deja rate : inutile d'attendre encore
        if (waits) in.turn.take();
        else if (! in.turn.tryTake()) return;
        through (inL, inR, l, r, n, now, waits);
        in.turn.give();
    }
    void through (const float* inL, const float* inR, float* l, float* r, int n, const Moment& now, bool waits)
    {
        const PluginRack::Block block (*in.rack);     // tant qu'on est la, il n'est pas detruit
        PluginSlot* s = mine();
        if (s == nullptr || s->plugin == nullptr) return;
        static constexpr struct { int top, low; } meters[] { { 4, 4 }, { 3, 4 }, { 6, 8 } };
        const auto& m = meters[(size_t) std::clamp (now.meter, 0, 2)];
        const double bar = m.top * 4.0 / m.low;
        juce::AudioPlayHead::PositionInfo p;
        p.setBpm (now.time.bpm);
        p.setPpqPosition (now.time.quarter);
        p.setPpqPositionOfLastBarStart (std::floor (now.time.quarter / bar) * bar);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { m.top, m.low });
        p.setTimeInSamples (now.place);
        p.setTimeInSeconds ((double) now.place / in.rate);
        p.setIsPlaying (true);
        in.head.now = p;
        if (s->remote != nullptr)
        {
            const int before = s->remote->lateBlocks.load();
            s->remote->begin (in.noNotes, n, inL, inR);
            s->remote->finishFx (l, r, n, waits ? nowMs() + kPatience : now.until);
            if (waits && (s->remote->lateBlocks.load() != before || ! s->remote->running())) missed = true;
        }
        else
        {
            const int channels = s->buffer.getNumChannels();
            s->buffer.clear (0, n);
            s->buffer.copyFrom (0, 0, inL, n);
            if (channels > 1) s->buffer.copyFrom (1, 0, inR, n);
            juce::AudioBuffer<float> view (s->buffer.getArrayOfWritePointers(), channels, n);
            s->midi.clear();
            s->plugin->processBlock (view, s->midi);
            const bool mono = channels < 2 || s->plugin->getTotalNumOutputChannels() < 2;
            std::copy_n (view.getReadPointer (0), n, l);
            std::copy_n (view.getReadPointer (mono ? 0 : 1), n, r);
        }
        float sum = 0;
        for (int i = 0; i < n; ++i) sum += l[i] + r[i];
        if (! std::isfinite (sum)) { std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); }                       // un plugin casse ne casse pas le reste
    }
};

PluginDock& PluginDock::get()
{
    static auto* dock = new PluginDock;               // jamais detruit : certains plugins plantent en se fermant
    return *dock;
}
PluginDock::PluginDock() : in (std::make_unique<Inside>())
{
    in->folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fuzzy-editor-" + juce::Uuid().toString());
    findPlugged = [this] (const edit::Effect& e) { return std::static_pointer_cast<Plugged> (find (e.id)); };
}
PluginDock::~PluginDock() = default;
std::shared_ptr<PluginDock::One> PluginDock::find (int effect) const { const auto i = in->all.find (effect); return i == in->all.end() ? nullptr : i->second; }

void PluginDock::setRules (const std::string& helper, bool own, const std::vector<std::string>& inside)
{
    in->helper = helper;
    in->own = own;
    in->inside.clear();
    for (const auto& n : inside) in->inside.add (read (n));
}

void PluginDock::open (const edit::Effect& e, double rate)
{
    auto one = std::make_shared<One> (*in);
    one->id = e.id;
    one->plug = e.plug;
    one->given = one->asked = e.state;
    in->all[e.id] = one;
    in->ready_();
    const auto fail = [&] (const juce::String& why) { one->state = failed; one->error = write (why); };
    std::set<int> taken;
    for (const auto& [id, o] : in->all) taken.insert (o->slot);
    for (int s = PluginRack::kSounds; s < PluginRack::kSlots && one->slot < 0; ++s) if (! taken.contains (s) && ! in->rack->has (s)) one->slot = s;
    if (one->slot < 0) return fail ("too many plugins");

    auto what = juce::XmlDocument::parse (read (locate ? locate (*e.plug) : e.plug->xml));
    juce::PluginDescription d;
    if (what == nullptr || ! d.loadFromXml (*what)) return fail ("its description cannot be read");
    juce::XmlElement root ("FUZZYPLUGIN");
    root.setAttribute ("name", d.name);
    if (in->rack->isSeparate (d))
    {
        one->linkName = fzproc::newName();
        if (one->link.create (one->linkName)) root.setAttribute ("link", read (one->linkName));
    }
    else
    {
        insideSeen = true;
       #if JUCE_MAC
        ::setenv ("FUZZY_ENGINE_DOCK", "1", 1);       // sinon le code du moteur retire notre icone du Dock
       #endif
    }
    root.addChildElement (what.release());
    root.createNewChildElement ("STATE")->addTextElement (e.state != nullptr ? read (*e.state) : juce::String());
    in->folder.createDirectory();
    one->file = in->folder.getChildFile ("plugin " + juce::String (++in->files) + ".fzplugin");
    if (! root.writeTo (one->file)) return fail ("no room on the disk");
    juce::String name;
    bool later = false;
    const auto error = in->rack->openSoon (one->slot, one->file, rate, kBlock, name, later);
    if (later) return;                                // tick() dira quand il est pret
    if (error.isNotEmpty()) return fail (error);
    PluginSlot* s = in->rack->get (one->slot);
    s->plugin->setPlayHead (&in->head);
    one->state = ready;
    one->late = s->plugin->getLatencySamples();
    one->live = true;
    one->settling = true;
}

void PluginDock::follow (const edit::Song& song)
{
    std::map<int, const edit::Effect*> wanted;
    const auto look = [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.isPlugin()) wanted[e.id] = &e; };
    edit::eachChain (song, look);
    if (wanted.empty() && in->all.empty()) return;
    const double rate = song.rate();
    if (! in->all.empty() && std::abs (rate - in->rate) > 0.5)
    {
        const Mine t (in->turn);
        in->rack->reprepare (rate, kBlock);
    }
    in->rate = rate;
    for (const auto& [id, one] : in->all)
    {
        if (wanted.contains (id)) one->gone = 0;
        else if (one->gone <= 0) { one->gone = nowMs(); in->rack->closeEditor (one->slot); }
    }
    for (const auto& [id, e] : wanted) if (find (id) == nullptr) open (*e, rate);
}
void PluginDock::closeAll()
{
    for (const auto& [id, one] : in->all) { one->live = false; in->rack->clear (one->slot); }
    in->all.clear();
}
void PluginDock::shutDown()
{
    closeAll();
    if (insideSeen) (void) in->rack.release();        // un plugin qui se decharge mal ferait planter l'appli : on le laisse
    else in->rack.reset();                            // chacun s'arrete quand sa prise se ferme
    in->folder.deleteRecursively();
}

PluginDock::State PluginDock::state (int effect) const { const auto one = find (effect); return one == nullptr ? none : one->state; }
std::string PluginDock::error (int effect) const { const auto one = find (effect); return one == nullptr ? std::string() : one->error; }
bool PluginDock::opening_() const { return std::any_of (in->all.begin(), in->all.end(), [] (const auto& x) { return x.second->state == opening; }); }

void PluginDock::again (int effect)
{
    const auto one = find (effect);
    if (one == nullptr) return;
    edit::Effect e;
    e.id = effect;
    e.kind = edit::kPlugin;
    e.plug = one->plug;
    e.state = one->given;
    if (auto* r = in->rack->remoteAt (one->slot); ! one->fixed && r != nullptr && r->lastSettings().getSize() > 0)                 // plus recents que ceux du montage
        e.state = std::make_shared<const std::string> (write (r->lastSettings().toBase64Encoding()));
    one->live = false;
    in->rack->clear (one->slot);
    in->all.erase (effect);
    open (e, in->rate);
    if (const auto now = find (effect)) now->changed = true;
}
void PluginDock::openAgain()
{
    std::vector<int> ids;
    for (const auto& [id, one] : in->all) ids.push_back (id);
    for (int id : ids) again (id);
}

std::vector<PluginDock::News> PluginDock::tick()
{
    std::vector<News> news;
    if (in->rack == nullptr) return news;
    auto& rack = *in->rack;
    if (in->all.empty() && rack.retiredCount() == 0) return news;
   #if ! JUCE_MAC
    if (insideSeen) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);      // sur Mac, la boucle de l'appli s'en charge
   #endif
    const auto at = [this] (int slot) -> One* { for (const auto& [id, one] : in->all) if (one->slot == slot) return one.get(); return nullptr; };
    int slot = 0, index = 0;
    juce::String name, error;
    while (rack.takeOpened (slot, name, error, in->rate, kBlock))
    {
        One* one = at (slot);
        if (one == nullptr) continue;
        if (error.isNotEmpty()) { one->state = failed; one->error = write (error); news.push_back ({ one->id, notOpened }); continue; }
        PluginSlot* s = rack.get (slot);
        s->plugin->setPlayHead (&in->head);
        s->remote->saveMs = 5000;
        one->state = ready;
        one->live = true;
        one->settling = s->remote->copySoon();        // sans attendre : il ouvre peut-etre sa fenetre
        one->restart (false);
        news.push_back ({ one->id, opened });
    }
    while (rack.takeCrashed (slot, name))
        if (One* one = at (slot)) { one->live = false; one->state = crashed; one->error = "stopped working"; news.push_back ({ one->id, stopped }); }
    while (rack.takeTouched (slot, index))
        if (One* one = at (slot)) 
        {
            one->changed = true;
            if (nowMs() < one->deaf) continue;
            one->turned = true;
            news.push_back ({ one->id, touched });
        }
    for (const auto& [id, one] : in->all)
    {
        if (! one->live) continue;
        if (one->settling)
        {
            PluginSlot* mine = rack.get (one->slot);
            bool ok = true, over = mine == nullptr || mine->plugin == nullptr;
            juce::MemoryBlock data;
            if (! over && mine->remote == nullptr) { mine->plugin->getStateInformation (data); over = true; }
            else if (! over && (over = mine->remote->takeCopy (ok))) data = mine->remote->lastSettings();
            if (over) one->settling = false;
            if (over && ok && data.getSize() > 0 && ! one->turned)
            {
                one->given = std::make_shared<const std::string> (write (data.toBase64Encoding()));
                one->known = true;
                news.push_back ({ id, settled });
            }
        }
        if (windowOpen (id)) one->changed = true;     // un preset choisi dans sa fenetre ne previent pas toujours
        const PluginSlot* s = rack.get (one->slot);
        const int late = one->link.data != nullptr ? one->link.data->latency.load() : s != nullptr && s->plugin != nullptr ? s->plugin->getLatencySamples() : 0;
        if (late != one->late) { one->late = late; news.push_back ({ id, moved }); }
    }
    for (auto i = in->all.begin(); i != in->all.end();)
    {
        const bool over = i->second->gone > 0 && nowMs() - i->second->gone > 60000;
        if (over) { i->second->live = false; rack.clear (i->second->slot); }
        i = over ? in->all.erase (i) : std::next (i);
    }
    rack.freeRetired();
    return news;
}

bool PluginDock::capture (edit::Song& song)
{
    bool any = false;
    const auto look = [&] (std::vector<edit::Effect>& list)
    {
        for (edit::Effect& e : list)
        {
            const auto one = e.isPlugin() ? find (e.id) : nullptr;
            if (one == nullptr || one->state != ready) continue;
            if (! one->changed && e.state == one->given) continue;
            if (! one->changed && one->known)         // rien n'a bouge depuis qu'il les a donnes
            {
                any |= e.state == nullptr || *e.state != *one->given;
                e.state = one->given;
                continue;
            }
            PluginSlot* s = in->rack->get (one->slot);
            if (s == nullptr || s->plugin == nullptr) continue;
            juce::MemoryBlock data;
            if (s->remote == nullptr) s->plugin->getStateInformation (data);
            else if (! s->remote->fetchState (data)) continue;                          // il ne repond pas : on garde les derniers connus
            auto text = write (data.toBase64Encoding());
            one->changed = false;
            one->known = true;
            if (one->given == nullptr || *one->given != text) one->given = std::make_shared<const std::string> (std::move (text));
            if (e.state == nullptr || *e.state != *one->given) any = true;
            e.state = one->given;
        }
    };
    edit::eachChain (song, look);
    return any;
}

bool PluginDock::takeTurned (int effect) { const auto one = find (effect); return one != nullptr && std::exchange (one->turned, false); }
void PluginDock::settle (edit::Song& song) const
{
    edit::eachChain (song, [this] (std::vector<edit::Effect>& list)
    {
        for (edit::Effect& e : list)
            if (const auto one = e.isPlugin() ? find (e.id) : nullptr; one != nullptr && one->known && (e.state == nullptr || (one->asked != nullptr && *e.state == *one->asked))) e.state = one->given;
    });
}
void PluginDock::setState (int effect, const std::shared_ptr<const std::string>& state)
{
    const auto one = find (effect);
    if (one == nullptr || state == nullptr || (! one->changed && one->given != nullptr && *one->given == *state)) return;
    const bool ready_ = one->state == ready;
    one->given = state;
    one->changed = one->turned = one->settling = false;
    one->known = ready_;
    one->fixed = true;
    if (! ready_) return;                             // « Restart » l'ouvrira avec ceux-la
    juce::MemoryBlock data;
    const bool good = data.fromBase64Encoding (read (*state)) && one->restore (data);
    one->deaf = nowMs() + 700;
    if (! good) return again (effect);                // il n'a pas repondu : on le rouvre avec
    one->fixed = false;
}

void PluginDock::showWindow (int effect, const std::string& title)
{
   #if JUCE_LINUX
    if (std::getenv ("DISPLAY") == nullptr) return;   // sans ecran (tests), la fenetre ferait tomber le plugin
   #endif
    if (const auto one = find (effect); one != nullptr && one->state != failed && one->state != crashed) in->rack->openEditor (one->slot, read (title));
}
bool PluginDock::windowOpen (int effect) const
{
    const auto one = find (effect);
    if (one == nullptr) return false;
    if (auto* r = in->rack->remoteAt (one->slot)) return r->windowOpen();
    return in->rack->editorIsOpen (one->slot);
}
int PluginDock::params (int effect) const { const auto one = find (effect); return one == nullptr || one->state != ready ? 0 : std::max (0, in->rack->paramCount (one->slot)); }
bool PluginDock::param (int effect, int index, Param& out) const
{
    const auto one = find (effect);
    PluginRack::ParamInfo i;
    if (one == nullptr || one->state != ready || ! in->rack->paramInfo (one->slot, index, i)) return false;
    out = { write (i.name), write (i.text), i.value, i.steps };
    return true;
}
bool PluginDock::setParam (int effect, int index, float value)
{
    const auto one = find (effect);
    if (one == nullptr || one->state != ready) return false;
    one->changed = one->turned = true;
    return in->rack->setParam (one->slot, index, value);
}
void PluginDock::crashForTests (int effect) { if (const auto one = find (effect)) in->rack->crashNow (one->slot); }

// ------------------------------------------------------------------------------------------------ le petit programme
namespace
{
// Dans le processus du plugin : repond a Link, sur le fil principal, entre deux blocs
struct Answer : juce::Thread, juce::Timer
{
    Answer (PluginRack& r, const std::string& name, const juce::File& f) : juce::Thread ("Fuzzy plugin link"), rack (r), state (f)
    {
        if (! link.open (name)) return;
        startThread();
        startTimer (100);
    }
    void run() override
    {
        for (auto last = link.data->asked.load();;)
        {
            if (! fzproc::waitChange (link.data->asked, last, 200)) continue;
            last = link.data->asked.load();
            juce::MessageManager::callAsync ([this, last] { clean (last); });
        }
    }
    void timerCallback() override { if (auto* s = rack.get (0)) link.data->latency = s->plugin->getLatencySamples(); }
    void clean (std::uint32_t n)
    {
        if (auto* s = rack.get (0))
        {
            if (juce::MemoryBlock data; link.data->restore.exchange (false) && state.loadFileAsData (data)) s->plugin->setStateInformation (data.getData(), (int) data.getSize());
            s->plugin->setNonRealtime (link.data->offline);
            s->plugin->reset();
            link.data->latency = s->plugin->getLatencySamples();
        }
        link.data->done = n;
        fzproc::wake (link.data->done);
    }
    PluginRack& rack;
    const juce::File state;
    fzproc::RegionOf<Link> link;
};
}

int pluginHelper (int argc, char** argv)
{
    ::unsetenv ("FUZZY_ENGINE_DOCK");
    const auto arg = [&] (const char* name) -> juce::String { for (int i = 1; i + 1 < argc; ++i) if (juce::String (argv[i]) == name) return juce::String::fromUTF8 (argv[i + 1]); return {}; };
    juce::ScopedJuceInitialiser_GUI gui;
    if (const auto list = arg ("--scan-plugins"); list.isNotEmpty())
    {
        const int code = scanPlugins (juce::File (list), arg ("--plugin-formats"), arg ("--plugin-paths"));
        std::fflush (stdout);
        std::_Exit (code);                            // certains plugins plantent en se dechargeant
    }
    if (const auto memory = arg ("--plugin-process"); memory.isNotEmpty() && argc > 3)
    {
       #if JUCE_MAC                                   // macOS ne doit pas le ralentir quand sa fenetre est cachee
        const auto info = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend) (objc_getClass ("NSProcessInfo"), sel_registerName ("processInfo"));
        const auto why = reinterpret_cast<id (*) (Class, SEL, const char*)> (objc_msgSend) (objc_getClass ("NSString"), sel_registerName ("stringWithUTF8String:"), "Plugin sound");
        const auto activity = reinterpret_cast<id (*) (id, SEL, unsigned long long, id)> (objc_msgSend) (info, sel_registerName ("beginActivityWithOptions:reason:"), 0xFF00FFFFFFULL, why);
        reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (activity, sel_registerName ("retain"));
       #endif
        const juce::File file (juce::String::fromUTF8 (argv[3]));
        PluginProcess::run (memory, file, [file] (PluginRack& rack)
        {
            if (extraFormats) extraFormats (rack.formats);
            if (const auto xml = juce::XmlDocument::parse (file); xml != nullptr && xml->hasAttribute ("link")) new Answer (rack, xml->getStringAttribute ("link").toStdString(), file.withFileExtension ("state"));
        });
    }
    return 2;
}
}
