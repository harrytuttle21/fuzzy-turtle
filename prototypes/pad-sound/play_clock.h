// Fuzzy Turtle - tempo, lecture et position donnes aux plugins (P2, 23/12). Comme dans les autres logiciels : leurs
// arpeges, delays et LFO « sync » suivent le morceau. Licence : GPLv3.
//
// DAW Pulses envoie un message a chaque ligne (juste avant ses notes) : tempo, ligne, et pour chaque groupe la signature
// et la place dans la mesure. Entre deux messages, l'horloge avance avec les blocs de la carte son : la position ne
// recule jamais pendant la lecture. Un petit ecart (les messages arrivent a quelques ms pres) est rattrape en douceur ;
// un grand (Play, boucle, saut) d'un coup.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

class PlayClock
{
public:
    static constexpr int kGroups = 16;
    struct Bar { int num = 4, den = 4, inBar = 0; };  // inBar : ligne dans la mesure (1 ligne = 1/16 de ronde)

    // --- fil des messages (un seul) -------------------------------------------------------
    void row (double bpm, int row, const std::array<Bar, kGroups>& bars) { push ({ true, bpm, row, bars }); }
    void stopped (double bpm) { push ({ false, bpm, 0, {} }); }

    // --- fil audio ------------------------------------------------------------------------
    // Une fois par bloc, apres avoir pris les notes (le message d'une ligne part avant ses notes) et avant les plugins.
    void beginBlock (int numSamples, double sampleRate)
    {
        if (playing.load (relaxed))                  // le bloc d'avant est joue
        {
            const double moved = last * tempo.load (relaxed) / 60.0;
            ppq.store (ppq.load (relaxed) + moved * (fixFor > 0 ? ratio : 1.0), relaxed);
            samples.store (samples.load (relaxed) + lastSamples, relaxed);
            fixFor -= moved;
        }
        last = sampleRate > 0 ? numSamples / sampleRate : 0;
        lastSamples = numSamples;
        rate.store (sampleRate, relaxed);
        for (;;)
        {
            const auto r = fifo.read (1);
            if (r.blockSize1 + r.blockSize2 < 1)
                break;
            take (messages[(size_t) (r.blockSize1 > 0 ? r.startIndex1 : r.startIndex2)], sampleRate);
        }
    }

    // La position vue par un plugin de ce groupe (-1 : master, pistes du Multi : 4/4 depuis le debut)
    juce::AudioPlayHead::PositionInfo position (int group, bool still) const
    {
        juce::AudioPlayHead::PositionInfo p;
        const double at = ppq.load (relaxed), sr = rate.load (relaxed);
        const auto n = samples.load (relaxed);
        int num = 4, den = 4;
        double from = 0;
        if (group >= 0 && group < kGroups)
        {
            const auto g = (size_t) group;
            const int s = signature[g].load (relaxed);
            num = s >> 8;
            den = s & 255;
            from = barFrom[g].load (relaxed);
        }
        const double len = 4.0 * num / den;           // en noires
        p.setBpm (tempo.load (relaxed));
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { num, den });
        p.setPpqPosition (at);
        p.setPpqPositionOfLastBarStart (from + std::floor ((at - from) / len) * len);
        p.setTimeInSamples (n);
        p.setTimeInSeconds (sr > 0 ? (double) n / sr : 0.0);
        p.setIsPlaying (! still && playing.load (relaxed));
        p.setIsRecording (false);
        p.setIsLooping (false);
        return p;
    }

private:
    static constexpr auto relaxed = std::memory_order_relaxed;
    static constexpr double kJump = 0.12;            // noires (une demi-ligne) : au-dela, on saute
    static constexpr double kFixOver = 0.25;         // un petit ecart se rattrape (de 10 %) en une ligne
    struct Message { bool play = false; double bpm = 120; int row = 0; std::array<Bar, kGroups> bars {}; };

    void push (const Message& m)
    {
        const auto w = fifo.write (1);
        if (w.blockSize1 + w.blockSize2 > 0)         // plein (pas de carte son) : tant pis, la ligne suivante suffit
            messages[(size_t) (w.blockSize1 > 0 ? w.startIndex1 : w.startIndex2)] = m;
    }

    void take (const Message& m, double sampleRate)
    {
        const double bpm = std::clamp (m.bpm, 20.0, 999.0);
        tempo.store (bpm, relaxed);
        if (! m.play)
        {
            playing.store (false, relaxed);
            return;
        }
        const double wanted = m.row / 4.0, error = wanted - ppq.load (relaxed);
        for (size_t g = 0; g < m.bars.size(); ++g)
        {
            signature[g].store (std::clamp (m.bars[g].num, 1, 255) << 8 | std::clamp (m.bars[g].den, 1, 255), relaxed);
            barFrom[g].store ((m.row - m.bars[g].inBar) / 4.0, relaxed);
        }
        if (! playing.load (relaxed) || std::abs (error) > kJump)
        {
            ppq.store (wanted, relaxed);
            samples.store ((juce::int64) std::llround (wanted * 60.0 / bpm * sampleRate), relaxed);
            fixFor = 0;
        }
        else
        {
            ratio = 1.0 + std::clamp (error * 0.1 / kFixOver, -0.02, 0.02);
            fixFor = kFixOver;
        }
        playing.store (true, relaxed);
    }

    juce::AbstractFifo fifo { 64 };
    std::array<Message, 64> messages {};
    // Ecrits par le fil audio seulement ; atomiques : un plugin peut demander sa position depuis un autre fil
    std::atomic<bool> playing { false };
    std::atomic<double> tempo { 120.0 }, ppq { 0.0 }, rate { 48000.0 };
    std::atomic<juce::int64> samples { 0 };
    std::array<std::atomic<int>, kGroups> signature = fill();
    std::array<std::atomic<double>, kGroups> barFrom {};
    static std::array<std::atomic<int>, kGroups> fill()
    {
        return { 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028, 1028 };   // 4/4
    }
    double last = 0, ratio = 1, fixFor = 0;          // fil audio
    int lastSamples = 0;
};

// La tete de lecture d'un plugin. on = bouton Sync (choix 3a) ; eteint : rien, comme avant la P2.
struct SlotPlayHead : juce::AudioPlayHead
{
    const PlayClock* clock = nullptr;
    int group = -1;
    std::atomic<bool> on { true }, retired { false };
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (clock == nullptr || ! on.load())
            return juce::nullopt;
        return clock->position (group, retired.load());   // remplace, il ne recoit que du silence : lecture arretee
    }
};
