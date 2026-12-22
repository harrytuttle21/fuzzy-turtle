// Fuzzy John DAW Pulses — Drums 3 (22/12) : les roles des kits et leurs notes de batterie (General MIDI, memes notes
// que les pads de la MC-101), les rythmes .fzdrum (JSON, par role) et l'export d'un pattern en fichier MIDI.
// Format decrit dans docs/drum-patterns.md. Licence : GPLv3.
#pragma once
#include "sequencer.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <array>
#include <functional>
#include <vector>

namespace drumfile
{
// Numero du role fixe (1 Kick ... 16 Perc : DrumsView::roleName) ; « closed-hat », « CH »... ; 0 : inconnu
int roleOf (const QString& name);
int noteOf (int role);                               // role fixe -> note de batterie (0 : aucun)
int roleOfNote (int note);                           // toute note General MIDI -> le role le plus proche (0 : pas une batterie)
std::array<int, 16> notesOf (const QStringList& roles);   // les 16 pads d'un kit : roles inconnus = notes restantes
// Autre kit : le pad ou va chaque pad pour garder son instrument (perm[pad - 1] = pad ; toujours une permutation)
std::array<int, 16> follow (const QStringList& before, const QStringList& after);

struct Hit { int step = 0, velocity = 100, offset = 0, length = 1, pitch = 0; };   // step depuis 0 ; pitch : demi-tons
struct Line { QString role; std::vector<Hit> hits; };
struct Part
{
    int length = 0, meter = seq::kMeter44;           // length 0 : absent
    std::vector<Line> lines;
};
struct Rhythm
{
    QString name, path;                              // le nom du fichier est le nom du rythme
    int bpm = 120;
    std::array<Part, 3> parts;                       // A, B, Fill
    bool swung() const;
};

Rhythm read (const QString& path, QString& error);
QByteArray toJson (const Rhythm& r);
std::vector<Rhythm> list (const QString& folder, const QStringList& taken);   // tries ; taken : noms deja pris (styles)

Part fromPattern (const seq::Pattern& p, const QStringList& roles, const std::function<int (int pad)>& noteOfPad);
int padIn (const QStringList& roles, const QString& role);   // nom exact, puis role fixe voisin ; 0 : absent
seq::Pattern make (const Part& part, const QStringList& roles, const std::function<int (int pad)>& noteOfPad, QStringList* absent = nullptr);

// Un pattern en fichier MIDI (format 0, canal 10) : tempo, signature, accents, timing fin, Shuffle (0-100 %)
QByteArray toMidi (const seq::Pattern& p, const std::array<int, 16>& notes, const QString& name, double bpm, int shuffle);
bool write (const QString& path, const QByteArray& data);
}
