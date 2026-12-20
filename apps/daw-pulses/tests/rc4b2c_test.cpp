// RC4b2c (17/12) : mode des pads et accords gardes par groupe ; noms : minuscules, 16 lettres, Names Only
#include "harness.h"
#include <QInputDialog>

namespace
{
using S = session::State;
QString mode (MainWindow& w) { return w.padChords ? "Chords" : w.padKeyboard ? "Keyboard" : "Pad"; }
bool shown (MainWindow& w, const QString& m)
{
    return mode (w) == m && w.padsOnlyButton->isChecked() == (m == "Pad") && w.padModeButton->isChecked() == (m == "Keyboard") && w.chordsModeButton->isChecked() == (m == "Chords");
}
void press (MainWindow& w, int pad, bool down)
{
    w.maschinePad (pad, down ? 100 : 0, down);
    ft::wait (30);
}

void modes()
{
    ft::section ("1. Mode des pads par groupe");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    for (int g = 0; g < 4; ++g)
        ft::giveInstruments (*w, g);
    ft::check (shown (*w, "Pad"), "au depart : Pad");
    w->setPadChords (true);
    w->keySettings.chordMode = 2;                    // A : Chord Set 1
    w->keySettings.chordSet = 1;
    w->saveKeySettings();
    w->selectGroup (1);
    ft::check (shown (*w, "Pad") && w->keySettings.chordMode == 0, "B jamais regle : Pad, accords off");
    w->setPadKeyboard (true);
    w->selectGroup (2);
    w->setPadChords (true);
    w->keySettings.chordMode = 1;                    // C : Harmonizer 3
    w->keySettings.harmony = 3;
    w->saveKeySettings();
    w->selectGroup (0);
    ft::check (shown (*w, "Chords") && w->keySettings.chordMode == 2 && w->keySettings.chordSet == 1, "A : Chords, son Chord Set");
    w->selectGroup (1);
    ft::check (shown (*w, "Keyboard") && w->keySettings.chordMode == 0, "B : Keyboard");
    w->selectGroup (2);
    ft::check (shown (*w, "Chords") && w->keySettings.chordMode == 1 && w->keySettings.harmony == 3, "C : Chords, son Harmonizer");
    w->setPadKeyboard (false);
    w->setPadChords (true);
    ft::check (w->keySettings.chordMode == 1 && w->keySettings.harmony == 3, "C : Pad puis Chords : le meme accord revient");
    ft::press (*w, "group_a");
    ft::check (w->state.group == 0 && shown (*w, "Chords"), "Maschine, bouton GROUP A : Chords");

    // Accord tenu sur A, passage sur B : il s'arrete bien quand on lache le pad
    fake.clear();
    press (*w, 1, true);
    const auto on = fake.hits();
    w->selectGroup (1);
    press (*w, 2, true);
    const int both = (int) fake.hits().size();
    press (*w, 1, false);
    press (*w, 2, false);
    ft::wait (100);
    ft::check (on.size() >= 3 && both == (int) on.size() + 1, QString ("A : accord de %1 notes, B : 1 note").arg (on.size()));
    ft::check (w->keyChords.isEmpty() && w->padKey[1] == 0 && w->padKey[2] == 0, "pads laches apres le changement de groupe : rien ne reste tenu");
    const int offs = fake.count ("/fuzzy/proto/noteoff") + fake.count ("/fuzzy/proto/note_off") + fake.count ("/fuzzy/proto/off");
    std::printf ("   (fins de notes envoyees : %d)\n", offs);

    ft::section ("1b. Projet, copie, annulation");
    Project p;
    p.fromApp (w->sequencer, w->state, 120);
    const auto saved = w->state.groupPads;
    w->state.groupPads.fill ({});
    int bpm = 0;
    p.toApp (w->sequencer, w->state, bpm);
    ft::check (w->state.groupPads == saved && saved[0].mode == 2 && saved[1].mode == 1 && saved[2].mode == 2 && saved[3] == S::GroupPads {}, "enregistre et relu avec le projet");
    w->applyProjectKeys();
    ft::check (shown (*w, "Keyboard"), "a l'ouverture : le mode du groupe choisi");
    ft::check (Project::padsFromJson ({}) == S::GroupPads {}, "ancien projet : Pad mode");
    S::GroupPads odd { 2, 4, 4, 99, 99, 99, 99 };
    w->state.groupPads[3] = odd;
    w->selectGroup (3);
    ft::check (w->keySettings.userBank < music::kUserBanks, "valeurs trop grandes : bornees");
    w->state.groupPads[3] = {};
    w->selectGroup (1);
    w->newProjectKeys();
    ft::check (shown (*w, "Pad") && w->state.groupPads[0] == S::GroupPads {}, "nouveau projet : Pad partout");
}

void names()
{
    ft::section ("2. Noms");
    auto w = ft::makeWindow (true, 1470, 870);
    auto& sq = w->sequencer;
    const char* n[] = { "Dm Bb", "Dm Bb Gm A7", "F#m C/E refrain", "Am7" };
    for (int i = 0; i < 4; ++i)
    {
        sq.setPatternAt (0, i, sq.patternAt (0, 0));
        sq.setPatternName (0, i, n[i]);
        seq::Scene s = sq.scene (i);
        s.used = true;
        s.name = n[i];
        s.pattern[0] = i;
        s.locked = i == 1;
        sq.setScene (i, s);
    }
    w->state.groupLabel[0] = "Bass";
    w->patternsToolBar->show();
    ft::wait (300);
    w->patternBar->refresh (true);
    ft::wait (50);
    int minW = 9999, maxW = 0;
    for (auto* b : w->patternBar->patButtons)
    {
        minW = std::min (minW, b->width());
        maxW = std::max (maxW, b->width());
    }
    ft::check (maxW - minW <= 1, QString ("cases de la meme largeur (%1-%2)").arg (minW).arg (maxW));
    ft::check (w->patternBar->patButtons[0]->text() == "Dm Bb", "barre : " + w->patternBar->patButtons[0]->text());
    ft::check (w->patternBar->patList->itemText (1) == " 2  Dm Bb Gm A7", "liste : « " + w->patternBar->patList->itemText (1) + " »");
    w->groupColRefresh();
    w->grab().save ("rc4b2c_app.png");
    w->patternSelPanel->grab().scaled (w->patternSelPanel->size() * 3, Qt::KeepAspectRatio, Qt::SmoothTransformation).save ("rc4b2c_select.png");
    const auto shots = [&] (const QString& what)
    {
        for (const char* m : { "pattern", "scene" })
        {
            ft::press (*w, m);
            ft::wait (100);
            ft::screens (*w).save (QString ("rc4b2c_%1_%2.png").arg (m, what));
            ft::press (*w, m);
        }
    };
    shots ("numeros");
    PatternBar::namesOnly = true;
    w->patternBar->refresh (true);
    ft::check (w->patternBar->patList->itemText (1) == "Dm Bb Gm A7", "Names Only, liste : « " + w->patternBar->patList->itemText (1) + " »");
    sq.setPatternName (0, 3, "");
    w->patternBar->refresh (true);
    ft::check (w->patternBar->patList->itemText (3).startsWith (" 4"), "Names Only, sans nom : son numero reste");
    shots ("noms");
    PatternBar::namesOnly = false;
    ft::check (PatternBar::nameLines ("Dm Bb Gm A7 x", 13).size() == 1 && PatternBar::nameLines ("Dm Bb Gm refrain", 13) == QStringList { "Dm Bb Gm", "refrain" }
                   && PatternBar::nameLines ("abcdefghijklmnop", 13) == QStringList { "abcdefghijklm", "nop" }, "coupe aux espaces");

    ft::section ("2b. Editeur de la Maschine");
    ft::press (*w, "pattern");
    sq.selectPattern (0, 0, false);
    ft::press (*w, "screen_8");
    w->nameKnob (4, 8 * 4);                          // position 5 : « b » de « Dm Bb »
    w->nameKnob (5, 8);
    ft::check (sq.patternName (0, 0) == "Dm Bc", "la lettre suivante de b est c : " + QString::fromStdString (sq.patternName (0, 0)));
    w->nameKnob (5, -8);
    ft::shift (*w, true);
    w->nameKnob (5, -8);
    ft::check (sq.patternName (0, 0) == "Dm BB", "Shift + a gauche : majuscule");
    w->nameKnob (5, 8);
    ft::shift (*w, false);
    ft::check (sq.patternName (0, 0) == "Dm Bb", "Shift + a droite : minuscule");
    w->nameKnob (4, 8 * 30);
    ft::check (w->namePos == 15, "16 places");
    ft::screens (*w).save ("rc4b2c_editeur.png");
    ft::press (*w, "screen_8");
    ft::press (*w, "screen_7");
    w->nameKnob (4, 16 * 30);
    ft::check (w->namePos == 15, "groupe : 16 places (RC5a ; avant : 8)");
    w->nameKnob (4, -8 * 30);
    w->nameKnob (5, -8 * 2);                         // B -> A -> espace ; encore un : le dernier signe
    w->nameKnob (5, -8);
    ft::check (w->state.groupLabel[0].startsWith ("#"), "groupe : pas de / (nom de fichier) : " + w->state.groupLabel[0]);
    ft::press (*w, "screen_7");

    ft::section ("2c. Nom de groupe");
    QTimer::singleShot (200, [] { if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget())) { d->setTextValue ("Bass/d#m"); d->accept(); } });
    w->renameGroup (0);
    ft::check (w->state.groupLabel[0] == "Bassd#m", "minuscules et # gardes : " + w->state.groupLabel[0]);
    Project p;
    p.fromApp (sq, w->state, 120);
    int bpm = 0;
    p.toApp (sq, w->state, bpm);
    ft::check (w->state.groupLabel[0] == "Bassd#m" && sq.patternName (0, 1) == "Dm Bb Gm A7", "relus du projet tels quels");
}

// RC4b2d : Names Only dans Songs, Scenes et les ecrans ; ARRANGER : encodeurs sous l'ecran droit
void songs()
{
    ft::section ("3. Songs / ARRANGER");
    auto w = ft::makeWindow (true, 1470, 870);
    auto& sq = w->sequencer;
    const char* n[] = { "Dm Bb", "Dm Bb Gm refrain", "", "Am7" };
    for (int i = 0; i < 4; ++i)
    {
        sq.setPatternAt (0, i, sq.patternAt (0, 0));
        sq.setPatternName (0, i, n[i]);
        seq::Scene s = sq.scene (i);
        s.used = true;
        s.name = n[i];
        s.pattern[0] = i;
        sq.setScene (i, s);
    }
    std::vector<seq::SongEntry> song (9);
    for (int i = 0; i < 9; ++i)
        song[(size_t) i].scene = i % 4;
    song[2].bars = 6;
    sq.setSong (song);
    w->showLeftTab (7);
    w->songDock->show();
    w->songDock->raise();
    ft::wait (300);
    w->songSceneListRefresh();
    w->refreshMaschine();
    ft::check (w->arrangerMode, "Songs devant");
    ft::check (w->songSceneList->item (0)->text() == "S1 Dm Bb" && PatternBar::sceneLabel (sq, 2) == "S3", "avec numeros : " + w->songSceneList->item (0)->text());
    ft::screens (*w).save ("rc4b2d_arranger_numeros.png");
    QAction* names = nullptr;
    for (QAction* a : w->findChildren<QAction*>())
        if (a->text().startsWith ("Names Only"))
            names = a;
    if (! names)                                     // le menu View se remplit a l'ouverture
        for (QMenu* m : w->findChildren<QMenu*>())
        {
            emit m->aboutToShow();
            for (QAction* a : m->actions())
                if (a->text().startsWith ("Names Only"))
                    names = a;
            if (names)
                break;
        }
    if (! ft::check (names != nullptr, "menu View > Names Only"))
        return;
    names->trigger();
    ft::wait (100);
    ft::check (PatternBar::namesOnly && w->songSceneList->item (0)->text() == "Dm Bb" && w->songSceneList->item (2)->text() == "S3",
               "Names Only, liste de Songs : « " + w->songSceneList->item (0)->text() + " », sans nom : S3");
    w->grab().save ("rc4b2d_songs.png");
    ft::screens (*w).save ("rc4b2d_arranger_noms.png");

    const auto knob = [&] (int k, int steps) { w->soundKnob (k, steps * 8); ft::wait (10); };
    w->songView->selectOnly (0);
    const int vol = w->state.soundVolume[(size_t) w->state.index (0, w->state.sound)];
    knob (6, 2);
    ft::check (w->songView->selected == 2, "encodeur 6 : bloc choisi");
    knob (7, 1);
    ft::check (sq.song()[2].scene == 3, "encodeur 7 : sa scene");
    knob (8, 3);
    ft::check (sq.song()[2].repeats == 4 && sq.song()[2].bars == 0, "encodeur 8 : repetitions");
    knob (5, 1);
    ft::check (sq.song()[2].bars == 5, QString ("encodeur 5 : longueur en mesures (%1)").arg (sq.song()[2].bars));
    const auto before = sq.song();
    knob (2, 1);
    knob (1, -4);                                    // A1b : 25 crans par unite (32 crans)
    ft::check (sq.song().size() == before.size() && sq.song()[2].scene == 3 && w->songView->selected == 2
                   && w->state.soundVolume[(size_t) w->state.index (0, w->state.sound)] != vol, "encodeurs 1-2 : le son choisi, plus le morceau");

    sq.setCurrentScene (1);
    ft::press (*w, "scene");
    ft::wait (100);
    ft::screens (*w).save ("rc4b2d_scene_noms.png");
    ft::press (*w, "scene");
    names->trigger();
    ft::check (! PatternBar::namesOnly, "decoche : les numeros reviennent");
}
}

FT_TEST_MAIN ("rc4b2c_test", { modes(); names(); songs(); })
