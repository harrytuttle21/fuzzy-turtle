// Fuzzy John DAW Pulses — onglet Multi : des blocs audio sur une ligne de temps (V6a).
// Licence : GPLv3.
//
// A gauche l'en-tete de chaque piste (nom, M, S, retirer), a droite la ligne de temps. La regle
// montre les mesures, mais un bloc est ancre en secondes : changer le tempo ne deplace pas un
// enregistrement. On depose un fichier audio depuis le Finder, il se pose la ou on le lache.
// V6a : poser, deplacer, retirer. Pas encore de lecture, de rognage ni de fondu.
#pragma once
#include "session.h"

#include <QPointF>
#include <QTimer>
#include <QWidget>

#include <functional>

class MultiView : public QWidget
{
    Q_OBJECT
public:
    explicit MultiView (session::State& state, QWidget* parent = nullptr);

    double bpm = 120.0;                                     // pour la regle (mesures)
    bool snapToBar = true;                                  // poser et deplacer au debut d'une mesure
    std::function<double()> playheadSeconds;                // tete de lecture ("" = rien)

    void setZoom (double pixelsPerSecond);
    double zoom() const { return pxPerSecond; }
    // V6d1 : Zoom V = toutes les pistes a la meme hauteur (on peut ensuite en regler une seule)
    void setAllTrackHeights (int height);
    int commonTrackHeight() const;                          // hauteur de la 1re piste (56 si aucune)
    static constexpr int kMinHeight = 32, kMaxHeight = 220;
    double secondsShown() const { return std::max (1.0, (width() - kHeader) / pxPerSecond); }

    QSize sizeHint() const override { return { 900, 260 }; }
    QSize minimumSizeHint() const override { return { 420, 140 }; }

    // Nom de l'effet d'une piste ("" = case vide), pour le bouton FX
    std::function<QString (int, int)> trackFxName;

signals:
    void clipDropped (int track, const QString& file, double startSeconds);
    void clipRemoved (int track, int index);
    void clipMoved (int track, int index, int newTrack, double startSeconds);
    void trackMuteSoloChanged();
    void trackMenuRequested (int track, const QPoint& global);   // clic droit sur l'en-tete
    void clipMenuRequested (int track, int index, const QPoint& global);
    void trackFxRequested (int track, const QPoint& global);     // bouton FX de la piste
    void changed();                                         // le projet a bougé
    void playheadMoved (double seconds);                    // V6b : clic sur la règle
    void zoomChanged();                                     // V6d1 : zoom H ou hauteurs changes

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dropEvent (QDropEvent*) override;
    void keyPressEvent (QKeyEvent*) override;

private:
    static constexpr double kHeader = 150.0;                // largeur de la colonne de gauche
    static constexpr double kRuler = 20.0;                  // hauteur de la regle
    static constexpr double kTrackH = 56.0;                 // hauteur par defaut d'une piste
    static constexpr double kMinTrackH = 32.0, kMaxTrackH = 220.0;

    int trackCount() const { return (int) st.multi.size(); }
    double barSeconds() const { return 240.0 / std::max (20.0, bpm); }   // 4 temps
    QRectF trackRect (int track) const;                     // la piste entiere, en-tete comprise
    QRectF headerRect (int track) const;
    QRectF laneRect (int track) const;                      // la partie ligne de temps
    QRectF clipRect (int track, int index) const;
    QRectF buttonRect (int track, int which) const;         // 0 = M, 1 = S, 2 = R, 3 = FX
    QRectF resizeRect (int track) const;                    // le bas de l'en-tete : regler la hauteur
    double trackTop (int track) const;                      // les hauteurs sont reglables une a une
    double trackHeight (int track) const;
    double totalHeight() const;
    int trackAt (double y) const;
    double timeAt (double x) const { return std::max (0.0, (x - kHeader) / pxPerSecond + scrollSeconds); }
    double xOf (double seconds) const { return kHeader + (seconds - scrollSeconds) * pxPerSecond; }
    double secondsOf (double x) const { return scrollSeconds + (x - kHeader) / pxPerSecond; }
    double snapped (double seconds) const;
    bool clipAt (const QPointF& p, int& track, int& index) const;
    void drawClip (QPainter& g, int track, int index, bool lifted) const;

    session::State& st;
    double pxPerSecond = 40.0;
    double scrollSeconds = 0;
    int selTrack = -1, selClip = -1;                        // bloc choisi (touche Suppr)
    int dragTrack = -1, dragClip = -1;                      // bloc en cours de deplacement
    double dragGrabOffset = 0;                              // ou on l'a saisi, en secondes
    double dragStart = 0;                                   // debut propose pendant le deplacement
    int dragToTrack = -1;
    bool dragging = false;
    QPointF pressPos;
    int dropTrack = -1;                                     // piste survolee pendant un depot
    double dropTime = 0;
    int resizeTrack = -1;                                   // piste dont on regle la hauteur
    double resizeFrom = 0, resizeHeight = 0;
    int resizeBandAt (const QPointF& p) const;              // piste dont on touche le bas de l'en-tete
    // Tete de lecture : repeinte toute seule pendant la lecture, sinon elle avance par a-coups
    QTimer playTimer;
    double lastPlayheadX = -1e9;
    void refreshPlayhead();
};
