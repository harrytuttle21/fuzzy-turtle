// Fuzzy Quick Audio Editor — AE4c : le panneau des effets d'une piste, d'un son seul ou du Master : quatre emplacements, et les
// reglages de celui qu'on a choisi. Licence : GPLv3.
#pragma once
#include "song.h"

#include <QPushButton>

#include <functional>

class QGridLayout;
class QLabel;

QString effectName (const std::string& kind);         // « Reverb »
edit::Effect freshEffect (const std::string& kind, int id);

class FxSlot : public QPushButton                     // se glisse sur un autre pour changer l'ordre
{
    Q_OBJECT
public:
    using QPushButton::QPushButton;

signals:
    void dropped (QPoint global);

protected:
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;

private:
    QPoint from;
    bool dragging = false;
};

class FxPanel : public QWidget
{
    Q_OBJECT
public:
    explicit FxPanel (QWidget* parent = nullptr);
    // who : le nom affiche ; track : la piste reglee (-1 : le Master)
    void show_ (const edit::Song&, int track);
    int chosen() const { return slot; }
    void choose (int);
    void addMenu (QPoint);
    std::vector<FxSlot*> slots_;
    QPushButton *preset = nullptr, *key = nullptr, *bypass = nullptr, *drop = nullptr, *close = nullptr;
    struct Knob { int param = 0; QWidget* set = nullptr; QLabel* value = nullptr; };           // set : un curseur, ou un bouton a deux etats
    std::vector<Knob> knobs;
    void pickPreset (int);
    std::function<int (QWidget* near, const QStringList&, int now)> menu;                      // rend le rang choisi, -1 : rien (remplace par les tests)

signals:
    void added (const QString& kind);
    void removed (int slot);
    void moved (int from, int to);
    void moving (int slot, const edit::Effect&);      // pendant le geste : s'entend, sans etre dans l'historique
    void changed (int slot, const edit::Effect&, const QString& what);
    void closed();

protected:
    void paintEvent (QPaintEvent*) override;
    bool eventFilter (QObject*, QEvent*) override;

private:
    void build();                                     // les reglages de l'effet choisi
    void values();
    const edit::Effect* now() const { return slot >= 0 && slot < (int) list.size() ? &list[(size_t) slot] : nullptr; }
    void turn (int knob);
    std::vector<edit::Effect> list;
    std::vector<std::pair<int, QString>> tracks;      // qui peut commander un side-chain : id, nom
    int slot = 0, track = -2, built = 0;
    int shade = 0;                                    // le numero de sa couleur (-1 : le Master)
    QLabel *title = nullptr, *name = nullptr, *hint = nullptr;
    QWidget* area = nullptr;
    QGridLayout* grid = nullptr;
};
