// A4b (22/12) : Generate part de la gamme et de la tonique du groupe, Pitch decoche par defaut (avant : Major
// sur C, Pitch coche pour les pads 1-4) ; VARIATION sans Generate valide : pareil. Drums : Fill au rythme du pas
// clique (clic sur le pas 2, « every 2 » : 2, 4, 6...), avant et apres lui.
#include "harness.h"
#include "generate_dialog.h"
#include "music_tables.h"
#include "piano_roll.h"

FT_TEST_MAIN ("a4b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    ft::wait (200);

    int minor = -1;                                  // une gamme mineure fournie
    for (int i = 0; i < (int) music::scales().size() && minor < 0; ++i)
        if (QString (music::scales()[(size_t) i].name).contains ("Minor", Qt::CaseInsensitive))
            minor = i;
    ft::check (minor >= 0, "une gamme mineure existe");
    w->state.group = 0;
    w->state.sound = 1;
    w->keySettings.root = 2;                         // D
    w->keySettings.scale = minor;
    w->saveKeySettings();
    ft::check (w->state.groupKey[0].root == 2 && w->state.groupKey[0].scale == minor, "groupe A : D mineur");

    ft::section ("1. Generate : Pitch decoche, gamme et tonique du groupe (son 1, un pad de batterie avant)");
    {
        GenerateDialog d (w->sequencer, w->state, 0, 1, w.get());
        ft::check (! d.fixedPitch->isChecked(), "Pitch decoche (avant : coche pour les pads 1-4)");
        ft::check (d.scaleValue == minor, "Scale = celle du groupe : " + music::scaleLabel (d.scaleValue));
        const int root = d.root->currentData().toInt();
        ft::check (root % 12 == 2, "Root = D : " + session::noteName (root));
        ft::check (d.scale->isEnabled() && d.root->isEnabled(), "Scale et Root modifiables");
        // les notes tirees sont dans D mineur
        GenerateSettings s = d.read();
        s.density = 100;
        const seq::Pattern p = GenerateDialog::generate (seq::Pattern {}, 0, 1, s, 1234);
        const auto& steps = music::scaleSteps (minor);
        int notes = 0, outside = 0;
        for (const auto& row : p.rows)
            for (int n : PianoRollView::notesOf (row[0]))
            {
                ++notes;
                if (std::find (steps.begin(), steps.end(), ((n - 2) % 12 + 12) % 12) == steps.end())
                    ++outside;
            }
        ft::check (notes > 0 && outside == 0, QString ("%1 notes, toutes dans D mineur (%2 hors gamme)").arg (notes).arg (outside));
        d.reject();
    }
    ft::section ("2. Pitch coche : toujours la note du pad (inchange)");
    {
        GenerateDialog d (w->sequencer, w->state, 0, 1, w.get());
        d.fixedPitch->setChecked (true);
        GenerateSettings s = d.read();
        s.density = 100;
        const seq::Pattern p = GenerateDialog::generate (seq::Pattern {}, 0, 1, s, 99);
        bool all = true;
        for (const auto& row : p.rows)
            if (! row[0].empty())
                all = all && row[0].note == session::defaultNote (1);
        ft::check (all, "la note du pad");
        d.reject();
    }
    ft::section ("3. VARIATION sans Generate valide : gamme et tonique du groupe");
    {
        const GenerateSettings s = GenerateDialog::defaults (5, w->state.groupKey[0]);
        ft::check (! s.fixedPitch && s.scale == minor && s.root % 12 == 2, "defaults : D mineur, Pitch decoche");
        ft::check (GenerateDialog::rootFor (1, 2) == session::defaultNote (1) - session::defaultNote (1) % 12 + 2, "octave de la note du pad");
    }

    ft::section ("4. Drums : Fill au rythme du pas clique");
    auto cellAt = [&] (int step, int pad) { return w->sequencer.pattern (0).rows[(size_t) step][(size_t) (pad - 1)]; };
    w->lengthBox->setValue (16);
    w->drumsSetBar (0);
    w->drumsFill (4, 2, 1);                          // clic sur le pas 2 (index 1), every 2
    int on = 0;
    bool even = true;
    for (int s = 0; s < 16; ++s)
        if (! cellAt (s, 4).empty())
        {
            ++on;
            even = even && s % 2 == 1;
        }
    ft::check (on == 8 && even, "pas 2, 4, 6... 16 (avant : 1, 3, 5...)");
    w->drumsFill (4, 4, 6);                          // clic sur le pas 7, every 4 : 3, 7, 11, 15 (avant lui aussi)
    ft::check (! cellAt (2, 4).empty() && ! cellAt (6, 4).empty() && ! cellAt (10, 4).empty() && ! cellAt (14, 4).empty()
               && cellAt (0, 4).empty() && cellAt (1, 4).empty() && cellAt (4, 4).empty(), "pas 3, 7, 11, 15 seulement");
    w->drumsFill (5, 2);                             // sans pas clique : comme avant (1er pas affiche)
    ft::check (! cellAt (0, 5).empty() && cellAt (1, 5).empty(), "sans pas : a partir du 1er pas");

    return ft::finish ("a4b_test");
})
