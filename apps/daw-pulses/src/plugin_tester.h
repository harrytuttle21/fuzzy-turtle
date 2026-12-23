// DAW Pulses : essai des plugins (P1a, 22/12) : Settings > Plugins > Manager > Test Plugin / Test Project Plugins.
// Chaque plugin passe dans un processus a part (fuzzy_pad_sound --test-plugin, voir plugin_bench.h) : l'ouvrir, le
// jouer, changer la frequence, le fermer, recommencer. S'il plante, ni le moteur ni le projet ne sont touches.
#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTimer>

class PluginTester : public QObject
{
    Q_OBJECT
public:
    struct Item { QString key, name, version, soundFile; bool temporary = false; };   // temporary : fichier a effacer apres
    explicit PluginTester (QObject* parent = nullptr);
    ~PluginTester() override;

    void start (const QList<Item>& items);
    void stop();                                       // l'essai en cours n'a pas de resultat
    bool running() const { return process != nullptr; }
    QString lastText() const { return text; }

    static constexpr int kSilentMs = 120000;           // plus aucune nouvelle : « ne repond plus »
    int silentMs = kSilentMs;                          // (tests : plus court)

signals:
    void progress (const QString& text);
    void tested();                                     // un resultat de plus
    void finished (const QString& summary);

private:
    void next();
    void launch();                                     // un processus : l'essai complet, ou les durees de `ages`
    void read();
    void done (const QString& state, const QString& detail);
    void cleanUp();
    void say (const QString& t) { text = t; emit progress (t); }

    QList<Item> queue;
    Item now;
    QProcess* process = nullptr;
    QTimer silence;
    QByteArray buffer;
    QString step, age, failure, text;
    QList<int> ages;                                   // vide : l'essai complet ; sinon la suite apres un plantage a la fermeture
    QString early;                                     // « action;age » de ce plantage
    bool passed = false;
    int opens = 0, openMs = 0;                         // P1a2 : numero de l'ouverture en cours ; duree de la 1re
    int index = 0, total = 0, good = 0;
    QStringList problems;
};
