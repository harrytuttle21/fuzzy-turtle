// Fuzzy Quick Audio Editor — la forme d'onde, sa regle et la bande du haut (le son entier). Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QImage>
#include <QWidget>

#include <map>
#include <set>

QString clockText (edit::Frames at, double rate, bool thousandths = true);

QColor trackColor (int);
QString partName (const edit::Part&, size_t number);   // « Part 3 » sans nom

struct FadeLine { edit::Frames a = 0, b = 0; bool out = false; int curve = 0; };     // la courbe dessinee pendant un reglage

class WaveView : public QWidget
{
    Q_OBJECT
public:
    explicit WaveView (QWidget* parent = nullptr);
    // Garde la vue et la selection. active : la piste choisie ; all : « All Tracks » (AE4b1)
    void setSong (const edit::Song&, int active = 0, bool all = false, const std::set<int>& picked = {});       // picked : les pistes choisies ensemble (id, AE5b)
    int laneCount() const { return (int) lanes.size(); }
    double laneTop (int i) const;
    double laneHeight (int i = 0) const;              // la sienne, ou la hauteur commune ; 0 = les pistes se partagent la place, entre 72 et 98 points
    // AE5a : les hauteurs. Un reglage de l'affichage : ni dans l'historique, ni dans le projet
    static constexpr int kShortest = 44, kTallest = 240;
    void setHeights (int common);                     // toutes les pistes ; 0 : automatique
    void setHeight (int lane, int height);            // celle-la seulement ; elle la garde si elle change de place
    void stretch (double by, double y = -1);          // y : le point qui ne bouge pas
    void fitHeights (bool tall);                      // toutes au plus bas, ou au plus haut ; une deuxieme fois : comme avant
    int heightsFitted() const { return squeezed; }    // 0 ; 1 : au plus bas ; 2 : au plus haut
    int commonHeight() const { return common; }
    void forgetHeights() { own.clear(); squeezed = 0; }                  // un autre montage
    // AE5a : ce que fait la souris sur le son
    enum Mode { move, range };                        // move : deplacer un son, ou la vue ; range : choisir une partie
    void setMode (Mode m) { mode_ = m; unsetCursor(); }
    Mode mode() const { return mode_; }
    int laneAt (double y) const;                      // laneCount() : sous la derniere ; -1 : au-dessus
    void setScroll (int y);                           // vers le bas, s'il y a trop de pistes
    int scrollNow() const { return scroll; }
    int scrollMost() const;
    static constexpr int kHead = 40;                  // la regle, avec plusieurs pistes
    void setFade (const FadeLine& f) { fadeLine = f; fades.clear(); update(); }
    void setFades (const std::map<int, FadeLine>& f) { fadeLine = {}; fades = f; update(); }               // une par piste (rang)
    void select (edit::Frames a, edit::Frames b);     // a == b : plus de selection
    void setCursor (edit::Frames at, bool follow = false);
    bool hasSelection() const { return selB > selA; }
    edit::Frames selectionStart() const { return selA; }
    edit::Frames selectionEnd() const { return selB; }
    edit::Frames cursorAt() const { return cursor; }

    void setDrop (edit::Frames at, const QString& words, int lane = 0) { dropPlace = at; dropWords = words; dropTo = lane; update(); }       // -1 : rien au-dessus
    edit::Frames dropAt() const { return dropPlace; }
    int dropLane() const { return dropTo; }
    void reveal (edit::Frames a, edit::Frames b);     // montre cette zone, si elle est cachee

    // AE4a : la prise en cours, dessinee par-dessus a partir de `at` ; frames < 0 : plus de prise. Les listes restent a l'appelant
    void setTake (edit::Frames at, edit::Frames frames, double rate, const std::vector<float>* low, const std::vector<float>* high);

    double viewFrom() const { return from; }
    double framesPerPixel() const { return per; }
    double zoomed() const;                            // 0 : tout se voit ; 1 : au plus pres
    void setZoomed (double);
    int timeRoom() const;                             // ce qui depasse, en points : la barre du bas
    int timePlace() const { return (int) std::min (1e9, from / per); }
    void setTimePlace (int x) { setView (x * per, per); }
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
    void touched();                                   // tout clic dans les ondes (AE7a1 : Backspace efface alors le son choisi)
    void laneChosen (int);                            // un clic sur une autre piste
    void laneScroll (int by);
    void heightsChanged();
    void clipMoved (int part, int lane, edit::Frames at);               // glisse par son nom ; lane == laneCount() : une piste neuve
    // AE2a : les parties (bande au-dessus de l'onde) et les reperes
    void splitMoved (edit::Frames from, edit::Frames to);
    void markerMoved (int index, edit::Frames to);
    void renamePart (int index);
    void renameMarker (int index);
    void partMenu (int index, edit::Frames split, QPoint where);        // split : la separation visee, 0 = aucune
    void markerMenu (int index, QPoint where);
    void emptyMenu (int lane, edit::Frames at, QPoint where);           // clic droit dans un vide ; lane == laneCount() : sous les pistes

protected:
    void contextMenuEvent (QContextMenuEvent*) override;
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
    void extend (edit::Frames to);
    int edgeAt (double x) const;                      // 1 : debut de la selection, 2 : fin
    int top() const;                                  // ou commence l'onde : sous la regle, et sous la bande des parties s'il y en a
    int partAt (double x) const;
    int splitAt (double x) const;                     // numero de la partie qui commence a ce trait, 0 = aucun
    QRectF flag (size_t marker) const;
    int markerAt (QPointF) const;
    struct Lane
    {
        edit::Sound sound;
        std::vector<edit::Part> parts;
        std::vector<edit::Clip> clips;
        std::unique_ptr<audio::Reader> reader;
        std::vector<audio::Column> cache;
        bool stale = true, quiet = false, picked = false;
        QString name;
        int color = 0, id = 0;
    };
    std::vector<Lane> lanes = std::vector<Lane> (1);
    int active = 0, scroll = 0, dropTo = 0;
    bool mixing = false, all = false;
    const edit::Sound& sound() const { return lanes[(size_t) active].sound; }
    const std::vector<edit::Part>& parts() const { return lanes[(size_t) active].parts; }
    std::vector<edit::Marker> markers;
    double rate = 44100;
    int ruler() const { return mixing ? kHead : 28; }
    edit::Frames limit() const { return mixing ? total() : length; }  // plusieurs pistes : on peut poser un son apres la fin
    void refreshLanes() { for (Lane& l : lanes) l.stale = true; }
    void drawTake (QPainter&, double h);
    void drawFade (QPainter&, double h, const FadeLine&);
    void drawLanes (QPainter&);
    edit::Frames snapped (edit::Frames start, edit::Frames size) const; // colle aux bords voisins, au curseur, aux reperes
    int dragClip = -1, clipLane = 0;
    Mode mode_ = move;
    bool body = false, panning = false, shifted = false;                // tenu par le son et pas par son nom ; la vue glisse ; Shift : une partie, meme en mode move
    QPointF panned;
    std::map<int, int> own, ownBefore;                // par numero (id) de piste
    int common = 0, commonBefore = 0, squeezed = 0;
    double base() const;
    void heightsDone();
    edit::Frames clipGrab = 0, clipTo = 0;
    int tagAt (QPointF) const;                        // le nom d'un son, dans la piste choisie : numero de la partie, ou -1
    int dragSplit = 0, dragMarker = -1;               // ce qu'on tient
    double dragX = 0;
    edit::Frames length = 0;
    double from = 0, per = 1;
    bool fitted = true;                               // tout est affiche : le reste si la fenetre grandit
    edit::Frames selA = 0, selB = 0, cursor = 0, anchor = 0;
    FadeLine fadeLine;
    std::map<int, FadeLine> fades;
    edit::Frames total() const { const edit::Frames most = mixing ? length + std::max (length / 20, (edit::Frames) (rate * 5)) : length; return takeFrames < 0 ? most : std::max (most, takeAt + takeLong + (edit::Frames) (rate * 2)); }
    edit::Frames takeAt = 0, takeFrames = -1, takeLong = 0;           // takeLong : a la frequence du montage
    double takeRate = 44100;
    const std::vector<float> *takeLow = nullptr, *takeHigh = nullptr;
    edit::Frames dropPlace = -1;
    QString dropWords;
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
