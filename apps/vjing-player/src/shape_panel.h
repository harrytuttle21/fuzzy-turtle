// Fuzzy VJing Player — les reglages d'une forme, a droite, a la place de ceux du clip. Licence : GPLv3.
#pragma once
#include "shape.h"

#include <QAbstractButton>
#include <functional>

class QLabel;
class QPushButton;
class QSlider;

// Un bouton dessine a la main : une forme, ou une couleur
class Tile : public QAbstractButton
{
public:
    enum What { Form, Color };
    Tile (What w, int k, const QColor& c, const QString& name);
    const What what;
    const int kind;
    QColor color;
protected:
    void paintEvent (QPaintEvent*) override;
};

class ShapePanel : public QWidget
{
    Q_OBJECT
public:
    ShapePanel();
    void show (const Shape& s);                       // sans rien annoncer
    using QWidget::show;
    void setLive (bool on);                           // plus grand, sans « Other… » qui ouvre une fenetre
    std::function<QColor (const QColor&)> askColor;
    Tile* kinds[Shape::kKinds] {};
    QList<Tile*> colors;
    QPushButton *full = nullptr, *outline = nullptr, *beat = nullptr, *other = nullptr;
    QSlider *size = nullptr, *count = nullptr, *spin = nullptr;
signals:
    void changed (const Shape& s);
private:
    void change (const std::function<void (Shape&)>& f);
    Shape now;
    QLabel *sizeText = nullptr, *countText = nullptr, *spinText = nullptr;
};
