// Fuzzy John DAW Pulses — etat partage de la session (groupe, son, octave...).
// Les valeurs lues par la tache des pads sont atomiques : pas de verrou sur le chemin du son.
// Licence : GPLv3.
#pragma once
#include <QColor>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QList>
#include <QVector>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <atomic>

namespace session {

constexpr int kGroups = 16;           // A-H et A2-H2
constexpr int kSounds = 16;

// Couleurs des groupes A-H (comme les boutons de la Maschine+) ; A2-H2 = ordre inverse.
constexpr std::array<int, 8> kGroupHues { 1, 2, 5, 6, 9, 12, 13, 15 };     // teintes NI
inline const std::array<QColor, 8> kGroupColors {
    QColor (235, 35, 25), QColor (252, 95, 0), QColor (235, 200, 40), QColor (0, 200, 165),
    QColor (25, 90, 240), QColor (105, 55, 240), QColor (230, 40, 225), QColor (240, 20, 70) };
inline const QColor kAccent (252, 95, 0);                                    // orange Fuzzy

inline QString groupName (int g) { return QString (QChar ('A' + g % 8)) + (g >= 8 ? "2" : ""); }
// Couleurs reglables (Settings > Colors) : 16 groupes ; vides = couleur d'usine
inline std::array<QColor, 16>& customGroupColors() { static std::array<QColor, 16> c; return c; }
inline QColor factoryGroupColor (int g) { return g < 8 ? kGroupColors[(size_t) g] : kGroupColors[(size_t) (15 - g)]; }
inline int factoryGroupHue (int g) { return g < 8 ? kGroupHues[(size_t) g] : kGroupHues[(size_t) (15 - g)]; }
// Teinte de la palette NI (0-15) la plus proche d'une couleur (lumieres de la Maschine), d'apres les
// teintes calibrees du pilote (HUE_RGB de mk3_live.py) ; les couleurs d'usine donnent la lumiere de leur
// groupe. Gris et blanc : 16 (blanc). V6y14 : une seule fonction pour les groupes et les pads ; avant,
// les teintes des groupes personnalises etaient decalees (un fuchsia s'allumait en blanc).
inline int niHueOf (const QColor& c)
{
    static constexpr std::array<int, 16> angle { 351, 3, 23, 33, 42, 49, 170, 154, 193, 222, 240, 250, 256, 302, 330, 346 };
    if (c.hsvSaturation() < 40)
        return 16;
    int best = 0, dist = 999;
    for (int i = 0; i < 16; ++i)
        if (const int d = std::abs (c.hsvHue() - angle[(size_t) i]); std::min (d, 360 - d) < dist)
        {
            dist = std::min (d, 360 - d);
            best = i;
        }
    return best;
}
inline int groupHue (int g)
{
    const QColor& c = customGroupColors()[(size_t) g];
    return c.isValid() ? niHueOf (c) : factoryGroupHue (g);
}
// Le premier fichier MIDI (.mid, .midi) parmi des URL glissees (vide sinon)
inline QString midiFileIn (const QList<QUrl>& urls)
{
    for (const QUrl& u : urls)
        if (u.isLocalFile() && (u.toLocalFile().endsWith (".mid", Qt::CaseInsensitive)
                                || u.toLocalFile().endsWith (".midi", Qt::CaseInsensitive)))
            return u.toLocalFile();
    return {};
}

// Bus d'effets (26/12) : un degrade de bleu, du plus clair (1) au plus soutenu (4) ; les autres teintes sont deja celles des groupes
inline QColor busColor (int b)
{
    static const QColor shades[4] { QColor (196, 238, 250), QColor (122, 206, 240), QColor (64, 160, 220), QColor (52, 118, 196) };
    return shades[std::clamp (b, 0, 3)];
}
inline QColor groupColor (int g)
{
    const QColor& c = customGroupColors()[(size_t) (g & 15)];
    return c.isValid() ? c : factoryGroupColor (g);
}

// V6y13 : « #rrggbb » du projet -> couleur (vide ou illisible : non valide)
inline QColor colorFrom (const QString& text)
{
    static const QRegularExpression hex ("^#[0-9a-fA-F]{6}$");
    return hex.match (text).hasMatch() ? QColor (text) : QColor();
}

// Hauteur par defaut d'un son : 1-4 batterie (C4), 5-16 C mineur pentatonique des C3
// (comme le moteur et le prototype).
inline int defaultNote (int sound)
{
    if (sound <= 4)
        return 60;
    static constexpr int scale[5] { 0, 3, 5, 7, 10 };
    const int deg = sound - 5;
    return 48 + scale[deg % 5] + 12 * (deg / 5);
}

// Instruments SFZ / Decent Sampler : « fichier.sfz » (un son) ou « fichier.sfz#key=38 » (un pad d'un kit)
inline bool isInstrumentPath (const QString& path)
{
    const QString p = path.section ('#', 0, 0).toLower();
    return p.endsWith (".sfz") || p.endsWith (".dspreset") || p.endsWith (".sf2") || p.endsWith (".sf3");
}
inline QString instrumentFile (const QString& path) { return path.section ('#', 0, 0); }

inline QString noteName (int note)
{
    static const char* names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return QString ("%1%2").arg (names[note % 12]).arg (note / 12 - 1);
}

inline QString soundName (int sound)
{
    static const char* drums[4] { "Kick", "Snare", "Closed HH", "Open HH" };
    return sound <= 4 ? QString (drums[sound - 1]) : "Note " + noteName (defaultNote (sound));
}

// Sons 1-4 : ONE-SHOT (le son joue jusqu'au bout) ; 5-16 : ADSR (la note tient).
inline bool adsr (int sound) { return sound > 4; }

// ED1 (28/12) : le son d'un pad modifie (Edit Sound) : son fichier d'origine, le WAV fait a partir de lui, et les reglages, pour le
// refaire sans perte ou revenir a l'original. Secondes, dans le sens du fichier (Reverse : l'ouverture est a la fin).
struct SoundEdit
{
    QString original, file;                          // file : ne vaut que si le pad joue ce fichier-la
    bool normalize = false;
    double from = 0, to = 0, fadeIn = 0, fadeOut = 0;   // from, to : la zone Start -> End de ce rendu
    // ED2 : Stretch : du tempo du son (bpm) a newBpm (0 : pas etire) ; bars : le nombre de mesures donne (0 : le tempo a ete tape).
    // Tune : demi-tons. Avec Stretch, from, to et les fondus sont dans le son etire. limit : pas garde (voir LoopDialog::wanted)
    double bars = 0, bpm = 0, newBpm = 0, tune = 0, limit = 0;
    double factor() const { return bpm > 0 && newBpm > 0 ? std::clamp (bpm / newBpm, 0.25, 4.0) : 1.0; }   // duree x factor
    bool sameLength() const { return std::abs (factor() - 1) < 1e-5; }
    bool neutral() const { return ! normalize && fadeIn <= 0 && fadeOut <= 0 && sameLength() && std::abs (tune) < 0.005; }
    bool sameSound (const SoundEdit& e) const        // le meme rendu (a un demi-millieme de seconde pres)
    {
        const auto near = [] (double a, double b) { return std::abs (a - b) < 0.0005; };
        return (neutral() && e.neutral())
            || (normalize == e.normalize && near (from, e.from) && near (to, e.to) && near (fadeIn, e.fadeIn) && near (fadeOut, e.fadeOut)
                && std::abs (factor() - e.factor()) < 1e-4 && std::abs (tune - e.tune) < 0.005);
    }
};

// --- Onglet Multi (V6a) : des blocs audio poses sur une ligne de temps -----------------
// Un bloc est place en secondes, au tempo du moment (State::multiBpm). T2 (25/12, choix 2b) : quand le tempo change, il reste
// a sa mesure (toTempo) ; le son n'est jamais etire. bpm : le tempo auquel il a ete joue, pour lire le bon passage.
struct Clip
{
    QString file;                                    // fichier audio
    double start = 0;                                // debut sur la ligne de temps, en secondes
    double length = 0;                               // duree du fichier (donnee par le moteur)
    double fileIn = 0;                               // V6e : rognage, entree dans le fichier (s)
    double keep = 0;                                 // V6e : duree gardee (s, 0 = jusqu'a la fin)
    double fadeIn = 0, fadeOut = 0;                  // V6f : fondus (s), courbe a puissance constante
    double shown() const                             // duree jouee et dessinee sur la ligne de temps
    {
        const double rest = length > fileIn ? length - fileIn : 0.0;
        return keep > 0 ? (keep < rest || length <= 0 ? keep : rest) : rest;
    }
    void clampFades()                                // V6f : les fondus tiennent dans le bloc
    {
        const double len = shown();
        if (len <= 0)
            return;
        fadeOut = std::clamp (fadeOut, 0.0, len);
        fadeIn = std::clamp (fadeIn, 0.0, len - fadeOut);
    }
    double bpm = 0;                                  // T2 : tempo du bloc (0 : celui du projet) ; pris quand on le depose
    // T2 : la place d'origine, pour y revenir exactement quand on remet l'ancien tempo (et ne pas « modifier » le projet)
    double homeStart = 0, homeBpm = 0, homeNow = -1;
    void toTempo (double from, double to)
    {
        if (homeBpm <= 0 || start != homeNow)        // depose, deplace ou rogne depuis : nouvelle origine
        {
            homeStart = start;
            homeBpm = from;
        }
        start = to == homeBpm ? homeStart : homeStart * homeBpm / to;
        homeNow = start;
    }
    double rate (double projectBpm) const { return bpm > 0 ? projectBpm / bpm : 1.0; }
    int slot = -1;                                   // emplacement dans le moteur (-1 = pas charge)
    QString error;                                   // fichier illisible : la raison
    QVector<float> peaks;                            // 256 crêtes, pour le dessin
    bool loop = false;                               // MA2 : « Loop This Block » : l'audio seul tourne sur ce bloc
    bool known() const { return ! peaks.isEmpty() && error.isEmpty(); }   // MA2 : le moteur a lu le fichier : sa duree est la vraie
    // ED3 (28/12) : Edit Sound sur un bloc : ne compte que si le bloc joue ce fichier-la (comme pour un pad)
    SoundEdit edit;
    bool edited() const { return ! file.isEmpty() && ! edit.original.isEmpty() && edit.file == file; }
    const QString& sourceFile() const { return edited() ? edit.original : file; }   // pour le nom affiche
    QByteArray wave;                                 // S2b : une crête par milliseconde (0-255) ; vide : pas encore recue
};

using BusSends = std::array<int, 4>;                // BUS2 (26/12) : ce qu'un son, un groupe ou une piste envoie aux 4 bus (0-127)
inline bool anySend (const BusSends& s) { return std::any_of (s.begin(), s.end(), [] (int v) { return v > 0; }); }

struct MultiTrack
{
    QString name;
    bool mute = false, solo = false;
    bool armed = false;                              // bouton R : prête pour l'ecriture (V6a1)
    int volume = 100;
    int pan = 64;                                    // lot 3 (08/12) : 0 gauche, 64 centre, 127 droite
    int height = 56;                                 // hauteur de la ligne, reglable (18 a 220)
    int out = 0;                                     // E3 : sortie : 0 = Main (1-2), 1 = 3-4... ; 101 : Main et 3-4
    BusSends sends {};                               // BUS2
    QVector<Clip> clips;
    bool picked = false;                             // MA1 : choisie (Cmd / Shift + clic sur son nom) ; pas enregistre
};

// V6p : un pas de l'arpege (mini sequenceur), et le motif d'un groupe
struct ArpStep
{
    bool on = true;                                  // pas joue (sinon : silence)
    int velocity = 100;                              // % de la force de frappe (10 a 200)
    int length = 1;                                  // 0 courte, 1 normale, 2 liee (jusqu'au pas suivant joue)
    int transpose = 0;                               // demi-tons (-24 a +24)
    int ratchet = 1;                                 // notes rapides sur le pas (1 a 4)
    int chance = 100;                                // % de chances de jouer
    bool operator== (const ArpStep&) const = default;
};

struct ArpPattern
{
    std::array<ArpStep, 16> steps {};
    int count = 16;                                  // nombre de pas joues (1 a 16)
    int swing = 0;                                   // % : les pas pairs (2, 4...) en retard, jusqu'a 1/2 pas
    bool operator== (const ArpPattern&) const = default;
};

// V6s : l'arpege d'un son (une propriete du son, comme son volume) : allume ou non, et ses
// reglages a lui. Il ne s'applique qu'au jeu en direct (jamais aux notes du pattern).
struct SoundArp
{
    bool on = false;
    int rate = 5;                                    // 1/16 (NoteRepeat::rateName ; V6s3 : 0 = 1/2)
    int dir = 0;                                     // Up, Down, Up&Down, Down&Up, Random
    int octaves = 0;                                 // -3 a +3
    ArpPattern pattern {};
    bool operator== (const SoundArp&) const = default;
};

struct State
{
    std::atomic<int> group { 0 };     // 0-15
    std::atomic<int> sound { 5 };     // son joue au clavier (1-16)
    std::atomic<int> octave { 3 };    // clavier : C3 en bas
    std::atomic<int> pcOctave { 3 };  // A2b : octave des touches de l'ordinateur quand elle est separee (reglage)
    std::atomic<int> velocity { 100 };
    std::array<std::atomic<int>, kGroups> groupVolume;   // mixeur, 0-127 (100 = normal)
    // 31/12 : MIDI OUT du groupe dans CE projet : -1 = comme le reglage general (Settings > MIDI), 0 = sons de l'appli, 1-16 = canal
    struct GroupMidi { int channel = -1; bool plusApp = false, drums = false; bool operator== (const GroupMidi&) const = default; };
    std::array<GroupMidi, kGroups> groupMidi {};
    std::array<int, kGroups> groupOut {};            // E3 (24/12) : sortie du groupe : 0 = Main (1-2), 1 = 3-4, 2 = 5-6... ; 101 : Main et 3-4
    std::array<std::atomic<int>, kGroups> groupPan;
    // lot 6 (09/12) : decalage des notes des pads du groupe (Pad mode), en demi-tons (-48..+48) ;
    // les samples simples et la batterie de synthese ne sont pas decales (une batterie reste juste)
    std::array<std::atomic<int>, kGroups> padShift {};
    // lot 6b (09/12) : tonalite de chaque groupe (root 0-11, gamme : index de l'onglet Keyboard, octave
    // 0-7), et groupes lies (LINK, comme le pilote) : changer la tonalite d'un groupe lie change tous
    // les groupes lies. Dans le projet : cle de groupe « key », cle « linked » (les memes que le pilote).
    struct GroupKey { int root = 0; int scale = 2; int octave = 3; int pcOctave = -1; };   // A2b : -1 = comme octave
    std::array<GroupKey, kGroups> groupKey {};
    // RC4b4 : fiche du projet (BPM, tonalite : ceux du projet) : accords par partie, point important, notes
    struct ProjectNotes
    {
        std::array<QString, 5> chords;               // Intro, Verse, Chorus, Bridge, Outro
        QString important, notes;
        bool operator== (const ProjectNotes&) const = default;
    };
    ProjectNotes notes;
    std::array<bool, kGroups> keyLinked {};
    bool keysInProject = false;                      // le projet lu avait des tonalites
    // RC4b2c : mode des pads de chaque groupe (0 Pad, 1 Keyboard, 2 Chords) et son reglage d'accords
    struct ChordChoice { int mode = -1, harmony = 2, set = 0, custom = 0, user = 0; bool operator== (const ChordChoice&) const = default; };
    struct GroupPads
    {
        int mode = 0;
        int chordMode = 0;                           // menu Chords (0 = off)
        int lastChord = 0;                           // dernier menu Chords choisi (0 = jamais : reglages en cours)
        int harmony = 0, chordSet = 0, customChord = 0, userBank = 0;
        bool roles = false;                          // Drums 1a : onglet Drums : roles des lignes (01 Kick...) montres ;
                                                     // Song 2a (25/12) : eteint au depart ; un projet deja enregistre ne change pas (cle absente = montres)
                                                     // projet : cle du groupe « drum_roles » (hors app_pads, que le pilote filtre)
        QStringList roleNames;                       // Drums 2c1 : roles du kit (roles.txt), 16 textes ; vide : roles fixes ;
                                                     // projet : cle du groupe « drum_role_names » (le pilote la garde)
        ChordChoice pc;                              // C3 : accords de l'ordinateur quand ils sont separes (reglage) ; mode -1 : jamais choisis ;
                                                     // projet : cle du groupe « pc_chords »
        bool operator== (const GroupPads&) const = default;
    };
    std::array<GroupPads, kGroups> groupPads {};
    std::atomic<int> swing { 0 };                        // 0-100 % : une double-croche sur deux plus tard      // mixeur : stereo du groupe (0 G, 64 centre, 127 D)
    std::atomic<int> masterVolume { 100 };
    // AV1 : toutes les pistes audio ensemble (voie AUDIO du Mixer) ; solo : on n'entend qu'elles, et les groupes en solo
    std::atomic<int> audioVolume { 100 };
    std::atomic<bool> audioMute { false }, audioSolo { false };
    bool audioAudible() const { return ! audioMute && ! anyBusSolo() && ! multiSilencedByPads(); }
    std::atomic<bool> allMute { false };             // Mute general (26/12) : jamais dans le projet, eteint au demarrage

    // Onglet Multi (V6a) : pistes ajoutees a la demande. Lu et ecrit par la tache de l'interface.
    QVector<MultiTrack> multi;
    bool loopAllAudio = false;                       // MA2 : « Loop All the Audio »
    double multiBpm = 120;                           // T2 : tempo pour lequel les debuts des blocs sont donnes

    // Effets en insert (V5b) : 4 par groupe (chaines 0-15) et 4 sur le master (chaine 16).
    // V5g : 4 de plus par son (chaines 17 et au-dela, 17 + groupe x 16 + son - 1).
    // Chemin du fichier .fzplugin de l'effet ("" = case vide) ; bypass = l'effet ne travaille pas.
    static constexpr int kFxSlots = 4, kMasterFx = kGroups, kSoundFxBase = kGroups + 1;
    static constexpr int kMultiFxBase = kSoundFxBase + kGroups * 16;   // V6a1 : pistes de l'onglet Multi
    static constexpr int kMultiFxTracks = 16;        // les 16 premieres pistes audio ont leurs effets
    static constexpr int kBusFxBase = kMultiFxBase + kMultiFxTracks;   // BUS1 (26/12) : 4 bus d'effets
    static constexpr int kBuses = 4;
    static constexpr int kFxChains = kBusFxBase + kBuses;
    static int busFxChain (int bus) { return kBusFxBase + bus; }
    // BUS1 : « Bus 1 » a « Bus 4 » (pas de lettres : ce sont les groupes), un nom libre (« 1 Reverb »), volume, pan, M, S, sortie ;
    // groupSend : ce que chaque groupe envoie a chaque bus (0-127, 100 = autant que le son), apres son volume et ses effets
    std::array<QString, kBuses> busName {};
    std::array<std::atomic<int>, kBuses> busVolume { 100, 100, 100, 100 }, busPan { 64, 64, 64, 64 };
    std::array<std::atomic<bool>, kBuses> busMute {}, busSolo {};
    std::array<int, kBuses> busOut {};               // comme groupOut
    std::array<BusSends, kGroups> groupSend {};
    std::array<BusSends, kGroups * 16> soundSend {};   // BUS2 : apres le volume et les effets du son ; s'ajoute a celui du groupe
    bool showBuses = true;                           // les envois se voient (bouton « Buses » du Mixer ; pas dans le projet)
    static constexpr int kBusNameMax = 12;
    QString busTitle (int bus) const
    {
        const QString& name = busName[(size_t) bus];
        return name.isEmpty() ? QString ("Bus %1").arg (bus + 1) : QString ("%1 %2").arg (bus + 1).arg (name);
    }
    bool anyBusSolo() const { return std::any_of (busSolo.begin(), busSolo.end(), [] (const auto& s) { return s.load(); }); }
    bool busAudible (int bus) const { return ! busMute[(size_t) bus] && (! anyBusSolo() || busSolo[(size_t) bus]); }
    // BUS3a (choix 1a) : un bus dont les effets sont coupes (bouton FX, ou chacun de ses effets) ne recoit plus rien ; ce qui sonnait
    // finit. Sans cela, il jouerait une copie du son sans effet : plus fort, au lieu de moins de reverb
    bool busClosed (int bus) const
    {
        const size_t c = (size_t) busFxChain (bus);
        bool any = false, playing = false;
        for (size_t k = 0; k < (size_t) kFxSlots; ++k)
            if (! fxPath[c][k].isEmpty())
            {
                any = true;
                playing |= ! fxBypass[c][k];
            }
        return any && (fxChainOff[c] || ! playing);
    }
    void clearBuses()                                // nouveau projet : tout au depart (leurs effets : clearFx ; M / S : clearMuteSolo)
    {
        for (size_t b = 0; b < (size_t) kBuses; ++b)
        {
            busName[b].clear();
            busVolume[b] = 100;
            busPan[b] = 64;
            busOut[b] = 0;
        }
        for (auto& g : groupSend) g.fill (0);
        for (auto& s : soundSend) s.fill (0);
    }
    static int soundFxChain (int g, int sound) { return kSoundFxBase + index (g, sound); }
    static int multiFxChain (int track) { return kMultiFxBase + track; }
    std::array<std::array<QString, kFxSlots>, kFxChains> fxPath {};
    std::array<std::array<bool, kFxSlots>, kFxChains> fxBypass {};
    // V6z1 : liens des encodeurs de la page PARAMS (pages USER), en JSON compact :
    // {"plugin": nom du plugin, "links": [[place, index du parametre, nom], ...]} ; vide : aucun.
    // Le nom du plugin dit pour quel plugin ils valent (un autre plugin pose ensuite : ils ne comptent plus).
    std::array<std::array<QString, kFxSlots>, kFxChains> fxParams {};
    // V5d : bouton FX de la voie — toute la chaine court-circuitee (les effets restent en place)
    std::array<bool, kFxChains> fxChainOff {};
    void clearFx()
    {
        for (auto& c : fxPath) for (auto& p : c) p.clear();
        for (auto& c : fxParams) for (auto& p : c) p.clear();
        for (auto& c : fxBypass) c.fill (false);
        fxChainOff.fill (false);
    }
    bool hasFx (int chain) const
    {
        for (const auto& p : fxPath[(size_t) chain])
            if (! p.isEmpty()) return true;
        return false;
    }

    // Mute / solo, comme le prototype : un groupe joue s'il n'est pas coupe et, si un solo
    // existe, s'il en fait partie ; un son pareil, mais le solo d'un son vaut dans son groupe.
    std::array<std::atomic<bool>, kGroups> groupMute {}, groupSolo {};
    std::array<QString, kGroups> groupLabel {};   // nom du groupe (8 lettres max, comme la Maschine)
    std::array<SoundArp, kGroups * 16> soundArp {};   // V6s : arpege de chaque son (projet)
    std::array<std::atomic<bool>, kGroups * 16> soundMute {}, soundSolo {};   // groupe * 16 + son - 1
    bool muteSoloInProject = false;                  // A2b : le projet lu avait ses Mute / Solo (cle « mute_solo »)
    void clearMuteSolo()                             // A2b : plus aucun Mute / Solo de groupe ni de son
    {
        for (auto& b : groupMute) b = false;
        for (auto& b : groupSolo) b = false;
        for (auto& b : soundMute) b = false;
        for (auto& b : soundSolo) b = false;
        for (auto& b : busMute) b = false;           // BUS1
        for (auto& b : busSolo) b = false;
        audioMute = audioSolo = false;               // AV1
    }

    // V6i : « Solo affects all » (projet) : un solo n'importe ou (groupe, son, piste du Multi)
    // fait taire tout ce qui n'est pas en solo. multiSolo : une piste du Multi est en solo (tenu a
    // jour par l'interface, lu par l'horloge).
    std::atomic<bool> soloAll { false };
    std::atomic<bool> multiSolo { false };
    bool groupHasSoundSolo (int g) const
    {
        for (int s = 0; s < 16; ++s)
            if (soundSolo[(size_t) (g * 16 + s)])
                return true;
        return false;
    }
    bool anyPadSolo() const
    {
        for (const auto& s : groupSolo) if (s) return true;
        for (const auto& s : soundSolo) if (s) return true;
        return false;
    }
    bool groupAudible (int g) const
    {
        if (groupMute[(size_t) g])
            return false;
        if (soloAll)                                 // V6i : solo commun
        {
            if (multiSolo || audioSolo || anyPadSolo())
                return groupSolo[(size_t) g] || groupHasSoundSolo (g);
            return true;
        }
        for (const auto& s : groupSolo)
            if (s)
                return groupSolo[(size_t) g];
        return ! audioSolo;                          // AV1
    }
    // V6i : les pistes du Multi se taisent toutes (solo commun, solo cote pads, aucun dans le Multi)
    bool multiSilencedByPads() const { return soloAll && ! multiSolo && ! audioSolo && anyPadSolo(); }
    bool multiSilenced() const { return audioMute || multiSilencedByPads(); }   // AV1
    bool soundAudible (int g, int sound) const       // son 1-16
    {
        const size_t i = (size_t) (g * 16 + sound - 1);
        if (soundMute[i])
            return false;
        for (int s = 0; s < 16; ++s)
            if (soundSolo[(size_t) (g * 16 + s)])
                return soundSolo[i];
        return true;
    }
    bool audible (int g, int sound) const { return groupAudible (g) && soundAudible (g, sound); }
    // Ecoute d'un pattern (Play des listes) : seul ce groupe joue, sans toucher a Mute / Solo
    std::atomic<int> audition { -1 };
    bool playAudible (int g, int sound) const
    {
        const int a = audition.load();
        return (a < 0 || a == g) && audible (g, sound);
    }
    // 'M' coupe, 'S' solo, 'm' muet a cause d'un solo ailleurs, 0 sinon
    char soundTag (int g, int sound) const
    {
        const size_t i = (size_t) (g * 16 + sound - 1);
        return soundMute[i] ? 'M' : soundSolo[i] ? 'S' : soundAudible (g, sound) ? 0 : 'm';
    }

    // Sample de chaque son (chemin du fichier ; vide = son de synthese). Interface seulement.
    std::array<QString, kGroups * 16> samples;
    // ED1 : un autre fichier pose sur le pad (kit, Load, Maschine...) : l'edition ne compte plus, sans rien avoir a effacer
    std::array<SoundEdit, kGroups * 16> soundEdit {};
    bool edited (size_t i) const { return ! samples[i].isEmpty() && ! soundEdit[i].original.isEmpty() && soundEdit[i].file == samples[i]; }
    const QString& sourceFile (size_t i) const { return edited (i) ? soundEdit[i].original : samples[i]; }   // pour le nom, le kit d'ou il vient
    // V6y13 : couleur donnee au son (non valide = celle du groupe) ; elle suit le son (copier, deplacer)
    std::array<QColor, kGroups * 16> soundColor;
    QColor padColor (int g, int sound) const { const QColor& c = soundColor[(size_t) index (g, sound)]; return c.isValid() ? c : groupColor (g); }
    int padHue (int g, int sound) const { const QColor& c = soundColor[(size_t) index (g, sound)]; return c.isValid() ? niHueOf (c) : groupHue (g); }
    std::array<QString, kGroups * 16> soundLabel;    // V6r : nom donne au son (vide = nom automatique), 16 lettres max

    // Comment joue chaque son : One-shot (va au bout), Gate (s'arrete au relachement),
    // Loop (boucle de loopStart a loopEnd, fractions du fichier, tant que la note tient)
    // LoopSP : boucle verrouillee (facon SP-404) : un appui lance la boucle, un 2e l'arrete
    // Audio / AudioSP (V5f) : le fichier se lit en entier, sans limite de duree. Audio part au
    // premier appui et va au bout ; Audio SP s'arrete au deuxieme appui, comme Loop SP.
    enum PlayMode { OneShot = 0, Gate = 1, Loop = 2, LoopSP = 3, Audio = 4, AudioSP = 5 };
    static constexpr int kPlayModes = 6;
    static constexpr int kAudioMaxSeconds = 600;     // 10 minutes par son en mode Audio
    std::array<std::atomic<bool>, kGroups * 16> spLatched {};   // boucle SP en marche
    std::array<std::atomic<int>, kGroups * 16> spNote {};       // la note envoyee (pour l'arreter)
    bool looped (int g, int sound) const { const int m = mode (g, sound); return m == Loop || m == LoopSP; }
    bool isAudio (int g, int sound) const { const int m = mode (g, sound); return m == Audio || m == AudioSP; }
    // Un appui lance, le suivant arrete (Loop SP et Audio SP)
    bool latchedMode (int g, int sound) const { const int m = mode (g, sound); return m == LoopSP || m == AudioSP; }
    bool anySpLatched() const { for (const auto& l : spLatched) if (l) return true; return false; }
    // Sons lies (un pad joue aussi d'autres sons, tous groupes) et coupures (un pad coupe des sons) :
    // un bit par son (groupe x 16 + son - 1), 4 x 64 bits
    using SoundMask = std::array<std::atomic<std::uint64_t>, 4>;
    std::array<SoundMask, kGroups * 16> linkMask {}, cutMask {};
    static bool hasBit (const SoundMask& m, int j) { return (m[(size_t) j / 64].load() >> (j % 64)) & 1u; }
    static void setBit (SoundMask& m, int j, bool on)
    {
        const std::uint64_t bit = std::uint64_t (1) << (j % 64);
        on ? m[(size_t) j / 64].fetch_or (bit) : m[(size_t) j / 64].fetch_and (~bit);
    }
    static bool anyBit (const SoundMask& m) { for (const auto& w : m) if (w.load()) return true; return false; }
    static void clearMask (SoundMask& m) { for (auto& w : m) w = 0; }
    std::array<std::atomic<int>, kGroups * 16> playMode {};
    std::array<std::atomic<float>, kGroups * 16> loopStart {}, loopEnd {};
    std::array<std::atomic<int>, kGroups * 16> releaseMs {};

    // Synthe de chaque son, comme le pilote : -1 = celui du pad (A-H : batterie 1-4, Tone 5-16 ;
    // A2-H2 : aucun), 0 = aucun (« None » : son vide), 1-5 = Kick, Snare, Closed HH, Open HH, Tone
    std::array<std::atomic<int>, kGroups * 16> synth {};
    // Le son a un instrument (sample ou synthe) ? Sinon il ne joue pas et son pad est eteint.
    // Tenu a jour par l'interface (lu aussi par la lecture du pattern).
    std::array<std::atomic<bool>, kGroups * 16> hasInstrument {};
    static int defaultSynth (int sound) { return sound <= 4 ? sound : 5; }
    int effSynth (int g, int sound) const
    {
        const int v = synth[(size_t) index (g, sound)];
        return v >= 0 ? v : g >= 8 ? 0 : defaultSynth (sound);
    }

    static int index (int g, int sound) { return g * 16 + sound - 1; }

    // Reglages de chaque son, comme le pilote (« volume » et « params » : Volume, Pan, Pitch, Cutoff)
    std::array<std::atomic<int>, kGroups * 16> soundVolume {};   // 0-127, 100 = tel quel
    std::array<std::atomic<int>, kGroups * 16> soundPan {};      // 0-127, 64 = centre
    std::array<int, kGroups * 16> soundOut = [] { std::array<int, kGroups * 16> a {}; a.fill (-1); return a; }();   // E3 : -1 = comme son groupe
    static constexpr int kPairs = 8;                 // paires de sorties au plus (comme le moteur)
    static constexpr int kBoth = 100;                // kBoth + paire : sur le Main ET sur cette paire (casque d'un musicien)
    static int validOut (int out, int least = 0) { return out > kBoth && out < kBoth + kPairs ? out : std::clamp (out, least, kPairs - 1); }
    std::array<std::atomic<int>, kGroups * 16> soundPitch {};    // 64 = hauteur d'origine, 1 pas = 1 demi-ton
    std::array<std::atomic<int>, kGroups * 16> soundCutoff {};   // garde pour le filtre (pas encore dans le moteur)
    std::array<std::atomic<bool>, kGroups * 16> soundReverse {}; // sample joue a l'envers
    std::array<QString, kGroups * 16> soundParams {};   // V6z1 : liens PARAMS du son (comme fxParams)
    std::array<int, kGroups * 16> soundMoves {};                 // T1 : Transpose Notes : 0 = selon le son, 1 = toujours, 2 = jamais
    std::array<int, kGroups * 16> soundKeepBelow {};             // T1 : notes sous celle-ci : jamais transposees (touches de fonction) ; 0 = aucune
    std::array<std::atomic<int>, kGroups * 16> soundPoly {};     // polyphonie : notes en meme temps (1-16)
    static constexpr int kPoly = 16;                 // au depart (28/12, sa demande ; avant : 4)
    // Sans cle « polyphony » dans un projet : 4, comme avant (un ancien morceau ne change pas) ; pad vide : la valeur de depart
    int polyUnwritten (int g, int sound) const { return samples[(size_t) index (g, sound)].isEmpty() && effSynth (g, sound) == 0 ? kPoly : 4; }
    int pitchSemitones (int g, int sound) const { return std::clamp (soundPitch[(size_t) index (g, sound)].load() - 64, -24, 24); }
    int pitched (int g, int sound, int note) const { return std::clamp (note + pitchSemitones (g, sound), 0, 127); }
    // lot 6 : ce son suit-il le decalage des pads ? Oui : plugin, instrument (SFZ...), synthe melodique ;
    // non : sample simple, batterie de synthese (1-4)
    bool followsPadShift (int g, int sound) const
    {
        const QString& path = samples[(size_t) index (g, sound)];
        if (! path.isEmpty())
            return path.endsWith (".fzplugin", Qt::CaseInsensitive) || isInstrumentPath (path);
        const int syn = effSynth (g, sound);
        return ! (syn >= 1 && syn <= 4);
    }
    // lot 6 : note jouee par le pad en Pad mode (note du son + decalage du groupe, si le son le suit)
    int padNote (int g, int sound) const
    {
        const int shift = followsPadShift (g, sound) ? padShift[(size_t) std::clamp (g, 0, kGroups - 1)].load() : 0;
        return std::clamp (defaultNote (sound) + shift, 0, 127);
    }
    // Pan du son + pan du groupe (comme le pilote)
    int pan (int g, int sound) const
    {
        return std::clamp (soundPan[(size_t) index (g, sound)] + groupPan[(size_t) std::clamp (g, 0, kGroups - 1)] - 64, 0, 127);
    }
    // Velocite envoyee au moteur pour un son. 08/12 (option B) : c'est la force de frappe jouee ;
    // le volume du son, du groupe et master part au moteur a part (soundOutVolume,
    // /fuzzy/proto/sound/volume) et agit sur le son produit. Volume 0 : pas de note.
    int outVelocity (int g, int sound, int velocity) const
    {
        return soundOutVolume (g, sound) <= 0 ? 0 : std::clamp (velocity, 1, 127);
    }
    // 08/12 : volume d'un son pour le moteur, en pour mille (son x groupe x master ; 1000 = tel quel)
    int soundOutVolume (int g, int sound) const
    {
        const double v = soundVolume[(size_t) index (g, sound)].load() / 100.0
                         * groupVolume[(size_t) std::clamp (g, 0, kGroups - 1)].load() / 100.0 * masterVolume.load() / 100.0;
        return (int) std::lround (v * 1000.0);
    }
    void resetSoundSettings (size_t i)
    {
        soundColor[i] = QColor();                    // V6y13 : couleur du groupe
        soundLabel[i].clear();                       // V6r : pad vide / son par defaut : nom automatique
        soundArp[i] = {};                            // V6s : pas d'arpege
        soundParams[i].clear();                      // V6z1 : pas de liens PARAMS
        soundVolume[i] = 100;
        soundPan[i] = 64;
        soundOut[i] = -1;                            // E3
        soundSend[i] = {};                           // BUS2
        soundPitch[i] = 64;
        soundCutoff[i] = 90;
        soundReverse[i] = false;
        soundPoly[i] = kPoly;
        soundMoves[i] = soundKeepBelow[i] = 0;       // T1
    }
    int poly (int g, int sound) const { return std::clamp (soundPoly[(size_t) index (g, sound)].load(), 1, 16); }
    int mode (int g, int sound) const { return playMode[(size_t) index (g, sound)]; }
    bool held (int g, int sound) const { const int m = mode (g, sound); return m != OneShot && m != Audio; }
    static int defaultMode (int sound) { return sound <= 4 ? OneShot : Gate; }  // batterie / notes

    void resetSounds()                               // nouveau projet : sons par defaut
    {
        for (int i = 0; i < kGroups * 16; ++i)
        {
            samples[(size_t) i].clear();
            soundEdit[(size_t) i] = {};             // ED1
            playMode[(size_t) i] = defaultMode (i % 16 + 1);
            loopStart[(size_t) i] = 0.0f;
            loopEnd[(size_t) i] = 1.0f;
            releaseMs[(size_t) i] = 150;
            // Nouveau projet : seul le groupe A a ses sons (synthes du pad) ; les autres sont vides
            // (« None » ecrit dans le projet : le pilote les voit vides aussi)
            synth[(size_t) i] = i < 16 ? -1 : i < 8 * 16 ? 0 : -1;
            hasInstrument[(size_t) i] = i < 16;
            resetSoundSettings ((size_t) i);
            clearMask (linkMask[(size_t) i]);       // ni liens ni coupures
            clearMask (cutMask[(size_t) i]);
        }
    }

    State()
    {
        for (auto& v : groupVolume) v = 100;
        for (auto& v : groupPan) v = 64;
        for (auto& v : padShift) v = 0;
        groupKey.fill ({});
        keyLinked.fill (false);
        keysInProject = false;
        for (int i = 0; i < kGroups * 16; ++i)
        {
            playMode[(size_t) i] = defaultMode (i % 16 + 1);
            loopEnd[(size_t) i] = 1.0f;
            releaseMs[(size_t) i] = 150;
            synth[(size_t) i] = i < 16 ? -1 : i < 8 * 16 ? 0 : -1;   // seul A a ses sons
            hasInstrument[(size_t) i] = i < 16;
            resetSoundSettings ((size_t) i);
        }
    }
};

// « A » ou « A DRUMS » : la lettre reste, le nom s'ajoute
constexpr int kGroupLabelMax = 16;   // RC5a : nom d'un groupe (avant : 8)

inline QString groupTitle (const State& s, int g)
{
    const QString& l = s.groupLabel[(size_t) g];
    return l.isEmpty() ? groupName (g) : groupName (g) + " " + l;
}

} // namespace session
