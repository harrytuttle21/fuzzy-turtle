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

// Des boutons colles, un seul allume. « pick » recoit son rang
QWidget* segments (const QString& name, const QStringList& texts, QPushButton** into, std::function<void (int)> pick);
// Devant, ou sur la video de A ou de B
class OverRow : public QWidget
{
public:
    explicit OverRow (std::function<void (Over)> pick);
    void show (Over o);
    using QWidget::show;
    QPushButton* on[3] {};
};

// Huit couleurs, et « Other… »
class ColorRow : public QWidget
{
    Q_OBJECT
public:
    ColorRow();
    void show (const QColor& c);
    using QWidget::show;
    void setLive (bool on);                           // plus grand, sans « Other… » qui ouvre une fenetre
    std::function<QColor (const QColor&)> askColor;
    QList<Tile*> colors;
    QPushButton* other = nullptr;
signals:
    void picked (const QColor& c);
private:
    QColor now;
};

class ShapePanel : public QWidget
{
    Q_OBJECT
public:
    ShapePanel();
    void show (const Shape& s);                       // sans rien annoncer
    using QWidget::show;
    void setLive (bool on);
    OverRow* over = nullptr;
    ColorRow* row = nullptr;
    Tile* kinds[Shape::kKinds] {};
    QPushButton *full = nullptr, *outline = nullptr, *beat = nullptr;
    QSlider *size = nullptr, *count = nullptr, *spin = nullptr;
signals:
    void changed (const Shape& s);
private:
    void change (const std::function<void (Shape&)>& f);
    Shape now;
    QLabel *sizeText = nullptr, *countText = nullptr, *spinText = nullptr;
};
