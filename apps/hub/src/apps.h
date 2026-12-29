// Fuzzy Hub — les applis de la suite : ou elles sont, sont-elles ouvertes, les ouvrir ; les projets recents. Licence : GPLv3.
#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

namespace hub
{
struct App
{
    const char* id;                                  // garde dans les reglages : ne jamais le changer
    const char* name;
    const char* what;                                // une ligne, sous le nom
    QStringList files;                               // noms possibles : « Nom.app » sur Mac, un programme sous Linux
};
const std::vector<App>& apps();                      // celles qui existent
const QStringList& comingApps();                     // prevues, pas encore pretes

QStringList folders();                               // Applications, puis Applications du dossier personnel
QString chosenPlace (const App& a);                  // montree a la main (Locate...) ; vide : non
void setPlace (const App& a, const QString& path);   // vide : chercher de nouveau tout seul
QString locate (const App& a);                       // vide : introuvable

// Les programmes ouverts en ce moment (leur chemin complet)
QStringList runningPrograms();
bool isRunning (const QString& place, const QStringList& programs);
// Une appli ouverte d'ailleurs que de la place connue (le dossier de compilation...) : sa place ; vide : non
QString runningPlace (const App& a, const QStringList& programs);
QString versionOf (const QString& place);            // Info.plist d'une appli du Mac ; vide : inconnue

// Ouvre, ou met devant si elle l'est deja. done (vide = parti, sinon la raison)
void open (const QString& place, const QStringList& arguments, std::function<void (const QString& error)> done);

struct Project
{
    QString name, file;                              // file : le project.json du dossier NOM.fuzzy
    QDateTime saved;
};
std::vector<Project> recentProjects();               // DAW Pulses, le dernier ouvert en premier ; lu, jamais ecrit
QString whenText (const QDateTime& t, const QDateTime& now);
void showInFolder (const QString& file);             // le dossier du projet, dans le Finder

struct Machine
{
    QString chip;
    int cores = 0;
    double memoryGB = 0;
    bool arm = false, mac = false;
};
Machine machine();
enum Profile { Light, Standard, Pro };
Profile profileOf (const Machine& m);
QString profileName (Profile p);
Profile profile();                                   // le choix de Settings, sinon profileOf
}
