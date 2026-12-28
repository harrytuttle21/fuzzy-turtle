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
Buf drum (double seconds = 0.5) { Buf b ((size_t) (seconds * kRate)); for (size_t i = 0; i < b.size(); ++i) { const double t = (double) i / kRate; b[i] = (float) (0.4 * std::exp (-t * 9) * std::sin (2 * 3.14159265 * 200 * t)); } return b; }
bool finite (const Buf& b) { return std::all_of (b.begin(), b.end(), [] (float v) { return std::isfinite (v); }); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("fuzzy_effects_tests\n");
    namespace C = fzfx::comp; namespace T = fzfx::trans; namespace F = fzfx::filt;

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
        check (ok == 3, "les trois s'ouvrent, toujours dans le moteur");
        const int slot = PluginRack::fxSlot (0, 0);
        PluginRack::ParamInfo p;
        check (rack.paramCount (slot) == 8 && rack.paramInfo (slot, C::Threshold, p) && p.name == "Threshold" && p.text == "-18.0 dB" && p.steps == 0, "page PARAMS : " + p.name.toStdString() + " " + p.text.toStdString());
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
    for (const char* id : { kComp, kTrans, kFilt })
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

    std::printf ("\n-- 6. Sur scene : rien ne casse\n");
    std::mt19937 rnd (1);
    std::uniform_real_distribution<float> any (0, 1), noise (-1, 1);
    for (const char* id : { kComp, kTrans, kFilt })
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
        check (fine && most < 40, std::string (id) + " : tous les reglages au hasard, quatre frequences : crete " + num (most));
        Unit u (id);
        Buf bad = sine (300, 0.5, 0.3);
        bad[5000] = std::numeric_limits<float>::quiet_NaN();
        bad[5127] = std::numeric_limits<float>::infinity();
        const auto out = u.run (bad);
        check (finite (Buf (out.begin() + 6000, out.end())) && rms (out, 0.2, 0.3) > 0.05, std::string (id) + " : un son casse par un autre plugin : il repart tout de suite");
        const auto silent = u.run (Buf (48000, 0.0f));
        check (peak (silent, 0.5, 1) < 1e-5, std::string (id) + " : silence en entree, silence en sortie");
        // tourner un bouton sans craquement : le plus grand saut d'une image a l'autre reste celui du son
        Unit z (id);
        const auto s = sine (100, 0.3, 1);
        const auto turned = z.run (s, 128, [&] (int at) { for (size_t k = 0; k < z.fx->knobs.size(); ++k) if (juce::String (z.fx->knobs[k]->about().id) == "mix" || k == 0) z.fx->knobs[k]->setValue (at / 12800 % 2 ? 0.45f : 0.75f); });
        double jump = 0;
        for (size_t i = 1; i < turned.size(); ++i) jump = std::max (jump, (double) std::abs (turned[i] - turned[i - 1]));
        check (jump < 0.02, std::string (id) + " : un bouton tourne d'un coup ne claque pas (" + num (jump * 1000) + " / 1000)");
        Unit c (id);
        c.fx->applyPreset (1);
        Buf l (48000 * 10);
        for (auto& x : l) x = 0.3f * noise (rnd);
        const auto t0 = std::chrono::steady_clock::now();
        c.run (l);
        std::printf ("         calcul : %.2f %% d'un coeur ici\n", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10);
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

    std::printf ("\n-- 7. Les fenetres\n");
    const juce::File shots = argc > 1 ? juce::File (argv[1]) : juce::File();
    for (const char* id : { kComp, kTrans, kFilt })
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
        auto& dial = *ed->dials[0];
        auto& knob = *u.fx->knobs[0];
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
