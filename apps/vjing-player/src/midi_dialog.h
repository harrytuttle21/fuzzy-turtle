// Fuzzy VJing Player — les reglages MIDI : appareils ecoutes, notes des clips, commandes apprises ; et le voile de l'apprentissage. Licence : GPLv3.
#pragma once
#include "midi.h"

#include <QDialog>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QVBoxLayout;
class VjWindow;

class MidiDialog : public QDialog
{
    Q_OBJECT
public:
    MidiDialog (VjWindow& window);
    void heard (const midi::Message& m, const QString& does);        // montre ce qui arrive, pour comprendre
    void listLearned();
    void listDevices();
    void showClock();
    QList<QCheckBox*> devices;
    QCheckBox* notes = nullptr;
    QSpinBox* first = nullptr;
    QCheckBox *group = nullptr, *clock = nullptr;
    QComboBox* channel = nullptr;
    QListWidget* learned = nullptr;
    QPushButton *forget = nullptr, *forgetAll = nullptr, *learn = nullptr;
    QLabel *last = nullptr, *none = nullptr, *clockInfo = nullptr;
private:
    VjWindow& w;
    QVBoxLayout* rows = nullptr;
};

// Pose sur la fenetre pendant l'apprentissage : entoure ce qui peut s'apprendre, dit ce qui l'est deja, et prend les clics
class LearnOverlay : public QWidget
{
public:
    LearnOverlay (VjWindow& window, QWidget* page);
    std::function<void (QPoint)> elsewhere;           // un clic a cote : les boutons A et B des effets marchent encore
protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
private:
    VjWindow& w;
};
