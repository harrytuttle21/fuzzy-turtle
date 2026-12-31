// Fuzzy VJing Player — la Maschine MK3 ou Maschine+ (libs/fuzzy-control). Licence : GPLv3.
// Tout l'USB vit dans un fil a part : ouvrir (jusqu'a 3 s sur Mac), envoyer les ecrans (60 ms), chercher : l'interface n'attend jamais.
// Une seule appli a la fois : celle qui a les ecrans. Pads et boutons, eux, arriveraient a tout le monde ; donc ecrans pris = on ne prend rien.
#pragma once
#include "fuzzy_control/display.h"
#include "fuzzy_control/lights.h"

#include <QObject>
#include <array>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

class Maschine : public QObject
{
    Q_OBJECT
public:
    enum Model { Mk3, Plus };
    enum State { Off, Connecting, On, Waiting };      // Waiting : debranchee ; elle revient toute seule
    explicit Maschine (QObject* parent = nullptr);
    ~Maschine() override;                             // la rend, ecrans et lumieres eteints

    void connectTo (Model m);                         // seulement quand on le demande, jamais au lancement
    void giveBack();                                  // au logiciel NI, ou a DAW Pulses
    State state() const { return now; }               // dans le fil de l'interface
    Model model() const { return wanted; }
    static QString nameOf (Model m) { return m == Mk3 ? "Maschine MK3" : "Maschine+"; }

    // Ce qu'elle montre. L'appli le donne quand elle veut ; seul ce qui a change est envoye
    struct Light { int hue = fuzzy::control::kWhiteHue; fuzzy::control::Shade shade = fuzzy::control::Shade::Off; bool operator== (const Light&) const = default; };
    struct Lights
    {
        std::array<Light, 16> pads;
        std::array<Light, 8> groups;
        std::map<std::string, fuzzy::control::Shade> buttons;
        bool operator== (const Lights&) const = default;
    };
    void show (const Lights& l);
    void show (const fuzzy::control::Canvas& left, const fuzzy::control::Canvas& right);
signals:                                              // dans le fil de l'interface
    void pad (int pad, bool down);                    // 1 a 16, 1 en bas a gauche
    void button (const QString& name, bool down);
    void knob (int number, int delta);                // 1 a 8 ; un tour = 1000
    void jog (int delta);
    void changed (const QString& problem);            // etat ; « problem » vide si tout va bien
private:
    struct Device;
    void run (int ticket, Model m);
    void stop();
    void tell (int ticket, State s, const QString& problem);
    State now = Off;
    Model wanted = Mk3;
    int current = 0;                                  // une nouvelle d'une ancienne connexion est ignoree
    std::thread thread;
    std::mutex lock;
    std::condition_variable wake;
    bool quit = false, newLights = false, newScreens = false;                       // sous le verrou, comme la suite
    Lights lights;
    std::array<fuzzy::control::Canvas, 2> screens;
};
