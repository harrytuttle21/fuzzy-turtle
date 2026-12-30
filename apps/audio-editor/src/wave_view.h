// Fuzzy Quick Audio Editor — la forme d'onde, sa regle et la bande du haut (le son entier). Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QImage>
#include <QWidget>

QString clockText (edit::Frames at, double rate, bool thousandths = true);

struct FadeLine { edit::Frames a = 0, b = 0; bool out = false; int curve = 0; };     // la courbe dessinee pendant un reglage

class WaveView : public QWidget
{
    Q_OBJECT
public:
    explicit WaveView (QWidget* parent = nullptr);
    void setSound (const edit::Sound&);               // garde la vue et la selection, ramenees dans le son
    void setFade (const FadeLine& f) { fadeLine = f; update(); }
    void select (edit::Frames a, edit::Frames b);     // a == b : plus de selection
    void setCursor (edit::Frames at, bool follow = false);
    bool hasSelection() const { return selB > selA; }
    edit::Frames selectionStart() const { return selA; }
    edit::Frames selectionEnd() const { return selB; }
    edit::Frames cursorAt() const { return cursor; }

    double viewFrom() const { return from; }
    double framesPerPixel() const { return per; }
    void setView (double from, double per);
    void showAll();
    void zoomToSelection();
    void zoom (double by, double x = -1);             // x : le point qui ne bouge pas (-1 : le curseur s'il est visible, sinon le milieu)
    double xOf (edit::Frames at) const { return ((double) at - from) / per; }
    edit::Frames at (double x) const;

signals:
    void selected();                                  // la selection a change (fin du geste)
    void selecting();                                 // pendant le geste
    void cursorMoved();
    void viewChanged();

protected:
    void paintEvent (QPaintEvent*) override;
    void resizeEvent (QResizeEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    bool event (QEvent*) override;

private:
    double widest() const;
    int edgeAt (double x) const;                      // 1 : debut de la selection, 2 : fin
    edit::Sound sound;
    edit::Frames length = 0;
    std::unique_ptr<audio::Reader> reader;
    std::vector<audio::Column> cache;
    bool stale = true;
    double from = 0, per = 1;
    bool fitted = true;                               // tout est affiche : le reste si la fenetre grandit
    edit::Frames selA = 0, selB = 0, cursor = 0, anchor = 0;
    FadeLine fadeLine;
    double pressedX = 0;
    bool pressed = false, moved = false;
};

class OverviewBar : public QWidget
{
    Q_OBJECT
public:
    explicit OverviewBar (WaveView& w, QWidget* parent = nullptr);
    void setSound (const edit::Sound& s) { sound = s; cache = {}; update(); }

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;

private:
    WaveView& wave;
    edit::Sound sound;
    std::vector<audio::Column> cache;
    double grab = 0;
};
