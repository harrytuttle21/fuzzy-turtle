// V6y2 (12/12) : HUMANIZE dans le Piano Roll (velocite des notes choisies, sinon de toutes les notes du
// son, +- un ecart reglable, 1-127 gardes, un seul Cmd+Z, refuse cadenas ferme) ; Tempo et Swing de la
// barre de transport a largeur fixe (avant : ils suivaient la place libre ; Swing pouvait etre coupe).
#include "harness.h"

#include <QDialog>
#include <QSpinBox>

namespace {

// La prochaine fenetre « Humanize » : regle l'ecart, puis Apply (ou Cancel)
void driveHumanize (int amount, bool apply)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [=]
    {
        auto* dlg = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! dlg || dlg->objectName() != "humanizeDialog")
        {
            if (++*tries < 300)
                QTimer::singleShot (10, *poll);
            return;
        }
        dlg->findChild<QSpinBox*> ("humanizeAmount")->setValue (amount);
        dlg->grab().save ("v6y2_humanize_dialog.png");
        apply ? dlg->accept() : dlg->reject();
    };
    QTimer::singleShot (10, *poll);
}

} // namespace

FT_TEST_MAIN ("v6y2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow (true, 1332, 980);
    auto& sq = w->sequencer;

    ft::section ("Tempo et Swing : largeur fixe, texte entier");
    const int bpm0 = w->bpmBox->width(), swing0 = w->swingBox->width();
    ft::check (swing0 >= w->swingBox->fontMetrics().horizontalAdvance ("Swing 100 %") + 30,
               QString ("Swing tient en entier a 1 332 px (%1 px)").arg (swing0));
    w->bpmBox->setValue (300);
    w->swingBox->setValue (100);
    w->resize (1625, 980);
    ft::wait (250);
    ft::check (w->bpmBox->width() == bpm0 && w->swingBox->width() == swing0,
               QString ("meme largeur a 1 625 px (BPM %1 / %2, Swing %3 / %4)").arg (w->bpmBox->width()).arg (bpm0)
                   .arg (w->swingBox->width()).arg (swing0));
    w->resize (1900, 980);
    ft::wait (250);
    ft::check (w->bpmBox->width() == bpm0 && w->swingBox->width() == swing0, "meme largeur a 1 900 px");
    w->bpmBox->parentWidget()->grab().save ("v6y2_transport.png");
    for (auto [box, text] : { std::pair<QSpinBox*, QString> { w->bpmBox, "300 BPM" }, { w->swingBox, "Swing 100 %" } })
    {   // V6y3 : le texte tient, sans vide inutile (la case de texte = texte + ses marges + 6 a 12 px)
        const QLineEdit* le = box->findChild<QLineEdit*>();
        const QMargins tm = le->textMargins(), cm = le->contentsMargins();
        const int need = box->fontMetrics().horizontalAdvance (text) + tm.left() + tm.right() + cm.left() + cm.right() + 4;
        const int spare = le->width() - need;
        ft::check (spare >= 0 && spare <= 12, QString ("%1 : texte entier, %2 px de marge en plus (0-12)").arg (text).arg (spare));
    }
    {
        const QString keep = w->repeatButton->text();     // bouton Repeat resserre : le texte le plus long tient
        w->repeatButton->setText ("Repeat 1/32T L");
        ft::check (w->repeatButton->sizeHint().width() <= w->repeatButton->width(),
                   QString ("Repeat 1/32T L tient (%1 / %2 px)").arg (w->repeatButton->sizeHint().width()).arg (w->repeatButton->width()));
        w->repeatButton->setText (keep);
    }
    w->resize (1332, 980);
    ft::wait (250);

    ft::section ("HUMANIZE : notes choisies, sinon toutes les notes du son");
    w->selectSound (1);
    w->rollEditButton->setChecked (true);            // cadenas ouvert
    ft::wait (100);
    const auto setNotes = [&] (std::initializer_list<std::pair<int, int>> rowVel)
    {
        for (int r = 0; r < 16; ++r)
            for (int t = 0; t < seq::kTracks; ++t)
                sq.setCell (0, r, t, {});
        for (const auto& [r, v] : rowVel)
        {
            seq::Cell c;
            c.note = 60;
            c.velocity = v;
            sq.setCell (0, r, 0, c);
        }
        seq::Cell other;                             // un autre son : jamais touche
        other.note = 62;
        other.velocity = 100;
        sq.setCell (0, 0, 3, other);
        w->pianoRoll->clearSelection();
        w->patternView->clearSelection();
    };
    const auto vel = [&] (int r, int t = 0) { return sq.pattern (0).rows[(size_t) r][(size_t) t].velocity; };
    bool moved = false, inRange = true, othersKept = true;
    for (int k = 0; k < 30; ++k)
    {
        setNotes ({ { 0, 100 }, { 4, 100 }, { 8, 100 }, { 12, 100 } });
        w->pianoRoll->setSelection ({ QPoint (0, 60), QPoint (4, 60) });
        const int n = w->humanizeVelocity (10);
        inRange &= n == 2 && vel (0) >= 90 && vel (0) <= 110 && vel (4) >= 90 && vel (4) <= 110;
        othersKept &= vel (8) == 100 && vel (12) == 100 && vel (0, 3) == 100;
        moved |= vel (0) != 100 || vel (4) != 100;
    }
    ft::check (inRange, "notes choisies : 2 notes, entre 90 et 110");
    ft::check (othersKept, "les autres notes et les autres sons ne changent pas");
    ft::check (moved, "la velocite change");
    setNotes ({ { 0, 125 }, { 4, 3 }, { 8, 100 }, { 12, 100 } });
    bool clamped = true;
    for (int k = 0; k < 30; ++k)
    {
        w->humanizeVelocity (64);                    // sans selection : les 4 notes du son
        clamped &= vel (0) >= 1 && vel (0) <= 127 && vel (4) >= 1 && vel (4) <= 127;
    }
    ft::check (clamped, "velocites gardees entre 1 et 127");
    ft::check (vel (0, 3) == 100, "autre son intact");

    ft::section ("Un seul Cmd+Z ; cadenas ferme ; fenetre et reglage garde");
    setNotes ({ { 0, 100 }, { 4, 100 }, { 8, 100 } });
    const size_t depth = w->undoStack.size();
    QSettings().setValue ("roll/humanize", 10);
    driveHumanize (30, true);
    w->openHumanize();
    ft::wait (100);
    ft::check (w->undoStack.size() == depth + 1, "un seul pas d'annulation");
    ft::check (QSettings().value ("roll/humanize").toInt() == 30, "reglage garde : 30");
    w->undo (false);
    ft::wait (100);
    ft::check (vel (0) == 100 && vel (4) == 100 && vel (8) == 100, "Cmd+Z : toutes les velocites reviennent");
    driveHumanize (20, false);                       // Cancel : rien
    w->openHumanize();
    ft::wait (100);
    ft::check (w->undoStack.size() == depth && QSettings().value ("roll/humanize").toInt() == 30, "Cancel : rien ne change");
    w->rollEditButton->setChecked (false);           // cadenas ferme : refuse, pas de fenetre
    ft::wait (100);
    w->openHumanize();
    ft::check (w->undoStack.size() == depth && vel (0) == 100, "cadenas ferme : refuse");
    w->rollEditButton->setChecked (true);
    ft::wait (100);

    ft::section ("Bouton dans la barre du Piano Roll, rien de coupe a 1 332 px");
    auto* b = w->findChild<QPushButton*> ("humanizeButton");
    ft::check (b && b->isVisible() && ! b->toolTip().isEmpty(), "bouton Humanize visible, avec sa bulle");
    QWidget* rollPanel = w->rollTitle->parentWidget();
    bool cut = false;
    for (QPushButton* p : rollPanel->findChildren<QPushButton*>())
        if (p->isVisible() && p->width() < p->minimumSizeHint().width())
            cut = true;
    ft::check (! cut, "aucun bouton du Piano Roll coupe");
    rollPanel->grab().save ("v6y2_roll.png");
    return ft::finish ("v6y2_test");
})
