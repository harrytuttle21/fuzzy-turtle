// Fuzzy VJing Player — l'essai de 2 heures : ce qui se passe chaque seconde, ecrit dans un fichier, puis un resume. Licence : GPLv3.
#pragma once
#include <QDateTime>
#include <QFile>
#include <QString>
#include <QStringList>

class Endurance
{
public:
    static constexpr int kLength = 7200, kStep = 10;  // secondes
    static QString folder();
    ~Endurance() { finish(); }                        // quitter pendant l'essai : le resume est ecrit quand meme
    bool start (const QString& conditions);           // faux si le fichier ne s'ecrit pas
    bool isRunning() const { return file.isOpen(); }
    bool isOver() const { return seconds >= kLength; }
    int elapsed() const { return seconds; }
    // Chaque seconde. wanted : les images par seconde voulues ; heat : 0 frais, 3 critique, -1 inconnue
    void second (double fps, double wanted, double cpu, double megabytes, int heat, bool output, bool late);
    void note (const QString& problem);
    QString finish();                                 // ecrit le resume, et le rend ; vide si rien ne tournait
    static QString heatName (int h);
    static int heatNow();
    QString path;                                     // le tableau ; le resume est a cote, en .txt
private:
    struct Part { double fps = 0, slowest = 1e9, cpu = 0, ram = 0; int count = 0, heat = -1; bool output = false, late = false; };
    void write();
    QFile file;
    QString conditions;
    QDateTime began;
    Part part;
    int seconds = 0, slow = 0, lateSeconds = 0, dark = 0, hottest = -1;
    double fpsSum = 0, cpuSum = 0, cpuMost = 0, slowest = 1e9, ramFirst = 0, ramMost = 0;
    QList<double> ram;                                // une valeur par ligne
    QStringList problems, fresh;
    int more = 0;
};
