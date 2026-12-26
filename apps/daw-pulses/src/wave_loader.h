// Fuzzy DAW Pulses — S2b (26/12) : va chercher dans le moteur l'onde detaillee des blocs audio, par morceaux, un fichier a la fois.
// Un morceau perdu est redemande ; sans reponse, on garde l'onde grossiere. Licence : GPLv3.
#pragma once
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

class WaveLoader : public QObject
{
    Q_OBJECT
public:
    explicit WaveLoader (QObject* parent = nullptr);
    std::function<void (int slot, int first)> request;   // demander un morceau au moteur
    void want (int slot, const QString& file);       // deja demande, ou deja sans reponse : rien
    void forget (int slot, const QString& file);               // le moteur vient de (re)charger ce fichier : on peut redemander
    void received (int slot, const QString& file, int first, int total, const QByteArray& part);
    static constexpr int kChunk = 7500, kAhead = 8, kTries = 6;   // kChunk : comme le moteur

signals:
    void ready (const QString& file, const QByteArray& wave);

private:
    struct Job { int slot = -1; QString file; };
    void next();
    void ask (bool again);
    void retry();
    void giveUp();
    static QString key (int slot, const QString& file) { return QString::number (slot) + ":" + file; }
    QList<Job> jobs;                                 // le premier est en cours
    QSet<QString> failed;
    QByteArray wave;
    int total = -1, tries = 0;
    QHash<int, bool> asked;                          // morceau demande -> recu
    QTimer timer;
};
