// Test de base : la fenetre s'ouvre, un pad joue une note au (faux) moteur, Shift + MUTE = panic.
#include "harness.h"

FT_TEST_MAIN ("smoke_test", {
    ft::FakeEngine fake;
    ft::check (fake.ok, "faux moteur a l'ecoute sur le port 57390");
    auto w = ft::makeWindow();
    ft::check (w->isVisible(), "fenetre ouverte");
    ft::check (w->engine->running(), "moteur « en marche » (faux)");
    ft::check (w->maschine != nullptr, "w.maschine existe sans Maschine");

    ft::section ("Un pad joue une note");
    w->state.group = 0;
    ft::giveInstruments (*w, 0);
    fake.clear();
    ft::pad (*w, 1, true);
    ft::pad (*w, 1, false, 100, 80);
    ft::check (fake.hits (1).size() == 1, QString ("pad 1 : une note /fuzzy/proto/hit (recu %1)").arg (fake.hits (1).size()));

    ft::section ("Shift + MUTE : panic");
    fake.clear();
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/panic") >= 1, "message /fuzzy/proto/panic envoye");
})
