// V6y4 (13/12) : chaque groupe retrouve son dernier son choisi (jamais choisi : 1er pad qui porte un
// son) ; nouveau projet : tonalite actuelle pour chaque groupe, sans lien ; nom des copies de patterns
// « NOM #2 », « #3 »... (sans nom : « P1 #2 ») au Paste et au Duplicate.
#include "harness.h"

FT_TEST_MAIN ("v6y4_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;

    ft::section ("Son choisi par groupe");
    w->selectGroup (0);
    w->selectSound (5);                              // A : son 5
    for (int k = 1; k <= 16; ++k)                    // A2 (banque 2) : un seul son, pad 3
        st.synth[(size_t) st.index (8, k)] = 0;
    st.samples[(size_t) st.index (8, 3)] = "/tmp/kick.wav";
    w->refreshInstruments();
    w->selectGroup (1);
    ft::check (st.sound == 1, QString ("B jamais choisi : 1er pad qui porte un son (%1)").arg (st.sound.load()));
    w->selectSound (2);
    w->selectGroup (8);
    ft::check (st.sound == 3, QString ("A2 : pad 3, le seul qui porte un son (%1)").arg (st.sound.load()));
    w->selectGroup (0);
    ft::check (st.sound == 5, QString ("retour sur A : son 5 (avant : celui du groupe d'avant) (%1)").arg (st.sound.load()));
    w->selectGroup (1);
    ft::check (st.sound == 2, "retour sur B : son 2");
    w->selectGroup (1);
    ft::check (st.sound == 2, "meme groupe : rien ne change");

    ft::section ("Nouveau projet : groupes non lies");
    st.keyLinked.fill (true);
    w->project.markSaved();
    w->project.fromApp (w->sequencer, st, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    ft::wait (100);
    bool none = true;
    for (bool b : st.keyLinked)
        none &= ! b;
    ft::check (none, "aucun groupe lie (avant : tous)");
    ft::check (w->keyLinkButton->text() == "Groups: " + session::groupName (st.group), "bouton : " + w->keyLinkButton->text());
    bool same = true;
    for (int g = 0; g < session::kGroups; ++g)
        same &= st.groupKey[(size_t) g].root == st.groupKey[(size_t) st.group].root
             && st.groupKey[(size_t) g].scale == st.groupKey[(size_t) st.group].scale;
    ft::check (same, "chaque groupe a la tonalite actuelle");
    ft::check (w->groupSound[0] == 0 && w->groupSound[1] == 0, "memoire des sons effacee");

    ft::section ("Copies de patterns : « #2 », « #3 »");
    auto& sq = w->sequencer;
    const int g = st.group;
    seq::Pattern p;
    p.length = 16;
    sq.setPatternAt (g, 0, p);
    sq.setPatternName (g, 0, "INTRO");
    w->patternBar->copyPattern (g, 0);
    w->patternBar->pastePattern (g, 1);
    ft::check (sq.patternName (g, 1) == "INTRO #2", "Paste : INTRO #2 (" + QString::fromStdString (sq.patternName (g, 1)) + ")");
    w->patternBar->pastePattern (g, 2);
    ft::check (sq.patternName (g, 2) == "INTRO #3", "Paste encore : INTRO #3");
    w->patternBar->copyPattern (g, 2);               // copier « INTRO #3 » : le premier libre
    w->patternBar->pastePattern (g, 3);
    ft::check (sq.patternName (g, 3) == "INTRO #4", "copie de INTRO #3 : INTRO #4");
    w->patternBar->pastePattern (g, 3);              // coller sur lui-meme : sa case ne compte pas
    ft::check (sq.patternName (g, 3) == "INTRO #4", "coller sur la meme case : INTRO #4");
    sq.setPatternAt (g, 5, p);
    sq.setPatternName (g, 5, "");
    w->patternBar->copyPattern (g, 5);
    w->patternBar->pastePattern (g, 6);
    ft::check (sq.patternName (g, 6) == "P6 #2", "sans nom : P6 #2 (" + QString::fromStdString (sq.patternName (g, 6)) + ")");
    sq.setPatternName (g, 7, "VERSE12");
    sq.setPatternAt (g, 7, p);
    w->patternBar->copyPattern (g, 7);
    w->patternBar->pastePattern (g, 8);
    ft::check (sq.patternName (g, 8) == "VERSE12 #2", "VERSE12 #2 (" + QString::fromStdString (sq.patternName (g, 8)) + ")");
    sq.setPatternName (g, 9, "Dm Bb Gm refrain");
    sq.setPatternAt (g, 9, p);
    w->patternBar->copyPattern (g, 9);
    w->patternBar->pastePattern (g, 10);             // RC4b2c : 16 lettres au plus (avant : 8)
    ft::check (sq.patternName (g, 10) == "Dm Bb Gm refra#2", "16 lettres au plus (" + QString::fromStdString (sq.patternName (g, 10)) + ")");
    return ft::finish ("v6y4_test");
})
