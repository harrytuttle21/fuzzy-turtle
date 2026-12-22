// Drums 2b (22/12) : FILL joue une fois tout de suite (1a), retour au pattern d'avant (2a) ; Shift + FILL : boucle.
#include "harness.h"
#include "drum_styles.h"
#include "drums_view.h"

namespace
{
seq::Pattern mark (int length, int base)             // une note par ligne : base + ligne (on voit qui joue, et ou)
{
    seq::Pattern p;
    p.length = length;
    for (int r = 0; r < length; ++r)
        p.rows[(size_t) r][0] = { base + r, 100, 1, 0 };
    return p;
}
int noteAt (seq::Sequencer& s, int row, int group = 0)
{
    for (const auto& h : s.hitsForRow (row, 100.0))
        if (h.group == group && h.track == 0)
            return h.note;
    return -1;
}
// lignes from..to : la note de chaque ligne
QString run (seq::Sequencer& s, int from, int to, int group = 0)
{
    QStringList l;
    for (int r = from; r <= to; ++r)
        l << QString::number (noteAt (s, r, group));
    return l.join (' ');
}
QString seqOf (int from, int to)
{
    QStringList l;
    for (int n = from; n <= to; ++n)
        l << QString::number (n);
    return l.join (' ');
}
void setup (seq::Sequencer& s, int lenA = 16)        // 0 : A (20..), 1 : B (60..), 2 : Fill (100..)
{
    s.reset();
    s.setPatternAt (0, 0, mark (lenA, 20));
    s.setPatternAt (0, 1, mark (16, 60));
    s.setPatternAt (0, 2, mark (16, 100));
    s.selectPattern (0, 0, false);
}
}

FT_TEST_MAIN ("drums2b_test", {
    ft::section ("1. Tout de suite, a l'endroit ou en est la mesure ; retour au 1er temps suivant (1a, 2a)");
    {
        seq::Sequencer s;
        setup (s);
        run (s, 0, 7);
        s.playOnce (0, 2);
        ft::check (s.oncePattern (0) == 2 && s.currentPattern (0) == 0 && s.queuedPattern (0) == seq::kNoQueue, "A reste le pattern du groupe");
        ft::check (run (s, 8, 15) == seqOf (108, 115), "lignes 9-16 du Fill");
        ft::check (s.oncePattern (0) == -1 && run (s, 16, 31) == seqOf (20, 35), "puis A depuis son debut");
        s.playOnce (0, 2);                           // appui sur la derniere ligne : le Fill entier
        ft::check (run (s, 32, 47) == seqOf (100, 115) && run (s, 48, 50) == seqOf (20, 22), "appui en fin de mesure : le Fill entier");
    }
    ft::section ("2. A de 2 mesures : rien ne se decale (la 2e mesure suit)");
    {
        seq::Sequencer s;
        setup (s, 32);
        run (s, 0, 3);
        s.playOnce (0, 2);
        ft::check (run (s, 4, 15) == seqOf (104, 115) && run (s, 16, 31) == seqOf (36, 51) && run (s, 32, 34) == seqOf (20, 22), "Fill, 2e mesure de A, debut de A");
    }
    ft::section ("3. FILL encore : une fois de plus ; A / B pendant le Fill : apres lui");
    {
        seq::Sequencer s;
        setup (s);
        run (s, 0, 11);
        s.playOnce (0, 2);
        run (s, 12, 13);
        s.playOnce (0, 2);
        ft::check (run (s, 14, 31) == "114 115 " + seqOf (100, 115) && noteAt (s, 32) == 20, "2 passages, puis A");
        s.playOnce (0, 2);
        run (s, 33, 34);
        s.playOnce (0, 2);
        s.selectPattern (0, 1, true);                // B : annule le passage de plus
        ft::check (run (s, 35, 47) == seqOf (103, 115) && run (s, 48, 63) == seqOf (60, 75) && s.currentPattern (0) == 1, "B part a la fin du Fill");
        setup (s, 32);
        run (s, 0, 3);
        s.playOnce (0, 2);
        s.selectPattern (0, 1, true);
        run (s, 4, 15);
        ft::check (run (s, 16, 18) == seqOf (60, 62), "A de 2 mesures : B n'attend pas la 2e mesure de A");
        setup (s);
        run (s, 0, 3);
        s.selectPattern (0, 1, true);                // B demande avant le FILL
        s.playOnce (0, 2);
        ft::check (run (s, 4, 15) == seqOf (104, 115) && noteAt (s, 16) == 60, "B demande avant : il vient apres le Fill");
    }
    ft::section ("4. Groupe eteint, STOP, pattern efface ou deplace, notes en avance");
    {
        seq::Sequencer s;
        setup (s);
        s.selectPattern (0, seq::kOff, false);
        run (s, 0, 7);
        s.playOnce (0, 2);
        ft::check (run (s, 8, 15) == seqOf (108, 115) && noteAt (s, 16) == -1, "groupe eteint : le Fill, puis le silence");
        setup (s);
        run (s, 0, 7);
        s.playOnce (0, 2);
        s.resetPlayback();
        ft::check (s.oncePattern (0) == -1 && noteAt (s, 0) == 20, "STOP : A");
        s.playOnce (0, 2);
        s.removePattern (0, 2);
        ft::check (noteAt (s, 1) == 21 && s.oncePattern (0) == -1, "Fill efface pendant qu'il joue : A");
        setup (s);
        s.playOnce (0, 2);
        s.swapPatterns (0, 2, 9);
        ft::check (noteAt (s, 0) == 100 && s.oncePattern (0) == 9, "Fill deplace : il joue toujours");
        setup (s);
        seq::Pattern a = mark (16, 20);
        a.rows[0][0].offset = -8;                    // A commence en avance
        s.setPatternAt (0, 0, a);
        s.playOnce (0, 2);
        run (s, 0, 14);
        int early = 0;
        for (const auto& h : s.hitsForRow (15, 100.0))
            early += h.note == 20;
        ft::check (early == 1, "la note en avance de A est jouee a la fin du Fill");
        const auto w = drumstyles::make (drumstyles::all()[(size_t) drumstyles::find ("Waltz")], 0, [] (int) { return 36; });
        ft::check (w.length == 12, "valse");
        setup (s, 12);
        s.setPatternAt (0, 2, mark (12, 100));
        run (s, 0, 14);
        s.playOnce (0, 2);
        ft::check (run (s, 15, 23) == seqOf (103, 111) && noteAt (s, 24) == 20, "mesure de 12 pas : pareil");
    }
    ft::section ("5. Scenes et Song");
    {
        seq::Sequencer s;
        setup (s);
        seq::Scene sc;
        sc.used = true;
        sc.pattern[0] = 1;
        s.setScene (3, sc);
        run (s, 0, 7);
        s.playOnce (0, 2);
        s.launchScene (3, true);
        ft::check (run (s, 8, 15) == seqOf (108, 115) && run (s, 16, 17) == seqOf (60, 61) && s.currentScene() == 3, "scene lancee pendant le Fill : elle part apres, pas A");
        setup (s);
        sc.pattern[0] = 2;                           // le Fill dans une scene : pattern normal
        s.setScene (4, sc);
        s.launchScene (4, false);
        ft::check (run (s, 0, 31) == seqOf (100, 115) + " " + seqOf (100, 115), "Fill dans une scene : en boucle");
        setup (s);
        sc.pattern[0] = 0;
        s.setScene (0, sc);
        sc.pattern[0] = 1;
        s.setScene (1, sc);
        s.setSong ({ { 0, 1, 0 }, { 1, 1, 0 } });
        s.setSongMode (true);
        s.songStartFrom (0);
        run (s, 0, 3);
        s.playOnce (0, 2);
        s.playOnce (0, 2);                           // 2 passages demandes : le morceau gagne quand meme
        ft::check (run (s, 4, 15) == seqOf (104, 115) && run (s, 16, 31) == seqOf (60, 75), "Song : le bloc suivant part a l'heure");
    }

    ft::section ("6. L'appli : bouton FILL, Shift, arret, retour");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->showLeftTab (8);
    auto& sq = w->sequencer;
    w->bpmBox->setValue (120);
    w->drumsLoadStyle (drumstyles::find ("Rock"));
    const int a = sq.currentPattern (0), fill = w->drumsVariantSlot ("Rock", 2);
    w->drumsVariantButtons[2]->click();
    ft::check (sq.currentPattern (0) == fill && sq.oncePattern (0) < 0, "a l'arret : le Fill est choisi");
    w->drumsVariantButtons[0]->click();
    w->transport->play();
    ft::wait (200);
    w->drumsVariantButtons[2]->click();
    ft::check (sq.oncePattern (0) == fill && sq.currentPattern (0) == a && w->toastText == "FILL > A", w->toastText);
    ft::check (w->drumsVariantButtons[2]->isChecked(), "FILL allume");
    bool on = false;
    bool offSeen = false;
    for (int i = 0; i < 40 && sq.oncePattern (0) >= 0; ++i)
    {
        (w->drumsVariantButtons[0]->isChecked() ? on : offSeen) = true;
        ft::wait (40);
    }
    ft::check (on && offSeen, "A clignote pendant le Fill");
    ft::wait (700);
    ft::check (sq.oncePattern (0) < 0 && sq.currentPattern (0) == a && w->drumsVariantButtons[0]->isChecked()
               && ! w->drumsVariantButtons[2]->isChecked(), "apres : A allume seul");

    ft::section ("7. Maschine : 7 FILL une fois, Shift + 7 en boucle, 7 pour en sortir");
    ft::press (*w, "macro");
    ft::press (*w, "screen_7");
    ft::check (sq.oncePattern (0) == fill, "7 : une fois");
    ft::press (*w, "screen_6");
    ft::check (w->toastText.contains ("ROCK B") && w->toastText.contains ("NEXT"), w->toastText);
    w->toastUntil = 0;
    ft::screens (*w).save ("drums2b_maschine.png");
    ft::wait (2300);
    ft::check (sq.patternName (0, sq.currentPattern (0)) == "Rock B", "B apres le Fill");
    ft::shift (*w, true);
    ft::press (*w, "screen_7");
    ft::shift (*w, false);
    ft::check (w->toastText.contains ("LOOP"), w->toastText);
    ft::wait (2300);
    ft::check (sq.currentPattern (0) == fill && sq.oncePattern (0) < 0, "Shift + 7 : le Fill tourne");
    ft::press (*w, "screen_7");
    ft::check (w->toastText == "FILL > A" && sq.queuedPattern (0) == a, "7 pendant la boucle : A ensuite");
    ft::wait (2300);
    ft::check (sq.currentPattern (0) == a, "A joue");
    ft::press (*w, "screen_7");
    w->transport->stop();
    ft::wait (80);
    ft::check (sq.oncePattern (0) < 0 && sq.currentPattern (0) == a && ! w->drumsVariantButtons[2]->isChecked(), "STOP pendant le Fill : A");

    ft::section ("8. Autre style pendant le Fill : il finit, puis l'essai part en entier");
    w->transport->play();
    ft::wait (200);
    w->drumsVariant (2);
    w->drumsLoadStyle (drumstyles::find ("Disco"));
    ft::check (sq.oncePattern (0) == fill && sq.hasPattern (0, fill), "le Fill de Rock n'est pas coupe");
    ft::wait (3200);
    ft::check (sq.patternName (0, sq.currentPattern (0)) == "Disco A" && w->drumsVariantSlot ("Rock", 2) < 0 && w->drumsVariantSlot ("Rock", 0) < 0, "Disco joue, Rock retire");
    w->transport->stop();
    ft::wait (50);
})
