// Fuzzy Hub — Settings : ou sont les applis, la fenetre, le profil. Tout s'applique tout de suite. Licence : GPLv3.
#pragma once

#include <QDialog>
#include <vector>

class HubWindow;

class SettingsDialog : public QDialog
{
public:
    explicit SettingsDialog (HubWindow* hub);

private:
    void refresh();
    HubWindow* window;
    std::vector<class QLabel*> places;
    std::vector<class QPushButton*> buttons, automatic;
};
