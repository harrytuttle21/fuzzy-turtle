// fuzzy : les effets maison (libs/fuzzy-audio) presentes au moteur comme des plugins (FX1, 28/12/2026). Meme fichier .fzplugin,
// memes emplacements, memes messages que les VST3 / AU : le projet, les scenes, les bus, l'export et la page PARAMS de la
// Maschine marchent donc tels quels. Format « Fuzzy » : jamais cherches (la liste est dans l'appli), jamais dans un processus
// a part (notre code, tres leger). Licence : GPLv3.
#pragma once

#include <fuzzy/effects.h>
#include <fuzzy/live.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <complex>

namespace fuzzyfx
{
constexpr const char* kFormat = "Fuzzy";
inline bool isBuiltIn (const juce::PluginDescription& d) { return d.pluginFormatName == kFormat; }

// SC1 : les noms des groupes et des pads, envoyes par l'appli (pour la liste Side-chain). Fil principal seulement
struct Places
{
    std::array<juce::String, 16> groups;             // « A DRUMS »
    std::array<juce::String, 256> pads;              // vide : rien sur ce pad
    unsigned version = 0;
    juce::String group (int g) const { return groups[(size_t) g].isNotEmpty() ? groups[(size_t) g] : juce::String (fzfx::comp::groupLetter (g)); }
    bool used (int g) const
    {
        for (int p = 0; p < 16; ++p) if (pads[(size_t) (g * 16 + p)].isNotEmpty()) return true;
        return false;
    }
    juce::String text (int key) const                // « A-01 Kick », « A DRUMS (all) »
    {
        namespace c = fzfx::comp;
        const int g = c::keyGroup (key), p = c::keyPad (key);
        if (g < 0) return c::keyText (key);
        if (p == 0) return group (g) + " (all)";
        return (juce::String (c::keyText (key)) + " " + pads[(size_t) (g * 16 + p - 1)]).trimEnd();
    }
};
inline Places& places() { static Places p; return p; }

// Un reglage, de 0 a 1. Ecrit par la fenetre, la Maschine ou le projet ; lu par le moteur audio
struct Knob final : juce::AudioPluginInstance::HostedParameter
{
    Knob (const fzfx::Spec& s, int i) : spec (s), index (i), value (s.params[(size_t) i].start), home (s.params[(size_t) i].start) {}
    const fzfx::Param& about() const { return spec.params[(size_t) index]; }
    float getValue() const override { return value.load(); }
    void setValue (float v) override { value.store (snapped (v)); }
    float snapped (float v) const
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        const int n = about().steps;
        return n > 1 ? std::round (v * (float) (n - 1)) / (float) (n - 1) : v;
    }
    float getDefaultValue() const override { return home; }
    juce::String getName (int length) const override { return juce::String (about().name).substring (0, length); }
    juce::String getLabel() const override { return {}; }
    juce::String getText (float v, int length) const override { return say (snapped (v)).substring (0, std::max (length, 12)); }
    juce::String getCurrentValueAsText() const override { return say (value.load()); }
    juce::String say (float v) const { return about().place ? places().text (fzfx::comp::key (v)) : juce::String (spec.text (index, v)); }
    float getValueForText (const juce::String& t) const override { return t.getFloatValue(); }
    int getNumSteps() const override { return about().steps > 1 ? about().steps : juce::AudioProcessor::getDefaultNumParameterSteps(); }
    bool isDiscrete() const override { return about().steps > 1; }
    juce::String getParameterID() const override { return about().id; }
    const fzfx::Spec& spec;
    const int index;
    std::atomic<float> value;
    float home;                                      // le depart (double-clic) : celui de l'effet, sauf Mix sur un bus
};

class Effect final : public juce::AudioPluginInstance
{
public:
    explicit Effect (const fzfx::Spec& s)
        : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())),
          spec (s), core (s.make())
    {
        for (int i = 0; i < (int) s.params.size(); ++i)
        {
            auto k = std::make_unique<Knob> (s, i);
            knobs.push_back (k.get());
            if (s.params[(size_t) i].place) keyKnob = k.get();
            addHostedParameter (std::move (k));
        }
        core->prepare (48000);
    }

    const fzfx::Spec& spec;
    std::unique_ptr<fzfx::Core> core;
    std::vector<Knob*> knobs;
    juce::String presetName = "Default";             // fil principal
    // BYP1, fil principal : coupe ou non (dit par le rack a chaque tour), et le bouton Bypass de la fenetre vient d'etre presse
    // (c'est l'appli qui coupe : le meme reglage que dans le Mixer, garde dans le projet)
    bool cut = false, cutAsked = false;
    // Coupe ou rallume en jouant : un fondu d'un bloc. (Delay, Reverb : leur queue finit ; Maximizer : a son propre fondu)
    bool fades() const { return ! spec.instrument && spec.mix < 0 && core->latency() == 0; }
    const Knob* keyKnob = nullptr;                   // SC1 : Side-chain
    int key() const { return keyKnob != nullptr ? fzfx::comp::key (keyKnob->value.load (std::memory_order_relaxed)) : 0; }

    void applyPreset (int i)
    {
        const auto& p = spec.presets[(size_t) juce::jlimit (0, (int) spec.presets.size() - 1, i)];
        for (size_t k = 0; k < knobs.size() && k < p.values.size(); ++k)
            if (! free (k))
                knobs[k]->setValue (p.values[k]);    // sans « touche » : LEARN attend un vrai geste
        presetName = p.name;
    }
    bool free (size_t k) const { return (int) k == spec.mix || spec.params[k].listening || spec.params[k].place; }   // les presets n'y touchent pas
    int presetIndex() const
    {
        for (size_t i = 0; i < spec.presets.size(); ++i)
            if (presetName == spec.presets[i].name)
                return (int) i;
        return -1;
    }
    bool presetChanged() const                       // un reglage a bouge depuis
    {
        const int i = presetIndex();
        if (i < 0) return true;
        const auto& v = spec.presets[(size_t) i].values;
        for (size_t k = 0; k < knobs.size() && k < v.size(); ++k)
            if (! free (k) && std::abs (knobs[k]->value.load() - knobs[k]->snapped (v[k])) > 1.0e-4f)
                return true;
        return false;
    }

    // FX2 : Delay et Reverb poses sur un bus partent de 100 % d'effet : le son d'origine passe deja ailleurs
    void placedOnBus()
    {
        if (spec.mix >= 0)
        {
            knobs[(size_t) spec.mix]->home = 1.0f;
            knobs[(size_t) spec.mix]->setValue (1.0f);
        }
    }
    void prepareToPlay (double sampleRate, int) override { core->prepare (sampleRate > 0 ? sampleRate : 48000.0); core->noteCount = 0; setLatencySamples (core->latency()); }
    void releaseResources() override {}
    void reset() override {}
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const int n = audio.getNumSamples();
        if (spec.instrument) take (midi);
        if (audio.getNumChannels() < 1 || n < 1)
            return;
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < knobs.size() && i < v.size(); ++i)
            v[i] = knobs[i]->value.load (std::memory_order_relaxed);
        fzfx::SongTime time;
        time.bpm = lastBpm;
        if (auto* head = getPlayHead())
            if (const auto p = head->getPosition())
            {
                time.bpm = lastBpm = juce::jlimit (20.0, 999.0, p->getBpm().orFallback (lastBpm));
                time.quarter = p->getPpqPosition().orFallback (0.0);
                time.playing = p->getIsPlaying() && p->getPpqPosition().hasValue();
            }
        float* l = audio.getWritePointer (0);
        float* r = audio.getNumChannels() > 1 ? audio.getWritePointer (1) : l;
        if (r == l && n <= (int) spare.size())       // mono : deux copies, une seule rendue
        {
            std::copy (l, l + n, spare.begin());
            r = spare.data();
        }
        core->process (l, r, n, v.data(), time);
        if (! std::isfinite (l[n - 1]) || ! std::isfinite (r[n - 1]))   // un effet d'avant a envoye n'importe quoi : on repart de zero
        {
            audio.clear();
            core->prepare (getSampleRate() > 0 ? getSampleRate() : 48000.0);
        }
    }

    void fillInPluginDescription (juce::PluginDescription& d) const override { d = describe (spec); }
    static juce::PluginDescription describe (const fzfx::Spec& s)
    {
        juce::PluginDescription d;
        d.name = d.descriptiveName = s.name;
        d.pluginFormatName = kFormat;
        d.category = s.instrument ? "Instrument" : "Fx";
        d.isInstrument = s.instrument;
        d.manufacturerName = "Fuzzy Turtle Software";
        d.version = "1";
        d.fileOrIdentifier = s.id;
        d.uniqueId = d.deprecatedUid = juce::String (s.id).hashCode();
        d.numInputChannels = s.instrument ? 0 : 2;
        d.numOutputChannels = 2;
        return d;
    }
    const juce::String getName() const override { return spec.name; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return spec.instrument; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // Le projet : chaque reglage par son nom. Un reglage inconnu (version plus recente) est laisse, un absent garde son depart
    void getStateInformation (juce::MemoryBlock& out) override
    {
        juce::XmlElement x ("FUZZYFX");
        x.setAttribute ("id", spec.id);
        x.setAttribute ("preset", presetName);
        for (const auto* k : knobs)
            x.setAttribute (juce::Identifier (juce::String ("p_") + k->about().id), (double) k->value.load());
        copyXmlToBinary (x, out);
    }
    void setStateInformation (const void* data, int size) override
    {
        const auto x = getXmlFromBinary (data, size);
        if (x == nullptr || ! x->hasTagName ("FUZZYFX"))
            return;
        presetName = x->getStringAttribute ("preset", "Default");
        for (auto* k : knobs)
            if (! k->about().listening)              // (Same Level : juste pour ecouter)
                k->setValue ((float) x->getDoubleAttribute (juce::Identifier (juce::String ("p_") + k->about().id), (double) k->home));
    }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void take (const juce::MidiBuffer& midi)         // SY1 : les notes de ce bloc, pour le synthe
    {
        int k = 0;
        for (const auto item : midi)
        {
            const auto m = item.getMessage();
            fzfx::Note note;
            note.at = item.samplePosition;
            note.note = m.isNoteOnOrOff() ? m.getNoteNumber() : -1;
            if (m.isNoteOn()) { note.kind = fzfx::Note::On; note.level = (float) m.getVelocity() / 127.0f; }
            else if (m.isNoteOff()) note.kind = fzfx::Note::Off;
            else if (m.isAllNotesOff()) note.kind = fzfx::Note::Quiet;
            else if (m.isAllSoundOff()) note.kind = fzfx::Note::Kill;
            else continue;
            if (k == (int) core->notes.size())       // jamais vu : plus de 256 dans un bloc ; les dernieres comptent (des fins de note)
            {
                std::move (core->notes.begin() + 1, core->notes.end(), core->notes.begin());
                --k;
            }
            core->notes[(size_t) k++] = note;
        }
        core->noteCount = k;
    }
    double lastBpm = 120;
    std::array<float, 8192> spare {};
};

inline std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription& d, double sampleRate, int block, juce::String& error)
{
    const auto* s = fzfx::find (d.fileOrIdentifier.toStdString());
    if (s == nullptr)
    {
        error = "this Fuzzy plugin is not in this version of DAW Pulses: install the latest one";
        return {};
    }
    auto made = std::make_unique<Effect> (*s);
    made->setPlayConfigDetails (s->instrument ? 0 : 2, 2, sampleRate, block);
    return made;
}

// ------------------------------------------------------------------------------------------------ la fenetre
namespace look
{
inline const juce::Colour kBar { 0xff141418 }, kPanel { 0xff1c1c22 }, kLower { 0xff202028 }, kLine { 0xff2c2c36 }, kRing { 0xff3a3a44 }, kText { 0xfff0f0f5 },
                          kSoft { 0xffb4b4c0 }, kGrey { 0xff8a8a94 }, kOrange { 0xfffc8c28 };
inline juce::Font font (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
}

// Un bouton a tourner : glisser (300 points pour toute la course, cinq fois plus fin avec Shift), molette, double-clic = depart
class Dial final : public juce::Component
{
public:
    explicit Dial (Knob& k) : knob (k)
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTitle (k.about().name);
    }
    static constexpr float kTravel = 300.0f;
    void paint (juce::Graphics& g) override
    {
        const float v = shown = knob.value.load();
        g.setColour (look::kSoft);
        g.setFont (look::font (14.0f));
        g.drawText (label.isNotEmpty() ? label : juce::String (knob.about().name), 0, 0, getWidth(), 18, juce::Justification::centred);
        const float size = (float) std::min (getWidth(), 76);
        const auto ring = juce::Rectangle<float> (((float) getWidth() - size) / 2, 24, size, size).reduced (6);
        constexpr float from = -2.35619f, whole = 4.71239f;   // de -135 a +135 degres
        const auto arc = [&] (float a, float b, juce::Colour c)
        {
            juce::Path p;
            p.addCentredArc (ring.getCentreX(), ring.getCentreY(), ring.getWidth() / 2, ring.getHeight() / 2, 0, from + whole * a, from + whole * b, true);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        arc (0, 1, look::kRing);
        const float start = knob.about().centred ? 0.5f : 0.0f;
        if (std::abs (v - start) > 0.004f)
            arc (std::min (start, v), std::max (start, v), look::kOrange);
        g.setColour (look::kLine);
        g.fillEllipse (ring.reduced (9));
        const float angle = from + whole * v;
        const auto tip = [&] (float r) { return ring.getCentre().getPointOnCircumference (r, angle); };
        g.setColour (look::kText);
        g.drawLine ({ tip (ring.getWidth() * 0.10f), tip (ring.getWidth() * 0.27f) }, 3.0f);
        g.setFont (look::font (15.0f, true));
        g.drawText (instead.isNotEmpty() ? instead : knob.getCurrentValueAsText(), 0, (int) (24 + size + 4), getWidth(), 20, juce::Justification::centred);
    }
    int index() const { return knob.index; }
    void refresh() { if (std::abs (knob.value.load() - shown) > 1.0e-5f) repaint(); }
    void name (const juce::String& t) { label = t; }   // EQ : « Gain » au lieu de « Mid 1 Gain »
    void say (const juce::String& t) { if (t != instead) { instead = t; repaint(); } }   // Hold, Freeze : le reglage ne compte plus

    void mouseDown (const juce::MouseEvent& e) override
    {
        at = knob.value.load();
        lastPos = e.position;
        knob.beginChangeGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto d = e.position - lastPos;
        lastPos = e.position;
        turn ((d.x - d.y) / (e.mods.isShiftDown() ? 5.0f * kTravel : kTravel));
    }
    void mouseUp (const juce::MouseEvent&) override { knob.endChangeGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { knob.setValueNotifyingHost (at = knob.home); repaint(); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = (w.isReversed ? -1.0f : 1.0f) * (std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : -w.deltaX);
        if (std::abs (d) < 1.0e-6f) return;
        if (std::abs (at - knob.value.load()) > 0.5f / (float) std::max (2, knob.about().steps)) at = knob.value.load();
        knob.beginChangeGesture();
        turn (d * (e.mods.isShiftDown() ? 0.04f : 0.2f));
        knob.endChangeGesture();
    }

private:
    void turn (float d)                              // `at` garde la place exacte : un reglage a crans avance aussi par petits gestes
    {
        at = juce::jlimit (0.0f, 1.0f, at + d);
        if (const float v = knob.snapped (at); std::abs (v - knob.value.load()) > 1.0e-6f)
        {
            knob.setValueNotifyingHost (v);
            repaint();
        }
    }
    Knob& knob;
    juce::String instead, label;
    float at = 0, shown = -1;
    juce::Point<float> lastPos;
};

class Button final : public juce::Component
{
public:
    Button (juce::String t, std::function<void()> f) : text (std::move (t)), click (std::move (f)) { setTitle (text); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (on ? look::kOrange : over ? look::kRing : look::kLine);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (on ? look::kBar : look::kText);
        g.setFont (look::font (14.5f, on));
        g.drawFittedText (text, getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
    }
    void set (bool isOn, const juce::String& t = {})
    {
        if (isOn == on && (t.isEmpty() || t == text)) return;
        on = isOn;
        if (t.isNotEmpty()) text = t;
        repaint();
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { click(); }
    juce::String text;
    bool on = false;

private:
    bool over = false;
    std::function<void()> click;
};

// SC1 : le bouton qui dit le son choisi, avec sa petite fleche
class SourceButton final : public juce::Component
{
public:
    explicit SourceButton (std::function<void()> f) : click (std::move (f)) { setTitle ("Side-chain"); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (on ? look::kOrange : isMouseOver() ? look::kRing : look::kLine);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (on ? look::kBar : look::kText);
        g.setFont (look::font (15.0f, true));
        g.drawText (text, 12, 0, getWidth() - 40, getHeight(), juce::Justification::centredLeft);
        juce::Path arrow;
        const float x = (float) getWidth() - 20, y = (float) getHeight() / 2 - 3;
        arrow.addTriangle (x, y, x + 10, y, x + 5, y + 7);
        g.fillPath (arrow);
    }
    void set (bool isOn, const juce::String& t) { if (isOn != on || t != text) { on = isOn; text = t; repaint(); } }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { click(); }
    juce::String text = "Off";
    bool on = false;

private:
    std::function<void()> click;
};

// SC1 : la liste des sons qui peuvent declencher : les groupes a gauche, les pads du groupe a droite. Seulement ceux qui ont un
// son (et celui qui est choisi). Elle couvre la fenetre : un clic a cote la ferme.
class SourceList final : public juce::Component
{
public:
    std::function<void (int)> chosen;                // -1 : fermer
    void open (int current)
    {
        now = current;
        shown = fzfx::comp::keyGroup (current);
        layOut();
        if (shown < 0 && ! groups.empty()) { shown = groups.front(); layOut(); }
        setVisible (true);
        toFront (false);
    }
    void refresh() { if (isVisible() && version != places().version) layOut(); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (look::kBar);
        g.fillRoundedRectangle (panel.toFloat(), 8.0f);
        g.setColour (juce::Colour (0xff55555f));
        g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (look::kLine);
        g.fillRect (split, panel.getY() + 8, 1, panel.getHeight() - 16);
        g.setFont (look::font (14.0f));
        for (const auto& r : rows)
        {
            const bool mine = r.key == now;
            g.setColour (mine ? look::kOrange : r.at.contains (getMouseXYRelative()) || (r.group >= 0 && r.group == shown) ? look::kLine : look::kBar);
            g.fillRoundedRectangle (r.at.toFloat(), 5.0f);
            g.setColour (mine ? look::kBar : look::kText);
            g.drawText (r.text, r.at.reduced (10, 0), juce::Justification::centredLeft);
        }
    }
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! panel.contains (e.getPosition())) { chosen (-1); return; }
        for (const auto& r : rows)
            if (r.at.contains (e.getPosition()))
            {
                if (r.group >= 0) { shown = r.group; layOut(); }
                else chosen (r.key);
                return;
            }
    }
    struct Row { juce::String text; int key, group; juce::Rectangle<int> at; };   // group >= 0 : montre ses pads ; sinon choisit `key`
    std::vector<Row> rows;
    juce::Rectangle<int> panel;
    int shown = -1;

private:
    void layOut()
    {
        namespace c = fzfx::comp;
        const auto& all = places();
        version = all.version;
        groups.clear();
        bool known = false;
        for (int g = 0; g < 16; ++g) known |= all.used (g);
        for (int g = 0; g < 16; ++g)
            if (all.used (g) || g == c::keyGroup (now) || ! known) groups.push_back (g);
        std::vector<int> pads { 0 };
        for (int p = 1; p <= 16 && shown >= 0; ++p)
            if (all.pads[(size_t) (shown * 16 + p - 1)].isNotEmpty() || (shown == c::keyGroup (now) && p == c::keyPad (now)) || ! known) pads.push_back (p);
        constexpr int high = 29, lines = 9, groupWide = 128, padWide = 160;
        const auto columns = [] (size_t count) { return (int) (count + lines - 1) / lines; };
        const int left = columns (groups.size() + 1), right = columns (pads.size()), wide = 24 + left * groupWide + right * padWide;
        panel = { 700 - wide, 114, wide, lines * high + 16 };
        split = panel.getX() + 12 + left * groupWide;
        rows.clear();
        const auto cell = [&] (int x, int i, int w) { return juce::Rectangle<int> (x + i / lines * w, panel.getY() + 8 + i % lines * high, w - 6, high - 3); };
        rows.push_back ({ "Off", 0, -1, cell (panel.getX() + 8, 0, groupWide) });
        for (size_t i = 0; i < groups.size(); ++i)
            rows.push_back ({ all.group (groups[i]), -1, groups[i], cell (panel.getX() + 8, (int) i + 1, groupWide) });
        for (size_t i = 0; i < pads.size() && shown >= 0; ++i)
            rows.push_back ({ pads[i] == 0 ? juce::String ("Whole group") : juce::String (pads[i]) + "  " + all.pads[(size_t) (shown * 16 + pads[i] - 1)], c::keyOf (shown, pads[i]), -1, cell (split + 8, (int) i, padWide) });
        repaint();
    }
    std::vector<int> groups;
    int now = 0, split = 0;
    unsigned version = 0;
};

namespace q = fzfx::eq;
namespace s1 = fzfx::bass;
namespace s2 = fzfx::poly;

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Effect& e) : juce::AudioProcessorEditor (e), fx (e)
    {
        const juce::String id = e.spec.id;
        kind = id.endsWith ("compressor") ? Comp : id.endsWith ("transient") ? Trans : id.endsWith ("filter") ? Filt : id.endsWith ("delay") ? Echo : id.endsWith ("reverb") ? Verb : id.endsWith ("eq") ? Equal : id.endsWith ("bass") ? Synth : id.endsWith ("synth") ? Poly : Maxi;
        add (previous, "<", [this] { stepPreset (-1); });
        add (preset, "", [this] { presetMenu(); });
        add (next, ">", [this] { stepPreset (1); });
        if (! e.spec.instrument)
            add (bypass, "Bypass", [this] { fx.cutAsked = true; });
        for (auto* k : fx.knobs)
            if (! (kind == Comp && k->index == fzfx::comp::Key) && ! (kind == Trans && k->index == fzfx::trans::SoftClip) && ! (kind == Filt && k->index == fzfx::filt::Type) && ! ((kind == Echo || kind == Verb) && k->index > fzfx::delay::Mix) && ! (kind == Maxi && k->index > fzfx::maxi::Release) && ! (kind == Synth && (k->index == s1::Wave || k->index == s1::Octave))
                && ! (kind == Poly && (k->index == s2::Wave1 || k->index == s2::Wave2 || k->index == s2::Octave || k->index == s2::Play || k->index == s2::LfoTo)))
            {
                dials.push_back (std::make_unique<Dial> (*k));
                addAndMakeVisible (*dials.back());
            }
        if (kind == Comp)
        {
            source = std::make_unique<SourceButton> ([this] { list->open (fx.key()); });
            addAndMakeVisible (*source);
            list = std::make_unique<SourceList>();
            list->chosen = [this] (int k)
            {
                list->setVisible (false);
                if (k >= 0) push (fx.knobs[fzfx::comp::Key], fzfx::comp::keyValue (k));
            };
            addChildComponent (*list);
        }
        if (kind == Trans)
            choice ("Off", [this] { auto* k = fx.knobs[fzfx::trans::SoftClip]; push (k, k->value.load() >= 0.5f ? 0.0f : 1.0f); });
        if (kind == Filt)
        {
            for (int t = 0; t < 4; ++t)
                choice (juce::StringArray { "Low", "High", "Band", "Notch" }[t], [this, t] { type (t, fzfx::filt::shape (typeKnob().value.load()).steep); });
            choice ("12 dB", [this] { type (fzfx::filt::shape (typeKnob().value.load()).type, false); });
            choice ("24 dB", [this] { type (fzfx::filt::shape (typeKnob().value.load()).type, true); });
        }
        if (kind == Echo)
        {
            choice ("Stereo", [this] { push (fx.knobs[fzfx::delay::Mode], 0.0f); });
            choice ("Ping-Pong", [this] { push (fx.knobs[fzfx::delay::Mode], 1.0f); });
            choice ("Hold", [this] { toggle (fzfx::delay::Hold); });
        }
        if (kind == Verb)
        {
            for (int t = 0; t < fzfx::reverb::kTypes; ++t)
                choice (fzfx::reverb::kTypeNames[t], [this, t] { push (fx.knobs[fzfx::reverb::Type], (float) t / (fzfx::reverb::kTypes - 1)); });
            choice ("Freeze", [this] { toggle (fzfx::reverb::Freeze); });
        }
        if (kind == Maxi)
            for (int i : { (int) fzfx::maxi::Auto, (int) fzfx::maxi::Same })
                choice ("Off", [this, i] { toggle (i); });
        if (kind == Equal)
        {
            for (int b = 0; b < q::kBands; ++b)
            {
                choice (q::kBandNames[b], [this, b] { pickBand (b); });
                const auto& p = q::kPlaces[b];
                dials[(size_t) p.freq]->name ("Freq");
                if (p.gain >= 0) dials[(size_t) p.gain]->name ("Gain");
                if (p.width >= 0) dials[(size_t) p.width]->name ("Width");
            }
            pickBand (q::Mid1);
        }
        if (kind == Synth)
        {
            for (int i = 0; i < s1::kWaves; ++i) choice (s1::kWaveNames[i], [this, i] { push (fx.knobs[s1::Wave], (float) i / (s1::kWaves - 1)); });
            for (int i = 0; i < s1::kOctaves; ++i) choice (s1::kOctaveNames[i], [this, i] { push (fx.knobs[s1::Octave], (float) i / (s1::kOctaves - 1)); });
        }
        if (kind == Poly)
            for (const auto& r : kPolyRows)
                for (int i = 0; i < r.count; ++i) choice (r.names[i], [this, r, i] { push (fx.knobs[(size_t) r.param], (float) i / (float) (r.steps - 1)); });
        setOpaque (true);
        setSize (720, kind == Synth ? 538 : kind == Poly ? 674 : 420);
        refresh();
        startTimerHz (30);
    }
    ~Editor() override
    {
        stopTimer();
        processor.editorBeingDeleted (this);         // sinon JUCE croit la fenetre encore ouverte, et la suivante est celle « sans dessin »
    }

    void resized() override
    {
        previous->setBounds (500, 10, 32, 32);
        preset->setBounds (538, 10, 128, 32);
        next->setBounds (672, 10, 32, 32);
        if (bypass != nullptr)
            bypass->setBounds (400, 10, 84, 32);
        if (kind == Comp)
        {
            source->setBounds (384, 72, 316, 34);
            list->setBounds (getLocalBounds());
        }
        if (kind == Synth)
        {
            view = { 20, 66, 400, 148 };
            constexpr int order[] { s1::Sub, s1::Fat, s1::Cutoff, s1::Resonance, s1::FilterEnv, s1::FilterDecay, s1::Drive, s1::Attack, s1::Decay, s1::Sustain, s1::Release, s1::Slide, s1::Velocity, s1::Volume };
            for (int k = 0; k < 14; ++k)
                dialOf (order[k])->setBounds (13 + k % 7 * 99, 240 + k / 7 * 156, 99, 130);
            for (int i = 0; i < 8; ++i)
                choices[(size_t) i]->setBounds (440 + i % 4 * 66, 94 + i / 4 * 80, 61, 40);
            return;
        }
        if (kind == Poly)
        {
            view = { 20, 66, 340, 148 };
            constexpr int order[] { s2::Mix2, s2::Tune2, s2::Unison, s2::Width, s2::Drive, s2::Chorus, -1, s2::Cutoff, s2::Resonance, s2::FilterEnv, s2::FilterDecay, s2::LfoRate, s2::LfoDepth, -1,
                                    s2::Attack, s2::Decay, s2::Sustain, s2::Release, s2::Slide, s2::Velocity, s2::Volume };
            for (int k = 0; k < 21; ++k)
                if (order[k] >= 0) dialOf (order[k])->setBounds (13 + k % 7 * 99, 234 + k / 7 * 150, 99, 130);
            size_t c = 0;
            for (const auto& r : kPolyRows)
                for (int i = 0; i < r.count; ++i)
                    choices[c++]->setBounds (r.down ? juce::Rectangle<int> (618, r.y + i * (r.high + 6), 80, r.high) : juce::Rectangle<int> (442 + i * 66, r.y, 60, r.high));
            return;
        }
        if (kind == Equal)
        {
            view = { 20, 66, 680, 196 };
            for (int b = 0; b < q::kBands; ++b)
            {
                const auto& p = q::kPlaces[b];
                const int column[] { p.freq, p.gain, p.width };
                for (int k = 0; k < 3; ++k)
                    if (column[k] >= 0) dials[(size_t) column[k]]->setBounds (kEqDials + k * kEqWide, 284, kEqWide, 130);
                choices[(size_t) b]->setBounds (20 + b % 3 * 93, 303 + b / 3 * 50, 85, 42);
            }
            dials[q::Output]->setBounds (kEqDials + 3 * kEqWide, 284, kEqWide, 130);
            return;
        }
        view = { 20, 70, kind == Comp ? 260 : kind == Trans ? 680 : kind == Maxi ? fzfx::Core::kTrace : 516, 148 };
        const int count = (int) dials.size() + (kind == Trans ? 1 : kind == Maxi ? 2 : 0);
        const int wide = kind == Trans ? 122 : 692 / count, first = (720 - wide * count) / 2;
        for (size_t i = 0; i < dials.size(); ++i)
            dials[i]->setBounds (first + (int) i * wide, 268, wide, 130);
        if (kind == Trans)
            choices[0]->setBounds (first + 4 * wide + 25, 306, 72, 44);
        if (kind == Maxi)
            for (int i = 0; i < 2; ++i)
                choices[(size_t) i]->setBounds (first + (4 + i) * wide + (wide - 76) / 2, 308, 76, 44);
        if (kind == Filt)
            for (int i = 0; i < 6; ++i)
                choices[(size_t) i]->setBounds (552 + i % 2 * 78, 70 + i / 2 * 52, 70, 44);
        if (kind == Echo)
            for (int i = 0; i < 3; ++i)
                choices[(size_t) i]->setBounds (552, 70 + i * 52, 148, 44);
        if (kind == Verb)
            for (int i = 0; i < 4; ++i)
                choices[(size_t) i]->setBounds (552 + i % 2 * 78, 70 + i / 2 * 78, 70, 70);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::kPanel);
        g.setColour (look::kBar);
        g.fillRect (0, 0, getWidth(), 52);
        g.setColour (look::kLower);
        const int lower = kind == Equal ? 275 : kind == Synth ? 227 : kind == Poly ? 224 : 232;
        g.fillRect (0, lower, getWidth(), getHeight() - lower);
        g.setColour (look::kLine);
        g.fillRect (0, lower - 1, getWidth(), 1);
        g.setFont (look::font (20.0f, true));
        g.setColour (look::kText);
        g.drawText ("Fuzzy", 20, 0, 60, 52, juce::Justification::centredLeft);
        g.setColour (look::kOrange);
        g.drawText (juce::String (fx.spec.name).fromFirstOccurrenceOf (" ", false, false), 20 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (20.0f, true), "Fuzzy ")), 0, 240, 52, juce::Justification::centredLeft);
        if (kind == Poly)
        {
            g.setColour (look::kLine);
            g.fillRect (0, 374, getWidth(), 1);
            g.fillRect (0, 524, getWidth(), 1);
            g.setColour (look::kSoft);
            g.setFont (look::font (14.0f));
            for (const auto& r : kPolyRows)
                r.down ? g.drawText (r.title, 608, r.y - 27, 100, 18, juce::Justification::centred) : g.drawText (r.title, 378, r.y, 62, r.high, juce::Justification::centredLeft);
        }
        if (kind == Synth)
        {
            g.setColour (look::kLine);
            g.fillRect (0, 382, getWidth(), 1);
            g.setColour (look::kSoft);
            g.setFont (look::font (14.0f));
            g.drawText ("Wave", 440, 66, 100, 20, juce::Justification::centredLeft);
            g.drawText ("Octave", 440, 146, 100, 20, juce::Justification::centredLeft);
        }
        if (kind == Trans)
        {
            g.setColour (look::kSoft);
            g.setFont (look::font (14.0f));
            g.drawText ("Soft Clip", choices[0]->getX() - 20, 268, 112, 18, juce::Justification::centred);
        }
        if (kind == Maxi)
        {
            g.setColour (look::kSoft);
            g.setFont (look::font (14.0f));
            for (int i = 0; i < 2; ++i)
                g.drawText (fx.knobs[(size_t) (fzfx::maxi::Auto + i)]->about().name, choices[(size_t) i]->getX() - 20, 268, 116, 18, juce::Justification::centred);
        }
        g.setColour (look::kBar);
        g.fillRoundedRectangle (view.toFloat(), 8.0f);
        if (kind == Comp || kind == Maxi) drawMeters (g);
        drawView (g);
        if (fx.cut)                                  // BYP1 : l'effet ne travaille pas : son dessin s'efface a moitie
        {
            g.setColour (look::kPanel.withAlpha (0.6f));
            g.fillRect (0, 53, getWidth(), lower - 54);
        }
    }
    void drawView (juce::Graphics& g)
    {
        juce::Graphics::ScopedSaveState keep (g);          // les dessins restent dans leur cadre
        if (kind == Comp) fx.key() > 0 ? drawDucking (g) : drawCurve (g);
        else if (kind == Trans) drawTrace (g);
        else if (kind == Filt) drawResponse (g);
        else if (kind == Echo) drawEchoes (g);
        else if (kind == Verb) drawTail (g);
        else if (kind == Maxi) drawLevels (g);
        else if (kind == Equal) drawEqualizer (g);
        else drawNote (g);                           // Fuzzy Bass, Fuzzy Synth
    }

    // EQ : tirer un point = frequence et gain ; molette = largeur ; double-clic = bande a zero
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabbed = kind == Equal ? bandAt (e.position) : -1;
        if (grabbed < 0) return;
        pickBand (grabbed);
        lastPos = e.position;
        gesture (true);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (grabbed < 0) return;
        const auto d = (e.position - lastPos) / (e.mods.isShiftDown() ? 5.0f : 1.0f);
        lastPos = e.position;
        const auto& p = q::kPlaces[grabbed];
        const float octaves = std::log10 (p.to / p.from) / 3 * (float) view.getWidth();
        move (p.freq, d.x / octaves);
        if (p.gain >= 0) move (p.gain, -d.y / (kEqDb * 30.0f));
        refresh();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (grabbed >= 0) gesture (false);
        grabbed = -1;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int b = kind == Equal ? bandAt (e.position) : -1;
        if (b < 0) return;
        auto* k = fx.knobs[(size_t) (q::kPlaces[b].gain >= 0 ? q::kPlaces[b].gain : q::kPlaces[b].freq)];
        k->setValueNotifyingHost (k->home);
        refresh();
        repaint();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (kind != Equal || ! view.contains (e.getPosition())) return;
        const int b = bandAt (e.position), width = q::kPlaces[b >= 0 ? b : band].width;
        if (width < 0) return;
        push (fx.knobs[(size_t) width], juce::jlimit (0.0f, 1.0f, at (width) + (w.isReversed ? -1.0f : 1.0f) * w.deltaY * (e.mods.isShiftDown() ? 0.04f : 0.2f)));
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (kind == Equal) setMouseCursor (bandAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    enum Kind { Comp, Trans, Filt, Echo, Verb, Maxi, Equal, Synth, Poly } kind = Comp;

    // ---- Fuzzy Bass
    Dial* dialOf (int param) const                   // (Wave, Octave... ont des boutons)
    {
        for (const auto& d : dials) if (d->index() == param) return d.get();
        return nullptr;
    }
    // Fuzzy Synth : les rangees de boutons ; en ligne a droite du dessin, ou l'un sous l'autre dans la 7e colonne
    struct Row { const char* title; int param; const char* const* names; int count, steps, y, high; bool down; };
    static constexpr Row kPolyRows[] { { "Wave 1", s2::Wave1, s1::kWaveNames, 4, 4, 66, 40, false }, { "Wave 2", s2::Wave2, s1::kWaveNames, 4, 4, 120, 40, false }, { "Octave", s2::Octave, s1::kOctaveNames, 4, 4, 174, 40, false },
                                       { "Play", s2::Play, s2::kPlayNames, 2, 2, 261, 42, true }, { "LFO To", s2::LfoTo, s2::kTargetNames, 3, 3, 411, 29, true } };
    // Deux tours d'une note, calculees par le meme synthe que celui qu'on entend ; dessous, son volume et son filtre
    void drawNote (juce::Graphics& g)
    {
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < fx.knobs.size(); ++i) v[i] = fx.knobs[i]->value.load();
        if (v != exampleFor)
        {
            exampleFor = v;
            const auto core = fx.spec.make();
            constexpr double rate = 48000;
            auto w = v;
            if (kind == Poly)                        // une note seule, sans ce qui bouge : le dessin reste lisible
                for (int p : { s2::Chorus, s2::LfoDepth, s2::Attack, s2::Slide }) w[(size_t) p] = 0;
            core->prepare (rate);
            core->notes[0] = { 0, fzfx::Note::On, 48, 0.8f };
            core->noteCount = 1;
            const double turn = rate / (440.0 * std::pow (2.0, (48 - 69 + 12 * (s1::step (v[kind == Poly ? (size_t) s2::Octave : (size_t) s1::Octave], s1::kOctaves) - 2)) / 12.0));
            const int from = (int) std::lround (2 * turn * std::ceil (0.09 * rate / (2 * turn))), length = from + (int) (2 * turn) + 24;
            std::vector<float> l ((size_t) length), r (l);
            core->process (l.data(), r.data(), length, w.data(), {});
            float top = 0.02f;
            for (size_t i = 0; i < wave.size(); ++i)
            {
                const double at = from + 7.5 + 2 * turn * (double) i / (double) (wave.size() - 1);
                const auto k = (size_t) at;
                wave[i] = l[k] + (l[k + 1] - l[k]) * (float) (at - (double) k);
                top = std::max (top, std::abs (wave[i]));
            }
            for (auto& x : wave) x /= top;
        }
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        const float mid = r.getY() + 48, base = r.getBottom() - 4;
        g.setColour (look::kRing);
        g.fillRect (r.getX(), mid, r.getWidth(), 1.0f);
        g.setColour (look::kLine);
        g.fillRect (r.getX(), r.getY() + 98, r.getWidth(), 1.0f);
        juce::Path volume, filter, line;
        const bool big = kind == Poly;
        const float whole = big ? 4.0f : 1.5f, held = big ? 2.5f : 1.0f;   // une note tenue, puis lachee
        const int across = view.getWidth();
        volume.startNewSubPath (r.getX(), base);
        for (int i = 0; i <= across; ++i)
        {
            const float t = whole * (float) i / (float) across, x = r.getX() + (float) i;
            volume.lineTo (x, base - 40 * (big ? s2::volumeAt (t, held, v.data()) : s1::volumeAt (t, held, v.data())));
            if (t <= held)
            {
                const float octaves = big ? std::log2 (s2::cutoff (v[s2::Cutoff]) / 30) + s2::kEnvOctaves * v[s2::FilterEnv] * s2::filterAt (t, v.data())
                                          : std::log2 (s1::cutoff (v[s1::Cutoff]) / 30) + s1::kEnvOctaves * v[s1::FilterEnv] * s1::filterAt (t, v.data());
                const float y = base - 40 * std::min (1.0f, octaves / std::log2 (14000.0f / 30));
                i == 0 ? filter.startNewSubPath (x, y) : filter.lineTo (x, y);
            }
        }
        volume.lineTo (r.getRight(), base);
        volume.closeSubPath();
        g.setColour (look::kRing);
        g.fillPath (volume);
        g.setColour (look::kText);
        const float dash[] { 4, 4 };
        juce::Path dashed;
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, filter, dash, 2);
        g.fillPath (dashed);
        for (size_t i = 0; i < wave.size(); ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (wave.size() - 1), y = mid - 38 * wave[i];
            i == 0 ? line.startNewSubPath (x, y) : line.lineTo (x, y);
        }
        g.setColour (look::kOrange);
        g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
        g.setFont (look::font (13.0f));
        g.setColour (look::kSoft);
        g.drawText ("Volume", view.getRight() - 68, view.getY() + 101, 60, 16, juce::Justification::centredRight);
        g.setColour (look::kText);
        g.drawText ("Filter", view.getRight() - 68, view.getY() + 119, 60, 16, juce::Justification::centredRight);
    }

    // ---- EQ
    static constexpr int kEqDials = 316, kEqWide = 97;
    static constexpr float kEqDb = 5.4f;             // points par dB
    juce::Point<float> eqPoint (int b) const
    {
        const auto& p = q::kPlaces[b];
        const float x = std::log10 (q::hz (b, at (p.freq)) / 20) / 3 * (float) view.getWidth(), y = p.gain < 0 ? 0 : q::gain (at (p.gain)) * kEqDb;
        return { (float) view.getX() + juce::jlimit (10.0f, (float) view.getWidth() - 10, x), (float) view.getCentreY() - y };
    }
    int bandAt (juce::Point<float> at) const         // le point le plus proche ; la bande choisie gagne s'ils se touchent
    {
        int best = -1;
        float least = 15;
        for (int b = 0; b < q::kBands; ++b)
            if (const float d = eqPoint (b).getDistanceFrom (at) - (b == band ? 4.0f : 0.0f); d < least) { least = d; best = b; }
        return best;
    }
    void pickBand (int b)
    {
        band = b;
        for (int k = 0; k < q::kBands; ++k)
        {
            const auto& p = q::kPlaces[k];
            for (int i : { p.freq, p.gain, p.width })
                if (i >= 0) dials[(size_t) i]->setVisible (k == b);
            choices[(size_t) k]->set (k == b);
        }
        repaint();
    }
    void move (int i, float d)
    {
        auto* k = fx.knobs[(size_t) i];
        k->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, k->value.load() + d));
    }
    void gesture (bool begin)
    {
        for (int i : { q::kPlaces[grabbed].freq, q::kPlaces[grabbed].gain })
            if (i >= 0) begin ? fx.knobs[(size_t) i]->beginChangeGesture() : fx.knobs[(size_t) i]->endChangeGesture();
    }
    // Le spectre du son qui sort : 340 colonnes, en dB ; monte vite, retombe doucement
    void listen()
    {
        const auto* scope = fx.core->scope();
        if (scope == nullptr) return;
        const float rate = scope->rate.load();
        const int size = rate > 60000 ? 8192 : 4096;
        std::vector<std::complex<float>> a ((size_t) size);
        const unsigned end = scope->at.load (std::memory_order_acquire);
        for (int i = 0; i < size; ++i)
            a[(size_t) i] = running ? scope->data[(end - (unsigned) size + (unsigned) i) % fzfx::Scope::kSize].load (std::memory_order_relaxed) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size)) : 0.0f;
        fourier (a);
        const auto power = [&] (int bin) { return std::norm (a[(size_t) juce::jlimit (1, size / 2 - 1, bin)]); };
        for (size_t c = 0; c < spectrum.size(); ++c)
        {
            const float f0 = 20 * std::pow (1000.0f, (float) c / (float) spectrum.size()), f1 = 20 * std::pow (1000.0f, (float) (c + 1) / (float) spectrum.size());
            const float b0 = f0 * (float) size / rate, b1 = f1 * (float) size / rate;
            float most = 0;
            if (b1 - b0 < 1)                         // grave : entre deux raies
            {
                const float m = (b0 + b1) / 2, part = m - std::floor (m);
                most = power ((int) m) * (1 - part) + power ((int) m + 1) * part;
            }
            else
                for (int k = (int) b0; k <= (int) b1; ++k) most = std::max (most, power (k));
            // un sinus a 0 dB : 0 ; +3 dB par octave au-dessus de 1 kHz : un morceau equilibre parait plat
            const float db = 10 * std::log10 (std::max (1.0e-12f, most * 16.0f / ((float) size * (float) size))) + 3 * std::log2 (f0 / 1000);
            spectrum[c] = db > spectrum[c] ? spectrum[c] + (db - spectrum[c]) * 0.6f : std::max (db, spectrum[c] - 1.4f);
            spectrum[c] = std::max (-120.0f, spectrum[c]);
        }
    }
    static void fourier (std::vector<std::complex<float>>& a)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len *= 2)
        {
            const auto turn = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi / (double) len);
            std::vector<std::complex<float>> w (len / 2);
            std::complex<double> now = 1;
            for (auto& x : w) { x = { (float) now.real(), (float) now.imag() }; now *= turn; }
            for (size_t i = 0; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto x = a[i + k], y = a[i + k + len / 2], t = std::complex<float> (y.real() * w[k].real() - y.imag() * w[k].imag(), y.real() * w[k].imag() + y.imag() * w[k].real());
                    a[i + k] = x + t;
                    a[i + k + len / 2] = x - t;
                }
        }
    }
    void drawEqualizer (juce::Graphics& g)
    {
        // un reglage que cette bande n'a pas : son nom, en gris
        g.setFont (look::font (14.0f));
        for (int k = 1; k < 3; ++k)
            if ((k == 1 ? q::kPlaces[band].gain : q::kPlaces[band].width) < 0)
            {
                g.setColour (look::kRing);
                g.drawText (k == 1 ? "Gain" : "Width", kEqDials + k * kEqWide, 284, kEqWide, 18, juce::Justification::centred);
                g.drawEllipse (juce::Rectangle<float> ((float) (kEqDials + k * kEqWide) + (kEqWide - 64) / 2.0f, 314, 64, 64).reduced (2), 2.0f);
            }
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        juce::Path sound;
        sound.startNewSubPath (r.getX(), r.getBottom());
        for (size_t c = 0; c < spectrum.size(); ++c)
            sound.lineTo (r.getX() + (float) c * r.getWidth() / (float) (spectrum.size() - 1), r.getBottom() - juce::jlimit (0.0f, 1.0f, (spectrum[c] + 78) / 72) * (r.getHeight() - 8));
        sound.lineTo (r.getRight(), r.getBottom());
        sound.closeSubPath();
        g.setColour (look::kRing);
        g.fillPath (sound);
        g.setFont (look::font (13.0f));
        for (const auto& [hz, name] : { std::pair { 100.0f, "100 Hz" }, { 1000.0f, "1 kHz" }, { 10000.0f, "10 kHz" } })
        {
            const float x = r.getX() + std::log10 (hz / 20) / 3 * r.getWidth();
            g.setColour (look::kRing.brighter (0.15f));
            g.fillRect (x, r.getY(), 1.0f, r.getHeight());
            g.setColour (look::kSoft);
            g.drawText (name, (int) x + 5, view.getBottom() - 20, 50, 16, juce::Justification::centredLeft);
        }
        for (float d : { 12.0f, -12.0f })
            g.drawText (d > 0 ? "+12 dB" : "-12 dB", view.getRight() - 64, (int) (r.getCentreY() - d * kEqDb) - 8, 56, 16, juce::Justification::centredRight);
        g.setColour (look::kGrey.withAlpha (0.6f));
        g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < fx.knobs.size(); ++i) v[i] = fx.knobs[i]->value.load();
        const double rate = fx.getSampleRate() > 0 ? fx.getSampleRate() : 48000.0;
        juce::Path p;
        for (int i = 0; i <= view.getWidth(); i += 2)
        {
            const float y = r.getCentreY() - juce::jlimit (-25.0f, 25.0f, q::response (20 * std::pow (1000.0f, (float) i / r.getWidth()), v.data(), rate)) * kEqDb;
            i == 0 ? p.startNewSubPath (r.getX(), y) : p.lineTo (r.getX() + (float) i, y);
        }
        juce::Path under (p);
        under.lineTo (r.getRight(), r.getCentreY());
        under.lineTo (r.getX(), r.getCentreY());
        under.closeSubPath();
        g.setColour (look::kOrange.withAlpha (0.18f));
        g.fillPath (under);
        g.setColour (look::kOrange);
        g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
        for (int k = 0; k <= q::kBands; ++k)         // la bande choisie en dernier : par-dessus
        {
            const int b = k == q::kBands ? band : k;
            if (k == band) continue;
            const auto spot = juce::Rectangle<float> (b == band ? 18.0f : 14.0f, b == band ? 18.0f : 14.0f).withCentre (eqPoint (b));
            g.setColour (b == band ? look::kText : look::kBar);
            g.fillEllipse (spot);
            g.setColour (look::kOrange);
            g.drawEllipse (spot, 2.5f);
        }
    }

    static juce::String level (float db) { return db <= -99.0f ? juce::String ("-") : juce::String (std::abs (db) < 0.05f ? 0.0f : db, 1) + " dB"; }
    void drawCurve (juce::Graphics& g)
    {
        namespace c = fzfx::comp;
        const auto v = [this] (int i) { return fx.knobs[(size_t) i]->value.load(); };
        const auto r = view.toFloat();
        g.reduceClipRegion (view);
        g.setColour (look::kLine);
        for (int k = 1; k < 4; ++k)
        {
            g.fillRect (r.getX() + r.getWidth() * (float) k / 4, r.getY(), 1.0f, r.getHeight());
            g.fillRect (r.getX(), r.getY() + r.getHeight() * (float) k / 4, r.getWidth(), 1.0f);
        }
        const auto px = [&r] (float db) { return r.getX() + (db + 60) / 60 * r.getWidth(); };
        const auto py = [&r] (float db) { return r.getBottom() - (juce::jlimit (-60.0f, 0.0f, db) + 60) / 60 * r.getHeight(); };
        const float thr = c::threshold (v (c::Threshold)), slp = c::slope (v (c::Ratio)), kn = c::knee (v (c::Knee)), make = c::makeup (v (c::Makeup)), mix = v (c::Mix);
        const auto result = [&] (float db) { return fzfx::toDb (fzfx::toGain (db) * (1 - mix) + fzfx::toGain (db - c::reduction (db, thr, slp, kn) + make) * mix); };
        g.setColour (juce::Colour (0xff55555f));
        const float dash[] { 3, 4 };
        g.drawDashedLine ({ px (-60), py (-60), px (0), py (0) }, dash, 2);
        juce::Path p;
        p.startNewSubPath (px (-60), py (result (-60)));
        for (int d = -59; d <= 0; ++d)
            p.lineTo (px ((float) d), py (result ((float) d)));
        g.setColour (look::kOrange);
        g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
        if (inDb > -60)
        {
            g.setColour (look::kText);
            g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre ({ px (std::min (0.0f, inDb)), py (result (inDb)) }));
        }
    }
    // SC1 : les 2 dernieres secondes : en gris le son qui declenche, en orange le volume de celui-ci (en haut : rien ne baisse)
    void drawDucking (juce::Graphics& g)
    {
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        g.setColour (look::kLine);
        for (int k = 1; k < 4; ++k)
            g.fillRect (r.getX(), r.getY() + r.getHeight() * (float) k / 4, r.getWidth(), 1.0f);
        juce::Path under, line;
        under.startNewSubPath (r.getX(), r.getBottom());
        const int wide = view.getWidth(), from = fx.core->tracePos.load() + fzfx::Core::kTrace - wide;
        for (int i = 0; i < wide; ++i)
        {
            const size_t k = (size_t) ((from + i) % fzfx::Core::kTrace);
            const float x = r.getX() + (float) i, db = fzfx::toDb (fx.core->before[k].load());
            under.lineTo (x, r.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 60) / 60) * (r.getHeight() - 28));
            const float y = r.getY() + 14 + std::min (1.0f, fx.core->cut[k].load() / 24.0f) * (r.getHeight() - 28);
            i == 0 ? line.startNewSubPath (x, y) : line.lineTo (x, y);
        }
        under.lineTo (r.getRight(), r.getBottom());
        under.closeSubPath();
        g.setColour (juce::Colour (0xff55555f));
        g.fillPath (under);
        g.setColour (look::kOrange);
        g.strokePath (line, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
    }
    void drawMeters (juce::Graphics& g)
    {
        const bool loud = kind == Maxi, keyed = kind == Comp && fx.key() > 0;
        if (kind == Comp)
        {
            g.setFont (look::font (14.0f));
            g.setColour (look::kSoft);
            g.drawText ("Side-chain", view.getRight() + 20, 72, 82, 34, juce::Justification::centredLeft);
        }
        const juce::String lufs = loudness <= -70 ? juce::String ("-") : juce::String (loudness, 1) + " LUFS";
        const struct { const char* name; float part; juce::Colour colour; bool cut; juce::String text; } rows[] {
            { "Trigger", (keyDb + 60) / 60, look::kSoft, false, level (keyDb) },
            { "In", (inDb + 60) / 60, inDb > 0 ? juce::Colour (0xffe84040) : look::kGrey, false, level (inDb) },
            { "Reduction", -grDb / (loud ? 12.0f : 24.0f), look::kOrange, true, level (grDb) },
            { "Out", (outDb + 60) / 60, outDb > 0 ? juce::Colour (0xffe84040) : look::kGrey, false, level (outDb) },
            { "Loudness", (loudness + 40) / 40, look::kText, false, lufs } };
        const int names = view.getRight() + 20, bars = names + (loud ? 78 : 84), wide = loud ? 158 : 240, gap = loud ? 30 : keyed ? 27 : 30, top = loud ? 92 : keyed ? 119 : 125;
        const int first = keyed ? 0 : 1, last = loud ? 5 : 4;
        for (int i = first; i < last; ++i)
        {
            const int y = top + (i - first) * gap;
            g.setFont (look::font (14.0f));
            g.setColour (look::kSoft);
            g.drawText (rows[i].name, names, y - 4, 76, 22, juce::Justification::centredLeft);
            const juce::Rectangle<float> bar ((float) bars, (float) y, (float) wide, 14);
            g.setColour (look::kBar);
            g.fillRoundedRectangle (bar, 3.0f);
            const float part = juce::jlimit (0.0f, 1.0f, rows[i].part);
            g.setColour (rows[i].colour);
            if (part > 0)
                g.fillRoundedRectangle (rows[i].cut ? bar.withTrimmedLeft (bar.getWidth() * (1 - part)) : bar.withWidth (bar.getWidth() * part), 3.0f);
            g.setColour (look::kText);
            g.drawText (rows[i].text, bars + wide + 4, y - 4, 700 - bars - wide - 2, 22, juce::Justification::centredRight);
        }
    }
    void drawLevels (juce::Graphics& g)              // Maximizer : les 3 dernieres secondes ; en gris fonce ce qui depassait, en orange ce qui est retire
    {
        namespace m = fzfx::maxi;
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        const auto high = [&r] (float v) { return std::min (1.3f, v) * (r.getHeight() - 36); };
        const int from = fx.core->tracePos.load();
        for (int i = 0; i < fzfx::Core::kTrace; ++i)
        {
            const size_t k = (size_t) ((from + i) % fzfx::Core::kTrace);
            const float x = r.getX() + (float) i, was = high (fx.core->before[k].load()), is = high (fx.core->after[k].load()), cut = std::min (60.0f, 5 * fx.core->cut[k].load());
            g.setColour (look::kRing);
            g.fillRect (x, r.getBottom() - was, 1.0f, was);
            g.setColour (look::kGrey);
            g.fillRect (x, r.getBottom() - is, 1.0f, is);
            g.setColour (look::kOrange);
            g.fillRect (x, r.getY(), 1.0f, cut);
        }
        const float y = r.getBottom() - high (fzfx::toGain (m::ceiling (at (m::Ceiling)))), dash[] { 4, 4 };
        g.setColour (look::kText);
        g.drawDashedLine ({ r.getX(), y, r.getRight(), y }, dash, 2, 1.5f);
    }
    void drawTrace (juce::Graphics& g)
    {
        g.reduceClipRegion (view);
        constexpr int count = fzfx::Core::kTrace;
        std::array<float, count> a {}, b {};
        bool any = false;
        for (int i = 0, from = fx.core->tracePos.load(); i < count; ++i)
        {
            a[(size_t) i] = fx.core->before[(size_t) ((from + i) % count)].load();
            b[(size_t) i] = fx.core->after[(size_t) ((from + i) % count)].load();
            any |= a[(size_t) i] > 0.002f;
        }
        if (! any)                                   // rien n'a encore joue : un coup d'exemple, calcule par l'effet lui-meme
            example (a, b);
        const auto r = view.toFloat();
        const float mid = r.getCentreY(), half = r.getHeight() / 2 - 4;
        const auto height = [half] (float v) { return half * std::pow (juce::jlimit (0.0f, 1.0f, v), 0.7f); };
        const auto shape = [&] (const std::array<float, count>& v)
        {
            juce::Path p;
            p.startNewSubPath (r.getX(), mid);
            for (int i = 0; i < count; ++i) p.lineTo (r.getX() + r.getWidth() * (float) i / (count - 1), mid - height (v[(size_t) i]));
            for (int i = count - 1; i >= 0; --i) p.lineTo (r.getX() + r.getWidth() * (float) i / (count - 1), mid + height (v[(size_t) i]));
            p.closeSubPath();
            return p;
        };
        g.setColour (look::kLine);
        g.fillRect (r.getX(), mid, r.getWidth(), 1.0f);
        g.setColour (look::kOrange);
        g.fillPath (shape (b));
        g.setColour (look::kText);
        g.strokePath (shape (a), juce::PathStrokeType (1.2f));
        g.setColour (look::kBar.withAlpha (0.85f));
        g.fillRoundedRectangle ((float) view.getRight() - (any ? 126.0f : 188.0f), (float) view.getY() + 5, any ? 121.0f : 183.0f, 24.0f, 5.0f);
        g.setFont (look::font (14.0f));
        g.setColour (look::kText);
        g.drawText (any ? "Before" : "Example: before", view.getRight() - 210, view.getY() + 8, 140, 18, juce::Justification::centredRight);
        g.setColour (look::kOrange);
        g.drawText ("After", view.getRight() - 62, view.getY() + 8, 50, 18, juce::Justification::centredRight);
    }
    void example (std::array<float, fzfx::Core::kTrace>& a, std::array<float, fzfx::Core::kTrace>& b)
    {
        std::array<float, fzfx::kMaxParams> v {};
        for (size_t i = 0; i < fx.knobs.size(); ++i) v[i] = fx.knobs[i]->value.load();
        if (v != exampleFor)
        {
            exampleFor = v;
            fzfx::trans::Transient t;
            constexpr double rate = 12000;
            t.prepare (rate);
            std::vector<float> l ((size_t) (rate * 0.006) * fzfx::Core::kTrace), rr;
            for (size_t i = 0; i < l.size(); ++i)
            {
                const double at = std::fmod ((double) i / rate, 0.68);
                l[i] = (float) (0.6 * std::exp (-at * 7.0) * std::sin (2 * 3.14159265 * 180 * at));
            }
            rr = l;
            t.process (l.data(), rr.data(), (int) l.size(), v.data(), {});
            for (size_t i = 0; i < exampleIn.size(); ++i) { exampleIn[i] = t.before[i]; exampleOut[i] = t.after[i]; }
        }
        a = exampleIn;
        b = exampleOut;
    }
    void drawResponse (juce::Graphics& g)
    {
        namespace f = fzfx::filt;
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        const auto px = [&r] (float hz) { return r.getX() + std::log10 (hz / 20) / 3 * r.getWidth(); };
        const auto py = [&r] (float gain) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.05f, (14.0f - fzfx::toDb (gain)) / 62.0f); };
        g.setFont (look::font (13.0f));
        for (const auto& [hz, text] : { std::pair { 100.0f, "100 Hz" }, { 1000.0f, "1 kHz" }, { 10000.0f, "10 kHz" } })
        {
            g.setColour (look::kLine);
            g.fillRect (px (hz), r.getY(), 1.0f, r.getHeight());
            g.setColour (look::kSoft);
            g.drawText (text, (int) px (hz) + 5, view.getBottom() - 20, 50, 16, juce::Justification::centredLeft);
        }
        g.setColour (look::kLine);
        g.fillRect (r.getX(), py (1), r.getWidth(), 1.0f);
        const float mix = fx.knobs[f::Mix]->value.load(), res = fx.knobs[f::Resonance]->value.load(), fc = running ? fx.core->shown.load() : f::cutoff (fx.knobs[f::Cutoff]->value.load());
        const auto s = f::shape (typeKnob().value.load());
        juce::Path p;
        for (int i = 0; i <= view.getWidth(); i += 2)
        {
            const float hz = 20 * std::pow (1000.0f, (float) i / r.getWidth()), y = py (mix * f::response (hz, std::max (20.0f, fc), res, s) + 1 - mix);
            i == 0 ? p.startNewSubPath (r.getX(), y) : p.lineTo (r.getX() + (float) i, y);
        }
        juce::Path under (p);
        under.lineTo (r.getRight(), r.getBottom() + 5);
        under.lineTo (r.getX(), r.getBottom() + 5);
        under.closeSubPath();
        g.setColour (look::kOrange.withAlpha (0.18f));
        g.fillPath (under);
        g.setColour (look::kOrange);
        g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
    }

    float at (int i) const { return fx.knobs[(size_t) i]->value.load(); }
    static void stick (juce::Graphics& g, float x, float from, float to, float thick)
    {
        juce::Path p;
        p.startNewSubPath (x, from);
        p.lineTo (x, to);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void drawEchoes (juce::Graphics& g)              // une colonne par temps ; a gauche en haut, a droite en bas
    {
        namespace d = fzfx::delay;
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        const float mid = r.getCentreY(), first = r.getX() + 20, beat = 59;
        g.setColour (look::kLine);
        for (int i = 0; i <= 8; ++i) g.fillRect (first + (float) i * beat, r.getY() + 8, 1.0f, r.getHeight() - 16);
        g.setColour (look::kRing);
        g.fillRect (r.getX(), mid, r.getWidth(), 1.0f);
        const float mix = at (d::Mix), direct = std::sqrt (fzfx::space::dry (mix)), wide = at (d::Width);
        const bool hold = at (d::Hold) >= 0.5f, ping = at (d::Mode) >= 0.5f;
        g.setColour (look::kText);
        if (direct > 0.03f)
            for (float side : { -1.0f, 1.0f }) stick (g, first, mid + side * 4, mid + side * (4 + 60 * direct), 5);
        g.setColour (look::kOrange);
        float level = std::sqrt (fzfx::space::wet (mix));
        const float step = (float) d::kQuarters[d::time (at (d::Time))], again = hold ? 1.0f : d::feedback (at (d::Feedback));
        int n = 0;
        for (float b = step; b <= 8.05f && level > 0.02f; b += step, ++n, level *= again)
            for (int side = 0; side < 2; ++side)
                if (const float h = 60 * level * (! ping || n % 2 == side ? 1.0f : 1.0f - wide); h > 1.5f)
                    stick (g, first + b * beat, mid + (side == 0 ? -4.0f : 4.0f), mid + (side == 0 ? -4 - h : 4 + h), step < 0.3f ? 3.5f : 5.0f);
        g.setFont (look::font (13.0f));
        for (const auto& [text, y] : { std::pair { "Left", view.getY() + 6 }, { "Right", view.getBottom() - 22 } })
        {
            const juce::Rectangle<int> place (view.getRight() - 52, y, 46, 16);
            g.setColour (look::kBar);
            g.fillRect (place);
            g.setColour (look::kSoft);
            g.drawText (text, place.reduced (4, 0), juce::Justification::centredRight);
        }
    }
    void drawTail (juce::Graphics& g)                // le son direct, les premieres reflexions, puis la reverb qui s'eteint
    {
        namespace v = fzfx::reverb;
        g.reduceClipRegion (view);
        const auto r = view.toFloat();
        const int type = v::type (at (v::Type));
        const float decay = v::decay (at (v::Decay)), wait = v::preDelay (at (v::PreDelay)), mix = at (v::Mix), size = at (v::Size);
        const bool freeze = at (v::Freeze) >= 0.5f;
        const float whole = decay < 0.8f ? 1.0f : decay < 2 ? 2.0f : decay < 4 ? 4.0f : decay < 8 ? 8.0f : 12.0f, left = r.getX() + 24, wide = r.getWidth() - 32, base = r.getBottom() - 26;
        const auto px = [&] (float t) { return left + t / whole * wide; };
        g.setFont (look::font (13.0f));
        g.setColour (look::kLine);
        g.fillRect (left, base, r.getRight() - left, 1.0f);
        for (int i = 1; i <= 4; ++i)
        {
            const float t = whole * (float) i / 4;
            g.setColour (look::kLine);
            g.fillRect (px (t), r.getY() + 8, 1.0f, base - r.getY() - 8);
            g.setColour (look::kSoft);
            if (i < 4) g.drawText (juce::String (t, t < 1 || std::abs (t - std::round (t)) > 0.01f ? (whole < 2 ? 2 : 1) : 0) + " s", (int) px (t) - 30, (int) base + 5, 60, 16, juce::Justification::centred);
        }
        const float build = (type == v::Hall ? 0.05f : type == v::Room ? 0.01f : 0.004f) * (0.4f + size * 1.6f), wet = std::sqrt (fzfx::space::wet (mix)), high = (base - r.getY() - 14) * (0.2f + 0.8f * wet);
        const float from = px (wait);
        if (mix > 0.001f)
        {
            juce::Path p;
            p.startNewSubPath (from, base);
            for (float x = from + 1; x <= r.getRight() + 4; x += 2)
            {
                const float t = (x - from) / wide * whole;
                p.lineTo (x, base - high * std::min (1.0f, t / build) * std::max (0.0f, freeze ? 1.0f : 1.0f - t / decay));
            }
            juce::Path under (p);
            under.lineTo (r.getRight() + 4, base);
            under.closeSubPath();
            g.setColour (look::kOrange.withAlpha (0.3f));
            g.fillPath (under);
            g.setColour (look::kOrange);
            g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
            const float spots[] { 0.12f, 0.30f, 0.42f, 0.63f, 0.80f };
            for (int i = 0; i < (type == v::Room ? 5 : type == v::Hall ? 3 : 0); ++i)
                stick (g, px (wait + spots[i] * build * 2.2f + 0.004f), base, base - high * (0.95f - (float) i * 0.13f), 3);
        }
        if (const float direct = std::sqrt (fzfx::space::dry (mix)); direct > 0.03f)
        {
            g.setColour (look::kText);
            stick (g, left, base, base - (base - r.getY() - 14) * direct, 5);
        }
    }

    void timerCallback() override
    {
        const unsigned now = fx.core->blocks.load();
        still = now == blocksSeen ? still + 1 : 0;
        blocksSeen = now;
        running = still < 8;
        const auto fallTo = [] (float shown, float wanted, float speed) { return wanted > shown ? wanted : std::max (wanted, shown - speed); };
        const auto db = [this] (float peak) { return running && peak > 1.0e-5f ? fzfx::toDb (peak) : -100.0f; };
        inDb = fallTo (inDb, db (fx.core->inPeak), 1.2f);
        outDb = fallTo (outDb, db (fx.core->outPeak), 1.2f);
        keyDb = fallTo (keyDb, db (fx.core->keyPeak), 1.2f);
        const float gr = (kind == Comp || kind == Maxi) && running ? fx.core->shown.load() : 0.0f;
        grDb = std::abs (gr - grDb) < 0.05f ? gr : kind == Maxi ? (gr < grDb ? gr : std::min (gr, grDb + 0.4f)) : grDb + (gr - grDb) * 0.4f;   // (Maximizer : crete, puis retombe)
        loudness = running ? fx.core->loudness.load() : -100.0f;
        refresh();
        if (kind == Equal) listen();
        repaint (0, 53, getWidth(), kind == Equal ? 220 : 178);
    }
    void refresh()
    {
        for (auto& d : dials) d->refresh();
        if (bypass != nullptr && bypass->on != fx.cut)
        {
            bypass->set (fx.cut);
            repaint();
        }
        if (kind == Comp)
        {
            source->set (fx.key() > 0, places().text (fx.key()));
            list->refresh();
        }
        preset->set (false, fx.presetName + (fx.presetChanged() ? " *" : ""));
        if (kind == Trans)
        {
            const bool on = fx.knobs[fzfx::trans::SoftClip]->value.load() >= 0.5f;
            choices[0]->set (on, on ? "On" : "Off");
        }
        if (kind == Filt)
        {
            const auto s = fzfx::filt::shape (typeKnob().value.load());
            for (int i = 0; i < 4; ++i) choices[(size_t) i]->set (i == s.type);
            choices[4]->set (! s.steep);
            choices[5]->set (s.steep);
        }
        if (kind == Echo)
        {
            const bool ping = at (fzfx::delay::Mode) >= 0.5f, hold = at (fzfx::delay::Hold) >= 0.5f;
            choices[0]->set (! ping);
            choices[1]->set (ping);
            choices[2]->set (hold);
            dials[fzfx::delay::Feedback]->say (hold ? "Hold" : "");
        }
        if (kind == Maxi)
        {
            const bool automatic = at (fzfx::maxi::Auto) >= 0.5f, same = at (fzfx::maxi::Same) >= 0.5f;
            choices[0]->set (automatic, automatic ? "On" : "Off");
            choices[1]->set (same, same ? "On" : "Off");
            dials[fzfx::maxi::Release]->say (automatic ? "Auto" : "");
        }
        if (kind == Poly)
        {
            size_t c = 0;
            for (const auto& r : kPolyRows)
                for (int i = 0; i < r.count; ++i) choices[c++]->set (i == s1::step (at (r.param), r.steps));
        }
        if (kind == Synth)
            for (int i = 0; i < 4; ++i)
            {
                choices[(size_t) i]->set (i == s1::step (at (s1::Wave), s1::kWaves));
                choices[(size_t) i + 4]->set (i == s1::step (at (s1::Octave), s1::kOctaves));
            }
        if (kind == Verb)
        {
            for (int i = 0; i < fzfx::reverb::kTypes; ++i) choices[(size_t) i]->set (i == fzfx::reverb::type (at (fzfx::reverb::Type)));
            const bool freeze = at (fzfx::reverb::Freeze) >= 0.5f;
            choices[3]->set (freeze);
            dials[fzfx::reverb::Decay]->say (freeze ? "Freeze" : "");
        }
    }
    void stepPreset (int d)
    {
        const int count = (int) fx.spec.presets.size(), at = fx.presetIndex();
        fx.applyPreset (at < 0 ? 0 : (at + d + count) % count);
        refresh();
        repaint();
    }
    void presetMenu()
    {
        juce::PopupMenu menu;
        for (size_t i = 0; i < fx.spec.presets.size(); ++i)
            menu.addItem ((int) i + 1, fx.spec.presets[i].name, true, (int) i == fx.presetIndex());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*preset), [safe = juce::Component::SafePointer<Editor> (this)] (int chosen)
        {
            if (safe == nullptr || chosen < 1) return;
            safe->fx.applyPreset (chosen - 1);
            safe->refresh();
            safe->repaint();
        });
    }
    Knob& typeKnob() const { return *fx.knobs[fzfx::filt::Type]; }
    void type (int t, bool steep) { push (&typeKnob(), fzfx::filt::stepValue (t * 2 + (steep ? 0 : 1), fzfx::filt::kTypes)); }
    void toggle (int i) { push (fx.knobs[(size_t) i], at (i) >= 0.5f ? 0.0f : 1.0f); }
    void push (Knob* k, float v)
    {
        k->beginChangeGesture();
        k->setValueNotifyingHost (v);
        k->endChangeGesture();
        refresh();
        repaint();
    }
    void add (std::unique_ptr<Button>& b, const char* text, std::function<void()> f)
    {
        b = std::make_unique<Button> (text, std::move (f));
        addAndMakeVisible (*b);
    }
    void choice (const juce::String& text, std::function<void()> f)
    {
        choices.push_back (std::make_unique<Button> (text, std::move (f)));
        addAndMakeVisible (*choices.back());
    }

    Effect& fx;
    juce::Rectangle<int> view;
    std::unique_ptr<Button> previous, preset, next, bypass;
    std::vector<std::unique_ptr<Dial>> dials;
    std::vector<std::unique_ptr<Button>> choices;
    std::unique_ptr<SourceButton> source;            // SC1 : Compressor
    std::unique_ptr<SourceList> list;
    std::array<float, fzfx::kMaxParams> exampleFor = [] { std::array<float, fzfx::kMaxParams> v; v.fill (-1); return v; }();
    std::array<float, 401> wave {};                  // Fuzzy Bass
    std::array<float, fzfx::Core::kTrace> exampleIn {}, exampleOut {};
    float inDb = -100, outDb = -100, keyDb = -100, grDb = 0, loudness = -100;
    unsigned blocksSeen = 0;
    int still = 100;
    int band = q::Mid1, grabbed = -1;                // EQ
    juce::Point<float> lastPos;
    std::array<float, 340> spectrum = [] { std::array<float, 340> a; a.fill (-120); return a; }();
    bool running = false;
};

inline juce::AudioProcessorEditor* Effect::createEditor() { return new Editor (*this); }
} // namespace fuzzyfx
