// Fuzzy Quick Audio Editor — AE6a : les plugins de cet ordinateur. La liste de DAW Pulses si elle existe, sinon la notre ; un reglage
// force l'une ou l'autre. Nous n'ecrivons jamais dans celle de DAW Pulses. Licence : GPLv3.
#pragma once
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;
namespace plugins
{
struct Info
{
    QString name, maker, format, file, xml;           // xml : l'element <PLUGIN .../> de JUCE
    bool instrument = false;
    QString key() const { return format + "|" + file + "|" + name; }
    QString short_() const { return format == "AudioUnit" ? QString ("AU") : format; }
};
enum Source { automatic, daw, own };
Source source();
void setSource (Source);
Source inUse();                                       // daw ou own
QString dawFile();
QString ownFile();
QString fileInUse();
bool known();                                         // une recherche a deja ete faite pour cette liste
QList<Info> all();                                    // les effets trouves (2a : pas les instruments)
QList<Info> usable();                                 // formats coches, sans ceux qu'on a decoches
// AE6b, 2a. Le fichier d'un plugin n'est pas ou le projet le dit : le meme, range ailleurs (rend sa description ; sinon, celle donnee)
QString locate (const QString& xml, const QString& maker);
// Le meme plugin dans l'autre format (VST3, AU) ; un nom vide : aucun
Info twin (const QString& name, const QString& maker, const QString& format);
QStringList crashed();                                // ceux qui ont plante pendant la recherche
bool forgetCrash (const QString& id);                 // « Try Again » : seulement dans notre liste

// Des listes gardees dans les reglages, par key() ; `inside` par « format|nom », comme DAW Pulses
bool has (const QString& list, const QString& key);
void put (const QString& list, const QString& key, bool yes);
inline const QString kOff = "plugins/off", kFavorites = "plugins/favorites", kInside = "plugins/inside", kFormatsOff = "plugins/formatsOff", kFolders = "plugins/folders";
bool ownProcess();                                    // « Each in its own process » : oui au depart
void setOwnProcess (bool);
QString helper();                                     // notre petit programme ; "" : introuvable

class Search : public QObject                         // dans un programme a part : un plugin qui plante ne gene que la recherche
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~Search() override;
    void start();
    void stop();
    bool running() const { return process != nullptr; }
    const QString& now() const { return words; }

signals:
    void progress (const QString& words);
    void done (const QString& error);

private:
    void run();
    void end (const QString& error);
    QProcess* process = nullptr;
    int attempts = 0;
    bool finished = false;
    QString words;
};
}
