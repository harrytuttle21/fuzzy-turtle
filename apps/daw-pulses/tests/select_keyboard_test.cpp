// Bug signale le 09/12 (19 h 04) : en mode KEYBOARD de la Maschine, SELECT + pad ne choisit plus
// le son (instrument / sample) du pad. Le test fait le geste comme la Maschine : SELECT tenu,
// pad appuye puis relache, SELECT relache. Attendu : le son choisi devient celui du pad, rien
// ne joue, et ensuite les pads jouent ce son en notes.
#include "harness.h"

FT_TEST_MAIN ("select_keyboard_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->selectSound (5);
    w->setPadKeyboard (true);
    ft::wait (100);
    ft::check (w->padKeyboard && w->state.sound == 5, "depart : KEYBOARD, son 05");

    for (int target : { 7, 2, 12 })
    {
        ft::section (qPrintable (QString ("SELECT + pad %1").arg (target)));
        fake.clear();
        ft::button (*w, "select", true);
        ft::pad (*w, target, true, 100, 60);
        ft::pad (*w, target, false, 0, 60);
        ft::button (*w, "select", false);
        ft::wait (100);
        std::printf ("   son choisi : %d, notes jouees : %d\n", w->state.sound.load(), (int) fake.hits().size());
        ft::check (w->state.sound == target, QString ("le son choisi devient %1").arg (target));
        ft::check (fake.hits().empty(), "aucune note jouee pendant le choix");
        ft::check (w->padKeyboard, "on reste en KEYBOARD");
        fake.clear();
        ft::pad (*w, 1, true, 100, 60);
        ft::pad (*w, 1, false, 0, 60);
        const auto h = fake.hits();
        ft::check (! h.empty() && h.front().arg (0) == target, QString ("ensuite le pad 1 joue le son %1").arg (target));
    }

    // Meme geste, mais l'onglet Songs est devant (vue Song visible a l'ecran)
    ft::section ("SELECT + pad 9 avec l'onglet Songs devant");
    {
        seq::Scene sc;                               // scene 9 pleine : l'ancien code l'aurait ajoutee
        sc.used = true;
        sc.pattern.fill (0);
        w->sequencer.setScene (8, sc);
        w->patternBar->sceneBank = 0;
    }
    w->songDock->show();
    w->songDock->raise();
    ft::wait (200);
    w->refreshMaschine();
    std::printf ("   vue Song visible : %d, arrangerMode : %d\n", ! w->songView->visibleRegion().isEmpty(), w->arrangerMode.load());
    const size_t before = w->sequencer.song().size();
    ft::button (*w, "select", true);
    ft::pad (*w, 9, true, 100, 60);
    ft::pad (*w, 9, false, 0, 60);
    ft::button (*w, "select", false);
    ft::wait (150);
    std::printf ("   son choisi : %d, blocs de la Song : %d -> %d\n", w->state.sound.load(), (int) before, (int) w->sequencer.song().size());
    ft::check (w->state.sound == 9, "le son choisi devient 9");
    ft::check (w->sequencer.song().size() == before, "aucune scene ajoutee a la Song");

    ft::section ("CHORDS, onglet Songs devant : SELECT + pad 4 choisit le son");
    w->setPadChords (true);
    ft::wait (100);
    ft::button (*w, "select", true);
    ft::pad (*w, 4, true, 100, 60);
    ft::pad (*w, 4, false, 0, 60);
    ft::button (*w, "select", false);
    ft::wait (150);
    ft::check (w->state.sound == 4, "le son choisi devient 4");
    ft::check (w->sequencer.song().size() == before, "aucune scene ajoutee a la Song");

    ft::section ("Pad mode, onglet Songs devant : SELECT + pad 9 ajoute toujours la scene 9 (ARRANGER)");
    w->setPadKeyboard (false);
    ft::wait (100);
    w->refreshMaschine();
    ft::button (*w, "select", true);
    ft::pad (*w, 9, true, 100, 60);
    ft::pad (*w, 9, false, 0, 60);
    ft::button (*w, "select", false);
    ft::wait (150);
    ft::check (w->sequencer.song().size() == before + 1, "un bloc ajoute a la Song");
})
