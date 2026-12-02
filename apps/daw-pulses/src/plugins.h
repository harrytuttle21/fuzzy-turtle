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
    QString key() const { return format + "|" + file + "|" + name; }   // identifiant (cases a cocher)
};

QString listFile();                                // ~/.config/fuzzy-turtle/plugins.xml
QList<Info> load();                                // plugins trouves par la derniere recherche
QString newSound (const Info& plugin);             // nouveau .fzplugin (sans reglages) ; "" si erreur
QString newSoundFile();                            // chemin libre pour un .fzplugin
// V6c : duplique un .fzplugin (nouveau fichier, memes reglages) ; le chemin d'origine si impossible
QString copySound (const QString& soundFile);
QString nameOf (const QString& soundFile);         // nom du plugin d'un .fzplugin
QString keyOf (const QString& soundFile);         // identifiant du plugin d'un .fzplugin
QStringList scanCrashed();                        // fichiers qui ont plante pendant la recherche
// Settings > Plugins > Manager : plugins decoches, formats utilises, dossiers en plus
QStringList disabled();
void setDisabled (const QStringList& keys);
bool formatOn (const QString& format);            // "VST3", "AudioUnit"
QStringList extraPaths();
QStringList standardPaths();                      // dossiers cherches de toute facon
bool usable (const Info& plugin);                 // coche et de format active
inline bool isPluginSound (const QString& path) { return path.endsWith (".fzplugin", Qt::CaseInsensitive); }
}
