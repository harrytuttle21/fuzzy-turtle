// Fuzzy VJing Player — le projet : un dossier NOM.fuzzy avec project.json (format commun « fuzzy-project » 1, bloc apps.vjing). Licence : GPLv3.
// Les videos restent ou elles sont ; « Save with videos » les copie dans media/. Les blocs des autres applis Fuzzy sont rendus tels quels.
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <atomic>
#include <functional>

namespace project
{
// « state » : l'etat de l'appli avec des chemins complets (voir VjWindow::state). C'est aussi ce que garde la session
bool isProject (const QString& path);                 // un dossier .fuzzy, ou son project.json
QString folderOf (const QString& path);
QString kindOf (const QString& folder);               // "" (pas de projet), "fuzzy-project", "fuzzy-proto" (DAW Pulses)...
QString load (const QString& folder, QJsonObject& state);             // l'erreur, "" = ok
QString save (const QString& folder, const QJsonObject& state, bool fresh);   // fresh : un autre projet, son propre numero
QStringList nearby (const QString& folder);           // ou chercher un fichier qui a bouge

// Copie les videos dans le dossier. A lancer a part ; rien ne reste d'une copie arretee
struct Copy
{
    QStringList from, optimized;                      // optimized : celles de « from » qui sont des copies HAP
    QString folder;
    std::atomic<qint64> done { 0 };
    std::atomic<bool> stop { false };
    std::atomic<qint64> total { 0 };
    QHash<QString, QString> moved;                    // ancien chemin, nouveau
    QString error;
    void run();
};
QStringList filesOf (const QJsonObject& state);       // sans doublon ; les copies HAP aussi
QStringList copiesOf (const QJsonObject& state);      // les copies HAP seulement
QString copyFor (const QString& folder, const QString& video, const QStringList& taken);      // un nom libre dans « optimized »
QStringList unusedCopies (const QString& folder, const QJsonObject& state);     // ni dans l'etat, ni dans le projet enregistre

// La session : tout est garde a chaque geste, enregistre ou non. Un plantage ne perd rien
QString sessionFile();
bool writeSession (const QJsonObject& state, const QString& folder, bool unsaved);
bool readSession (QJsonObject& state, QString& folder, bool& unsaved);
}
