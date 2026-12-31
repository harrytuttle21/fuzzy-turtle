// RC3 : plusieurs entrees MIDI : la note porte le nom de l'appareil, une seule horloge est suivie.
// 31/12 : plusieurs sorties a la fois.
#define main engine_main
#include "../main.cpp"
#undef main

int main()
{
    int bad = 0;
    const auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what); bad += ! ok; };
    std::vector<juce::OSCMessage> got;
    MidiBridge midi ([&] (const juce::OSCMessage& m) { got.push_back (m); });
    const auto count = [&] (const char* address) { int n = 0; for (auto& m : got) n += m.getAddressPattern().toString() == address; return n; };
    using M = juce::MidiMessage;

    midi.received ("MC-101", M::noteOn (2, 60, (juce::uint8) 90));
    check (got.size() == 1 && got[0].size() == 4 && got[0][0].getInt32() == 2 && got[0][1].getInt32() == 60
           && got[0][2].getInt32() == 90 && got[0][3].getString() == "MC-101", "note : canal, note, force, appareil");
    midi.received ("M32", M::noteOff (1, 60));
    check (got.size() == 2 && got[1][2].getInt32() == 0 && got[1][3].getString() == "M32", "fin de note : l'autre appareil");
    got.clear();

    midi.received ("M32", M::midiStart());
    check (count ("/fuzzy/proto/transport/in") == 1, "sans horloge : Start accepte");
    got.clear();
    for (int i = 0; i < 60; ++i)                         // deux horloges en meme temps, ~125 BPM (20 ms)
    {
        midi.received ("MC-101", M::midiClock());
        juce::Thread::sleep (7);
        midi.received ("M32", M::midiClock());
        juce::Thread::sleep (13);
    }
    const double bpm = midi.receivedBpm();
    std::printf ("       tempo mesure %.1f\n", bpm);
    check (bpm > 90 && bpm < 130, "deux horloges : le tempo du premier appareil, pas le double");
    midi.received ("M32", M::midiStop());
    check (count ("/fuzzy/proto/transport/in") == 0, "Stop de l'autre appareil : ignore");
    midi.received ("MC-101", M::midiStop());
    check (count ("/fuzzy/proto/transport/in") == 1, "Stop de l'appareil suivi : accepte");
    juce::Thread::sleep (1100);
    got.clear();
    midi.received ("M32", M::midiStart());
    check (count ("/fuzzy/proto/transport/in") == 1, "l'appareil suivi s'est tu : l'autre est accepte");

    midi.configure ("Absent A\nAbsent B", {}, 0, false, false);
    check (midi.inputName().isEmpty(), "appareils absents : rien d'ouvert, pas de plantage");
    midi.closeMissing();
    // 31/12 : plusieurs sorties a la fois (un synthe et le VJing Player)
    {
        MidiBridge out ([] (const juce::OSCMessage&) {});
        std::vector<M> synth, video;
        out.addOutput ("MiniFuse", [&] (const M& m) { synth.push_back (m); });
        out.addOutput (MidiBridge::kVirtual, [&] (const M& m) { video.push_back (m); });
        check (out.outputName() == juce::String ("MiniFuse\n") + MidiBridge::kVirtual, "deux sorties ouvertes");
        out.noteOut (2, 60, 100, 0);
        check (synth.size() == 1 && video.size() == 1 && synth[0].isNoteOn() && synth[0].getChannel() == 2 && video[0].getNoteNumber() == 60,
               "une note part vers les deux, avec son canal");
        check (out.outCount == 1, "comptee une fois");
        out.noteOff (2, 60);
        check (synth.size() == 2 && video.size() == 2 && synth[1].isNoteOff(), "sa fin aussi");
        synth.clear(); video.clear();
        out.noteOut (1, 40, 90, 60);                     // duree 60 ms
        juce::Thread::sleep (200);
        {
            const auto ended = [] (const std::vector<M>& v) { return v.size() == 2 && v[0].isNoteOn() && v[1].isNoteOff() && v[1].getNoteNumber() == 40; };
            check (ended (synth) && ended (video), "une note de duree fixe s'arrete sur les deux");
        }
        synth.clear(); video.clear();
        out.noteOut (3, 50, 90, 0, "MiniFuse");
        out.noteOff (3, 50, "MiniFuse");
        check (synth.empty() && video.size() == 2, "« No echo » : pas renvoyee a l'appareil qui l'a jouee, les autres l'ont");
        synth.clear(); video.clear();
        out.configure ({}, "MiniFuse\n" + juce::String (MidiBridge::kVirtual), 0, false, true, true);
        out.received ("MiniFuse", M::noteOn (5, 61, (juce::uint8) 90));
        check (synth.empty() && video.size() == 1, "Thru sans echo : vers l'autre sortie seulement");
        out.configure ({}, "MiniFuse\n" + juce::String (MidiBridge::kVirtual), 0, false, true, false);
        out.received ("MiniFuse", M::noteOn (5, 61, (juce::uint8) 90));
        check (synth.size() == 1 && video.size() == 2, "Thru simple : vers les deux");
        synth.clear(); video.clear();
        out.noteOut (2, 64, 90, 5000);
        out.quiet (2);
        check (synth.size() == 3 && synth[1].isNoteOff() && synth[2].isAllNotesOff() && synth[2].getChannel() == 2, "un groupe change de canal : rien ne reste tenu sur l'ancien");
        synth.clear(); video.clear();
        out.setSilent (true);
        const auto quietOnes = [] (const std::vector<M>& v) { int n = 0; for (auto& m : v) n += m.isAllSoundOff(); return n; };
        check (quietOnes (synth) == 16 && quietOnes (video) == 16, "Mute general : les deux se taisent");
        out.setSilent (false);
        synth.clear(); video.clear();
        out.noteOut (2, 65, 90, 80);
        out.configure ({}, MidiBridge::kVirtual, 0, false, false);
        const bool cut = std::any_of (synth.begin(), synth.end(), [] (const M& m) { return m.isNoteOff() && m.getNoteNumber() == 65; });
        check (cut && out.outputName() == MidiBridge::kVirtual, "une sortie decochee : ses notes finissent, l'autre reste ouverte");
        juce::Thread::sleep (250);
        check (std::any_of (video.begin(), video.end(), [] (const M& m) { return m.isNoteOff() && m.getNoteNumber() == 65; }), "la note de l'autre sortie finit a son heure");
        synth.clear(); video.clear();
        out.configure ({}, MidiBridge::kVirtual, MidiBridge::ClockSend, true, false);
        out.addOutput ("MC-101", [&] (const M& m) { synth.push_back (m); });
        out.setTransport (true, 120);
        juce::Thread::sleep (300);
        out.configure ({}, {}, 0, false, false);
        const auto clocks = [] (const std::vector<M>& v) { int n = 0; for (auto& m : v) n += m.isMidiClock(); return n; };
        const auto starts = [] (const std::vector<M>& v) { int n = 0; for (auto& m : v) n += m.isMidiStart(); return n; };
        check (clocks (synth) > 5 && std::abs (clocks (synth) - clocks (video)) <= 2 && starts (synth) == 1 && starts (video) == 1, "horloge et Start : sur les deux");
        check (out.outputName().isEmpty(), "tout decoche : rien d'ouvert");
    }
    {
        MidiBridge one ([] (const juce::OSCMessage&) {});
        one.noteOut (1, 60, 100, 0);
        check (one.outCount == 0, "sans sortie : rien ne part, pas de plantage");
    }
    std::printf (bad ? "%d ECHEC\n" : "TOUT OK\n", bad);
    return bad != 0;
}
