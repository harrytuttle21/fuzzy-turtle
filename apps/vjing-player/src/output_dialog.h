// Fuzzy VJing Player — les reglages de la sortie. Licence : GPLv3.
#pragma once
#include "output.h"

#include <QDialog>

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
    QLabel *help = nullptr, *none = nullptr;
};
