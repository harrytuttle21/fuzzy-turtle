// Fuzzy Quick Audio Editor — la copie de secours (choix 3a) : le montage en cours, ecrit apres chaque geste, propose apres un plantage.
// Un dossier par lancement ; il contient aussi les WAV de travail des MP3, FLAC, OGG. Licence : GPLv3.
#pragma once
#include "edit.h"

#include <QDateTime>
#include <QLockFile>
#include <QString>

#include <memory>

class Rescue
{
public:
    struct Found { QString folder, name; QDateTime when; int edits = 0; };

    Rescue();
    ~Rescue();                                        // fin normale : le dossier est efface
    QString workFile();                               // un nom neuf pour un WAV de travail
    bool write (const edit::Sound&, const QString& name, int edits, const QString& project);
    void clear();                                     // plus rien a sauver (exporte, abandonne)
    QDateTime written() const { return last; }

    std::vector<Found> found() const;                 // laisses par un plantage, le plus recent d'abord
    static bool load (const QString& folder, edit::Sound&, std::vector<std::shared_ptr<edit::Source>>&, QString& name, int& edits, QString& project);
    void adopt (const QString& folder);               // sa restauration est finie : efface avec le notre
    static void discard (const QString& folder);
    static QString root();
    const QString& folder() const { return own; }

private:
    QString own;
    std::unique_ptr<QLockFile> lock;
    QStringList adopted;
    QDateTime last;
    int files = 0;
};
