#pragma once
#include "sequencer.h"

#include <QWidget>

#include <functional>

class QScrollBar;

// Palette (vue Scenes, bouton « Palette ») : les 16 patterns de la banque du groupe choisi,
// en carres places comme les pads (13 en haut a gauche). Glisser un carre dans une case de
// scene l'y met (mode Edit) ; un clic le joue (mode Play).
// L2 (25/12) : ou en liste : tous les patterns du groupe, une ligne chacun, puis « + New pattern » ; memes gestes.
class PaletteView : public QWidget
{
    Q_OBJECT
public:
    PaletteView (const seq::Sequencer& sequencer, const session::State& state, QWidget* parent = nullptr);
    QSize sizeHint() const override { return { 4 * kCell + 8, 30 + 4 * kCell + 4 }; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    int bank = 0;
    static constexpr int kRowH = 24;                 // une ligne de 22, et 2 d'ecart
    void setList (bool on);
    bool isList() const { return list; }
    void refresh();                                  // les patterns ont change : la liste, sa place, le dessin
    std::function<bool()> mayFollow;                 // la liste va au pattern qui change (FOLLOW, ou a l'arret)
    int freeIndex() const { return fresh; }          // place du prochain pattern (-1 : tout est plein)

signals:
    void playRequested (int group, int index);       // clic sur un carre
    void newRequested (int index);                   // clic sur « + New pattern »
    void listChanged (bool on);
    void squareMenu (int index, const QPoint& globalPos);   // clic droit (Edit) : Copy, Paste, Duplicate, Delete

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void resizeEvent (QResizeEvent*) override;
    void showEvent (QShowEvent*) override;
    void leaveEvent (QEvent*) override;

private:
    static constexpr int kCell = 66;
    QRectF square (int k) const;                     // k = 0..15 a l'ecran
    int indexAt (const QPointF& p) const;            // pattern sous la souris, -1 sinon
    QRectF listButton() const { return QRectF (width() - 98, 3, 22, 22); }   // meme place dans les deux vues
    QRectF rowRect (int n) const;                    // n : place dans la liste (patterns.size() : « + New pattern »)
    void place();                                    // barre de defilement
    void paintList (QPainter& p);
    QRectF bankLeft() const { return QRectF (width() - 70, 3, 22, 22); }
    QRectF bankRight() const { return QRectF (width() - 26, 3, 22, 22); }

    const seq::Sequencer& sequencer;
    const session::State& state;
    QPointF pressPos;
    int pressIndex = -1;
    bool list = false, overButton = false;
    std::vector<int> patterns;                       // liste : ceux du groupe, dans l'ordre
    int fresh = -1;
    std::pair<int, int> seen { -1, -1 };             // groupe et pattern choisi au dernier passage
    double wheelRest = 0;
    QScrollBar* bar = nullptr;
};
