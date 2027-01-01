// Fuzzy John DAW Pulses — sequenceur : plusieurs patterns par groupe (64, 4 banques de 16) et
// des scenes (un pattern par groupe), comme la Maschine et le pilote.
//
// Un pattern = 1 a 64 lignes (4 lignes par temps) x 16 pistes (une par son du groupe).
// Une case : note, velocite, duree en lignes, et decalage fin (1/24 de ligne, -12 a +12),
// comme dans le prototype (cellule [note, vel, duree, decalage] du format .fuzzy).
// Les donnees sont partagees entre l'interface, la tache des pads (enregistrement) et la
// tache de l'horloge (lecture) : un verrou court les protege. Licence : GPLv3.
#pragma once
#include "session.h"

#include <QColor>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace seq {

constexpr int kMaxRows = 256, kTracks = 16, kTiming = 24, kChordExtra = 7;   // 256 lignes = 16 mesures
constexpr int kPatternSlots = 64, kSlotsPerBank = 16;   // patterns par groupe ; scenes
constexpr int kOff = -1;            // aucun pattern : le groupe se tait (comme OFF du pilote)
constexpr int kFree = -2;           // scene : ce groupe garde le pattern qu'il joue (« libre »)
constexpr int kNoQueue = -3;        // pas de changement de pattern en attente

// Drums 2d : signature d'un pattern (un pas = une double croche) : pas par mesure, et groupes de pas (les temps)
struct Meter { const char* name; int steps; std::array<int, 6> beats; };
constexpr std::array<Meter, 9> kMeters { {
    { "2/4", 8, { 4, 4 } }, { "3/4", 12, { 4, 4, 4 } }, { "4/4", 16, { 4, 4, 4, 4 } }, { "5/4", 20, { 4, 4, 4, 4, 4 } },
    { "5/8", 10, { 6, 4 } }, { "6/8", 12, { 6, 6 } }, { "7/8", 14, { 4, 4, 6 } }, { "9/8", 18, { 6, 6, 6 } },
    { "12/8", 24, { 6, 6, 6, 6 } } } };
constexpr int kMeter34 = 1, kMeter44 = 2, kMeter54 = 3, kMeter68 = 5, kMeter78 = 6, kMeter128 = 8;
inline std::pair<int, int> meterFraction (int meter)   // P2 : « 7/8 » -> 7, 8
{
    const std::string n = kMeters[(size_t) meter].name;
    return { std::atoi (n.c_str()), std::atoi (n.c_str() + n.find ('/') + 1) };
}
inline int meterNamed (const std::string& name)      // inconnue ou vide : 4/4
{
    for (size_t i = 0; i < kMeters.size(); ++i)
        if (name == kMeters[i].name)
            return (int) i;
    return kMeter44;
}
// Le temps (0, 1...) ou tombe ce pas de la mesure ; starts : c'est son 1er pas
inline int beatOf (int meter, int inBar, bool* starts = nullptr)
{
    int at = 0, k = 0;
    for (int n : kMeters[(size_t) meter].beats)
    {
        if (n == 0 || inBar < at + n)
            break;
        at += n;
        ++k;
    }
    if (starts)
        *starts = inBar == at;
    return k;
}
inline int beatCount (int meter)
{
    int k = 0;
    for (int n : kMeters[(size_t) meter].beats)
        k += n > 0;
    return k;
}

struct Cell
{
    int note = -1;          // -1 = vide
    int velocity = 100;
    int length = 1;         // duree en lignes
    int offset = 0;         // decalage fin, en 1/24 de ligne
    // Accord : notes en plus de `note` (-1 = aucune), comme [n1, n2...] dans le .fuzzy
    std::array<int, kChordExtra> extra { -1, -1, -1, -1, -1, -1, -1 };
    // E2 (24/12) : velocite de chaque note en plus : ecart avec `velocity` (celle de `note`). Changer `velocity` monte ou baisse
    // donc tout l'accord en gardant les ecarts (choix 2a), meme apres un passage par 1 ou 127
    std::array<int, kChordExtra> gap {};
    static int limited (int v) { return v < 1 ? 1 : v > 127 ? 127 : v; }
    int velocityOf (int pitch) const                 // la velocite jouee de cette note
    {
        for (size_t i = 0; i < extra.size() && pitch != note; ++i)
            if (extra[i] == pitch)
                return limited (velocity + gap[i]);
        return limited (velocity);
    }
    void setVelocityOf (int pitch, int v)            // elle seule : les autres gardent la leur
    {
        v = limited (v);
        if (pitch == note)
        {
            for (size_t i = 0; i < extra.size(); ++i)
                if (extra[i] >= 0)
                    gap[i] += velocity - v;
            velocity = v;
            return;
        }
        for (size_t i = 0; i < extra.size(); ++i)
            if (extra[i] == pitch)
                gap[i] = v - velocity;
    }
    // E2c (24/12, choix 2) : chaque note d'un accord a son propre decalage fin : ecart avec `offset` (celui de `note`)
    std::array<int, kChordExtra> late {};
    static int inRow (int o) { return o < -kTiming / 2 ? -kTiming / 2 : o > kTiming / 2 ? kTiming / 2 : o; }
    int offsetOf (int pitch) const
    {
        for (size_t i = 0; i < extra.size() && pitch != note; ++i)
            if (extra[i] == pitch)
                return inRow (offset + late[i]);
        return inRow (offset);
    }
    void setOffsetOf (int pitch, int o)              // elle seule : les autres gardent le leur
    {
        o = inRow (o);
        if (pitch == note)
        {
            for (size_t i = 0; i < extra.size(); ++i)
                if (extra[i] >= 0)
                    late[i] += offset - o;
            offset = o;
            return;
        }
        for (size_t i = 0; i < extra.size(); ++i)
            if (extra[i] == pitch)
                late[i] = o - offset;
    }
    int anyOffset() const                            // le 1er decalage de la case (0 : tout est sur la grille)
    {
        int o = inRow (offset);
        for (size_t i = 0; i < extra.size() && o == 0; ++i)
            if (extra[i] >= 0)
                o = inRow (offset + late[i]);
        return o;
    }
    void pullToGrid (double keep)                    // Quantize : 0 = sur la grille, 0.5 = a mi-chemin
    {
        const Cell was = *this;
        offset = (int) (was.offset * keep);
        for (size_t i = 0; i < extra.size(); ++i)
            late[i] = extra[i] >= 0 ? (int) (was.offsetOf (extra[i]) * keep) - offset : 0;
    }
    bool operator== (const Cell&) const = default;
    bool empty() const { return note < 0; }
    int chordSize() const { int n = empty() ? 0 : 1; for (int e : extra) n += e >= 0; return n; }
};

struct Pattern
{
    int length = 16;
    int meter = kMeter44;                            // Drums 2d ; projet : cle « signature » du pattern (absente : 4/4)
    bool operator== (const Pattern&) const = default;
    std::array<std::array<Cell, kTracks>, kMaxRows> rows {};
};

// Une scene : le pattern de chaque groupe (kOff = silence, kFree = ne change pas)
// V6t : effets d'une scene, pour chaque groupe (0-15) et le master (16) : bouton FX de la voie ;
// V6t1 : et chacun de ses 4 effets (ON = joue, OFF = bypass)
// BUS3a : et les 4 bus (17 a 20), a leur propre place dans les effets : sceneFxChain ; a l'ecran : groupes, bus, master
constexpr int kSceneFxChains = session::kGroups + 1 + session::State::kBuses;
inline int sceneFxBus (int c) { return c > session::State::kMasterFx ? c - session::State::kMasterFx - 1 : -1; }   // -1 : pas un bus
inline int sceneFxChain (int c) { return sceneFxBus (c) >= 0 ? session::State::busFxChain (sceneFxBus (c)) : c; }
inline int sceneFxAt (int row)                       // la row-ieme voie a montrer
{
    return row < session::kGroups ? row : row < session::kGroups + session::State::kBuses ? row + 1 : session::State::kMasterFx;
}
constexpr int kSceneFxSlots = session::State::kFxSlots;
constexpr signed char kFxKeep = -1, kFxOn = 0, kFxOff = 1;   // inchange, effets ON, effets coupes

// RC4b4 : memo de jeu d'une scene ou d'un pattern : le point important, et des notes
struct Memo
{
    std::string important, notes;
    bool empty() const { return important.empty() && notes.empty(); }
    bool operator== (const Memo&) const = default;
};

struct Scene
{
    bool used = false;
    bool locked = false;                             // cadenas : se lance, ne se modifie plus
    int color = -1;                                  // teinte choisie (0-359), -1 : automatique
    std::string name;
    Memo memo;                                       // RC4b4
    std::array<int, session::kGroups> pattern {};
    std::array<signed char, kSceneFxChains> fx {};   // V6t : kFxKeep / kFxOn / kFxOff
    std::array<std::array<signed char, kSceneFxSlots>, kSceneFxChains> fxSlot {};   // V6t1 : chaque effet
    Scene() { pattern.fill (kFree); clearFx(); }
    void clearFx() { fx.fill (kFxKeep); for (auto& c : fxSlot) c.fill (kFxKeep); }
    bool hasFx() const
    {
        for (signed char f : fx) if (f != kFxKeep) return true;
        for (const auto& c : fxSlot) for (signed char f : c) if (f != kFxKeep) return true;
        return false;
    }
};

// Tous les patterns d'un groupe (copier / deplacer / exporter un groupe, annuler)
struct GroupPatterns
{
    std::vector<std::pair<int, Pattern>> patterns;   // emplacement -> pattern
    std::vector<std::pair<int, std::string>> names;
    std::vector<std::pair<int, Memo>> memos;         // RC4b4
    int current = 0;
    bool off = true;
};

// Morceau (vue Song, mode ARRANGER du pilote) : des scenes jouees dans l'ordre.
// Duree : la scene (son plus long pattern) x repeats, ou `bars` mesures si > 0 (16 lignes / mesure).
struct SongEntry
{
    int scene = 0;
    double repeats = 1;
    double bars = 0;
    double width = 1;                                // C5 : largeur de sa colonne (vue Columns ; 1 = normale) : affichage seul
    bool operator== (const SongEntry& o) const { return scene == o.scene && repeats == o.repeats && bars == o.bars && width == o.width; }
};
// Couleur d'une scene : la sienne, sinon une teinte douce selon son numero
inline QColor sceneColor (int index, int hue)
{
    return QColor::fromHsv (hue >= 0 ? hue : (index * 47) % 360, 120, 200);
}
constexpr int kSongMax = 64;                          // entrees au plus (comme le pilote)
constexpr int kSongsMax = 16;                         // songs (versions) par projet
// MA2 (01/01/2027) : le repere END : la song continue apres ses scenes, sans patterns, pour laisser finir l'audio. Audio : il suit
// la fin du dernier son ; Fixed : pose la. row : depuis le debut du morceau, pas forcement juste sur une ligne
struct SongEnd
{
    enum Kind { None = 0, Audio = 1, Fixed = 2 };
    int kind = None;
    double row = 0;
    bool operator== (const SongEnd&) const = default;
};

// Une song (version du morceau) : la song choisie est celle qui joue
struct SongSlot
{
    std::string name = "Main";
    std::vector<SongEntry> entries;
    bool loop = true;
    int loopFrom = -1, loopTo = -1;
    SongEnd end {};                                  // MA2
};
constexpr int kRowsPerBar = 16;

// T1 (25/12) : Transpose Notes. Ce qu'un son joue dans tous les patterns de son groupe
struct NoteUse { int notes = 0, low = -1, high = -1, pitches = 0; };   // pitches : hauteurs differentes
// Decaler des notes : pour chaque son (groupe * 16 + piste), les notes a partir de `from` bougent (128 : aucune) ; en
// descendant, elles ne vont pas sous `floor` (les touches de fonction). `back` : le `from` du decalage inverse
struct NoteShift
{
    int step = 0;
    std::array<int, session::kGroups * 16> from = filled (128), floor {};
    static std::array<int, session::kGroups * 16> filled (int v) { std::array<int, session::kGroups * 16> a; a.fill (v); return a; }
    NoteShift inverse() const                        // exact : les notes restees sont toutes sous celles qui ont bouge
    {
        NoteShift n;
        n.step = -step;
        n.floor = floor;
        for (size_t i = 0; i < from.size(); ++i)
            n.from[i] = from[i] >= 128 ? 128 : step > 0 ? floor[i] + step : floor[i];
        return n;
    }
};
struct ShiftCheck { int notes = 0, track = -1, note = -1; };   // track >= 0 : cette note ne peut pas bouger

// Song 3 (25/12) : les mesures du morceau. Un bloc a une signature (choix 3a : celle du 1er pattern de sa scene qui n'est pas en
// 4/4) ; chaque bloc commence une mesure. Tout en 4/4 (plain) : la grille d'avant, une mesure toutes les 16 lignes
// S2b : une note d'un pattern, pour la dessiner : sa place en lignes (decalage fin compris), sa force
struct Tick { float row = 0; int velocity = 100; };

struct SongBars
{
    std::vector<int> rows { 0 };                     // debut de chaque bloc, + la fin
    std::vector<int> meters;                         // signature de chaque bloc
    bool plain = true;
    struct At { int bar = 0, beat = 0, inBar = 0, meter = kMeter44; };   // a partir de 0
    int steps (int block) const { return kMeters[(size_t) meters[(size_t) block]].steps; }
    At at (int row) const
    {
        row = row < 0 ? 0 : row;
        if (plain || meters.empty())
            return { row / kRowsPerBar, row % kRowsPerBar / 4, row % kRowsPerBar, kMeter44 };
        int bar = 0;
        for (int i = 0;; ++i)
        {
            const int s = steps (i), into = row - rows[(size_t) i];
            if (row < rows[(size_t) i + 1] || i + 1 == (int) meters.size())   // apres la fin : la grille du dernier bloc continue
                return { bar + into / s, beatOf (meters[(size_t) i], into % s), into % s, meters[(size_t) i] };
            bar += (rows[(size_t) i + 1] - rows[(size_t) i] + s - 1) / s;     // une mesure entamee compte
        }
    }
    std::vector<int> lines (int to) const            // la ligne ou commence chaque mesure, jusqu'a `to`
    {
        std::vector<int> out;
        if (plain || meters.empty())
            for (int r = 0; r <= to; r += kRowsPerBar)
                out.push_back (r);
        else
            for (int i = 0; i < (int) meters.size(); ++i)
                for (int r = rows[(size_t) i]; r <= to && (r < rows[(size_t) i + 1] || i + 1 == (int) meters.size()); r += steps (i))
                    out.push_back (r);
        return out;
    }
    double length (int block) const { return (rows[(size_t) block + 1] - rows[(size_t) block]) / double (plain ? kRowsPerBar : steps (block)); }
    double total() const
    {
        double sum = plain ? rows.back() / double (kRowsPerBar) : 0;
        for (int i = 0; ! plain && i < (int) meters.size(); ++i)
            sum += length (i);
        return sum;
    }
};
inline double round2 (double v) { return (long long) (v * 100 + 0.5) / 100.0; }   // 5.33

// Une note a jouer (lue par l'horloge)
struct Hit { int group, track, note, velocity, gateMs; double delayRows; };

class Sequencer
{
public:
    // Lecture : notes de la ligne `row` (heure prevue) et notes en avance de la ligne suivante.
    // delayRows = decalage par rapport a l'heure de la ligne (0 a 1).
    // Un pattern demande pendant la lecture commence a la fin de celui qui joue.
    std::vector<Hit> hitsForRow (int row, double rowMs);

    // Enregistrement : `rowPos` = position de lecture en lignes (avec la fraction).
    // Renvoie l'adresse de la case ecrite (pour lui donner sa duree au relachement).
    // note : celle qui vient d'etre ecrite ; added (C2) : ajoutee a des notes d'avant ; full : la case avait deja 8 notes (rien ecrit)
    struct Written { int group = -1, row = -1, track = -1, note = -1; bool added = false, full = false; };
    // merge : ajouter a l'accord de la case. held (E2) : cases des touches encore tenues ; la meme case : c'est un accord joue
    // a plusieurs touches (avant : chaque note effacait la precedente) ; E2d : chacune garde sa force et son moment
    // C2 (28/12). join : la touche d'a cote, jouee juste avant : meme case, meme si la ligne la plus proche est deja la suivante.
    // add : les notes deja la restent (tour de boucle suivant) ; sinon la case est remplacee
    Written record (int group, int track, int note, int velocity, double rowPos, bool merge = false, const std::vector<Written>& held = {},
                    const Written* join = nullptr, bool add = false);
    void setLength (const Written& w, double rows);       // duree, au relachement ; note ajoutee : la plus longue des deux

    Sequencer();
    // Les fonctions ci-dessous (pattern, setCell...) agissent sur le pattern CHOISI du groupe.
    // copie, pour l'affichage. Un pattern pese 400 Ko et une tache a part n'a que 512 Ko de pile sur Mac : hors de la tache
    // principale (Arp, pads de la Maschine, lecture), utiliser copyPattern
    Pattern pattern (int group) const;
    void copyPattern (int group, Pattern& to) const;
    bool samePattern (int group, const Pattern& p) const;   // OPT1 : ce qui se voit (lignes jusqu'a la longueur), sans copier
    void setPattern (int group, const Pattern& p);        // remet un pattern entier (annuler)
    void setCell (int group, int row, int track, const Cell& c);
    void setPatternLength (int group, int length);
    void clear (int group);
    int patternLength (int group) const;
    int patternMeter (int group) const;                   // Drums 2d
    // Song 3 : la mesure en cours a cette ligne de l'horloge, comme le metronome : celle du bloc si le morceau joue et n'est pas
    // tout en 4/4, sinon celle du pattern du groupe. meterNow : la signature seule, aussi a l'arret (bloc du curseur)
    struct Pulse { int meter = kMeter44, inBar = 0; };
    Pulse pulse (int row, int group) const;
    int meterNow (int group) const;
    SongBars songBars() const;
    // Le pattern dans une autre signature : meme nombre de mesures, chaque mesure garde son temps 1 (choix 2a)
    static Pattern withMeter (const Pattern& p, int meter);
    void setGroupOff (int group, bool off);               // groupe coupe (« off » du prototype)
    bool groupOff (int group) const;

    // --- Patterns d'un groupe (emplacements 0-63)
    int currentPattern (int group) const;
    bool hasPattern (int group, int index) const;
    std::pair<int, int> patternShape (int group, int index) const;   // L1 : longueur et signature, sans copier le pattern (800 Ko)
    std::vector<Tick> patternTicks (int group, int index) const;   // S2b : ses notes, sans copier le pattern ; dans l'ordre
    // T1 : tous les patterns, lignes cachees comprises (pattern raccourci) ; noteUse : seulement ce qui se voit
    std::array<NoteUse, kTracks> noteUse (int group) const;
    ShiftCheck checkShift (const NoteShift& shift) const;
    void shiftNotes (const NoteShift& shift);
    bool groupHasNotes (int group) const;                 // Drums 1a : une note dans un de ses patterns
    Pattern patternAt (int group, int index) const;       // vide s'il n'existe pas
    void setPatternAt (int group, int index, const Pattern& p);   // cree ou remplace
    void removePattern (int group, int index);           // le pattern choisi devient vide
    // V6y12 : deux emplacements d'un groupe echanges (contenu, nom) ; le pattern choisi, celui en attente
    // et les 64 scenes suivent : ce qui joue ne change pas
    void swapPatterns (int group, int a, int b);
    static constexpr int kNameMax = 16;              // RC4b2c : noms des patterns et des scenes (avant : 8)
    std::string patternName (int group, int index) const;
    void setPatternName (int group, int index, const std::string& name);
    Memo patternMemo (int group, int index) const;   // RC4b4 : suit le pattern comme son nom
    void setPatternMemo (int group, int index, const Memo& memo);
    // V6y4 : nom d'une copie (Duplicate, Paste) : « NOM #2 », « #3 »... le premier libre du groupe
    // (la case cible ne compte pas) ; sans nom : « P5 #2 » (P + case de la source) ; 8 lettres au plus
    std::string copyName (int group, const std::string& name, int fromSlot, int toSlot) const;
    // Choisir un pattern (ou kOff) : tout de suite a l'arret, a la fin du pattern en lecture
    void selectPattern (int group, int index, bool playing);
    int queuedPattern (int group) const;                 // kNoQueue s'il n'y a rien en attente
    // Drums 2b : jouer un pattern une fois PAR-DESSUS celui du groupe (FILL), des la ligne suivante, a l'endroit ou en
    // est la mesure, jusqu'a sa fin. Le pattern du groupe avance en silence dessous : il revient cale. Encore pendant
    // qu'il joue : une fois de plus. Un pattern ou une scene demande entre-temps part a la fin de ce passage.
    void playOnce (int group, int index);
    int oncePattern (int group) const;                   // celui qui joue une fois (-1 : aucun)
    int localRow (int group, int row) const;             // ligne dans le pattern du groupe
    void resetPlayback();                                // retour au debut (STOP)
    void reset();                                        // projet vide : un pattern 1 vide par groupe, groupes eteints, aucune scene

    GroupPatterns groupPatterns (int group) const;
    void setGroupPatterns (int group, const GroupPatterns& gp);   // remplace tous les patterns du groupe
    void clearGroupPatterns (int group, int length = 16);         // un pattern 1 vide, groupe eteint

    // --- Scenes (0-63)
    Scene scene (int index) const;
    void setScene (int index, const Scene& s);
    std::array<int, session::kGroups> currentCombo() const;   // ce qui joue (ou jouera) par groupe
    void launchScene (int index, bool playing);
    int currentScene() const;
    int queuedScene() const;                             // scene en attente (-1 : aucune)
    // V6t : compte les departs de scene (a l'arret : lancee ; en lecture : quand ses patterns partent ;
    // morceau : chaque entree). L'interface le surveille pour appliquer les effets de la scene.
    int sceneStartCount() const { return sceneStarts.load(); }
    void setCurrentScene (int index);                    // -1 = aucune

    // --- Morceau (Song)
    std::vector<SongEntry> song() const;
    void setSong (const std::vector<SongEntry>& entries);
    bool songMode() const;                               // la lecture suit le morceau
    void setSongMode (bool on);
    bool songLoop() const;
    // MA2 : le repere END. songTail : les lignes jouees apres les scenes (0 : aucune)
    SongEnd songEnd() const;
    void setSongEnd (const SongEnd& end);
    void setAudioEnd (double row, bool sure);            // fin du dernier son : pour les songs dont END le suit ; sure : tous les sons sont lus
    int songTail() const;
    // MA2a : avec Loop, la derniere ligne avant END s'arrete juste a lui : sa part d'une ligne (1 : une ligne entiere)
    double rowPart() const;
    void setSongLoop (bool on);
    int entryRows (const SongEntry& e) const;            // duree d'une entree, en lignes
    int sceneRows (int scene) const;                     // le plus long pattern de la scene (16 sinon)
    void songStartFrom (int entry, bool atBar = false);  // la lecture part de cette entree (atBar : a la fin de la mesure)
    int songFrom() const;
    // Curseur libre (vue Song) : une position en lignes depuis le debut du morceau, meme au milieu d'un bloc
    void songSeekRow (int absRow, bool atBar = false);
    int songCursorRow() const;                           // ou est le curseur (lignes depuis le debut)
    int songPlayRow() const;                             // ou en est la lecture (lignes depuis le debut)
    int takeSeekRow();                                   // pour l'horloge : ligne de depart a reprendre (-1 : rien)
    int peekSeekRow() const;                             // V6h : la meme, sans la prendre (affichage du Multi)
    // V6h : ligne du morceau jouee a la derniere ligne de l'horloge (depuis le debut du morceau ;
    // -1 : le morceau ne jouait pas). Sert a caler la timeline Multi sur les scenes.
    int lastSongRow() const;
    // Piano Roll / Tracker : la premiere ligne (a partir de fromRow) ou le pattern du groupe est a localRow
    int alignRow (int group, int fromRow, int localRow) const;
    void songPosition (int& entry, int& rowInEntry) const;   // ou en est la lecture ; MA2 : apres les scenes, entry = leur nombre
    bool takeSongEnd();                                  // fin du morceau (sans boucle) : l'horloge s'arrete
    void setSongLoopRange (int from, int to);            // Loop sur les blocs from..to (-1 : tout le morceau)
    void songLoopRange (int& from, int& to) const;
    // Plusieurs songs (versions) : la choisie joue ; les autres attendent
    std::vector<SongSlot> allSongs() const;              // toutes (la choisie a jour)
    void setAllSongs (const std::vector<SongSlot>& list, int current);
    int currentSong() const;
    void switchSong (int index);

private:
    Pattern& cur (int group) { return *store[(size_t) group][(size_t) current[(size_t) group]]; }
    const Pattern& cur (int group) const { return *store[(size_t) group][(size_t) current[(size_t) group]]; }
    void choose (int group, int index, bool playing);    // sans verrou
    int sceneRowsLocked (int scene) const;
    int entryRowsLocked (const SongEntry& e) const;
    void startEntry (int row);                           // debut d'une entree : tous les groupes ensemble

    mutable std::mutex lock;
    std::array<std::array<std::unique_ptr<Pattern>, kPatternSlots>, session::kGroups> store;
    std::array<std::array<std::string, kPatternSlots>, session::kGroups> names;
    std::array<std::array<Memo, kPatternSlots>, session::kGroups> memos;   // RC4b4
    std::array<int, session::kGroups> current {};        // pattern choisi
    std::array<int, session::kGroups> queue {};          // pattern suivant (fin du pattern)
    std::array<int, session::kGroups> start {};          // ligne ou le pattern en cours a commence
    struct Once { int slot = -1, more = 0, anchor = 0; bool ended = false; };
    std::array<Once, session::kGroups> once {};          // Drums 2b : voir playOnce
    std::array<bool, session::kGroups> off {};
    std::array<Scene, kPatternSlots> scenes;
    int sceneNow = -1;
    int sceneQueued = -1;                                // scene lancee en lecture : attend la fin des patterns
    std::atomic<int> sceneStarts { 0 };                  // V6t
    std::vector<SongEntry> entries;
    bool songOn = false, loopOn = true, songEnded = false;
    int songPos = 0, songRows = 0, songLen = 16, songStart = 0;
    int loopA = -1, loopB = -1;                          // zone de boucle (blocs), -1 : aucune
    int songJump = -1;                                   // saut demande (fin de mesure)
    int songStartOff = 0;                                // curseur : lignes dans le bloc songStart
    int songSeek = 0, songJumpSeek = 0;                  // a appliquer au prochain debut de bloc
    int seekRow = -1;                                    // l'horloge doit repartir de cette ligne
    int playedSongRow = -1;                              // V6h : voir lastSongRow()
    int anchorRow = -1, anchorMeter = kMeter44;          // Song 3 : ligne de l'horloge ou le bloc en cours a commence (-1 : aucun)
    int gridShift = 0;                                   // Song 3 : la grille 4/4 de l'horloge, decalee si une autre signature vient de jouer
    int sceneMeterLocked (int scene) const;
    bool plainSong() const;                              // tous les blocs en 4/4
    int waitInBar (int row) const;                       // ou en est la mesure (0 : un saut demande peut partir)
    int rowsBefore (int entry) const;                    // lignes des blocs avant celui-ci (verrou pris)
    SongEnd songEndAt {};                                // MA2 : END de la song choisie
    double playedPart = 1;                               // MA2a
    int tailRow = 0;                                     // MA2 : lignes deja jouees apres les scenes
    int tailLocked() const;
    void seekTailLocked();
    void fixCursorLocked();
    std::vector<SongSlot> songList { SongSlot() };       // les songs ; songList[songIndex] = la choisie
    int songIndex = 0;
    void storeSong();                                    // la song en cours -> songList (sans verrou)
    void loadSong (int index);
};

} // namespace seq
