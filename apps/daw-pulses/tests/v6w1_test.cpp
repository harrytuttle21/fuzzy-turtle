// V6w1 (12/12) : positions du Multi precises. Les nombres OSC sont en float32 : a 20 min, un temps
// perd ~0,1 ms (~5 echantillons). L'appli envoie en plus, a la fin du message, le reste de chaque
// temps (t - (float) t) ; le moteur additionne les deux. Un ancien moteur ignore ces restes.
#include "harness.h"

namespace {

double sum (const ft::OscMessage& m, int value, int restIndex)
{
    return (double) m.args.value (value).toFloat() + (double) m.args.value (restIndex).toFloat();
}

} // namespace

FT_TEST_MAIN ("v6w1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (300);
    fake.messages.clear();
    const double start = 1234.567891, fileIn = 61.000123, keep = 95.25, fadeIn = 0.125, fadeOut = 2.0000042;
    w->engine->setClipSpot (3, 1, 7, start, fileIn, keep, fadeIn, fadeOut);
    w->engine->playClips (1234.567891);
    w->engine->setClipLoop (600.000021, 1199.999987);
    ft::wait (200);

    ft::section ("clip/spot : 8 valeurs comme avant, puis les 5 restes");
    const auto spots = fake.only ("/fuzzy/proto/clip/spot");
    ft::check (spots.size() == 1 && spots[0].args.size() == 13, "13 valeurs (8 + 5 restes)");
    if (spots.size() == 1 && spots[0].args.size() == 13)
    {
        const auto& m = spots[0];
        ft::check (m.arg (0) == 3 && m.arg (1) == 1 && m.arg (2) == 7, "piste, place, emplacement inchanges");
        const double alone = std::abs ((double) m.args[3].toFloat() - start);
        ft::check (alone > 1e-5, QString ("le float seul perd %1 ms").arg (alone * 1000, 0, 'f', 4));
        const double values[] = { start, fileIn, keep, fadeIn, fadeOut };
        bool exact = true;
        for (int i = 0; i < 5; ++i)
            exact &= std::abs (sum (m, 3 + i, 8 + i) - values[i]) < 1e-9;
        ft::check (exact, "float + reste = le temps exact (debut, entree, duree, fondus), a 1 ns pres");
    }

    ft::section ("clip/play et clip/loop : + restes");
    const auto plays = fake.only ("/fuzzy/proto/clip/play");
    ft::check (plays.size() == 1 && plays[0].args.size() == 2 && std::abs (sum (plays[0], 0, 1) - 1234.567891) < 1e-9,
               "clip/play : position exacte");
    const auto loops = fake.only ("/fuzzy/proto/clip/loop");
    ft::check (loops.size() == 1 && loops[0].args.size() == 4 && std::abs (sum (loops[0], 0, 2) - 600.000021) < 1e-9
                   && std::abs (sum (loops[0], 1, 3) - 1199.999987) < 1e-9,
               "clip/loop : debut et fin exacts");
    return ft::finish ("v6w1_test");
})
