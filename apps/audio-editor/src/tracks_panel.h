// Fuzzy Quick Audio Editor — AE4b1 : la tete des pistes (nom, Mute, Solo, volume, pan) et la ligne du Master. Licence : GPLv3.
#pragma once
#include "wave_view.h"

#include <QWidget>

#include <set>

class QLabel;
class QPushButton;
class QSlider;

QString decibelText (double db);                      // « -3.5 dB », « Silent »
QColor aimColor();                                    // le fond des pistes que Backspace supprime
QString panName (double pan);                         // « Center », « 30 L »

class TrackHead : public QWidget
{
    Q_OBJECT
public:
    explicit TrackHead (QWidget* parent);
    void show_ (const edit::Track&, bool active, bool one, bool armed, bool open, bool picked = false, bool aimed = false);            // aimed : Backspace la supprime (AE7a1) ; open : ses effets sont montres ; one : la seule piste
    QPushButton *arm = nullptr, *mute = nullptr, *solo = nullptr, *fx = nullptr;
    QSlider *volume = nullptr, *pan = nullptr;
    QString name;

signals:
    void chosen (Qt::KeyboardModifiers);              // Cmd ou Shift : plusieurs pistes (AE5b)
    void rename();
    void menu (QPoint);
    void armed (bool);
    void muted (bool);
    void soloed (bool);
    void effects();
    void resized (int height);                        // tire par le bas
    void moving (double db, double pan);              // pendant le geste : s'entend, sans etre dans l'historique
    void moved (double db, double pan);               // le geste est fini

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void leaveEvent (QEvent*) override { setEdge (false); }
    void resizeEvent (QResizeEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

private:
    void changed (QSlider*);
    int shade = 0;                                    // le numero de sa couleur
    bool active = false, picked = false, aimed = false, edge = false, pulling = false;
    std::vector<QWidget*> below;                      // volume et pan : caches quand la piste est trop basse
    void setEdge (bool);
};

// Les tetes, a la meme hauteur que les pistes de l'onde
class TrackHeads : public QWidget
{
    Q_OBJECT
public:
    TrackHeads (WaveView&, QWidget* top, QWidget* parent = nullptr);   // top : « + Track » et « All Tracks », a hauteur de la regle
    void setSong (const edit::Song&, int active, int armed, bool open, const std::set<int>& picked = {}, bool aimed = false);                // armed : le numero (id) de la piste armee, 0 = aucune
    std::vector<TrackHead*> heads;

signals:
    void made (TrackHead*, int index);                // une tete neuve, a relier

protected:
    void resizeEvent (QResizeEvent*) override { place(); }
    void wheelEvent (QWheelEvent*) override;

public slots:
    void place();

private:
    WaveView& wave;
    QWidget *top, *area;
};

class MasterStrip : public QWidget
{
    Q_OBJECT
public:
    explicit MasterStrip (QWidget* parent = nullptr);
    void setLevel (double db);
    void setEffects (int count, bool open);
    QPushButton* fx = nullptr;
    void showMeter (float left, float right, double lufs, bool playing);
    void restart();                                   // Play : crete et niveau repartent de zero
    QSlider* volume = nullptr;
    QLabel *value = nullptr, *peak = nullptr, *loudness = nullptr;

signals:
    void moving (double db);
    void moved (double db);

protected:
    void paintEvent (QPaintEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

public:
    QString words() const;                            // crete et niveau percu, pour la vue Mixer

private:
    QWidget* meter = nullptr;
    double held[2] { 0, 0 }, top = 0;
};
