// Drums 2a (22/12) : 22 styles A / B / Fill, onglet Drums et Maschine (5 A, 6 B, 7 FILL, 8 STYLE).
#include "harness.h"
#include "drum_styles.h"
#include "drums_view.h"

#include <QComboBox>
#include <cstring>
#include <set>

namespace
{
int slotOf (MainWindow& w, int g, const std::string& name)
{
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (w.sequencer.hasPattern (g, i) && w.sequencer.patternName (g, i) == name)
            return i;
    return -1;
}
int count (MainWindow& w, int g)
{
    int n = 0;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        n += w.sequencer.hasPattern (g, i);
    return n;
}
void pick (MainWindow& w, int style)
{
    w.drumsStyle->setCurrentIndex (style + 1);
    emit w.drumsStyle->activated (style + 1);
    ft::wait (20);
}
std::string dump (const seq::Pattern& p)
{
    std::string s = std::to_string (p.length) + ":";
    for (int r = 0; r < p.length; ++r)
        for (int t = 0; t < 16; ++t)
            if (const auto& c = p.rows[(size_t) r][(size_t) t]; ! c.empty())
                s += std::to_string (r) + "," + std::to_string (t) + "," + std::to_string (c.velocity) + "," + std::to_string (c.offset) + ";";
    return s;
}
}

FT_TEST_MAIN ("drums2a_test", {
    const auto& styles = drumstyles::all();
    const auto id = [] (const char* n) { return drumstyles::find (n); };

    ft::section ("1. La bibliotheque");
    {
        ft::check (styles.size() == 26, QString ("26 styles (%1)").arg (styles.size()));
        std::set<std::string> seen;
        std::set<std::string> names;
        QStringList bad;
        for (const auto& s : styles)
        {
            names.insert (s.name);
            for (int v = 0; v < 3; ++v)
            {
                const auto p = drumstyles::make (s, v, [] (int pad) { return 35 + pad; });
                const QString who = QString::fromStdString (drumstyles::patternName (s.name, v));
                const bool two = v < 2 && (std::string (s.name) == "Bossa" || std::string (s.name) == "Samba" || std::string (s.name) == "Afrobeat");
                const int want = seq::kMeters[(size_t) s.meter].steps * (two ? 2 : 1);   // Drums 2d
                if (p.length != want) bad << who + ": longueur";
                if (who.size() > 16) bad << who + ": nom";
                std::set<int> padsSeen;
                for (const auto& l : s.parts[(size_t) v])
                {
                    int n = 0;
                    for (const char* c = l.steps; *c; ++c)
                    {
                        n += *c != ' ';
                        if (! strchr (" .Xxmo", *c)) bad << who + ": signe";
                    }
                    if (n != (s.triplet ? want / 4 * 3 : want)) bad << who + QString (": pad %1, %2 cases").arg (l.pad).arg (n);
                    if (l.pad < 1 || l.pad > 14) bad << who + ": pad";
                    if (! padsSeen.insert (l.pad).second) bad << who + ": pad double";
                }
                if (! padsSeen.count (1)) bad << who + ": pas de Kick";
                for (int r = 0; r < p.length; ++r)
                    for (const auto& c : p.rows[(size_t) r])
                        if (! c.empty() && (c.offset < -12 || c.offset > 11)) bad << who + ": decalage";
                if (! seen.insert (dump (p)).second) bad << who + ": deja vu";
            }
        }
        ft::check (names.size() == 26 && bad.isEmpty(), "longueurs, noms, pads 1-14, 78 rythmes differents " + bad.join (" | "));
        const auto blues = drumstyles::make (styles[(size_t) id ("Blues")], 0, [] (int) { return 36; });
        ft::check (blues.rows[3][2].offset == -8 && ! blues.rows[3][2].empty() && blues.rows[0][2].offset == 0, "Blues : 3e croche ternaire (ligne 3, -8/24)");
        const auto funk = drumstyles::make (styles[(size_t) id ("Funk")], 0, [] (int) { return 36; });
        ft::check (funk.rows[1][2].offset == 3 && funk.rows[2][2].offset == 0, "Funk : doubles croches paires en retard (S2a)");
        std::string base;
        int v = -1;
        ft::check (drumstyles::split ("Live FILL", base, v) && base == "Live" && v == 2 && ! drumstyles::split ("Data", base, v)
                   && ! drumstyles::split (" A", base, v), "noms : « Live FILL » oui, « Data » et « A » seul non");
    }

    QStringList order;
    for (const auto& s : styles)
        order << s.name;
    QStringList sorted = order;
    sorted.sort();
    ft::check (order == sorted, "ordre alphabetique : " + order.join (", "));

    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->showLeftTab (8);
    ft::wait (50);
    auto& sq = w->sequencer;

    ft::section ("2. Charger un style a l'arret (5a, S1a) ; Undo en un seul coup");
    w->drumsToggle (1, 0, false);                    // le pattern 1 a une note a lui
    const std::string mine = dump (sq.pattern (0));
    const int bpm = w->bpmBox->value();
    pick (*w, id ("Funk"));
    ft::check (slotOf (*w, 0, "Funk A") == 1 && slotOf (*w, 0, "Funk B") == 2 && slotOf (*w, 0, "Funk Fill") == 3, "3 patterns dans les cases libres 2, 3, 4");
    ft::check (sq.currentPattern (0) == 1 && dump (sq.patternAt (0, 0)) == mine, "Funk A choisi ; le pattern 1 ne change pas");
    ft::check (w->bpmBox->value() == bpm && w->drumsBpmHint->text().contains ("104"), "tempo du projet inchange, conseille affiche");
    ft::check (sq.pattern (0).rows[0][0].note == w->state.padNote (0, 1), "la note du pad du groupe");
    ft::check (w->drumsVariantButtons[0]->isChecked() && w->drumsStyle->currentText() == "Funk", "A allume, liste sur Funk");
    w->grab().save ("drums2a_tab.png");
    w->undo (false);
    ft::wait (20);
    ft::check (count (*w, 0) == 1 && sq.currentPattern (0) == 0 && dump (sq.patternAt (0, 0)) == mine, "un seul Undo : les 3 patterns partent");
    w->undo (true);
    ft::wait (20);
    ft::check (slotOf (*w, 0, "Funk A") == 1 && count (*w, 0) == 4, "Redo : ils reviennent");

    ft::section ("3. A / B / FILL ; un 2e appui n'eteint pas ; noms a soi");
    w->drumsVariantButtons[1]->click();
    ft::check (sq.patternName (0, sq.currentPattern (0)) == "Funk B", "B");
    w->drumsVariantButtons[1]->click();
    ft::check (sq.patternName (0, sq.currentPattern (0)) == "Funk B" && ! sq.groupOff (0), "B encore : il joue toujours");
    ft::check (w->drumsVariantButtons[1]->isChecked() && ! w->drumsVariantButtons[0]->isChecked(), "le bouton B reste allume");
    sq.setPatternAt (0, 10, sq.patternAt (0, 0));
    sq.setPatternName (0, 10, "Live A");
    sq.setPatternAt (0, 11, sq.patternAt (0, 0));
    sq.setPatternName (0, 11, "Live fill");
    w->drumsChoose (10);
    ft::check (w->drumsVariantButtons[2]->isEnabled() && ! w->drumsVariantButtons[1]->isEnabled(), "Live A : FILL existe, pas B");
    w->drumsVariantButtons[2]->click();
    ft::check (sq.currentPattern (0) == 11, "FILL trouve « Live fill »");
    sq.selectPattern (0, 1, false);
    sq.removePattern (0, 10);
    sq.removePattern (0, 11);

    ft::section ("4. Essais de suite (1a) : l'essai non modifie part ; modifie, en scene ou renomme : garde");
    w->state.group = 1;
    w->refreshAll();
    ft::giveInstruments (*w, 1);
    pick (*w, id ("Rock"));
    pick (*w, id ("House"));
    ft::check (slotOf (*w, 1, "Rock A") < 0 && slotOf (*w, 1, "Rock Fill") < 0 && count (*w, 1) == 4, "Rock retire, House la");
    w->undo (false);
    ft::wait (20);
    ft::check (slotOf (*w, 1, "Rock A") >= 0 && slotOf (*w, 1, "House A") < 0, "Undo : Rock revient, House part");
    w->undo (true);
    for (int i = 0; i < 22; ++i)
        pick (*w, i);
    ft::check (count (*w, 1) == 4, QString ("les 22 a la suite : 4 patterns (%1)").arg (count (*w, 1)));
    pick (*w, id ("Rock"));
    w->drumsToggle (12, 5, false);                   // Rock A modifie
    pick (*w, id ("Pop"));
    ft::check (slotOf (*w, 1, "Rock A") >= 0 && slotOf (*w, 1, "Rock B") >= 0, "Rock modifie : garde");
    seq::Scene sc;
    sc.used = true;
    sc.pattern[1] = slotOf (*w, 1, "Pop B");
    sq.setScene (0, sc);
    pick (*w, id ("Dub"));
    ft::check (slotOf (*w, 1, "Pop A") >= 0 && slotOf (*w, 1, "Pop B") >= 0, "Pop dans une scene : garde");
    sq.setPatternName (1, slotOf (*w, 1, "Dub Fill"), "Mon break");
    const int before = count (*w, 1);
    pick (*w, id ("Rock"));
    ft::check (count (*w, 1) == before && sq.patternName (1, sq.currentPattern (1)) == "Rock A"
               && ! sq.pattern (1).rows[5][11].empty(), "Rock deja la : son A (avec la modification), pas de double");
    ft::check (slotOf (*w, 1, "Dub A") >= 0 && slotOf (*w, 1, "Mon break") >= 0, "Dub renomme : garde");

    ft::section ("5. En lecture : le nouveau part a la fin du pattern, l'essai d'avant est retire apres");
    w->state.group = 2;
    ft::giveInstruments (*w, 2);
    w->refreshAll();
    pick (*w, id ("Techno"));
    w->bpmBox->setValue (240);
    w->transport->play();
    ft::wait (150);
    const int techno = sq.currentPattern (2);
    pick (*w, id ("Disco"));
    ft::check (sq.currentPattern (2) == techno && sq.queuedPattern (2) == slotOf (*w, 2, "Disco A"), "Techno joue encore, Disco A attend");
    ft::check (! sq.patternAt (2, techno).rows[0][0].empty(), "Techno A n'est pas vide pendant ce temps");
    ft::check (w->drumsVariantButtons[0]->isChecked() && w->drumsStyle->currentText() == "Disco", "la liste montre Disco");
    ft::wait (1500);
    ft::check (sq.patternName (2, sq.currentPattern (2)) == "Disco A" && slotOf (*w, 2, "Techno A") < 0, "Disco joue, Techno A retire");
    ft::check (count (*w, 2) == 4, QString ("4 patterns (%1)").arg (count (*w, 2)));
    pick (*w, id ("Jazz"));                          // 2 choix avant la fin du pattern
    pick (*w, id ("Metal"));
    ft::wait (1500);
    ft::check (sq.patternName (2, sq.currentPattern (2)) == "Metal A" && count (*w, 2) == 4, QString ("2 choix rapides : le dernier joue, 4 patterns (%1)").arg (count (*w, 2)));
    pick (*w, id ("Waltz"));                         // Undo pendant l'attente : rien n'est retire apres
    w->undo (false);
    ft::wait (1500);
    ft::check (slotOf (*w, 2, "Metal A") >= 0 && slotOf (*w, 2, "Metal Fill") >= 0, "Undo pendant l'attente : Metal reste");
    w->transport->stop();
    ft::wait (50);

    ft::section ("6. Messages : pas de place, pas de sons, Shuffle ajoute (3a)");
    w->state.group = 3;
    w->refreshAll();
    for (int p = 1; p <= 16; ++p)
        w->state.hasInstrument[(size_t) session::State::index (3, p)] = false;
    pick (*w, id ("Rock"));
    ft::check (w->toastText.contains ("NO SOUNDS"), w->toastText);
    ft::giveInstruments (*w, 3);
    w->swingBox->setValue (40);
    pick (*w, id ("Blues"));
    ft::check (w->toastText.contains ("SHUFFLE 40%"), w->toastText);
    pick (*w, id ("House"));
    ft::check (! w->toastText.contains ("SHUFFLE"), "House (droit) : pas de message");
    w->swingBox->setValue (0);
    w->state.group = 4;
    w->refreshAll();
    for (int i = 0; i < 62; ++i)
        sq.setPatternAt (4, i, seq::Pattern {});
    pick (*w, id ("Rock"));
    ft::check (count (*w, 4) == 62 && w->toastText.contains ("NO ROOM"), w->toastText);

    ft::section ("7. Maschine : 8 STYLE, 4D, clic ; 5 A, 6 B, 7 FILL");
    w->state.group = 5;
    ft::giveInstruments (*w, 5);
    w->refreshAll();
    ft::press (*w, "macro");
    ft::press (*w, "screen_6");
    ft::check (w->toastText.contains ("NO B"), "sans style : " + w->toastText);
    const int line = w->drumsView->selectedPad;
    ft::press (*w, "screen_8");
    emit w->maschine->jog (id ("Rock"));
    ft::wait (20);
    ft::check (w->drumsStyleList && w->drumsStyleSel == id ("Rock") && w->drumsView->selectedPad == line, "liste ouverte : le 4D choisit le style, pas la ligne");
    ft::press (*w, "nav_click");
    ft::check (sq.patternName (5, sq.currentPattern (5)) == "Rock A" && w->drumsStyleList, "clic : Rock charge, la liste reste ouverte");
    w->toastUntil = 0;
    ft::screens (*w).save ("drums2a_liste.png");
    ft::press (*w, "screen_7");
    ft::check (sq.patternName (5, sq.currentPattern (5)) == "Rock Fill", "7 : Fill");
    ft::press (*w, "screen_8");
    emit w->maschine->jog (1);
    ft::wait (20);
    ft::check (! w->drumsStyleList && w->drumsView->selectedPad == line + 1, "8 : liste fermee, le 4D reprend les lignes");
    ft::press (*w, "screen_5");
    ft::screens (*w).save ("drums2a_message.png");
    w->toastUntil = 0;
    ft::screens (*w).save ("drums2a_maschine.png");
    emit w->maschine->jog (-1);
    ft::press (*w, "screen_8");
    emit w->maschine->jog (100);
    ft::wait (20);
    ft::check (w->drumsStyleSel == 25, "la liste s'arrete au dernier style");
    ft::press (*w, "macro");

    ft::section ("8. Le projet garde les patterns ; autre projet : les essais sont oublies");
    QTemporaryDir dir;
    const std::string rock = dump (sq.pattern (5));
    const std::string funky = dump (sq.patternAt (0, slotOf (*w, 0, "Funk A")));
    Project saved;
    saved.name = "ESSAI";
    QString error;
    saved.fromApp (sq, w->state, 120);
    ft::check (saved.save (dir.path(), error), "projet enregistre " + error);
    ft::check (w->openProjectFile (saved.file, true), "projet rouvert");
    ft::wait (100);
    w->state.group = 5;
    w->refreshAll();
    ft::check (slotOf (*w, 5, "Rock A") >= 0 && dump (sq.patternAt (5, slotOf (*w, 5, "Rock A"))) == rock
               && slotOf (*w, 0, "Funk A") >= 0 && dump (sq.patternAt (0, slotOf (*w, 0, "Funk A"))) == funky, "memes notes, decalages et noms");
    pick (*w, id ("Pop"));
    ft::check (slotOf (*w, 5, "Rock A") >= 0 && dump (sq.patternAt (5, slotOf (*w, 5, "Rock A"))) == rock, "Rock n'est plus un essai : garde");
})
