// E2 (24/12) : une velocite par note d'accord : lecture, projet, transposition, deplacement, copie, enregistrement (choix 3a),
// barre VEL (choix 2a : les ecarts restent), molette sur une note, Humanize dans un accord.
#include "harness.h"
#include "midi_import.h"
#include "note_dialog.h"

#include <QWheelEvent>

namespace
{
using Cell = seq::Cell;
QList<int> vels (const Cell& c)
{
    QList<int> out;
    for (int n : PianoRollView::notesOf (c)) out << c.velocityOf (n);
    return out;
}
Cell chord()                                         // C4 100, E4 80, G4 120
{
    Cell c = PianoRollView::withNotes ({ 60, 100, 4, 2 }, { 60, 64, 67 });
    c.setVelocityOf (64, 80);
    c.setVelocityOf (67, 120);
    return c;
}
QString text (const QList<int>& l) { QStringList s; for (int v : l) s << QString::number (v); return s.join (' '); }
void mouse (QWidget* on, QEvent::Type type, QPointF p, Qt::MouseButtons held)
{
    QMouseEvent e (type, p, on->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent (on, &e);
}
}

FT_TEST_MAIN ("e2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    ft::giveInstruments (*w, 0);
    w->selectGroup (0);
    w->selectSound (3);
    const int t = 2;
    auto& sq = w->sequencer;
    const auto cell = [&] (int row = 0) { return sq.pattern (0).rows[(size_t) row][(size_t) t]; };
    const QList<int> all { 100, 80, 120 };

    ft::section ("1. La case");
    ft::check (vels (chord()) == all, "trois velocites : " + text (vels (chord())));
    Cell c = chord();
    c.velocity = 40;
    ft::check (vels (c) == QList<int> ({ 40, 20, 60 }), "velocity : tout l'accord bouge, ecarts gardes");
    c.velocity = 127;
    ft::check (vels (c) == QList<int> ({ 127, 107, 127 }), "limite a 127");
    c.velocity = 100;
    ft::check (vels (c) == all, "et les ecarts reviennent");
    c.setVelocityOf (60, 30);
    ft::check (vels (c) == QList<int> ({ 30, 80, 120 }), "la 1re note seule : les autres ne bougent pas");
    ft::check (vels (PianoRollView::withNotes (chord(), { 61, 65, 68 })) == all, "transpose : chacune la sienne");
    ft::check (vels (PianoRollView::withNotes (PianoRollView::withNotes ({ 60, 100, 1, 0 }, { 60, 61 }), { 61, 62 })) == QList<int> ({ 100, 100 }), "demi-ton : les hauteurs se croisent sans melange");
    ft::check (vels (PianoRollView::withNotes (chord(), { 64, 67 })) == QList<int> ({ 80, 120 }), "1re note enlevee : les deux autres gardent la leur");
    ft::check (vels (PianoRollView::withNotes (chord(), { 60, 64, 67, 71 })) == QList<int> ({ 100, 80, 120, 100 }), "note ajoutee : celle de la 1re");

    ft::section ("2. Lecture et projet");
    sq.setCell (0, 0, t, chord());
    QMap<int, int> played;
    for (const auto& h : sq.hitsForRow (0, 100))
        if (h.group == 0) played[h.note] = h.velocity;
    ft::check (played == QMap<int, int> ({ { 60, 100 }, { 64, 80 }, { 67, 120 } }), "chaque note part avec sa force");
    int row = 0;
    int track = 0;
    Cell back;
    const QJsonArray saved = Project::cellToJson (5, 7, chord());
    ft::check (saved.size() == 7 && Project::cellFromJson (saved, row, track, back) && back == chord() && row == 5 && track == 7, "projet : enregistre et relu ; " + QString (QJsonDocument (saved).toJson (QJsonDocument::Compact)));
    const Cell flat = PianoRollView::withNotes ({ 60, 90, 1, 0 }, { 60, 64 });
    ft::check (Project::cellToJson (0, 0, flat).size() == 4 && Project::cellToJson (0, 0, { 60, 90, 1, 0 }).size() == 4, "force egale : le fichier est comme avant");
    ft::check (Project::cellFromJson (QJsonArray { 0, 0, QJsonArray { 60, 64 }, 90, 2 }, row, track, back) && vels (back) == QList<int> ({ 90, 90 }) && back.length == 2, "ancien projet : comme avant");

    ft::section ("3. Humanize");
    for (int r = 1; r < 16; ++r) sq.setCell (0, r, t, {});
    int different = 0;
    int n = 0;
    for (int k = 0; k < 20; ++k)
    {
        sq.setCell (0, 0, t, flat);
        n = w->humanizeVelocity (20);
        const auto v = vels (cell());
        different += v[0] != v[1];
        if (std::abs (v[0] - 90) > 20 || std::abs (v[1] - 90) > 20) different = -100;
    }
    ft::check (different > 10 && n == 2, QString ("les notes d'un accord different (%1 fois sur 20), a 20 pres ; %2 notes").arg (different).arg (n));
    w->rollStack->setCurrentIndex (0);
    sq.setCell (0, 0, t, chord());
    w->pianoRoll->setSelection ({ QPoint (0, 64) });
    bool moved = false;
    bool others = true;
    for (int k = 0; k < 10; ++k) { w->humanizeVelocity (20); const auto v = vels (cell()); moved |= v[1] != 80; others &= v[0] == 100 && v[2] == 120; }
    ft::check (moved && others, "une seule note de l'accord choisie : elle seule");
    w->undo (false);
    w->pianoRoll->clearSelection();

    ft::section ("4. Piano Roll : barre VEL, molette, deplacer, copier");
    w->multiDock->close();
    w->rollDock->show();
    w->rollDock->raise();
    w->rollEditButton->setChecked (true);
    ft::wait (150);
    auto* r = w->pianoRoll;
    sq.setCell (0, 0, t, chord());
    r->centerOn (64);
    const double x = r->xOfRow (0) + 6;
    const double y0 = r->height() - 3;
    mouse (r, QEvent::MouseButtonPress, { x, y0 - (r->laneH() - 8) * 50 / 127.0 }, Qt::LeftButton);
    mouse (r, QEvent::MouseButtonRelease, { x, y0 - (r->laneH() - 8) * 50 / 127.0 }, Qt::NoButton);
    const int low = cell().velocity;
    ft::check (std::abs (low - 50) <= 2 && vels (cell()) == QList<int> ({ low, low - 20, low + 20 }), "barre baissee : " + text (vels (cell())) + " (2a)");
    sq.setCell (0, 0, t, chord());
    const QPointF e4 (r->xOfRow (1), r->yOfPitch (64) + r->rowPx / 2.0);
    QWheelEvent wheel (e4, r->mapToGlobal (e4), {}, { 0, 120 }, Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent (r, &wheel);
    ft::check (vels (cell()) == QList<int> ({ 100, 85, 120 }), "Shift + molette sur E4 : elle seule");
    sq.setCell (0, 0, t, chord());
    ft::check (r->moveNotes ({ r->key (0, 60), r->key (0, 64), r->key (0, 67) }, 4, 12, false) && cell().empty() && cell (4).velocityOf (72) == 100 && cell (4).velocityOf (76) == 80 && cell (4).velocityOf (79) == 120, "accord deplace et monte d'une octave");
    r->setSelection ({ QPoint (4, 72), QPoint (4, 76), QPoint (4, 79) });
    w->copyRollNotes (false);
    r->setCursorRow (8);
    w->pasteRollNotes();
    ft::check (cell (8).velocityOf (72) == 100 && cell (8).velocityOf (76) == 80 && cell (8).velocityOf (79) == 120, "copier / coller");
    NoteDialog dialog (chord(), 0, t, 16);
    dialog.findChildren<QSpinBox*>().first()->setValue (90);
    ft::check (vels (dialog.cell()) == QList<int> ({ 90, 70, 110 }), "Note Options : les ecarts restent");

    ft::section ("5. Enregistrer un accord");
    for (int k = 0; k < 16; ++k) sq.setCell (0, k, t, {});
    const auto a = sq.record (0, t, 60, 100, 2.1);
    const auto b = sq.record (0, t, 64, 70, 2.2, false, { a });
    sq.record (0, t, 67, 110, 2.25, false, { a, b });
    ft::check (vels (cell (2)) == QList<int> ({ 100, 70, 110 }), "trois touches tenues ensemble : un accord, chacune sa force (3a) : " + text (vels (cell (2))));
    sq.record (0, t, 72, 50, 2.0);
    ft::check (PianoRollView::notesOf (cell (2)) == QList<int> { 72 }, "touches relachees : la nouvelle note remplace, comme avant");
    w->recArmed = true;
    w->transport->setBpm (40);
    w->transport->play();
    ft::wait (120);
    const double from = w->transport->position();
    w->playNote (60, 90, true);
    w->playNote (64, 60, true);
    w->playNote (67, 120, true);
    const bool sameRow = std::lround (from) == std::lround (w->transport->position());
    w->playNote (60, 0, false); w->playNote (64, 0, false); w->playNote (67, 0, false);
    w->stopPressed();
    w->recArmed = false;
    Cell found;
    for (int k = 0; k < 16; ++k) if (cell (k).chordSize() == 3) found = cell (k);
    ft::check (! sameRow || (found.velocityOf (60) == 90 && found.velocityOf (64) == 60 && found.velocityOf (67) == 120), "joue au clavier pendant l'enregistrement : " + text (vels (found)));
})
