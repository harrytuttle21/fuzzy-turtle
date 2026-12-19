// RC5e1 (18/12) : Piano Roll : raccourcir (et allonger) une note a la souris en tirant son bord droit.
// Defaut signale : une note de longueur 8 ne se raccourcit pas a la souris (pas reproduit dans ces cas).
// Clic droit sur une note (mode Edit) : Note options ; double-clic : effacer ; Note options : Length jusqu'a
// la longueur du pattern (une note qui deborde n'est plus coupee par OK).
// Voyant ARRANGER (choix a) : vif = mode ARRANGER ; PLAY SONG active ailleurs = il clignote.
#include "harness.h"
#include "piano_roll.h"
#include <QContextMenuEvent>
#include <QDialog>
#include <QSpinBox>

namespace {

void mouse (QWidget* w, QEvent::Type type, QPointF p, Qt::MouseButtons buttons)
{
    QMouseEvent ev (type, p, w->mapToGlobal (p), Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent (w, &ev);
    ft::wait (20);
}

// Tirer le bord droit de la note (ligne row, hauteur pitch) jusqu'a la ligne toRow (en ligne, peut etre .5)
int dragEdge (MainWindow& w, int row, int pitch, double toRow)
{
    PianoRollView* roll = w.pianoRoll;
    const seq::Cell c = w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) w.state.sound - 1];
    const double y = roll->yOfPitch (pitch) + roll->rowPx / 2.0;
    const QPointF from (roll->xOfRow (row + c.length) - 2, y), to (roll->xOfRow (toRow), y);
    mouse (roll, QEvent::MouseMove, from, Qt::NoButton);
    mouse (roll, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int k = 1; k <= 6; ++k)
        mouse (roll, QEvent::MouseMove, from + (to - from) * (k / 6.0), Qt::LeftButton);
    mouse (roll, QEvent::MouseButtonRelease, to, Qt::NoButton);
    return w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) w.state.sound - 1].length;
}

// Tirer depuis le point x (pixels) jusqu'a la ligne toRow
int dragEdge2 (MainWindow& w, int row, int pitch, double x, double toRow)
{
    PianoRollView* roll = w.pianoRoll;
    const double y = roll->yOfPitch (pitch) + roll->rowPx / 2.0;
    const QPointF from (x, y), to (roll->xOfRow (toRow), y);
    mouse (roll, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int k = 1; k <= 6; ++k)
        mouse (roll, QEvent::MouseMove, from + (to - from) * (k / 6.0), Qt::LeftButton);
    mouse (roll, QEvent::MouseButtonRelease, to, Qt::NoButton);
    return w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) w.state.sound - 1].length;
}

int light (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : l.buttonFrame()[1 + (size_t) c->second.slot];
}

} // namespace

FT_TEST_MAIN ("rc5e1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto* tabs = ft::topTabs (*w);
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText (i) == "Piano Roll")
            tabs->setCurrentIndex (i);
    ft::wait (200);
    PianoRollView* roll = w->pianoRoll;
    const int t = w->state.sound - 1, pitch = roll->topPitch - 6;
    seq::Pattern p = w->sequencer.pattern (w->state.group);
    p.rows[0][(size_t) t] = { pitch, 100, 8, 0 };
    p.rows[12][(size_t) t] = { pitch, 100, 2, 0 };
    w->sequencer.setPattern (w->state.group, p);
    roll->update();
    ft::wait (50);

    ft::section ("1. Raccourcir une note de longueur 8");
    int len = dragEdge (*w, 0, pitch, 3.5);
    ft::check (len == 4, QString ("8 -> 4 (recu %1)").arg (len));
    roll->grab().save ("rc5e1_roll.png");

    ft::section ("2. Allonger, puis raccourcir encore");
    len = dragEdge (*w, 0, pitch, 6.5);
    ft::check (len == 7, QString ("4 -> 7 (recu %1)").arg (len));
    len = dragEdge (*w, 0, pitch, 0.5);
    ft::check (len == 1, QString ("7 -> 1 (recu %1)").arg (len));

    ft::section ("3. Note courte (2) : raccourcir a 1");
    len = dragEdge (*w, 12, pitch, 12.5);
    ft::check (len == 1, QString ("2 -> 1 (recu %1)").arg (len));

    ft::section ("3b. Capture du 18/12 : pattern de 16, D3 0-8, G3 8-16 (fin du pattern)");
    {
        seq::Pattern q = w->sequencer.pattern (w->state.group);
        for (auto& row : q.rows)
            row[(size_t) t] = {};
        q.length = 16;
        q.rows[0][(size_t) t] = { pitch, 100, 8, 0 };
        q.rows[8][(size_t) t] = { pitch + 5, 100, 8, 0 };
        w->sequencer.setPattern (w->state.group, q);
        roll->firstRowShown = 0;
        roll->update();
        ft::wait (50);
        ft::check (std::abs (roll->xOfRow (16) - roll->width()) < 1.5, QString ("G3 finit au bord droit de la vue (%1 / %2)").arg (roll->xOfRow (16)).arg (roll->width()));
        len = dragEdge (*w, 8, pitch + 5, 12.5);
        ft::check (len == 5, QString ("G3 : 8 -> 5 (recu %1)").arg (len));
        len = dragEdge (*w, 0, pitch, 5.5);
        ft::check (len == 6, QString ("D3 : 8 -> 6 (recu %1)").arg (len));
        roll->grab().save ("rc5e1_capture.png");
    }

    ft::section ("3c. Note plus longue que la fin du pattern (G3 8 + 16, pattern de 16) : son bord droit est hors de la vue");
    {
        seq::Pattern q = w->sequencer.pattern (w->state.group);
        q.rows[8][(size_t) t] = { pitch + 5, 100, 16, 0 };
        w->sequencer.setPattern (w->state.group, q);
        roll->update();
        ft::wait (50);
        const double y = roll->yOfPitch (pitch + 5) + roll->rowPx / 2.0;
        int row = 0, pt = 0;
        bool edge = false;
        ft::check (roll->noteAt (QPointF (roll->width() - 2, y), row, pt, edge) && edge,
                   "au bord droit de la vue (fin du pattern) : on attrape le bord de la note");
        len = dragEdge2 (*w, 8, pitch + 5, roll->width() - 2, 12.5);
        ft::check (len == 5, QString ("G3 : 16 -> 5 (recu %1)").arg (len));
    }

    // la fenetre Note options, des qu'elle est ouverte (apres le menu)
    const auto whenDialog = [] (std::function<void (QDialog*)> f)
    {
        auto* t = new QTimer;
        t->setInterval (30);
        QObject::connect (t, &QTimer::timeout, [t, f]
        {
            if (auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget()))
            {
                t->stop();
                t->deleteLater();
                f (d);
            }
        });
        t->start();
    };
    ft::section ("3d. Clic droit sur une note : menu avec Note Options... (plus d'effacement) ; double-clic : effacer");
    {
        const double y = roll->yOfPitch (pitch) + roll->rowPx / 2.0;
        const QPoint at ((int) roll->xOfRow (0.5), (int) y);
        QDialog* seen = nullptr;
        int maxLen = -1, shownLen = -1;
        whenDialog ([&] (QDialog* d)
        {
            seen = d;
            if (seen)
                for (auto* sb : seen->findChildren<QSpinBox*>())
                    if (sb->suffix() == " line(s)")
                    {
                        maxLen = sb->maximum();
                        shownLen = sb->value();
                    }
            if (seen)
                seen->accept();
        });
        ft::readMenuAndPick (nullptr, "Note Options...");   // RC5e2 : le menu, puis Note Options...
        QContextMenuEvent ev (QContextMenuEvent::Mouse, at, roll->mapToGlobal (at));
        QApplication::sendEvent (roll, &ev);
        ft::wait (50);
        ft::check (seen != nullptr, "clic droit sur une note, Note Options... : la fenetre s'ouvre");
        ft::check (! w->sequencer.pattern (w->state.group).rows[0][(size_t) t].empty(), "la note n'est pas effacee");
        ft::check (maxLen == 16, QString ("Length jusqu'a la longueur du pattern, 16 (recu %1)").arg (maxLen));

        seq::Pattern q = w->sequencer.pattern (w->state.group);
        q.rows[8][(size_t) t] = { pitch + 5, 100, 16, 0 };   // deborde de 8 lignes
        w->sequencer.setPattern (w->state.group, q);
        const QPoint at2 ((int) roll->xOfRow (9.5), (int) (roll->yOfPitch (pitch + 5) + roll->rowPx / 2.0));
        seen = nullptr;
        whenDialog ([&] (QDialog* d)
        {
            seen = d;
            if (seen)
                for (auto* sb : seen->findChildren<QSpinBox*>())
                    if (sb->suffix() == " line(s)")
                        shownLen = sb->value();
            if (seen)
                seen->accept();
        });
        ft::readMenuAndPick (nullptr, "Note Options...");
        QContextMenuEvent ev2 (QContextMenuEvent::Mouse, at2, roll->mapToGlobal (at2));
        QApplication::sendEvent (roll, &ev2);
        ft::wait (50);
        ft::check (shownLen == 16 && w->sequencer.pattern (w->state.group).rows[8][(size_t) t].length == 16,
                   QString ("note qui deborde : OK la garde a 16 (avant : coupee a 8) (montre %1, garde %2)")
                       .arg (shownLen).arg (w->sequencer.pattern (w->state.group).rows[8][(size_t) t].length));

        QMouseEvent dbl (QEvent::MouseButtonDblClick, QPointF (at), roll->mapToGlobal (QPointF (at)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (roll, &dbl);
        ft::wait (30);
        ft::check (w->sequencer.pattern (w->state.group).rows[0][(size_t) t].empty(), "double-clic : la note est effacee");
    }

    ft::section ("4. Voyant ARRANGER");
    w->sequencer.setSongMode (false);
    w->refreshMaschine();
    const int dim = light (*w, "arranger");
    w->sequencer.setSongMode (true);
    w->arrangerPhase = false;
    ft::check (light (*w, "arranger") == dim, "PLAY SONG, hors ARRANGER, phase eteinte : doux (avant : toujours vif)");
    w->arrangerPhase = true;
    ft::check (light (*w, "arranger") > dim, "PLAY SONG, phase allumee : vif (il clignote)");
    w->arrangerPhase = false;
    ft::press (*w, "arranger");
    ft::check (w->arrangerMode && light (*w, "arranger") > dim, "mode ARRANGER : vif");
    ft::press (*w, "arranger");
    w->sequencer.setSongMode (false);
    ft::check (light (*w, "arranger") == dim, "sans PLAY SONG, hors ARRANGER : doux");
})
