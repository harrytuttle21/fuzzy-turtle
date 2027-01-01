// Fuzzy DAW Pulses — Setlist (SL1, 31/12) : les titres d'un concert, dans l'ordre. Un petit fichier par setlist :
// PROJETS/Setlists/NOM.fzsetlist (JSON). Les projets restent ou ils sont ; chemins relatifs dans le dossier des projets, pour
// passer d'un ordinateur a l'autre. Et les changements faits sur scene (choix 5a), gardes dans NOM.fuzzy/stage. Licence : GPLv3.
#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <vector>

class Setlist
{
public:
    struct Title
    {
        QString name, folder;                         // ORBIT, .../ORBIT.fuzzy
        bool played = false;                          // pendant cette seance (pas enregistre)
        QString file() const { return folder + "/project.json"; }
        bool found() const;
    };
    QString name, file;                               // file vide : pas de setlist
    std::vector<Title> titles;
    int at = -1;                                      // le titre ouvert (-1 : aucun de la liste)
    int place = 0;                                    // sans titre ouvert : le prochain que NEXT ouvre

    static QString dirFor (const QString& projectsDir) { return projectsDir + "/Setlists"; }
    static QString fileFor (const QString& projectsDir, const QString& name) { return dirFor (projectsDir) + "/" + name + ".fzsetlist"; }
    static QStringList names (const QString& projectsDir);
    static QString cleanName (const QString& name);   // sans / : * ? " < > | ; 40 lettres
    bool load (const QString& path, const QString& projectsDir, QString& error);
    bool save (const QString& projectsDir, QString& error) const;

    void add (const QString& folder);
    void remove (int i);
    void move (int from, int to);                     // to : sa place une fois range
    int next() const;                                 // le prochain titre qui existe (-1 : c'etait le dernier)
    int previous() const;
    int indexOf (const QString& projectFile) const;   // le titre ouvert d'abord (un titre peut etre deux fois dans la liste)

    // --- Changements faits sur scene : NOM.fuzzy/stage/project.json et stage/plugins ; le projet n'est pas touche
    static QString stageDir (const QString& folder) { return folder + "/stage"; }
    static QDateTime stageDate (const QString& folder);   // invalide : rien de garde
    static bool keepStage (const QString& folder, QString& error);   // Keep : ils deviennent le projet (l'ancien : project.bak.json)
    static bool dropStage (const QString& folder);        // Discard

    // NOM1 : un projet a change de dossier : cette liste (vrai : elle le contenait), et tous les fichiers du dossier Setlists
    bool folderMoved (const QString& from, const QString& to);
    static void folderMovedEverywhere (const QString& projectsDir, const QString& from, const QString& to);
};
