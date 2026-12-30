// Fuzzy VJing Player — la fenetre du projecteur : sur quel ecran, quand il se debranche, quand il revient. Licence : GPLv3.
#pragma once
#include "engine.h"

#include <QPointer>
#include <QProcess>
#include <QScreen>
#include <QWindow>

class OutputWindow : public QWindow
{
    Q_OBJECT
public:
    OutputWindow (Engine& engine, bool framed);
signals:
    void key (QKeyEvent* e);                          // une touche tapee ici compte comme dans la fenetre principale
    void closeAsked();
protected:
    bool event (QEvent* e) override;
    void resizeEvent (QResizeEvent*) override;
    void exposeEvent (QExposeEvent*) override;
private:
    Engine& engine;
};

class Output : public QObject
{
    Q_OBJECT
public:
    static constexpr const char* kWindow = "window";  // choix « dans une fenetre », pour essayer sans projecteur
    struct Choice { QString id, name, info; };

    Output (Engine& engine, QWidget* main);
    ~Output() override;
    QList<Choice> choices() const;                    // les ecrans ou l'appli n'est pas, puis « dans une fenetre »
    QString chosen() const;                           // celui des reglages, sinon le premier ecran externe
    void choose (const QString& id);
    bool open (QString& error);
    void close();
    bool isOpen() const { return window != nullptr; }
    bool isWaiting() const { return waiting; }        // allumee, mais son ecran est debranche
    QString description() const;
    void setHideMouse (bool on);
    static QString idOf (const QScreen* s) { return s->name() + "|" + s->serialNumber(); }
signals:
    void changed();
    void lost();
    void back();
    void key (QKeyEvent* e);
private:
    QScreen* screenOf (const QString& id) const;
    void removeWindow();
    void keepAwake (bool on);
    Engine& engine;
    QWidget* main;
    OutputWindow* window = nullptr;
    QString place;                                    // ou elle est, ou ou elle doit revenir
    bool waiting = false;
    QProcess awake;
};
