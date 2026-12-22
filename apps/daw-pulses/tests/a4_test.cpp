// A4 (21/12) : KEYBOARD / CHORDS : tonalite et accords sur l'ecran droit de la Maschine, encodeurs 5-8 (5 Root,
// 6 Scale, Shift : categorie, 7 type d'accords, 8 choix), un pas tous les ~50 crans ; avant Multi Audio et la vue
// Song. Correction : Shift + encodeurs 5 / 6 (hors de ces modes) sautaient d'un pas par cran brut.
#include "harness.h"
#include "music_tables.h"
#include <QDockWidget>

FT_TEST_MAIN ("a4_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    ft::wait (200);
    const size_t i1 = (size_t) session::State::index (0, 1);
    w->state.sound = 1;
    w->keySettings.root = 0;
    w->keySettings.scale = 0;
    w->keySettings.chordMode = 0;

    ft::section ("1. Correction : Shift + encodeur 6 (tonique), hors KEYBOARD / CHORDS : un pas tous les 50 crans");
    w->multiDock->close();
    ft::wait (50);
    w->knobAcc.fill (0);
    ft::shift (*w, true);
    w->soundKnob (6, 5);
    ft::check (w->keySettings.root == 0, QString ("5 crans : rien (avant : +5 demi-tons) (%1)").arg (w->keySettings.root));
    w->soundKnob (6, 45);
    ft::check (w->keySettings.root == 1, "50 crans : C#");
    w->soundKnob (5, 50);
    ft::check (w->keySettings.scale == 1, "Shift + encodeur 5 : gamme suivante");
    ft::shift (*w, false);
    ft::check (w->state.groupKey[0].root == 1, "garde pour le groupe");
    w->keySettings.root = 0;
    w->keySettings.scale = 0;
    w->saveKeySettings();

    ft::section ("2. KEYBOARD : l'ecran droit montre la tonalite ; les encodeurs 5-8 la reglent, meme avec Multi Audio");
    w->multiDock->show();
    w->multiDock->raise();
    ft::wait (100);
    ft::press (*w, "keyboard");
    ft::check (w->keysPageOn(), "page de tonalite en KEYBOARD");
    w->knobAcc.fill (0);
    w->soundKnob (5, 49);
    ft::check (w->keySettings.root == 0, "encodeur 5 : 49 crans, rien");
    w->soundKnob (5, 1);
    ft::check (w->keySettings.root == 1 && w->keysLast == 4, "encodeur 5 : 50 crans = Root C# (sans Shift)");
    w->soundKnob (6, 50);
    ft::check (w->keySettings.scale == 1, QString ("encodeur 6 : gamme suivante (%1)").arg (music::scaleLabel (w->keySettings.scale)));
    {
        const QString bank0 = music::scales()[1].bank;
        ft::shift (*w, true);
        w->soundKnob (6, 50);
        ft::shift (*w, false);
        const int sc = w->keySettings.scale;
        ft::check (sc > 1 && QString (music::scales()[(size_t) sc].bank) != bank0 && QString (music::scales()[(size_t) sc - 1].bank) != music::scales()[(size_t) sc].bank,
                   "Shift + encodeur 6 : 1re gamme de la categorie suivante : " + music::scaleLabel (sc));
    }
    w->soundKnob (7, 50);
    ft::check (w->keySettings.chordMode == 1, "encodeur 7 : Off -> Harmonizer");
    const int h = w->keySettings.harmony;
    w->soundKnob (8, 50);
    ft::check (w->keySettings.harmony == h + 1, "encodeur 8 : harmonie suivante");
    w->soundKnob (7, 50);
    w->soundKnob (8, 100);
    ft::check (w->keySettings.chordMode == 2 && w->keySettings.chordSet == 2, "Chord Set, set 3");
    ft::check (w->state.groupKey[0].root == 1, "tonique gardee pour le groupe");
    {
        const QImage img = ft::screens (*w);
        img.save ("a4_keyboard.png");
        const QColor head = img.pixelColor (490, 10);
        ft::check (head != QColor (0, 0, 0), "ecran droit : bandeau de la page");
    }
    w->state.soundVolume[i1] = 60;
    w->soundKnob (1, 25 * 3);
    ft::check (w->state.soundVolume[i1] == 63, "encodeurs 1-4 : toujours le son (Volume +3)");

    ft::section ("3. CHORDS : meme page, pas de type Off (c'est le bouton CHORDS)");
    ft::press (*w, "chords");
    ft::check (w->padChords && w->keysPageOn(), "page en CHORDS");
    const std::vector<int> types = w->chordTypes();
    ft::check (std::find (types.begin(), types.end(), 0) == types.end(), "pas de Off dans la liste");
    w->keySettings.chordMode = 1;
    w->soundKnob (7, -500);
    ft::check (w->keySettings.chordMode == 1, "encodeur 7 tout en bas : Harmonizer (pas Off)");
    ft::screens (*w).save ("a4_chords.png");

    ft::section ("4. Hors KEYBOARD / CHORDS : les encodeurs 5-8 comme avant (Multi Audio)");
    ft::press (*w, "chords");
    ft::press (*w, "keyboard");
    ft::wait (50);
    if (w->padKeyboard)
        ft::press (*w, "keyboard");
    ft::check (! w->keysPageOn(), "plus de page de tonalite");
    const int root = w->keySettings.root;
    w->soundKnob (5, 200);
    ft::check (w->keySettings.root == root, "encodeur 5 : la tonique ne bouge plus (Multi Audio a l'ecran)");

    return ft::finish ("a4_test");
})
