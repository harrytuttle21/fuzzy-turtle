// Fuzzy Quick Audio Editor — AE7a : la vue Mixer : une voie verticale par piste, et le Master a droite, toujours visible. Elle prend la
// place des ondes, ou va dans sa propre fenetre (editor_window.cpp, placeMixer). Licence : GPLv3.
#pragma once
#include "tracks_panel.h"

#include <QWidget>

class QHBoxLayout;
class QScrollArea;
class QVBoxLayout;

// Le fader : plus de course pres de 0 dB, comme sur une table. place : 0 en bas, 1 en haut
double faderPlace (double db);
double faderLevel (double place);

class TallMeter : public QWidget                      // gauche et droite, cote a cote
{
public:
    using QWidget::QWidget;
    void show_ (float left, float right);             // les cretes depuis la derniere fois ; redescend doucement
    double level (int side) const { return held[side]; }

protected:
    void paintEvent (QPaintEvent*) override;

private:
    double held[2] { 0, 0 };
};

class MixerStrip : public QWidget
{
    Q_OBJECT
public:
    MixerStrip (bool master, QWidget* parent);
    void show_ (const edit::Track&, bool active, bool one, bool armed, int open, bool picked, bool aimed);                   // aimed : Backspace la supprime ; open : la case dont les reglages sont montres, -1 : aucune
    void showMaster (const edit::Song&, int open);
    void showEffects (const std::vector<edit::Effect>&, int open);
    QPushButton *arm = nullptr, *mute = nullptr, *solo = nullptr;
    QSlider *volume = nullptr, *pan = nullptr;
    QLabel* value = nullptr;
    TallMeter* meter = nullptr;
    std::vector<QPushButton*> slots_;
    QString name;

signals:
    void chosen (Qt::KeyboardModifiers);
    void rename();
    void menu (QPoint);
    void armed (bool);
    void muted (bool);
    void soloed (bool);
    void slotClicked (int);                           // une case d'effet, pleine ou vide
    void moving (double db, double pan);
    void moved (double db, double pan);

protected:
    void paintEvent (QPaintEvent*) override;
    void resizeEvent (QResizeEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

private:
    void changed (QSlider*);
    void setLevel (double db, double side);
    const bool whole;                                 // le Master
    int shade = 0;
    bool active = false, picked = false, aimed = false;
    double db = 0, side = 0;                          // les valeurs exactes ; le curseur arrondit
};

class MixerPanel : public QWidget
{
    Q_OBJECT
public:
    explicit MixerPanel (QWidget* parent = nullptr);
    // fx : la piste dont les effets sont montres (-1 : le Master, -2 : aucune), slot : la case
    void setSong (const edit::Song&, int active, int armed, const std::set<int>& picked, bool aimed, int fx, int slot);
    void showMeters (const std::vector<std::pair<float, float>>& tracks, float left, float right, const QString& words);
    void setDetached (bool);
    void hold (QWidget*);                             // le panneau des effets, en bas (6a)
    std::vector<MixerStrip*> strips;
    MixerStrip* master = nullptr;
    QPushButton *waves = nullptr, *here = nullptr, *add = nullptr, *detach = nullptr;
    QLabel* loud = nullptr;
    QScrollArea* room = nullptr;

signals:
    void made (MixerStrip*, int index);
    void wavesWanted();
    void addWanted();
    void detachWanted();

protected:
    void paintEvent (QPaintEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

private:
    QWidget* rack = nullptr;
    QHBoxLayout* row = nullptr;
    QVBoxLayout* col = nullptr;
    int seen = -1;
};
