// K1 (25/12) : nom des accords : nouveaux noms (choix 1a : la note la plus grave decide), champ « Chord » du Tracker et du Piano Roll,
// info-bulles, page TRACKER de la Maschine. Le nom n'est cherche que quand les notes changent.
#include "harness.h"
#include "chord_field.h"
#include "tracker_view.h"
#include "step_view.h"
#include "piano_roll.h"
#include "transport.h"

#include <QHelpEvent>
#include <QToolTip>

namespace
{
QString name (std::initializer_list<int> n) { return music::chordTitle (QList<int> (n)); }
seq::Cell cell (std::initializer_list<int> n)
{
    seq::Cell c;
    int k = -1;
    for (int v : n)
    {
        if (k < 0) c.note = v;
        else c.extra[(size_t) k] = v;
        ++k;
    }
    return c;
}
QString tipAt (QWidget* v, const QPointF& p)
{
    QToolTip::hideText();
    ft::wait (350);
    QHelpEvent e (QEvent::ToolTip, p.toPoint(), v->mapToGlobal (p.toPoint()));
    QApplication::sendEvent (v, &e);
    return QToolTip::isVisible() ? QToolTip::text() : QString();
}
}

FT_TEST_MAIN ("k1_test", {
    ft::section ("1. Les noms");
    ft::check (name ({ 62, 65, 69 }) == "Dm" && name ({ 65, 69, 74 }) == "Dm/F" && name ({ 74, 62, 69, 65 }) == "Dm", "D F A : Dm ; F A D : Dm/F ; octave doublee : Dm");
    ft::check (name ({ 60, 64, 67, 69 }) == "C6" && name ({ 57, 60, 64, 67 }) == "Am7" && name ({ 60, 63, 67, 69 }) == "Cm6" && name ({ 57, 60, 63, 67 }) == "Am7b5", "1a : C E G A = C6, A C E G = Am7 ; pareil pour Cm6 / Am7b5");
    ft::check (name ({ 59, 62, 65, 68 }) == "Bdim7" && name ({ 60, 63, 67, 71 }) == "CmMaj7" && name ({ 60, 64, 67, 70, 74 }) == "C9"
                   && name ({ 60, 64, 67, 71, 74 }) == "Cmaj9" && name ({ 60, 63, 67, 70, 74 }) == "Cm9" && name ({ 60, 64, 67, 74 }) == "Cadd9" && name ({ 60, 63, 67, 74 }) == "Cmadd9", "dim7, mMaj7, 9, maj9, m9, add9, madd9");
    ft::check (name ({ 62, 65 }).isEmpty() && name ({ 62, 69 }) == "D5" && name ({ 62 }).isEmpty() && name ({}).isEmpty() && name ({ 62, 74 }).isEmpty(), "2 notes : seulement la quinte ; octave ou note seule : rien");
    ft::check (name ({ 60, 61, 62 }).isEmpty() && music::chordTip ({ 62, 60, 61 }) == "C4  C#4  D4", "sans nom connu : rien dans le champ, les notes dans l'info-bulle : " + music::chordTip ({ 62, 60, 61 }));
    {   // tout ce qui avait un nom le garde, sauf les renversements qui deviennent 6 / m6
        const std::vector<std::vector<int>> old { { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 10 }, { 0, 3, 6, 10 }, { 0, 4, 7 }, { 0, 3, 7 }, { 0, 3, 6 }, { 0, 4, 8 }, { 0, 2, 7 }, { 0, 5, 7 }, { 0, 7 } };
        const QStringList was { "maj7", "m7", "7", "m7b5", "", "m", "dim", "aug", "sus2", "sus4", "5" };
        bool same = true;
        for (int k = 0; k < (int) old.size(); ++k)
        {
            QList<int> n;
            for (int i : old[(size_t) k]) n << 60 + i;
            same = same && music::chordName (n) == "C" + was[k];
        }
        ft::check (same, "les 11 noms d'avant : inchanges");
    }

    ft::section ("2. Champ du Tracker");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    w->bpmBox->setValue (120);
    w->metroButton->setChecked (false);
    w->setViewFollow (true);
    seq::Pattern p;
    p.length = 16;
    p.rows[0][4] = cell ({ 62, 65, 69 });
    p.rows[4][4] = cell ({ 65, 69, 74 });
    p.rows[8][4] = cell ({ 60, 64, 67, 69 });
    p.rows[12][4] = cell ({ 62, 65 });
    p.rows[0][5] = cell ({ 48 });
    sq.setPatternAt (0, 0, p);
    sq.selectPattern (0, 0, false);
    w->selectSound (5);
    w->trackerDock->show();
    w->trackerDock->raise();
    const auto cursor = [&] (int row, int track = 4) { w->patternView->setCurrentCell (row, track); w->tracker->update(); w->pianoRoll->setCursorRow (row); w->rollTracker->update(); w->stepView->update(); ft::wait (250); };   // 60 : trop court une fois sur quatre, juste apres un changement d'onglet
    auto* t = w->trackerChord;
    cursor (0);
    ft::check (t->isVisible() && t->text() == "Chord: Dm", "ligne 1 : " + t->text());
    cursor (4);
    ft::check (t->text() == "Chord: Dm/F", "ligne 5 : " + t->text());
    cursor (8);
    ft::check (t->text() == "Chord: C6", "ligne 9 : " + t->text());
    cursor (12);
    ft::check (t->text() == QString ("Chord: ") + QChar (0x2014), "2 notes : un tiret");
    cursor (0, 5);
    ft::check (t->text() == QString ("Chord: ") + QChar (0x2014), "l'autre son, sur la meme ligne : ses notes a lui (4a)");
    cursor (0);
    const int width = t->width();
    sq.setCell (0, 0, 4, cell ({ 61, 64, 68, 72 }));
    w->tracker->update();
    ft::wait (60);
    ft::check (t->text() == "Chord: C#mMaj7" && t->width() == width, "note changee : le nom suit, la largeur ne bouge pas");
    sq.setCell (0, 0, 4, cell ({ 62, 65, 69 }));
    w->tracker->update();
    ft::wait (60);
    const int looked = t->lookups;
    for (int k = 0; k < 50; ++k) { w->tracker->repaint(); }
    ft::check (t->lookups == looked, "50 dessins sans changement : aucun calcul");
    w->grab().save ("k1_tracker.png");

    ft::section ("3. Lecture");
    w->transport->play();
    ft::wait (700);                                   // ligne 5 a 6 (125 ms par ligne)
    ft::check (t->text() == "Chord: Dm/F", "FOLLOW : le dernier accord joue reste affiche entre deux notes : " + t->text());
    ft::wait (500);
    ft::check (t->text() == "Chord: C6", "puis le suivant : " + t->text());
    ft::wait (1900);
    ft::check (t->lookups - looked <= 8, QString ("un calcul par accord : %1 en 3 s").arg (t->lookups - looked));
    w->setViewFollow (false);
    ft::wait (150);
    ft::check (t->text() == "Chord: Dm", "FOLLOW eteint : la ligne du curseur");
    w->setViewFollow (true);
    w->transport->stop();
    ft::wait (100);
    ft::check (t->text() == "Chord: Dm", "STOP : la ligne du curseur");

    ft::section ("4. Piano Roll : Roll, Steps, Track");
    w->rollDock->show();
    w->rollDock->raise();
    auto* r = w->rollChord;
    for (int mode : { 0, 1, 2 })
    {
        w->rollStack->setCurrentIndex (mode);
        cursor (4);
        const QString a = r->text();
        cursor (8);
        ft::check (a == "Chord: Dm/F" && r->text() == "Chord: C6", QString ("affichage %1 : %2, %3").arg (mode).arg (a, r->text()));
    }
    w->rollStack->setCurrentIndex (0);
    ft::wait (60);
    w->grab().save ("k1_roll.png");

    ft::section ("5. Info-bulles");
    {
        auto* v = w->pianoRoll;
        v->centerOn (66);
        ft::wait (60);
        const QPointF on (v->xOfRow (0.5), v->yOfPitch (65) + v->rowPx / 2);
        ft::check (tipAt (v, on) == "Dm     D4  F4  A4", "Piano Roll, sur une note : " + tipAt (v, on));
        ft::check (tipAt (v, QPointF (v->xOfRow (2.5), v->yOfPitch (65) + v->rowPx / 2)).isEmpty(), "a cote : rien");
        auto* s = w->stepView;
        w->rollStack->setCurrentIndex (1);
        ft::wait (60);
        ft::check (tipAt (s, s->cellRect (8).center()).startsWith ("C6  "), "Steps : " + QToolTip::text());
        w->rollStack->setCurrentIndex (0);
        w->trackerDock->raise();
        ft::wait (60);
        cursor (0);
        auto* k = w->tracker;
        const QPointF cellAt (k->numW() + (4 - k->firstTrack) * k->trackW() + 12, k->headerH() + (4 - k->firstRow()) * k->rowH() + k->rowH() / 2);
        ft::check (tipAt (k, cellAt).startsWith ("Dm/F  "), "Tracker : " + QToolTip::text());
        const QPointF single (k->numW() + (5 - k->firstTrack) * k->trackW() + 12, k->headerH() + (0 - k->firstRow()) * k->rowH() + k->rowH() / 2);
        ft::check (tipAt (k, single).isEmpty(), "une note seule : rien");
    }

    ft::section ("6. Maschine, page TRACKER");
    cursor (4);
    ft::check (w->maschineChord (sq.pattern (0)) == "Dm/F", "ligne du curseur");
    w->stepPlayRow = 10;
    ft::check (w->maschineChord (sq.pattern (0)) == "Dm/F", "a l'arret : toujours le curseur");
    w->transport->play();
    w->stepPlayRow = 10;
    ft::check (w->maschineChord (sq.pattern (0)) == "C6", "en lecture : le dernier accord joue");
    w->transport->stop();
    ft::wait (60);
    {
        fuzzy::control::Canvas c;
        w->paintTrackerPage (c, QColor (252, 140, 40), 0, true);
        ft::toImage (c).save ("k1_maschine.png");
    }

    ft::section ("7. Largeur de la fenetre");
    for (int width2 : { 1396, 1470 })
    {
        w->resize (width2, 900);
        ft::wait (120);
        ft::check (w->width() <= width2 + 1, QString ("%1 px : la fenetre tient (%2)").arg (width2).arg (w->width()));
    }
    w->grab().save ("k1_m2.png");
})
