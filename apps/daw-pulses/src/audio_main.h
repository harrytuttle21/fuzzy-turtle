// Fuzzy DAW Pulses — AV1 (27/12, choix 2a) : le volume general de toutes les pistes audio (M, S, fader, valeur) : la voie AUDIO du
// Mixer, le meme reglage en haut de Multi Audio et sur la ligne AUDIO de Songs. Licence : GPLv3.
#pragma once
#include "session.h"

#include <QRectF>
#include <QWidget>

class QPainter;

namespace audio
{
inline const QColor kMainColor (110, 160, 224);      // la couleur des blocs audio

class MainVolume                                     // ou est quoi, et le dessin (Songs et Multi Audio)
{
public:
    enum Part { None = -1, Mute, Solo, Fader };
    explicit MainVolume (const QRectF& box) : r (box) {}
    static constexpr double kWidth = 214, kLabel = 26;   // « ALL » devant
    QRectF button (int which) const { return { r.left() + kLabel + which * 23, r.top(), 20, r.height() }; }
    QRectF fader() const { return { r.left() + kLabel + 54, r.top(), r.width() - kLabel - 54 - 34, r.height() }; }
    Part partAt (const QPointF& p) const;
    int volumeAt (double x) const;                   // 0-127
    void paint (QPainter& g, const session::State& st, bool held) const;
    static QString tip (const session::State& st, Part part);

private:
    QRectF r;
};

// Le meme, en petit bouton pour la barre de Multi Audio
class MainVolumeBar : public QWidget
{
    Q_OBJECT
public:
    explicit MainVolumeBar (session::State& state, QWidget* parent = nullptr);
    QSize sizeHint() const override { return { (int) MainVolume::kWidth, 24 }; }

signals:
    void moved (int volume, bool done);              // done : fin du geste (Cmd+Z)
    void muteSolo (bool solo);

protected:
    bool event (QEvent* e) override;
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent* e) override;
    void mouseMoveEvent (QMouseEvent* e) override;
    void mouseReleaseEvent (QMouseEvent* e) override;
    void mouseDoubleClickEvent (QMouseEvent* e) override;
    void wheelEvent (QWheelEvent* e) override;

private:
    MainVolume layout() const { return MainVolume (QRectF (0, 2, width(), height() - 4)); }
    session::State& st;
    bool held = false;
    double wheelRest = 0;
};
}
