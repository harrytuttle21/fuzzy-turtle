// Fuzzy Quick Audio Editor — AE4a : les reglages audio (sortie, entree, canaux). Chaque choix sert tout de suite. Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QDialog>
#include <QTemporaryDir>

#include <functional>
#include <memory>

class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;

class AudioDialog : public QDialog
{
    Q_OBJECT
public:
    AudioDialog (audio::Player&, QWidget* parent);
    ~AudioDialog() override;
    static void load (audio::Player&);                // au lancement
    static QString summary (audio::Player&);          // « In: … · Out: … »

    QComboBox *output = nullptr, *pair = nullptr, *input = nullptr, *channel = nullptr;
    QButtonGroup* wide = nullptr;
    QPushButton *test = nullptr, *check = nullptr, *measure = nullptr;
    QDoubleSpinBox* align = nullptr;                  // AE4b2 : ms ; retenu pour chaque couple entree / sortie
    std::function<bool (const QString&)> ready;       // le cable est-il branche ? (remplace par les tests)
    void measureNow();
    QProgressBar* level = nullptr;
    QLabel *decibels = nullptr, *card = nullptr;

private:
    void fillPairs();
    void fillChannels();
    void applyOutput();
    void applyInput();
    void listen (bool);
    void tick();
    void measured();
    void showAlignment();
    std::unique_ptr<QTemporaryDir> place;             // une mesure est en cours
    bool monitored = false;
    audio::Player& player;
    double held = 0;
    int silent = 0;
};

// Le niveau d'entree : une barre verte, orange pres de la limite, rouge si ca sature
void showLevel (QProgressBar*, QLabel*, double peak);
QProgressBar* levelBar (QWidget* parent);
