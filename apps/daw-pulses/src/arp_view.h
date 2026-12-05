// Fuzzy John DAW Pulses — vue Arp (V6p, V6s : par son) : le motif d'arpege du son choisi, comme un mini
// sequenceur de 16 pas. Une colonne par pas ; une ligne par reglage : On (joue ou silence),
// Velocity (force, % de la frappe), Length (courte / normale / liee), Transpose (demi-tons),
// Ratchet (1 a 4 notes rapides), Chance (% de chances de jouer). Licence : GPLv3.
#pragma once
#include "session.h"

#include <QTimer>
#include <QWidget>

#include <functional>
#include <random>
#include <vector>

class ArpView : public QWidget
{
    Q_OBJECT
public:
    explicit ArpView (session::State& state, QWidget* parent = nullptr);

    enum Lane { On, Velocity, Length, Transpose, Ratchet, Chance, kLanes };
    static const char* laneName (int lane);
    static int value (const session::ArpStep& s, int lane);
    static void setValue (session::ArpStep& s, int lane, int v);
    static int minValue (int lane);
    static int maxValue (int lane);
    static int defaultValue (int lane);
    static QString valueText (const session::ArpStep& s, int lane);

    // V6s2 : Randomize : un nouveau motif au hasard, mais jouable (le pas 1 joue toujours, au moins
    // la moitie des pas jouent, ratchets rares, accents sur les temps). lanes : un bit par ligne
    // (On ... Chance) ; params : 1 Rate, 2 Direction, 4 Octaves, 8 Steps ; amount : 0-100 % (chaque
    // reglage coche change avec cette probabilite) ; transposes : les decalages permis (la gamme).
    enum Param { PRate = 1, PDir = 2, POct = 4, PSteps = 8 };
    static void randomize (session::SoundArp& a, int lanes, int params, int amount,
                           const std::vector<int>& transposes, std::mt19937& rng);

    std::function<int()> playingStep;                // pas en cours de l'arpege du son affiche (-1 : aucun)
    int soundIndex() const;                          // V6s : le son choisi (groupe x 16 + son - 1)
    int stepAt (double x) const;                     // -1 hors des colonnes
    int laneAt (double y) const;                     // -1 hors des lignes
    QRectF cellRect (int step, int lane) const;

    QSize sizeHint() const override { return { 760, 300 }; }
    QSize minimumSizeHint() const override { return { 420, 220 }; }

signals:
    void aboutToEdit (int soundIndex);               // V6s : avant un geste (annulation)
    void edited (int soundIndex);                    // un pas a change (dans state.soundArp)

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent* e) override;
    void mouseMoveEvent (QMouseEvent* e) override;
    void mouseReleaseEvent (QMouseEvent* e) override;
    void mouseDoubleClickEvent (QMouseEvent* e) override;
    void wheelEvent (QWheelEvent* e) override;

private:
    static constexpr int kLabelW = 86;
    static constexpr int kTop = 6;
    double laneTop (int lane) const;
    double colWidth() const;
    void applyAt (const QPointF& p, bool first);
    int valueFromY (int lane, double y) const;

    session::State& state;
    int dragLane = -1;
    int dragOnValue = 1;                             // On : la valeur posee en glissant
    int lastStep = -1;
    int shownPlaying = -1;
    QTimer poll;
};
