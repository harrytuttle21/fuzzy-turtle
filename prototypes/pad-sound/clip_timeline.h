// Fuzzy pad sound — timeline du Multi Audio : ou lire chaque bloc audio, dans chaque bloc de calcul (T2, 25/12).
//
// Les ordres (places, boucle, depart, arret) arrivent par OSC ; le fil audio les prend au debut d'un bloc de calcul, tous
// ensemble : un depart ne peut plus se perdre, et des places et une position changees au meme moment ne se melangent pas.
//
// rate : tempo du projet / tempo du bloc. Un bloc n'est jamais etire. A un depart ou a un saut au milieu du bloc, on lit le
// passage du fichier qui correspond a cette mesure (temps ecoule x rate), puis il avance a sa vitesse.
// hold : le tempo vient de changer pendant la lecture ; les nouvelles places attendent le prochain depart (mesure suivante).
// Un saut : l'ancien passage s'eteint pendant que le nouveau monte (5 ms). Un bloc qui commence juste la garde son attaque.
// Licence : GPLv3.
#pragma once
#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

class ClipTimeline
{
public:
    static constexpr int kTracks = 16;
    static constexpr int kSpots = 32;                // blocs par piste
    static constexpr int kGhosts = 32;
    static constexpr int kReads = 96;                // 64 blocs a la fois + ceux qui s'eteignent
    static constexpr double kCross = 0.005;          // fondu d'un saut (s)

    struct Spot
    {
        int slot = -1;                               // emplacement du fichier (-1 : place vide)
        double start = 0, in = 0, keep = 0;          // debut, entree dans le fichier, duree gardee (0 = jusqu'a la fin), en s
        double fadeIn = 0, fadeOut = 0;
        double rate = 1;
        bool operator== (const Spot&) const = default;
    };
    using Spots = std::array<std::array<Spot, kSpots>, kTracks>;

    struct Read                                      // un passage a lire (secondes du fichier)
    {
        int slot = -1, track = 0;
        double at = 0, first = 0, length = 0, fadeIn = 0, fadeOut = 0;
        double ramp = 1, rampStep = 0;               // fondu d'un saut : gain au debut du bloc de calcul, et par seconde
    };

    // ------------------------------------------------------------------ ordres (fil OSC)
    void setSpot (int track, int index, const Spot& s)
    {
        if (track < 0 || track >= kTracks || index < 0 || index >= kSpots) return;
        const juce::SpinLock::ScopedLockType l (lock);
        asked[(size_t) track][(size_t) index] = s;
        moved = true;
        ++version;
    }
    void clear (int track)
    {
        if (track < 0 || track >= kTracks) return;
        const juce::SpinLock::ScopedLockType l (lock);
        asked[(size_t) track].fill ({});
        moved = true;
        ++version;
    }
    void setLoop (double from, double to)            // to <= from : pas de boucle
    {
        const juce::SpinLock::ScopedLockType l (lock);
        askedFrom = from;
        askedTo = to;
    }
    void hold()
    {
        const juce::SpinLock::ScopedLockType l (lock);
        held = on.load();                            // a l'arret : rien a attendre
    }
    // within > 0 : un bloc deja a moins de `within` secondes de sa place n'est pas touche (pas de saut pour rien)
    void play (double from, double within = 0)
    {
        const juce::SpinLock::ScopedLockType l (lock);
        jump = true;
        jumpTo = std::max (0.0, from);
        jumpWithin = within;
        held = false;
        on = true;
    }
    void stop()
    {
        const juce::SpinLock::ScopedLockType l (lock);
        jump = held = false;
        on = false;
    }

    // ------------------------------------------------------------------ tache du disque (D1)
    // Les passages a preparer : ceux qui commencent dans moins de `ahead` secondes, et ceux qu'il faudrait tout de suite a l'un des
    // endroits `cues` (curseur, debut de boucle). give (emplacement, secondes dans le fichier, dans combien de temps)
    template <typename Give>
    void upcoming (const std::vector<double>& cues, double ahead, const Give& give)
    {
        double from = -1, to = -1;
        {
            const juce::SpinLock::ScopedLockType l (lock);
            if (seenVersion != version)              // copie seulement si une place a change (le fil audio n'attend jamais ce verrou)
            {
                seen = asked;
                seenVersion = version;
            }
            from = askedFrom;
            to = askedTo;
        }
        const auto at = [&] (double place, bool startsOnly)
        {
            for (const auto& track : seen)
                for (const Spot& s : track)
                {
                    const double into = place - s.start;
                    if (s.slot < 0 || into < -ahead || (into > 0 && (startsOnly || (s.keep > 0 && into * s.rate >= s.keep))))
                        continue;
                    give (s.slot, s.in + std::max (0.0, into) * s.rate, std::max (0.0, -into));
                }
        };
        if (on.load())
            at (seenPos.load(), true);
        if (to > from && from >= 0)
            at (from, false);
        for (const double c : cues)
            at (c, false);
    }

    // ------------------------------------------------------------------ fil audio
    // Les passages a lire pour ce bloc de calcul de `seconds`, puis la timeline avance. lengthOf (slot) : duree du fichier (0 : pas la)
    template <typename LengthOf>
    int block (double seconds, std::array<Read, kReads>& out, const LengthOf& lengthOf)
    {
        {
            const juce::SpinLock::ScopedTryLockType l (lock);   // jamais d'attente : occupe, au bloc suivant
            if (l.isLocked())
            {
                if (jump || (moved && ! held))
                {
                    change (&asked, jump, jump ? jumpTo : pos, jump ? jumpWithin : 0.0, lengthOf);
                    if (jump)
                    {
                        pos = jumpTo;
                        running = true;
                    }
                    jump = moved = false;
                }
                if (! held)
                {
                    loopFrom = askedFrom;
                    loopTo = askedTo;
                }
            }
        }
        if (! on.load())
        {
            running = false;
            crossLeft = 0;
        }
        if (! running)
            return 0;
        int n = 0;
        const double up = 1.0 - crossLeft / kCross;
        for (int t = 0; t < kTracks; ++t)
            for (int k = 0; k < kSpots && n < kReads - kGhosts; ++k)
            {
                const Live& v = live[(size_t) t][(size_t) k];
                if (v.spot.slot < 0) continue;
                double first = 0, length = 0;
                if (! shape (v.spot, lengthOf, first, length)) continue;
                const double rel = pos - v.spot.start + v.shift;
                if (rel + seconds <= 0 || rel >= length) continue;   // pas encore commence, ou deja fini
                Read r { v.spot.slot, t, first + rel, first, length, v.spot.fadeIn, v.spot.fadeOut };
                if (v.mid && crossLeft > 0)
                {
                    r.ramp = up;
                    r.rampStep = 1.0 / kCross;
                }
                out[(size_t) n++] = r;
            }
        if (crossLeft > 0)
        {
            for (int g = 0; g < ghostCount && n < kReads; ++g)
            {
                Ghost& v = ghosts[(size_t) g];
                double first = 0, length = 0;
                if (shape (v.spot, lengthOf, first, length) && v.rel < length)
                    out[(size_t) n++] = { v.spot.slot, v.track, first + v.rel, first, length, v.spot.fadeIn, v.spot.fadeOut,
                                          crossLeft / kCross, -1.0 / kCross };
                v.rel += seconds;
            }
            crossLeft = std::max (0.0, crossLeft - seconds);
        }
        const double next = pos + seconds;
        if (loopTo > loopFrom && loopFrom >= 0 && pos < loopTo && next >= loopTo)   // lot 3 : boucle du Multi
        {
            const double back = loopFrom + (next - loopTo);
            pos = next;
            change (nullptr, true, back, 0.0, lengthOf);
            pos = back;
        }
        else
            pos = next;
        seenPos.store (pos, std::memory_order_relaxed);
        return n;
    }
    double position() const { return pos; }          // (fil audio, tests)

private:
    struct Live { Spot spot; double shift = 0; bool mid = false; };   // shift : avance dans le fichier ; mid : vient de sauter
    struct Ghost { Spot spot; int track = 0; double rel = 0; };

    template <typename LengthOf>
    static bool shape (const Spot& s, const LengthOf& lengthOf, double& first, double& length)
    {
        const double file = lengthOf (s.slot);
        first = std::min (s.in, file);
        length = s.keep > 0 ? std::min (s.keep, file - first) : file - first;
        return file > 0 && length > 0;
    }

    // Nouvelles places (nullptr : les memes) et, si jumped, nouvelle position
    template <typename LengthOf>
    void change (const Spots* next, bool jumped, double at, double within, const LengthOf& lengthOf)
    {
        constexpr double kHere = 1.0e-4;             // plus pres : le meme endroit
        int gone = 0;
        bool cross = false;
        for (int t = 0; t < kTracks; ++t)
            for (int k = 0; k < kSpots; ++k)
            {
                Live& v = live[(size_t) t][(size_t) k];
                const Spot s = next != nullptr ? (*next)[(size_t) t][(size_t) k] : v.spot;
                v.mid = false;
                if ((s.slot < 0 && v.spot.slot < 0) || (! jumped && s == v.spot))
                    continue;
                double first = 0, length = 0, oldFirst = 0, oldLength = 0;
                const double rel = pos - v.spot.start + v.shift;
                const bool was = running && v.spot.slot >= 0 && shape (v.spot, lengthOf, oldFirst, oldLength) && rel > 0 && rel < oldLength;
                const bool ok = s.slot >= 0 && shape (s, lengthOf, first, length);
                const double into = at - s.start;
                const double wasAt = oldFirst + rel;
                double shift = into > kHere ? into * (s.rate - 1.0) : 0.0;
                // Bloc rogne, ou un autre reglage que sa place : il continue ou il en est
                if (! jumped && was && ok && s.slot == v.spot.slot && std::abs (first + into + v.shift - wasAt) < kHere)
                    shift = v.shift;
                const bool will = ok && into > kHere && into + shift > 0 && into + shift < length;
                if (was && will && s.slot == v.spot.slot && std::abs (first + into + shift - wasAt) <= std::max (within, kHere))
                    shift = wasAt - first - into;    // deja (presque) la : pas de saut
                else
                {
                    if (was && gone < kGhosts)
                        ghosts[(size_t) gone++] = { v.spot, t, rel };
                    v.mid = will && running;
                    cross |= was || v.mid;
                }
                v.spot = s;
                v.shift = shift;
            }
        ghostCount = gone;
        crossLeft = cross ? kCross : 0.0;
    }

    juce::SpinLock lock;                             // les ordres (asked..., jump..., held)
    Spots asked {};
    unsigned version = 0;
    std::atomic<double> seenPos { 0 };
    Spots seen {};                                   // D1 : tache du disque seulement
    unsigned seenVersion = 0;
    bool moved = false, held = false, jump = false;
    double jumpTo = 0, jumpWithin = 0, askedFrom = -1, askedTo = -1;
    std::atomic<bool> on { false };

    std::array<std::array<Live, kSpots>, kTracks> live {};   // a partir d'ici : fil audio seulement
    std::array<Ghost, kGhosts> ghosts {};
    int ghostCount = 0;
    double crossLeft = 0, pos = 0, loopFrom = -1, loopTo = -1;
    bool running = false;
};
