// DAW Pulses : instruments plugins VST3 / AU (V5a). La liste des plugins est ecrite par le moteur
// (fuzzy_pad_sound --scan-plugins) ; un son plugin est un fichier .fzplugin (description + etat)
// mis a la place d'un sample.
#pragma once

#include <QList>
#include <QString>

namespace plugins
{
struct Info
{
    QString name, maker, format, category, file, xml;   // xml : l'element <PLUGIN .../> du moteur
    bool instrument = false;
};

QString listFile();                                // ~/.config/fuzzy-turtle/plugins.xml
QList<Info> load();                                // plugins trouves par la derniere recherche
QString newSound (const Info& plugin);             // nouveau .fzplugin (sans reglages) ; "" si erreur
QString nameOf (const QString& soundFile);         // nom du plugin d'un .fzplugin
inline bool isPluginSound (const QString& path) { return path.endsWith (".fzplugin", Qt::CaseInsensitive); }
}
