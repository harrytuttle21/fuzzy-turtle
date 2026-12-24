// Plantage du 24/12 (23 h 22, Mac M2) : REC + Arp : la 1re note de la prise copiait le pattern pour l'Undo dans la tache de l'Arp.
// Sur Mac, une tache a part n'a que 512 Ko de pile (8 Mo sous Linux) ; un pattern en prend 400 depuis l'E2 / E2c. Ici 256 Ko :
// GCC range mieux que clang, il faut donc etre plus severe : aucun pattern sur la pile de ces taches.
#include "harness.h"
#include <pthread.h>

FT_TEST_MAIN ("stack_test", {
#ifdef __linux__
    pthread_attr_t small;                            // pour chaque tache creee ensuite
    pthread_attr_init (&small);
    pthread_attr_setstacksize (&small, 256 * 1024);
    ft::check (pthread_setattr_default_np (&small) == 0, "piles de 256 Ko");
#endif
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->selectGroup (0);
    w->selectSound (5);
    auto& sq = w->sequencer;
    const auto notes = [&] { int n = 0; const auto p = sq.pattern (0); for (int r = 0; r < p.length; ++r) n += ! p.rows[(size_t) r][4].empty(); return n; };

    ft::section ("1. REC avec l'Arp du son");
    w->setSoundArp (4, true);
    w->recArmed = true;
    w->transport->setBpm (200);
    w->transport->play();
    ft::wait (100);
    w->playKey (60, 100, true);
    ft::wait (700);
    w->playKey (60, 0, false);
    w->stopPressed();
    ft::check (notes() > 1, QString ("l'arpege s'enregistre (%1 notes), l'appli tient").arg (notes()));
    w->undo (false);
    ft::check (notes() == 0, "un seul Undo pour la prise");

    ft::section ("2. REC avec un pad de la Maschine (sa tache de lecture)");
    w->setSoundArp (4, false);
    w->recArmed = true;
    w->transport->play();
    ft::wait (100);
    std::thread pads ([&] { w->playPad (5, 100, true); std::this_thread::sleep_for (std::chrono::milliseconds (60)); w->playPad (5, 0, false); });
    pads.join();
    ft::wait (100);
    w->stopPressed();
    ft::check (notes() == 1, "le pad s'enregistre, l'appli tient");
})
