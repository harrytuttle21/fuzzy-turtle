// DAW Pulses : instruments plugins VST3 / AU (V5a). La liste des plugins est ecrite par le moteur
// (fuzzy_pad_sound --scan-plugins) ; un son plugin est un fichier .fzplugin (description + etat)
// mis a la place d'un sample.
#pragma once

#include <QList>
#include <QString>

#include <functional>
#include <QSysInfo>

namespace plugins
{
struct Info
{
    QString name, maker, format, category, file, xml;   // xml : l'element <PLUGIN .../> du moteur
    QString version, uid;                              // RC4b3
    bool instrument = false;
    bool builtIn() const { return format == QLatin1String ("Fuzzy"); }   // FX1 : effet maison, dans le moteur : rien a installer
    QString key() const { return format + "|" + file + "|" + name; }   // identifiant (cases a cocher)
};

inline QString thisCpu() { return QSysInfo::buildCpuArchitecture(); }
QString listFile();                                // ~/.config/fuzzy-turtle/plugins.xml
QList<Info> load();                                // plugins trouves par la derniere recherche
QList<Info> builtIn();                             // FX1 (28/12) : les plugins maison (libs/fuzzy-audio), toujours la ; SY1 : par ordre alphabetique
QList<Info> instruments();                         // SY1 : ce qu'on peut poser sur un pad : les synthes maison, puis les plugins coches
QList<Info> effects();                             // ce qu'on peut poser sur une voie : les effets maison, puis les plugins coches
QString newSound (const Info& plugin);             // nouveau .fzplugin (sans reglages) ; "" si erreur
QString newSoundFile();                            // chemin libre pour un .fzplugin
// V6c : duplique un .fzplugin (nouveau fichier, memes reglages) ; le chemin d'origine si impossible
QString copySound (const QString& soundFile);
QString nameOf (const QString& soundFile);         // nom du plugin d'un .fzplugin
QString keyOf (const QString& soundFile);         // identifiant du plugin d'un .fzplugin
QStringList scanCrashed();                        // fichiers qui ont plante pendant la recherche
// --- RC4b3 : plugins qui ne s'ouvrent pas
bool forgetCrash (const QString& id);              // « Try Again » : enleve un plugin de la liste noire
void forgetName (const QString& soundFile);
void pathsMoved (const std::function<QString (const QString&)>& moved);   // NOM1a : noms connus et reglage Sync        // le fichier a change : nameOf le relira
// P2 (23/12), bouton Sync : ce plugin suit le tempo et la lecture du morceau (par defaut). Garde par fichier de reglages,
// donc il suit le plugin partout (deplacer, annuler) ; enregistre dans le projet (cle « sync » : false)
bool syncOn (const QString& soundFile);
void setSyncOn (const QString& soundFile, bool on);
Info infoOf (const QString& soundFile);            // le plugin d'un .fzplugin (name vide si illisible)
QString missingDisk (const QString& path);         // nom du disque externe (Mac) s'il n'est pas branche
QStringList cpusOf (const QString& bundle);        // processeurs d'un plugin Mac : "x86_64", "arm64" (vide : inconnu)
QString shortFormat (const QString& format);       // "AudioUnit" -> "AU"
// Pourquoi ce plugin ne s'ouvre pas, en clair ; engineError : le message du moteur si on ne sait pas mieux
QString whyNotOpened (const QString& soundFile, const QString& engineError, const QString& cpu = thisCpu());
// Le meme plugin, ailleurs sur cet ordinateur (plugins.xml) ; sameFormat : meme format, ou seulement un autre
Info findElsewhere (const Info& wanted, bool sameFormat, const QString& cpu = thisCpu());
// Nouveau .fzplugin : le plugin trouve, avec les reglages de l'ancien fichier ; "" si erreur
QString withSettingsOf (const Info& plugin, const QString& soundFile);
// Settings > Plugins > Manager : plugins decoches, formats utilises, dossiers en plus
QStringList disabled();
// P3b (choix 1a, 2a, 4a) : chaque plugin dans son processus ; pris en compte au prochain lancement de l'appli
bool separate();                                   // Settings > Plugins ; non au depart
void setSeparate (bool on);
QStringList keptInside();                          // « format|nom » : ceux que le Manager laisse dans le moteur
void setKeptInside (const QStringList& names);
// W1 (25/12, choix 1a, 2a) : fenetres gardees pretes : la croix les cache, les 4 dernieres au plus ; non au depart
constexpr int kKeptWindows = 4;
bool keepWindows();
void setKeepWindows (bool on);
bool keysInWindows();                              // FX1a (choix 1a) : le clavier de l'ordinateur joue dans leurs fenetres ; non au depart
void setKeysInWindows (bool on);
QStringList closedWindows();                       // « format|nom » : fenetre toujours detruite (Manager)
void setClosedWindows (const QStringList& names);
void setDisabled (const QStringList& keys);
bool formatOn (const QString& format);            // "VST3", "AudioUnit"
QStringList extraPaths();
QStringList standardPaths();                      // dossiers cherches de toute facon
bool usable (const Info& plugin);                 // coche et de format active
// --- RC5e3 : plugin qui fait planter le moteur pendant son chargement
// Le moteur (--crash-note) y note « loading » avant d'ouvrir un plugin, « done » une fois ouvert et son preset charge.
QString loadingNoteFile();                         // ~/.config/fuzzy-turtle/engine-loading.txt (FUZZY_CRASH_NOTE : autre)
struct LoadSuspect
{
    int slot = -1;                                 // emplacement du moteur (-1 : personne) : son g x 16 + pad - 1, ou 256 + chaine x 4 + effet
    QString name, file;
    bool sure = false;                             // vrai : en cours de chargement ; faux : ouvert il y a moins de graceMs
};
LoadSuspect loadSuspect (const QString& noteText, qint64 crashMs, qint64 graceMs = 5000);
void markLoadCrash (const QString& name);          // ⚠ dans Settings > Plugins > Manager (QSettings plugins/badLoads)
QString loadCrashDate (const QString& name);       // date du plantage ("" : pas marque)
void forgetLoadCrash (const QString& name);        // (3b : efface aussi les plantages en jeu)
// 3b (22/12) : plantages du moteur en jeu, nommes par le rapport de macOS (QSettings plugins/badPlays : nombre, date)
void markPlayCrash (const QString& name);
int playCrashCount (const QString& name);          // 0 : jamais
QString playCrashDate (const QString& name);       // date du dernier
// P3d : plantages ou blocages dans son propre processus (QSettings plugins/badProcesses)
void markOwnCrash (const QString& name);
int ownCrashCount (const QString& name);
QString ownCrashDate (const QString& name);
// --- P1a (22/12) : resultat du dernier essai (Test Plugin), par plugin (key) : QSettings plugins/tests
struct TestResult { QString state, date, version, detail; int openMs = 0; };   // state : ok, early (plante si on le ferme trop tot), crash, hang, fail, ""
                                                   // (jamais) ; detail : « action;age » (early : + « ;bon a partir de ») ou l'erreur
TestResult testResult (const QString& key);
void setTestResult (const QString& key, const QString& state, const QString& version, const QString& detail, int openMs = 0);   // openMs : 1re ouverture
void forgetTestResult (const QString& key);
QString testStepText (const QString& step, const QString& age);   // « while closing, after 5 s »
QString testText (const Info& plugin);             // la colonne Status ("" : jamais essaye)
inline bool isPluginSound (const QString& path) { return path.endsWith (".fzplugin", Qt::CaseInsensitive); }
}
