// Fuzzy John DAW Pulses — projets .fuzzy. Licence : GPLv3.
#include "project.h"
#include "music_tables.h"
#include "keyboard_view.h"
#include "note_repeat.h"
#include "plugins.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <functional>
#include <cmath>

namespace {

constexpr int kFormatVersion = 1;                     // PROJECT_VERSION du prototype

// Cles des groupes dans le fichier : A-H puis A2-H2 (comme GROUPS du prototype)
QString key (int g)
{
    return g < 8 ? QString (QChar ('A' + g)) : QString (QChar ('A' + g - 8)) + "2";
}

// Case du fichier : [ligne, piste, note ou [notes], velocite, duree?, decalage?]
QJsonArray cellToJson (int row, int track, const seq::Cell& c)
{
    QJsonArray cell { row, track };
    if (c.chordSize() > 1)
    {
        QJsonArray notes { c.note };
        for (int n : c.extra)
            if (n >= 0)
                notes.append (n);
        cell.append (notes);
    }
    else
        cell.append (c.note);
    cell.append (c.velocity);
    const bool late = c.late != decltype (c.late) {};
    if (late || c.gap != decltype (c.gap) {})           // E2 : ecart de velocite de chaque note en plus (7e valeur ; le pilote l'ignore)
    {
        cell.append (std::max (1, c.length));
        cell.append (c.offset);
        QJsonArray gaps, lates;                         // E2c : ecart de decalage (8e valeur, seulement s'il y en a)
        for (size_t i = 0; i < c.extra.size(); ++i)
            if (c.extra[i] >= 0)
            {
                gaps.append (c.gap[i]);
                lates.append (c.late[i]);
            }
        cell.append (gaps);
        if (late)
            cell.append (lates);
    }
    else if (c.offset != 0)                             // make_cell du prototype
    {
        cell.append (std::max (1, c.length));
        cell.append (c.offset);
    }
    else if (c.length > 1)
        cell.append (c.length);
    return cell;
}

bool cellFromJson (const QJsonArray& a, int& row, int& track, seq::Cell& c)
{
    if (a.size() < 4)
        return false;
    row = a[0].toInt (-1);
    track = a[1].toInt (-1);
    if (row < 0 || row >= seq::kMaxRows || track < 0 || track >= seq::kTracks)
        return false;
    c = {};
    if (a[2].isArray())                                 // accord
    {
        const QJsonArray notes = a[2].toArray();
        if (notes.isEmpty())
            return false;
        c.note = notes[0].toInt();
        for (int i = 1; i < notes.size() && i <= seq::kChordExtra; ++i)
            c.extra[(size_t) i - 1] = notes[i].toInt();
    }
    else
        c.note = a[2].toInt (-1);
    c.velocity = std::clamp (a[3].toInt (100), 1, 127);
    c.length = a.size() > 4 ? std::clamp (a[4].toInt (1), 1, seq::kMaxRows) : 1;
    c.offset = a.size() > 5 ? std::clamp (a[5].toInt (0), -seq::kTiming / 2, seq::kTiming / 2) : 0;
    const QJsonArray gaps = a.size() > 6 ? a[6].toArray() : QJsonArray();   // E2
    for (int i = 0; i < gaps.size() && i < seq::kChordExtra; ++i)
        if (c.extra[(size_t) i] >= 0)
            c.gap[(size_t) i] = std::clamp (gaps[i].toInt(), -126, 126);
    const QJsonArray lates = a.size() > 7 ? a[7].toArray() : QJsonArray();   // E2c
    for (int i = 0; i < lates.size() && i < seq::kChordExtra; ++i)
        if (c.extra[(size_t) i] >= 0)
            c.late[(size_t) i] = std::clamp (lates[i].toInt(), -seq::kTiming, seq::kTiming);
    return c.note >= 0 && c.note < 128;
}

// Effets en insert (V5b) : [ {"file": ..., "bypass": false}, {}, {}, {} ] ; rien si la chaine est vide
QJsonArray sendsJson (const session::BusSends& s)   // BUS2 : envois vers les 4 bus
{
    QJsonArray a;
    for (const int v : s)
        a.append (v);
    return a;
}

session::BusSends sendsFrom (const QJsonValue& v)
{
    session::BusSends s {};
    for (size_t b = 0; b < s.size(); ++b)
        s[b] = std::clamp (v.toArray().at ((int) b).toInt (0), 0, 127);
    return s;
}

void writeFx (QJsonObject& o, const char* keyName, const session::State& state, int chain)
{
    bool any = false;
    QJsonArray list;
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        const QString& f = state.fxPath[(size_t) chain][(size_t) k];
        any |= ! f.isEmpty();
        QJsonObject e = f.isEmpty() ? QJsonObject() : QJsonObject { { "file", f }, { "bypass", state.fxBypass[(size_t) chain][(size_t) k] } };
        if (const QString& links = state.fxParams[(size_t) chain][(size_t) k]; ! f.isEmpty() && ! links.isEmpty())
            e["param_links"] = QJsonDocument::fromJson (links.toUtf8()).object();   // V6z1
        if (! f.isEmpty() && ! plugins::syncOn (f))        // P2 : bouton Sync eteint
            e["sync"] = false;
        list.append (e);
    }
    const QString flag = QString (keyName) + "_off";   // V5d : bouton FX de la voie
    if (any)
    {
        o[keyName] = list;
        if (state.fxChainOff[(size_t) chain])
            o[flag] = true;
        else
            o.remove (flag);
    }
    else
    {
        o.remove (keyName);
        o.remove (flag);
    }
}

void readFx (const QJsonObject& o, const char* keyName, session::State& state, int chain)
{
    const QJsonArray list = o[keyName].toArray();
    for (int k = 0; k < session::State::kFxSlots; ++k)
    {
        const QJsonObject e = k < list.size() ? list[k].toObject() : QJsonObject();
        state.fxPath[(size_t) chain][(size_t) k] = e["file"].toString();
        plugins::setSyncOn (e["file"].toString(), e["sync"].toBool (true));   // P2
        state.fxBypass[(size_t) chain][(size_t) k] = e["bypass"].toBool (false);
        state.fxParams[(size_t) chain][(size_t) k] = e["param_links"].isObject()   // V6z1
            ? QString::fromUtf8 (QJsonDocument (e["param_links"].toObject()).toJson (QJsonDocument::Compact)) : QString();
    }
    state.fxChainOff[(size_t) chain] = o[QString (keyName) + "_off"].toBool (false);   // V5d
}

// ED1 : le son modifie d'un pad ou (ED3) d'un bloc. « sample » : l'original, « file » : le WAV fait (chemins relatifs : mapPaths)
QJsonObject editToJson (const session::SoundEdit& e)
{
    QJsonObject o { { "sample", e.original }, { "file", e.file }, { "normalize", e.normalize }, { "from", e.from },
                    { "to", e.to }, { "fade_in", e.fadeIn }, { "fade_out", e.fadeOut } };
    if (e.newBpm > 0)                                // ED2
    {
        o["bpm"] = e.bpm;
        o["new_bpm"] = e.newBpm;
        if (e.bars > 0)
            o["bars"] = e.bars;
    }
    if (std::abs (e.tune) >= 0.005)
        o["tune"] = e.tune;
    return o;
}

session::SoundEdit editFrom (const QJsonObject& e)
{
    if (e.isEmpty())
        return {};
    const auto secs = [&e] (const char* what) { return std::clamp (e[what].toDouble(), 0.0, 36000.0); };
    return { e["sample"].toString(), e["file"].toString(), e["normalize"].toBool(),
             secs ("from"), secs ("to"), secs ("fade_in"), secs ("fade_out"),
             std::clamp (e["bars"].toDouble(), 0.0, 1000.0), std::clamp (e["bpm"].toDouble(), 0.0, 100000.0),   // ED2
             std::clamp (e["new_bpm"].toDouble(), 0.0, 1000.0), std::clamp (e["tune"].toDouble(), -24.0, 24.0) };
}

// MA2 : le repere END : « song_end » = sa ligne ; « song_end_audio » : il suit la fin de l'audio (sa ligne sert en attendant que le
// moteur ait lu les fichiers)
void writeEnd (QJsonObject& o, const QString& key, const seq::SongEnd& end)
{
    o.remove (key);
    o.remove (key + "_audio");
    if (end.kind == seq::SongEnd::None)
        return;
    o[key] = end.row;
    if (end.kind == seq::SongEnd::Audio)
        o[key + "_audio"] = true;
}

seq::SongEnd readEnd (const QJsonObject& o, const QString& key)
{
    if (! o.contains (key))
        return {};
    return { o[key + "_audio"].toBool (false) ? seq::SongEnd::Audio : seq::SongEnd::Fixed, std::clamp (o[key].toDouble(), 0.0, 1.0e6) };
}

// Onglet Multi (V6a) : les pistes audio et leurs blocs. La duree et la forme d'onde ne sont pas
// enregistrees : le moteur les redonne au chargement, a partir des fichiers.
void writeMulti (QJsonObject& d, const session::State& state, double bpm)
{
    QJsonArray tracks;
    for (int i = 0; i < state.multi.size(); ++i)
    {
        const session::MultiTrack& t = state.multi[i];
        QJsonArray clips;
        for (const session::Clip& c : t.clips)
            if (! c.file.isEmpty())
            {
                QJsonObject co { { "file", c.file }, { "start", c.start } };
                if (c.fileIn > 0 || c.keep > 0)          // V6e : bloc rogne (absent = fichier entier)
                {
                    co["in"] = c.fileIn;
                    co["keep"] = c.keep;
                }
                if (c.fadeIn > 0)                         // V6f : fondus (absents = aucun)
                    co["fadeIn"] = c.fadeIn;
                if (c.fadeOut > 0)
                    co["fadeOut"] = c.fadeOut;
                if (c.bpm > 0 && c.bpm != bpm)            // T2 : tempo du bloc (absent = celui du projet)
                    co["bpm"] = c.bpm;
                if (c.loop)                               // MA2 : boucle de l'audio sur ce bloc
                    co["loop"] = true;
                if (c.edited())                           // ED3
                    co["edit"] = editToJson (c.edit);
                clips.append (co);
            }
        QJsonObject td { { "name", t.name }, { "mute", t.mute }, { "solo", t.solo }, { "armed", t.armed },
                         { "volume", t.volume }, { "height", t.height }, { "clips", clips } };
        if (t.pan != 64)                                 // lot 3 : pan de la piste (absent = centre)
            td["pan"] = t.pan;
        if (t.out > 0)                                   // E3 : sortie separee (absente = Main)
            td["out"] = t.out;
        if (session::anySend (t.sends))                  // BUS2 : envois vers les bus (absents = aucun)
            td["sends"] = sendsJson (t.sends);
        if (i < session::State::kMultiFxTracks)          // effets de la piste (V6a1)
            writeFx (td, "fx", state, session::State::multiFxChain (i));
        tracks.append (td);
    }
    if (tracks.isEmpty())
        d.remove ("multi");
    else
        d["multi"] = tracks;
    state.loopAllAudio ? (void) (d["audio_loop_all"] = true) : d.remove ("audio_loop_all");   // MA2
}

void readMulti (const QJsonObject& d, session::State& state, double bpm)
{
    state.multi.clear();
    state.multiBpm = bpm;
    state.loopAllAudio = d["audio_loop_all"].toBool (false);   // MA2
    // B1 (26/12) : les 16 voies d'effets aussi. Avant, celles des pistes absentes du fichier gardaient les effets du projet
    // ouvert juste avant : une nouvelle piste les recuperait
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        readFx ({}, "fx", state, session::State::multiFxChain (t));
    for (const QJsonValue& v : d["multi"].toArray())
    {
        const QJsonObject o = v.toObject();
        session::MultiTrack t;
        t.name = o["name"].toString();
        t.mute = o["mute"].toBool (false);
        t.solo = o["solo"].toBool (false);
        t.armed = o["armed"].toBool (false);
        t.volume = std::clamp (o["volume"].toInt (100), 0, 127);
        t.pan = std::clamp (o["pan"].toInt (64), 0, 127);   // lot 3
        t.out = session::State::validOut (o["out"].toInt (0));   // E3
        t.sends = sendsFrom (o["sends"]);              // BUS2
        t.height = std::clamp (o["height"].toInt (56), 18, 220);
        if (state.multi.size() < session::State::kMultiFxTracks)      // effets de la piste (V6a1)
            readFx (o, "fx", state, session::State::multiFxChain (state.multi.size()));
        for (const QJsonValue& cv : o["clips"].toArray())
        {
            const QJsonObject co = cv.toObject();
            if (co["file"].toString().isEmpty())
                continue;
            session::Clip c;
            c.file = co["file"].toString();
            c.start = std::max (0.0, co["start"].toDouble (0));
            c.fileIn = std::max (0.0, co["in"].toDouble (0));     // V6e : rognage
            c.keep = std::max (0.0, co["keep"].toDouble (0));
            c.fadeIn = std::max (0.0, co["fadeIn"].toDouble (0));      // V6f
            c.fadeOut = std::max (0.0, co["fadeOut"].toDouble (0));
            c.bpm = std::clamp (co["bpm"].toDouble (bpm), 20.0, 400.0);   // T2
            c.edit = editFrom (co["edit"].toObject());    // ED3
            c.loop = co["loop"].toBool (false);           // MA2
            t.clips.append (c);
        }
        state.multi.append (t);
    }
}

// Le fichier complet, avec l'etat actuel de l'app par-dessus ce qui a ete lu
// V6s : arpege d'un son : { on, rate, dir, octaves, count, swing,
//        steps : [[on, force %, duree, transpo, ratchet, chance] x 16] }
QJsonObject arpToJson (const session::SoundArp& a)
{
    const session::ArpPattern& p = a.pattern;
    QJsonArray steps;
    for (const session::ArpStep& s : p.steps)
        steps.append (QJsonArray { s.on ? 1 : 0, s.velocity, s.length, s.transpose, s.ratchet, s.chance });
    return QJsonObject { { "on", a.on }, { "rate", NoteRepeat::rateName (a.rate) }, { "dir", a.dir }, { "octaves", a.octaves },
                         { "count", p.count }, { "swing", p.swing }, { "steps", steps } };
}

session::SoundArp arpFromJson (const QJsonObject& o)
{
    session::SoundArp a;
    if (o.isEmpty())
        return a;
    a.on = o["on"].toBool (false);
    a.rate = o["rate"].isString() ? NoteRepeat::rateFromName (o["rate"].toString(), NoteRepeat::kRate16)   // V6s3 : par nom
           : o["rate"].isDouble() ? NoteRepeat::rateFromOldIndex (o["rate"].toInt())                      // V6s : ancien numero
           : NoteRepeat::kRate16;
    a.dir = std::clamp (o["dir"].toInt (0), 0, 4);
    a.octaves = std::clamp (o["octaves"].toInt (0), -3, 3);
    session::ArpPattern& p = a.pattern;
    p.count = std::clamp (o["count"].toInt (16), 1, 16);
    p.swing = std::clamp (o["swing"].toInt (0), 0, 100);
    const QJsonArray steps = o["steps"].toArray();
    for (int k = 0; k < 16 && k < steps.size(); ++k)
    {
        const QJsonArray a = steps[k].toArray();
        session::ArpStep& s = p.steps[(size_t) k];
        s.on = a.size() > 0 ? a[0].toInt (1) != 0 : true;
        s.velocity = std::clamp (a.size() > 1 ? a[1].toInt (100) : 100, 10, 200);
        s.length = std::clamp (a.size() > 2 ? a[2].toInt (1) : 1, 0, 2);
        s.transpose = std::clamp (a.size() > 3 ? a[3].toInt (0) : 0, -24, 24);
        s.ratchet = std::clamp (a.size() > 4 ? a[4].toInt (1) : 1, 1, 4);
        s.chance = std::clamp (a.size() > 5 ? a[5].toInt (100) : 100, 0, 100);
    }
    return a;
}

// lot 6b (09/12) : gamme de l'onglet Keyboard (liste a plat) <-> pilote (banque, type)
void scaleToBank (int scale, int& bank, int& type)
{
    bank = 0;
    type = 0;
    const auto& list = music::scales();
    if (scale < 0 || scale >= (int) list.size())
        return;
    QString last;
    int b = -1, t = 0;
    for (int i = 0; i <= scale; ++i)
    {
        if (QString (list[(size_t) i].bank) != last)
        {
            last = list[(size_t) i].bank;
            ++b;
            t = 0;
        }
        else
            ++t;
    }
    bank = b;
    type = t;
}

int bankToScale (int bank, int type)
{
    const auto& list = music::scales();
    QString last;
    int b = -1, t = 0;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (QString (list[(size_t) i].bank) != last)
        {
            last = list[(size_t) i].bank;
            ++b;
            t = 0;
        }
        else
            ++t;
        if (b == bank && t == type)
            return i;
    }
    return 2;                                        // Minor, comme le pilote par defaut
}

QJsonObject memoToJson (const seq::Memo& m)
{
    return { { "important", QString::fromStdString (m.important) }, { "text", QString::fromStdString (m.notes) } };
}

seq::Memo memoFromJson (const QJsonObject& o)
{
    return { o["important"].toString().toStdString(), o["text"].toString().toStdString() };
}

QJsonObject build (QJsonObject d, const QString& name, const seq::Sequencer& sequencer,
                   const session::State& state, int bpm)
{
    d["format"] = "fuzzy-proto";
    d["version"] = kFormatVersion;
    d["name"] = name;
    d["bpm"] = bpm;
    d["master"] = state.masterVolume.load();
    if (state.audioVolume != 100)                    // AV1 : volume general des pistes audio
        d["audio_volume"] = state.audioVolume.load();
    else
        d.remove ("audio_volume");
    {                                                // BUS1 : les 4 bus ; rien d'ecrit s'ils sont comme au depart
        QJsonArray buses;
        bool any = false;
        for (int b = 0; b < session::State::kBuses; ++b)
        {
            const size_t i = (size_t) b;
            QJsonObject o { { "name", state.busName[i] }, { "volume", state.busVolume[i].load() }, { "pan", state.busPan[i].load() } };
            if (state.busOut[i] > 0)
                o["out"] = state.busOut[i];
            writeFx (o, "fx", state, session::State::busFxChain (b));
            any |= ! state.busName[i].isEmpty() || state.busVolume[i] != 100 || state.busPan[i] != 64 || state.busOut[i] > 0 || state.hasFx (session::State::busFxChain (b));
            buses.append (o);
        }
        if (any)
            d["buses"] = buses;
        else
            d.remove ("buses");
    }
    QJsonObject groups = d["groups"].toObject();
    for (int g = 0; g < session::kGroups; ++g)
    {
        QJsonObject gd = groups[key (g)].toObject();
        gd["current"] = sequencer.currentPattern (g);
        gd["volume"] = state.groupVolume[(size_t) g].load();
        if (state.groupPan[(size_t) g] != 64 || gd.contains ("pan"))
            gd["pan"] = state.groupPan[(size_t) g].load();   // meme cle que le pilote
        if (state.groupOut[(size_t) g] > 0)              // E3 : sortie separee
            gd["out"] = state.groupOut[(size_t) g];
        else
            gd.remove ("out");
        if (const auto& m = state.groupMidi[(size_t) g]; m.channel >= 0)   // 31/12 : MIDI OUT de ce projet (absent = reglage general)
            gd["midi_out"] = QJsonObject { { "channel", m.channel }, { "app", m.plusApp }, { "drums", m.drums } };
        else
            gd.remove ("midi_out");
        if (session::anySend (state.groupSend[(size_t) g]))   // BUS1 : envois vers les bus
            gd["sends"] = sendsJson (state.groupSend[(size_t) g]);
        else
            gd.remove ("sends");
        gd["off"] = sequencer.groupOff (g);
        gd["name"] = state.groupLabel[(size_t) g];     // meme cle que la Maschine
        if (session::customGroupColors()[(size_t) g].isValid())   // Settings > Colors : le pilote suit
            gd["hue"] = session::groupHue (g);
        else
            gd.remove ("hue");
        if (! gd.contains ("pan"))
            gd["pan"] = 64;
        {   // lot 6b : tonalite du groupe (cle « key » du pilote ; app_scale : gamme personnalisee de l'appli)
            const session::State::GroupKey& k = state.groupKey[(size_t) g];
            int bank = 0, type = 0;
            scaleToBank (k.scale, bank, type);
            QJsonObject kd { { "root", k.root }, { "octave", k.octave }, { "bank_idx", bank }, { "type_idx", type } };
            if (k.scale < 0)
                kd["app_scale"] = k.scale;
            if (k.pcOctave >= 0 && k.pcOctave != k.octave)
                kd["pc_octave"] = k.pcOctave;          // A2b : octave des touches de l'ordinateur (cle de l'appli)
            gd["key"] = kd;
            session::State::GroupPads p = state.groupPads[(size_t) g];
            const QStringList roleNames = std::exchange (p.roleNames, {});   // Drums 2c1
            if (roleNames.isEmpty())
                gd.remove ("drum_role_names");
            else
                gd["drum_role_names"] = QJsonArray::fromStringList (roleNames);
            if (const auto pc = std::exchange (p.pc, {}); pc.mode >= 0)   // C3 : accords de l'ordinateur (cle de l'appli)
                gd["pc_chords"] = Project::pcChordsToJson (pc);
            else
                gd.remove ("pc_chords");
            const bool roles = std::exchange (p.roles, session::State::GroupPads {}.roles);   // Drums 1a : a part (le pilote garde les cles qu'il ne connait pas)
            if (p != session::State::GroupPads {})   // RC4b2c (cle de l'appli)
                gd["app_pads"] = Project::padsToJson (p);
            else
                gd.remove ("app_pads");
            if (roles)
                gd.remove ("drum_roles");
            else
                gd["drum_roles"] = false;
        }
        if (state.padShift[(size_t) g] != 0)          // lot 6 : decalage des notes des pads (meme cle que le pilote)
            gd["pad_shift"] = state.padShift[(size_t) g].load();
        else
            gd.remove ("pad_shift");
        if (! gd.contains ("name"))
            gd["name"] = "";
        gd.remove ("arp");                           // V6s : l'arpege est maintenant par son (essais V6p)

        // Tous les patterns du groupe (emplacement, nom, longueur, notes)
        QJsonArray patterns;
        for (int idx = 0; idx < seq::kPatternSlots; ++idx)
        {
            if (! sequencer.hasPattern (g, idx))
                continue;
            const seq::Pattern p = sequencer.patternAt (g, idx);
            QJsonArray cells;
            for (int r = 0; r < seq::kMaxRows; ++r)
                for (int t = 0; t < seq::kTracks; ++t)
                    if (! p.rows[(size_t) r][(size_t) t].empty())
                        cells.append (cellToJson (r, t, p.rows[(size_t) r][(size_t) t]));
            // pattern 1 vide et de 16 lignes : rien a ecrire (comme avant)
            if (idx == 0 && cells.isEmpty() && p.length == 16 && p.meter == seq::kMeter44 && sequencer.patternName (g, idx).empty()
                && sequencer.currentPattern (g) == 0)
                continue;
            QJsonObject po { { "index", idx }, { "name", QString::fromStdString (sequencer.patternName (g, idx)) },
                             { "length", p.length }, { "cells", cells } };
            if (p.meter != seq::kMeter44)
                po["signature"] = seq::kMeters[(size_t) p.meter].name;   // Drums 2d (cle de l'appli)
            if (const seq::Memo m = sequencer.patternMemo (g, idx); ! m.empty())
                po["memo"] = memoToJson (m);         // RC4b4 (cle de l'appli, gardee par le pilote)
            patterns.append (po);
        }
        gd["patterns"] = patterns;

        // Samples des sons (le reste des reglages de chaque son est garde tel quel)
        QJsonObject sounds = gd["sounds"].toObject();
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) (g * 16 + s - 1);
            const QString path = state.samples[i];
            QJsonObject sd = sounds[QString::number (s)].toObject();
            if (! path.isEmpty())
                sd["sample"] = path;
            else
                sd.remove ("sample");
            if (plugins::isPluginSound (path) && ! plugins::syncOn (path))   // P2 : bouton Sync eteint
                sd["sync"] = false;
            else
                sd.remove ("sync");
            if (! state.soundLabel[i].isEmpty())     // V6r : nom donne au son
                sd["name"] = state.soundLabel[i];
            else
                sd.remove ("name");
            if (state.soundColor[i].isValid())       // V6y13 : couleur du pad (sans cle : celle du groupe)
                sd["color"] = state.soundColor[i].name();
            else
                sd.remove ("color");
            if (state.soundParams[i].isEmpty())          // V6z1 : liens de la page PARAMS
                sd.remove ("param_links");
            else
                sd["param_links"] = QJsonDocument::fromJson (state.soundParams[i].toUtf8()).object();
            if (state.soundArp[i] == session::SoundArp {})   // V6s : arpege du son (s'il a change)
                sd.remove ("arp");
            else
                sd["arp"] = arpToJson (state.soundArp[i]);
            // Lecture : enveloppe du prototype (ONE-SHOT / ADSR) + boucle (cle « loop »)
            const int mode = state.playMode[i];
            if (sd.contains ("envelope") || mode != session::State::defaultMode (s) || state.releaseMs[i] != 150)
            {
                QJsonObject env = sd["envelope"].toObject();
                env["mode"] = mode == session::State::OneShot ? "ONE-SHOT"
                            : mode == session::State::Audio ? "AUDIO"          // V5f
                            : mode == session::State::AudioSP ? "AUDIO-SP"
                            : "ADSR";
                env["release"] = state.releaseMs[i].load();
                sd["envelope"] = env;
            }
            // Volume et reglages (Volume, Pan, Pitch, Cutoff), comme le pilote
            const QJsonArray params { state.soundVolume[i].load(), state.soundPan[i].load(),
                                      state.soundPitch[i].load(), state.soundCutoff[i].load() };
            if (sd.contains ("params") || state.soundVolume[i] != 100 || state.soundPan[i] != 64
                || state.soundPitch[i] != 64 || state.soundCutoff[i] != 90)
            {
                sd["volume"] = state.soundVolume[i].load();
                sd["params"] = params;
            }
            if (state.soundOut[i] >= 0)                   // E3 : sa propre sortie (absente = celle du groupe)
                sd["out"] = state.soundOut[i];
            else
                sd.remove ("out");
            if (session::anySend (state.soundSend[i]))    // BUS2
                sd["sends"] = sendsJson (state.soundSend[i]);
            else
                sd.remove ("sends");
            if (state.soundReverse[i])                    // sample a l'envers
                sd["reverse"] = true;
            else
                sd.remove ("reverse");
            if (state.poly (g, s) != state.polyUnwritten (g, s))   // polyphonie
                sd["polyphony"] = state.poly (g, s);
            else
                sd.remove ("polyphony");
            if (state.soundMoves[i] == 0)                 // T1 : Transpose Notes (cles de l'appli)
                sd.remove ("transpose");
            else
                sd["transpose"] = state.soundMoves[i] == 1;
            if (state.soundKeepBelow[i] > 0)
                sd["keep_below"] = state.soundKeepBelow[i];
            else
                sd.remove ("keep_below");
            if (state.edited (i))                         // ED1 : « sample » : l'original, « file » : le WAV modifie (chemins relatifs : mapPaths)
            {
                sd["edit"] = editToJson (state.soundEdit[i]);
            }
            else
                sd.remove ("edit");
            // Sons lies et coupures : "B-03" = groupe B, son 3 (meme format pour le pilote)
            for (const bool cuts : { false, true })
            {
                QJsonArray list;
                const auto& m = (cuts ? state.cutMask : state.linkMask)[i];
                for (int j = 0; j < session::kGroups * 16; ++j)
                    if (session::State::hasBit (m, j))
                        list.append (QString ("%1-%2").arg (session::groupName (j / 16)).arg (j % 16 + 1, 2, 10, QChar ('0')));
                if (list.isEmpty())
                    sd.remove (cuts ? "cuts" : "links");
                else
                    sd[cuts ? "cuts" : "links"] = list;
            }
            // Synthe comme le pilote : nom, « None » = son vide, sans cle = celui du pad
            static const QStringList synthNames { "Kick", "Snare", "Closed HH", "Open HH", "Tone" };
            const int syn = state.synth[i];
            if (syn < 0)
                sd.remove ("synth");
            else
                sd["synth"] = syn == 0 ? QString ("None") : synthNames.value (syn - 1, "Tone");
            if (mode == session::State::Loop || mode == session::State::LoopSP || sd.contains ("loop"))
            {
                auto round4 = [] (float v) { return std::round (v * 10000.0) / 10000.0; };
                QJsonObject lo { { "on", mode == session::State::Loop || mode == session::State::LoopSP },
                                 { "start", round4 (state.loopStart[i]) },
                                 { "end", round4 (state.loopEnd[i]) } };
                if (mode == session::State::LoopSP)
                    lo["sp"] = true;                 // boucle SP : un appui = marche, un appui = arret
                sd["loop"] = lo;
            }
            writeFx (sd, "fx", state, session::State::soundFxChain (g, s));   // effets du son (V5g)
            if (! sd.isEmpty() || sounds.contains (QString::number (s)))
                sounds[QString::number (s)] = sd;
        }
        if (! sounds.isEmpty())
            gd["sounds"] = sounds;
        writeFx (gd, "fx", state, g);                  // effets du groupe (V5b)
        groups[key (g)] = gd;
    }
    d["groups"] = groups;
    {   // lot 6b : groupes lies (LINK), comme le pilote
        QJsonArray linked;
        for (int g = 0; g < session::kGroups; ++g)
            if (state.keyLinked[(size_t) g])
                linked.append (key (g));
        d["linked"] = linked;
    }
    writeFx (d, "master_fx", state, session::State::kMasterFx);   // effets du master (V5b)
    // Scenes : le pattern de chaque groupe (null = groupe libre, -1 = silence), comme le pilote
    QJsonArray scenes;
    for (int i = 0; i < seq::kPatternSlots; ++i)
    {
        const seq::Scene sc = sequencer.scene (i);
        if (! sc.used)
            continue;
        QJsonObject combo;
        for (int g = 0; g < session::kGroups; ++g)
            combo[key (g)] = sc.pattern[(size_t) g] == seq::kFree ? QJsonValue (QJsonValue::Null) : QJsonValue (sc.pattern[(size_t) g]);
        QJsonObject so { { "index", i }, { "name", QString::fromStdString (sc.name) }, { "groups", combo } };
        if (! sc.memo.empty())
            so["memo"] = memoToJson (sc.memo);       // RC4b4
        if (sc.locked)
            so["locked"] = true;                     // meme cle que le pilote
        if (sc.color >= 0)
            so["color"] = sc.color;                  // couleur choisie (l'app)
        if (sc.hasFx())                              // V6t : effets de la scene (meme cle que le pilote)
        {
            QJsonObject fx, busFx;                   // BUS3a : les bus dans leur propre cle « bus_fx » (« 1 », « 1.2 ») : le pilote ne la perd pas
            for (int c = 0; c < seq::kSceneFxChains; ++c)
            {
                const int bus = seq::sceneFxBus (c);
                QJsonObject& into = bus >= 0 ? busFx : fx;
                const QString voice = bus >= 0 ? QString::number (bus + 1) : c < session::kGroups ? key (c) : QStringLiteral ("MASTER");
                if (sc.fx[(size_t) c] != seq::kFxKeep)
                    into[voice] = sc.fx[(size_t) c] == seq::kFxOff ? "off" : "on";
                for (int k = 0; k < seq::kSceneFxSlots; ++k)   // V6t1 : « A.2 » = 2e effet du groupe A
                    if (const signed char v = sc.fxSlot[(size_t) c][(size_t) k]; v != seq::kFxKeep)
                        into[voice + "." + QString::number (k + 1)] = v == seq::kFxOff ? "off" : "on";
            }
            if (! fx.isEmpty())
                so["fx"] = fx;
            if (! busFx.isEmpty())
                so["bus_fx"] = busFx;
        }
        scenes.append (so);
    }
    d["scenes"] = scenes;
    if (const auto& n = state.notes; n != session::State::ProjectNotes {})   // RC4b4 : fiche du projet
    {
        QJsonArray chords;
        for (const QString& c : n.chords)
            chords.append (c);
        d["notes"] = QJsonObject { { "chords", chords }, { "important", n.important }, { "text", n.notes } };
    }
    else
        d.remove ("notes");
    writeMulti (d, state, bpm);                             // onglet Multi (V6a)
    // Morceau : meme format que le pilote (arrangement, arr_loop, song_mode)
    QJsonArray arr;
    for (const seq::SongEntry& e : sequencer.song())
    {
        QJsonObject eo { { "scene", e.scene }, { "repeats", e.repeats } };
        if (e.bars > 0)
            eo["bars"] = e.bars;
        if (e.width != 1)                        // C5 : colonne etiree (vue Columns)
            eo["width"] = e.width;
        arr.append (eo);
    }
    // (ecrits seulement s'ils servent : un ancien projet n'est pas « modifie » a l'ouverture)
    if (! arr.isEmpty() || d.contains ("arrangement"))
        d["arrangement"] = arr;
    if (! sequencer.songLoop() || d.contains ("arr_loop"))
        d["arr_loop"] = sequencer.songLoop();
    if (sequencer.songMode() || d.contains ("song_mode"))
        d["song_mode"] = sequencer.songMode();
    if (state.swing.load() != 0 || d.contains ("swing"))
        d["swing"] = state.swing.load();             // meme cle que le pilote
    if (state.soloAll.load() || d.contains ("solo_all"))
        d["solo_all"] = state.soloAll.load();        // V6i : solo commun pads / Multi
    // A2b : Settings > General > « Mute / Solo when changing project » = Save with the project : les Mute / Solo
    // des groupes et des sons (numeros allumes ; son = groupe * 16 + son - 1) ; cle propre a l'appli
    if (QSettings().value ("project/muteSolo", "reset").toString() == "save" || d.contains ("mute_solo"))
    {
        auto on = [] (const auto& flags)
        {
            QJsonArray a;
            for (size_t i = 0; i < flags.size(); ++i)
                if (flags[i])
                    a.append ((int) i);
            return a;
        };
        d["mute_solo"] = QJsonObject { { "group_mute", on (state.groupMute) }, { "group_solo", on (state.groupSolo) },
                                       { "sound_mute", on (state.soundMute) }, { "sound_solo", on (state.soundSolo) },
                                       { "bus_mute", on (state.busMute) }, { "bus_solo", on (state.busSolo) },   // BUS1
                                       { "audio_mute", state.audioMute.load() }, { "audio_solo", state.audioSolo.load() } };   // AV1
    }
    // Toutes les songs (versions) : cle de l'app (le pilote joue « arrangement » = la song choisie)
    const auto songs = sequencer.allSongs();
    if (songs.size() > 1 || d.contains ("songs"))
    {
        QJsonArray list;
        for (const auto& sl : songs)
        {
            QJsonArray ea;
            for (const auto& e : sl.entries)
            {
                QJsonObject eo { { "scene", e.scene }, { "repeats", e.repeats } };
                if (e.bars > 0)
                    eo["bars"] = e.bars;
                if (e.width != 1)                        // C5 : colonne etiree (vue Columns)
                    eo["width"] = e.width;
                ea.append (eo);
            }
            QJsonObject so { { "name", QString::fromStdString (sl.name) }, { "arrangement", ea }, { "arr_loop", sl.loop },
                             { "loop_from", sl.loopFrom }, { "loop_to", sl.loopTo } };
            writeEnd (so, "end", sl.end);                // MA2
            list.append (so);
        }
        d["songs"] = list;
        d["song_current"] = sequencer.currentSong();
    }
    int la = -1, lb = -1;                             // zone de boucle (l'app seulement ; le pilote l'ignore)
    sequencer.songLoopRange (la, lb);
    if (la >= 0 || d.contains ("song_loop_from"))
    {
        d["song_loop_from"] = la;
        d["song_loop_to"] = lb;
    }
    writeEnd (d, "song_end", sequencer.songEnd());    // MA2
    return d;
}

// 08/12 : chemins des fichiers du projet. Sur le disque, un fichier rangé DANS le dossier du projet
// (plugins/A-01.fzplugin, samples/..., FX-A-1.fzplugin) est écrit en chemin relatif : le projet peut
// être déplacé ou renommé. En mémoire, les chemins restent complets. Clés concernées : « sample »
// (sons, instruments, plugins) et « file » (effets, clips du Multi).
QJsonValue mapPaths (const QJsonValue& v, const std::function<QString (const QString&)>& f)
{
    if (v.isArray())
    {
        QJsonArray out;
        for (const QJsonValue& e : v.toArray())
            out.append (mapPaths (e, f));
        return out;
    }
    if (! v.isObject())
        return v;
    QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it)
    {
        if ((it.key() == "sample" || it.key() == "file") && it->isString() && ! it->toString().isEmpty())
            *it = f (it->toString());
        else if (it->isObject() || it->isArray())
            *it = mapPaths (*it, f);
    }
    return o;
}

}   // namespace (ferme ici pour les deux fonctions publiques ci-dessous)

QString Project::relativePath (const QString& path, const QString& folder)
{
    if (QDir::isRelativePath (path))
        return path;
    const QString base = QDir::cleanPath (QDir (folder).absolutePath()) + "/";
    const QString full = QDir::cleanPath (path);
    if (full.startsWith (base, Qt::CaseInsensitive))
        return full.mid (base.size());
    // un raccourci dans le chemin (Mac : /var -> /private/var) : chemins deplies (fichiers existants)
    const QString realBase = QFileInfo (folder).canonicalFilePath() + "/";
    const QString realFull = QFileInfo (path).canonicalFilePath();
    if (realBase.size() > 1 && ! realFull.isEmpty() && realFull.startsWith (realBase, Qt::CaseInsensitive))
        return realFull.mid (realBase.size());
    return path;
}

QString Project::renamedKit (const QString& path)
{
    // R1 (25/12) : « Fuzzy Test Kit » s'appelle « Fuzzy Base Kit » (memes sons) : un projet ou un groupe d'avant retrouve les siens
    QString now = path;
    now.replace (QLatin1String ("/Fuzzy Test Kit/"), QLatin1String ("/Fuzzy Base Kit/"));
    return now != path && ! QFileInfo::exists (path) && QFileInfo::exists (now) ? now : path;
}

QString Project::absolutePath (const QString& path, const QString& folder)
{
    if (QDir::isRelativePath (path))
        return QDir::cleanPath (QDir (folder).filePath (path));
    // Ancien projet (chemin complet) déplacé : le fichier n'est plus là ; s'il était rangé dans
    // un dossier .fuzzy, on le cherche au même endroit du projet ouvert
    if (QFileInfo::exists (path))
        return path;
    if (const QString kit = renamedKit (path); kit != path)
        return kit;
    const int at = path.lastIndexOf (".fuzzy/", -1, Qt::CaseInsensitive);
    if (at < 0)
        return path;
    const QString moved = QDir::cleanPath (QDir (folder).filePath (path.mid (at + 7)));
    if (QFileInfo::exists (moved))
        return moved;
    // RC2 : le fichier etait dans un AUTRE projet (« BEESBEE.fuzzy/plugins/B-01.fzplugin ») : si les projets ont
    // ete deplaces ensemble, il est a cote du projet ouvert
    const int slash = path.lastIndexOf ('/', at);
    const QString neighbour = QDir::cleanPath (QDir (folder).filePath ("../" + path.mid (slash + 1)));
    return QFileInfo::exists (neighbour) ? neighbour : path;
}

namespace {

} // namespace

QJsonObject soundArpToJson (const session::SoundArp& a) { return arpToJson (a); }
session::SoundArp soundArpFromJson (const QJsonObject& o) { return arpFromJson (o); }

void Project::reset()
{
    name = "UNTITLED";
    file.clear();
    data = {};
    savedText.clear();
    saved = {};
}

bool Project::load (const QString& path, QString& error)
{
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly))
    {
        error = QCoreApplication::translate ("Project", "Cannot open %1").arg (path);
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson (f.readAll(), &parse);
    if (! doc.isObject())
    {
        error = QCoreApplication::translate ("Project", "Not a Fuzzy project: %1").arg (parse.errorString());
        return false;
    }
    // 08/12 : chemins relatifs (dans le dossier du projet) rendus complets ; anciens projets déplacés réparés
    const QString projectFolder = QFileInfo (path).absolutePath();
    data = mapPaths (doc.object(), [&] (const QString& p) { return absolutePath (p, projectFolder); }).toObject();
    // Nom : celui du fichier, sinon celui du dossier NOM.fuzzy
    const QString folder = QFileInfo (QFileInfo (path).absolutePath()).completeBaseName();
    name = cleanName (data["name"].toString (folder));
    // NOM1 : dossier renomme (ici, ou dans le Finder) : c'est lui qui compte. Avant, le projet s'enregistrait a cote, sous l'ancien nom
    if (QFileInfo (projectFolder).suffix().compare ("fuzzy", Qt::CaseInsensitive) == 0)
        name = cleanName (folder);
    file = QFileInfo (path).absoluteFilePath();
    return true;
}

void Project::toApp (seq::Sequencer& sequencer, session::State& state, int& bpm) const
{
    bpm = std::clamp (data["bpm"].toInt (120), 30, 300);
    {   // RC4b4 : fiche du projet
        const QJsonObject n = data["notes"].toObject();
        state.notes = {};
        const QJsonArray chords = n["chords"].toArray();
        for (int k = 0; k < 5; ++k)
            state.notes.chords[(size_t) k] = chords.at (k).toString();
        state.notes.important = n["important"].toString();
        state.notes.notes = n["text"].toString();
    }
    state.masterVolume = std::clamp (data["master"].toInt (100), 0, 127);
    state.audioVolume = std::clamp (data["audio_volume"].toInt (100), 0, 127);   // AV1
    readFx (data, "master_fx", state, session::State::kMasterFx);   // effets du master (V5b)
    {                                                // BUS1 (absents : comme au depart, rien ne reste du projet d'avant)
        state.clearBuses();
        const QJsonArray buses = data["buses"].toArray();
        for (int b = 0; b < session::State::kBuses; ++b)
        {
            const QJsonObject o = buses.at (b).toObject();
            const size_t i = (size_t) b;
            state.busName[i] = o["name"].toString().trimmed().left (session::State::kBusNameMax);
            state.busVolume[i] = std::clamp (o["volume"].toInt (100), 0, 127);
            state.busPan[i] = std::clamp (o["pan"].toInt (64), 0, 127);
            state.busOut[i] = session::State::validOut (o["out"].toInt (0));
            readFx (o, "fx", state, session::State::busFxChain (b));
        }
    }
    const QJsonObject groups = data["groups"].toObject();
    state.keysInProject = false;                     // lot 6b
    const QJsonArray linked = data["linked"].toArray();
    for (int g = 0; g < session::kGroups; ++g)
    {
        const QJsonObject gd = groups[key (g)].toObject();
        if (gd["key"].isObject())                    // lot 6b : tonalite du groupe
        {
            const QJsonObject kd = gd["key"].toObject();
            session::State::GroupKey& k = state.groupKey[(size_t) g];
            k.root = std::clamp (kd["root"].toInt (0), 0, 11);
            k.octave = std::clamp (kd["octave"].toInt (3), 0, 7);
            k.pcOctave = kd.contains ("pc_octave") ? std::clamp (kd["pc_octave"].toInt (3), 0, 7) : -1;   // A2b
            k.scale = bankToScale (kd["bank_idx"].toInt (0), kd["type_idx"].toInt (2));
            if (kd.contains ("app_scale") && kd["app_scale"].toInt (0) < 0)
                k.scale = kd["app_scale"].toInt();
            state.keysInProject = true;
        }
        state.groupPads[(size_t) g] = Project::padsFromJson (gd["app_pads"].toObject());   // RC4b2c
        state.groupPads[(size_t) g].roles = gd["drum_roles"].toBool (true);   // Drums 1a
        state.groupPads[(size_t) g].pc = pcChordsFromJson (gd["pc_chords"].toObject());   // C3
        state.groupPads[(size_t) g].roleNames = roleNamesFromJson (gd["drum_role_names"]);   // Drums 2c1
        state.keyLinked[(size_t) g] = linked.contains (QJsonValue (key (g)));
        state.groupVolume[(size_t) g] = std::clamp (gd["volume"].toInt (100), 0, 127);
        state.groupPan[(size_t) g] = std::clamp (gd["pan"].toInt (64), 0, 127);
        state.groupOut[(size_t) g] = session::State::validOut (gd["out"].toInt (0));   // E3
        {
            const QJsonObject m = gd["midi_out"].toObject();   // 31/12
            state.groupMidi[(size_t) g] = {};
            if (const int ch = m["channel"].toInt (-1); ch >= 0 && ch <= 16)
                state.groupMidi[(size_t) g] = { ch, m["app"].toBool(), m["drums"].toBool() };
        }
        state.groupSend[(size_t) g] = sendsFrom (gd["sends"]);   // BUS1
        state.padShift[(size_t) g] = std::clamp (gd["pad_shift"].toInt (0), -48, 48);   // lot 6
        state.groupLabel[(size_t) g] = gd["name"].toString().trimmed().left (session::kGroupLabelMax);   // RC5a : 16   // RC4b2c : minuscules gardees
        readFx (gd, "fx", state, g);                   // effets du groupe (V5b)
        const QJsonObject sounds = gd["sounds"].toObject();
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) (g * 16 + s - 1);
            const QJsonObject sd = sounds[QString::number (s)].toObject();
            state.samples[i] = sd["sample"].toString();
            if (plugins::isPluginSound (state.samples[i]))
                plugins::setSyncOn (state.samples[i], sd["sync"].toBool (true));   // P2
            state.soundLabel[i] = sd["name"].toString().simplified().left (16).trimmed();   // V6r
            state.soundColor[i] = session::colorFrom (sd["color"].toString());   // V6y13
            state.soundArp[i] = arpFromJson (sd["arp"].toObject());   // V6s
            state.soundParams[i] = sd["param_links"].isObject()      // V6z1
                ? QString::fromUtf8 (QJsonDocument (sd["param_links"].toObject()).toJson (QJsonDocument::Compact)) : QString();
            static const QStringList synthNames { "Kick", "Snare", "Closed HH", "Open HH", "Tone" };
            const QString syn = sd["synth"].toString();
            state.synth[i] = syn == "None" ? 0 : synthNames.contains (syn) ? (int) synthNames.indexOf (syn) + 1 : -1;
            state.soundReverse[i] = sd["reverse"].toBool (false);
            state.soundPoly[i] = std::clamp (sd["polyphony"].toInt (state.polyUnwritten (g, s)), 1, 16);   // samples et synth sont deja lus
            state.soundMoves[i] = ! sd["transpose"].isBool() ? 0 : sd["transpose"].toBool() ? 1 : 2;   // T1
            state.soundKeepBelow[i] = std::clamp (sd["keep_below"].toInt (0), 0, 126);
            state.soundEdit[i] = editFrom (sd["edit"].toObject());   // ED1
            for (const bool cuts : { false, true })      // sons lies et coupures ("B-03")
            {
                auto& m = (cuts ? state.cutMask : state.linkMask)[i];
                session::State::clearMask (m);
                for (const auto& v : sd[cuts ? "cuts" : "links"].toArray())
                {
                    const QStringList parts = v.toString().split ('-');
                    if (parts.size() != 2)
                        continue;
                    int tg = -1;
                    for (int k = 0; k < session::kGroups; ++k)
                        if (session::groupName (k) == parts[0])
                            tg = k;
                    const int ts = parts[1].toInt();
                    if (tg >= 0 && ts >= 1 && ts <= 16)
                        session::State::setBit (m, tg * 16 + ts - 1, true);
                }
            }
            const QJsonArray params = sd["params"].toArray();
            state.soundVolume[i] = std::clamp (sd["volume"].toInt (params.size() > 0 ? params[0].toInt (100) : 100), 0, 127);
            state.soundPan[i] = std::clamp (params.size() > 1 ? params[1].toInt (64) : 64, 0, 127);
            state.soundOut[i] = session::State::validOut (sd["out"].toInt (-1), -1);   // E3
            state.soundSend[i] = sendsFrom (sd["sends"]);   // BUS2
            state.soundPitch[i] = std::clamp (params.size() > 2 ? params[2].toInt (64) : 64, 0, 127);
            state.soundCutoff[i] = std::clamp (params.size() > 3 ? params[3].toInt (90) : 90, 0, 127);
            const QJsonObject env = sd["envelope"].toObject();
            const QJsonObject loop = sd["loop"].toObject();
            state.playMode[i] = ! env.contains ("mode") ? session::State::defaultMode (s)
                              : env["mode"].toString() == "ONE-SHOT" ? session::State::OneShot
                              : env["mode"].toString() == "AUDIO" ? session::State::Audio          // V5f
                              : env["mode"].toString() == "AUDIO-SP" ? session::State::AudioSP
                              : loop["on"].toBool() ? (loop["sp"].toBool() ? session::State::LoopSP : session::State::Loop)
                              : session::State::Gate;
            state.releaseMs[i] = std::clamp (env["release"].toInt (150), 5, 5000);
            state.loopStart[i] = (float) std::clamp (loop["start"].toDouble (0), 0.0, 1.0);
            state.loopEnd[i] = (float) std::clamp (loop["end"].toDouble (1), 0.0, 1.0);
            readFx (sd, "fx", state, session::State::soundFxChain (g, s));   // effets du son (V5g)
        }
        // Tous les patterns du groupe ; le pattern choisi (« current ») existe toujours
        sequencer.selectPattern (g, 0, false);         // on repart de rien
        for (int idx = 1; idx < seq::kPatternSlots; ++idx)
            sequencer.removePattern (g, idx);
        sequencer.removePattern (g, 0);
        sequencer.setPatternLength (g, 16);
        const int current = std::clamp (gd["current"].toInt (0), 0, seq::kPatternSlots - 1);
        for (const auto& pv : gd["patterns"].toArray())
        {
            const QJsonObject pd = pv.toObject();
            const int idx = pd["index"].toInt (-1);
            if (idx < 0 || idx >= seq::kPatternSlots)
                continue;
            seq::Pattern p;
            p.length = std::clamp (pd["length"].toInt (16), 1, seq::kMaxRows);
            p.meter = seq::meterNamed (pd["signature"].toString().toStdString());
            for (const auto& cv : pd["cells"].toArray())
            {
                int row = 0, track = 0;
                seq::Cell c;
                if (cellFromJson (cv.toArray(), row, track, c))
                    p.rows[(size_t) row][(size_t) track] = c;
            }
            sequencer.setPatternAt (g, idx, p);
            sequencer.setPatternName (g, idx, pd["name"].toString().toStdString());
            sequencer.setPatternMemo (g, idx, memoFromJson (pd["memo"].toObject()));   // RC4b4
        }
        sequencer.selectPattern (g, current, false);   // cree un pattern vide s'il manque
        sequencer.setGroupOff (g, true);             // a l'ouverture, rien ne joue (NOW PLAYING vide) : on lance
    }
    // Scenes
    for (int i = 0; i < seq::kPatternSlots; ++i)
        sequencer.setScene (i, seq::Scene());
    sequencer.setCurrentScene (-1);
    readMulti (data, state, bpm);                           // onglet Multi (V6a)
    for (const auto& sv : data["scenes"].toArray())
    {
        const QJsonObject sd = sv.toObject();
        const int i = sd["index"].toInt (-1);
        if (i < 0 || i >= seq::kPatternSlots)
            continue;
        seq::Scene sc;
        sc.used = true;
        sc.name = sd["name"].toString().toStdString();
        sc.locked = sd["locked"].toBool (false);
        sc.memo = memoFromJson (sd["memo"].toObject());   // RC4b4
        sc.color = std::clamp (sd["color"].toInt (-1), -1, 359);
        const QJsonObject combo = sd["groups"].toObject();
        for (int g = 0; g < session::kGroups; ++g)
        {
            const QJsonValue v = combo[key (g)];
            sc.pattern[(size_t) g] = v.isDouble() ? std::clamp (v.toInt(), -1, seq::kPatternSlots - 1) : seq::kFree;
        }
        const QJsonObject groupFx = sd["fx"].toObject(), busFx = sd["bus_fx"].toObject();   // V6t : « off » / « on » ; absent : inchange
        auto state3 = [] (const QString& v) { return v == "off" ? seq::kFxOff : v == "on" ? seq::kFxOn : seq::kFxKeep; };
        for (int c = 0; c < seq::kSceneFxChains; ++c)
        {
            const int bus = seq::sceneFxBus (c);     // BUS3a
            const QJsonObject& fx = bus >= 0 ? busFx : groupFx;
            const QString voice = bus >= 0 ? QString::number (bus + 1) : c < session::kGroups ? key (c) : QStringLiteral ("MASTER");
            sc.fx[(size_t) c] = state3 (fx[voice].toString());
            for (int k = 0; k < seq::kSceneFxSlots; ++k)   // V6t1
                sc.fxSlot[(size_t) c][(size_t) k] = state3 (fx[voice + "." + QString::number (k + 1)].toString());
        }
        sequencer.setScene (i, sc);
    }
    // Morceau
    std::vector<seq::SongEntry> song;
    for (const auto& ev : data["arrangement"].toArray())
    {
        const QJsonObject eo = ev.toObject();
        seq::SongEntry e;
        e.scene = eo["scene"].toInt (-1);
        if (e.scene < 0 || e.scene >= seq::kPatternSlots)
            continue;
        e.repeats = std::clamp (eo["repeats"].toDouble (1), 0.5, 16.0);
        e.bars = std::max (0.0, eo["bars"].toDouble (0));
        e.width = std::clamp (eo["width"].toDouble (1), 0.4, 6.0);   // C5
        song.push_back (e);
    }
    sequencer.setSong (song);
    sequencer.songStartFrom (0);
    sequencer.setSongLoop (data["arr_loop"].toBool (true));
    sequencer.setSongMode (data["song_mode"].toBool (false));
    state.swing = std::clamp (data["swing"].toInt (0), 0, 100);
    state.soloAll = data["solo_all"].toBool (false);   // V6i
    state.muteSoloInProject = data.contains ("mute_solo");   // A2b : appliques ou non par MainWindow (reglage)
    if (state.muteSoloInProject)
    {
        state.clearMuteSolo();
        const QJsonObject ms = data["mute_solo"].toObject();
        auto read = [&ms] (const char* name, auto& flags)
        {
            for (const QJsonValue& v : ms[name].toArray())
                if (const int i = v.toInt (-1); i >= 0 && i < (int) flags.size())
                    flags[(size_t) i] = true;
        };
        read ("group_mute", state.groupMute);
        read ("group_solo", state.groupSolo);
        read ("sound_mute", state.soundMute);
        read ("sound_solo", state.soundSolo);
        read ("bus_mute", state.busMute);            // BUS1
        read ("bus_solo", state.busSolo);
        state.audioMute = ms["audio_mute"].toBool (false);   // AV1
        state.audioSolo = ms["audio_solo"].toBool (false);
    }
    sequencer.setSongLoopRange (data["song_loop_from"].toInt (-1), data["song_loop_to"].toInt (-1));
    // Plusieurs songs : la choisie vient d'« arrangement » (peut-etre modifiee par la Maschine)
    if (data.contains ("songs"))
    {
        auto readEntries = [] (const QJsonArray& a)
        {
            std::vector<seq::SongEntry> out;
            for (const auto& ev : a)
            {
                const QJsonObject eo = ev.toObject();
                seq::SongEntry e;
                e.scene = eo["scene"].toInt (-1);
                if (e.scene < 0 || e.scene >= seq::kPatternSlots)
                    continue;
                e.repeats = std::clamp (eo["repeats"].toDouble (1), 0.5, 16.0);
                e.bars = std::max (0.0, eo["bars"].toDouble (0));
                e.width = std::clamp (eo["width"].toDouble (1), 0.4, 6.0);   // C5
                out.push_back (e);
            }
            return out;
        };
        std::vector<seq::SongSlot> list;
        for (const auto& v : data["songs"].toArray())
        {
            const QJsonObject so = v.toObject();
            seq::SongSlot sl;
            sl.name = so["name"].toString ("Song").toStdString();
            sl.entries = readEntries (so["arrangement"].toArray());
            sl.loop = so["arr_loop"].toBool (true);
            sl.loopFrom = so["loop_from"].toInt (-1);
            sl.loopTo = so["loop_to"].toInt (-1);
            sl.end = readEnd (so, "end");              // MA2
            list.push_back (sl);
        }
        const int cur = std::clamp (data["song_current"].toInt (0), 0, std::max (0, (int) list.size() - 1));
        if (! list.empty())
        {
            list[(size_t) cur].entries = song;       // « arrangement » fait foi pour la song choisie
            list[(size_t) cur].loop = data["arr_loop"].toBool (true);
            list[(size_t) cur].loopFrom = data["song_loop_from"].toInt (-1);
            list[(size_t) cur].loopTo = data["song_loop_to"].toInt (-1);
            list[(size_t) cur].end = readEnd (data, "song_end");
            sequencer.setAllSongs (list, cur);
        }
    }
    else
        sequencer.setAllSongs ({ seq::SongSlot { "Main", song, data["arr_loop"].toBool (true),
                                                 data["song_loop_from"].toInt (-1), data["song_loop_to"].toInt (-1), readEnd (data, "song_end") } }, 0);
}

void Project::fromApp (const seq::Sequencer& sequencer, const session::State& state, int bpm)
{
    data = build (data, name, sequencer, state, bpm);
}

QByteArray Project::text() const
{
    return QJsonDocument (data).toJson (QJsonDocument::Indented);
}

bool Project::modified (const seq::Sequencer& sequencer, const session::State& state, int bpm) const
{
    return QJsonDocument (build (data, name, sequencer, state, bpm)).toJson (QJsonDocument::Indented) != savedText;
}

// --- SL1 (31/12) : setlist ---------------------------------------------------------------------------------
namespace
{
// Ce que jouer change revient comme dans `from` (le projet enregistre)
QJsonObject withoutPlaying (QJsonObject d, const QJsonObject& from)
{
    const auto back = [] (QJsonObject& o, const QJsonObject& was, std::initializer_list<const char*> keys)
    {
        for (const char* k : keys)
            if (was.contains (QLatin1String (k)))
                o[QLatin1String (k)] = was[QLatin1String (k)];
            else
                o.remove (QLatin1String (k));
    };
    back (d, from, { "song_mode", "song_current", "song_loop_from", "song_loop_to", "arr_loop", "mute_solo" });
    if (d["songs"].isArray())
    {
        QJsonArray songs = d["songs"].toArray();
        const QJsonArray was = from["songs"].toArray();
        for (int i = 0; i < songs.size() && i < was.size(); ++i)
        {
            QJsonObject s = songs[i].toObject();
            back (s, was[i].toObject(), { "arr_loop", "loop_from", "loop_to" });
            songs[i] = s;
        }
        d["songs"] = songs;
        if (const int c = d["song_current"].toInt(); c >= 0 && c < songs.size())   // « arrangement » : la song choisie
            d["arrangement"] = songs[c].toObject()["arrangement"];
    }
    QJsonObject groups = d["groups"].toObject();
    const QJsonObject before = from["groups"].toObject();
    const QStringList names = groups.keys();
    for (const QString& g : names)
    {
        QJsonObject o = groups[g].toObject();
        const QJsonObject was = before[g].toObject();
        back (o, was, { "current", "off", "pad_shift", "app_pads", "pc_chords" });
        QJsonObject k = o["key"].toObject();
        back (k, was["key"].toObject(), { "octave", "pc_octave" });
        o["key"] = k;
        // Un pattern vide ouvert en passant : rien a garder
        QSet<int> known;
        const QJsonArray old = was["patterns"].toArray(), now = o["patterns"].toArray();
        for (const auto& p : old)
            known.insert (p.toObject()["index"].toInt());
        QJsonArray keep;
        for (const auto& v : now)
        {
            const QJsonObject p = v.toObject();
            if (known.contains (p["index"].toInt()) || ! p["cells"].toArray().isEmpty() || ! p["name"].toString().isEmpty() || p.contains ("memo"))
                keep.append (p);
        }
        o["patterns"] = keep;
        groups[g] = o;
    }
    d["groups"] = groups;
    return d;
}

void collectFiles (const QJsonValue& v, QStringList& out)
{
    if (v.isArray())
    {
        for (const QJsonValue& e : v.toArray())
            collectFiles (e, out);
        return;
    }
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it)
        if ((it.key() == "sample" || it.key() == "file") && it->isString())
        {
            if (const QString f = it->toString(); ! f.isEmpty() && ! out.contains (f))
                out << f;
        }
        else if (it.key() != "edit" && (it->isObject() || it->isArray()))   // ED1 : l'original d'un son modifie ne joue pas
            collectFiles (*it, out);
}
}

bool Project::changedOnStage (const seq::Sequencer& sequencer, const session::State& state, int bpm) const
{
    return withoutPlaying (build (data, name, sequencer, state, bpm), saved) != withoutPlaying (saved, saved);
}

bool Project::saveStage (const seq::Sequencer& sequencer, const session::State& state, int bpm, const QHash<QString, QString>& plugins, QString& error) const
{
    const QString folder = QFileInfo (file).absolutePath(), stage = folder + "/stage";
    const QJsonObject now = withoutPlaying (build (data, name, sequencer, state, bpm), saved);
    QSaveFile out (stage + "/project.json");
    if (! QDir().mkpath (stage) || ! out.open (QIODevice::WriteOnly)
        || out.write (QJsonDocument (mapPaths (now, [&] (const QString& p) { return plugins.contains (p) ? plugins.value (p) : relativePath (p, folder); }).toObject())
                          .toJson (QJsonDocument::Indented)) < 0
        || ! out.commit())
    {
        error = QCoreApplication::translate ("Project", "Cannot write %1").arg (out.fileName());
        return false;
    }
    return true;
}

Project::Summary Project::summary (const QString& path)
{
    Summary s;
    Project p;
    QString error;
    if (! p.load (path, error))
        return s;
    const QJsonObject& d = p.data;
    s.ok = true;
    s.bpm = std::clamp (d["bpm"].toInt (120), 30, 300);
    s.important = d["notes"].toObject()["important"].toString().simplified();
    const QJsonObject groups = d["groups"].toObject();
    for (int g = 0; g < session::kGroups; ++g)
    {
        const QJsonObject k = groups[key (g)].toObject()["key"].toObject();
        if (k.isEmpty())
            continue;
        QString& name = s.keys[(size_t) g];
        static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        int scale = bankToScale (k["bank_idx"].toInt (0), k["type_idx"].toInt (2));
        if (k["app_scale"].toInt (0) < 0)
            scale = k["app_scale"].toInt();
        const auto& all = music::scales();
        const auto& mine = music::customScales();
        name = roots[std::clamp (k["root"].toInt (0), 0, 11)];
        if (scale >= 0 && scale < (int) all.size())
            name += QString (" ") + all[(size_t) scale].name;
        else if (scale < 0 && -scale - 1 < (int) mine.size())
            name += " " + mine[(size_t) (-scale - 1)].name;
    }
    // Duree : comme Sequencer::entryRows (le plus long pattern de la scene, fois les reprises)
    std::array<std::array<int, seq::kPatternSlots>, session::kGroups> length {};
    for (int g = 0; g < session::kGroups; ++g)
    {
        length[(size_t) g][0] = seq::kRowsPerBar;
        for (const auto& v : groups[key (g)].toObject()["patterns"].toArray())
            if (const int i = v.toObject()["index"].toInt (-1); i >= 0 && i < seq::kPatternSlots)
                length[(size_t) g][(size_t) i] = v.toObject()["length"].toInt (seq::kRowsPerBar);
    }
    std::array<int, seq::kPatternSlots> rows;
    rows.fill (seq::kRowsPerBar);
    for (const auto& v : d["scenes"].toArray())
    {
        const QJsonObject combo = v.toObject()["groups"].toObject();
        int most = 0;
        for (int g = 0; g < session::kGroups; ++g)
            if (const int i = combo[key (g)].toInt (-1); i >= 0 && i < seq::kPatternSlots)
                most = std::max (most, length[(size_t) g][(size_t) i]);
        if (const int i = v.toObject()["index"].toInt (-1); i >= 0 && i < seq::kPatternSlots && most > 0)
            rows[(size_t) i] = most;
    }
    double total = 0;
    for (const auto& v : d["arrangement"].toArray())
    {
        const QJsonObject e = v.toObject();
        const int scene = e["scene"].toInt (-1);
        const double bars = e["bars"].toDouble();
        total += bars > 0 ? std::lround (bars * seq::kRowsPerBar)
                          : std::max (1L, std::lround ((scene >= 0 && scene < seq::kPatternSlots ? rows[(size_t) scene] : seq::kRowsPerBar) * e["repeats"].toDouble (1)));
    }
    if (total > 0)                                   // MA2 : jusqu'a END
        total = std::max (total, std::ceil (readEnd (d, "song_end").row - 1e-3));
    if (total > 0)
        s.seconds = total / 4.0 * 60.0 / s.bpm;
    collectFiles (d, s.files);
    return s;
}

namespace
{
QJsonObject readObject (const QString& path)
{
    QFile f (path);
    return f.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (f.readAll()).object() : QJsonObject();
}
}

QString Project::movedPath (const QString& path, const QString& from, const QString& to)
{
    const QString start = QDir::cleanPath (from) + "/", clean = QDir::cleanPath (path);
    return clean.startsWith (start, Qt::CaseInsensitive) ? QDir::cleanPath (to) + "/" + clean.mid (start.size()) : path;
}

void Project::folderMoved (const QString& folder)
{
    const QString from = QFileInfo (file).absolutePath();
    if (QFileInfo (folder).suffix().compare ("fuzzy", Qt::CaseInsensitive) == 0)   // comme a l'ouverture : le nom du dossier
        name = cleanName (QFileInfo (folder).completeBaseName());
    const auto moved = [&] (QJsonObject o)
    {
        o = mapPaths (o, [&] (const QString& p) { return movedPath (p, from, folder); }).toObject();
        o["name"] = name;
        return o;
    };
    const QJsonObject now = moved (data);
    data = saved = moved (saved);                    // la reference « enregistre » suit : renommer n'est pas modifier
    savedText = text();
    data = now;
    file = QDir::cleanPath (folder) + "/project.json";
}

int Project::filesFrom (const QString& path, const QString& folder)
{
    // D'abord une recherche rapide : la plupart des projets n'ont aucun fichier d'un autre
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly) || ! f.readAll().contains ((QFileInfo (folder).fileName() + "/").toUtf8()))
        return 0;
    int n = 0;
    const QString start = QDir::cleanPath (folder) + "/";
    mapPaths (readObject (path), [&] (const QString& p) { n += QDir::cleanPath (p).startsWith (start, Qt::CaseInsensitive); return p; });
    return n;
}

bool Project::repoint (const QString& path, const QString& folder, const QString& to, QString& error)
{
    const QJsonObject now = mapPaths (readObject (path), [&] (const QString& p) { return movedPath (p, folder, to); }).toObject();
    QSaveFile out (path);
    if (now.isEmpty() || ! out.open (QIODevice::WriteOnly) || out.write (QJsonDocument (now).toJson (QJsonDocument::Indented)) < 0 || ! out.commit())
    {
        error = QCoreApplication::translate ("Project", "Cannot write %1").arg (path);
        return false;
    }
    return true;
}

bool Project::save (const QString& projectsDir, QString& error)
{
    return saveIn (folderFor (projectsDir, name), error);
}

bool Project::saveIn (const QString& folder, QString& error)
{
    if (! QDir().mkpath (folder))
    {
        error = QCoreApplication::translate ("Project", "Cannot create folder %1").arg (folder);
        return false;
    }
    const QString path = folder + "/project.json";
    if (QFile::exists (path))                           // l'ancienne version devient project.bak.json
    {
        QFile::remove (folder + "/project.bak.json");
        QFile::copy (path, folder + "/project.bak.json");
    }
    // 08/12 : les fichiers ranges dans le dossier du projet sont ecrits en chemin relatif
    const QByteArray disk = QJsonDocument (mapPaths (data, [&] (const QString& p) { return relativePath (p, folder); }).toObject())
                                .toJson (QJsonDocument::Indented);
    QSaveFile out (path);                               // ecriture complete ou rien
    if (! out.open (QIODevice::WriteOnly) || out.write (disk) < 0 || ! out.commit())
    {
        error = QCoreApplication::translate ("Project", "Cannot write %1").arg (path);
        return false;
    }
    file = path;
    markSaved();
    return true;
}

QJsonObject Project::pcChordsToJson (const session::State::ChordChoice& c)
{
    return c.mode < 0 ? QJsonObject() : QJsonObject { { "mode", c.mode }, { "harmony", c.harmony }, { "set", c.set }, { "custom", c.custom }, { "user", c.user } };
}

session::State::ChordChoice Project::pcChordsFromJson (const QJsonObject& o)
{
    const session::State::ChordChoice d;
    return { std::clamp (o["mode"].toInt (-1), -1, 4), std::max (0, o["harmony"].toInt (d.harmony)), std::max (0, o["set"].toInt()),
             std::max (0, o["custom"].toInt()), std::max (0, o["user"].toInt()) };
}

QJsonObject Project::padsToJson (const session::State::GroupPads& p)
{
    QJsonObject o { { "mode", p.mode == 2 ? "CHORDS" : p.mode == 1 ? "KEYBOARD" : "PAD" } };
    if (p.lastChord > 0)
        for (const auto& [k, v] : { std::pair { "chords", p.chordMode }, { "last", p.lastChord }, { "harmony", p.harmony },
                                    { "set", p.chordSet }, { "custom", p.customChord }, { "user", p.userBank } })
            o[k] = v;
    return o;
}

session::State::GroupPads Project::padsFromJson (const QJsonObject& o)
{
    session::State::GroupPads p;
    const QString mode = o["mode"].toString();
    p.mode = mode == "CHORDS" ? 2 : mode == "KEYBOARD" ? 1 : 0;
    p.chordMode = std::clamp (o["chords"].toInt (0), 0, 4);
    p.lastChord = std::clamp (o["last"].toInt (0), 0, 4);
    p.harmony = std::max (0, o["harmony"].toInt (0));    // les autres bornes : a l'utilisation (applyGroupPads)
    p.chordSet = std::max (0, o["set"].toInt (0));
    p.customChord = std::max (0, o["custom"].toInt (0));
    p.userBank = std::max (0, o["user"].toInt (0));
    return p;
}

QStringList Project::roleNamesFromJson (const QJsonValue& v)
{
    const QJsonArray a = v.toArray();
    QStringList out;
    bool any = false;
    for (int i = 0; i < 16; ++i)
    {
        out << a.at (i).toString().simplified().left (16).trimmed();
        any = any || ! out.last().isEmpty();
    }
    return any ? out : QStringList();
}

QString Project::cleanName (const QString& raw)
{
    QString out;
    for (const QChar c : raw.trimmed().toUpper().normalized (QString::NormalizationForm_D))
    {
        if (c.category() == QChar::Mark_NonSpacing)     // NOM1 : « É » donne E (avant : _)
            continue;
        if (out.size() >= kNameLength)
            break;
        out += (c.isLetterOrNumber() && c.unicode() < 128) || c == '-' || c == '_' ? c : QChar ('_');
    }
    return out.isEmpty() ? QString ("UNTITLED") : out;
}

QString Project::folderFor (const QString& projectsDir, const QString& name)
{
    return QDir (projectsDir).filePath (cleanName (name) + ".fuzzy");
}

QString Project::defaultDir()
{
    // RC1 (choix j2) : avant, les projets du prototype (dans le depot)
    return QStandardPaths::writableLocation (QStandardPaths::DocumentsLocation) + "/Fuzzy Projects";
}

QString Project::repoDir()
{
    // prototypes/maschine-hid/projects, en remontant depuis l'appli ; retenu pour l'appli deplacee hors du depot
    QSettings settings;
    QDir dir (QCoreApplication::applicationDirPath());
    for (int i = 0; i < 10; ++i)
    {
        if (dir.exists ("prototypes/maschine-hid/projects"))
        {
            const QString found = QDir::cleanPath (dir.filePath ("prototypes/maschine-hid/projects"));
            settings.setValue ("general/repoProjectsDir", found);
            return found;
        }
        if (! dir.cdUp())
            break;
    }
    const QString kept = settings.value ("general/repoProjectsDir").toString();
    return ! kept.isEmpty() && QDir (kept).exists() ? kept : QString();
}

QJsonArray Project::cellToJson (int row, int track, const seq::Cell& c) { return ::cellToJson (row, track, c); }
bool Project::cellFromJson (const QJsonArray& a, int& row, int& track, seq::Cell& c) { return ::cellFromJson (a, row, track, c); }
