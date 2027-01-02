// Fuzzy Quick Audio Editor — AE6a : les plugins VST3 et AU ouverts pour ce montage (JUCE, cache dans plugin_dock.cpp).
// Le meme code que DAW Pulses (prototypes/pad-sound) : chaque plugin dans son processus, ou dans l'appli (reglage).
// Un plugin reste ouvert tant que son effet est dans le montage : ajouter, deplacer ou annuler autre chose ne le recharge pas.
// Tout se fait sur le fil principal, sauf Plugged::run (fil audio, ou celui de l'export). Licence : GPLv3.
#pragma once
#include "song.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace audio
{
class PluginDock
{
public:
    static PluginDock& get();

    // own : chacun dans son processus (`helper` : notre petit programme) ; inside : « format|nom » de ceux qui restent dans l'appli
    void setRules (const std::string& helper, bool own, const std::vector<std::string>& inside);
    void follow (const edit::Song&);                  // ouvre ce qui manque ; ce qui n'y est plus se ferme un peu plus tard (Undo)
    void closeAll();                                  // un autre montage
    void shutDown();                                  // l'appli se ferme

    enum State { none, opening, ready, failed, crashed };
    State state (int effect) const;
    std::string error (int effect) const;
    bool opening_() const;                            // l'un d'eux s'ouvre encore
    bool anyInside() const { return insideSeen; }     // un plugin a tourne dans l'appli
    void again (int effect);                          // plante ou pas ouvert : on reessaie, avec ses derniers reglages
    void openAgain();                                 // tous : le reglage a change

    enum What { opened, notOpened, stopped, touched, moved, settled };   // moved : son retard a change ; settled : voir settle()
    struct News { int effect; What what; };
    std::vector<News> tick();                         // a appeler souvent

    // Les reglages des plugins dans ce montage, tels qu'ils sont maintenant. Vrai : quelque chose a change
    bool capture (edit::Song&);
    // AE6b : l'historique. takeTurned : on a bouge un de ses reglages depuis la derniere fois (il l'a dit)
    bool takeTurned (int effect);
    void setState (int effect, const std::shared_ptr<const std::string>&);               // Undo : sans le fermer
    void settle (edit::Song&) const;                  // a l'ouverture, un plugin ecrit ses reglages a sa facon : ceux-la servent de depart
    std::function<std::string (const edit::Plug&)> locate;              // rend sa description, avec le fichier de cet ordinateur

    void showWindow (int effect, const std::string& title);
    bool windowOpen (int effect) const;
    struct Param { std::string name, text; float value = 0; int steps = 0; };
    int params (int effect) const;
    bool param (int effect, int index, Param&) const;
    bool setParam (int effect, int index, float value);
    void crashForTests (int effect);

private:
    PluginDock();
    ~PluginDock();
    struct One;
    struct Inside;
    std::shared_ptr<One> find (int effect) const;
    void open (const edit::Effect&, double rate);
    std::unique_ptr<Inside> in;
    bool insideSeen = false;
    friend struct Access;
};

// Notre petit programme (Contents/Helpers) : il cherche les plugins, ou en fait tourner un seul. Ne revient pas toujours
int pluginHelper (int argc, char** argv);
}
