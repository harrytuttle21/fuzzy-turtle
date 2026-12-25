// Fuzzy John DAW Pulses — Transpose Notes (T1, 25/12) : decaler les notes enregistrees de tous les patterns d'un ou de
// plusieurs groupes, pour changer un morceau de tonalite. La fenetre ne change rien elle-meme : elle rend un plan
// (MainWindow::transposeGroups l'applique, en un seul Undo). Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QDialog>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

struct TransposePlan
{
    int step = 0;                                    // demi-tons
    QList<int> groups;                               // les groupes choisis
    std::array<bool, session::kGroups * 16> moves {};     // les sons deplaces
    std::array<int, session::kGroups * 16> keepBelow {};  // notes sous celle-ci : pas touchees (touches de fonction) ; 0 : aucune
    bool root = true;                                // la Root de ces groupes suit
};

class TransposeDialog : public QDialog
{
    Q_OBJECT
public:
    TransposeDialog (const seq::Sequencer& sequencer, const session::State& state, const QList<int>& groups,
                     std::function<QString (int group, int sound)> nameOf, QWidget* parent = nullptr);
    TransposePlan plan() const;
    // Coche au depart ? Non pour les batteries : synthes de batterie, samples d'un kit, samples joues sur une ou deux notes
    static bool movesByDefault (const session::State& state, int group, int sound, const seq::NoteUse& use);
    static bool movesNow (const session::State& state, int group, int sound, const seq::NoteUse& use);   // le choix garde, sinon le depart

    QSpinBox* step = nullptr;
    QComboBox *from = nullptr, *to = nullptr;
    std::array<QPushButton*, session::kGroups> groupButtons {};
    QPushButton* all = nullptr;
    QTableWidget* table = nullptr;                   // une ligne par son qui a des notes
    QCheckBox* root = nullptr;
    QLabel* info = nullptr;
    QPushButton* ok = nullptr;

private:
    void fill();                                     // les sons des groupes choisis
    void refresh();                                  // combien de notes, ou pourquoi c'est impossible
    void keyChanged();
    const seq::Sequencer& sequencer;
    const session::State& state;
    std::function<QString (int, int)> nameOf;
    std::array<std::array<seq::NoteUse, 16>, session::kGroups> use {};
    std::array<bool, session::kGroups * 16> moves {};
    std::array<int, session::kGroups * 16> keep {};
    bool filling = false;
};
