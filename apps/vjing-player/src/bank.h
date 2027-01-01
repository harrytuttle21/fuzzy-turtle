// Fuzzy VJing Player — les banques de 16 emplacements : fichiers, vignettes, reglages. Licence : GPLv3.
// Les fichiers se lisent a part, jamais dans le fil de l'interface. La banque affichee passe d'abord ; les autres sont preparees ensuite,
// tant que la memoire le permet : leurs vignettes restent, leurs premieres images sont relues quand on y revient.
#pragma once
#include "player.h"
#include "shape.h"
#include "title.h"

#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QThreadPool>
#include <array>
#include <functional>

struct Slot
{
    enum State { Empty, Loading, Ready, Missing, Bad, Resting };      // Resting : bon, mais ses images ne sont plus en memoire
    State state = Empty;
    QString path, name, error;
    bool loop = true;
    int speed = 100;                                  // en pour cent
    std::optional<Shape> shape;                       // une forme, pas une video : ni fichier, ni clip, toujours prete
    std::optional<Title> title;                       // ou un texte
    bool own() const { return shape || title; }
    Over over() const { return shape ? shape->on : title ? title->on : Over::Front; }
    const char* overMark() const { const char* const l[3] { "TOP", "ON A", "ON B" }; return l[(int) over()]; }      // sur sa place, et sur la Maschine
    std::optional<camera::Device> camera;             // ou une webcam : elle joue sur une couche, mais n'a ni fichier ni clip
    bool file() const { return state != Empty && ! own() && ! camera; }
    bool reverse = false;                             // a l'envers : ne joue que sur la copie HAP
    QString optimized;                                // la copie HAP (« Optimize for live »), ou rien
    bool fast = false;                                // c'est elle qui joue ; faux si elle a disparu : l'original prend la suite
    video::ClipPtr clip;
    QImage picture;
    int id = 0;                                       // le meme partout ou va ce clip ; un autre fichier, un autre numero
    int ticket = 0;                                   // une reponse d'une ancienne lecture est ignoree
    qint64 size = 0;                                  // du fichier, pour le reconnaitre s'il a bouge
    double length = 0;
    std::shared_ptr<std::atomic<bool>> stop;          // arrete la lecture en cours
};

class Bank : public QObject
{
    Q_OBJECT
public:
    static constexpr int kSlots = 16, kMost = 16;     // places par banque, banques
    explicit Bank (QObject* parent = nullptr);
    ~Bank() override;

    // Les banques
    int count() const { return (int) sheets.size(); }
    int current() const { return now; }
    const QString& nameOf (int b) const { return sheets[(size_t) b].name; }
    void show (int b);
    int addBank (const QString& name = {});           // -1 s'il y en a deja 16
    void rename (int b, const QString& name);
    void removeBank (int b);                          // jamais la derniere
    bool isEmpty (int b) const;
    bool isEmpty() const;

    // La banque affichee
    const Slot& at (int i) const { return at (now, i); }
    const Slot& at (int b, int i) const { return sheets[(size_t) b].slots_[(size_t) i]; }
    int find (int id) const;                          // sa place dans la banque affichee, ou -1
    void put (int i, const QString& path, bool loop = true, int speed = 100) { put (now, i, path, loop, speed); }
    void put (int b, int i, const QString& path, bool loop, int speed, bool reverse = false, const QString& optimized = {});
    void putShape (int b, int i, const Shape& s);     // une place neuve
    void putShape (int i, const Shape& s) { putShape (now, i, s); }
    void setShape (int i, const Shape& s);            // ses reglages ; elle garde son numero
    void putTitle (int b, int i, const Title& t);
    void putTitle (int i, const Title& t) { putTitle (now, i, t); }
    void setTitle (int i, const Title& t);
    void putCamera (int i, const camera::Device& d);
    bool hasCameras() const;
    void setCameras (const std::function<bool (const camera::Device&)>& here);          // celles qui sont branchees
    int firstEmpty() const;                           // -1 si la banque affichee est pleine
    bool has (int id) const;                          // dans n'importe quelle banque
    int add (const QStringList& files, int from = 0); // dans les places vides, a partir de « from » ; rend le nombre ranges
    void clear (int i);
    void swap (int a, int b);
    bool copyTo (int i, int b);                       // dans la premiere place vide de l'autre banque
    void setLoop (int i, bool on);
    void setSpeed (int i, int percent);
    void setReverse (int i, bool on);
    int setOptimized (const QString& path, const QString& copy);          // partout ou est cette video ; rend le nombre de places
    static bool isStill (const Slot& s) { return s.own() || s.camera || (s.clip && s.clip->complete && s.clip->first.size() == 1); }

    void setLargest (QSize s);                        // relit les clips si la taille change
    void setSearch (const QStringList& folders) { search = folders; }     // ou chercher un fichier qui a bouge
    void retryMissing();                              // le disque est revenu ?
    int lookIn (const QString& folder);               // les absents qui s'y trouvent ; rend leur nombre
    int missing() const;
    void changePaths (const QHash<QString, QString>& to);
    double megabytes() const;                         // images gardees en memoire
    void setBudget (double mb) { budget = mb; trim(); }

    QJsonArray toJson() const;                        // avec les chemins complets
    void fromJson (const QJsonArray&, int show);      // remplace tout
    static bool isVideo (const QString& path);
    static bool isPicture (const QString& path);
    static QString filter();
signals:
    void changed (int i);                             // une place de la banque affichee
    void banksChanged();                              // leur nombre, leurs noms, celle qu'on voit
    void touched();                                   // quelque chose a enregistrer
    void loaded (int id);
    void foundAgain (int id);                         // il avait bouge
private:
    struct Sheet { QString name; std::array<Slot, kSlots> slots_; quint64 seen = 0; };
    Slot& place (int b, int i) { return sheets[(size_t) b].slots_[(size_t) i]; }
    void load (int b, int i);
    void trim();
    Slot& fresh (int b, int i);                       // vide, avec un nouveau numero, prete
    static void dress (Slot& p);                      // son nom et sa vignette, d'apres la forme ou le texte
    std::vector<Sheet> sheets;
    int now = 0, tickets = 0, ids = 0;
    quint64 stamps = 0;
    double budget = 500;
    QThreadPool pool;
    QSize largest { 1280, 720 };
    QStringList search;
};
