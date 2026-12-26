// Fuzzy DAW Pulses — BUS2 (26/12, choix 1a) : petite fenetre des envois d'une piste audio : 4 grands curseurs, un par bus, avec son
// nom et sa valeur. Un clic ailleurs, ou Echap, la ferme. Licence : GPLv3.
#pragma once
#include <QColor>
#include <QFrame>

#include <array>

class SendPanel : public QFrame
{
    Q_OBJECT
public:
    SendPanel (const QString& title, QWidget* parent);
    void setRow (int bus, const QString& name, const QColor& color, int level);
    void openAt (const QPoint& global);              // dessous ; ramenee dans l'ecran
    int level (int bus) const { return rows[(size_t) bus].level; }
    QRectF barOf (int bus) const;
    QSize sizeHint() const override { return { 330, 34 + 4 * kRow + 26 }; }

signals:
    void starting();                                 // avant un geste (Cmd+Z)
    void changed (int bus, int level, bool done);
    void playPressed();                              // barre Espace : Play / Pause, comme partout

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void keyPressEvent (QKeyEvent*) override;

private:
    static constexpr int kRow = 30;
    struct Row { QString name; QColor color; int level = 0; };
    int rowAt (const QPointF& p) const;
    void set (int bus, int level, bool done);
    QString title;
    std::array<Row, 4> rows;
    int held = -1;
    double wheelRest = 0;
};
