// Lot 3 (08/12) : Piano Roll, affichage Steps, bouton Edit : clic sur un pas vide = un pas ;
// clic sur un pas = l'enlever. Lot 4 : Edit = le cadenas commun du Piano Roll ; ferme, un clic
// choisit seulement (ni ajout, ni effacement, ni molette, ni Suppr).
#include "harness.h"

namespace {

bool hasStep (MainWindow& w, int row)
{
    return ! w.sequencer.pattern (w.state.group).rows[(size_t) row][(size_t) (w.state.sound - 1)].empty();
}

// Centre du pas « row » (cellRect de StepView)
QPoint stepPoint (StepView& v, int row)
{
    return v.cellRect (row).center().toPoint();
}

void click (QWidget* v, const QPoint& p)
{
    QMouseEvent press (QEvent::MouseButtonPress, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (v, &press);
    QMouseEvent release (QEvent::MouseButtonRelease, p, v->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (v, &release);
    ft::wait (40);
}

} // namespace

FT_TEST_MAIN ("steps_edit_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    w->selectSound (3);
    ft::giveInstruments (*w, 0);
    w->rollDock->show();
    w->rollStack->setCurrentIndex (1);               // affichage Steps
    for (auto* b : w->findChildren<QAbstractButton*>())
        if (b->text() == "Steps")
            b->click();
    ft::wait (150);
    StepView* v = w->stepView;
    ft::check (v->isVisible(), "affichage Steps visible");
    ft::check (w->rollEditButton && w->rollEditButton->isVisible(), "cadenas (Edit) visible en mode Steps");

    const QPoint p4 = stepPoint (*v, 4);
    ft::check (v->rowAt (p4) == 4, QString ("pas 5 trouve a l'ecran (%1, %2 ; vue %3 x %4)").arg (p4.x()).arg (p4.y()).arg (v->width()).arg (v->height()));

    ft::section ("Cadenas ferme : clic sur un pas vide = rien ; sur un pas = le choisir (il reste)");
    w->rollEditButton->setChecked (false);
    ft::check (v->isLocked(), "StepView verrouillee");
    click (v, p4);
    ft::check (! hasStep (*w, 4), "pas de pas pose");
    w->sequencer.setCell (w->state.group, 4, w->state.sound - 1, { 60, 100, 1, 0 });
    click (v, p4);
    ft::check (hasStep (*w, 4), "pas toujours la (choisi)");
    QKeyEvent del (QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    QApplication::sendEvent (w.get(), &del);
    ft::wait (40);
    ft::check (hasStep (*w, 4), "Suppr refuse");
    QWheelEvent wheel (QPointF (p4), QPointF (v->mapToGlobal (p4)), {}, { 0, 120 }, Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent (v, &wheel);
    ft::check (w->sequencer.pattern (w->state.group).rows[4][(size_t) (w->state.sound - 1)].velocity == 100, "molette refusee (velocite 100)");
    w->sequencer.setCell (w->state.group, 4, w->state.sound - 1, {});

    ft::section ("Cadenas ouvert : clic sur un pas vide = un pas ; clic sur le pas = l'enlever");
    w->rollEditButton->setChecked (true);
    ft::check (v->editMode(), "StepView en mode Edit");
    click (v, p4);
    ft::check (hasStep (*w, 4), "pas pose");
    click (v, p4);
    ft::check (! hasStep (*w, 4), "pas enleve");
    click (v, p4);
    ft::check (hasStep (*w, 4), "pas remis");

    ft::section ("Undo apres un pas enleve");
    click (v, p4);
    ft::check (! hasStep (*w, 4), "pas enleve");
    w->undo (false);
    ft::wait (40);
    ft::check (hasStep (*w, 4), "Undo : le pas revient");

    ft::section ("Reglage garde");
    ft::check (QSettings().value ("roll/edit").toBool(), "roll/edit = vrai");
    w->rollEditButton->setChecked (false);
    ft::check (! QSettings().value ("roll/edit").toBool(), "roll/edit = faux");
})
