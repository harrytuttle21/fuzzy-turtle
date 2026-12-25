// T1 (25/12) : Transpose Notes : tous les patterns des groupes choisis ; batteries decochees ; touches de fonction protegees (1a) ;
// la Root suit (2a) ; un seul Undo ; choix gardes dans le projet. Export d'un kit : question si Drums Roles est eteint.
#include "harness.h"
#include "transpose_dialog.h"

#include <QComboBox>
#include <QTableWidget>

namespace
{
using S = session::State;
seq::Cell chord (std::initializer_list<int> notes, int velocity)
{
    seq::Cell c { *notes.begin(), velocity, 3, 2 };
    int k = 0;
    for (auto it = notes.begin() + 1; it != notes.end(); ++it)
        c.extra[(size_t) k++] = *it;
    return c;
}
bool same (const seq::Pattern& a, const seq::Pattern& b)
{
    for (int r = 0; r < seq::kMaxRows; ++r)
        for (int t = 0; t < seq::kTracks; ++t)
            if (! (a.rows[(size_t) r][(size_t) t] == b.rows[(size_t) r][(size_t) t])) return false;
    return a.length == b.length;
}
void write (const QString& path)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    if (f.open (QIODevice::WriteOnly)) f.write ("son");
}
// Repond a la question de l'export, une fois ouverte
void answer (const QString& button, bool* seen)
{
    QTimer::singleShot (150, qApp, [button, seen]
    {
        if (auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
            for (auto* b : box->buttons())
                if (b->text().remove ('&') == button)
                {
                    *seen = true;
                    b->click();
                    return;
                }
    });
}
}

FT_TEST_MAIN ("t1_test", {
    ft::FakeEngine fake;
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    auto& st = w->state;
    const auto at = [] (int g, int s) { return (size_t) S::index (g, s); };
    const auto put = [&] (int g, int slot, int row, int sound, const seq::Cell& c) { auto p = std::make_unique<seq::Pattern> (sq.patternAt (g, slot)); p->rows[(size_t) row][(size_t) sound - 1] = c; sq.setPatternAt (g, slot, *p); };
    const auto get = [&] (int g, int slot, int row, int sound) { return sq.patternAt (g, slot).rows[(size_t) row][(size_t) sound - 1]; };

    // A : batterie de synthese (1 a 4) + synthe (5) ; B : basse Kontakt avec touches de fonction ; C : samples ; D : sample joue comme un instrument
    put (0, 0, 0, 1, chord ({ 60 }, 100));
    put (0, 0, 4, 2, chord ({ 60 }, 100));
    put (0, 0, 0, 5, chord ({ 60, 64, 67 }, 90));
    st.samples[at (1, 1)] = home.path() + "/Basse.fzplugin";
    put (1, 0, 0, 1, chord ({ 40, 24 }, 80));        // E2, et une touche de fonction (C1)
    put (1, 3, 8, 1, chord ({ 45 }, 70));            // un autre pattern
    put (1, 3, 200, 1, chord ({ 47 }, 70));          // une ligne cachee (pattern raccourci)
    st.samples[at (2, 1)] = home.path() + "/01 Kick.wav";
    put (2, 0, 0, 1, chord ({ 60 }, 100));
    st.samples[at (3, 1)] = home.path() + "/Piano C3.wav";
    for (int k = 0; k < 4; ++k) put (3, 0, k * 4, 1, chord ({ 60 + 2 * k }, 100));
    st.groupKey[0].root = st.groupKey[1].root = st.groupKey[2].root = st.groupKey[3].root = 0;
    st.keyLinked.fill (false);
    w->selectGroup (1);
    std::vector<seq::Pattern> before;
    for (int g = 0; g < 4; ++g) for (int s : { 0, 3 }) before.push_back (sq.patternAt (g, s));
    const auto all = [&] { size_t k = 0; bool ok = true; for (int g = 0; g < 4; ++g) for (int s : { 0, 3 }) ok = ok && same (before[k++], sq.patternAt (g, s)); return ok; };
    const auto name = [&] (int g, int s) { return w->padName (g, s); };

    ft::section ("1. La fenetre");
    {
        TransposeDialog d (sq, st, { 1 }, name);
        ft::check (d.table->rowCount() == 1 && ! d.ok->isEnabled(), "groupe B seul : un son ; rien a faire a 0 demi-ton");
        ft::check (! d.groupButtons[5]->isEnabled(), "groupe sans note : gris");
        d.all->click();
        ft::check (d.table->rowCount() == 6, QString ("All : %1 sons").arg (d.table->rowCount()));
        const auto p = d.plan();
        ft::check (! p.moves[at (0, 1)] && ! p.moves[at (0, 2)] && ! p.moves[at (2, 1)], "batteries (synthese, sample) : decochees");
        ft::check (p.moves[at (0, 5)] && p.moves[at (1, 1)] && p.moves[at (3, 1)], "synthe, plugin, sample joue sur 4 hauteurs : coches");
        d.to->setCurrentIndex (7);
        emit d.to->activated (7);
        ft::check (d.step->value() == -5, "de C vers G : au plus pres, 5 demi-tons vers le bas");
        d.step->setValue (2);
        ft::check (d.to->currentText() == "D" && d.ok->isEnabled(), "+2 : D");
        ft::check (d.info->text().startsWith ("10 note"), d.info->text());
        d.grab().save ("t1_dialog.png");
        for (int r = 0; r < d.table->rowCount(); ++r)
            if (d.table->item (r, 0)->text().startsWith ("B 01"))
                qobject_cast<QSpinBox*> (d.table->cellWidget (r, 3))->setValue (36);   // C2
        ft::check (d.info->text().startsWith ("9 note"), "Keep below C2 : la touche de fonction ne compte plus : " + d.info->text());
        d.step->setValue (-5);
        ft::check (! d.ok->isEnabled() && d.info->text().contains ("function keys"), "vers le bas, E2 irait dans les touches de fonction : refuse : " + d.info->text());
        d.grab().save ("t1_refused.png");
        d.step->setValue (-48);
        d.step->setValue (48);
        ft::check (d.ok->isEnabled(), "+48 : possible");
        ft::check (all() && st.soundKeepBelow[at (1, 1)] == 0, "la fenetre seule ne change rien");
    }

    ft::section ("2. Transposer tout le morceau de +2");
    TransposePlan plan;
    plan.step = 2;
    for (int g = 0; g < 4; ++g) plan.groups << g;
    for (size_t i : { at (0, 5), at (1, 1), at (3, 1) }) plan.moves[i] = true;
    plan.keepBelow[at (1, 1)] = 36;
    const int undos = (int) w->undoStack.size();
    ft::check (w->transposeGroups (plan) == 9, "9 notes");
    ft::check (get (0, 0, 0, 5) == chord ({ 62, 66, 69 }, 90), "accord : 3 notes, meme velocite, longueur et decalage");
    ft::check (get (1, 0, 0, 1) == chord ({ 42, 24 }, 80), "basse : la note bouge, la touche de fonction reste");
    ft::check (get (1, 3, 8, 1).note == 47 && get (1, 3, 200, 1).note == 49, "l'autre pattern aussi, lignes cachees comprises");
    ft::check (get (0, 0, 0, 1).note == 60 && get (2, 0, 0, 1).note == 60, "batteries : rien ne bouge");
    ft::check (get (3, 0, 12, 1).note == 68, "sample joue : bouge");
    ft::check (st.groupKey[0].root == 2 && st.groupKey[3].root == 2, "Root : D");
    ft::check (w->rootCombo->currentIndex() == 2, "l'onglet Keyboard montre D");
    ft::check ((int) w->undoStack.size() == undos + 1, "un seul pas d'Undo");
    std::vector<seq::Pattern> after;
    for (int g = 0; g < 4; ++g) for (int s : { 0, 3 }) after.push_back (sq.patternAt (g, s));
    w->undo (false);
    ft::check (all() && st.groupKey[0].root == 0 && w->rootCombo->currentIndex() == 0, "Undo : notes et Root d'avant");
    w->undo (true);
    bool redo = true;
    { size_t k = 0; for (int g = 0; g < 4; ++g) for (int s : { 0, 3 }) redo = redo && same (after[k++], sq.patternAt (g, s)); }
    ft::check (redo && st.groupKey[0].root == 2, "Redo");
    w->undo (false);
    ft::check (all(), "Undo encore");

    ft::section ("3. Vers le bas, avec la protection ; Undo, Redo, Undo");
    plan.step = -4;
    ft::check (w->transposeGroups (plan) == 9 && get (1, 0, 0, 1) == chord ({ 36, 24 }, 80), "E2 -> C2, juste au-dessus des touches de fonction");
    w->undo (false);
    ft::check (all(), "Undo");
    w->undo (true);
    ft::check (get (1, 0, 0, 1) == chord ({ 36, 24 }, 80), "Redo");
    w->undo (false);
    ft::check (all(), "Undo");
    plan.step = -5;
    ft::check (w->transposeGroups (plan) == 0 && all(), "-5 : refuse, rien ne change nulle part");
    plan.step = 48;
    put (3, 0, 1, 1, chord ({ 100 }, 100));
    ft::check (w->transposeGroups (plan) == 0 && get (0, 0, 0, 5).note == 60, "une note sortirait du clavier : rien ne change");
    put (3, 0, 1, 1, {});

    ft::section ("4. Octave, Root decochee, groupes lies");
    plan.step = 12;
    w->transposeGroups (plan);
    ft::check (st.groupKey[1].root == 0, "une octave : meme Root");
    w->undo (false);
    plan.step = 3;
    plan.root = false;
    w->transposeGroups (plan);
    ft::check (st.groupKey[1].root == 0, "case Root decochee");
    w->undo (false);
    plan.root = true;
    TransposePlan one = plan;
    one.groups = { 1 };
    one.moves.fill (false);
    one.moves[at (1, 1)] = true;
    st.keyLinked[0] = st.keyLinked[1] = true;
    w->transposeGroups (one);
    ft::check (st.groupKey[1].root == 0 && w->statusBar()->currentMessage().contains ("linked"), "B lie a A qui ne bouge pas : Root commune gardee, et c'est dit");
    w->undo (false);
    w->transposeGroups (plan);
    ft::check (st.groupKey[0].root == 3 && st.groupKey[1].root == 3, "tous les groupes lies bougent : Root suit");
    w->undo (false);
    ft::check (all(), "tout est revenu");

    ft::section ("5. Le projet garde les choix");
    one.keepBelow[at (1, 1)] = 36;
    one.groups = { 1, 3 };
    one.step = 1;
    one.moves[at (3, 1)] = false;                    // decoche a la main
    w->transposeGroups (one);
    w->undo (false);
    ft::check (st.soundMoves[at (3, 1)] == 2 && st.soundMoves[at (1, 1)] == 0 && st.soundKeepBelow[at (1, 1)] == 36, "gardes, meme apres l'Undo");
    w->project.fromApp (sq, st, 120);
    {
        S other;
        seq::Sequencer sq2;
        int bpm = 0;
        w->project.toApp (sq2, other, bpm);
        ft::check (other.soundMoves[at (3, 1)] == 2 && other.soundKeepBelow[at (1, 1)] == 36 && other.soundMoves[at (0, 5)] == 0, "relus");
        const QString text = w->project.text();
        ft::check (text.count ("keep_below") == 1 && text.count ("\"transpose\"") == 1, "cles ecrites seulement si utiles");
        TransposeDialog d (sq, st, { 1, 3 }, name);
        ft::check (! d.plan().moves[at (3, 1)] && d.plan().keepBelow[at (1, 1)] == 36, "la fenetre les reprend");
    }
    ft::check (w->takeSound (1, 1).keepBelow == 36, "copier un son : son reglage suit");

    ft::section ("6. Pendant la lecture");
    w->transport->play();
    ft::wait (200);
    plan.step = 5;
    ft::check (w->transposeGroups (plan) > 0 && w->transport->playing(), "la lecture continue");
    ft::wait (150);
    w->undo (false);
    w->stopPressed();
    ft::check (all(), "Undo pendant la lecture");

    ft::section ("7. Export d'un kit, Drums Roles eteint : une question");
    for (int s = 1; s <= 16; ++s) { st.samples[at (2, s)].clear(); st.synth[at (2, s)] = 0; }
    write (home.path() + "/sons/Boum.wav");
    st.samples[at (2, 1)] = home.path() + "/sons/Boum.wav";
    w->selectGroup (2);
    const QString kits = home.path() + "/Kits";
    QDir().mkpath (kits);
    QStringList skipped;
    QString error;
    const auto role = [&] (const QString& kit) { return MainWindow::drumsReadRoles (kits + "/" + kit).value (0); };
    w->exportKitTo (kits, "Noms", skipped, error);
    w->exportKitTo (kits, "Roles", skipped, error, true);
    ft::check (role ("Noms") == "Boum" && role ("Roles") == "Kick", "noms des sons : " + role ("Noms") + " ; roles : " + role ("Roles"));
    for (const char* choice : { "Cancel", "Drum Roles", "Sound Names" })
    {
        bool seen = false;
        // d'abord le nom du kit (accepte), puis la question
        QTimer::singleShot (100, qApp, [&seen, choice]
        {
            if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget()))
            {
                answer (choice, &seen);
                d->accept();
            }
        });
        w->exportKit();
        ft::check (seen, QString ("question posee, reponse : %1").arg (choice));
    }
    st.groupPads[2].roles = true;
    bool asked = false;
    QTimer::singleShot (100, qApp, [&asked] { if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget())) { answer ("Drum Roles", &asked); d->accept(); } });
    w->exportKit();
    ft::wait (300);
    ft::check (! asked, "Drums Roles allume : pas de question");
})
