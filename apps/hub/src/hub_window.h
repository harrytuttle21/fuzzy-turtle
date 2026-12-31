// Fuzzy Hub — la fenetre : la grille des applis, les projets recents, la machine. Licence : GPLv3.
#pragma once

#include "../../daw-pulses/src/system_stats.h"
#include "apps.h"
#include "daw_link.h"

#include <fuzzy/look.h>

#include <QAbstractButton>
#include <QElapsedTimer>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>

#include <vector>

// Une appli de la grille
class AppCard : public QAbstractButton
{
public:
    enum State { Missing, Installed, Opening, Running };
    AppCard (const hub::App& app, QWidget* parent);

    const hub::App& app;
    QString place;                                   // vide : introuvable
    State state = Missing;
    QElapsedTimer opened;                            // depuis le clic (Opening)
    void show (State s);
    QString stateText() const;
    QString actionText() const;

protected:
    void paintEvent (QPaintEvent*) override;
    void keyPressEvent (QKeyEvent*) override;
    bool event (QEvent*) override;

private:
    QPixmap icon;
};

// Un projet recent : clic = l'ouvrir ; clic droit = montrer son dossier
class ProjectRow : public QAbstractButton
{
public:
    ProjectRow (const hub::Project& p, QWidget* parent);
    const hub::Project project;
    std::function<void()> reveal;
    void fillMenu (class QMenu& menu);

protected:
    void paintEvent (QPaintEvent*) override;
    void keyPressEvent (QKeyEvent*) override;
    bool event (QEvent*) override;

private:
    QPixmap icon;
};

// Processeur ou memoire : orange, rouge au-dela de 90 %
class Gauge : public QWidget
{
public:
    Gauge (const QString& name, QWidget* parent);
    void set (double percent);
    double value() const { return now; }

protected:
    void paintEvent (QPaintEvent*) override;

private:
    QString name;
    double now = 0;
};

class HubWindow : public QMainWindow
{
public:
    HubWindow();

    void refreshApps();                              // ou elles sont, lesquelles sont ouvertes
    void refreshProjects();
    void refreshMachine();
    void press (AppCard* card);
    void openProject (const hub::Project& p);        // HUB2 : dans DAW Pulses, ouverte ou non
    void locateApp (const hub::App& a);              // « Locate... » : choisir l'appli a la main
    void openSettings();
    void openAbout();
    void applySettings();                            // apres Settings : applis pas pretes, profil
    // TH1 : le theme du Hub, et celui des applis reglees sur « Same as Fuzzy Hub » (Choice::hub : le meme que le Hub)
    static fuzzy::theme::Choice themeChoice();
    static fuzzy::theme::Choice appsChoice();
    void applyTheme();                               // apres un choix : le Hub change, et le fichier commun
    void say (const QString& text);                  // une ligne en haut, effacee apres 6 s

    // Pour les tests : ce que fait vraiment le systeme
    std::function<QStringList()> programs = hub::runningPrograms;
    std::function<void (const QString&, const QStringList&, std::function<void (const QString&)>)> launch = hub::open;
    std::function<QString (const hub::App&)> choose;
    std::function<void (const QString&)> reveal = hub::showInFolder;

    std::vector<AppCard*> cards;
    std::vector<ProjectRow*> rows;
    QLabel* message = nullptr;
    QLabel* chip = nullptr;
    QLabel* profile = nullptr;
    QLabel* disk = nullptr;
    QWidget* coming = nullptr;
    Gauge* cpu = nullptr;
    Gauge* ram = nullptr;
    static constexpr const char* kDawNeeded = "0.9.34";   // la premiere qui sait recevoir un projet
    static constexpr int kPatience = 20000;          // ms : au-dela, l'appli ne s'est pas ouverte

protected:
    void changeEvent (QEvent*) override;
    void closeEvent (QCloseEvent*) override;

private:
    QWidget* buildTop();
    QWidget* buildApps();
    QWidget* buildProjects();
    QWidget* buildBottom();
    void tick();
    void launchCard (AppCard* card, const QStringList& arguments);

    QWidget* projectList = nullptr;
    SystemStats stats;
    DawLink daw { this };
    QTimer timer, clearMessage;
    int turns = 0;
};
