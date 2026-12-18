// Lot 2a (08/12) : Piano Roll, mode Roll, clic droit : Copy, Cut, Paste here, Delete, puis les Quantize.
// Sans selection : sur la note sous la souris. Menu ferme sans choix : rien ne change.
#include "harness.h"

namespace {

bool noteAt (MainWindow& w, int row, int pitch)
{
    const seq::Cell c = w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) (w.state.sound - 1)];
    return PianoRollView::notesOf (c).contains (pitch);
}

} // namespace

FT_TEST_MAIN ("roll_menu_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    w->selectSound (5);
    ft::giveInstruments (*w, 0);
    w->rollDock->show();
    ft::wait (100);
    w->remember (0);
    w->sequencer.setCell (0, 4, 4, seq::Cell { 60, 100, 1, 0 });
    w->pianoRoll->update();
    ft::wait (50);
    auto* roll = w->pianoRoll;

    ft::section ("Clic droit sur une note (vraie souris) : l'ordre du menu");
    {
        roll->setEditMode (false);                   // en mode Edit, le clic droit efface la note
        QStringList texts;
        ft::readMenuAndPick (&texts, "");
        const QPoint at ((int) roll->xOfRow (4) + 3, (int) roll->yOfPitch (60) + 3);
        QContextMenuEvent ev (QContextMenuEvent::Mouse, at, roll->mapToGlobal (at));
        QApplication::sendEvent (roll, &ev);
        ft::wait (80);
        ft::check (texts.join (" | ") == "Copy | Cut | Paste here (off) | Delete | Quantize selection | Quantize selection 50 %",
                   "menu : " + texts.join (" | "));
        ft::check (roll->selection().isEmpty(), "menu ferme sans choix : pas de selection ajoutee");
        ft::check (noteAt (*w, 4, 60), "la note est toujours la");
    }

    ft::section ("Copy (note sous la souris), puis Paste here a la ligne 8");
    ft::readMenuAndPick (nullptr, "Copy");
    emit roll->menuRequested (QPoint (100, 100), 4, 60);
    ft::wait (80);
    ft::check (w->rollClipboard.size() == 1, QString ("presse-papiers : %1 note").arg (w->rollClipboard.size()));
    roll->clearSelection();
    ft::readMenuAndPick (nullptr, "Paste here");
    emit roll->menuRequested (QPoint (100, 100), 8, -1);
    ft::wait (80);
    ft::check (noteAt (*w, 8, 60) && noteAt (*w, 4, 60), "note collee ligne 8 (l'originale reste ligne 4)");

    ft::section ("Delete sur la note de la ligne 8, puis Undo");
    roll->clearSelection();
    ft::readMenuAndPick (nullptr, "Delete");
    emit roll->menuRequested (QPoint (100, 100), 8, 60);
    ft::wait (80);
    ft::check (! noteAt (*w, 8, 60) && noteAt (*w, 4, 60), "ligne 8 effacee, ligne 4 gardee");
    w->undo (false);
    ft::wait (50);
    ft::check (noteAt (*w, 8, 60), "Undo : la note revient");

    ft::section ("Cut sur la note de la ligne 4");
    roll->clearSelection();
    ft::readMenuAndPick (nullptr, "Cut");
    emit roll->menuRequested (QPoint (100, 100), 4, 60);
    ft::wait (80);
    ft::check (! noteAt (*w, 4, 60) && w->rollClipboard.size() == 1, "ligne 4 coupee, presse-papiers 1 note");

    ft::section ("Clic droit dans le vide, sans selection");
    {
        roll->clearSelection();
        QStringList texts;
        ft::readMenuAndPick (&texts, "");
        emit roll->menuRequested (QPoint (100, 100), 12, -1);
        ft::wait (80);
        ft::check (texts.join (" | ") == "Copy (off) | Cut (off) | Paste here | Delete (off) | Quantize track | Quantize track 50 %",
                   "menu : " + texts.join (" | "));
    }

    ft::section ("Mode Edit : le clic droit sur une note ouvre Note options (RC5e1 ; avant : il l'effacait)");
    roll->setEditMode (true);
    {
        bool dialog = false;
        QTimer::singleShot (200, [&]
        {
            if (QWidget* d = QApplication::activeModalWidget())
            {
                dialog = true;
                d->close();
            }
        });
        const QPoint at ((int) roll->xOfRow (8) + 3, (int) roll->yOfPitch (60) + 3);
        QContextMenuEvent ev (QContextMenuEvent::Mouse, at, roll->mapToGlobal (at));
        QApplication::sendEvent (roll, &ev);
        ft::wait (80);
        ft::check (dialog && noteAt (*w, 8, 60), "fenetre Note options, la note reste (l'effacer : double-clic)");
    }
})
