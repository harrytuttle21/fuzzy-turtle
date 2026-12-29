// Fuzzy DAW Pulses — Live FX (PF1, 29/12) : effets de jeu a la fin du master, tenus au doigt (a la souris) sur un ruban.
// Trois familles, comme les boutons PITCH, MOD et PERFORM de la Maschine. Doigt leve : le son redevient normal ; HOLD : il reste.
// La liste, les textes et les calculs : libs/fuzzy-audio/include/fuzzy/live.h (les memes que le moteur). Licence : GPLv3.
#pragma once

#include <QColor>
#include <QWidget>
#include <fuzzy/live.h>

#include <array>
#include <functional>

class LiveFx : public QWidget
{
public:
    explicit LiveFx (QWidget* parent = nullptr);

    std::function<void (int fx, float x, bool on)> strip;          // vers le moteur, a chaque mouvement
    std::function<void (int fx, int knob, float v)> set;

    int effect() const { return fx; }
    bool touched() const { return on; }
    bool holding() const { return hold; }
    float value (int f, int k) const { return knobs[(size_t) f][(size_t) k]; }
    void choose (int f);                             // un autre effet : le ruban est lache
    void touch (float x);                            // doigt pose, ou deplace (0 a 1)
    void release();                                  // doigt leve : normal, sauf HOLD
    void setHold (bool h);
    void letGo();                                    // PANIC, autre projet, vue fermee : plus de doigt, plus de HOLD
    void setKnob (int k, float v);                   // de l'effet choisi ; garde au lancement suivant
    void sendAll();                                  // le moteur vient de demarrer

    // Places (aussi pour les tests)
    QRectF effectRect (int f) const;
    QRectF holdRect() const;
    QRectF stripRect() const;
    QRectF knobRect (int k) const;

    QSize minimumSizeHint() const override { return { 200, 200 }; }
    QSize sizeHint() const override { return { 860, 330 }; }

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void hideEvent (QHideEvent*) override;
    bool event (QEvent*) override;                   // info-bulles

private:
    bool narrow() const;
    float xAt (double px) const;
    int knobAt (const QPointF& p) const;
    int effectAt (const QPointF& p) const;
    void turn (float d);
    void send() const { if (strip) strip (fx, place, on); }

    int fx = fzfx::live::FilterFx;
    float place = 0.5f;
    bool on = false, hold = false, sliding = false;
    int turning = -1;
    float exact = 0;                                 // place exacte du bouton tourne (reglages a crans)
    QPointF last;
    std::array<std::array<float, fzfx::live::kKnobs>, fzfx::live::kCount> knobs {};
};
