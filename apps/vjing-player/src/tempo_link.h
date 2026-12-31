// Fuzzy VJing Player — Ableton Link : le tempo et le temps, partages par le reseau entre plusieurs applis. Licence : GPLv3.
// L'appli ecoute seulement. Elle ne change jamais le tempo des autres, meme lancee la premiere : voir ShyClock dans tempo_link.cpp.
#pragma once
#include <memory>
#include <optional>

class TempoLink
{
public:
    struct Reading { double bpm = 0, beats = 0; int apps = 0; };
    TempoLink();
    ~TempoLink();
    void setOn (bool on);                             // eteint, rien ne touche au reseau
    bool isOn() const { return net != nullptr; }
    std::optional<Reading> read (double now);         // a appeler souvent ; vide si aucune autre appli n'est la
private:
    struct Net;
    std::unique_ptr<Net> net;
};
