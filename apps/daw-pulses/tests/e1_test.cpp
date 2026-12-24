// E1 (24/12), retouches : nom de la note au survol du clavier du Roll ; velocite a la molette seulement avec Shift (Roll, Steps) ;
// vue Song, PLAY SONG eteint : la regle ne l'allume plus, Play joue la scene du bloc choisi ; ligne du haut du Keyboard fixe.
#include "harness.h"

#include <QToolTip>
#include <QWheelEvent>

namespace
{
void wheel (QWidget* on, QPointF p, QPoint angle, Qt::KeyboardModifiers m)
{
    QWheelEvent e (p, on->mapToGlobal (p), {}, angle, Qt::NoButton, m, Qt::NoScrollPhase, false);
    QApplication::sendEvent (on, &e);
}
void move (QWidget* on, QPointF p)
{
    QMouseEvent e (QEvent::MouseMove, p, on->mapToGlobal (p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (on, &e);
}
void click (QWidget* on, QPointF p)
{
    QMouseEvent a (QEvent::MouseButtonPress, p, on->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (on, &a);
    QMouseEvent b (QEvent::MouseButtonRelease, p, on->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (on, &b);
    ft::wait (30);
}
}

FT_TEST_MAIN ("e1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    ft::giveInstruments (*w, 0);
    w->selectGroup (0);
    w->selectSound (3);
    w->multiDock->close();
    w->rollDock->show();
    w->rollDock->raise();
    ft::wait (150);

    ft::section ("1. Piano Roll : le nom de la note au survol des touches");
    auto* r = w->pianoRoll;
    w->rollStack->setCurrentIndex (0);
    ft::wait (50);
    const double y = r->kHeader + r->rowPx * 3.5;
    const int over = r->pitchAt (y);
    move (r, { 10, y });
    ft::check (QToolTip::text() == session::noteName (over) && ! QToolTip::text().isEmpty(), "touche survolee : " + QToolTip::text());
    move (r, { 10, y + r->rowPx });
    ft::check (QToolTip::text() == session::noteName (over - 1), "la suivante : " + QToolTip::text());

    ft::section ("2. Molette : velocite avec Shift seulement");
    w->rollEditButton->setChecked (true);
    const int t = 2;
    w->sequencer.setCell (0, 0, t, { over, 100, 4, 0 });
    const auto vel = [&] { return w->sequencer.pattern (0).rows[0][(size_t) t].velocity; };
    const QPointF note (r->xOfRow (1), y);
    int row = 0;
    int pitch = 0;
    bool edge = false;
    ft::check (r->noteAt (note, row, pitch, edge), "la souris est sur la note");
    const int top = r->topPitchShown();
    wheel (r, note, { 0, -120 }, Qt::NoModifier);
    ft::check (vel() == 100 && r->topPitchShown() == top - 2, "molette seule sur une note : la vue defile, velocite gardee");
    wheel (r, note, { 0, 120 }, Qt::NoModifier);
    wheel (r, note, { 0, 120 }, Qt::ShiftModifier);
    ft::check (vel() == 105, "Shift + un cran : +5");
    wheel (r, note, { -120, 0 }, Qt::ShiftModifier);
    ft::check (vel() == 100, "Mac (Shift + molette arrive en horizontal) : -5");
    for (int k = 0; k < 11; ++k)
        wheel (r, note, { 0, 10 }, Qt::ShiftModifier);
    ft::check (vel() == 100, "trackpad : de petits mouvements s'ajoutent");
    wheel (r, note, { 0, 10 }, Qt::ShiftModifier);
    ft::check (vel() == 105, "un cran complet : +5 (avant : +60)");
    w->rollEditButton->setChecked (false);
    wheel (r, note, { 0, 120 }, Qt::ShiftModifier);
    ft::check (vel() == 105, "cadenas ferme : rien");
    w->rollEditButton->setChecked (true);
    w->rollStack->setCurrentIndex (1);
    ft::wait (80);
    const QPointF step = w->stepView->cellRect (0).center();
    wheel (w->stepView, step, { 0, 120 }, Qt::NoModifier);
    ft::check (vel() == 105, "Steps : molette seule : rien");
    wheel (w->stepView, step, { 0, 120 }, Qt::ShiftModifier);
    ft::check (vel() == 109, "Steps : Shift + molette : +4");
    w->rollStack->setCurrentIndex (0);

    ft::section ("3. Vue Song, PLAY SONG eteint");
    for (int s = 0; s < 3; ++s)                      // 3 scenes : le groupe A joue le pattern 1, 2 ou 3
    {
        seq::Pattern p = w->sequencer.pattern (0);
        w->sequencer.setPatternAt (0, s, p);
        seq::Scene sc;
        sc.used = true;
        sc.pattern.fill (seq::kOff);
        sc.pattern[0] = s;
        w->sequencer.setScene (s, sc);
    }
    std::vector<seq::SongEntry> song (3);
    for (int k = 0; k < 3; ++k) song[(size_t) k].scene = k;
    w->sequencer.setSong (song);
    w->setSongMode (false);
    w->patternBar->chooseScene (0);
    for (QWidget* p = w->songView; p != nullptr; p = p->parentWidget())
        if (auto* d = qobject_cast<QDockWidget*> (p)) { d->show(); d->raise(); }
    ft::wait (150);
    auto* sv = w->songView;
    ft::check (sv->isVisible(), "vue Song visible");
    const auto ex = sv->edges();
    const auto mid = [&] (int k) { return (ex[(size_t) k] + ex[(size_t) k + 1]) / 2; };
    const double rulerY = sv->kRulerH - 4;
    const double songY = sv->kRulerH + 6;                  // (plus bas : la duree, qui ouvre un menu)
    click (sv, { mid (1), rulerY });
    ft::check (! w->sequencer.songMode() && ! w->songButton->isChecked() && w->toastText.contains ("PLAY SONG is off"), "clic dans la regle : PLAY SONG reste eteint ; " + w->toastText);
    ft::check (w->sequencer.songCursorRow() > 0 && w->sequencer.peekSeekRow() < 0, "le curseur est pose ; Play ne fera pas partir les patterns du milieu");
    click (sv, { mid (2), songY });
    ft::check (sv->selected == 2 && w->sequencer.currentScene() == 0, "bloc 3 choisi : rien ne change encore");
    w->playButton->click();
    ft::wait (60);
    ft::check (w->transport->playing() && w->sequencer.currentScene() == 2 && w->sequencer.currentPattern (0) == 2 && ! w->sequencer.songMode(), "Play : sa scene joue (S3)");
    click (sv, { mid (1), songY });
    ft::wait (60);
    ft::check (w->sequencer.currentScene() == 2 && w->sequencer.queuedScene() < 0, "clic sur le bloc 2 pendant la lecture : rien ne change (1a)");
    w->stopPressed();
    w->playButton->click();
    ft::wait (60);
    ft::check (w->sequencer.currentScene() == 1, "Play suivant : la scene du bloc 2");
    w->stopPressed();
    click (sv, { mid (2), songY });
    w->patternBar->chooseScene (0);
    w->playButton->click();
    ft::wait (60);
    ft::check (w->sequencer.currentScene() == 0, "une scene choisie ensuite ailleurs : c'est elle qui joue");
    w->stopPressed();
    click (sv, { mid (2), rulerY });
    const int at = w->sequencer.songCursorRow();
    w->songButton->click();
    ft::check (w->sequencer.songMode() && w->sequencer.peekSeekRow() == at && at > 0, "PLAY SONG allume ensuite : Play part du curseur");
    click (sv, { mid (1), songY });
    w->playButton->click();
    ft::wait (60);
    ft::check (w->transport->playing() && w->sequencer.songMode(), "PLAY SONG allume : comme avant");
    w->stopPressed();

    ft::section ("4. Keyboard : la ligne du haut ne bouge plus");
    auto* k = w->keyboardView;
    k->resize (900, 260);
    const auto line = [&] (int sound) { w->state.sound = sound; QImage img (k->size(), QImage::Format_RGB32); k->render (&img); return img; };
    const QImage a = line (1);
    const QImage b = line (8);
    const QRect fixed (a.width() * 4 / 10, 0, a.width() * 6 / 10 - 30, 30);
    ft::check (a.copy (fixed) == b.copy (fixed) && a != b, "SND 01 / SND 08 : seul le numero change");
    a.copy (0, 0, a.width(), 60).save ("e1_keyboard.png");
})
