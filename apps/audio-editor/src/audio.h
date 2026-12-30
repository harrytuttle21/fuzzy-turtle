// Fuzzy Quick Audio Editor — tout ce qui touche aux fichiers et a la carte son (JUCE, cache dans audio.cpp). Licence : GPLv3.
#pragma once
#include "edit.h"

#include <functional>
#include <map>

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
std::string save (const edit::Sound&, edit::Frames a, edit::Frames b, const std::string& file, Format, float& peak, const GoOn&);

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
    void setOutput (const std::string&);
    std::string outputInUse() const;                  // celle ouverte

    // Joue de `at` a `b` ; en boucle : puis de `a` a `b` sans fin. Rend l'erreur, "" = ok
    std::string play (const edit::Sound&, edit::Frames at, edit::Frames a, edit::Frames b, bool loop);
    void stop();
    bool playing() const;                             // faux aussi si la carte a disparu
    edit::Frames position() const;
    static bool silentForTests;                       // sans carte son : le temps avance quand meme

private:
    struct Inside;
    std::unique_ptr<Inside> in;
};
}
