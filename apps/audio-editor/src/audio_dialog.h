// Fuzzy Quick Audio Editor — AE4a : les reglages audio (sortie, entree, canaux). Chaque choix sert tout de suite. Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QDialog>

class QButtonGroup;
class QComboBox;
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
    QPushButton *test = nullptr, *check = nullptr;
    QProgressBar* level = nullptr;
    QLabel *decibels = nullptr, *card = nullptr;

private:
    void fillPairs();
    void fillChannels();
    void applyOutput();
    void applyInput();
    void listen (bool);
    void tick();
    audio::Player& player;
    double held = 0;
    int silent = 0;
};

// Le niveau d'entree : une barre verte, orange pres de la limite, rouge si ca sature
void showLevel (QProgressBar*, QLabel*, double peak);
QProgressBar* levelBar (QWidget* parent);
