// Fuzzy John DAW Pulses — A3 (20/12) : barre de titre des vues detachees, dessinee par l'appli.
// Sur Mac, la barre de macOS ne transmet ni le double-clic ni le clic droit : cette barre (titre + bouton ×)
// les recoit. Le glisser (deplacer, remettre dans la fenetre) reste celui de Qt : les appuis passent au panneau.
#pragma once

#include <QWidget>

#include <functional>

class QDockWidget;
class QLabel;

class DockTitleBar : public QWidget
{
public:
    explicit DockTitleBar (QDockWidget* dock);
    std::function<void()> doubleClicked;                     // agrandir / taille d'avant
    std::function<void (const QPoint& global)> menuWanted;   // clic droit : Maximize / Previous size / Put back
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void mouseDoubleClickEvent (QMouseEvent* e) override;
    void contextMenuEvent (QContextMenuEvent* e) override;
    void paintEvent (QPaintEvent*) override;

private:
    QDockWidget* dock;
    QLabel* title;
};
