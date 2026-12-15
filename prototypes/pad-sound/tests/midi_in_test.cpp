// RC3 : plusieurs entrees MIDI : la note porte le nom de l'appareil, une seule horloge est suivie.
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
    std::printf (bad ? "%d ECHEC\n" : "TOUT OK\n", bad);
    return bad != 0;
}
