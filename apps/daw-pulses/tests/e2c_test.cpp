// E2c (24/12) : bande VEL : une barre par note d'un accord, du grave a l'aigu, reglees une a une ; notes choisies : leurs barres ;
// Option : tout l'accord ; pas la place : une seule barre ; trait : l'accord garde ses ecarts (choix A). Decalage fin de chaque note
// (choix 2) : lecture, projet, dessin, deplacer, coller, Quantize, Humanize (Velocity et Timing, en ms).
#include "harness.h"
#include "note_dialog.h"

#include <QDialogButtonBox>

namespace
{
using Cell = seq::Cell;
QList<int> vels (const Cell& c) { QList<int> out; for (int n : PianoRollView::notesOf (c)) out << c.velocityOf (n); return out; }
QList<int> lates (const Cell& c) { QList<int> out; for (int n : PianoRollView::notesOf (c)) out << c.offsetOf (n); return out; }
QString text (const QList<int>& l) { QStringList s; for (int v : l) s << QString::number (v); return s.join (' '); }
Cell chord()                                         // C4 100, E4 80, G4 120 ; ecrits du plus aigu au plus grave
{
    Cell c = PianoRollView::withNotes ({ 67, 120, 2, 0 }, { 67, 64, 60 });
    c.setVelocityOf (64, 80);
    c.setVelocityOf (60, 100);
    return c;
}
void mouse (QWidget* on, QEvent::Type type, QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier)
{
    QMouseEvent e (type, p, on->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, m);
    QApplication::sendEvent (on, &e);
}
}

FT_TEST_MAIN ("e2c_test", {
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
    const auto cell = [&] (int row) { return sq.pattern (0).rows[(size_t) row][(size_t) t]; };
    const auto clear = [&] { for (int k = 0; k < 16; ++k) sq.setCell (0, k, t, {}); r->clearSelection(); };
    const auto y = [&] (double v) { return r->height() - 3 - (r->laneH() - 8) * v / 127.0; };
    const auto near = [] (int a, double b) { return std::abs (a - b) <= 3; };
    // Du clic au relachement, sur la barre d'une note
    const auto drag = [&] (int row, int pitch, double to, Qt::KeyboardModifiers m = Qt::NoModifier)
    {
        for (const auto& b : r->laneBars (sq.pattern (0)))
            if (b.row == row && b.pitches.contains (pitch))
            {
                mouse (r, QEvent::MouseButtonPress, { b.x + b.w / 2, y (b.velocity) }, m);
                mouse (r, QEvent::MouseMove, { b.x + b.w / 2 + 1, y (to) }, m);
                mouse (r, QEvent::MouseButtonRelease, { b.x + b.w / 2 + 1, y (to) }, m);
                return true;
            }
        return false;
    };

    ft::section ("1. Une barre par note, du grave a l'aigu");
    clear();
    sq.setCell (0, 4, t, chord());
    sq.setCell (0, 8, t, { 60, 90, 1, 0 });
    r->centerOn (64);
    auto bars = r->laneBars (sq.pattern (0));
    ft::check (bars.size() == 4 && bars[0].pitches == QList<int> { 60 } && bars[1].pitches == QList<int> { 64 } && bars[2].pitches == QList<int> { 67 }
                   && bars[0].x + bars[0].w < bars[1].x && bars[1].x + bars[1].w < bars[2].x && bars[2].x + bars[2].w <= r->xOfRow (5), "C4, E4, G4 cote a cote dans leur case");
    ft::check (bars[0].velocity == 100 && bars[1].velocity == 80 && bars[2].velocity == 120, "chacune a sa hauteur");
    r->grab().save ("e2c_barres.png");
    drag (4, 64, 30);
    ft::check (near (cell (4).velocityOf (64), 30) && cell (4).velocityOf (60) == 100 && cell (4).velocityOf (67) == 120, "la barre du milieu : E4 seule : " + text (vels (cell (4))));
    drag (4, 67, 60);
    ft::check (near (cell (4).velocityOf (67), 60) && cell (4).velocityOf (60) == 100 && near (cell (4).velocityOf (64), 30), "puis G4 seule");
    w->undo (false);
    w->undo (false);
    ft::check (cell (4) == chord(), "un Undo par geste");

    ft::section ("2. Option : tout l'accord");
    drag (4, 64, 60, Qt::AltModifier);
    const int e4 = cell (4).velocityOf (64);
    ft::check (near (e4, 60) && cell (4).velocityOf (60) == e4 + 20 && cell (4).velocityOf (67) == e4 + 40, "les ecarts restent : " + text (vels (cell (4))));
    sq.setCell (0, 4, t, chord());
    for (const auto& b : r->laneBars (sq.pattern (0)))
        if (b.pitches == QList<int> { 60 })          // jusqu'en haut, puis retour
        {
            mouse (r, QEvent::MouseButtonPress, { b.x + 2, y (100) }, Qt::AltModifier);
            mouse (r, QEvent::MouseMove, { b.x + 2, y (140) }, Qt::AltModifier);
            ft::check (cell (4).velocityOf (60) == 127 && cell (4).velocityOf (67) == 127, "limite a 127");
            mouse (r, QEvent::MouseMove, { b.x + 60, y (100) }, Qt::AltModifier);
            mouse (r, QEvent::MouseButtonRelease, { b.x + 60, y (100) }, Qt::AltModifier);
            break;
        }
    ft::check (near (cell (4).velocityOf (60), 100) && cell (4).velocityOf (60) - cell (4).velocityOf (64) == 20 && cell (4).velocityOf (67) - cell (4).velocityOf (60) == 20 && cell (8).velocity == 90,
               "revenu : les ecarts aussi ; en Option, pas de trait");

    ft::section ("3. Notes choisies");
    clear();
    sq.setCell (0, 4, t, chord());
    sq.setCell (0, 6, t, chord());
    r->setSelection ({ QPoint (4, 67), QPoint (6, 67) });
    bars = r->laneBars (sq.pattern (0));
    ft::check (bars.size() == 2 && bars[0].pitches == QList<int> { 67 } && bars[1].pitches == QList<int> { 67 }, "seules les barres des notes choisies");
    drag (4, 67, 50);
    ft::check (near (cell (4).velocityOf (67), 50) && near (cell (6).velocityOf (67), 50) && cell (4).velocityOf (60) == 100 && cell (6).velocityOf (64) == 80, "les deux G4 ensemble, rien d'autre : " + text (vels (cell (6))));
    mouse (r, QEvent::MouseButtonPress, { r->xOfRow (3), y (90) });
    mouse (r, QEvent::MouseMove, { r->xOfRow (8), y (90) });
    mouse (r, QEvent::MouseButtonRelease, { r->xOfRow (8), y (90) });
    ft::check (near (cell (4).velocityOf (67), 90) && near (cell (6).velocityOf (67), 90) && cell (4).velocityOf (60) == 100, "un trait : les notes choisies seulement");

    ft::section ("4. Trait par-dessus un accord (choix A), zoom trop petit");
    clear();
    sq.setCell (0, 4, t, chord());
    mouse (r, QEvent::MouseButtonPress, { r->xOfRow (2), y (70) });
    mouse (r, QEvent::MouseMove, { r->xOfRow (8), y (70) });
    mouse (r, QEvent::MouseButtonRelease, { r->xOfRow (8), y (70) });
    const int top = cell (4).velocityOf (67);
    ft::check (near (top, 70) && cell (4).velocityOf (60) == top - 20 && cell (4).velocityOf (64) == top - 40, "la plus forte suit le trait, les ecarts restent : " + text (vels (cell (4))));
    sq.setPatternLength (0, 256);
    sq.setCell (0, 4, t, chord());
    bars = r->laneBars (sq.pattern (0));
    ft::check (bars.size() == 1 && bars[0].pitches.size() == 3 && bars[0].velocity == 120, "256 lignes : une seule barre pour l'accord");
    drag (4, 60, 60);
    ft::check (near (cell (4).velocityOf (67), 60) && cell (4).velocityOf (67) - cell (4).velocityOf (64) == 40, "elle regle tout l'accord");
    r->setSelection ({ QPoint (4, 64) });
    drag (4, 64, 110);
    ft::check (near (cell (4).velocityOf (64), 110) && near (cell (4).velocityOf (67), 60), "une note choisie : elle seule");
    sq.setPatternLength (0, 16);

    ft::section ("5. Le decalage de chaque note : lecture, projet, dessin");
    clear();
    Cell c = chord();
    c.setOffsetOf (64, 6);
    c.setOffsetOf (60, -6);
    ft::check (lates (c) == QList<int> ({ 0, 6, -6 }), "G4 a l'heure, E4 en retard, C4 en avance");
    sq.setCell (0, 4, t, c);
    QMap<int, double> now;
    QMap<int, double> ahead;
    for (const auto& h : sq.hitsForRow (4, 100)) if (h.group == 0) now[h.note] = h.delayRows;
    for (const auto& h : sq.hitsForRow (3, 100)) if (h.group == 0) ahead[h.note] = h.delayRows;
    ft::check (now == QMap<int, double> ({ { 67, 0.0 }, { 64, 0.25 } }) && ahead == QMap<int, double> ({ { 60, 0.75 } }), "chaque note part a son heure, une seule fois");
    int row = 0;
    int track = 0;
    Cell back;
    const QJsonArray saved = Project::cellToJson (4, 2, c);
    ft::check (saved.size() == 8 && Project::cellFromJson (saved, row, track, back) && back == c, "projet : " + QString (QJsonDocument (saved).toJson (QJsonDocument::Compact)));
    ft::check (Project::cellToJson (4, 2, chord()).size() == 7, "sans decalage propre : le fichier est comme avant");
    ft::check (r->noteBox (4, c, 60).left() < r->noteBox (4, c, 67).left() && r->noteBox (4, c, 67).left() < r->noteBox (4, c, 64).left(), "dessin : chacune a sa place");
    r->grab().save ("e2c_decalages.png");
    ft::check (lates (PianoRollView::withNotes (c, { 64, 60 })) == QList<int> ({ 6, -6 }) && lates (PianoRollView::withNotes (c, { 68, 65, 61 })) == QList<int> ({ 0, 6, -6 }), "note enlevee, accord transpose : chacune garde le sien");
    NoteDialog dialog (c, 4, t, 16);
    ft::check (dialog.cell() == c, "Note Options, OK sans rien changer : rien ne bouge");

    ft::section ("6. Deplacer, coller, Quantize");
    ft::check (r->moveNotes ({ r->key (4, 60), r->key (4, 64), r->key (4, 67) }, 0, 12, false) && cell (4).offsetOf (76) == 6 && cell (4).offsetOf (72) == -6, "une octave plus haut : les decalages restent");
    r->setSelection ({ QPoint (4, 72), QPoint (4, 76), QPoint (4, 79) });
    w->copyRollNotes (false);
    r->setCursorRow (10);
    w->pasteRollNotes();
    ft::check (cell (10).offsetOf (76) == 6 && cell (10).offsetOf (72) == -6 && cell (10).offsetOf (79) == 0, "coller");
    r->clearSelection();
    ft::check (r->moveNotes ({ r->key (10, 72), r->key (10, 76), r->key (10, 79) }, 0, 0, false, true, 2) && cell (10).offsetOf (76) == 8 && cell (10).offsetOf (72) == -4 && cell (10).offsetOf (79) == 2, "hors grille : tout l'accord glisse de 2/24");
    w->quantizeNotes (0.5, true);
    ft::check (cell (10).offsetOf (76) == 4 && cell (10).offsetOf (72) == -2 && cell (10).offsetOf (79) == 1, "Quantize 50 % : a mi-chemin : " + text (lates (cell (10))));
    w->quantizeNotes (1.0, true);
    ft::check (cell (10).anyOffset() == 0 && cell (4).anyOffset() == 0, "Quantize : tout droit");

    ft::section ("7. Humanize : Timing");
    clear();
    for (int k = 0; k < 16; ++k) sq.setCell (0, k, t, PianoRollView::withNotes ({ 60, 100, 1, 0 }, { 60, 64 }));
    const int n = w->humanizeVelocity (0, 5);
    int apart = 0;
    int most = 0;
    bool force = true;
    for (int k = 0; k < 16; ++k)
    {
        apart += cell (k).offsetOf (60) != cell (k).offsetOf (64);
        for (int o : lates (cell (k))) most = std::max (most, std::abs (o));
        force &= vels (cell (k)) == QList<int> ({ 100, 100 });
    }
    ft::check (n == 32 && apart >= 8 && most > 0 && most <= 5 && force, QString ("32 notes, a 5/24 pres (max %1), les notes d'un accord different (%2 fois sur 16), force intacte").arg (most).arg (apart));
    bool early = false;
    for (int k = 0; k < 20; ++k) { w->humanizeVelocity (0, 11); early |= cell (0).offsetOf (60) < 0 || cell (0).offsetOf (64) < 0; }
    int far = 0;
    for (int k = 0; k < 16; ++k) for (int o : lates (cell (k))) far = std::max (far, std::abs (o));
    ft::check (! early && far <= 11, "1re ligne : jamais en avance ; jamais plus d'une demi-ligne");
    w->quantizeNotes (1.0, true);
    r->setSelection ({ QPoint (3, 64) });
    while (cell (3).offsetOf (64) == 0) w->humanizeVelocity (0, 8);
    ft::check (cell (3).offsetOf (60) == 0 && cell (4).anyOffset() == 0, "une note choisie : elle seule");
    r->clearSelection();
    w->quantizeNotes (1.0, true);
    w->humanizeVelocity (20, 6);
    w->undo (false);
    ft::check (cell (5).anyOffset() == 0 && vels (cell (5)) == QList<int> ({ 100, 100 }), "un seul Undo pour les deux");

    ft::section ("8. La fenetre");
    w->bpmBox->setValue (120);
    QSettings().remove ("roll/humanizeTiming");
    QString off;
    QString ms;
    bool grey = false;
    auto look = std::make_shared<std::function<void()>>();
    *look = [&, look]
    {
        auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! d) { QTimer::singleShot (10, *look); return; }
        auto* v = d->findChild<QSpinBox*> ("humanizeAmount");
        auto* time = d->findChild<QSpinBox*> ("humanizeTiming");
        off = time->text();
        v->setValue (0);
        grey = ! d->findChild<QPushButton*> ("humanizeApply")->isEnabled();
        time->setValue (3);
        ms = time->text();
        d->grab().save ("e2c_humanize.png");
        d->accept();
    };
    QTimer::singleShot (10, *look);
    w->openHumanize();
    int shifted = 0;
    for (int k = 0; k < 16; ++k) shifted += cell (k).anyOffset() != 0;
    ft::check (off == "Timing: off" && grey, "au depart : pas de decalage ; tout a 0 : Apply gris");
    ft::check (ms.contains ("16 ms") && shifted > 4 && vels (cell (7)) == QList<int> ({ 100, 100 }), "3/24 de ligne a 120 BPM : « " + ms + " » ; Velocity a 0 : force intacte");
    ft::check (QSettings().value ("roll/humanizeTiming").toInt() == 3, "le reglage reste pour la fois suivante");
    QSettings().setValue ("roll/humanize", 10);
    QSettings().remove ("roll/humanizeTiming");

    ft::section ("9. Sur la Maschine : Quantize du pattern");
    w->selectSound (3);
    w->humanizeVelocity (0, 8);
    w->patternFunction (5);
    int left = 0;
    for (int k = 0; k < 16; ++k) left += cell (k).anyOffset() != 0;
    ft::check (left == 0, "Shift + pad 5 en mode PATTERN : tout droit");

    ft::section ("10. Enregistrer un accord : le moment de chaque doigt (E2d, choix 1a)");
    clear();
    const auto a = sq.record (0, t, 60, 100, 2.0);
    const auto b = sq.record (0, t, 64, 100, 2.125, false, { a });
    sq.record (0, t, 67, 100, 2.25, false, { a, b });
    ft::check (lates (cell (2)) == QList<int> ({ 0, 3, 6 }), "trois doigts, trois moments : " + text (lates (cell (2))));
    now.clear();
    for (const auto& h : sq.hitsForRow (2, 100)) if (h.group == 0) now[h.note] = h.delayRows;
    ft::check (now == QMap<int, double> ({ { 60, 0.0 }, { 64, 0.125 }, { 67, 0.25 } }), "rejoue comme joue");
    w->quantizeNotes (1.0, true);
    ft::check (cell (2).anyOffset() == 0 && cell (2).chordSize() == 3, "Quantize : l'accord est droit");
    clear();
    sq.record (0, t, 60, 100, 2.125);
    sq.record (0, t, 64, 100, 2.17, true);
    ft::check (lates (cell (2)) == QList<int> ({ 3, 3 }), "accord d'une seule touche (Chords) : ses notes restent ensemble");
    clear();
    const auto ahd = sq.record (0, t, 60, 100, 1.875);
    sq.record (0, t, 64, 100, 2.125, false, { ahd });
    ft::check (lates (cell (2)) == QList<int> ({ -3, 3 }), "un doigt en avance, l'autre en retard : le meme accord");
})
