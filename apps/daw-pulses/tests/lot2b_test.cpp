// Lot 2b (08/12) : Play sans rien a jouer (message) ; Samples / Exports Folder ; Pattern select :
// suppression complete du pattern choisi, Undo dans le menu, raccourcis Cmd+C / Cmd+V / Suppr.
#include "harness.h"

namespace {

void emptyAll (MainWindow& w)
{
    for (int g = 0; g < session::kGroups; ++g)
    {
        seq::Pattern p = w.sequencer.pattern (g);
        for (auto& row : p.rows)
            for (auto& c : row)
                c = {};
        w.sequencer.setPattern (g, p);
    }
    w.sequencer.setSongMode (false);
    w.state.multi.clear();
}

seq::Pattern withNote (int row, int note)
{
    seq::Pattern p;
    p.length = 16;
    p.rows[(size_t) row][0] = seq::Cell { note, 100, 1, 0 };
    return p;
}

QPushButton* patternCell (MainWindow& w, int slot)
{
    for (auto* b : w.findChildren<QPushButton*>())
        if (b->property ("patternSlot").isValid() && b->property ("patternSlot").toInt() == slot)
            return b;
    return nullptr;
}

void pressOn (QWidget* b)                            // le clic qui designe la cible (sans le relacher)
{
    QMouseEvent press (QEvent::MouseButtonPress, QPointF (5, 5), b->mapToGlobal (QPointF (5, 5)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (b, &press);
    QMouseEvent release (QEvent::MouseButtonRelease, QPointF (5, 5), b->mapToGlobal (QPointF (5, 5)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (b, &release);
    ft::wait (40);
}

} // namespace

FT_TEST_MAIN ("lot2b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();

    // ------------------------------------------------------------ Play
    ft::section ("Play sans rien a jouer : pas de lecture, un message");
    emptyAll (*w);
    w->playButton->click();
    ft::wait (60);
    ft::check (! w->transport->playing(), "la lecture ne demarre pas");
    ft::check (! w->playButton->isChecked(), "le bouton Play ne reste pas enfonce");
    ft::check (w->statusBar()->currentMessage().startsWith ("Select something to play"), "message : " + w->statusBar()->currentMessage());

    ft::section ("Barre d'espace et PLAY de la Maschine : pareil");
    {
        QKeyEvent space (QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ");
        QApplication::sendEvent (w.get(), &space);
        ft::wait (40);
        ft::check (! w->transport->playing(), "espace : pas de lecture");
        ft::press (*w, "play", 40);
        ft::check (! w->transport->playing(), "PLAY : pas de lecture");
    }

    ft::section ("Record arme : Play demarre quand meme (enregistrer dans un projet vide)");
    w->recArmed = true;
    w->playButton->click();
    ft::wait (60);
    ft::check (w->transport->playing(), "lecture lancee");
    w->stopPressed();
    w->recArmed = false;
    ft::wait (40);

    ft::section ("Une note dans un pattern : Play demarre");
    w->sequencer.setCell (3, 0, 2, seq::Cell { 60, 100, 1, 0 });
    w->playButton->click();
    ft::wait (60);
    ft::check (w->transport->playing(), "lecture lancee");
    w->stopPressed();
    ft::wait (40);

    ft::section ("Mode Song avec une Song vide : message");
    w->sequencer.setSongMode (true);
    ft::check (w->sequencer.song().empty(), "Song vide");
    w->playButton->click();
    ft::wait (60);
    ft::check (! w->transport->playing(), "la lecture ne demarre pas");
    w->sequencer.setSongMode (false);

    ft::section ("Un bloc dans le Multi : Play demarre");
    emptyAll (*w);
    {
        session::MultiTrack t;
        t.clips.push_back (session::Clip {});
        w->state.multi.push_back (t);
    }
    w->playButton->click();
    ft::wait (60);
    ft::check (w->transport->playing(), "lecture lancee");
    w->stopPressed();
    emptyAll (*w);
    ft::wait (40);

    // ------------------------------------------------------------ dossiers
    ft::section ("Samples Folder : la 1re fois, puis le dernier dossier de la session");
    {
        QTemporaryDir tmp;
        QSettings().setValue ("sampleDir", "/old/place");
        ft::check (w->sampleStartDir ("sampleDir") == "/old/place", "sans reglage : comme avant (dernier dossier enregistre)");
        QSettings().setValue ("general/samplesDir", tmp.path());
        ft::check (w->sampleStartDir ("sampleDir") == tmp.path(), "avec reglage : Samples Folder");
        w->sessionSampleDir = "/music/kits";
        ft::check (w->sampleStartDir ("sampleDir") == "/music/kits", "ensuite : le dernier dossier de la session");
        w->sessionSampleDir.clear();
        QSettings().remove ("general/samplesDir");
    }
    ft::section ("Preferences > General : les deux reglages");
    {
        std::unique_ptr<QWidget> page (w->prefGeneral());
        QStringList labels;
        if (auto* form = page->findChild<QFormLayout*>())
            for (int r = 0; r < form->rowCount(); ++r)
                if (auto* item = form->itemAt (r, QFormLayout::LabelRole))
                    if (auto* l = qobject_cast<QLabel*> (item->widget()))
                        labels << l->text();
        ft::check (labels.contains ("Samples Folder") && labels.contains ("Exports Folder"), "lignes : " + labels.join (", ").left (120));
    }

    // ------------------------------------------------------------ Pattern select
    const int g = 0;
    w->selectGroup (g);
    w->patternSelDock->show();
    ft::wait (60);
    w->patternBar->patternBank = 0;
    w->sequencer.setPatternAt (g, 0, withNote (0, 60));
    w->sequencer.setPatternAt (g, 1, withNote (1, 61));
    w->sequencer.setPatternAt (g, 2, withNote (2, 62));
    w->sequencer.selectPattern (g, 2, false);
    w->patternBar->refresh (true);

    ft::section ("Menu du pattern choisi : « Clear (stays chosen) », « Delete », « Undo »");
    {
        QStringList texts;
        ft::readMenuAndPick (&texts, "Delete");
        ft::answerNextBox (QMessageBox::Yes);
        w->patternBar->patternMenu (2, QPoint (100, 100));
        ft::wait (100);
        ft::check (texts.contains ("Clear (stays chosen)") && texts.contains ("Delete") && texts.contains ("Undo"),
                   "menu : " + texts.join (" | ").left (200));
        ft::check (! w->sequencer.hasPattern (g, 2), "pattern 3 supprime");
        ft::check (w->sequencer.currentPattern (g) == 1, QString ("pattern choisi : %1 (2 = le precedent)").arg (w->sequencer.currentPattern (g) + 1));
    }

    ft::section ("Undo (dans le menu) : le pattern revient");
    ft::readMenuAndPick (nullptr, "Undo");
    w->patternBar->patternMenu (0, QPoint (100, 100));
    ft::wait (100);
    ft::check (w->sequencer.hasPattern (g, 2) && w->sequencer.patternAt (g, 2).rows[2][0].note == 62, "pattern 3 revenu, avec sa note");

    ft::section ("Aucun pattern avant : un pattern vide a la place 1 devient le choisi");
    {
        w->sequencer.removePattern (g, 0);
        w->sequencer.removePattern (g, 1);
        w->sequencer.selectPattern (g, 2, false);
        w->sequencer.removePattern (g, 0);
        ft::check (! w->sequencer.hasPattern (g, 0) && ! w->sequencer.hasPattern (g, 1), "seul le pattern 3 existe");
        ft::answerNextBox (QMessageBox::Yes);
        w->patternBar->erasePattern (g, 2, true);
        ft::wait (60);
        ft::check (! w->sequencer.hasPattern (g, 2), "pattern 3 supprime");
        ft::check (w->sequencer.currentPattern (g) == 0 && w->sequencer.hasPattern (g, 0), "pattern 1 (vide) choisi");
    }

    ft::section ("Clear (stays chosen) : le pattern reste choisi, vide");
    w->sequencer.setPatternAt (g, 0, withNote (0, 60));
    ft::answerNextBox (QMessageBox::Yes);
    w->patternBar->erasePattern (g, 0, false);
    ft::wait (60);
    ft::check (w->sequencer.currentPattern (g) == 0 && w->sequencer.patternAt (g, 0).rows[0][0].empty(), "pattern 1 choisi, vide");

    ft::section ("Raccourcis : clic sur un pattern, Cmd+C, clic sur une case vide, Cmd+V");
    {
        w->sequencer.setPatternAt (g, 4, withNote (5, 70));
        w->patternBar->refresh (true);
        if (w->groupColRefresh)
            w->groupColRefresh();
        QPushButton* five = patternCell (*w, 4);
        QPushButton* eight = patternCell (*w, 7);
        ft::check (five && eight, "cases trouvees");
        if (five && eight)
        {
            pressOn (five);
            ft::check (w->lastArea == MainWindow::Area::PatternSelect && w->patternSelTarget == 4, "cible : pattern 5");
            w->copySelection (false);
            pressOn (eight);
            w->paste();
            ft::wait (40);
            ft::check (w->sequencer.hasPattern (g, 7) && w->sequencer.patternAt (g, 7).rows[5][0].note == 70, "pattern 5 colle en 8");

            ft::section ("Raccourci Suppr sur le pattern clique");
            pressOn (eight);
            ft::answerNextBox (QMessageBox::Yes);
            QKeyEvent del (QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
            ft::check (w->patternSelectKeys (&del), "Suppr pris par Pattern select");
            ft::wait (60);
            ft::check (! w->sequencer.hasPattern (g, 7), "pattern 8 supprime");
        }
    }
    ft::resetSettings();
})
