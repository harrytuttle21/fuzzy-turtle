// Fuzzy Quick Audio Editor — AE7a : la vue Mixer : une voie verticale par piste, et le Master a droite, toujours visible. Elle prend la
// place des ondes, ou va dans sa propre fenetre (editor_window.cpp, placeMixer). Licence : GPLv3.
#pragma once
#include "tracks_panel.h"

#include <functional>

#include <QWheelEvent>
#include <QWidget>

class QGridLayout;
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

QColor busColor (size_t bus);

// Une barre a tirer : combien la piste envoie a ce bus, de 0 a 100 % (AE7b). Un simple clic ne change rien
class SendBar : public QWidget
{
    Q_OBJECT
public:
    SendBar (size_t bus, QWidget* parent);
    void show_ (float amount, const QString& busName);
    float amount() const { return now; }

signals:
    void moving (float);
    void moved (float);

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent* e) override { e->ignore(); }

private:
    const size_t bus;
    float now = 0, from = 0;
    double pressedX = 0;
    bool held = false, turned = false;
    QString name;
};

class MixerStrip : public QWidget
{
    Q_OBJECT
public:
    enum Kind { aTrack, aBus, theMaster };
    MixerStrip (Kind, QWidget* parent, size_t bus = 0);
    void show_ (const edit::Track&, bool active, bool one, bool armed, int open, bool picked, bool aimed);                   // aimed : Backspace la supprime ; open : la case dont les reglages sont montres, -1 : aucune
    void showMaster (const edit::Song&, int open);
    void showBus (const edit::Bus&, int open);
    void showSends (const edit::Track&, const std::array<edit::Bus, edit::kBuses>&, bool seen);               // seen : les bus sont montres
    void showOut (const QString& words, const QString& tip, bool other, bool missing);
    void showEffects (const std::vector<edit::Effect>&, int open);
    QPushButton *arm = nullptr, *mute = nullptr, *solo = nullptr;
    QSlider *volume = nullptr, *pan = nullptr;
    QLabel* value = nullptr;
    TallMeter* meter = nullptr;
    std::vector<QPushButton*> slots_;
    std::vector<SendBar*> sends;
    QPushButton* out = nullptr;                       // la sortie (AE7b)
    QString name;

signals:
    void chosen (Qt::KeyboardModifiers);
    void rename();
    void menu (QPoint);
    void armed (bool);
    void muted (bool);
    void soloed (bool);
    void slotClicked (int);                           // une case d'effet, pleine ou vide
    void sending (int bus, float amount);             // pendant le geste
    void sent (int bus, float amount);
    void outWanted();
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
    void arrange();                                   // basse : les envois sur deux colonnes, sans la case Out
    const Kind kind;
    const bool whole;                                 // le Master
    const size_t bus;
    QWidget* sendBox = nullptr;
    QGridLayout* sendGrid = nullptr;
    int packed = -1;
    int shade = 0;
    bool active = false, picked = false, aimed = false;
    double db = 0, side = 0;                          // les valeurs exactes ; le curseur arrondit
};

class MixerPanel : public QWidget
{
    Q_OBJECT
public:
    explicit MixerPanel (QWidget* parent = nullptr);
    // fx : la piste dont les effets sont montres (-1 : le Master, -2 : aucune, -10 : Bus 1, -11 : Bus 2...), slot : la case
    void setSong (const edit::Song&, int active, int armed, const std::set<int>& picked, bool aimed, int fx, int slot);
    void showMeters (const std::vector<std::pair<float, float>>& tracks, const std::vector<std::pair<float, float>>& buses_, float left, float right, const QString& words);
    void setDetached (bool);
    void setBuses (bool seen);
    bool busesSeen() const { return seenBuses; }
    // Le nom d'une sortie, et si elle manque a la carte (donne par la fenetre)
    struct OutName { QString words, tip; bool other = false, missing = false; };
    std::function<OutName (int out, bool master)> outName;
    void hold (QWidget*);                             // le panneau des effets, en bas (6a)
    std::vector<MixerStrip*> strips, buses;
    MixerStrip* master = nullptr;
    QPushButton *waves = nullptr, *here = nullptr, *add = nullptr, *detach = nullptr, *busButton = nullptr;
    QLabel* loud = nullptr;
    QScrollArea* room = nullptr;

signals:
    void made (MixerStrip*, int index);
    void wavesWanted();
    void addWanted();
    void detachWanted();
    void busesWanted (bool);

protected:
    void paintEvent (QPaintEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

private:
    QWidget *rack = nullptr, *busBox = nullptr;
    bool seenBuses = true;
    QHBoxLayout* row = nullptr;
    QVBoxLayout* col = nullptr;
    int seen = -1;
};
