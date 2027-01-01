// Fuzzy John DAW Pulses — onglet Keyboard : grand clavier visuel comme l'ecran droit du pilote
// (notes jouees allumees, gamme en couleur, nom de l'accord), gammes et accords (Harmonizer,
// Chord Sets) identiques au pilote. Licence : GPLv3.
#pragma once
#include "session.h"
#include "sequencer.h"

#include <functional>
#include <QHash>
#include <QSet>
#include <QMap>
#include <QList>
#include <QTimer>
#include <QWidget>

namespace music {

// Reglages du clavier (gamme et accords), partages par la fenetre et la vue
struct KeySettings
{
    int root = 0;                                    // tonique : 0 = C ... 11 = B
    int scale = 0;                                   // >= 0 : music::scales() (0 = Chromatic) ; < 0 : personnalisee (-1 = la 1re)
    int chordMode = 0;                               // 0 aucun, 1 Harmonizer, 2 Chord Set, 3 accord personnalise, 4 User
    int harmony = 2;                                 // index dans music::harmonies() (1-3-5)
    int chordSet = 0;                                // index dans music::chordSets()
    int customChord = 0;                             // index dans customChords()
    int userBank = 0;                                // User 1-10 (accords perso, comme le pilote)
};

// Gammes et accords personnalises (enregistres dans les reglages de l'app)
struct Custom { QString name; std::vector<int> notes; };   // gamme : degres 0-11 ; accord : intervalles
std::vector<Custom>& customScales();
std::vector<Custom>& customChords();
void loadCustom();
void saveCustom();
// Accords USER : 10 banques de 12 accords (intervalles depuis la tonique de l'octave), le meme
// fichier que le pilote Maschine (user_chords.json) : ce qui est cree d'un cote se retrouve de l'autre
constexpr int kUserBanks = 10;
std::vector<std::vector<std::vector<int>>>& userChords();
QString userChordsFile();                        // le fichier utilise (a cote du pilote, sinon les reglages)
void loadUserChords();
bool saveUserChords();
int userCount (int bank);                        // accords remplis dans une banque
const std::vector<int>& scaleSteps (int scale);        // gamme fournie (>= 0) ou personnalisee (< 0)
int customScaleId (int index);                          // index personnalise -> valeur de « scale »

bool inScale (int note, const KeySettings& k);
QList<int> chordFor (int note, const KeySettings& k);   // notes jouees pour une touche (accord compris)
QString chordTitle (const QList<int>& notes);            // K1 : « Dm » seulement si l'accord est connu (3 notes, ou une quinte), sinon vide
QString chordTip (const QList<int>& notes);              // K1 : info-bulle : « Dm    D4  F4  A4 » ; vide pour une note seule
QList<int> notesOf (const seq::Cell& c);                 // K1 : les notes d'une case
QString chordName (QList<int> notes);                    // « Cm7 », sinon les notes
QString scaleLabel (int index);                          // « Major : Lydian », « Custom : Ma gamme »
QString chordLabel (const KeySettings& k);              // « Harmonizer 1-3-5 », « Custom : Jazz 9 »...

} // namespace music

class KeyboardView : public QWidget
{
    Q_OBJECT
public:
    KeyboardView (const session::State& state, const music::KeySettings& keys, QWidget* parent = nullptr);
    void setActive (int note, bool on);              // note tenue (clavier, souris, Maschine, MIDI) : allumee ou eteinte
    void clearActive() { held.clear(); flashes.clear(); update(); }   // RC3b : PANIC, boucles arretees : tout s'eteint
    void flash (int note, int ms);                   // note jouee par le pattern
    void clearFlashes() { flashes.clear(); update(); }   // 03/12 : Stop : les notes du pattern s'eteignent
    void setKeyLabels (const QMap<int, QString>& labels) { keyLabels = labels; update(); }   // lettres de l'ordinateur (note -> lettre)
    void setColorScale (bool on) { colorScale = on; update(); }   // gamme en couleur, ou touches classiques
    QSize sizeHint() const override { return { 900, 260 }; }
    QSize minimumSizeHint() const override { return { 420, 140 }; }

    // Song 2 (25/12) : l'Arp du son choisi, comme sur l'ecran droit de la Maschine : notes tenues allumees doucement, celle qui
    // sonne en plein ; « ARP » en haut a gauche tant qu'il est allume (sinon rien n'expliquait ce qu'on entend)
    struct ArpLights { bool on = false; QList<int> keys, held, sounding; };   // keys : touches appuyees ; held : leurs notes (accord)
    std::function<ArpLights()> arpLights;

    // C1 (22/12) : pour le clavier de l'ecran droit de la Maschine
    const QSet<int>& heldNotes() const { return held; }
    QList<int> flashNotes() const { return flashes.keys(); }
    int paints = 0;                                  // (tests)

signals:
    void keyPressed (int note);
    void keyReleased (int note);

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;

private:
    int firstNote() const;                           // do grave affiche (suit l'octave)
    QRectF keyRect (int note) const;
    int noteAt (const QPointF& p) const;
    QList<int> activeNotes() const;
    // OPT1 (1/01) : tout ce que le dessin montre. Il se redessine quand l'un d'eux change (avant : 25 fois par seconde, tout le temps)
    struct Look
    {
        QColor color;
        QList<int> active, soft, named;              // jouees ; tenues par l'Arp ; celles dont on ecrit le nom
        bool arp = false, colorScale = true;
        int first = 0, sound = 0, root = 0;
        quint32 scale = 0;                           // les 12 notes de la gamme (0 : Chromatic, rien a marquer)
        QString keys;                                // « D Minor | Harmonizer 1-3-5 »
        QMap<int, QString> labels;
        bool operator== (const Look&) const = default;
    };
    Look look() const;
    Look drawn;

    const session::State& state;
    const music::KeySettings& keys;
    QSet<int> held;                                  // RC3b : plus un compteur (2 debuts pour 1 fin : restait allumee)
    QHash<int, qint64> flashes;                      // note -> fin d'allumage (ms)
    QTimer tick;
    int mouseNote = -1;
    QMap<int, QString> keyLabels;
    bool colorScale = true;
    static constexpr int kOctaves = 4, kTop = 46;
};
