// Fuzzy John DAW Pulses — onglet Multi : des blocs audio sur une ligne de temps (V6a).
// Licence : GPLv3.
//
// A gauche l'en-tete de chaque piste (nom, M, S, retirer), a droite la ligne de temps. La regle
// montre les mesures, mais un bloc est ancre en secondes : changer le tempo ne deplace pas un
// enregistrement. On depose un fichier audio depuis le Finder, il se pose la ou on le lache.
// V6a : poser, deplacer, retirer. V6b : lecture. V6e : rognage par les bords, defilement vertical.
// V6f : fondus (poignees en haut des blocs), barre de defilement horizontale.
// V6g : volume de chaque piste (fader dans l'en-tete) et vumetre.
// V6h : bande des scenes sous la regle (les blocs de la song choisie, en lecture seule).
#pragma once
#include "sequencer.h"
#include "session.h"
#include "track_header.h"

#include <QColor>
#include <QPointF>
#include <QScrollBar>
#include <QTimer>
#include <QWidget>

#include <array>
#include <functional>
#include <vector>

class MultiView : public QWidget
{
    Q_OBJECT
public:
    explicit MultiView (session::State& state, QWidget* parent = nullptr);

    double bpm = 120.0;                                     // pour la regle (mesures)
    std::function<double()> bpmNow;                         // V6h : le tempo du moment (sinon bpm)
    int snap = 1;                                           // S2a : audio::Snap (Off, Bar, Beat, 1/16), le meme que dans Songs
    void reveal (int track, int index, double seconds);     // S2a : double-clic dans Songs
    std::function<double()> playheadSeconds;                // tete de lecture ("" = rien)

    void setZoom (double pixelsPerSecond);
    double zoom() const { return pxPerSecond; }
    // V6d1 : Zoom V = toutes les pistes a la meme hauteur (on peut ensuite en regler une seule)
    void setAllTrackHeights (int height);
    int commonTrackHeight() const;                          // hauteur de la 1re piste (56 si aucune)
    static constexpr int kMinHeight = 18, kMaxHeight = 220;   // AH1 : 18, comme audio::TrackHeader
    double secondsShown() const { return std::max (1.0, (width() - kHeader) / pxPerSecond); }

    QSize sizeHint() const override { return { 900, 260 }; }
    QSize minimumSizeHint() const override { return { 420, 140 }; }

    // Nom de l'effet d'une piste ("" = case vide), pour le bouton FX
    std::function<QString (int, int)> trackFxName;
    // lot 3 (08/12) : etat des effets d'une piste : 0 = normal, 1 = un effet en Bypass (FX orange),
    // 2 = tous les effets de la piste coupes (FX rouge)
    std::function<int (int)> trackFxState;
    void setMeters (const std::vector<float>& peaks);      // V6g : vumetres des 16 pistes (crete lineaire)
    static QString volumeText (int volume);                 // « 85 (-1.4 dB) »
    static QString panText (int pan);                       // lot 3 : « C », « L20 », « R63 »

    // V6h : bande des scenes. Les blocs de la song choisie, mis bout a bout (duree en lignes de
    // pattern, 16 par mesure). active = mode Song allume (sinon la bande est grise).
    struct SceneBlock { int rows = 16; QString name; QColor color; bool used = true; };
    struct SceneBand
    {
        std::vector<SceneBlock> blocks;
        bool active = false;
        bool loop = false;                                  // Loop allume
        int loopFrom = -1, loopTo = -1;                     // zone de boucle (blocs ; -1 : tout)
        // MA2 : en secondes : END (-1 : pas pose), fin du dernier son, boucle de l'audio (from < 0 : aucune ; alone : elle compte)
        double end = -1, sound = 0, audioFrom = -1, audioTo = -1;
        bool alone = false;
    };
    std::function<SceneBand()> sceneBand;
    std::function<seq::SongBars()> songBars;                // Song 3 : les mesures du morceau (vide : 4/4)
    std::function<int()> songEntryNow;                      // bloc qui joue (-1 : aucun)

signals:
    void clipDropped (int track, const QString& file, double startSeconds);
    // V6k : fichiers deposes, un par piste (track = piste sous la souris, -1 = sous la derniere
    // piste ou Multi vide : nouvelles pistes)
    void filesDropped (int track, const QStringList& files, double startSeconds);
    void dropStarting();                                    // V6m : depot avec Option (pour Cmd+Z)
    void clipRemoved (int track, int index);
    void clipMoved (int track, int index, int newTrack, double startSeconds);
    // V6e : bloc rogne par un bord (debut sur la ligne de temps, entree dans le fichier, duree gardee)
    void clipTrimmed (int track, int index, double startSeconds, double fileIn, double keep);
    void clipFadesChanged (int track, int index, double fadeIn, double fadeOut);   // V6f
    void mixStarting (int track);                           // F2 : avant un changement de volume ou de pan (Cmd+Z)
    void trackVolumeChanged (int track, bool done);         // V6g : fader tire (done : relache)
    void trackPanChanged (int track, bool done);            // lot 3 : bouton rond de pan (done : relache)
    void trackMuteSoloChanged();
    void trackMenuRequested (int track, const QPoint& global);   // clic droit sur l'en-tete
    void trackMoved (int from, int to);                     // V6l : en-tete glisse a une autre place
    void clipMenuRequested (int track, int index, const QPoint& global, double seconds = -1);   // MA1 : seconds : l'endroit du clic ; track -1 : sous les pistes
    void rulerMenuRequested (const QPoint& global);         // MA2 : clic droit sur la regle ou la bande des scenes
    void songEndMoved (double seconds, bool audio);         // MA2 : END tire (audio : sur la fin du dernier son)
    void trackPicked (int track, bool add, bool range);     // MA1 : clic sur un nom (-1 : ailleurs)
    void trackSendsRequested (int track, const QPoint& global);  // BUS2 : bouton aux 4 barres
    void trackFxRequested (int track, const QPoint& global);     // bouton FX de la piste
    void changed();                                         // le projet a bougé
    void playheadMoved (double seconds);                    // V6b : clic sur la règle
    void zoomChanged();                                     // V6d1 : zoom H ou hauteurs changes

protected:
    bool event (QEvent*) override;                          // F1 : info-bulle du bouton R
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dropEvent (QDropEvent*) override;
    void keyPressEvent (QKeyEvent*) override;
    void resizeEvent (QResizeEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;     // V6g : double-clic sur le fader = 100

private:
    static constexpr double kHeader = 150.0;                // largeur de la colonne de gauche
    static constexpr double kRuler = 20.0;                  // hauteur de la regle
    static constexpr double kBand = 22.0;                   // V6h : bande des scenes, sous la regle
    static constexpr double kTop = kRuler + kBand;          // V6h : les pistes commencent ici
    int lastBandEntry = -2;                                 // V6h : bloc surligne au dernier dessin
    void drawSceneBand (QPainter& g) const;
    double sceneBlockAt (double x, int& entry) const;       // debut (secondes) du bloc sous x ; -1 : aucun
    static constexpr double kTrackH = 56.0;                 // hauteur par defaut d'une piste
    static constexpr double kMinTrackH = kMinHeight, kMaxTrackH = kMaxHeight;

    int trackCount() const { return (int) st.multi.size(); }
    double barSeconds() const { return 240.0 / std::max (20.0, bpmNow ? bpmNow() : bpm); }   // 4 temps
    QRectF trackRect (int track) const;                     // la piste entiere, en-tete comprise
    QRectF headerRect (int track) const;
    QRectF laneRect (int track) const;                      // la partie ligne de temps
    QRectF clipRect (int track, int index) const;
    QRectF buttonRect (int track, int which) const;         // 0 = M, 1 = S, 2 = R, 3 = FX
    QRectF resizeRect (int track) const;                    // le bas de l'en-tete : regler la hauteur
    double trackTop (int track) const;                      // les hauteurs sont reglables une a une
    double trackHeight (int track) const;
    double totalHeight() const;                             // bas de la derniere piste (a l'ecran)
    double contentHeight() const;                           // V6e : hauteur de toutes les pistes
public:
    void updateScrollBar();                                 // V6e : barre verticale si ca deborde
private:
    int trimEdgeAt (const QPointF& p, int& track, int& index) const;   // V6e : 0 gauche, 1 droite, -1
    QRectF fadeHandleRect (int track, int index, int side) const;      // V6f : 0 entree, 1 sortie
    int fadeHandleAt (const QPointF& p, int& track, int& index) const;
    void clipFades (int track, int index, double& fadeIn, double& fadeOut) const;   // tels qu'affiches
    double laneBottom() const { return height() - kHBar; }  // V6f : la barre horizontale est en dessous
    int trackAt (double y) const;
    // V6l : glisser l'en-tete d'une piste pour la deplacer
    int moveTrack = -1;                                     // piste attrapee (-1 : aucune)
    int moveTo = -1;                                        // place d'arrivee (index final)
    bool moving = false;                                    // la souris a assez bouge
    QPointF movePress;
    int moveTargetAt (double y) const;
    double timeAt (double x) const { return std::max (0.0, (x - kHeader) / pxPerSecond + scrollSeconds); }
    double xOf (double seconds) const { return kHeader + (seconds - scrollSeconds) * pxPerSecond; }
    double secondsOf (double x) const { return scrollSeconds + (x - kHeader) / pxPerSecond; }
    double snapped (double seconds) const;
    std::vector<double> barLines (double toSeconds) const;  // Song 3 : debut de chaque mesure, en secondes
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
    // V6e : defilement vertical (barre a droite, Shift + molette) et rognage par les bords
    double scrollY = 0;
    QScrollBar* vbar = nullptr;
    static constexpr double kEdge = 6.0;                    // largeur de la prise d'un bord, en pixels
    static constexpr double kMinKeep = 0.05;                // un bloc garde au moins 50 ms
    int trimTrack = -1, trimClip = -1, trimEdge = -1;       // bloc dont on tire un bord
    double trimStart = 0, trimIn = 0, trimKeep = 0;         // valeurs proposees pendant le geste
    double trimStart0 = 0, trimIn0 = 0, trimShown0 = 0;     // valeurs au debut du geste
    bool trimming (int track, int index) const { return track == trimTrack && index == trimClip; }
    // V6f : fondus et barre horizontale
    static constexpr double kHBar = 12.0;                   // hauteur de la barre horizontale
    QScrollBar* hbar = nullptr;
    int fadeTrack = -1, fadeClip = -1, fadeSide = -1;       // poignee de fondu tiree
    double fadeInNow = 0, fadeOutNow = 0;                   // valeurs proposees pendant le geste
    double fadeIn0 = 0, fadeOut0 = 0;
    bool fading (int track, int index) const { return track == fadeTrack && index == fadeClip; }
    // V6g : fader de volume et vumetre dans l'en-tete
    QRectF faderRect (int track) const;                     // vide si la piste est trop basse
    QRectF panRect (int track) const;                       // lot 3 : bouton rond de pan (a droite de FX)
    void setPanBy (int track, double dy);                   // lot 3 : glisser vers le haut = vers la droite
    QRectF meterRect (int track) const;
    void setVolumeAt (int track, double x);
    int volumeTrack = -1;                                   // fader en cours de reglage
    int panTrack = -1;                                      // lot 3 : bouton de pan en cours de reglage
    double panPressY = 0;
    int panPressValue = 64;
    bool endHeld = false, endAtSound = false;               // MA2 : END qu'on tire
    double endNow = 0;
    static double scenesEnd (const SceneBand& band, double rowSeconds);
    audio::Meters meters;                                   // F1 : les memes que dans Songs
    audio::TrackHeader header (int track) const { return { headerRect (track), true, 8, audio::showSends (st, track) }; }
    QTimer meterTimer;                                      // le vumetre redescend doucement
};
