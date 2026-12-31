// Fuzzy VJing Player — les reglages de la sortie. Licence : GPLv3.
#pragma once
#include "output.h"

#include <QDialog>
#include <functional>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

class OutputDialog : public QDialog
{
    Q_OBJECT
public:
    OutputDialog (Output& output, Engine& engine, QWidget* parent);
    QButtonGroup* screens = nullptr;
    QButtonGroup* power = nullptr;
    QPushButton *black = nullptr, *picture = nullptr, *pattern = nullptr;
    QCheckBox *hideMouse = nullptr, *comeBack = nullptr;
    void setPicture (const QString& path);            // vide = noir
    // L'image de Panic : une copie dans le dossier de l'appli, pour qu'elle soit la meme si la cle USB ou l'original n'y est plus
    static QImage panicPicture (bool& lost);          // lost : choisie, mais introuvable
    std::function<void (const QString&)> warn;        // un message dans la fenetre principale
signals:
    void powerChosen (int p);
protected:
    void done (int r) override;
private:
    void listScreens();
    void showPower (int p);
    Output& output;
    Engine& engine;
    QVBoxLayout* screenRows = nullptr;
    QLabel *help = nullptr, *none = nullptr, *small = nullptr;
};
