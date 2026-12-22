// Drums 2d (22/12) : signature par pattern (grille, Maschine, metronome, projet, styles).
#include "harness.h"
#include "drum_styles.h"
#include "drums_view.h"

#include <QComboBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
std::vector<int> rowsOf (const seq::Pattern& p, int track = 0)
{
    std::vector<int> v;
    for (int r = 0; r < seq::kMaxRows; ++r)
        if (! p.rows[(size_t) r][(size_t) track].empty())
            v.push_back (r);
    return v;
}
void choose (MainWindow& w, int meter)
{
    w.drumsMeterBox->setCurrentIndex (meter);
    emit w.drumsMeterBox->activated (meter);
    ft::wait (20);
}
void mpad (MainWindow& w, int p)
{
    w.maschinePad (p, 100, true);
    w.maschinePad (p, 0, false);
    ft::wait (30);
}
}

FT_TEST_MAIN ("drums2d_test", {
    ft::section ("1. Table des signatures ; mesures recalees (2a)");
    {
        bool ok = true;
        for (size_t m = 0; m < seq::kMeters.size(); ++m)
        {
            int sum = 0;
            for (int n : seq::kMeters[m].beats)
                sum += n;
            const QStringList parts = QString (seq::kMeters[m].name).split ('/');
            ok = ok && sum == seq::kMeters[m].steps && sum == parts[0].toInt() * 16 / parts[1].toInt() && seq::meterNamed (seq::kMeters[m].name) == (int) m;
        }
        ft::check (ok && seq::meterNamed ("") == seq::kMeter44 && seq::meterNamed ("11/16") == seq::kMeter44, "pas = numerateur x 16 / denominateur ; inconnue : 4/4");
        seq::Pattern p;
        p.length = 32;
        for (int r : { 0, 4, 8, 12, 16, 20, 28 })
            p.rows[(size_t) r][0].note = 40;
        const auto t = seq::Sequencer::withMeter (p, seq::kMeter34);
        ft::check (t.length == 24 && rowsOf (t) == std::vector<int> ({ 0, 4, 8, 12, 16 }), "4/4 > 3/4 : 2 mesures, le temps 1 garde, le 4e temps parti");
        const auto five = seq::Sequencer::withMeter (p, seq::kMeter54);
        ft::check (five.length == 40 && rowsOf (five) == std::vector<int> ({ 0, 4, 8, 12, 20, 24, 32 }), "4/4 > 5/4 : un temps vide a la fin de chaque mesure");
        p.length = 256;
        ft::check (seq::Sequencer::withMeter (p, seq::kMeter128).length == 240, "16 mesures > 12/8 : 10 au plus (256 pas)");
    }

    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->showLeftTab (8);
    ft::wait (50);
    auto& sq = w->sequencer;
    DrumsView* v = w->drumsView;

    ft::section ("2. Onglet Drums : liste, grille, Undo, signatures essayees de suite");
    w->lengthBox->setValue (32);
    for (int s : { 0, 12, 16, 28 })
        w->drumsToggle (1, s, false);
    const seq::Pattern mine = sq.pattern (0);
    ft::check (w->drumsMeterBox->currentText() == "4/4" && v->shownSteps() == 16 && v->bars() == 2, "4/4 au depart");
    choose (*w, seq::kMeter34);
    ft::check (sq.patternMeter (0) == seq::kMeter34 && sq.patternLength (0) == 24 && w->drumsLength->value() == 24 && w->lengthBox->value() == 24, "3/4 : Length 24, partout");
    ft::check (v->shownSteps() == 12 && v->bars() == 2 && w->drumsBarButtons[1]->isVisible() && ! w->drumsBarButtons[2]->isVisible(), "12 colonnes, 2 mesures");
    w->drumsSetBar (1);
    ft::check (v->firstStep() == 12, "mesure 2 : pas 13");
    const double gap34 = v->cellRect (1, 16).left() - v->cellRect (1, 15).right();
    const double tight34 = v->cellRect (1, 15).left() - v->cellRect (1, 14).right();
    ft::check (gap34 > tight34 + 4, "un espace avant chaque temps");
    w->grab().save ("drums2d_34.png");
    choose (*w, 0);
    choose (*w, seq::kMeter78);
    ft::check (rowsOf (sq.pattern (0)) == std::vector<int> ({ 0, 12, 14, 26 }), "3/4, 2/4 puis 7/8 : depuis les notes d'origine");
    const double g8 = v->cellRect (1, v->firstStep() + 8).left() - v->cellRect (1, v->firstStep() + 7).right();
    const double g12 = v->cellRect (1, v->firstStep() + 12).left() - v->cellRect (1, v->firstStep() + 11).right();
    ft::check (g8 > g12 + 4, "7/8 : temps 4 + 4 + 6");
    choose (*w, seq::kMeter44);
    ft::check (sq.pattern (0) == mine, "retour a 4/4 : rien de perdu");
    choose (*w, seq::kMeter34);
    w->undo (false);
    ft::wait (20);
    ft::check (sq.pattern (0) == mine && w->drumsMeterBox->currentText() == "4/4", QString ("un seul Undo pour toute la suite (%1, %2)").arg (sq.pattern (0) == mine).arg (w->drumsMeterBox->currentText()));
    choose (*w, seq::kMeter34);
    w->drumsToggle (1, 1, false);                    // modifie : on repart de la
    choose (*w, seq::kMeter44);
    ft::check (rowsOf (sq.pattern (0)) == std::vector<int> ({ 0, 1, 16 }), "pattern modifie entre deux : ses notes actuelles");
    w->drumsEditButton->setChecked (false);
    choose (*w, seq::kMeter34);
    ft::check (sq.patternMeter (0) == seq::kMeter44 && w->drumsMeterBox->currentText() == "4/4", "cadenas ferme : refuse");
    w->drumsEditButton->setChecked (true);
    w->drumsAll->setChecked (true);
    choose (*w, seq::kMeter128);
    ft::check (v->shownSteps() == 48, "All : 2 mesures de 12/8 = 48 pas");
    w->grab().save ("drums2d_128.png");
    w->drumsAll->setChecked (false);
    choose (*w, 0);
    w->lengthBox->setValue (256);
    w->drumsSetBar (20);
    ft::check (v->bars() == 32 && w->drumsBarButtons[20]->isVisible() && ! w->drumsBarButtons[3]->isVisible() && w->drumsBarButtons[31]->isVisible(), "2/4 : 32 mesures, 16 boutons a la fois");

    ft::section ("3. Un pattern nouveau et une copie gardent la signature ; projet, groupe exporte");
    choose (*w, seq::kMeter78);
    w->lengthBox->setValue (28);
    sq.selectPattern (0, 1, false);
    ft::check (sq.patternMeter (0) == seq::kMeter78 && sq.patternLength (0) == 28, "nouveau pattern : 7/8, 28 pas");
    sq.selectPattern (0, 0, false);
    {
        QTemporaryDir dir;
        Project saved;
        saved.name = "SIGN";
        QString error;
        saved.fromApp (sq, w->state, 120);
        ft::check (saved.save (dir.path(), error), "enregistre " + error);
        w->exportGroupTo (dir.path() + "/g.fzgroup", false);
        const seq::Pattern was = sq.pattern (0);
        ft::check (w->openProjectFile (saved.file, true) && sq.patternAt (0, 0) == was && sq.patternAt (0, 1).meter == seq::kMeter78, "rouvert : 7/8");
        QFile f (dir.path() + "/g.fzgroup");
        f.open (QIODevice::ReadOnly);
        const QJsonObject doc = QJsonDocument::fromJson (f.readAll()).object();
        ft::check (doc["patterns"].toArray().at (0).toObject()["signature"].toString() == "7/8", "Export Group : signature");
        w->state.group = 6;
        w->importGroupFrom (dir.path() + "/g.fzgroup", doc);
        ft::check (sq.patternAt (6, 0).meter == seq::kMeter78, "Import Group");
        sq.setPattern (6, {});
        saved.fromApp (sq, w->state, 120);
        ft::check (saved.text().count ("signature") == 3, QString ("4/4 : rien d'ecrit (%1 signatures)").arg (saved.text().count ("signature")));
    }

    ft::section ("4. Maschine : encodeur 2, pads, < > pour une mesure de plus de 16 pas");
    w->state.group = 1;
    ft::giveInstruments (*w, 1);
    w->refreshAll();
    ft::press (*w, "macro");
    v->selectedPad = 1;
    const int turn = w->keyStepCounts();
    const int pan = w->state.soundPan[(size_t) session::State::index (1, w->state.sound)];
    w->soundKnob (2, -turn);
    ft::check (sq.patternMeter (1) == seq::kMeter34 && w->toastText == "SIGNATURE 3/4", w->toastText);
    ft::check (w->state.soundPan[(size_t) session::State::index (1, w->state.sound)] == pan, "le pan ne bouge pas");
    mpad (*w, 5);                                    // pad 5 = pas 9 ; pad 1 = pas 13 : hors de la mesure
    mpad (*w, 1);
    ft::check (rowsOf (sq.pattern (1)) == std::vector<int> ({ 8 }) && w->toastText.contains ("12 steps"), w->toastText);
    w->soundKnob (2, 2 * turn);
    ft::check (sq.patternMeter (1) == seq::kMeter54 && v->barSteps() == 20, "2 pas : 5/4");
    ft::press (*w, "nav_next");
    ft::check (w->drumsPageNow() == 1 && v->currentBar() == 0 && w->toastText.contains ("17-20"), w->toastText);
    mpad (*w, 13);
    ft::check (rowsOf (sq.pattern (1)).back() == 16, "pad 13 : pas 17");
    w->toastUntil = 0;
    ft::screens (*w).save ("drums2d_maschine_54.png");
    w->lengthBox->setValue (40);
    ft::press (*w, "nav_next");
    ft::check (v->currentBar() == 1 && w->drumsPageNow() == 0, "> : mesure 2, pas 1-16");
    ft::press (*w, "nav_prev");
    ft::check (v->currentBar() == 0 && w->drumsPageNow() == 1, "< : la fin de la mesure 1");
    w->drumsFollow (25);
    ft::check (v->currentBar() == 1 && w->drumsPageNow() == 0, "FOLLOW : ligne 26 : mesure 2");
    w->drumsFollow (37);
    ft::check (w->drumsPageNow() == 1, "FOLLOW : la fin de la mesure 2");
    choose (*w, seq::kMeter78);
    w->toastUntil = 0;
    ft::screens (*w).save ("drums2d_maschine_78.png");
    ft::press (*w, "macro");

    ft::section ("5. Metronome (1a) : 7/8 : 3 temps, accent sur 7 ; 4/4 : comme avant");
    const auto clicks = [&] (int g, int ms)
    {
        w->state.group = g;
        w->transport->stop();
        fake.clear();
        w->transport->play();
        ft::wait (ms);
        w->transport->stop();
        ft::wait (40);
        QString s;
        for (const auto& m : fake.hits (1))
            if (m.arg (3) == -1)                     // le Click du moteur : groupe -1, note 96 (accent) ou 84
                s += m.arg (2) == 96 ? "X" : "x";
        return s;
    };
    w->bpmBox->setValue (200);
    w->transport->setMetronome (true);
    sq.selectPattern (1, 0, false);
    const QString seven = clicks (1, 2300);
    ft::check (seven.startsWith ("XxxXxx"), "7/8 : " + seven);
    const QString four = clicks (3, 2300);
    ft::check (four.startsWith ("XxxxXx"), "4/4 : " + four);

    ft::section ("6. Styles : signature chargee, FILL cale");
    w->transport->setMetronome (false);
    w->state.group = 2;
    ft::giveInstruments (*w, 2);
    for (const char* n : { "Waltz", "Slow Blues", "Ballad", "Jazz 5/4", "Balkan" })
        w->drumsLoadStyle (drumstyles::find (n));
    ft::check (sq.patternName (2, sq.currentPattern (2)) == "Balkan A" && sq.patternMeter (2) == seq::kMeter78 && sq.patternLength (2) == 14, "Balkan : 7/8, 14 pas");
    w->showLeftTab (8);
    ft::check (w->drumsMeterBox->currentText() == "7/8" && v->bars() == 1, "la grille suit le style");
    const int a = sq.currentPattern (2);
    for (int r = 0; r < 5; ++r)
        sq.hitsForRow (r, 100);
    sq.playOnce (2, w->drumsVariantSlot ("Balkan", 2));
    for (int r = 5; r < 14; ++r)
        sq.hitsForRow (r, 100);
    ft::check (sq.oncePattern (2) < 0 && sq.currentPattern (2) == a && sq.localRow (2, 14) == 0, "FILL finit avec la mesure de 14 pas");
    const auto five = drumstyles::make (drumstyles::all()[(size_t) drumstyles::find ("Jazz 5/4")], 0, [] (int) { return 36; });
    ft::check (five.length == 20 && ! five.rows[7][10].empty() && five.rows[7][10].offset == -8, "Jazz 5/4 : 20 pas, ternaire");
})
