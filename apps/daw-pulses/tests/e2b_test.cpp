// E2b (24/12) : dessiner les velocites d'un trait dans la bande VEL : direct (1a), lisse (2b), Shift = ligne droite, notes choisies
// seulement, un seul Undo, accords qui gardent leurs ecarts ; tout droit = une seule barre, comme avant.
#include "harness.h"

namespace
{
void mouse (QWidget* on, QEvent::Type type, QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier)
{
    QMouseEvent e (type, p, on->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, m);
    QApplication::sendEvent (on, &e);
}
}

FT_TEST_MAIN ("e2b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    ft::giveInstruments (*w, 0);
    w->selectGroup (0);
    w->selectSound (3);
    w->multiDock->close();
    w->rollDock->show();
    w->rollDock->raise();
    w->rollStack->setCurrentIndex (0);
    w->rollEditButton->setChecked (true);
    ft::wait (150);
    auto* r = w->pianoRoll;
    auto& sq = w->sequencer;
    const int t = 2;
    const auto fill = [&] { for (int k = 0; k < 16; ++k) sq.setCell (0, k, t, { 60, 100, 1, 0 }); r->clearSelection(); };
    const auto vel = [&] (int k) { return sq.pattern (0).rows[(size_t) k][(size_t) t].velocity; };
    const auto all = [&] { QStringList s; for (int k = 0; k < 16; ++k) s << QString::number (vel (k)); return s.join (' '); };
    const auto at = [&] (double k, double v) { return QPointF (r->xOfRow (k) + 6, r->height() - 3 - (r->laneH() - 8) * v / 127.0); };
    const auto near = [] (int a, double b, double by = 5) { return std::abs (a - b) <= by; };
    ft::check (r->laneH() > 0 && sq.patternLength (0) == 16, "bande VEL visible");

    ft::section ("1. Tout droit : une seule barre, comme avant");
    fill();
    mouse (r, QEvent::MouseButtonPress, at (3, 100));
    mouse (r, QEvent::MouseMove, at (3.02, 60));
    mouse (r, QEvent::MouseMove, at (3.05, 30));
    ft::check (near (vel (3), 30) && vel (2) == 100 && vel (4) == 100, "barre 4 a 30, voisines intactes : " + all());
    mouse (r, QEvent::MouseButtonRelease, at (3.05, 30));

    ft::section ("2. De cote : les barres suivent le trait, meme vite");
    fill();
    mouse (r, QEvent::MouseButtonPress, at (2, 20));
    mouse (r, QEvent::MouseMove, at (12, 120));
    ft::check (r->laneWide, "le trait se dessine");
    r->grab().save ("e2b_trait.png");
    mouse (r, QEvent::MouseButtonRelease, at (12, 120));
    bool up = true;
    for (int k = 2; k <= 12; ++k) up &= near (vel (k), 20 + (k - 2) * 10);
    ft::check (up && vel (1) == 100 && vel (13) == 100, "un seul mouvement de la barre 3 a la 13 : " + all());
    w->undo (false);
    ft::check (vel (2) == 100 && vel (7) == 100 && vel (12) == 100, "un seul Undo : tout revient");

    ft::section ("3. Trait lisse (2b)");
    fill();
    mouse (r, QEvent::MouseButtonPress, at (0, 80));
    for (int k = 1; k <= 75; ++k)                    // une main qui tremble : +/- 12 autour de 80
        mouse (r, QEvent::MouseMove, at (k * 0.2, 80 + (k % 2 ? 12 : -12)));
    mouse (r, QEvent::MouseButtonRelease, at (15, 80));
    int worst = 0;
    for (int k = 1; k < 15; ++k) worst = std::max (worst, std::abs (vel (k) - 80));
    ft::check (worst <= 4, QString ("tremblement de 12 : il en reste %1 : ").arg (worst) + all());
    fill();
    mouse (r, QEvent::MouseButtonPress, at (0, 20));
    for (int k = 1; k <= 30; ++k)
        mouse (r, QEvent::MouseMove, at (k * 0.5, 20 + 100 * std::sin (k / 30.0 * 3.14159)));
    ft::check (near (vel (7), 119, 8) && near (vel (0), 20) && near (vel (3), 79, 8), "une vraie bosse reste une bosse : " + all());

    ft::section ("4. Revenir en arriere, puis Shift = ligne droite");
    for (int k = 29; k >= 16; --k)
        mouse (r, QEvent::MouseMove, at (k * 0.5, 50));
    ft::check (near (vel (12), 50, 6) && near (vel (3), 79, 8), "repasser corrige le trait : " + all());
    mouse (r, QEvent::MouseMove, at (6, 80), Qt::ShiftModifier);
    ft::check (near (vel (3), 50) && near (vel (6), 80) && vel (7) == 100 && vel (15) == 100, "Shift : du depart a la souris ; les autres barres reprennent leur valeur : " + all());
    mouse (r, QEvent::MouseButtonRelease, at (6, 80), Qt::ShiftModifier);

    ft::section ("5. Notes choisies, accords, a cote d'une barre, cadenas");
    fill();
    r->setSelection ({ QPoint (4, 60), QPoint (6, 60), QPoint (8, 60) });
    mouse (r, QEvent::MouseButtonPress, at (2, 40));
    mouse (r, QEvent::MouseMove, at (10, 40));
    mouse (r, QEvent::MouseButtonRelease, at (10, 40));
    ft::check (near (vel (4), 40) && near (vel (6), 40) && near (vel (8), 40) && vel (2) == 100 && vel (5) == 100, "plusieurs notes choisies : elles seules : " + all());
    fill();
    r->setSelection ({ QPoint (4, 60) });
    mouse (r, QEvent::MouseButtonPress, at (2, 40));
    mouse (r, QEvent::MouseMove, at (10, 40));
    mouse (r, QEvent::MouseButtonRelease, at (10, 40));
    ft::check (near (vel (5), 40), "une seule (la derniere touchee) : le trait vaut pour toutes");
    fill();
    seq::Cell c = PianoRollView::withNotes ({ 60, 100, 1, 0 }, { 60, 64 });
    c.setVelocityOf (64, 80);
    sq.setCell (0, 6, t, c);
    for (int k = 0; k < 4; ++k) sq.setCell (0, k, t, {});
    mouse (r, QEvent::MouseButtonPress, at (1, 60));
    mouse (r, QEvent::MouseMove, at (10, 60));
    mouse (r, QEvent::MouseButtonRelease, at (10, 60));
    const seq::Cell got = sq.pattern (0).rows[6][(size_t) t];
    ft::check (near (got.velocityOf (60), 60) && got.velocityOf (60) - got.velocityOf (64) == 20, "parti d'un endroit vide ; l'accord garde son ecart");
    ft::check (sq.pattern (0).rows[2][(size_t) t].empty(), "aucune note ajoutee");
    fill();
    w->rollEditButton->setChecked (false);
    mouse (r, QEvent::MouseButtonPress, at (2, 40));
    mouse (r, QEvent::MouseMove, at (10, 40));
    mouse (r, QEvent::MouseButtonRelease, at (10, 40));
    ft::check (vel (2) == 100 && vel (6) == 100, "cadenas ferme : rien");
})
