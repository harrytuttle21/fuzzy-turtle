// Fuzzy VJing Player — les 16 emplacements : fichiers, vignettes, reglages. Les fichiers se lisent a part, jamais dans le fil de l'interface. Licence : GPLv3.
#pragma once
#include "player.h"

#include <QImage>
#include <QObject>
#include <QThreadPool>
#include <array>

struct Slot
{
    enum State { Empty, Loading, Ready, Missing, Bad };
    State state = Empty;
    QString path, name, error;
    bool loop = true;
    int speed = 100;                                  // en pour cent
    video::ClipPtr clip;
    QImage picture;
    int ticket = 0;                                   // une reponse d'un ancien fichier est ignoree
};

class Bank : public QObject
{
    Q_OBJECT
public:
    static constexpr int kSlots = 16;
    explicit Bank (QObject* parent = nullptr);
    ~Bank() override;
    const Slot& at (int i) const { return places[(size_t) i]; }
    void setLargest (QSize s);                        // relit les clips si la taille change
    void put (int i, const QString& path, bool loop = true, int speed = 100);
    int add (const QStringList& files, int from = 0); // dans les places vides, a partir de « from » ; rend le nombre ranges
    void clear (int i);
    void swap (int a, int b);
    void setLoop (int i, bool on);
    void setSpeed (int i, int percent);
    void retryMissing();                              // le disque est revenu ?
    void save() const;
    void restore();
    static bool isVideo (const QString& path);
    static QString filter();
signals:
    void changed (int i);
private:
    void load (int i);
    std::array<Slot, kSlots> places;
    QThreadPool pool;
    std::atomic<bool> closing { false };
    QSize largest { 1280, 720 };
    int tickets = 0;
};
