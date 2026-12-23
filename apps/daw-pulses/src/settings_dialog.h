// Fuzzy John DAW Pulses — fenetre Settings (pour commencer : Audio).
// Licence : GPLv3.
#pragma once
#include <QDialog>

class EngineLink;
class QComboBox;
class QLabel;
class QTabWidget;

bool fxTailsRingOut();                            // V6u : reglage FX tails (Ring out par defaut)

bool keepLoopsOnOpen();                           // V6y11 : boucles gardees quand un projet s'ouvre (non par defaut)

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog (EngineLink& engine, QWidget* parent = nullptr);
    void showPage (int index);                    // 0 Audio, 1 MIDI, 2 Colors, 3 Keys (menu Settings)
    void showPage (const QString& title);
    void addPage (QWidget* page, const QString& title, int at = -1);   // pages construites par la fenetre principale
    void openToFit();                             // 23/12 : assez grande pour tout lire ; ensuite, la taille choisie
    QLabel* engineStatus = nullptr;               // lot 5 : etat du moteur (rempli par la fenetre principale)

protected:
    void done (int result) override;              // garde la taille

private:
    QSize sizeToFit() const;
    void refresh();                               // listes et valeurs envoyees par le moteur
    void apply();

    EngineLink& engine;
    QComboBox* output = nullptr;
    QComboBox* input = nullptr;
    QComboBox* rate = nullptr;
    QComboBox* buffer = nullptr;
    QComboBox* fxTails = nullptr;                 // V6u : FX tails Ring out / Cut
    QComboBox* projectLoops = nullptr;            // V6y11 : Stop / Keep playing
    QLabel* info = nullptr;
    QTabWidget* tabs = nullptr;
};
