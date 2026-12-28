// C2 (28/12) : accord joue a cheval sur deux lignes, notes ajoutees au tour de boucle suivant, « Replace » (clic droit sur REC), Arp, Repeat, son mono.
#include "harness.h"
#include "note_repeat.h"
#include "piano_roll.h"
#include "transport.h"

FT_TEST_MAIN ("rec_chords_test", {
    using seq::Cell;
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    auto& sq = w->sequencer;
    const int snd = 6;
    const int t = snd - 1;
    const auto cell = [&] (int row) { return sq.pattern (0).rows[(size_t) row][(size_t) t]; };
    const auto notes = [&] (int row) { auto l = PianoRollView::notesOf (cell (row)); std::sort (l.begin(), l.end()); return l; };
    const auto text = [] (const QList<int>& l) { QStringList s; for (int n : l) s << QString::number (n); return s.join (" "); };
    const auto clear = [&] { sq.clear (0); };
    const auto count = [&] { int n = 0; for (int r = 0; r < 16; ++r) n += cell (r).chordSize(); return n; };
    using L = QList<int>;

    ft::section ("1. Un accord a cheval sur deux lignes");
    auto a = sq.record (0, t, 60, 100, 2.45);
    sq.record (0, t, 64, 80, 2.60);
    ft::check (notes (2) == L { 60 } && notes (3) == L { 64 }, "avant : coupe sur deux lignes");
    clear();
    a = sq.record (0, t, 60, 100, 2.45);
    auto b = sq.record (0, t, 64, 80, 2.60, false, { a }, &a);
    ft::check (notes (2) == (L { 60, 64 }) && cell (3).empty(), "avec la touche d'a cote : un seul accord");
    ft::check (cell (2).offsetOf (60) == 11 && cell (2).offsetOf (64) == 12 && cell (2).velocityOf (64) == 80, "le doigt en retard : 12/24 de ligne au plus, sa force");
    b = sq.record (0, t, 67, 90, 2.70, false, { a, b }, &b);
    ft::check (notes (2) == (L { 60, 64, 67 }) && b.row == 2, "3e doigt");
    clear();
    sq.setCell (0, 3, t, { 50, 77, 2, 0 });
    a = sq.record (0, t, 60, 100, 2.45);
    sq.record (0, t, 64, 80, 2.60, false, { a }, &a);
    ft::check (notes (3) == L { 50 } && cell (3).velocity == 77, "la note deja ecrite sur la ligne suivante n'est plus effacee");
    clear();
    a = sq.record (0, t, 60, 100, 15.40);
    sq.record (0, t, 64, 80, 0.02, false, { a }, &a);
    ft::check (notes (15) == (L { 60, 64 }) && cell (0).empty() && cell (15).offsetOf (64) == 12, "a la fin de la boucle");
    clear();
    a = sq.record (0, t, 60, 100, 15.80);
    sq.record (0, t, 64, 80, 0.10, false, { a }, &a);
    ft::check (notes (0) == (L { 60, 64 }) && cell (0).offsetOf (60) == -5 && cell (0).offsetOf (64) == 2, "autour du premier temps : " + QString::number (cell (0).offsetOf (60)) + " " + QString::number (cell (0).offsetOf (64)));
    clear();
    a = sq.record (0, t, 60, 100, 2.49);
    sq.record (0, t, 64, 100, 2.51, true, { a }, &a);
    ft::check (notes (2) == (L { 60, 64 }) && cell (2).offsetOf (64) == cell (2).offsetOf (60), "accord d'une seule touche (Chords) : jamais coupe, d'un bloc");
    clear();
    a = sq.record (0, t, 60, 100, 2.45);
    sq.setCell (0, 2, t, {});
    sq.record (0, t, 64, 100, 2.60, false, { a }, &a);
    ft::check (cell (2).empty() && notes (3) == L { 64 }, "case effacee entre-temps : comme une note seule");

    ft::section ("2. Le tour suivant : les notes s'ajoutent");
    clear();
    a = sq.record (0, t, 60, 100, 4.0, false, {}, nullptr, true);
    sq.setLength (a, 4);
    b = sq.record (0, t, 64, 70, 4.125, false, {}, nullptr, true);
    sq.setLength (b, 1);
    ft::check (notes (4) == (L { 60, 64 }) && cell (4).velocityOf (60) == 100 && cell (4).velocityOf (64) == 70 && cell (4).offsetOf (60) == 0 && cell (4).offsetOf (64) == 3, "ajoutee, avec sa force et son moment");
    ft::check (cell (4).length == 4, "la duree la plus longue est gardee");
    b = sq.record (0, t, 67, 70, 4.0, false, {}, nullptr, true);
    sq.setLength (b, 6);
    ft::check (cell (4).length == 6 && cell (4).chordSize() == 3, "une note plus longue allonge l'accord");
    sq.record (0, t, 64, 30, 3.875, false, {}, nullptr, true);
    ft::check (cell (4).chordSize() == 3 && cell (4).velocityOf (64) == 30 && cell (4).offsetOf (64) == -3 && cell (4).velocityOf (60) == 100 && cell (4).offsetOf (60) == 0, "la meme note : force et moment remplaces, pas de doublon");
    sq.record (0, t, 60, 45, 4.25, false, {}, nullptr, true);
    ft::check (cell (4).velocityOf (60) == 45 && cell (4).offsetOf (60) == 6 && cell (4).velocityOf (64) == 30 && cell (4).offsetOf (64) == -3, "la premiere note aussi, sans bouger les autres");
    for (int n : { 70, 72, 74, 76, 78 }) sq.record (0, t, n, 100, 4.0, false, {}, nullptr, true);
    const auto before = cell (4);
    b = sq.record (0, t, 80, 100, 4.0, false, {}, nullptr, true);
    sq.setLength (b, 40);
    ft::check (before.chordSize() == 8 && b.full && cell (4) == before, "8 notes : la 9e ne change rien, et c'est dit");
    ft::check (! sq.record (0, t, 78, 20, 4.0, false, {}, nullptr, true).full && cell (4).velocityOf (78) == 20, "case pleine : une note deja la se refait encore");
    clear();
    a = sq.record (0, t, 60, 100, 4.0, false, {}, nullptr, true);
    sq.setLength (a, 8);
    a = sq.record (0, t, 60, 50, 4.0, false, {}, nullptr, true);
    sq.setLength (a, 2);
    ft::check (cell (4).chordSize() == 1 && cell (4).velocity == 50 && cell (4).length == 2, "une note seule rejouee : refaite, sa duree aussi (batterie, basse)");
    a = sq.record (0, t, 64, 90, 4.25, false, {}, nullptr, true);
    sq.record (0, t, 68, 90, 4.27, true, { a }, &a, true);
    ft::check (cell (4).offsetOf (60) == 0 && cell (4).offsetOf (64) == 6 && cell (4).offsetOf (68) == 6, "accord d'une touche ajoute a une note : d'un bloc, a son moment");
    sq.record (0, t, 72, 50, 4.0);
    ft::check (notes (4) == L { 72 }, "sans « Add » : remplace, comme avant");

    ft::section ("3. Au clavier, REC allume");
    clear();
    ft::check (! w->recReplace, "au depart : les notes s'ajoutent (choix 1a)");
    st.soundPoly[(size_t) st.index (0, snd)] = 4;
    w->selectSound (snd);
    ft::wait (50);
    w->transport->setBpm (40);                       // une ligne = 375 ms
    w->recArmed = true;
    w->transport->play();
    const auto until = [&] (double part) { QElapsedTimer e; e.start(); double p = 0; do { p = w->transport->position(); p -= std::floor (p); } while (e.elapsed() < 3000 && ! (p >= part && p < part + 0.04)); };
    const auto nap = [] (int ms) { QElapsedTimer e; e.start(); while (e.elapsed() < ms) {} };
    ft::wait (60);
    until (0.46);
    const int row = (int) std::floor (w->transport->position()) % 16;
    w->playNote (60, 90, true);
    nap (24);
    w->playNote (64, 60, true);
    const double at = w->transport->position() - std::floor (w->transport->position());
    ft::wait (40);
    w->playNote (60, 0, false); w->playNote (64, 0, false);
    ft::check (at > 0.5 && notes (row) == (L { 60, 64 }) && cell ((row + 1) % 16).empty(), QString ("deux doigts a 24 ms, a cheval (%1) : un accord, ligne %2 : %3").arg (at, 0, 'f', 2).arg (row).arg (text (notes (row))));
    clear();
    until (0.46);
    const int row2 = (int) std::floor (w->transport->position()) % 16;
    w->playNote (60, 90, true);
    nap (60);
    w->playNote (64, 60, true);
    ft::wait (40);
    w->playNote (60, 0, false); w->playNote (64, 0, false);
    ft::check (notes (row2) == L { 60 } && notes ((row2 + 1) % 16) == L { 64 }, "60 ms d'ecart : deux notes, comme joue");
    clear();
    until (0.46);
    const int row3 = (int) std::floor (w->transport->position()) % 16;
    w->playNote (60, 90, true); w->playNote (60, 0, false);
    nap (24);
    w->playNote (64, 60, true); w->playNote (64, 0, false);
    ft::check (notes (row3) == L { 60 } && notes ((row3 + 1) % 16) == L { 64 }, "touche deja relachee : deux notes");
    w->keySettings.scale = 1;
    w->keySettings.chordMode = 1;                    // Harmonizer : une touche = un accord
    w->keySettings.harmony = 2;
    w->syncPcKeys();
    int split = 0, size = 0;
    bool block = true;
    for (int i = 0; i < 6; ++i)
    {
        clear();
        QElapsedTimer e; e.start();
        for (double p = 0; e.elapsed() < 3000 && ! (p >= 0.4999 && p < 0.52);) { p = w->transport->position(); p -= std::floor (p); }
        w->playKey (60, 90, true);
        w->playKey (60, 0, false);
        int rows = 0;
        for (int r = 0; r < 16; ++r)
            if (const Cell c = cell (r); ! c.empty())
            {
                ++rows;
                size = c.chordSize();
                for (int n : PianoRollView::notesOf (c)) block &= c.offsetOf (n) == c.offset;
            }
        split += rows != 1;
    }
    ft::check (split == 0 && size > 1 && block, QString ("une touche = un accord de %1 notes, pile au milieu, 6 fois : jamais coupe").arg (size));
    w->keySettings.chordMode = 0;
    w->syncPcKeys();
    w->stopPressed();

    ft::section ("4. Tour apres tour, une prise, Undo");
    clear();
    sq.setPatternLength (0, 2);
    w->transport->setBpm (120);                      // un tour = 250 ms
    w->recArmed = true;
    const auto early = [&] { const double p = w->transport->position(); return p - 2 * std::floor (p / 2) < 0.2; };
    const auto top = [&] { while (! (early() && early())) {} };   // lu deux fois : l'horloge change de ligne en deux temps
    const auto pass = [&] (int note) { top(); w->playNote (note, 90, true); ft::wait (20); w->playNote (note, 0, false); ft::wait (100); };
    sq.setCell (0, 0, t, { 48, 100, 1, 0 });
    ft::wait (20);
    w->transport->play();
    ft::wait (30);
    pass (60); pass (64); pass (67);
    ft::check (notes (0) == (L { 48, 60, 64, 67 }), "trois tours : l'accord se construit : " + text (notes (0)));
    w->stopPressed();
    w->undo (0);
    ft::check (notes (0) == L { 48 }, "un seul Undo enleve la prise : " + text (notes (0)));
    st.soundPoly[(size_t) st.index (0, snd)] = 1;
    w->transport->play();
    ft::wait (30);
    pass (60); pass (64);
    w->stopPressed();
    ft::check (notes (0) == L { 64 }, "son mono : la nouvelle note remplace : " + text (notes (0)));
    st.soundPoly[(size_t) st.index (0, snd)] = 4;

    ft::section ("5. Clic droit sur REC");
    {
        QMenu menu;
        w->recMenu (menu);
        QList<QAction*> l;
        for (auto* x : menu.actions()) if (x->isCheckable()) l << x;
        ft::check (l.size() == 2 && l[0]->isChecked() && ! l[1]->isChecked(), "Add / Replace, Add coche");
        l[1]->trigger();
        ft::check (w->recReplace && QSettings().value ("record/replace").toBool() && w->toastText == "REC: REPLACE NOTES", "Replace : garde pour la prochaine fois");
    }
    sq.setCell (0, 0, t, { 48, 100, 1, 0 });
    w->transport->play();
    ft::wait (30);
    pass (60); pass (64);
    w->stopPressed();
    ft::check (notes (0) == L { 64 }, "Replace : comme avant la C2 : " + text (notes (0)));
    {
        QMenu menu;
        w->recMenu (menu);
        for (auto* x : menu.actions()) if (x->isCheckable()) { x->trigger(); break; }
        ft::check (! w->recReplace && ! QSettings().value ("record/replace").toBool(), "retour a Add");
    }

    ft::section ("6. Repeat et Arp");
    clear();
    w->recArmed = true;
    w->transport->play();
    ft::wait (30);
    const auto play = [&] (int note, bool merge, bool arp) { NoteRepeat::Source s; s.group = 0; s.sound = snd; s.note = note; s.velocity = 90; s.arp = arp; w->noteRepeat->played (s, 0.4, merge); };
    
    top(); play (60, false, false); play (64, true, false);
    ft::wait (200);
    top(); play (67, false, false);
    ft::check (notes (0) == (L { 60, 64, 67 }), "Repeat : les accords s'ajoutent : " + text (notes (0)));
    ft::wait (200);
    top(); play (72, false, true);
    ft::check (notes (0) == L { 72 }, "Arp : remplace toujours : " + text (notes (0)));
    w->stopPressed();
    clear();
    session::SoundArp cfg;
    cfg.on = true;
    bool all = true;
    int seen = 0;
    const auto was = w->noteRepeat->played;
    w->noteRepeat->played = [&] (const NoteRepeat::Source& s, double, bool) { all &= s.arp; ++seen; };
    w->noteRepeat->setArp (st.index (0, snd), cfg);
    w->noteRepeat->pressArp (500, { { 0, snd, 60, 100 }, { 0, snd, 64, 100 } });
    ft::wait (400);
    w->noteRepeat->releaseAll();
    ft::wait (50);
    ft::check (seen > 1 && all, QString ("le vrai Arp se fait reconnaitre (%1 notes)").arg (seen));
    all = false;
    w->noteRepeat->on = true;
    w->noteRepeat->press (501, { { 0, snd, 60, 100 } });
    ft::wait (200);
    w->noteRepeat->releaseAll();
    ft::wait (50);
    ft::check (! all, "le Repeat n'est pas pris pour un Arp");
    w->noteRepeat->played = was;
    w->noteRepeat->on = false;

    ft::section ("7. Case pleine : le message");
    clear();
    Cell full { 40, 100, 1, 0 };
    for (int i = 0; i < seq::kChordExtra; ++i) full.extra[(size_t) i] = 41 + i;
    sq.setCell (0, 0, t, full);
    sq.setCell (0, 1, t, full);
    w->toastText.clear();
    w->transport->play();
    ft::wait (30);
    w->playNote (80, 90, true); w->playNote (80, 0, false);
    ft::wait (30);
    w->stopPressed();
    ft::check (w->toastText == "CHORD FULL: 8 NOTES" && count() == 16, "« CHORD FULL » : " + w->toastText);
})
