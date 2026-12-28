// fuzzy : les effets maison (libs/fuzzy-audio) presentes au moteur comme des plugins (FX1, 28/12/2026). Meme fichier .fzplugin,
// memes emplacements, memes messages que les VST3 / AU : le projet, les scenes, les bus, l'export et la page PARAMS de la
// Maschine marchent donc tels quels. Format « Fuzzy » : jamais cherches (la liste est dans l'appli), jamais dans un processus
// a part (notre code, tres leger). Licence : GPLv3.
#pragma once

#include <fuzzy/effects.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace fuzzyfx
{
constexpr const char* kFormat = "Fuzzy";
inline bool isBuiltIn (const juce::PluginDescription& d) { return d.pluginFormatName == kFormat; }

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
    juce::String getText (float v, int length) const override { return juce::String (spec.text (index, snapped (v))).substring (0, std::max (length, 12)); }
    juce::String getCurrentValueAsText() const override { return juce::String (spec.text (index, value.load())); }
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
            addHostedParameter (std::move (k));
        }
        core->prepare (48000);
    }

    const fzfx::Spec& spec;
    std::unique_ptr<fzfx::Core> core;
    std::vector<Knob*> knobs;
    juce::String presetName = "Default";             // fil principal

    void applyPreset (int i)
    {
        const auto& p = spec.presets[(size_t) juce::jlimit (0, (int) spec.presets.size() - 1, i)];
        for (size_t k = 0; k < knobs.size() && k < p.values.size(); ++k)
            if (! free (k))
                knobs[k]->setValue (p.values[k]);    // sans « touche » : LEARN attend un vrai geste
        presetName = p.name;
    }
    bool free (size_t k) const { return (int) k == spec.mix || spec.params[k].listening; }   // les presets n'y touchent pas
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
    void prepareToPlay (double sampleRate, int) override { core->prepare (sampleRate > 0 ? sampleRate : 48000.0); setLatencySamples (core->latency()); }
    void releaseResources() override {}
    void reset() override {}
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const int n = audio.getNumSamples();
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
        d.category = "Fx";
        d.manufacturerName = "Fuzzy Turtle Software";
        d.version = "1";
        d.fileOrIdentifier = s.id;
        d.uniqueId = d.deprecatedUid = juce::String (s.id).hashCode();
        d.numInputChannels = d.numOutputChannels = 2;
        return d;
    }
    const juce::String getName() const override { return spec.name; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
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
    double lastBpm = 120;
    std::array<float, 8192> spare {};
};

inline std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription& d, double sampleRate, int block, juce::String& error)
{
    const auto* s = fzfx::find (d.fileOrIdentifier.toStdString());
    if (s == nullptr)
    {
        error = "this Fuzzy effect is not in this version of DAW Pulses: install the latest one";
        return {};
    }
    auto made = std::make_unique<Effect> (*s);
    made->setPlayConfigDetails (2, 2, sampleRate, block);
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
        g.drawText (knob.about().name, 0, 0, getWidth(), 18, juce::Justification::centred);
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
    void refresh() { if (std::abs (knob.value.load() - shown) > 1.0e-5f) repaint(); }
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
    juce::String instead;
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

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Effect& e) : juce::AudioProcessorEditor (e), fx (e)
    {
        const juce::String id = e.spec.id;
        kind = id.endsWith ("compressor") ? Comp : id.endsWith ("transient") ? Trans : id.endsWith ("filter") ? Filt : id.endsWith ("delay") ? Echo : id.endsWith ("reverb") ? Verb : Maxi;
        add (previous, "<", [this] { stepPreset (-1); });
        add (preset, "", [this] { presetMenu(); });
        add (next, ">", [this] { stepPreset (1); });
        for (auto* k : fx.knobs)
            if (! (kind == Trans && k->index == fzfx::trans::SoftClip) && ! (kind == Filt && k->index == fzfx::filt::Type) && ! ((kind == Echo || kind == Verb) && k->index > fzfx::delay::Mix) && ! (kind == Maxi && k->index > fzfx::maxi::Release))
            {
                dials.push_back (std::make_unique<Dial> (*k));
                addAndMakeVisible (*dials.back());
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
        setOpaque (true);
        setSize (720, 420);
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
        g.fillRect (0, 232, getWidth(), getHeight() - 232);
        g.setColour (look::kLine);
        g.fillRect (0, 231, getWidth(), 1);
        g.setFont (look::font (20.0f, true));
        g.setColour (look::kText);
        g.drawText ("Fuzzy", 20, 0, 60, 52, juce::Justification::centredLeft);
        g.setColour (look::kOrange);
        g.drawText (juce::String (fx.spec.name).fromFirstOccurrenceOf (" ", false, false), 20 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (20.0f, true), "Fuzzy ")), 0, 240, 52, juce::Justification::centredLeft);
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
        juce::Graphics::ScopedSaveState keep (g);          // les dessins restent dans leur cadre
        if (kind == Comp) drawCurve (g);
        else if (kind == Trans) drawTrace (g);
        else if (kind == Filt) drawResponse (g);
        else if (kind == Echo) drawEchoes (g);
        else if (kind == Verb) drawTail (g);
        else drawLevels (g);
    }

private:
    enum Kind { Comp, Trans, Filt, Echo, Verb, Maxi } kind = Comp;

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
    void drawMeters (juce::Graphics& g)
    {
        const bool loud = kind == Maxi;
        const juce::String lufs = loudness <= -70 ? juce::String ("-") : juce::String (loudness, 1) + " LUFS";
        const struct { const char* name; float part; juce::Colour colour; bool cut; juce::String text; } rows[] {
            { "In", (inDb + 60) / 60, inDb > 0 ? juce::Colour (0xffe84040) : look::kGrey, false, level (inDb) },
            { "Reduction", -grDb / (loud ? 12.0f : 24.0f), look::kOrange, true, level (grDb) },
            { "Out", (outDb + 60) / 60, outDb > 0 ? juce::Colour (0xffe84040) : look::kGrey, false, level (outDb) },
            { "Loudness", (loudness + 40) / 40, look::kText, false, lufs } };
        const int names = view.getRight() + 20, bars = names + (loud ? 78 : 84), wide = loud ? 158 : 240, gap = loud ? 30 : 34, top = loud ? 92 : 96;
        for (int i = 0; i < (loud ? 4 : 3); ++i)
        {
            const int y = top + i * gap;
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
        const float gr = (kind == Comp || kind == Maxi) && running ? fx.core->shown.load() : 0.0f;
        grDb = std::abs (gr - grDb) < 0.05f ? gr : kind == Maxi ? (gr < grDb ? gr : std::min (gr, grDb + 0.4f)) : grDb + (gr - grDb) * 0.4f;   // (Maximizer : crete, puis retombe)
        loudness = running ? fx.core->loudness.load() : -100.0f;
        refresh();
        repaint (0, 53, getWidth(), 178);
    }
    void refresh()
    {
        for (auto& d : dials) d->refresh();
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
    std::unique_ptr<Button> previous, preset, next;
    std::vector<std::unique_ptr<Dial>> dials;
    std::vector<std::unique_ptr<Button>> choices;
    std::array<float, fzfx::kMaxParams> exampleFor = [] { std::array<float, fzfx::kMaxParams> v; v.fill (-1); return v; }();
    std::array<float, fzfx::Core::kTrace> exampleIn {}, exampleOut {};
    float inDb = -100, outDb = -100, grDb = 0, loudness = -100;
    unsigned blocksSeen = 0;
    int still = 100;
    bool running = false;
};

inline juce::AudioProcessorEditor* Effect::createEditor() { return new Editor (*this); }
} // namespace fuzzyfx
