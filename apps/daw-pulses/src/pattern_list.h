// Fuzzy John DAW Pulses — Pattern select en liste (L1, 25/12) : tous les patterns du groupe choisi, une ligne chacun
// (numero, nom entier, longueur), puis « + New pattern ». Memes gestes que les cases : clic, clic droit, glisser, Cmd+C / V, Suppr.
// ListToggle : le petit bouton cases / liste, dans la barre de titre d'un panneau. Licence : GPLv3.
#pragma once
#include "sequencer.h"

#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>

#include <array>

class PatternBar;
class QPainter;
class QDockWidget;

class PatternRow : public QPushButton
{
public:
    explicit PatternRow (QWidget* parent) : QPushButton (parent) {}
    struct Look
    {
        QString number, name, info;
        QColor color;
        bool current = false, queued = false, fresh = false;   // fresh : « + New pattern »
        bool operator== (const Look&) const = default;
    };
    void setLook (const Look& l) { if (! (l == look)) { look = l; update(); } }
    const Look& shown() const { return look; }
    // L2 : aussi pour la palette des Scenes : ce qu'une ligne montre d'un pattern (il existe), et son dessin
    static Look of (const seq::Sequencer& s, int group, int index, const QColor& color);
    static void draw (QPainter& g, const QRectF& r, const Look& l, bool drop = false);

protected:
    void paintEvent (QPaintEvent*) override;

private:
    Look look;
};

class PatternList : public QScrollArea
{
public:
    static constexpr int kRowH = 22;
    PatternList (const seq::Sequencer& sequencer, PatternBar* bar, QWidget* parent = nullptr);
    void refresh (int group, const QColor& color);
    void reveal (int index);                         // la ligne de ce pattern est entiere dans la vue
    PatternRow* row (int index) const { return rows[(size_t) index]; }
    PatternRow* newRow() const { return fresh; }
    int newIndex() const { return freeIndex; }       // place du prochain pattern (-1 : tout est plein)
    QSize minimumSizeHint() const override { return { 105, 105 }; }   // comme les cases

protected:
    bool eventFilter (QObject* watched, QEvent* e) override;   // glisser au bord : la liste defile

private:
    const seq::Sequencer& sequencer;
    std::array<PatternRow*, seq::kPatternSlots> rows {};
    PatternRow* fresh = nullptr;
    int freeIndex = -1;
};

void drawListIcon (QPainter& g, const QPointF& at, bool list, const QColor& c);   // 13 x 12 : 4 traits, ou 3 x 3 cases

class ListToggle : public QToolButton
{
public:
    explicit ListToggle (QDockWidget* dock);

protected:
    void paintEvent (QPaintEvent*) override;
    bool eventFilter (QObject* watched, QEvent* e) override;

private:
    void place();
    QDockWidget* dock;
};
