// Fuzzy VJing Player — le MIDI : les appareils ecoutes, et ce que chaque touche ou potentiometre commande. Licence : GPLv3.
// Un fil a part cherche les appareils et suit les branchements : l'interface et l'image n'attendent jamais le MIDI.
// Seuls les appareils coches sont ecoutes : une note jouee pour DAW Pulses ne lance pas une video par surprise.
#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace midi
{
struct Message
{
    enum Kind { Note, Control, Bend, Program };
    QString device;
    Kind kind = Note;
    int channel = 1, number = 0;                      // canal de 1 a 16
    double value = 0;                                 // de 0 a 1
    bool down = false;                                // touche enfoncee
    bool isKnob() const { return kind == Control || kind == Bend; }
    QString key() const;                              // qui l'a envoye : appareil, sorte, canal, numero
};
std::optional<Message> parse (const QString& device, const unsigned char* bytes, size_t size);
QString nameOfNote (int note);                        // 60 = C3, comme sur la Maschine
QString nameOfKey (const QString& key);               // « nanoKEY, key C2 (48) »

class Input : public QObject
{
    Q_OBJECT
public:
    explicit Input (QObject* parent = nullptr);
    ~Input() override;
    void start();
    QStringList present() const;                      // les appareils branches
    QStringList listened() const { return chosen; }   // les coches, branches ou non
    void setListened (const QStringList& names);
    // L'horloge (F8, Start, Continue, Stop, place dans le morceau) : tout droit, dans le fil du MIDI. A donner avant start()
    std::function<void (const QString& device, int status, int position)> onClock;
signals:
    void received (const midi::Message& m);           // toujours dans le fil de l'interface
    void devicesChanged();
    void lost (const QString& device);                // debranche, ou plus ecoute
private:
    void run();
    QStringList chosen;
    mutable std::mutex lock;
    std::condition_variable wake;
    QStringList names, wanted;                        // sous le verrou
    bool quit = false, asked = false;
    std::thread thread;
};

// Ce que commande chaque touche. Une touche fait une chose ; une commande peut avoir une touche par appareil
class Map
{
public:
    bool notes = true;                                // les 16 clips sur 16 notes a la suite, pour tous les appareils
    int first = 36;                                   // C1, le pad 1 d'une Maschine
    // Un groupe de DAW Pulses joue les clips : ses 16 pads, ses patterns. Son port « Fuzzy » envoie une note de batterie par pad
    bool group = true;
    int groupChannel = 0;                             // 1 a 16 ; 0 : tous
    static bool isPulses (const QString& device) { return device == "Fuzzy" || device.endsWith (":Fuzzy"); }      // sous Linux, precede du nom du moteur
    static int noteOfPad (int pad);                   // 1 a 16
    QString commandOf (const Message& m) const;       // vide si rien ; ce qui a ete appris passe avant les 16 notes
    void learn (const Message& m, const QString& command);
    void forget (const QString& key) { learned.remove (key); states.remove (key); }
    void forgetClips (const QString& device);         // les places de clips apprises sur cet appareil
    void clear() { learned.clear(); states.clear(); }
    QString keyOf (const QString& command) const;     // ce qui la commande, ou rien
    const QHash<QString, QString>& all() const { return learned; }

    void unplugged (const QString& device);           // plus rien n'est enfonce, et les potentiometres ont pu bouger
    // Un bouton : +1 quand on appuie, -1 quand on relache, 0 sinon (un potentiometre vaut un bouton a mi-course)
    int edge (const Message& m);
    // Un potentiometre : vrai s'il a rejoint la valeur affichee. Jusque-la il ne fait rien : l'image ne saute jamais
    bool take (const Message& m, double now);

    void load();
    void save() const;
private:
    struct State { double last = -1, sent = 0; bool caught = false, down = false; };
    QHash<QString, QString> learned;                  // Message::key, commande
    QHash<QString, State> states;
};
}
