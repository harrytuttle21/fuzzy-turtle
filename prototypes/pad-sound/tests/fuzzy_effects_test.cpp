// FX1 (28/12) : effets maison : le son mesure (Compressor, Transient, Filter), projet, page PARAMS, tempo, solidite, fenetres.
// fuzzy_effects_tests [dossier] : y ecrit aussi une image de chaque fenetre
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#define private public
#include "../plugin_host.h"
#undef private

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const std::string& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.c_str()); }
std::string num (double a) { char t[40]; std::snprintf (t, sizeof t, "%.2f", a); return t; }
using Buf = std::vector<float>;
constexpr double kRate = 48000;

Buf sine (double hz, double amp, double seconds, double rate = kRate)
{
    Buf b ((size_t) (seconds * rate));
    for (size_t i = 0; i < b.size(); ++i) b[i] = (float) (amp * std::sin (2 * 3.14159265358979 * hz * (double) i / rate));
    return b;
}
double rms (const Buf& b, double from, double to, double rate = kRate)
{
    double s = 0; size_t n = 0;
    for (size_t i = (size_t) (from * rate); i < std::min (b.size(), (size_t) (to * rate)); ++i, ++n) s += (double) b[i] * b[i];
    return std::sqrt (s / (double) std::max<size_t> (1, n));
}
double peak (const Buf& b, double from, double to) { double p = 0; for (size_t i = (size_t) (from * kRate); i < std::min (b.size(), (size_t) (to * kRate)); ++i) p = std::max (p, (double) std::abs (b[i])); return p; }
double db (double g) { return 20 * std::log10 (std::max (g, 1e-9)); }

struct Fake : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0; bool play = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (play); return p; }
};
struct Unit
{
    std::unique_ptr<fuzzyfx::Effect> fx;
    Fake head;
    Buf right;
    explicit Unit (const char* id, double rate = kRate) { fx = std::make_unique<fuzzyfx::Effect> (*fzfx::find (id)); fx->setPlayConfigDetails (2, 2, rate, 128); fx->prepareToPlay (rate, 128); fx->setPlayHead (&head); }
    Unit& set (int i, float v) { fx->knobs[(size_t) i]->setValue (v); return *this; }
    Buf run (Buf l, int block = 128, std::function<void (int)> each = {})
    {
        right = l;
        juce::MidiBuffer midi;
        for (size_t at = 0; at < l.size(); at += (size_t) block)
        {
            const int n = (int) std::min ((size_t) block, l.size() - at);
            if (each) each ((int) at);
            float* p[2] { l.data() + at, right.data() + at };
            juce::AudioBuffer<float> a (p, 2, n);
            fx->processBlock (a, midi);
            if (head.play) head.ppq += n / kRate * head.bpm / 60;
        }
        return l;
    }
};
const char* const kComp = "fuzzy.compressor"; const char* const kTrans = "fuzzy.transient"; const char* const kFilt = "fuzzy.filter";
const char* const kDelay = "fuzzy.delay"; const char* const kVerb = "fuzzy.reverb"; const char* const kMaxi = "fuzzy.maximizer"; const char* const kEq = "fuzzy.eq";
Buf drum (double seconds = 0.5) { Buf b ((size_t) (seconds * kRate)); for (size_t i = 0; i < b.size(); ++i) { const double t = (double) i / kRate; b[i] = (float) (0.4 * std::exp (-t * 9) * std::sin (2 * 3.14159265 * 200 * t)); } return b; }
bool finite (const Buf& b) { return std::all_of (b.begin(), b.end(), [] (float v) { return std::isfinite (v); }); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("fuzzy_effects_tests\n");
    namespace C = fzfx::comp; namespace T = fzfx::trans; namespace F = fzfx::filt; namespace D = fzfx::delay; namespace V = fzfx::reverb; namespace M = fzfx::maxi; namespace Q = fzfx::eq; namespace S = fzfx::bass; namespace P = fzfx::poly;

    std::printf ("\n-- 1. Dans le moteur, comme un plugin\n");
    const juce::File dir = juce::File::createTempFile ("fx1");
    dir.createDirectory();
    const auto file = [&] (const fzfx::Spec& s) { const auto f = dir.getChildFile (juce::String (s.id) + ".fzplugin"); juce::XmlElement root ("FUZZYPLUGIN"); root.setAttribute ("name", s.name); root.addChildElement (fuzzyfx::Effect::describe (s).createXml().release()); root.writeTo (f); return f; };
    {
        PluginRack rack;
        rack.separateProgram = "/nulle/part";        // « Each in its own process » allume
        int ok = 0;
        for (size_t i = 0; i < fzfx::all().size(); ++i)
        {
            juce::String name;
            const auto error = rack.load (PluginRack::fxSlot (0, (int) i), file (fzfx::all()[i]), kRate, 128, name);
            ok += error.isEmpty() && name == fzfx::all()[i].name && rack.remoteAt (PluginRack::fxSlot (0, (int) i)) == nullptr;
        }
        check (ok == 9 && PluginRack::kFxPerChain == 4, "les neuf s'ouvrent, toujours dans le moteur");
        PluginRack::ParamInfo q;
        rack.paramInfo (PluginRack::fxSlot (0, 3), D::Time, q);
        const auto time = q.text;
        rack.paramInfo (PluginRack::fxSlot (0, 3), D::HighCut, q);
        check (rack.paramCount (PluginRack::fxSlot (0, 3)) == 10 && q.name == "High Cut" && time == "1/8 D" && q.text == "6.4 kHz", "Delay : 10 reglages, depart " + time.toStdString() + ", " + q.text.toStdString());
        rack.paramInfo (PluginRack::fxSlot (0, 4), V::Decay, q);
        const auto decay = q.text;
        rack.paramInfo (PluginRack::fxSlot (0, 4), V::Type, q);
        check (rack.paramCount (PluginRack::fxSlot (0, 4)) == 10 && q.steps == 3 && q.text == "Hall" && decay == "1.7 s", "Reverb : 10 reglages, depart " + q.text.toStdString() + ", " + decay.toStdString());
        const int slot = PluginRack::fxSlot (0, 0);
        PluginRack::ParamInfo p;
        check (rack.paramCount (slot) == 9 && rack.paramInfo (slot, C::Key, p) && p.name == "Side-chain" && p.steps == 273 && p.text == "Off" && rack.paramInfo (slot, C::Threshold, p) && p.name == "Threshold" && p.text == "-18.0 dB" && p.steps == 0, "page PARAMS : " + p.name.toStdString() + " " + p.text.toStdString());
        rack.paramInfo (slot, C::Ratio, p);
        const auto ratio = p.text;
        rack.paramInfo (slot, C::Attack, p);
        const auto attack = p.text;
        rack.paramInfo (slot, C::Release, p);
        check (ratio == "3.0 : 1" && attack == "10 ms" && p.text == "120 ms", "depart : " + ratio.toStdString() + ", " + attack.toStdString() + ", " + p.text.toStdString());
        rack.paramInfo (PluginRack::fxSlot (0, 2), F::Type, p);
        check (p.steps == 8 && p.text == "Low 24" && rack.paramCount (PluginRack::fxSlot (0, 2)) == 8, "Filter : 8 reglages, le type a 8 crans");
        int touched = -1, index = -1;
        while (rack.takeTouched (touched, index)) {}
        rack.setParam (slot, C::Threshold, 0.25f);
        check (! rack.takeTouched (touched, index), "tourne depuis la Maschine : pas un « touche »");
        auto* fx = dynamic_cast<fuzzyfx::Effect*> (rack.owned[(size_t) slot]->plugin.get());
        fx->knobs[C::Mix]->beginChangeGesture(); fx->knobs[C::Mix]->setValueNotifyingHost (0.4f); fx->knobs[C::Mix]->endChangeGesture();
        check (rack.takeTouched (touched, index) && touched == slot && index == C::Mix, "tourne dans la fenetre : LEARN le voit");
        fx->presetName = "Drum Glue";
        const auto saved = dir.getChildFile ("saved.fzplugin");
        juce::String name;
        PluginRack other;
        check (rack.save (slot, saved) && other.load (slot, saved, 44100, 64, name).isEmpty(), "enregistre et relu ailleurs");
        auto* back = dynamic_cast<fuzzyfx::Effect*> (other.owned[(size_t) slot]->plugin.get());
        bool same = back->presetName == "Drum Glue";
        for (size_t i = 0; i < 8; ++i) same &= std::abs (back->knobs[i]->value.load() - fx->knobs[i]->value.load()) < 1e-6f;
        check (same, "tous les reglages et le nom du preset");
        auto d = fuzzyfx::Effect::describe (fzfx::all()[0]);
        d.fileOrIdentifier = "fuzzy.future";
        juce::XmlElement root ("FUZZYPLUGIN");
        root.addChildElement (d.createXml().release());
        root.writeTo (saved);
        check (other.load (slot, saved, 44100, 64, name).contains ("latest"), "effet d'une version plus recente : dit clairement");
        juce::MemoryBlock odd;
        juce::XmlElement x ("FUZZYFX");
        x.setAttribute ("p_mix", 0.5); x.setAttribute ("p_nouveau", 1.0); x.setAttribute ("p_ratio", 7.0);
        juce::AudioProcessor::copyXmlToBinary (x, odd);
        back->setStateInformation (odd.getData(), (int) odd.getSize());
        check (back->knobs[C::Mix]->value.load() == 0.5f && back->knobs[C::Ratio]->value.load() == 1.0f && back->knobs[C::Knee]->value.load() == 0.5f, "reglage inconnu ignore, valeur folle limitee, absent : celle de depart");
        back->setStateInformation ("n'importe quoi", 14);
        check (back->knobs[C::Mix]->value.load() == 0.5f, "etat illisible : rien ne change");
        // le rack applique vraiment l'effet a la chaine
        rack.setParam (slot, C::Mix, 1.0f); rack.setParam (slot, C::Threshold, 0.0f);
        Buf l = sine (1000, 0.5, 0.2), r = l;
        for (size_t at = 0; at + 128 <= l.size(); at += 128) rack.processChain (0, l.data() + at, r.data() + at, 128);
        check (db (rms (l, 0.1, 0.2) / rms (sine (1000, 0.5, 0.2), 0.1, 0.2)) < -15, "dans la chaine d'un groupe, le son est compresse");
    }

    std::printf ("\n-- 2. Au depart, un effet ajoute n'abime rien\n");
    for (const char* id : { kTrans, kFilt })
    {
        Unit u (id);
        const auto in = sine (440, 0.3, 0.5);
        const auto out = u.run (in);
        double worst = 0;
        for (size_t i = 0; i < in.size(); ++i) worst = std::max (worst, (double) std::abs (rms (out, 0.2, 0.5) - rms (in, 0.2, 0.5)));
        check (worst < 0.002, std::string (id) + " : meme niveau");
    }
    for (const char* id : { kComp, kTrans, kFilt, kDelay, kVerb })
    {
        Unit u (id);
        for (size_t p = 0; p < u.fx->spec.presets.size(); ++p) if (u.fx->spec.presets[p].values.size() != u.fx->knobs.size()) check (false, "preset incomplet");
        u.fx->applyPreset (1);
        for (auto* k : u.fx->knobs) if (juce::String (k->about().id) == "mix") k->setValue (0);
        const auto in = sine (200, 0.7, 0.3);
        check (u.run (in) == in, std::string (id) + " : Mix a 0 = le son d'origine, au bit pres");
    }

    std::printf ("\n-- 3. Compressor\n");
    const auto steady = [] (float thr, float ratio, float knee, double level, double hz = 1000, float cut = 0)
    {
        Unit u (kComp);
        u.set (C::Threshold, thr).set (C::Ratio, ratio).set (C::Knee, knee).set (C::Attack, 0.33f).set (C::Release, 0.75f).set (C::LowCut, cut);
        const auto out = u.run (sine (hz, std::pow (10, level / 20), 1.5));
        return db (peak (out, 1.2, 1.5));
    };
    double v = steady (0.625f, 0.3244f, 0, -6);      // -18 dB, 3:1 : -18 + 12 / 3 = -14
    check (std::abs (v + 14) < 0.4, "-6 dB, seuil -18, 3:1 : " + num (v) + " dB (attendu -14)");
    v = steady (0.625f, 1.0f, 0, -3);
    check (std::abs (v + 18) < 0.6, "Limit : " + num (v) + " dB (attendu -18)");
    v = steady (0.625f, 0.3244f, 0, -24);
    check (std::abs (v + 24) < 0.02, "sous le seuil : rien (" + num (v) + ")");
    v = steady (0.625f, 0.3244f, 1.0f, -18);
    check (v < -18.5 && v > -20, "Knee : deja un peu au seuil (" + num (v) + ")");
    v = steady (0.25f, 0.5f, 0, -6, 50, 1.0f) - steady (0.25f, 0.5f, 0, -6, 50, 0.0f);
    check (v > 10, "Low Cut a 300 Hz : un son de 50 Hz n'est presque plus compresse (+" + num (v) + " dB)");
    {
        const auto timed = [] (float a, float r)     // -30 dB, puis -6 pendant 0,5 s, puis -30
        {
            Unit u (kComp);
            u.set (C::Threshold, 0.5f).set (C::Ratio, 1.0f).set (C::Knee, 0).set (C::Attack, a).set (C::Release, r);
            Buf in = sine (2000, 1, 3);
            for (size_t i = 0; i < in.size(); ++i) in[i] *= i >= 48000 && i < 72000 ? 0.5f : 0.0316f;
            const Buf out = u.run (in);
            const auto gain = [&] (double t) { return db (rms (out, t, t + 0.002) / rms (in, t, t + 0.002)); };
            const double full = gain (1.45);
            double up = 0, down = 0;
            for (double t = 1.0; t < 1.45 && up == 0; t += 0.0005) if (gain (t) < 0.63 * full) up = t - 1.0;
            for (double t = 1.5; t < 2.9 && down == 0; t += 0.002) if (gain (t) > 0.37 * full) down = t - 1.5;
            return std::pair { up * 1000, down * 1000 };
        };
        const auto fast = timed (0.33f, 0.25f), slow = timed (1.0f, 0.75f);
        check (fast.first < 4 && slow.first > 60 && slow.first < 140, "Attack 1 ms : " + num (fast.first) + " ms ; 100 ms : " + num (slow.first) + " ms");
        check (fast.second > 20 && fast.second < 60 && slow.second > 250 && slow.second < 500, "Release 32 ms : " + num (fast.second) + " ms ; 316 ms : " + num (slow.second) + " ms");
    }
    {
        Unit u (kComp);
        u.set (C::Makeup, 0.25f).set (C::Threshold, 1.0f).set (C::Knee, 0);
        v = db (rms (u.run (sine (500, 0.1, 0.5)), 0.2, 0.5) / rms (sine (500, 0.1, 0.5), 0.2, 0.5));
        check (std::abs (v - 6) < 0.05, "Makeup +6 dB : " + num (v));
        Unit w (kComp);
        w.set (C::Threshold, 0.3f).set (C::Ratio, 0.6f);
        Buf l = sine (1000, 0.7, 0.5), r (l.size());
        juce::MidiBuffer m;
        for (size_t at = 0; at + 128 <= l.size(); at += 128) { float* p[2] { l.data() + at, r.data() + at }; juce::AudioBuffer<float> a (p, 2, 128); w.fx->processBlock (a, m); }
        Buf quiet = sine (1000, 0.7, 0.5), low = sine (300, 0.05, 0.5), ref = low;
        Unit z (kComp);
        z.set (C::Threshold, 0.3f).set (C::Ratio, 0.6f);
        for (size_t at = 0; at + 128 <= low.size(); at += 128) { float* p[2] { quiet.data() + at, low.data() + at }; juce::AudioBuffer<float> a (p, 2, 128); z.fx->processBlock (a, m); }
        const double lowDown = db (rms (low, 0.3, 0.49) / rms (ref, 0.3, 0.49)), loudDown = db (rms (quiet, 0.3, 0.49) / rms (sine (1000, 0.7, 0.5), 0.3, 0.49));
        check (std::abs (lowDown - loudDown) < 0.3, "gauche et droite baissent ensemble : l'image stereo ne bouge pas (" + num (lowDown) + " et " + num (loudDown) + " dB)");
        check (z.fx->core->shown.load() < -5, "la reduction est montree : " + num (z.fx->core->shown.load()) + " dB");
    }

    std::printf ("\n-- 4. Transient\n");
    {
        const auto in = drum();
        const auto with = [&] (float a, float s) { Unit u (kTrans); u.set (T::Attack, a).set (T::Sustain, s); return u.run (in); };
        const auto part = [&] (const Buf& b, double from, double to) { return db (rms (b, from, to) / rms (in, from, to)); };
        const auto up = with (1, 0.5f), down = with (0, 0.5f), longer = with (0.5f, 1), shorter = with (0.5f, 0);
        check (part (up, 0.0005, 0.006) > 8 && std::abs (part (up, 0.15, 0.3)) < 0.5, "Attack +100 % : le debut " + num (part (up, 0.0005, 0.006)) + " dB, la suite " + num (part (up, 0.15, 0.3)));
        check (part (down, 0.0005, 0.006) < -8 && std::abs (part (down, 0.15, 0.3)) < 0.5, "Attack -100 % : le debut " + num (part (down, 0.0005, 0.006)) + " dB");
        check (part (longer, 0.2, 0.4) > 5 && std::abs (part (longer, 0, 0.01)) < 0.5, "Sustain +100 % : la suite " + num (part (longer, 0.2, 0.4)) + " dB, le debut " + num (part (longer, 0, 0.01)));
        check (part (shorter, 0.2, 0.4) < -5 && std::abs (part (shorter, 0, 0.01)) < 0.5, "Sustain -100 % : la suite " + num (part (shorter, 0.2, 0.4)) + " dB");
        Buf small = in;
        for (auto& x : small) x *= 0.05f;
        Unit q (kTrans);
        q.set (T::Attack, 1);
        const auto soft = q.run (small);
        check (std::abs (db (rms (soft, 0.0005, 0.006) / rms (small, 0.0005, 0.006)) - part (up, 0.0005, 0.006)) < 1.5, "un coup faible est traite comme un coup fort (pas de seuil a regler)");
        for (double hz : { 50.0, 110.0, 1000.0 })
        {
            Unit h (kTrans);
            h.set (T::Attack, 1).set (T::Sustain, 1);
            const auto s = sine (hz, 0.3, 1.5);
            const double d = db (rms (h.run (s), 1, 1.5) / rms (s, 1, 1.5));
            check (std::abs (d) < 0.6, "un son tenu de " + num (hz) + " Hz ne bouge pas : " + num (d) + " dB");
        }
        Unit c (kTrans);
        c.set (T::Attack, 1).set (T::Output, 1).set (T::SoftClip, 1);
        const auto loud = c.run (sine (100, 0.9, 0.3));
        check (peak (loud, 0, 0.3) <= 1.0 && peak (loud, 0, 0.3) > 0.9, "Soft Clip : jamais au-dela de 0 dB (" + num (peak (loud, 0, 0.3)) + ")");
        check (T::softClip (0.6f) == 0.6f, "Soft Clip : rien sous -3 dB");
        check (c.fx->core->tracePos.load() > 10, "le dessin avance");
    }

    std::printf ("\n-- 5. Filter\n");
    {
        double worst = 0;
        for (int t = 0; t < F::kTypes; ++t)
            for (float res : { 0.0f, 0.5f, 1.0f })
                for (double hz : { 100.0, 500.0, 1000.0, 2000.0, 6000.0 })
                {
                    Unit u (kFilt);
                    u.set (F::Cutoff, (float) (std::log10 (1000.0 / 20) / 3)).set (F::Resonance, res).set (F::Type, F::stepValue (t, F::kTypes));
                    const auto s = sine (hz, 0.1, 1);
                    const double got = db (rms (u.run (s), 0.6, 1) / rms (s, 0.6, 1)), want = db (F::response ((float) hz, 1000, res, F::shape (F::stepValue (t, F::kTypes))));
                    if (want > -50) worst = std::max (worst, std::abs (got - want));
                }
        check (worst < 1.0, "120 mesures : la courbe dessinee est bien celle du son (ecart au plus " + num (worst) + " dB)");
        double top = -100;
        for (bool steep : { false, true })
            for (int t = 0; t < 4; ++t)
                for (float f = 200; f < 5000; f *= 1.01f) top = std::max (top, db (F::response (f, 1000, 1, { t, steep })));
        check (top < 13, "Resonance au plus fort : pointe de " + num (top) + " dB");
        const auto quarter = [] (double from)        // LFO en mesure : la meme place du morceau donne le meme son
        {
            Unit u (kFilt);
            u.set (F::Cutoff, 0.5f).set (F::LfoRate, F::stepValue (4, 8)).set (F::LfoDepth, 0.9f);
            u.head.play = true;
            u.head.ppq = from;
            const auto out = u.run (sine (2000, 0.3, 0.5));   // 1 noire a 120
            return std::pair { rms (out, 0.05, 0.2), rms (out, 0.3, 0.45) };
        };
        const auto one = quarter (0), five = quarter (4), half = quarter (0.5);
        check (std::abs (one.first - five.first) < 1e-4 && one.first > 3 * one.second && half.second > 3 * half.first, "LFO 1/4 : ouvert sur la 1re moitie du temps, ferme sur la 2e, pareil a chaque mesure");
        Unit still (kFilt);
        still.set (F::Cutoff, 0.5f).set (F::LfoRate, F::stepValue (4, 8)).set (F::LfoDepth, 0.9f);
        const auto alone = still.run (sine (2000, 0.3, 0.5));
        check (rms (alone, 0.05, 0.2) > 3 * rms (alone, 0.3, 0.45), "a l'arret, il tourne tout seul au meme tempo");
        const auto open = [] (double amp) { Unit u (kFilt); u.set (F::Cutoff, 0.4f).set (F::Follow, 1); const auto s = sine (1500, amp, 0.6); return db (rms (u.run (s), 0.4, 0.6) / rms (s, 0.4, 0.6)); };
        check (open (0.8) > open (0.02) + 15, "Follow : un son fort ouvre le filtre (" + num (open (0.8)) + " dB, faible : " + num (open (0.02)) + ")");
        Unit d (kFilt);
        d.set (F::Drive, 1);
        const auto hot = d.run (sine (200, 0.8, 0.5));
        check (rms (hot, 0.2, 0.5) > 0.2 && peak (hot, 0.2, 0.5) < 0.8, "Drive a fond : plus epais, pas plus fort en crete (" + num (peak (hot, 0.2, 0.5)) + ")");
    }

    std::printf ("\n-- 5b. Delay (FX2)\n");
    const auto tick = [] (double seconds) { Buf b ((size_t) (seconds * kRate)); b[0] = 1; return b; };
    const auto echoes = [] (const Buf& b, double level = 0.02) { std::vector<std::pair<size_t, double>> e; for (size_t i = 1; i < b.size(); ++i) if (std::abs (b[i]) > level && (e.empty() || i > e.back().first + 400)) e.push_back ({ i, std::abs (b[i]) }); return e; };
    const auto open = [&] (Unit& u) -> Unit& { return u.set (D::LowCut, 0).set (D::HighCut, 1).set (D::Mod, 0).set (D::Mix, 0.5f); };
    {
        bool right = true;
        for (int t = 0; t < D::kTimes; ++t)
            for (double bpm : { 90.0, 120.0, 174.0 })
            {
                Unit u (kDelay);
                u.head.bpm = bpm;
                open (u).set (D::Time, (float) t / (D::kTimes - 1)).set (D::Mode, 0);
                const auto e = echoes (u.run (tick (3)));
                right &= ! e.empty() && std::abs ((double) e[0].first - D::kQuarters[t] * 60 / bpm * kRate) < 1.01 && std::abs (e[0].second - 1) < 1e-4;
            }
        check (right, "14 durees x 3 tempos : l'echo tombe juste, a un echantillon pres");
        Unit u (kDelay);
        open (u).set (D::Time, 5.0f / 13).set (D::Mode, 0).set (D::Feedback, 0.6f);
        auto l = u.run (tick (3));
        auto e = echoes (l, 0.05);
        check (e.size() == 6 && std::abs (e[1].second / e[0].second - 0.57) < 1e-3 && std::abs (e[4].second / e[3].second - 0.57) < 1e-3 && l[0] == 1.0f, "Feedback 57 % : chaque echo garde 57 % ; le son direct passe tout de suite, entier");
        Unit p (kDelay);
        open (p).set (D::Time, 5.0f / 13).set (D::Mode, 1).set (D::Feedback, 0.8f);
        l = p.run (tick (2));
        const auto a = echoes (l), b = echoes (p.right);
        check (a.size() >= 3 && b.size() >= 3 && a[0].first == 12000 && b[0].first == 24000 && a[1].first == 36000, "Ping-Pong : gauche, droite, gauche");
        Unit m (kDelay);
        open (m).set (D::Time, 5.0f / 13).set (D::Mode, 1).set (D::Width, 0);
        l = m.run (tick (1));
        check (l == m.right && ! echoes (l).empty(), "Width 0 : pareil des deux cotes");
        Unit f (kDelay);
        f.set (D::Time, 5.0f / 13).set (D::Mode, 0).set (D::Mix, 1).set (D::Mod, 0).set (D::Feedback, 1);
        Buf burst (kRate * 3);
        std::mt19937 rnd (3);
        std::normal_distribution<float> white (0, 0.2f);
        for (size_t i = 0; i < 4800; ++i) burst[i] = white (rnd);
        l = f.run (burst);
        const auto bright = [&] (double from) { double d = 0, s = 0; for (size_t i = (size_t) (from * kRate) + 1; i < (size_t) ((from + 0.1) * kRate); ++i) { d += std::pow (l[i] - l[i - 1], 2); s += std::pow (l[i], 2); } return std::sqrt (d / s); };
        check (bright (0.25) > 1.4 * bright (1.5), "High Cut : chaque echo est plus sombre (" + num (bright (0.25)) + " puis " + num (bright (1.5)) + ")");
        check (rms (l, 0, 0.1) < 1e-6, "Mix 100 % : plus de son direct");
        // Hold : la boucle tourne sans rien perdre, et n'ecoute plus
        Unit h (kDelay);
        h.set (D::Time, 8.0f / 13).set (D::Mode, 0).set (D::Mix, 0.5f).set (D::Mod, 0.6f);
        h.run (sine (300, 0.3, 1));
        h.set (D::Hold, 1);
        h.run (Buf (48000, 0.0f));
        const double before = rms (h.run (Buf (48000, 0.0f)), 0, 1);
        h.run (Buf (48000 * 60, 0.0f));
        const double after = rms (h.run (Buf (48000, 0.0f)), 0, 1);
        check (before > 0.05 && std::abs (db (after / before)) < 0.05, "Hold : apres une minute, le meme niveau (" + num (db (after / before)) + " dB)");
        h.run (sine (1000, 0.5, 1));
        check (std::abs (db (rms (h.run (Buf (48000, 0.0f)), 0, 1) / after)) < 0.05, "Hold : ce qu'on joue par-dessus n'entre pas dans la boucle");
        h.set (D::Hold, 0).set (D::Feedback, 0.3f);
        h.run (Buf (48000 * 8, 0.0f));
        check (rms (h.run (Buf (48000, 0.0f)), 0, 1) < 1e-4, "Hold eteint : les echos finissent");
        // changer de duree ou de tempo en jouant : pas de saut, pas de changement de hauteur
        Unit c (kDelay);
        c.set (D::Mode, 0).set (D::Mix, 1).set (D::Feedback, 0).set (D::Mod, 0).set (D::LowCut, 0).set (D::HighCut, 1);
        const auto moved = c.run (sine (440, 0.3, 4), 128, [&] (int at) { c.set (D::Time, (float) (at / 24000 % 2 ? 5 : 6) / 13); c.head.bpm = at > 96000 ? 128 : 120; });
        double jump = 0, wrong = 0;
        for (size_t i = 48000; i < moved.size(); ++i) jump = std::max (jump, (double) std::abs (moved[i] - moved[i - 1]));
        for (size_t at = 48000; at + 960 < moved.size(); at += 480) { int ups = 0; for (size_t i = at; i < at + 960; ++i) ups += moved[i] < 0 && moved[i + 1] >= 0; if (rms (moved, at / kRate, (at + 960) / kRate) > 0.12) wrong = std::max (wrong, std::abs (ups - 8.8)); }
        check (jump < 0.035 && wrong < 1.9, "Time et tempo changes en jouant : pas de claquement (" + num (jump * 1000) + " / 1000), meme hauteur");
        Unit k (kDelay);
        k.set (D::Feedback, 1).set (D::Time, 0).set (D::Mode, 0).set (D::LowCut, 0).set (D::HighCut, 1);
        const auto wall = k.run (sine (500, 1, 20));
        check (peak (wall, 0, 20) < 3.6, "Feedback au plus fort pendant 20 s : jamais d'emballement (crete " + num (peak (wall, 0, 20)) + ")");
        Unit slow (kDelay);
        slow.head.bpm = 20;
        slow.set (D::Time, 1).set (D::Mode, 0);
        const auto far = echoes (slow.run (tick (7)));
        check (! far.empty() && std::abs ((double) far[0].first - 6 * kRate) < 60, "1 mesure a 20 BPM (12 s) : la moitie, 6 s");
    }

    std::printf ("\n-- 5c. Reverb (FX2)\n");
    {
        const auto fall = [] (const Buf& b)          // temps pour perdre 60 dB, mesure de -5 a -35
        {
            std::vector<double> e (b.size() + 1);
            for (size_t i = b.size(); i-- > 0;) e[i] = e[i + 1] + (double) b[i] * b[i];
            double from = 0, to = 0;
            for (size_t i = 0; i < b.size() && to == 0; ++i) { const double d = 10 * std::log10 (e[i] / e[0] + 1e-30); if (from == 0 && d < -5) from = (double) i / kRate; if (d < -35) to = (double) i / kRate; }
            return 2 * (to - from);
        };
        for (int t = 0; t < V::kTypes; ++t)
        {
            std::string said;
            bool good = true;
            for (float d : { 0.2f, 0.52f, 0.85f })
                for (float size : { 0.0f, 0.6f, 1.0f })
                {
                    Unit u (kVerb);
                    u.set (V::Type, (float) t / 2).set (V::Mix, 1).set (V::Decay, d).set (V::Size, size).set (V::LowCut, 0).set (V::HighCut, 1);
                    const auto l = u.run (tick (10));
                    const double got = fall (l) / V::decay (d);
                    double lr = 0, ll = 0, rr = 0;
                    for (size_t i = 0; i < l.size(); ++i) { lr += l[i] * u.right[i]; ll += l[i] * l[i]; rr += u.right[i] * u.right[i]; }
                    good &= got > 0.75 && got < 1.15 && std::abs (lr / std::sqrt (ll * rr)) < 0.15;
                    if (size > 0.5f && size < 0.7f) said += " " + num (fall (l)) + " s (" + V::text (V::Decay, d) + ")";
                }
            check (good, std::string (V::kTypeNames[t]) + " : la duree est celle du bouton, quelle que soit la taille ; large :" + said);
        }
        std::mt19937 rnd (5);
        std::normal_distribution<float> white (0, 0.1f);
        Buf noise (kRate * 4);
        for (auto& x : noise) x = white (rnd);
        double least = 100, most = -100;
        for (int t = 0; t < V::kTypes; ++t)
            for (float d : { 0.3f, 0.52f, 0.9f })
            {
                Unit u (kVerb);
                u.set (V::Type, (float) t / 2).set (V::Mix, 1).set (V::Decay, d).set (V::LowCut, 0).set (V::HighCut, 1);
                const double g = db (rms (u.run (noise), 2.5, 4) / rms (noise, 2.5, 4));
                least = std::min (least, g);
                most = std::max (most, g);
            }
        check (least > -8 && most < 3, "changer de type ou de duree ne fait pas de saut de volume : de " + num (least) + " a " + num (most) + " dB");
        // la reverb ne sonne pas « metal » : apres 0,3 s, aucune frequence ne depasse beaucoup les autres, et le son est dense
        Unit u (kVerb);
        u.set (V::Mix, 1).set (V::LowCut, 0).set (V::HighCut, 1).set (V::Decay, 0.7f);
        const auto tail = u.run (tick (3));
        const double level = rms (tail, 0.4, 0.5);
        int over = 0;
        for (size_t i = 19200; i < 24000; ++i) over += std::abs (tail[i]) > level;
        check (over / 4800.0 > 0.26 && over / 4800.0 < 0.36, "dense comme une vraie salle (" + num (over / 48.0) + " % ; du bruit pur : 32 %)");
        const auto start = [&] (float pre) { Unit q (kVerb); q.set (V::Mix, 1).set (V::PreDelay, pre).set (V::Type, 1); const auto b = q.run (tick (1)); for (size_t i = 0; i < b.size(); ++i) if (std::abs (b[i]) > 0.002) return (double) i / kRate; return 9.0; };
        check (std::abs (start (1) - start (0) - 0.25) < 0.004 && start (0) < 0.03, "Pre-Delay : 250 ms de silence avant la reverb");
        const auto low = [&] (float cut) { Unit q (kVerb); q.set (V::Mix, 1).set (V::LowCut, cut); const auto s = sine (60, 0.3, 2); return db (rms (q.run (s), 1, 2) / rms (s, 1, 2)); };
        check (low (0.0f) - low (0.8f) > 20, "Low Cut : les graves n'entrent plus (" + num (low (0.8f) - low (0.0f)) + " dB a 60 Hz)");
        Unit w (kVerb);
        w.set (V::Mix, 1).set (V::Width, 0);
        const auto mono = w.run (tick (1));
        check (mono == w.right, "Width 0 : pareil des deux cotes");
        Unit z (kVerb);
        z.set (V::Mix, 1);
        z.run (sine (300, 0.3, 2));
        z.set (V::Freeze, 1);
        z.run (Buf (48000 * 2, 0.0f));
        const double before = rms (z.run (Buf (48000, 0.0f)), 0, 1);
        z.run (Buf (48000 * 60, 0.0f));
        const double after = rms (z.run (Buf (48000, 0.0f)), 0, 1);
        check (before > 0.03 && std::abs (db (after / before)) < 1, "Freeze : apres une minute, le meme niveau (" + num (db (after / before)) + " dB)");
        z.run (sine (1000, 0.5, 1));
        check (std::abs (db (rms (z.run (Buf (48000 * 2, 0.0f)), 0, 2) / after)) < 1, "Freeze : ce qu'on joue par-dessus n'y entre pas");
        z.set (V::Freeze, 0);
        z.run (Buf (48000 * 4, 0.0f));
        check (rms (z.run (Buf (48000, 0.0f)), 0, 1) < 1e-4, "Freeze eteint : elle s'eteint");
    }

    std::printf ("\n-- 5d. Commun a Delay et Reverb (FX2)\n");
    for (const char* id : { kDelay, kVerb })
    {
        const int duck = D::Duck, mix = D::Mix;      // memes places dans les deux
        check (V::Duck == duck && V::Mix == mix, "memes places");
        const auto wet = [&] (float amount)          // l'effet seul, pendant un son fort puis juste apres
        {
            Unit u (id);
            u.set (mix, 1).set (duck, amount);
            Buf in = sine (400, 0.5, 2);
            in.resize (kRate * 4);
            const auto out = u.run (in);
            return std::pair { rms (out, 1, 2), rms (out, 2.5, 2.9) };
        };
        const auto off = wet (0), on = wet (1);
        check (db (on.first / off.first) < -20 && std::abs (db (on.second / off.second)) < 0.7, std::string (id) + " : Duck : " + num (db (on.first / off.first)) + " dB pendant le son, " + num (db (on.second / off.second)) + " dB dans le trou");
        Unit u (id);
        u.set (mix, 0.5f).set (duck == D::Duck ? (juce::String (id) == kDelay ? (int) D::Feedback : (int) V::Decay) : 0, 1);
        u.run (sine (400, 0.5, 2));
        const double ringing = rms (u.run (Buf (4800, 0.0f)), 0, 0.1);
        u.fx->core->silence = true;                  // Shift + MUTE
        const auto cut = u.run (Buf (48000 * 12, 0.0f));
        double jump = 0;
        for (size_t i = 1; i < cut.size(); ++i) jump = std::max (jump, (double) std::abs (cut[i] - cut[i - 1]));
        check (ringing > 0.05 && peak (cut, 0.006, 12) == 0 && jump < 0.1, std::string (id) + " : Shift + MUTE : silence en 5 ms, sans claquer, et rien ne revient");
        check (rms (u.run (sine (400, 0.5, 2)), 1, 2) > 0.3, std::string (id) + " : puis il repart normalement");
        const auto quiet = u.run (Buf (48000 * 200, 0.0f));
        check (peak (quiet, 190, 200) < 1e-5, std::string (id) + " : silence en entree : la queue finit");
    }
    {
        // Sur un bus : Mix part de 100 % ; un preset n'y touche pas ; le projet a le dernier mot
        PluginRack rack;
        juce::String name;
        const auto mixOf = [&] (int slot) { return dynamic_cast<fuzzyfx::Effect*> (rack.owned[(size_t) slot]->plugin.get())->knobs[D::Mix]; };
        const int bus = PluginRack::fxSlot (PluginRack::busChain (0), 0), track = PluginRack::fxSlot (3, 0), last = PluginRack::fxSlot (PluginRack::multiChain (15), 3);
        const auto verb = file (*fzfx::find (kVerb));
        rack.load (bus, verb, kRate, 128, name);
        rack.load (track, verb, kRate, 128, name);
        rack.load (last, file (*fzfx::find (kDelay)), kRate, 128, name);
        check (mixOf (bus)->value.load() == 1.0f && mixOf (track)->value.load() == 0.25f && mixOf (last)->value.load() == 0.30f, "Mix au depart : bus 100 %, voie 25 %, Delay 30 %");
        auto* fx = dynamic_cast<fuzzyfx::Effect*> (rack.owned[(size_t) bus]->plugin.get());
        fx->applyPreset (2);
        check (mixOf (bus)->value.load() == 1.0f && ! fx->presetChanged() && mixOf (bus)->home == 1.0f, "un preset ne change pas Mix ; double-clic sur le bus : 100 %");
        mixOf (bus)->setValue (0.6f);
        const auto kept = dir.getChildFile ("bus.fzplugin");
        rack.save (bus, kept);
        rack.load (bus, kept, kRate, 128, name);
        check (std::abs (mixOf (bus)->value.load() - 0.6f) < 1e-6f, "projet rouvert : le Mix choisi reste");
        // Shift + MUTE passe bien par le moteur ; un effet coupe finit de sonner
        rack.load (track, file (*fzfx::find (kDelay)), kRate, 128, name);
        rack.setParam (track, D::Hold, 0); rack.setParam (track, D::Feedback, 0.8f); rack.setParam (track, D::Mix, 1);
        const auto play = [&] (Buf l) { Buf r = l; for (size_t at = 0; at + 128 <= l.size(); at += 128) rack.processChain (3, l.data() + at, r.data() + at, 128); return l; };
        play (sine (400, 0.5, 1));
        const double alive = rms (play (Buf (24064, 0.0f)), 0, 0.5);
        rack.panic();
        const double dead = rms (play (Buf (48000, 0.0f)), 0.05, 1);
        check (alive > 0.03 && dead == 0, "tout couper (Shift + MUTE) : les echos aussi");
    }

    std::printf ("\n-- 5e. Maximizer (FX3)\n");
    {
        const int late = [] { Unit u (kMaxi); return u.fx->getLatencySamples(); }();
        check (late > 80 && late < 110, "retard : " + num (1000.0 * late / kRate) + " ms, annonce");
        const float minus1 = 11.0f / 12;
        // batterie, basse et charleston : fort, avec des aigus
        std::mt19937 rnd (11);
        std::normal_distribution<float> white (0, 1);
        Buf song (kRate * 6);
        float n1 = 0, n2 = 0;
        for (size_t i = 0; i < song.size(); ++i)
        {
            const double t = (double) i / kRate, k = std::fmod (t, 0.5), h = std::fmod (t, 0.125);
            const float n0 = white (rnd), hat = 0.25f * n0 + 0.5f * n1 + 0.25f * n2;
            n2 = n1; n1 = n0;
            song[i] = (float) (0.55 * std::exp (-k * 8) * std::sin (2 * 3.14159265 * (50 + 120 * std::exp (-k * 40)) * k) + 0.2 * std::exp (-h * 50) * hat + 0.12 * std::sin (2 * 3.14159265 * 110 * t));
        }
        const auto between = [] (const Buf& b, double from)   // crete reelle, 8 fois plus fin, avec un autre calcul que celui de l'effet
        {
            double top = 0;
            for (size_t n = (size_t) (from * kRate); n + 32 < b.size(); ++n)
                if (std::abs (b[n]) > 0.5f)
                    for (int p = -4; p < 4; ++p)
                    {
                        double v = 0;
                        for (int k = -31; k <= 31; ++k) { const double d = k - p / 8.0; v += b[(size_t) ((long) n + k)] * (std::abs (d) < 1e-9 ? 1 : std::sin (3.14159265358979 * d) / (3.14159265358979 * d)) * (0.5 + 0.5 * std::cos (3.14159265358979 * d / 32)); }
                        top = std::max (top, std::abs (v));
                    }
            return db (top);
        };
        {
            Unit u (kMaxi);
            Buf quiet = song;
            for (auto& x : quiet) x *= 0.5f;
            const auto out = u.run (quiet);
            double off = 0;
            for (size_t i = 2000; i < out.size(); ++i) off = std::max (off, (double) std::abs (out[i] - quiet[i - (size_t) late]));
            check (off == 0, "sous la limite, Gain a 0 : le son d'origine, au bit pres");
        }
        double worst = -100, worst2 = -100, least = 0;
        for (float g : { 0.25f, 0.5f, 1.0f })
            for (float p : { 0.0f, 0.4f, 1.0f })
                for (float a : { 0.0f, 1.0f })
                    for (float r : { 0.0f, 0.5f })
                    {
                        Unit u (kMaxi);
                        u.set (M::Gain, g).set (M::Punch, p).set (M::Auto, a).set (M::Release, r).set (M::Ceiling, minus1);
                        const auto out = u.run (song);
                        worst = std::max (worst, db (peak (out, 0.1, 6)));
                        worst2 = std::max (worst2, between (out, 5));
                        least = std::min (least, db (peak (out, 1, 6)));
                    }
        check (worst < -0.999 && least > -1.3, "36 reglages : la crete reste a -1 dB (de " + num (least) + " a " + num (worst) + ")");
        check (worst2 < -0.7, "entre deux echantillons aussi : " + num (worst2) + " dB au plus");
        for (double hz : { 45.0, 1000.0 })
        {
            Unit u (kMaxi);
            u.set (M::Gain, 0.5f).set (M::Punch, 0.4f);
            const auto out = u.run (sine (hz, 0.5, 3));
            double a = 0, b = 0, all = 0;
            for (size_t i = (size_t) kRate; i < (size_t) (2 * kRate); ++i) { const double w = 2 * 3.14159265358979 * hz * (double) i / kRate; a += out[i] * std::sin (w); b += out[i] * std::cos (w); all += (double) out[i] * out[i]; }
            const double pure = 2 * (a * a + b * b) / kRate, bad = 100 * std::sqrt (std::max (0.0, all - pure) / pure);
            check (bad < 0.1, "un son tenu de " + num (hz) + " Hz, pousse de 6 dB trop haut : distorsion " + num (bad) + " %");
        }
        {
            const auto first = [&] (float p) { Unit u (kMaxi); u.set (M::Gain, 0.5f).set (M::Punch, p); const auto o = u.run (song); return db (rms (o, 4.002, 4.012) / rms (o, 4.1, 4.4)); };
            check (first (1) > first (0) + 0.5, "Punch : l'attaque ressort mieux (+" + num (first (1) - first (0)) + " dB par rapport a la suite)");
            Unit s (kMaxi), f (kMaxi);
            Buf two = sine (1000, 0.9, 2);
            for (size_t i = (size_t) (kRate / 2); i < two.size(); ++i) two[i] *= 0.1f;
            const auto after = [&] (Unit& u, float r) { u.set (M::Gain, 0.5f).set (M::Auto, 0).set (M::Release, r); const auto o = u.run (two); return db (rms (o, 0.55, 0.60) / rms (o, 1.8, 2)); };
            const double slow = after (s, 0.8f), quick = after (f, 0.1f);
            check (quick > -1 && slow < -6, "Release : court, le volume revient tout de suite (" + num (quick) + " dB) ; long, plus tard (" + num (slow) + " dB)");
        }
        {
            const auto lufs = [&] (double hz, double level) { Unit u (kMaxi); u.set (M::Ceiling, 1); u.run (sine (hz, std::pow (10, level / 20), 4)); return (double) u.fx->core->loudness.load(); };
            check (std::abs (lufs (997, -23) + 23) < 0.1, "Loudness : la mire de la norme a -23 donne " + num (lufs (997, -23)) + " LUFS");
            check (std::abs (lufs (100, -20) + 21.8) < 0.1, "et les graves comptent un peu moins, comme dans la norme (" + num (lufs (100, -20)) + ")");
            Unit u (kMaxi);
            u.set (M::Gain, 0.4f).set (M::Same, 1);
            const auto out = u.run (song);
            Unit w (kMaxi);
            w.set (M::Gain, 0.4f);
            const auto loud = w.run (song);
            const double same = db (rms (out, 4, 6) / rms (song, 4, 6)), more = db (rms (loud, 4, 6) / rms (song, 4, 6));
            check (std::abs (same) < 1.5 && more > 4, "Same Level : le meme volume qu'a l'entree (" + num (same) + " dB ; sans : +" + num (more) + ")");
            juce::MemoryBlock kept;
            u.fx->getStateInformation (kept);
            Unit back (kMaxi);
            back.fx->setStateInformation (kept.getData(), (int) kept.getSize());
            check (back.fx->knobs[M::Gain]->value.load() > 0.39f && back.fx->knobs[M::Same]->value.load() == 0.0f, "projet rouvert : les reglages reviennent, Same Level est eteint");
            u.fx->applyPreset (1);
            check (u.fx->knobs[M::Same]->value.load() == 1.0f && ! u.fx->presetChanged(), "un preset ne touche pas a Same Level : on peut les comparer");
        }
        {
            Unit u (kMaxi);                          // allume, eteint : fondu vers le son direct (c'est le rack qui le demande)
            u.set (M::Gain, 0.3f);
            const auto s = sine (200, 0.4, 2);
            const auto out = u.run (s, 128, [&] (int at) { u.fx->core->wanted = at / 9600 % 2 == 0; });
            double jump = 0;
            for (size_t i = 1; i < out.size(); ++i) jump = std::max (jump, (double) std::abs (out[i] - out[i - 1]));
            check (jump < 0.035 && std::abs (db (rms (out, 0.25, 0.39) / rms (s, 0.25, 0.39))) < 0.01, "allume et eteint en jouant : pas de claquement (" + num (jump * 1000) + " / 1000), et eteint = le son d'origine");
        }
    }

    std::printf ("\n-- 5f. EQ (FX4)\n");
    {
        const auto near = [] (double a, double b, double by) { return std::abs (a - b) < by; };
        const auto heard = [] (Unit& u, double hz, double rate = kRate) { u.fx->prepareToPlay (rate, 128); const auto s = sine (hz, 0.05, 1.2, rate); return db (rms (u.run (s), 0.7, 1.2, rate) / rms (s, 0.7, 1.2, rate)); };
        const auto set = [] (Unit& u, const std::vector<float>& v) -> Unit& { for (size_t i = 0; i < v.size(); ++i) u.fx->knobs[i]->setValue (v[i]); return u; };
        {
            Unit u (kEq);
            Buf in (48000);
            std::mt19937 rnd (4);
            std::normal_distribution<float> white (0, 0.2f);
            for (auto& x : in) x = white (rnd);
            check (u.run (in) == in, "au depart, tout est plat : le son d'origine, au bit pres, sans retard");
            u.set (Q::Mid1Gain, 0.9f).set (Q::LowCut, 0.4f).set (Q::HighGain, 0.2f).set (Q::Output, 0.7f);
            u.run (in);
            u.set (Q::Mid1Gain, 0.5f).set (Q::LowCut, 0).set (Q::HighGain, 0.5f).set (Q::Output, 0.5f);
            u.run (in);
            check (u.run (in) == in, "regle puis remis a zero : de nouveau le son d'origine, au bit pres");
        }
        Unit u (kEq);
        set (u, Q::preset (100, { 120, 0 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 8000, 0 }, 0, 0));
        check (near (heard (u, 100), -3, 0.1) && near (heard (u, 50), -24.1, 0.5) && near (heard (u, 1000), 0, 0.05), "Low Cut a 100 Hz : " + num (heard (u, 100)) + " dB a 100, " + num (heard (u, 50)) + " a 50 (24 dB par octave)");
        set (u, Q::preset (0, { 120, 0 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 8000, 0 }, 5000, 0));
        check (near (heard (u, 5000), -3, 0.1) && heard (u, 10000) < -23 && near (heard (u, 500), 0, 0.05), "High Cut a 5 kHz : " + num (heard (u, 5000)) + " dB a 5 kHz, " + num (heard (u, 10000)) + " a 10");
        set (u, Q::preset (0, { 120, 6 }, { 400, 0, 1 }, { 2500, 0, 1 }, { 8000, -9 }, 0, 0));
        check (near (heard (u, 25), 6, 0.2) && near (heard (u, 120), 3, 0.2) && near (heard (u, 1000), 0, 0.2) && near (heard (u, 8000), -4.5, 0.2) && heard (u, 19000) < -8, "Low +6 et High -9 : tout le grave, tout l'aigu, le milieu ne bouge pas");
        set (u, Q::preset (0, { 120, 0 }, { 1000, -12, 1 }, { 2500, 0, 1 }, { 8000, 0 }, 0, 0));
        check (near (heard (u, 1000), -12, 0.1) && near (heard (u, 1000 * std::sqrt (0.5)), -6, 0.2) && near (heard (u, 1000 * std::sqrt (2.0)), -6, 0.2), "Mid : -12 dB au point, -6 a une demi-octave : Width dit vrai");
        std::mt19937 rnd (8);
        std::uniform_real_distribution<float> any (0, 1);
        double worst = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (int n = 0; n < 25; ++n)
            {
                Unit z (kEq, rate);
                std::array<float, Q::Count> v {};
                for (size_t i = 0; i < v.size(); ++i) z.fx->knobs[i]->setValue (v[i] = any (rnd));
                const double hz = 30 * std::pow (500.0, (double) any (rnd)), want = Q::response ((float) hz, v.data(), rate);
                if (want > -45) worst = std::max (worst, std::abs (heard (z, hz, rate) - want));
            }
        check (worst < 0.1, "75 reglages au hasard, trois frequences de carte : la courbe dessinee est celle du son (ecart au plus " + num (worst) + " dB)");
        Unit c (kEq);
        const auto s = sine (150, 0.3, 3);
        const auto moved = c.run (s, 128, [&] (int at) { const bool a = at / 9600 % 2 == 0; c.set (Q::LowCut, a ? 0.0f : 0.5f).set (Q::HighCut, a ? 1.0f : 0.2f).set (Q::Mid1Freq, a ? 0.1f : 0.6f).set (Q::Mid1Gain, a ? 0.7f : 0.3f).set (Q::LowGain, a ? 0.6f : 0.4f); });
        double jump = 0;
        for (size_t i = 1; i < moved.size(); ++i) jump = std::max (jump, (double) std::abs (moved[i] - moved[i - 1]));
        check (jump < 0.02, "points deplaces d'un coup en jouant : pas de claquement (" + num (jump * 1000) + " / 1000)");
        bool sane = true;
        for (const auto& p : u.fx->spec.presets)
        {
            float most = -100;
            for (float f = 25; f < 18000; f *= 1.1f) most = std::max (most, Q::response (f, p.values.data(), 48000));
            sane &= most < 8 && p.values.size() == Q::Count && std::all_of (p.values.begin(), p.values.end(), [] (float x) { return x >= 0 && x <= 1; });
        }
        check (sane, "presets : aucun ne pousse a plus de 8 dB");
    }

    std::printf ("\n-- 5g. Fuzzy Bass (SY1)\n");
    {
        static juce::File sound, sound2;             // (une classe locale ne voit que ce qui est statique)
        sound = file (*fzfx::find ("fuzzy.bass"));
        sound2 = file (*fzfx::find ("fuzzy.synth"));
        // Le vrai chemin : le synthe est pose sur un pad, les notes passent par le moteur
        struct Pad
        {
            PluginRack rack;
            fuzzyfx::Effect* fx = nullptr;
            juce::String error;
            int block;
            Buf right;
            explicit Pad (int b = 128, bool synth = false) : block (b)
            {
                juce::String name;
                error = rack.load (5, synth ? sound2 : sound, kRate, 512, name);
                fx = dynamic_cast<fuzzyfx::Effect*> (rack.owned[5]->plugin.get());
            }
            Pad& set (int p, float v) { fx->knobs[(size_t) p]->setValue (v); return *this; }
            Pad& plain() { return set (S::Wave, 1).set (S::Sub, 0).set (S::Fat, 0).set (S::Drive, 0).set (S::Cutoff, 0.8f).set (S::Resonance, 0).set (S::FilterEnv, 0).set (S::Sustain, 1).set (S::Attack, 0).set (S::Octave, 2.0f / 3); }
            // notes : { moment (s), note, force, duree (s ; 0 : tenue, -1 : fin de cette note) }
            struct Ev { double at; int note, force; double gate; };
            Buf play (std::vector<Ev> notes, double seconds)
            {
                Buf out;
                right.clear();
                const auto total = (size_t) (seconds * kRate);
                std::array<PluginSlot*, 256> active {};
                size_t next = 0;
                while (out.size() < total)
                {
                    while (next < notes.size() && notes[next].at * kRate <= (double) out.size() + 0.5)
                    {
                        const auto& e = notes[next++];
                        if (e.gate < 0) rack.noteOff (5, e.note);
                        else rack.noteOn (5, e.note, e.force, (int) (e.gate * kRate), 64);
                    }
                    const int n = rack.process (block, active);
                    const float* l = n == 1 ? active[0]->buffer.getReadPointer (0) : nullptr;
                    const float* r = n == 1 ? active[0]->buffer.getReadPointer (1) : nullptr;
                    for (int i = 0; i < block; ++i) { out.push_back (l != nullptr ? l[i] : 0.0f); right.push_back (r != nullptr ? r[i] : 0.0f); }
                }
                return out;
            }
        };
        // la hauteur entre deux instants : la phase avance de combien ?
        const auto pitchOf = [] (const Buf& b, double from, double to)
        {
            double first = -1, last = 0;
            int count = 0;
            for (auto i = (size_t) (from * kRate) + 1; i < (size_t) (to * kRate); ++i)
                if (b[i - 1] < 0 && b[i] >= 0) { last = (double) i - (double) b[i] / ((double) b[i] - (double) b[i - 1]); if (first < 0) first = last; else ++count; }
            return count == 0 ? 0.0 : 69 + 12 * std::log2 (kRate * count / (last - first) / 440);
        };
        const auto jumpOf = [] (const Buf& b, double from = 0) { double j = 0; for (auto i = (size_t) (from * kRate) + 1; i < b.size(); ++i) j = std::max (j, (double) std::abs (b[i] - b[i - 1])); return j; };
        {
            Pad p;
            check (p.error.isEmpty() && p.fx != nullptr && p.rack.owned[5]->description.isInstrument && p.rack.paramCount (5) == 16, "pose sur un pad : un instrument, 16 reglages");
            const auto silent = p.play ({}, 0.2);
            check (peak (silent, 0, 0.2) == 0, "sans note : silence complet");
            double worst = 0;
            for (int note : { 28, 36, 45, 60, 72 })
            {
                Pad q;
                q.plain();
                worst = std::max (worst, std::abs (pitchOf (q.play ({ { 0, note, 100, 0 } }, 1.2), 0.2, 1.2) - note));
            }
            check (worst < 0.01, "juste, de E1 a C5 (ecart au plus " + num (100 * worst) + " centieme de demi-ton)");
            Pad o;
            o.plain().set (S::Octave, 0);
            check (std::abs (pitchOf (o.play ({ { 0, 60, 100, 0 } }, 1.2), 0.2, 1.2) - 36) < 0.01, "Octave -2 : deux octaves plus bas");
        }
        {
            Pad a (64), b (512);
            const std::vector<Pad::Ev> tune { { 0, 48, 100, 0.2 }, { 0.256, 51, 80, 0.2 }, { 0.512, 43, 120, 0.3 } };
            a.set (S::Slide, 0.4f); b.set (S::Slide, 0.4f);
            const auto x = a.play (tune, 1), y = b.play (tune, 1);
            check (std::equal (x.begin(), x.begin() + 47000, y.begin()), "le meme son quelle que soit la taille des blocs de la carte");
            Pad c;
            const auto z = c.play ({ { 0, 40, 100, 0.2 }, { 1.024, 40, 100, 0.2 } }, 2);
            double off = 0;
            for (size_t i = 0; i < 9600; ++i) off = std::max (off, (double) std::abs (z[i] - z[i + (size_t) (1.024 * kRate)]));
            check (off < 1e-4, "chaque attaque depuis le silence est pareille");
        }
        {
            Pad p;
            p.plain();
            const auto x = p.play ({ { 0, 48, 100, 0 }, { 0, 52, 100, 0 }, { 0, 55, 100, 0 }, { 0.5, 55, 0, -1 }, { 1.0, 48, 0, -1 }, { 1.0, 52, 0, -1 } }, 2);
            check (std::abs (pitchOf (x, 0.1, 0.45) - 55) < 0.02, "un accord : la derniere note seulement");
            check (std::abs (pitchOf (x, 0.6, 0.95) - 52) < 0.02, "la touche du haut lachee : retour a celle d'avant, encore tenue");
            check (peak (x, 1.5, 2) == 0, "tout lache : silence");
        }
        // Glide (choix 1a) : comme un pattern a 120 BPM : une ligne = 125 ms, chaque note s'arrete 12,5 ms avant la suivante
        const auto slides = [&] (float glide, double gap, bool playing = false)
        {
            Pad p;
            p.plain().set (S::Slide, glide);
            if (playing) { p.rack.clock.tempo = 120.0; p.rack.clock.playing = true; }
            const double second = 0.512;
            const auto x = p.play ({ { 0, 36, 100, second - gap }, { second, 48, 100, 0.6 } }, 1.2);
            return std::tuple { pitchOf (x, second + 0.004, second + 0.05), pitchOf (x, second + 0.35, second + 0.55), rms (x, second - 0.03, second + 0.03) / rms (x, 0.3, 0.45), jumpOf (x) };
        };
        const auto [start1, end1, level1, jump1] = slides (0.7f, 0.0125);
        check (start1 < 46.5 && std::abs (end1 - 48) < 0.1, "Glide : deux notes qui se touchent glissent (" + num (start1) + " puis " + num (end1) + ")");
        check (level1 > 0.93 && level1 < 1.07, "sans trou de volume entre les deux (" + num (100 * level1) + " %)");
        const auto [start2, end2, level2, jump2] = slides (0.7f, 0.1375);
        check (std::abs (start2 - 48) < 0.3, "une ligne vide entre les deux : pas de glisse (" + num (start2) + ")");
        const auto [start3, end3, level3, jump3] = slides (0, 0.0125);
        check (std::abs (start3 - 48) < 0.3, "Glide a Off : jamais (" + num (start3) + ")");
        check (std::max ({ jump1, jump2, jump3 }) < 0.12, "aucun claquement au changement de note (" + num (std::max ({ jump1, jump2, jump3 })) + ")");
        juce::ignoreUnused (end2, end3, level2, level3);
        {
            // Swing a fond, morceau en lecture : le trou fait 0,6 ligne ; en jouant a la main, un tel trou est un vrai silence
            const auto core = [&] (bool playing)
            {
                auto c = fzfx::find ("fuzzy.bass")->make();
                c->prepare (kRate);
                Pad p;
                p.plain().set (S::Slide, 0.7f);
                std::array<float, fzfx::kMaxParams> v {};
                for (size_t i = 0; i < 16; ++i) v[i] = p.fx->knobs[i]->value.load();
                Buf l (48000), r (48000);
                c->notes[0] = { 0, fzfx::Note::On, 36, 0.8f };
                c->notes[1] = { 20400, fzfx::Note::Off, 36, 0 };
                c->notes[2] = { 24000, fzfx::Note::On, 48, 0.8f };
                c->noteCount = 3;
                fzfx::SongTime t;
                t.playing = playing;
                c->process (l.data(), r.data(), 48000, v.data(), t);
                return pitchOf (l, 0.504, 0.55);
            };
            check (core (true) < 46.5 && std::abs (core (false) - 48) < 0.3, "avec le Swing, les notes qui se suivent glissent encore (" + num (core (true)) + ")");
        }
        {
            Pad p;
            p.set (S::Sustain, 1).set (S::Slide, 0.4f);
            p.play ({ { 0, 40, 110, 0 } }, 0.5);
            const double loud = p.fx->core->outPeak.load();
            p.rack.panic();
            const auto after = p.play ({}, 0.5);
            check (loud > 0.05 && peak (after, 0.02, 0.5) == 0 && jumpOf (after) < 0.1, "Shift + MUTE : silence en 20 ms, sans claquer");
            const auto again = p.play ({ { 0, 40, 110, 0 } }, 0.3);
            check (peak (again, 0.05, 0.3) > 0.05, "puis il rejoue");
            Pad soft, hard, same1, same2;
            const auto l1 = rms (soft.set (S::Velocity, 1).play ({ { 0, 40, 40, 0 } }, 0.5), 0.05, 0.4), l2 = rms (hard.set (S::Velocity, 1).play ({ { 0, 40, 127, 0 } }, 0.5), 0.05, 0.4);
            const auto l3 = rms (same1.set (S::Velocity, 0).play ({ { 0, 40, 40, 0 } }, 0.5), 0.05, 0.4), l4 = rms (same2.set (S::Velocity, 0).play ({ { 0, 40, 127, 0 } }, 0.5), 0.05, 0.4);
            check (db (l2 / l1) > 10 && std::abs (db (l4 / l3)) < 0.05, "Velocity : a 100 % la force compte (" + num (db (l2 / l1)) + " dB), a 0 plus du tout");
        }
        {
            double least = 0, most = -100, clicks = 0;
            for (const auto& preset : fzfx::find ("fuzzy.bass")->presets)
            {
                Pad p;
                for (size_t i = 0; i < 16; ++i) p.fx->knobs[i]->setValue (preset.values[i]);
                const auto x = p.play ({ { 0, 48, 100, 0.4 }, { 0.512, 55, 100, 0.4 } }, 2);
                const double top = db (peak (x, 0, 1));
                least = std::min (least, top);
                most = std::max (most, top);
                clicks = std::max (clicks, (double) std::abs (x.back()));
            }
            check (least > -14 && most < -4, "les 10 presets : meme niveau a peu pres (cretes de " + num (least) + " a " + num (most) + " dB)");
            std::mt19937 rnd (9);
            std::uniform_real_distribution<float> any (0, 1);
            double wild = 0;
            bool fine = true;
            for (int k = 0; k < 40; ++k)
            {
                Pad p (k % 2 ? 128 : 37);
                std::vector<Pad::Ev> tune;
                for (int i = 0; i < 12; ++i) tune.push_back ({ i * 0.08, 20 + (int) (90 * any (rnd)), 1 + (int) (126 * any (rnd)), 0.02 + 0.1 * any (rnd) });
                for (int i = 0; i < 16; ++i) p.set (i, any (rnd));
                p.set (S::Resonance, k % 3 ? any (rnd) : 1.0f);
                const auto x = p.play (tune, 1);
                for (float y : x) { fine &= std::isfinite (y); wild = std::max (wild, (double) std::abs (y)); }
            }
            check (fine && wild < 4, "40 sons au hasard, notes au hasard : rien ne s'emballe (crete " + num (wild) + ")");
            Pad p;
            p.set (S::Cutoff, 0.61f).set (S::Wave, 1.0f / 3);
            const auto kept = dir.getChildFile ("bass.fzplugin");
            p.rack.save (5, kept);
            juce::String name;
            p.rack.load (5, kept, kRate, 128, name);
            const auto* back = dynamic_cast<fuzzyfx::Effect*> (p.rack.owned[5]->plugin.get());
            check (std::abs (back->knobs[S::Cutoff]->value.load() - 0.61f) < 1e-6f && back->knobs[S::Wave]->getCurrentValueAsText() == "Square", "projet rouvert : les reglages reviennent");
        }
        {
            Pad p;
            std::unique_ptr<juce::AudioProcessorEditor> e (p.fx->createEditor());
            auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
            ed->choices[1]->click();
            ed->choices[4]->click();
            check (ed->dials.size() == 14 && ed->getHeight() == 538 && ed->choices[1]->on && ! ed->choices[0]->on && p.fx->knobs[S::Wave]->getCurrentValueAsText() == "Square" && p.fx->knobs[S::Octave]->getCurrentValueAsText() == "-2", "fenetre : 14 boutons a tourner, Wave et Octave");
            bool inside = true;
            for (const auto& d : ed->dials) inside &= ed->getLocalBounds().contains (d->getBounds()) && d->getWidth() > 0;
            check (inside, "tout tient dans la fenetre");
            const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
            for (int k : { 0, 2 })
            {
                p.fx->applyPreset (k);
                ed->refresh();
                const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
                if (shots != juce::File()) { const auto f = shots.getChildFile (k == 0 ? "fuzzy-bass.png" : "fuzzy-bass-acid.png"); f.deleteFile(); juce::FileOutputStream o2 (f); juce::PNGImageFormat().writeImageToStream (image, o2); }
            }
        }

        std::printf ("\n-- 5h. Fuzzy Synth (SY2)\n");
        const auto bare = [] (Pad& p) -> Pad& { return p.set (P::Wave1, 1).set (P::Mix2, 0).set (P::Unison, 0).set (P::Chorus, 0).set (P::Drive, 0).set (P::LfoDepth, 0).set (P::Cutoff, 0.9f).set (P::Resonance, 0).set (P::FilterEnv, 0).set (P::Attack, 0).set (P::Sustain, 1).set (P::Release, 0.2f).set (P::Width, 0); };
        const auto part = [] (const Buf& b, double note, double from, double to)   // force de cette note dans le son (dB)
        {
            const double hz = 440 * std::exp2 ((note - 69) / 12);
            double c = 0, s = 0, w = 0;
            const auto a = (size_t) (from * kRate), e = (size_t) (to * kRate);
            for (size_t i = a; i < e; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * (double) (i - a) / (double) (e - a)), t = 2 * 3.14159265358979 * hz * (double) i / kRate; c += h * b[i] * std::cos (t); s += h * b[i] * std::sin (t); w += h; }
            return db (2 * std::sqrt (c * c + s * s) / w + 1e-9);
        };
        {
            Pad p (128, true);
            check (p.error.isEmpty() && p.rack.owned[5]->description.isInstrument && p.rack.paramCount (5) == 24, "pose sur un pad : un instrument, 24 reglages");
            const auto silent = p.play ({}, 0.2);
            check (peak (silent, 0, 0.2) == 0, "sans note : silence complet");
            double worst = 0;
            for (int note : { 36, 48, 60, 72, 84 }) { Pad q (128, true); worst = std::max (worst, std::abs (pitchOf (bare (q).play ({ { 0, note, 100, 0 } }, 1.2), 0.2, 1.2) - note)); }
            check (worst < 0.01, "juste, de C2 a C6");
            Pad t (128, true);
            bare (t).set (P::Mix2, 1).set (P::Wave2, 1).set (P::Tune2, 19.0f / 24);
            const auto x = t.play ({ { 0, 60, 100, 0 } }, 1.2);
            check (part (x, 67, 0.2, 1.2) > -40 && std::abs (part (x, 67, 0.2, 1.2) - part (x, 60, 0.2, 1.2) - 6) < 0.6 && t.fx->knobs[P::Tune2]->getCurrentValueAsText() == "+7", "Tune 2 a +7 : une touche donne aussi la quinte");
        }
        {
            Pad p (128, true);
            bare (p);
            const std::vector<int> chord { 48, 52, 55, 59, 62, 65, 69, 72 };
            std::vector<Pad::Ev> ev;
            for (int n : chord) ev.push_back ({ 0, n, 100, 0 });
            const auto x = p.play (ev, 1.2);
            double least = 0;
            for (int n : chord) least = std::min (least, part (x, n, 0.2, 1.2));
            check (least > -32 && part (x, 50, 0.2, 1.2) < least - 30, "un accord de 8 notes : elles sont toutes la (la plus faible a " + num (least) + " dB)");
            const auto y = p.play ({ { 0, 76, 100, 0 }, { 0.5, 52, 0, -1 } }, 1.5);
            const auto* core = dynamic_cast<fzfx::poly::Synth*> (p.fx->core.get());
            check (part (y, 76, 0.1, 0.5) > -32 && part (y, 48, 0.2, 0.5) < -60 && core->sounding() == 7 && jumpOf (y) < 0.2, "une 9e : elle prend la place de la plus ancienne ; puis une lachee : il en reste 7");
            p.play ({ { 0, -1, 0, -1 } }, 1.5);
            check (core->sounding() == 0, "tout lache : plus rien ne calcule");
            Pad r (128, true);
            bare (r).set (P::Release, 0.7f);
            r.play ({ { 0, 60, 100, 0.1 }, { 0.2, 60, 100, 0.1 }, { 0.4, 60, 100, 0.1 } }, 0.6);
            check (dynamic_cast<fzfx::poly::Synth*> (r.fx->core.get())->sounding() == 1, "la meme note rejouee : une seule voix");
        }
        {
            Pad a (64, true), b (512, true);
            const std::vector<Pad::Ev> tune { { 0, 48, 100, 0.2 }, { 0, 55, 90, 0.2 }, { 0.256, 51, 80, 0.2 }, { 0.512, 43, 120, 0.3 } };
            const auto x = a.play (tune, 1), y = b.play (tune, 1);
            check (std::equal (x.begin(), x.begin() + 47000, y.begin()), "le meme son quelle que soit la taille des blocs de la carte");
            // Mono : la regle de Fuzzy Bass
            const auto lead = [&] (float glide, double gap)
            {
                Pad p (128, true);
                bare (p).set (P::Play, 1).set (P::Slide, glide);
                const auto z = p.play ({ { 0, 48, 100, 0.512 - gap }, { 0.512, 60, 100, 0.6 } }, 1.2);
                return std::pair { pitchOf (z, 0.516, 0.55), jumpOf (z) };
            };
            const auto near = lead (0.7f, 0.0125), far = lead (0.7f, 0.1375), off = lead (0, 0.0125);
            check (near.first < 58.5 && std::abs (far.first - 60) < 0.3 && std::abs (off.first - 60) < 0.3, "Mono, Glide : glisse seulement si les notes se touchent (" + num (near.first) + ", " + num (far.first) + ", " + num (off.first) + ")");
            check (std::max ({ near.second, far.second, off.second }) < 0.1, "sans claquement");
            Pad c (128, true);
            const auto w = bare (c).set (P::Play, 1).play ({ { 0, 48, 100, 0 }, { 0, 55, 100, 0 } }, 0.8);
            check (std::abs (pitchOf (w, 0.2, 0.8) - 55) < 0.02, "Mono : une note a la fois, la derniere");
        }
        {
            const auto wide = [&] (int what, float w) { Pad p (128, true); bare (p).set (P::Wave1, 0).set (P::Width, w).set (what, 1); const auto l = p.play ({ { 0, 48, 100, 0 }, { 0, 55, 100, 0 } }, 1.5); double lr = 0, ll = 0, rr = 0; for (size_t i = 24000; i < l.size(); ++i) { lr += l[i] * p.right[i]; ll += l[i] * l[i]; rr += p.right[i] * p.right[i]; } return lr / std::sqrt (ll * rr); };
            check (wide (P::Unison, 1) < 0.75 && wide (P::Chorus, 1) < 0.95 && wide (P::Unison, 0) > 0.9999 && wide (P::Chorus, 0) > 0.9999, "Width : Unison et Chorus sont larges (" + num (wide (P::Unison, 1)) + ", " + num (wide (P::Chorus, 1)) + ") ; a 0, tout au milieu");
        }
        {
            // LFO : cale sur le morceau
            const auto lfo = [&] (int where, double quarter)
            {
                auto c = fzfx::find ("fuzzy.synth")->make();
                c->prepare (kRate);
                Pad p (128, true);
                bare (p).set (P::LfoTo, (float) where / 2).set (P::LfoDepth, where == P::ToPitch ? 0.6f : 1).set (P::LfoRate, 0.2f).set (P::Cutoff, 0.4f).set (P::Wave1, where == P::ToFilter ? 0.0f : 1.0f);
                std::array<float, fzfx::kMaxParams> v {};
                for (size_t i = 0; i < 24; ++i) v[i] = p.fx->knobs[i]->value.load();
                Buf l (96000), r (96000);
                for (int at = 0; at < 96000; at += 128)
                {
                    c->notes[0] = { 0, fzfx::Note::On, 60, 0.8f };
                    c->noteCount = at == 0;
                    fzfx::SongTime t;
                    t.playing = true;
                    t.quarter = quarter + at / 24000.0;   // 120 BPM : une mesure = 2 s
                    c->process (l.data() + at, r.data() + at, 128, v.data(), t);
                }
                return l;
            };
            const auto vol = lfo (P::ToVolume, 0), pitch = lfo (P::ToPitch, 0), filt = lfo (P::ToFilter, 0), later = lfo (P::ToVolume, 2);
            check (rms (vol, 0.45, 0.55) > 8 * rms (vol, 1.45, 1.55), "LFO sur Volume, 1 mesure : fort au 1er quart, presque muet au 3e");
            check (rms (later, 0.45, 0.55) < 0.2 * rms (later, 1.45, 1.55), "il suit la place dans le morceau, pas le moment ou on joue");
            check (pitchOf (pitch, 0.45, 0.55) > 62 && pitchOf (pitch, 1.45, 1.55) < 58, "sur Pitch : monte puis descend (" + num (pitchOf (pitch, 0.45, 0.55)) + ", " + num (pitchOf (pitch, 1.45, 1.55)) + ")");
            check (part (filt, 60 + 12 * std::log2 (5), 0.4, 0.6) > part (filt, 60 + 12 * std::log2 (5), 1.4, 1.6) + 30, "sur Filter : brillant puis sombre");
            check (std::max ({ jumpOf (vol), jumpOf (pitch), jumpOf (filt) }) < 0.1, "sans claquement");
        }
        {
            Pad p (128, true);
            p.set (P::Release, 1).set (P::Attack, 0);
            p.play ({ { 0, 48, 110, 0 }, { 0, 55, 110, 0 } }, 0.5);
            p.rack.panic();
            const auto after = p.play ({}, 0.8);
            check (peak (after, 0.1, 0.8) == 0 && jumpOf (after) < 0.15, "Shift + MUTE : silence, meme avec un Release de 8 s");
            double least = 0, most = -100;
            for (const auto& preset : fzfx::find ("fuzzy.synth")->presets)
            {
                Pad q (128, true);
                for (size_t i = 0; i < 24; ++i) q.fx->knobs[i]->setValue (preset.values[i]);
                const auto x = q.play ({ { 0, 48, 100, 2 }, { 0, 55, 100, 2 }, { 0, 60, 100, 2 }, { 0, 64, 100, 2 } }, 2.5);
                const double top = db (std::max (peak (x, 0, 2), peak (q.right, 0, 2)));
                least = std::min (least, top);
                most = std::max (most, top);
            }
            check (least > -13 && most < -4, "les 11 presets, sur un accord : cretes de " + num (least) + " a " + num (most) + " dB");
            std::mt19937 rnd (12);
            std::uniform_real_distribution<float> any (0, 1);
            double wild = 0;
            bool fine = true;
            for (int k = 0; k < 40; ++k)
            {
                Pad q (k % 2 ? 128 : 37, true);
                std::vector<Pad::Ev> tune;
                for (int i = 0; i < 30; ++i) tune.push_back ({ i * 0.033, 20 + (int) (90 * any (rnd)), 1 + (int) (126 * any (rnd)), 0.02 + 0.3 * any (rnd) });
                for (int i = 0; i < 24; ++i) q.set (i, any (rnd));
                q.set (P::Resonance, k % 3 ? any (rnd) : 1.0f);
                const auto x = q.play (tune, 1);
                q.set (P::Play, k % 2 ? 0.0f : 1.0f);
                const auto y = q.play (tune, 0.5);
                for (const auto* b : { &x, &y }) for (float z : *b) { fine &= std::isfinite (z); wild = std::max (wild, (double) std::abs (z)); }
            }
            check (fine && wild < 6, "40 sons au hasard, 30 notes, Poly et Mono : rien ne s'emballe (crete " + num (wild) + ")");
            auto c = fzfx::find ("fuzzy.synth")->make();
            c->prepare (kRate);
            std::array<float, fzfx::kMaxParams> v {};
            for (size_t i = 0; i < 24; ++i) v[i] = fzfx::find ("fuzzy.synth")->params[i].start;
            for (int i = 0; i < 8; ++i) c->notes[(size_t) i] = { 0, fzfx::Note::On, 40 + 5 * i, 0.8f };
            c->noteCount = 8;
            Buf l (128), r (128);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 1500; ++i) { c->process (l.data(), r.data(), 128, v.data(), {}); c->noteCount = 0; }
            std::printf ("         calcul, 8 notes : %.2f %% d'un coeur ici\n", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 4);
        }
        {
            Pad p (128, true);
            std::unique_ptr<juce::AudioProcessorEditor> e (p.fx->createEditor());
            auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
            ed->choices[6]->click();                 // Wave 2 : Tri
            ed->choices[13]->click();                // Mono
            ed->choices[15]->click();                // LFO To : Pitch
            check (ed->dials.size() == 19 && ed->choices.size() == 17 && ed->getHeight() == 674 && ed->choices[13]->on && ! ed->choices[12]->on && p.fx->knobs[P::Wave2]->getCurrentValueAsText() == "Tri"
                   && p.fx->knobs[P::Play]->getCurrentValueAsText() == "Mono" && p.fx->knobs[P::LfoTo]->getCurrentValueAsText() == "Pitch", "fenetre : 19 boutons a tourner, 17 a cliquer");
            bool inside = true;
            for (const auto& d : ed->dials) inside &= ed->getLocalBounds().contains (d->getBounds()) && d->getWidth() > 0;
            for (size_t i = 0; i < ed->choices.size(); ++i) for (size_t j = 0; j < i; ++j) inside &= ! ed->choices[i]->getBounds().intersects (ed->choices[j]->getBounds());
            check (inside, "tout tient dans la fenetre, rien ne se chevauche");
            const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
            p.fx->applyPreset (0);
            ed->refresh();
            const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
            if (shots != juce::File()) { const auto f = shots.getChildFile ("fuzzy-synth.png"); f.deleteFile(); juce::FileOutputStream o2 (f); juce::PNGImageFormat().writeImageToStream (image, o2); }
        }
    }

    std::printf ("\n-- 6. Sur scene : rien ne casse\n");
    std::mt19937 rnd (1);
    std::uniform_real_distribution<float> any (0, 1), noise (-1, 1);
    for (const char* id : { kComp, kTrans, kFilt, kDelay, kVerb, kMaxi, kEq })
    {
        bool fine = true;
        double most = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Unit u (id, rate);
            u.head.play = true;
            Buf l (96000);
            for (auto& x : l) x = noise (rnd);
            const auto out = u.run (l, 37, [&] (int at) { if (at % 370 == 0) for (auto* k : u.fx->knobs) k->setValue (any (rnd)); });
            fine &= finite (out);
            most = std::max (most, peak (out, 0, 2));
        }
        check (fine && most < (id == kEq ? 1.0e4 : 40.0),   // (EQ : quatre bandes a +15 dB au hasard, l'une sur l'autre)
               std::string (id) + " : tous les reglages au hasard, quatre frequences : crete " + num (most));
        Unit u (id);
        Buf bad = sine (300, 0.5, 0.3);
        bad[5000] = std::numeric_limits<float>::quiet_NaN();
        bad[5127] = std::numeric_limits<float>::infinity();
        const auto out = u.run (bad);
        check (finite (Buf (out.begin() + 6000, out.end())) && rms (out, 0.2, 0.3) > 0.05 && peak (out, 0.13, 0.3) < 2, std::string (id) + " : un son casse par un autre plugin : il repart tout de suite");
        const auto silent = u.run (Buf (48000, 0.0f));
        if (id != kDelay && id != kVerb) check (peak (silent, 0.5, 1) < 1e-5, std::string (id) + " : silence en entree, silence en sortie");
        // tourner un bouton sans craquement : le plus grand saut d'une image a l'autre reste celui du son
        Unit z (id);
        const auto s = sine (100, 0.3, 1);
        const auto turned = z.run (s, 128, [&] (int at) { for (size_t k = 0; k < z.fx->knobs.size(); ++k) if (juce::String (z.fx->knobs[k]->about().id) == "mix" || k == 0) z.fx->knobs[k]->setValue (at / 12800 % 2 ? 0.45f : 0.75f); });
        const double calm = id == kDelay || id == kVerb || id == kMaxi ? 0.05 : 0.02;   // (l'effet s'ajoute au son ; Gain le pousse)
        double jump = 0;
        for (size_t i = 1; i < turned.size(); ++i) jump = std::max (jump, (double) std::abs (turned[i] - turned[i - 1]));
        check (jump < calm, std::string (id) + " : un bouton tourne d'un coup ne claque pas (" + num (jump * 1000) + " / 1000)");
        Unit c (id);
        c.fx->applyPreset (1);
        Buf l (48000 * 10);
        for (auto& x : l) x = 0.3f * noise (rnd);
        const auto t0 = std::chrono::steady_clock::now();
        c.run (l);
        std::printf ("         calcul : %.2f %% d'un coeur ici\n", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10);
    }
    {
        // Freeze ou Hold, et tout ce qui touche a la taille ou au temps tourne sans arret : le son ne gonfle pas
        Unit z (kVerb), h (kDelay);
        z.set (V::Mix, 1).set (V::Decay, 1); h.set (D::Mix, 1).set (D::Mod, 0.5f);
        const auto tone = sine (220, 0.3, 3);
        const double was = peak (z.run (tone), 1, 3), hadBeen = peak (h.run (tone), 1, 3);
        z.set (V::Freeze, 1); h.set (D::Hold, 1);
        const Buf none (48000 * 30, 0.0f);
        const double now = peak (z.run (none, 128, [&] (int) { z.set (V::Size, any (rnd)).set (V::Type, any (rnd)); }), 0, 30);
        const double is = peak (h.run (none, 128, [&] (int) { h.set (D::Time, any (rnd)); h.head.bpm = 60 + 120 * any (rnd); }), 0, 30);
        z.set (V::Freeze, 0);
        const double shaken = peak (z.run (sine (220, 0.3, 20), 128, [&] (int) { z.set (V::Size, any (rnd)).set (V::Type, any (rnd)); }), 0, 20);
        check (now < 2 * was && is < 1.5 * hadBeen && shaken < 2 * was, "Freeze, Hold, puis Size et Time tournes sans arret : jamais plus fort (" + num (now / was) + ", " + num (is / hadBeen) + ", " + num (shaken / was) + ")");
    }
    {
        Unit u (kFilt);                              // changer de type en jouant
        u.set (F::Cutoff, 0.5f).set (F::Resonance, 0.5f);
        const auto out = u.run (sine (100, 0.3, 1), 128, [&] (int at) { u.set (F::Type, F::stepValue (at / 4800 % 8, 8)); });
        double jump = 0;
        for (size_t i = 1; i < out.size(); ++i) jump = std::max (jump, (double) std::abs (out[i] - out[i - 1]));
        check (finite (out) && jump < 0.32, "changer de type en jouant : " + num (jump));
        float mono[64] {};
        mono[0] = 0.5f;
        float* p[1] { mono };
        juce::AudioBuffer<float> a (p, 1, 64);
        juce::MidiBuffer m;
        Unit k (kComp);
        k.fx->processBlock (a, m);
        check (std::isfinite (mono[63]), "un tampon mono ne le fait pas planter");
    }

    std::printf ("\n-- 6b. Side-chain (SC1)\n");
    {
        check (C::key (C::keyValue (C::keyOf (15, 16))) == C::kKeys - 1 && C::keyGroup (C::keyOf (9, 0)) == 9 && C::keyPad (C::keyOf (9, 16)) == 16, "273 choix : Off, 16 groupes, 256 pads");
        bool same = true;
        for (int k = 0; k < C::kKeys; ++k) same &= C::key (C::keyValue (k)) == k;
        check (same, "chacun se retrouve exactement");
        const auto bass = sine (60, 0.25, 2);
        Unit off (kComp), keyed (kComp);
        const auto plain = off.run (bass);
        Buf kick ((size_t) (2 * kRate));
        for (size_t i = 0; i < kick.size(); ++i) { const double t = std::fmod ((double) i / kRate, 0.5); kick[i] = (float) (0.5 * std::exp (-t * 12) * std::cos (2 * 3.14159265 * 55 * t)); }
        const auto feed = [&] (Unit& u) { return [&u, &kick] (int at) { u.fx->core->keyLeft = u.fx->core->keyRight = kick.data() + at; }; };
        check (off.run (bass, 128, feed (off)) == [&] { Unit u (kComp); u.run (bass); return u.run (bass); }(), "Off : le signal du kick ne change rien, a l'echantillon pres");
        for (int i = 0; i < (int) keyed.fx->spec.presets.size(); ++i) if (keyed.fx->spec.presets[(size_t) i].name == std::string ("Kick Ducks Bass")) keyed.fx->applyPreset (i);
        const auto quiet = keyed.set (C::Key, C::keyValue (C::keyOf (0, 1))).run (bass);
        check (quiet == bass, "un kick silencieux : la basse passe telle quelle");
        const auto pumped = keyed.run (bass, 128, feed (keyed));
        const double low = db (rms (pumped, 1.005, 1.022) / rms (bass, 1.005, 1.022)), high = db (rms (pumped, 1.45, 1.4999) / rms (bass, 1.45, 1.4999));
        check (low < -9 && low > -16 && high > -1.5, "Kick Ducks Bass : " + num (low) + " dB sur le coup, " + num (high) + " dB juste avant le suivant");
        double jump = 0;
        for (size_t i = 1; i < pumped.size(); ++i) jump = std::max (jump, (double) std::abs (pumped[i] - pumped[i - 1]));
        check (jump < 0.02, "sans clic : plus grand saut " + num (jump * 1000) + " milliemes");
        float most = 0, least = 100;
        for (const auto& x : keyed.fx->core->cut) { most = std::max (most, x.load()); }
        for (int k = 0; k < 250; ++k) least = std::min (least, keyed.fx->core->cut[(size_t) k].load());
        check (most > 9 && least < 1.5f, "le dessin suit : de " + num (least) + " a " + num (most) + " dB");
        for (int i = 0; i < 9; ++i) { keyed.fx->applyPreset (i); same &= keyed.fx->key() == C::keyOf (0, 1); }
        check (same && ! keyed.fx->presetChanged(), "un preset garde le son choisi, et ce choix ne le marque pas comme modifie");
        juce::MemoryBlock state;
        keyed.fx->getStateInformation (state);
        Unit again (kComp);
        again.fx->setStateInformation (state.getData(), (int) state.getSize());
        check (again.fx->key() == C::keyOf (0, 1), "garde dans le projet");
        juce::XmlElement old ("FUZZYFX");
        old.setAttribute ("p_threshold", 0.4);
        juce::MemoryBlock was;
        juce::AudioProcessor::copyXmlToBinary (old, was);
        again.fx->setStateInformation (was.getData(), (int) was.getSize());
        check (again.fx->key() == 0, "un projet d'avant : Off");
        auto& all = fuzzyfx::places();
        auto& knob = *keyed.fx->knobs[C::Key];
        const auto bare = knob.getCurrentValueAsText();
        all.groups[0] = "A DRUMS"; all.pads[0] = "Kick"; all.pads[1] = "Snare"; all.pads[2] = "Closed HH"; all.pads[4] = juce::String::fromUTF8 ("\xc3\x89toile"); ++all.version;
        all.groups[2] = "C KEYS"; all.pads[32] = "Piano";
        check (bare == "A-01" && knob.getCurrentValueAsText() == "A-01 Kick" && knob.getText (C::keyValue (C::keyOf (0, 0)), 40) == "A DRUMS (all)" && knob.getText (0, 40) == "Off", "textes : " + bare.toStdString() + ", " + knob.getCurrentValueAsText().toStdString() + ", " + knob.getText (C::keyValue (1), 40).toStdString());

        const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
        std::unique_ptr<juce::AudioProcessorEditor> e (keyed.fx->createEditor());
        auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
        const auto save = [&] (const juce::String& n) { if (shots == juce::File()) return; const auto f = shots.getChildFile (n); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f), o); };
        for (int i = 0; i < 8; ++i) if (keyed.fx->spec.presets[(size_t) i].name == std::string ("Kick Ducks Bass")) keyed.fx->applyPreset (i);
        keyed.run (bass, 128, feed (keyed));
        ed->timerCallback();
        save ("fuzzy-compressor-sidechain.png");
        check (ed->source->on && ed->source->text == "A-01 Kick" && ed->dials.size() == 8, "fenetre : le bouton dit « A-01 Kick », toujours 8 boutons a tourner");
        ed->list->open (keyed.fx->key());
        save ("fuzzy-compressor-list.png");
        const auto names = [&] { juce::StringArray n; for (const auto& r : ed->list->rows) n.add (r.text); return n.joinIntoString ("|"); };
        check (names() == juce::String::fromUTF8 ("Off|A DRUMS|C KEYS|Whole group|1  Kick|2  Snare|3  Closed HH|5  \xc3\x89toile"), "liste : seulement ce qui a un son : " + names().toStdString());
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto press = [&] (juce::Point<int> at) { const juce::Time now; ed->list->mouseDown (juce::MouseEvent (src, at.toFloat(), juce::ModifierKeys::leftButtonModifier, 0, {}, {}, {}, {}, ed->list.get(), ed->list.get(), now, at.toFloat(), now, 1, false)); };
        const auto row = [&] (const juce::String& t) { for (const auto& r : ed->list->rows) if (r.text == t) return r.at.getCentre(); return juce::Point<int>(); };
        press (row ("C KEYS"));
        press (row ("1  Piano"));
        check (keyed.fx->key() == C::keyOf (2, 1) && ! ed->list->isVisible(), "un groupe, puis un pad : choisi, la liste se ferme");
        ed->list->open (keyed.fx->key());
        press ({ 40, 390 });
        check (keyed.fx->key() == C::keyOf (2, 1) && ! ed->list->isVisible(), "clic a cote : la liste se ferme, rien ne change");
        ed->list->open (keyed.fx->key());
        press (row ("Off"));
        ed->timerCallback();
        check (keyed.fx->key() == 0 && ! ed->source->on, "Off");
        for (int g = 0; g < 16; ++g) for (int p = 0; p < 16; ++p) all.pads[(size_t) (g * 16 + p)] = "Percussion longue";
        ++all.version;
        ed->list->open (C::keyOf (12, 16));
        bool inside = true;
        for (const auto& r : ed->list->rows) inside &= e->getLocalBounds().contains (r.at) && ed->list->panel.contains (r.at);
        check (inside && ed->list->rows.size() == 17 + 17, "16 groupes et 16 pads : tout tient dans la fenetre");
        save ("fuzzy-compressor-full.png");
        all = {};
        ed->list->setVisible (false);
        ed->timerCallback();
    }

    std::printf ("\n-- 6c. Bouton Bypass, et fondu quand un effet s'eteint ou s'allume (BYP1)\n");
    {
        PluginRack rack;
        juce::String name;
        const auto step = [&] (int chain, Buf& l, Buf& r, size_t at) { rack.processChain (chain, l.data() + at, r.data() + at, 128); };
        for (const auto& [id, knob, value] : { std::tuple { kComp, (int) C::Makeup, 0.5f }, { kTrans, (int) T::Output, 1.0f }, { kFilt, (int) F::Cutoff, 0.3f }, { kEq, (int) Q::Output, 1.0f } })
        {
            const int slot = PluginRack::fxSlot (0, 0);
            check (rack.load (slot, file (*fzfx::find (id)), 48000, 512, name).isEmpty(), std::string (id) + " : charge");
            rack.get (slot)->own->knobs[(size_t) knob]->setValue (value);
            Buf l = sine (100, 0.2, 1), r = l;
            const Buf dry = l;
            double jump = 0;
            for (size_t at = 0; at + 128 <= l.size(); at += 128)
            {
                if (at == 12800) rack.setBypass (slot, true);
                if (at == 25600) rack.setBypass (slot, false);
                if (at == 12800 + 1280) check (std::equal (l.begin() + (long) at - 640, l.begin() + (long) at, dry.begin() + (long) at - 640), std::string (id) + " : coupe : le son d'origine, a l'echantillon pres");
                step (0, l, r, at);
            }
            // la pente de la porteuse : 0,8 x 2 pi x 100 / 48000 = 0,0105 ; un saut net ferait jusqu'a 0,6
            for (size_t i = 6400; i < 40000; ++i) jump = std::max (jump, (double) std::abs (l[i] - l[i - 1]));
            check (jump < 0.02, std::string (id) + " : coupe puis rallume sans clic : plus grand saut " + num (jump * 1000) + " milliemes");
            rack.setBypass (slot, false);
            rack.clear (slot);
        }
        int asked = -1;
        const int slot = PluginRack::fxSlot (3, 2);
        check (rack.load (slot, file (*fzfx::find (kEq)), 48000, 512, name).isEmpty(), "EQ sur D, 3e place");
        auto* fx = rack.get (slot)->own;
        const auto tick = [&] { rack.tickBypass ([&] (int chain, int k) { asked = chain * 10 + k; }); };
        std::unique_ptr<juce::AudioProcessorEditor> e (fx->createEditor());
        auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
        tick();
        ed->timerCallback();
        check (asked == -1 && ! ed->bypass->on, "au depart : eteint, rien n'est demande");
        ed->bypass->click();
        tick();
        check (asked == 32 && ! rack.isBypassed (slot), "un clic : l'appli est prevenue (D, 3e place) ; c'est elle qui coupe");
        asked = -1;
        rack.setBypass (slot, true);                 // (sa reponse)
        tick();
        ed->timerCallback();
        check (asked == -1 && ed->bypass->on, "coupe, d'ici ou du Mixer : le bouton s'allume, une seule demande par clic");
        const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
        if (shots != juce::File()) { const auto f = shots.getChildFile ("fuzzy-eq-bypass.png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f), o); }
        for (const auto& s : fzfx::all())
        {
            fuzzyfx::Effect one (s);
            std::unique_ptr<juce::AudioProcessorEditor> w (one.createEditor());
            const bool has = dynamic_cast<fuzzyfx::Editor*> (w.get())->bypass != nullptr;
            check (has == ! s.instrument, std::string (s.name) + (has ? " : un bouton Bypass" : " : pas de bouton Bypass (un synthe)"));
        }
        e.reset();
    }

    std::printf ("\n-- 7. Les fenetres\n");
    const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
    for (const char* id : { kComp, kTrans, kFilt, kDelay, kVerb, kMaxi, kEq })
    {
        Unit u (id);
        u.fx->applyPreset (1);
        std::unique_ptr<juce::AudioProcessorEditor> e (u.fx->createEditor());
        auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
        const auto save = [&] (const juce::String& n) { const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f); if (shots != juce::File()) { const auto f = shots.getChildFile (n + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o); } return img; };
        ed->timerCallback();
        const auto img = save (juce::String (id).replace (".", "-"));
        check (e->getWidth() == 720 && e->getHeight() == 420 && img.getPixelAt (30, 20) == fuzzyfx::look::kBar, std::string (id) + " : dessinee");
        Buf hits;
        for (int k = 0; k < 6; ++k) { const auto h = drum (0.34); hits.insert (hits.end(), h.begin(), h.end()); }
        u.run (hits);
        ed->timerCallback();
        save (juce::String (id).replace (".", "-") + "-playing");
        // glisser : 300 points = toute la course ; Shift : cinq fois plus fin
        const size_t first = id == kDelay ? 1 : 0;   // (Time est a crans)
        auto& dial = *ed->dials[first];
        auto& knob = *u.fx->knobs[first];
        knob.setValue (0.5f);
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto ev = [&] (float y, bool shift) { const juce::Time now; return juce::MouseEvent (src, { 40, y }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0)), 0, {}, {}, {}, {}, &dial, &dial, now, { 40, 100 }, now, 1, true); };
        dial.mouseDown (ev (100, false));
        dial.mouseDrag (ev (70, false));
        const float coarse = knob.value.load();
        dial.mouseDrag (ev (40, true));
        const float fineTurn = knob.value.load();
        dial.mouseUp (ev (40, true));
        dial.mouseDoubleClick (ev (40, false));
        check (std::abs (coarse - 0.6f) < 1e-4f && std::abs (fineTurn - 0.62f) < 1e-4f && knob.value.load() == knob.about().start, std::string (id) + " : 30 points = 10 %, avec Shift 2 %, double-clic = depart");
        ed->stepPreset (1);
        check (u.fx->presetIndex() == 2 && ! u.fx->presetChanged(), std::string (id) + " : preset suivant : " + u.fx->presetName.toStdString());
        knob.setValue (0.111f);
        ed->refresh();
        check (ed->preset->text.endsWith (" *"), "un reglage bouge : " + ed->preset->text.toStdString());
        for (int k = 0; k < 20; ++k) ed->stepPreset (-1);
    }
    {
        Unit u (kFilt);
        std::unique_ptr<juce::AudioProcessorEditor> e (u.fx->createEditor());
        auto* ed = dynamic_cast<fuzzyfx::Editor*> (e.get());
        const auto text = [&] { return u.fx->knobs[F::Type]->getCurrentValueAsText().toStdString(); };
        ed->choices[1]->click();
        const auto a = text();
        ed->choices[4]->click();
        const auto b = text();
        ed->choices[3]->click();
        check (a == "High 24" && b == "High 12" && text() == "Notch 12", "boutons du filtre : " + a + ", " + b + ", " + text());
        auto& rate = *ed->dials[F::LfoRate];         // un reglage a crans avance aussi par petits gestes
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Time now;
        const auto ev = [&] (float y) { return juce::MouseEvent (src, { 40, y }, juce::ModifierKeys::leftButtonModifier, 0, {}, {}, {}, {}, &rate, &rate, now, { 40, 200 }, now, 1, true); };
        rate.mouseDown (ev (200));
        for (int y = 199; y >= 157; --y) rate.mouseDrag (ev ((float) y));
        check (u.fx->knobs[F::LfoRate]->getCurrentValueAsText() == "1/8", "LFO Rate, 43 points un par un : un cran");
        Unit y (kDelay);
        std::unique_ptr<juce::AudioProcessorEditor> ye (y.fx->createEditor());
        auto* yd = dynamic_cast<fuzzyfx::Editor*> (ye.get());
        yd->choices[0]->click();
        const auto mode = y.fx->knobs[D::Mode]->getCurrentValueAsText();
        yd->choices[2]->click();
        check (yd->dials.size() == 8 && mode == "Stereo" && y.fx->knobs[D::Hold]->getCurrentValueAsText() == "On" && yd->dials[D::Feedback]->instead == "Hold" && yd->choices[2]->on, "Delay : boutons Stereo et Hold");
        yd->choices[2]->click();
        check (yd->dials[D::Feedback]->instead.isEmpty() && ! yd->choices[2]->on, "Hold s'eteint");
        Unit x (kVerb);
        std::unique_ptr<juce::AudioProcessorEditor> xe (x.fx->createEditor());
        auto* xd = dynamic_cast<fuzzyfx::Editor*> (xe.get());
        xd->choices[2]->click();
        xd->choices[3]->click();
        check (xd->dials.size() == 8 && x.fx->knobs[V::Type]->getCurrentValueAsText() == "Plate" && xd->choices[2]->on && ! xd->choices[1]->on && xd->dials[V::Decay]->instead == "Freeze", "Reverb : boutons Plate et Freeze");
        Unit o (kMaxi);
        std::unique_ptr<juce::AudioProcessorEditor> oe (o.fx->createEditor());
        auto* od = dynamic_cast<fuzzyfx::Editor*> (oe.get());
        const bool automatic = od->dials.size() == 4 && od->dials[M::Release]->instead == "Auto" && od->choices[0]->on && ! od->choices[1]->on;
        od->choices[0]->click();
        od->choices[1]->click();
        check (automatic && od->dials[M::Release]->instead.isEmpty() && ! od->choices[0]->on && o.fx->knobs[M::Same]->getCurrentValueAsText() == "On", "Maximizer : boutons Auto Release et Same Level");
        // EQ : la souris sur la courbe
        Unit qu (kEq);
        std::unique_ptr<juce::AudioProcessorEditor> qe (qu.fx->createEditor());
        auto* qd = dynamic_cast<fuzzyfx::Editor*> (qe.get());
        const auto shownDials = [&] { std::string t; for (size_t i = 0; i < qd->dials.size(); ++i) if (qd->dials[i]->isVisible()) t += (qd->dials[i]->label.isEmpty() ? juce::String (qu.fx->knobs[i]->about().name) : qd->dials[i]->label).toStdString() + " "; return t; };
        const auto mid = shownDials();
        qd->choices[0]->click();
        const auto cut = shownDials();
        {
            std::mt19937 rnd (6);                    // une image avec un vrai spectre, bande Low Cut choisie
            std::normal_distribution<float> white (0, 0.1f);
            Buf music (24000);
            float slow = 0;
            for (size_t i = 0; i < music.size(); ++i) { slow += (white (rnd) - slow) * 0.06f; music[i] = 1.5f * slow + 0.12f * white (rnd) + 0.15f * (float) std::sin (0.0078 * (double) i); }
            qu.run (music);
            qu.fx->applyPreset (4);
            for (int i = 0; i < 8; ++i) { qu.fx->core->blocks++; qd->timerCallback(); }
            if (shots != juce::File()) { const auto f = shots.getChildFile ("fuzzy-eq-music.png"); f.deleteFile(); juce::FileOutputStream o2 (f); juce::PNGImageFormat().writeImageToStream (qe->createComponentSnapshot (qe->getLocalBounds(), true, 2.0f), o2); }
            qu.fx->applyPreset (0);
        }
        qd->choices[4]->click();
        check (mid == "Freq Gain Width Output " && cut == "Freq Output " && shownDials() == "Gain Freq Output " && qd->choices[4]->on, "bande choisie : ses boutons seulement (" + cut + ")");
        auto mouse = juce::Desktop::getInstance().getMainMouseSource();
        const auto at = [&] (juce::Point<float> p) { const juce::Time t0; return juce::MouseEvent (mouse, p, juce::ModifierKeys::leftButtonModifier, 0, {}, {}, {}, {}, qd, qd, t0, p, t0, 1, true); };
        const auto from = qd->eqPoint (Q::Mid2);
        int gestures = 0;
        struct Ear : juce::AudioProcessorParameter::Listener { int& n; explicit Ear (int& c) : n (c) {} void parameterValueChanged (int, float) override {} void parameterGestureChanged (int, bool on) override { n += on ? 1 : 100; } } ear (gestures);
        qu.fx->knobs[Q::Mid2Gain]->addListener (&ear);
        qd->mouseDown (at (from.translated (5, 4)));
        qd->mouseDrag (at (from.translated (5 + 68, 4 - 54)));
        qd->mouseUp (at (from.translated (5 + 68, 4 - 54)));
        qu.fx->knobs[Q::Mid2Gain]->removeListener (&ear);
        const float hz = Q::hz (Q::Mid2, qu.fx->knobs[Q::Mid2Freq]->value.load()), up = Q::gain (qu.fx->knobs[Q::Mid2Gain]->value.load());
        check (qd->band == Q::Mid2 && std::abs (hz / 2500 - 1.995f) < 0.02f && std::abs (up - 10) < 0.05f && gestures == 101, "tirer un point : " + num (hz) + " Hz, +" + num (up) + " dB, un geste (LEARN le voit)");
        check (qd->eqPoint (Q::Mid2).getDistanceFrom (from.translated (68, -54)) < 0.6f, "le point reste sous la souris");
        juce::MouseWheelDetails wheel {};
        wheel.deltaY = 0.5f;
        const float was = qu.fx->knobs[Q::Mid2Width]->value.load();
        qd->mouseWheelMove (at (qd->eqPoint (Q::Mid2)), wheel);
        check (qu.fx->knobs[Q::Mid2Width]->value.load() > was + 0.05f, "molette : plus large");
        qd->mouseDoubleClick (at (qd->eqPoint (Q::Mid2)));
        check (qu.fx->knobs[Q::Mid2Gain]->value.load() == 0.5f && qu.fx->knobs[Q::Mid2Freq]->value.load() > 0.7f, "double-clic : la bande est a zero, sa frequence reste");
        const auto cutPoint = qd->eqPoint (Q::CutLow);
        qd->mouseDown (at (cutPoint));
        qd->mouseDrag (at (cutPoint.translated (150, 30)));
        qd->mouseUp (at (cutPoint));
        check (qu.fx->knobs[Q::LowCut]->getCurrentValueAsText() == "92 Hz", "Low Cut se tire depuis le bord gauche : " + qu.fx->knobs[Q::LowCut]->getCurrentValueAsText().toStdString());
        qd->mouseDoubleClick (at (qd->eqPoint (Q::CutLow)));
        check (qu.fx->knobs[Q::LowCut]->getCurrentValueAsText() == "Off", "double-clic : Off");
        qd->mouseDown (at ({ 300, 380 }));
        qd->mouseDrag (at ({ 350, 300 }));
        qd->mouseUp (at ({ 350, 300 }));
        for (double f : { 60.0, 1000.0, 9000.0 })    // le spectre : la pointe est au bon endroit, au bon niveau
        {
            Unit k (kEq);
            std::unique_ptr<juce::AudioProcessorEditor> ke (k.fx->createEditor());
            auto* kd = dynamic_cast<fuzzyfx::Editor*> (ke.get());
            k.run (sine (f, 0.5, 0.5));
            for (int i = 0; i < 12; ++i) { k.fx->core->blocks++; kd->timerCallback(); }
            const auto top = std::max_element (kd->spectrum.begin(), kd->spectrum.end());
            const double seen = 20 * std::pow (1000.0, ((double) (top - kd->spectrum.begin()) + 0.5) / 340), level = *top - 3 * std::log2 (f / 1000);
            check (std::abs (seen / f - 1) < 0.08 && std::abs (level + 6) < 1.6, "spectre : un son de " + num (f) + " Hz a -6 dB est vu a " + num (seen) + " Hz, " + num (level) + " dB");
        }
        Unit t (kTrans);
        std::unique_ptr<juce::AudioProcessorEditor> te (t.fx->createEditor());
        dynamic_cast<fuzzyfx::Editor*> (te.get())->choices[0]->click();
        check (t.fx->knobs[T::SoftClip]->getCurrentValueAsText() == "On", "bouton Soft Clip");
    }
    {
        // Retour du 28/12, 21 h 15 : fenetre fermee puis rouverte : c'est toujours la notre
        PluginRack rack;
        juce::String name;
        const int slot = PluginRack::fxSlot (1, 0);
        rack.load (slot, file (fzfx::all()[0]), kRate, 128, name);
        const auto ours = [&] { return dynamic_cast<fuzzyfx::Editor*> (dynamic_cast<juce::DocumentWindow&> (rack.windowAtForTest (slot)).getContentComponent()) != nullptr; };
        rack.openEditor (slot, "B FX 1");
        const bool first = ours();
        rack.closeEditor (slot);
        rack.openEditor (slot, "B FX 1");
        check (first && ours(), "fermee puis rouverte : la meme fenetre");
        rack.closeEditor (slot);
        rack.keepWindows = 2;                        // W1 : gardee prete, cachee, puis remontree
        rack.openEditor (slot, "B FX 1");
        rack.dismissEditor (slot);
        rack.openEditor (slot, "B FX 1");
        check (ours(), "gardee prete : la meme fenetre");
        rack.closeEditor (slot);
    }

    std::printf ("\n-- 8. Le clavier de l'ordinateur, fenetre du plugin devant (FX1a)\n");
    {
        PluginRack rack;
        std::string got;
        rack.keys.send = [&] (int c, bool down) { got += (down ? "+" : "-") + std::string (1, (char) c); };
        std::set<int> physical;                      // les touches vraiment enfoncees
        rack.keys.stillDown = [&] (int code) { return physical.count (code) != 0; };
        juce::String name;
        const int slot = PluginRack::fxSlot (1, 0);
        rack.load (slot, file (fzfx::all()[2]), kRate, 128, name);
        rack.openEditor (slot, "B FX 1");
        auto& w = rack.windowAtForTest (slot);
        const auto key = [&] (int code, int c, int mods = 0) { physical.insert (code); return w.keyPressed (juce::KeyPress (code, juce::ModifierKeys (mods), (juce::juce_wchar) c)); };
        const auto up = [&] (int code) { physical.erase (code); w.keyStateChanged (false); };
        bool took = key ('Q', 'q');
        took &= key ('Q', 'q');                      // repetition
        took &= key ('S', 's');
        up ('Q');
        took &= key (' ', ' ');
        up ('S'); up (' ');
        check (took && got == "+q+s-q+ -s- ", "fenetre Fuzzy : notes et Espace partent vers l'appli, une fois, et se relachent : " + got);
        got.clear();
        const bool cmd = key ('S', 's', juce::ModifierKeys::commandModifier), arrow = key (juce::KeyPress::leftKey, 0), esc = key (juce::KeyPress::escapeKey, 27), enter = key (juce::KeyPress::returnKey, 13);
        check (got.empty() && ! cmd && ! arrow && ! esc && ! enter, "Cmd+S, fleches, Echap, Entree : pas renvoyes");
        physical.clear();
        key ('D', 'd');
        w.modifierKeysChanged (juce::ModifierKeys (juce::ModifierKeys::commandModifier));
        check (got == "+d-d", "Cmd pendant une note : elle s'arrete (sur Mac, son relachement ne se voit pas)");
        got.clear();
        key ('F', 'f');
        physical.clear();
        rack.keys.check();
        check (got == "+f-f", "relachement manque : rattrape au tour suivant");
        got.clear();
        key ('G', 'g');
        rack.closeEditor (slot);
        check (got == "+g-g", "fenetre fermee touche enfoncee : pas de note coincee");

        // le guetteur du Mac (la decision ; les appels au systeme ne s'essaient que sur un Mac)
        got.clear();
        auto& k = rack.keys;
        check (! k.native (12, 'a', true, false, false, true, false) && got.empty(), "autre plugin, reglage eteint : la touche reste au plugin");
        rack.setKeysInOthers (true);
        const bool a1 = k.native (12, 'a', true, false, false, true, false), a2 = k.native (12, 'a', true, true, false, true, false), a3 = k.native (12, 0, false, false, false, false, false);
        check (a1 && a2 && a3 && got == "+a-a", "reglage allume : renvoyee, repetition ignoree, relachee : " + got);
        got.clear();
        check (! k.native (12, 'a', true, false, false, true, true) && ! k.native (12, 'a', true, false, true, true, false) && ! k.native (12, 'a', true, false, false, false, false) && ! k.native (12, 0, false, false, false, true, false) && got.empty(),
               "champ de texte, raccourci, boite de dialogue, relachement d'une touche du plugin : au plugin");
        k.native (13, 'z', true, false, false, true, false);
        rack.setKeysInOthers (false);
        k.native (13, 0, false, false, false, true, false);
        check (got == "+z-z", "reglage eteint pendant une note : elle s'arrete quand meme");
        check (! k.native (123, 0xf702, true, false, false, true, false), "fleche du Mac : au plugin");
    }
    dir.deleteRecursively();
    std::printf ("\nfuzzy_effects_tests : %d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
