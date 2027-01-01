// Fuzzy John DAW Pulses — projets .fuzzy (dossier NOM.fuzzy contenant project.json).
//
// Meme format que le prototype (prototypes/maschine-hid/mk3_live.py, bouton FILE) : un projet
// s'ouvre dans les deux. Le fichier entier est garde en memoire ; l'app n'y reecrit que ce
// qu'elle sait modifier (nom, tempo, volumes, sons, tous les patterns, scenes). Le reste
// (arrangement...) est conserve tel quel. Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

class Project
{
public:
    static constexpr int kNameLength = 24;            // NOM1 (31/12) ; avant : 8, comme les noms saisis sur la Maschine

    QString name = "UNTITLED";
    QString file;                                     // .../NOM.fuzzy/project.json (vide = jamais enregistre)

    void reset();                                     // projet vide
    bool load (const QString& path, QString& error);  // lit le fichier (sans toucher a l'app)
    bool save (const QString& projectsDir, QString& error);   // ecrit NOM.fuzzy/project.json (+ .bak)
    bool saveIn (const QString& folder, QString& error);      // NOM1 : dans ce dossier, quel que soit son nom
    // NOM1a : le dossier de ce projet ouvert s'appelle maintenant `folder` ; rien n'est ecrit, ce qui n'est pas enregistre le reste
    void folderMoved (const QString& folder);
    static QString movedPath (const QString& path, const QString& from, const QString& to);   // inchange s'il n'est pas dans `from`
    // NOM1 : fichiers de `folder` utilises par le projet `path` (chemins complets) ; repoint : les memes, dans `to`
    static int filesFrom (const QString& path, const QString& folder);
    static bool repoint (const QString& path, const QString& folder, const QString& to, QString& error);

    // Echanges avec l'app
    void toApp (seq::Sequencer& sequencer, session::State& state, int& bpm) const;
    void fromApp (const seq::Sequencer& sequencer, const session::State& state, int bpm);

    QByteArray text() const;                          // JSON tel qu'il serait ecrit
    bool modified (const seq::Sequencer& sequencer, const session::State& state, int bpm) const;
    void markSaved() { savedText = text(); saved = data; }

    // SL1 (31/12, setlist) : comme modified, sans ce que JOUER change (pattern en cours, groupes coupes, octave, mode des pads,
    // song choisie, boucle, Mute / Solo) : sinon chaque titre joue serait « modifie »
    bool changedOnStage (const seq::Sequencer& sequencer, const session::State& state, int bpm) const;
    // Ces changements dans `folder`/stage/project.json, prets a devenir le projet ; plugins : fichier -> « plugins/A-05.fzplugin »
    bool saveStage (const seq::Sequencer& sequencer, const session::State& state, int bpm, const QHash<QString, QString>& plugins, QString& error) const;
    // L'essentiel d'un projet sans l'ouvrir (vue Setlist)
    struct Summary
    {
        bool ok = false;
        int bpm = 120;
        double seconds = -1;                          // duree de la song choisie (-1 : pas de song)
        std::array<QString, session::kGroups> keys;   // tonalite de chaque groupe
        QString important;
        QStringList files;                            // sons, plugins, effets, blocs audio : chemins complets
    };
    static Summary summary (const QString& path);

    static QJsonObject padsToJson (const session::State::GroupPads& p);       // RC4b2c : mode des pads d'un groupe
    static session::State::GroupPads padsFromJson (const QJsonObject& o);
    static QJsonObject pcChordsToJson (const session::State::ChordChoice& c);   // C3 : vide : jamais choisis
    static session::State::ChordChoice pcChordsFromJson (const QJsonObject& o);
    static QStringList roleNamesFromJson (const QJsonValue& v);   // Drums 2c1 : 16 roles, ou rien (roles fixes)
    static QString cleanName (const QString& name);   // A-Z 0-9 - _, kNameLength caracteres ; accents enleves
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
    QJsonObject saved;                                // SL1 : le meme, en objet
};

// V6s : arpege d'un son en JSON (projet, export / import de groupe)
QJsonObject soundArpToJson (const session::SoundArp& a);
session::SoundArp soundArpFromJson (const QJsonObject& o);
