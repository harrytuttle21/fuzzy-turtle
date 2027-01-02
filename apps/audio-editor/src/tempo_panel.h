// Fuzzy Quick Audio Editor — AE4c : tempo, mesure, metronome et decompte (le petit panneau sous « 120 BPM »). Licence : GPLv3.
#pragma once
#include <QElapsedTimer>
#include <QFrame>

#include <functional>
#include <vector>

class QButtonGroup;
class QDoubleSpinBox;
class QPushButton;
class QSlider;

struct ClickSettings                                  // retenus par l'appli ; le tempo et la mesure sont dans le projet
{
    bool on = false, always = false;
    int bars = 1;                                     // decompte : 0, 1 ou 2 mesures (5a : seulement si le metronome est allume)
    double volume = 0.6;
    int out = 0;                                      // sa sortie, comme edit::Track::out (AE7b, 2a)
    static ClickSettings load();
    void save() const;
};

class TempoPanel : public QFrame
{
    Q_OBJECT
public:
    explicit TempoPanel (QWidget* parent);
    void show_ (double bpm, int time, const ClickSettings&);
    void tapAt (qint64 ms);                           // Tap : la moyenne des derniers coups
    QDoubleSpinBox* tempo = nullptr;
    QPushButton* tap = nullptr;
    QButtonGroup *times = nullptr, *bars = nullptr, *when = nullptr;
    QSlider* volume = nullptr;
    QPushButton* out = nullptr;
    std::function<QString (int out)> outName;

signals:
    void outWanted (QPoint);
    void tempoChanged (double);
    void timeChanged (int);
    void clickChanged (int bars, bool always, double volume);

private:
    std::vector<qint64> taps;
    QElapsedTimer age;
};
