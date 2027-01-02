// Fuzzy Quick Audio Editor — AE4c : le panneau des effets d'une piste, d'un son seul ou du Master : quatre emplacements, et les
// reglages de celui qu'on a choisi. Licence : GPLv3.
#pragma once
#include "song.h"

#include <QPushButton>

#include <functional>

class QGridLayout;
class QLabel;
class QTimer;

QString effectName (const std::string& kind);         // « Reverb »
QString effectName (const edit::Effect&);              // ou le nom du plugin
std::vector<std::string> fuzzyEffects();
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
    // who : le nom affiche ; track : la piste reglee (-1 : le Master, -10 : Bus 1, -11 : Bus 2...)
    void show_ (const edit::Song&, int track);
    int chosen() const { return slot; }
    void choose (int);
    std::function<void (QWidget* near)> pick;         // ouvre la liste des effets
    void adding();                                    // le prochain ajoute sera choisi
    std::vector<FxSlot*> slots_;
    QPushButton *preset = nullptr, *key = nullptr, *bypass = nullptr, *drop = nullptr, *close = nullptr, *window = nullptr, *retry = nullptr, *other = nullptr;
    struct Knob { int param = 0; QWidget* set = nullptr; QLabel* value = nullptr; };           // set : un curseur, ou un bouton a deux etats
    std::vector<Knob> knobs;
    void pickPreset (int);
    std::function<int (QWidget* near, const QStringList&, int now)> menu;                      // rend le rang choisi, -1 : rien (remplace par les tests)

signals:
    void slotChosen();                                // une autre case est choisie (AE7a)
    void windowWanted (int effect);                   // AE6a : la fenetre du plugin
    void twinWanted (int effect);                     // AE6b : le meme, dans l'autre format
    void retryWanted (int effect);                    // plante (6a), ou pas ouvert
    void pluginTurned();                              // un de ses reglages a bouge ici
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
    void pluginArea();                                // 4a : ses 8 premiers reglages, ou ce qui ne va pas
    void pluginValues();
    QTimer* follow = nullptr;
    int builtState = -1;
    bool partial = false;                             // le plugin etait occupe (sa fenetre s'ouvre) : on redemandera
    const edit::Effect* now() const { return slot >= 0 && slot < (int) list.size() ? &list[(size_t) slot] : nullptr; }
    void turn (int knob);
    std::vector<edit::Effect> list;
    std::vector<std::pair<int, QString>> tracks;      // qui peut commander un side-chain : id, nom
    int slot = 0, track = -2, built = 0;
    int shade = 0;                                    // le numero de sa couleur (-1 : le Master ; un bus : comme track)
    QLabel *title = nullptr, *name = nullptr, *hint = nullptr;
    QWidget* area = nullptr;
    QGridLayout* grid = nullptr;
};
