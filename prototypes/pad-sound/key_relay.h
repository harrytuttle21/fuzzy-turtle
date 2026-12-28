// Fuzzy Turtle - FX1a (28/12) : jouer avec le clavier de l'ordinateur quand la fenetre d'un plugin est devant.
//
// Cette fenetre appartient au moteur (ou au processus du plugin) : c'est lui qui recoit les touches. Il les renvoie a l'appli
// (/fuzzy/proto/key : caractere, 1 = appuyee), qui joue comme si elle etait devant. Seulement les caracteres et Espace, sans
// Cmd, Ctrl ni Alt : fleches, Entree, Echap et raccourcis restent au plugin. Une touche appuyee ici est toujours relachee ici.
//   - fenetres des effets Fuzzy : toujours ; autres plugins : `others` (Settings > Plugins, eteint au depart, choix 1a),
//     car certains ont un champ de recherche.
//   - deux chemins : la fenetre JUCE (keyPressed), et sur Mac un guetteur des touches de ce programme (watchMac), car un
//     VST3 ou un AU garde les touches dans sa propre vue. Dans un vrai champ de texte du Mac, on laisse taper.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <map>
#if JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

struct KeyRelay
{
    std::function<void (int character, bool down)> send;   // vide : rien n'est renvoye
    bool others = false;                             // aussi dans les fenetres des autres plugins

    static bool playable (int c) { return c == ' ' || (c > 32 && c != 127 && (c < 0x80 || c > 0x9f) && c < 0xe000); }   // (au-dela : fleches, F1...)
    // Vrai : la touche est pour l'appli, le plugin ne doit pas la voir
    bool press (int code, int character)
    {
        if (! send || ! playable (character))
            return false;
        if (held.count (code) != 0)
            return true;                             // repetition d'une touche tenue
        held[code] = character;
        send (character, true);
        return true;
    }
    bool release (int code)
    {
        const auto it = held.find (code);
        if (it == held.end())
            return false;
        const int c = it->second;
        held.erase (it);
        if (send) send (c, false);
        return true;
    }
    void releaseAll()
    {
        while (! held.empty())
            release (held.begin()->first);
    }
    // --- chemin JUCE
    bool pressed (const juce::KeyPress& k)
    {
        const auto m = k.getModifiers();
        return ! m.isCommandDown() && ! m.isCtrlDown() && ! m.isAltDown() && press (k.getKeyCode(), (int) k.getTextCharacter());
    }
    std::function<bool (int code)> stillDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); };
    void check()                                     // une touche JUCE relachee sans qu'on l'ait su (a chaque tour aussi)
    {
        for (auto it = held.begin(); it != held.end();)
        {
            const int code = it->first;
            ++it;                                    // release retire celle-ci
            if (code < kNative && ! stillDown (code))
                release (code);
        }
    }
    // A chaque tour de la boucle principale : plus aucune note tenue si on est passe a un autre programme
    void tick()
    {
        if (held.empty())
            return;
        if (! juce::Process::isForegroundProcess())
            releaseAll();
        else
            check();
    }

    static constexpr int kNative = 0x1000000;        // codes venant du guetteur du Mac
    // Une touche vue par le guetteur. ours : la fenetre d'un plugin (pas une boite de dialogue) ; typing : dans un champ de texte
    bool native (int keyCode, int character, bool down, bool repeat, bool shortcut, bool ours, bool typing)
    {
        if (! down)
            return release (kNative + keyCode);
        if (repeat && held.count (kNative + keyCode) != 0)
            return true;
        return others && ours && ! typing && ! shortcut && press (kNative + keyCode, character);
    }
   #if JUCE_MAC
    // pluginView : cette vue (NSView) est-elle celle d'une de nos fenetres de plugin ?
    void watchMac (std::function<bool (id window)> isPluginWindow)
    {
        if (watching)
            return;
        watching = true;
        pluginWindow = std::move (isPluginWindow);
        using Handler = id (^) (id);
        KeyRelay* self = this;                       // vit aussi longtemps que le moteur
        Handler handler = ^id (id event) { return self->nativeEvent (event) ? (id) nullptr : event; };
        const unsigned long long keys = (1ull << 10) | (1ull << 11);   // NSEventMaskKeyDown | NSEventMaskKeyUp
        const auto monitor = reinterpret_cast<id (*) (Class, SEL, unsigned long long, Handler)> (objc_msgSend) (
            objc_getClass ("NSEvent"), sel_registerName ("addLocalMonitorForEventsMatchingMask:handler:"), keys, handler);
        reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (monitor, sel_registerName ("retain"));
    }
    bool nativeEvent (id event)
    {
        const auto number = [event] (const char* what) { return reinterpret_cast<unsigned long (*) (id, SEL)> (objc_msgSend) (event, sel_registerName (what)); };
        const bool down = number ("type") == 10;     // NSEventTypeKeyDown
        const int code = (int) reinterpret_cast<unsigned short (*) (id, SEL)> (objc_msgSend) (event, sel_registerName ("keyCode"));
        if (! down)
            return native (code, 0, false, false, false, false, false);
        if (! others && held.empty())
            return false;
        const auto object = [] (id from, const char* what) { return reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (from, sel_registerName (what)); };
        const id window = object (event, "window");
        const id first = window != nullptr ? object (window, "firstResponder") : nullptr;
        const bool typing = first != nullptr && reinterpret_cast<BOOL (*) (id, SEL, Class)> (objc_msgSend) (first, sel_registerName ("isKindOfClass:"), objc_getClass ("NSText"));
        const id text = object (event, "characters");
        const auto length = text != nullptr ? reinterpret_cast<unsigned long (*) (id, SEL)> (objc_msgSend) (text, sel_registerName ("length")) : 0ul;
        const int character = length > 0 ? (int) reinterpret_cast<unsigned short (*) (id, SEL, unsigned long)> (objc_msgSend) (text, sel_registerName ("characterAtIndex:"), 0ul) : 0;
        const bool repeat = reinterpret_cast<BOOL (*) (id, SEL)> (objc_msgSend) (event, sel_registerName ("isARepeat"));
        const bool shortcut = (number ("modifierFlags") & ((1ul << 18) | (1ul << 19) | (1ul << 20))) != 0;   // Ctrl, Option, Cmd
        return native (code, character, true, repeat, shortcut, window != nullptr && pluginWindow && pluginWindow (window), typing);
    }
    std::function<bool (id)> pluginWindow;
    bool watching = false;
   #endif
    std::map<int, int> held;                         // touche -> caractere envoye a l'appui
};
