// Fuzzy Quick Audio Editor — AE2a : le projet, un dossier NOM.fuzzy avec project.json (specification commune, « fuzzy-project » 1).
// Il garde le montage et le chemin des sons, pas les sons (choix 3a). Les blocs des autres applis sont rendus tels quels. Licence : GPLv3.
#pragma once
#include "song.h"

#include <QJsonObject>
#include <QString>

#include <functional>
#include <map>

namespace projectfile
{
// Le montage (aussi dans la copie de secours) : `sources` recoit les sons utilises, dans l'ordre de leurs numeros
// Une seule piste : comme les versions d'avant. Plusieurs : « tracks », qu'une 0.4.0 refuse d'ouvrir
QJsonObject songToJson (const edit::Song&, std::vector<edit::SourcePtr>& sources);
bool songFromJson (const QJsonObject&, const std::vector<edit::SourcePtr>& sources, edit::Song&);
bool empty (const QJsonObject& montage);

struct Media { QString path, sha256; qint64 size = 0; edit::Frames frames = 0; double rate = 0, converted = 0; };   // converted : la frequence du montage, si ce n'est pas la sienne
struct Loaded
{
    QJsonObject data;                                 // tout le fichier, pour rendre ce qu'on ne connait pas
    QJsonObject montage;
    std::vector<Media> media;                         // chemins absolus
};

bool isProject (const QString& path);                 // un dossier .fuzzy, ou son project.json
QString folderOf (const QString& path);
QString kindOf (const QString& folder);               // "" (pas de projet), "fuzzy-project", "fuzzy-proto" (DAW Pulses)...
QString load (const QString& folder, Loaded&);        // l'erreur, "" = ok
// `data` : ce qui etait deja dans le fichier ; remis a jour. L'ancien fichier devient project.bak.json
QString save (const QString& folder, QJsonObject& data, const edit::Song&, const std::function<QString (const QString&)>& sha256,
              const std::map<QString, QString>& moved = {});          // moved : un son copie dans le projet, et sa nouvelle place
// Un son qui a bouge : meme nom et meme taille, dans `folder`, a cote, ou dans les dossiers voisins
QString findNear (const Media&, const QString& folder);
std::string sha256 (const std::string& file, std::string& result, const std::function<bool (double)>& goOn);
}
