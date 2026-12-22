// Fuzzy John DAW Pulses — 3b (22/12) : lecture des rapports de plantage de macOS (.ips) du moteur audio.
// Apres un plantage de fuzzy_pad_sound, macOS ecrit ~/Library/Logs/DiagnosticReports/fuzzy_pad_sound-...ips
// (environ 9 s plus tard). On y cherche le plugin (.component, .vst3...) du fil qui a plante.
// Licence : GPLv3.
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>

namespace crashreport
{
struct Result
{
    bool parsed = false;                             // rapport JSON lu
    QString process;                                 // « fuzzy_pad_sound »
    QString plugin;                                  // nom du plugin fautif (« Lofi Keys 2 ») ; "" : aucun plugin
    QString pluginFile;                              // son fichier (…/Lofi Keys 2.component/Contents/MacOS/Lofi Keys 2)
    QString thread;                                  // nom du fil plante (« Javascript Thread »)
    bool inEngine = false;                           // plante dans le moteur lui-meme (pas de plugin dans le fil)
    QString library;                                 // sinon : la bibliotheque en haut du fil (systeme, NI...)
};

Result parse (const QByteArray& ipsText);
// Dossier des rapports : $FUZZY_CRASH_DIR (tests), sinon ~/Library/Logs/DiagnosticReports sur Mac ; "" ailleurs
QString folder();
// Le plus recent rapport du moteur ecrit depuis « after » (pas deja vu) ; "" s'il n'y en a pas encore
QString findReport (const QString& folder, const QDateTime& after, const QStringList& seen);
bool isPluginImage (const QString& path);         // fichier dans un .component / .vst3 / .vst / .clap
QString pluginName (const QString& imagePath);    // « Lofi Keys 2 » (nom du paquet, sans l'extension)
}
