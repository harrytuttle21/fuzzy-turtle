// Fuzzy John DAW Pulses — projets .fuzzy (dossier NOM.fuzzy contenant project.json).
//
// Meme format que le prototype (prototypes/maschine-hid/mk3_live.py, bouton FILE) : un projet
// s'ouvre dans les deux. Le fichier entier est garde en memoire ; l'app n'y reecrit que ce
// qu'elle sait modifier (nom, tempo, volumes, sons, tous les patterns, scenes). Le reste
// (arrangement...) est conserve tel quel. Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

class Project
{
public:
    static constexpr int kNameLength = 8;             // noms courts, comme sur la Maschine

    QString name = "UNTITLED";
    QString file;                                     // .../NOM.fuzzy/project.json (vide = jamais enregistre)

    void reset();                                     // projet vide
    bool load (const QString& path, QString& error);  // lit le fichier (sans toucher a l'app)
    bool save (const QString& projectsDir, QString& error);   // ecrit NOM.fuzzy/project.json (+ .bak)

    // Echanges avec l'app
    void toApp (seq::Sequencer& sequencer, session::State& state, int& bpm) const;
    void fromApp (const seq::Sequencer& sequencer, const session::State& state, int bpm);

    QByteArray text() const;                          // JSON tel qu'il serait ecrit
    bool modified (const seq::Sequencer& sequencer, const session::State& state, int bpm) const;
    void markSaved() { savedText = text(); }

    static QJsonObject padsToJson (const session::State::GroupPads& p);       // RC4b2c : mode des pads d'un groupe
    static session::State::GroupPads padsFromJson (const QJsonObject& o);
    static QJsonObject pcChordsToJson (const session::State::ChordChoice& c);   // C3 : vide : jamais choisis
    static session::State::ChordChoice pcChordsFromJson (const QJsonObject& o);
    static QStringList roleNamesFromJson (const QJsonValue& v);   // Drums 2c1 : 16 roles, ou rien (roles fixes)
    static QString cleanName (const QString& name);   // A-Z 0-9 - _, 8 caracteres
    // 08/12 : chemin d'un fichier du projet, relatif au dossier du projet (s'il y est rangé) / complet
    static QString relativePath (const QString& path, const QString& folder);
    static QString absolutePath (const QString& path, const QString& folder);
    static QString renamedKit (const QString& path);  // R1 : « Fuzzy Test Kit » devenu « Fuzzy Base Kit »
    static QString folderFor (const QString& projectsDir, const QString& name);
    static QString defaultDir();                      // RC1 : ~/Documents/Fuzzy Projects
    static QString repoDir();                         // anciens projets (depot, partages avec le pilote) ; vide si absents
    // Une case de pattern en JSON ([ligne, piste, note(s), velocite, duree, decalage]) : aussi
    // pour les fichiers de groupe (.fzgroup)
    static QJsonArray cellToJson (int row, int track, const seq::Cell& c);
    static bool cellFromJson (const QJsonArray& a, int& row, int& track, seq::Cell& c);

private:
    QJsonObject data;
    QByteArray savedText;
};

// V6s : arpege d'un son en JSON (projet, export / import de groupe)
QJsonObject soundArpToJson (const session::SoundArp& a);
session::SoundArp soundArpFromJson (const QJsonObject& o);
