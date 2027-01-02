// Fuzzy Quick Audio Editor — tout ce qui touche aux fichiers et a la carte son (JUCE, cache dans audio.cpp). Licence : GPLv3.
#pragma once
#include "song.h"

#include <functional>
#include <map>
#include <optional>

class Desk;
namespace audio
{
using GoOn = std::function<bool (double)>;            // avancement 0..1 ; faux = arreter
inline const char* const kStopped = "stopped";

// Lit le montage : morceaux, fondus, raccords. Un par tache
class Reader
{
public:
    explicit Reader (edit::Sound);
    ~Reader();
    // Hors du son : silence. Faux : un fichier ne se lit plus
    bool read (float* left, float* right, edit::Frames start, int count);
    const edit::Sound& sound() const { return s; }

private:
    void readPiece (const edit::Piece&, edit::Frames place, int count, float* l, float* r);
    struct Files;
    std::unique_ptr<Files> files;
    edit::Sound s;
    std::vector<edit::Frames> starts;
    std::vector<float> extra[2], back[2];
    bool ok = true;
};

// Toutes les pistes ensemble, avec leur volume, leur pan et le Master (AE4b1)
class SongReader
{
public:
    explicit SongReader (const edit::Song&);
    ~SongReader();
    bool read (float* left, float* right, edit::Frames start, int count);
    const std::string& trouble() const { return wrong; }               // AE6a : un plugin n'a pas suivi

private:
    std::string wrong;
    struct One { std::unique_ptr<Reader> reader; edit::Sides level; };
    std::unique_ptr<Desk> desk;                       // avec des effets : se lit dans l'ordre ; ailleurs, on repart de zero
    edit::Frames next = -1;
    std::vector<One> list;
    float master = 1;
    std::vector<float> l, r;
};

// Ouvre un fichier ; un MP3, FLAC, OGG... est d'abord ecrit en WAV dans `workFile`. Rend l'erreur, "" = ok
// `rate` : la frequence du montage (0 : celle du fichier) ; une autre est convertie, dans `workFile` aussi
std::string open (const std::string& file, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn&, double rate = 0);
std::string convert (const edit::Source&, double rate, const std::string& workFile, std::shared_ptr<edit::Source>& result, const GoOn&);
// Relit un fichier deja prepare (copie de secours)
std::string reopen (edit::Source&, const GoOn&);

struct Level { float left = 0, right = 0; double lufs = -200; float peak() const { return left > right ? left : right; } };
std::string measure (const edit::Sound&, edit::Frames a, edit::Frames b, Level&, const GoOn&);
std::string peak (const edit::Sound&, edit::Frames a, edit::Frames b, float& result, const GoOn&);

enum Kind { wav, aiff, flac, mp3, ogg };
struct Tags { std::string title, artist, album; int track = 0; };       // un champ vide n'est pas ecrit
struct Format
{
    Kind kind = wav;
    int bits = 24;                                    // WAV, AIFF, FLAC ; 32 : flottant, WAV seulement
    int kbps = 320;                                   // MP3, OGG
    Tags tags;                                        // FLAC, MP3, OGG
    bool whole() const { return kind == wav && bits == 32; }           // rien n'est coupe au-dessus de 0 dB
};
const char* extensionOf (Kind);
// Ecrit a cote (« .part »), renomme a la fin ; peak : le plus fort ecrit (plus de 1 : coupe en 16 et 24 bits)
std::string save (const edit::Song&, edit::Frames a, edit::Frames b, const std::string& file, Format, float& peak, const GoOn&, edit::Frames tail = 0);
// 2a : combien de temps les effets resonnent apres la fin (10 s au plus), pour `save`
edit::Frames tailOf (const edit::Song&);
inline std::string save (const edit::Sound& s, edit::Frames a, edit::Frames b, const std::string& file, Format f, float& peak, const GoOn& g) { return save (edit::single (s), a, b, file, f, peak, g); }

struct Column { float low[2] { 0, 0 }, high[2] { 0, 0 }; bool any = false; };
// La forme d'onde : `count` colonnes de `per` echantillons a partir de `from`. De pres, lit le fichier avec `reader`
std::vector<Column> columns (const edit::Sound&, double from, double per, int count, Reader* reader);

// La lecture. La carte son n'est ouverte qu'au premier Play, et sa frequence n'est jamais changee (DAW Pulses peut jouer a cote)
class Player
{
public:
    Player();
    ~Player();
    std::vector<std::string> outputs();
    std::string output() const;                       // celle choisie ("" : celle du systeme)
    void setOutput (const std::string&, int first = 0);                 // AE4a : first = 0 pour 1-2, 2 pour 3-4...
    int outputFirst() const;
    int outputChannels (const std::string&);          // combien la carte en a
    std::string outputInUse() const;                  // celle ouverte
    int outputPairs();                                // AE7b : combien de paires a la carte choisie (1-2, 3-4...)
    bool reaches (const edit::Song&) const;           // faux : des sorties qui servent maintenant ne sont pas ouvertes ; relancer la lecture
    std::string testSound();                          // un « bip » d'une demi-seconde

    // Joue de `at` a `b` ; en boucle : puis de `a` a `b` sans fin. Rend l'erreur, "" = ok
    std::string play (const edit::Song&, edit::Frames at, edit::Frames a, edit::Frames b, bool loop);
    std::string play (const edit::Sound& s, edit::Frames at, edit::Frames a, edit::Frames b, bool loop) { return play (edit::single (s), at, a, b, loop); }
    void setMix (const edit::Song&);                  // volumes, pan, Mute, Solo, Master : tout de suite, sans couper le son
    // AE4c : le metronome s'entend, il n'est ni enregistre ni exporte, ni compte dans le niveau
    void setClick (bool on, float volume, int out = 0);                 // out : comme Track::out
    struct Meter { float left = 0, right = 0; double lufs = -200; };    // cretes depuis le dernier appel ; LUFS depuis Play
    Meter meter();
    std::vector<std::pair<float, float>> trackMeters();                // AE7a : les cretes de chaque piste depuis le dernier appel
    std::vector<std::pair<float, float>> busMeters();
    void stop();
    bool playing() const;                             // faux aussi si la carte a disparu
    edit::Frames position() const;
    static int testPairs;
    static bool silentForTests;                       // sans carte son : le temps avance quand meme, l'entree donne un sinus

    // AE4a : l'entree. Ouverte seulement pour enregistrer ou pour voir son niveau, a la frequence qu'elle a deja
    std::vector<std::string> inputs();
    int inputChannels (const std::string&);
    struct Input { std::string device; int first = 0, channels = 1; };  // device "" : celle du systeme
    void setInput (const Input&);
    const Input& input() const;
    std::string inputInUse() const;
    double inputRate() const;                         // 0 : fermee
    std::string listen();                             // ouvre l'entree, sans rien ecrire
    void unlisten();
    bool listening() const;                           // faux aussi si la carte a disparu
    float inputPeak();                                // le plus fort depuis le dernier appel
    std::string record (const std::string& wavFile);  // 24 bits, ecrit au fur et a mesure : un plantage n'emporte pas la prise
    // AE4b2 : pendant la prise, joue les autres pistes a partir de `at`. A appeler juste apres record
    // count : le decompte, en echantillons du morceau, avant que `at` parte
    std::string playAlong (const edit::Song&, edit::Frames at, edit::Frames count = 0);
    // Secondes entre le debut du fichier et l'instant ou l'on a entendu `at` : ce qu'il faut sauter. Rien : pas encore connu
    std::optional<double> takeLead() const;
    void setAlignment (double ms) { align = ms; }     // la prise est avancee d'autant ; mesure avec un cable
    double alignment() const { return align; }
    struct Take { edit::Frames frames = 0, lost = 0; double rate = 0, lead = 0; std::string error; };
    Take stopRecording();
    bool recording() const;
    edit::Frames recorded() const;
    // Les cretes arrivees depuis le dernier appel, une paire tous les Peaks::kBin echantillons
    void takePeaks (std::vector<float>& low, std::vector<float>& high);
    void setMonitor (bool);                           // s'entendre par la sortie (4a : eteint au depart)
    bool monitor() const;

private:
    struct Inside;
    std::string start (const edit::Song&, edit::Frames at, edit::Frames a, edit::Frames b, bool loop, edit::Frames count, bool endless);
    std::unique_ptr<Inside> in;
    double align = 0;
};
}
