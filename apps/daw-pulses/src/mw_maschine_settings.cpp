// Fuzzy John DAW Pulses — fenetre principale : reglages sur la Maschine (A5a, 22/12), comme la page SETTINGS
// validee pour le pilote en novembre. SETTINGS ouvre (2e appui ou 8 BACK : ferme) ; Shift + SETTINGS : la fenetre
// Settings de l'ordinateur. Boutons 1-4 : onglets AUDIO, MIDI, HARDWARE, COLOR (A5b : MIDI et COLOR).
// A5b (22/12) : MIDI page 1 (ports, notes, canal, horloge...) ; < > : page 2, les groupes joues par un instrument
// MIDI externe (encodeurs = groupes A-H, Shift : A2-H2 ; 5 +APP, 6 DRUMS) ; MIDI CHANNEL ouvre la page MIDI.
// COLOR : encodeurs = couleur des groupes A-H (< > : A2-H2) parmi Default et les 16 couleurs de la Maschine ;
// 7 RESET (le groupe touche ; Shift : tous).
// Encodeurs 1-8 : la valeur au-dessus de chacun ; 4D : le dernier reglage touche. Les pads jouent toujours.
// AUDIO : Output, Input, Sample rate, Buffer en attente jusqu'a 7 APPLY (le son s'arrete un instant) ; en fermant
// avec un changement en attente : « Apply? » 7 YES / 8 NO. Le reste s'applique tout de suite. Licence : GPLv3.
#include "maschine_draw.h"

#include "settings_dialog.h"

#include <QSettings>

using namespace maschinedraw;

namespace
{
QString shortText (const QString& t, int n) { return t.size() <= n ? t : t.left (n - 2) + ".."; }

QString plain (const QString& text)                  // la police des ecrans : ASCII seulement
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += '?';
    return out;
}

const QList<QPair<QString, double>>& curves()
{
    static const QList<QPair<QString, double>> c { { "Very soft", 0.35 }, { "Soft", 0.5 }, { "Linear", 1.0 }, { "Hard", 1.6 } };
    return c;
}

int curveIndex (double v)
{
    int best = 1;
    for (int i = 0; i < curves().size(); ++i)
        if (std::abs (curves()[i].second - v) < std::abs (curves()[best].second - v))
            best = i;
    return best;
}

const char* const kTabs[4] { "AUDIO", "MIDI", "HARDWARE", "COLOR" };

// Les 16 couleurs de la Maschine (teintes calibrees du pilote, comme session::niHueOf)
struct NiColor { const char* name; int angle; };
const NiColor kNiColors[16] { { "Red", 351 }, { "Orange", 3 }, { "Light orange", 23 }, { "Warm yellow", 33 }, { "Yellow", 42 },
                              { "Lime", 49 }, { "Green", 170 }, { "Mint", 154 }, { "Cyan", 193 }, { "Turquoise", 222 },
                              { "Blue", 240 }, { "Plum", 250 }, { "Violet", 256 }, { "Purple", 302 }, { "Magenta", 330 },
                              { "Fuchsia", 346 } };
QColor niColor (int i) { return QColor::fromHsv (kNiColors[std::clamp (i, 0, 15)].angle % 360, 220, 235); }

QStringList onOff() { return { "Off", "On" }; }
}

QColor MainWindow::settingsNiColor (int i) { return niColor (i); }

bool MainWindow::settingsTabReady (int page)
{
    return page >= SetAudio && page <= SetColor;     // A5b : les 4 onglets
}

// ------------------------------------------------------------------------------ MIDI, COLOR : aides

QStringList MainWindow::settingsMidiPorts (bool out) const
{
    // Les ports vus par le moteur, plus ceux choisis mais debranches (gardes, comme Settings > MIDI)
    QStringList items = out ? engine->midiState().outputs : engine->midiState().inputs;
    for (const QString& w : QSettings().value (out ? "midi/out" : "midi/in").toString().split ('\n', Qt::SkipEmptyParts))
        if (! items.contains (w))
            items << w;
    return items;
}

void MainWindow::settingsTogglePort (bool out)
{
    const QStringList items = settingsMidiPorts (out);
    const int at = out ? setMidiOutSel : setMidiInSel;
    if (at < 0 || at >= (int) items.size())
        return;
    const QString key = out ? "midi/out" : "midi/in";
    QStringList want = QSettings().value (key).toString().split ('\n', Qt::SkipEmptyParts);
    const QString port = items[at];
    const bool on = ! want.contains (port);
    on ? want.append (port) : (void) want.removeAll (port);
    QSettings().setValue (key, want.join ('\n'));
    sendMidiSetup();
    toast (QString ("MIDI %1 %2: %3").arg (out ? "OUT" : "IN", on ? "ON" : "OFF", plain (port).left (24)));
    refreshMaschine();
}

int MainWindow::settingsGroupOf (int knob) const
{
    // Encodeur (0-7) -> groupe : MIDI page 2 (Shift : A2-H2), COLOR (< > : A2-H2)
    if (setPage == SetMidi)
        return knob + (maschineShift ? 8 : 0);
    return knob + setColorBank * 8;
}

void MainWindow::settingsColorsChanged()
{
    // Comme Settings > Colors : retenu, et toute l'appli et la Maschine suivent
    QSettings s;
    for (int g = 0; g < kGroups; ++g)
    {
        const QColor c = customGroupColors()[(size_t) g];
        c.isValid() ? s.setValue (QString ("colors/group%1").arg (g), c.name()) : s.remove (QString ("colors/group%1").arg (g));
    }
    refreshAll();
    refreshMuteSolo();
    for (auto* w : findChildren<QWidget*>())
        w->update();
}

// ------------------------------------------------------------------------------ ouvrir, fermer

void MainWindow::settingsPressed()
{
    if (maschineShift)                               // la fenetre de l'ordinateur, a la page de l'onglet
    {
        const int page = maschineMode == ModeSettings ? (setPage == SetAudio ? 0 : setPage == SetMidi ? 1 : setPage == SetColor ? 2 : 4) : 4;
        toast ("SETTINGS: SEE THE COMPUTER");
        QTimer::singleShot (0, this, [this, page] { openSettings (page); });
        return;
    }
    if (maschineMode == ModeSettings)
    {
        settingsClose();
        return;
    }
    setBack = maschineMode;
    setAudioWait = {};
    setAsk = false;
    knobAcc.fill (0);
    setMaschineMode (ModeSettings);
    toast (QString ("SETTINGS ") + kTabs[setPage]);
}

void MainWindow::midiChannelPressed()
{
    if (maschineMode == ModeSettings && setPage == SetMidi)
    {
        settingsClose();
        return;
    }
    setPage = SetMidi;
    setLast = 0;
    knobAcc.fill (0);
    if (maschineMode == ModeSettings)
    {
        toast ("SETTINGS MIDI");
        refreshMaschine();
        return;
    }
    settingsPressed();                               // ouvre, sur la page MIDI
}

void MainWindow::settingsClose (bool force)
{
    if (setAudioWait.on && ! force)                  // un changement de carte son attend : on demande
    {
        setAsk = true;
        refreshMaschine();
        return;
    }
    setAsk = false;
    setAudioWait = {};
    const int back = setBack == ModeSettings ? ModeNone : setBack;
    setBack = ModeNone;
    setMaschineMode (back, true);
}

// ------------------------------------------------------------------------------ AUDIO

QString MainWindow::settingsOutput() const
{
    return setAudioWait.on ? setAudioWait.output : engine->state().device;
}

QString MainWindow::settingsInput() const
{
    return setAudioWait.on ? setAudioWait.input : QSettings().value ("input").toString();
}

int MainWindow::settingsRate() const
{
    return setAudioWait.on ? setAudioWait.rate : (int) engine->state().rate;
}

int MainWindow::settingsBuffer() const
{
    return setAudioWait.on ? setAudioWait.buffer : engine->state().buffer;
}

void MainWindow::settingsApplyAudio()
{
    if (! setAudioWait.on)
        return;
    const AudioWait w = setAudioWait;
    setAudioWait = {};
    engine->setAudio (w.output, w.input, w.rate, w.buffer);   // comme Settings > Audio
    QSettings s;
    s.setValue ("output", w.output);
    s.setValue ("input", w.input);
    toast ("AUDIO APPLIED");
}

// ------------------------------------------------------------------------------ reglages

QStringList MainWindow::settingsChoices (int knob, int* current) const
{
    // Les choix de l'encodeur (0-7) de la page ouverte ; current : celui en place (-1 : aucun)
    QStringList out;
    int cur = -1;
    const AudioState& a = engine->state();
    if (setPage == SetAudio)
        switch (knob)
        {
            case 0: out = a.outputs; cur = (int) out.indexOf (settingsOutput()); break;
            case 1: out << "(none)" << a.inputs; cur = settingsInput().isEmpty() ? 0 : (int) out.indexOf (settingsInput()); break;
            case 2: for (int r : a.rates) out << QString ("%1 Hz").arg (r); cur = (int) a.rates.indexOf (settingsRate()); break;
            case 3:
                for (int b : a.buffers)
                    out << QString ("%1 (%2 ms)").arg (b).arg (settingsRate() > 0 ? b * 1000.0 / settingsRate() : 0, 0, 'f', 1);
                cur = (int) a.buffers.indexOf (settingsBuffer());
                break;
            case 4: out << "Ring out" << "Cut"; cur = fxTailsRingOut() ? 0 : 1; break;
            case 5: out << "Stop" << "Keep playing"; cur = keepLoopsOnOpen() ? 1 : 0; break;
            case 6:
            {
                out << "Reset" << "Keep" << "Save with project";
                const QString r = muteSoloRule();
                cur = r == "keep" ? 1 : r == "save" ? 2 : 0;
                break;
            }
            default: break;
        }
    else if (setPage == SetMidi && setMidiPage == 0)
    {
        QSettings st;
        switch (knob)
        {
            case 0: case 1:                          // entrees, sorties (31/12 : plusieurs aussi)
            {
                const QStringList want = st.value (knob == 1 ? "midi/out" : "midi/in").toString().split ('\n', Qt::SkipEmptyParts);
                const QStringList there = knob == 1 ? engine->midiState().outputs : engine->midiState().inputs;
                for (const QString& port : settingsMidiPorts (knob == 1))
                    out << QString (want.contains (port) ? "[x] " : "[ ] ") + port
                               + (there.contains (port) ? QString() : QString (" (not connected)"));
                cur = std::clamp (knob == 1 ? setMidiOutSel : setMidiInSel, -1, (int) out.size() - 1);
                break;
            }
            case 2: out << "Play the pads" << "Selected sound" << "Drums (GM)"; cur = midiDrumKeys ? 2 : midiPadsMode ? 0 : 1; break;
            case 3: out << "All channels"; for (int c = 1; c <= 16; ++c) out << QString ("Channel %1").arg (c); cur = midiChannel; break;
            case 4: out << "Off" << "Send" << "Receive"; cur = st.value ("midi/clock", 0).toInt(); break;
            case 5: out = onOff(); cur = st.value ("midi/startStop", true).toBool() ? 1 : 0; break;
            case 6: out = onOff(); cur = st.value ("midi/thru", false).toBool() ? 1 : 0; break;
            case 7: out = onOff(); cur = st.value ("midi/noEcho", false).toBool() ? 1 : 0; break;
            default: break;
        }
    }
    else if (setPage == SetMidi)                     // page 2 : les groupes joues par un instrument MIDI externe
    {
        out << "App sounds";
        for (int c = 1; c <= 16; ++c)
            out << QString ("MIDI ch %1").arg (c);
        cur = engine->midiOutChannel (settingsGroupOf (knob));
    }
    else if (setPage == SetColor)
    {
        out << "Default";
        for (const auto& c : kNiColors)
            out << c.name;
        const QColor c = customGroupColors()[(size_t) settingsGroupOf (knob)];
        cur = c.isValid() ? session::niHueOf (c) + 1 : 0;
        if (cur > 16)                                // gris ou blanc choisi sur l'ordinateur : pas dans la liste
            cur = -1;
    }
    else if (setPage == SetHardware)
    {
        const MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
        switch (knob)
        {
            case 0: for (const auto& c : curves()) out << c.first; cur = curveIndex (h.curve); break;
            case 1: out << QString::number (h.minVelocity); cur = 0; break;    // nombre : pas de liste
            case 2: out << "Low" << "Normal" << "High" << "Maximum"; cur = h.brightness; break;
            case 3: out << "Auto" << "Manual"; cur = QSettings().value ("controller/autoConnect", true).toBool() ? 0 : 1; break;
            case 4: case 5: out << "Slow" << "Normal" << "Fast"; cur = const_cast<MainWindow*> (this)->encoderSpeed (knob - 4); break;
            case 6: out << "Yes" << "No"; cur = viewFollowsMaschine() ? 0 : 1; break;
            case 7: out << "Maschine" << "App" << "Maschine and app"; cur = notesShowOn(); break;
            default: break;
        }
    }
    if (current)
        *current = cur;
    return out;
}

QString MainWindow::settingsLabel (int knob) const
{
    static const char* audio[8] { "Output", "Input", "Sample rate", "Buffer", "FX tails", "Loops (open)", "Mute/Solo", "" };
    static const char* hardware[8] { "Pad sensit.", "Min velocity", "Lights", "Connect", "Enc. sound", "Enc. PARAMS", "View follows", "Notes on" };
    static const char* midi[8] { "Inputs", "Output", "Notes", "Listen to", "Clock", "Start/Stop", "Thru", "No echo" };
    if (knob < 0 || knob > 7)
        return {};
    if (setPage == SetColor || (setPage == SetMidi && setMidiPage == 1))
        return groupName (settingsGroupOf (knob));
    return setPage == SetAudio ? audio[knob] : setPage == SetHardware ? hardware[knob] : midi[knob];
}

QString MainWindow::settingsHint (int knob) const
{
    if (setPage == SetAudio)
        switch (knob)
        {
            case 0: case 1: case 2: case 3: return "Waits for 7 APPLY: the sound stops a moment";
            case 4: return "Effect switched off: its tail rings out, or stops at once";
            case 5: return "When a project opens: SP loops stop, or go on";
            case 6: return "Mute / Solo when you open or create a project";
            default: return {};
        }
    if (setPage == SetMidi && setMidiPage == 0)
        switch (knob)
        {
            case 0: return "Turn: choose a port. 4D click: on / off";
            case 1: return "Turn: choose a port. 4D click: on / off";
            case 2: return "MIDI notes play the pads, or the selected sound";
            case 3: return "Channel of the notes received";
            case 4: return "Send: this app leads. Receive: follow";
            case 5: return "Start / Stop sent or followed with the clock";
            case 6: return "Input copied to the output";
            case 7: return "Notes not sent back to the port they come from";
            default: return {};
        }
    if (setPage == SetMidi)
    {
        const int g = settingsGroupOf (knob);        // 31/12 : reglage general, ou de ce projet seulement
        return groupName (g) + (state.groupMidi[(size_t) g].channel >= 0 ? ": this project only. 7 PROJECT: like the others"
                                                                         : ": all projects. 7 PROJECT: only this one");
    }
    if (setPage == SetColor)
        return "Color of the group (the 16 Maschine colors)";
    if (setPage == SetHardware)
        switch (knob)
        {
            case 0: return "How hard to hit the pads for loud notes";
            case 1: return "Even a very soft hit plays at least this loud";
            case 2: return "One-color buttons and the buttons above the screens";
            case 3: return "Auto: used as soon as it is plugged in";
            case 4: return "Volume, Pan, Pitch, Cutoff, keys and chords";
            case 5: return "Plugin parameters on the PARAMS page";
            case 6: return "The computer view follows the Maschine modes";
            case 7: return "Where NOTES shows the project sheet";
            default: return {};
        }
    return {};
}

void MainWindow::settingsStep (int knob, int steps)
{
    if (! steps || ! settingsTabReady (setPage))
        return;
    int cur = -1;
    const QStringList list = settingsChoices (knob, &cur);
    if (list.isEmpty())
        return;
    setLast = knob;
    const int to = std::clamp (std::max (0, cur) + steps, 0, (int) list.size() - 1);
    if (setPage == SetMidi && setMidiPage == 0)
    {
        QSettings st;
        bool send = true;
        switch (knob)
        {
            case 0: setMidiInSel = to; send = false; break;   // le curseur ; le clic du 4D branche / debranche
            case 1: setMidiOutSel = to; send = false; break;
            case 2:
                midiPadsMode = to != 1;
                midiDrumKeys = to == 2;              // Drums 3 : notes de batterie -> roles
                st.setValue ("midi/notes", midiDrumKeys ? "drums" : midiPadsMode ? "pads" : "keys");
                send = false;
                break;
            case 3: midiChannel = to; st.setValue ("midi/channel", to); send = false; break;
            case 4: st.setValue ("midi/clock", to); break;
            case 5: st.setValue ("midi/startStop", to == 1); break;
            case 6: st.setValue ("midi/thru", to == 1); break;
            case 7: st.setValue ("midi/noEcho", to == 1); break;
            default: send = false; break;
        }
        if (send)
            sendMidiSetup();
    }
    else if (setPage == SetMidi)
    {
        const int g = settingsGroupOf (knob);
        setMidiGroup = g;
        session::State::GroupMidi m = shownMidi (g);
        m.channel = to;
        changeMidi (g, m);                           // sons du groupe jouables (ou plus) ; pads a jour
    }
    else if (setPage == SetColor)
    {
        const int g = settingsGroupOf (knob);
        setColorGroup = g;
        customGroupColors()[(size_t) g] = to == 0 ? QColor() : niColor (to - 1);
        settingsColorsChanged();
    }
    else if (setPage == SetAudio)
    {
        const AudioState& a = engine->state();
        if (knob <= 3)                               // en attente de 7 APPLY
        {
            if (to == cur)
                return;
            if (! setAudioWait.on)
                setAudioWait = { true, a.device, QSettings().value ("input").toString(), (int) a.rate, a.buffer };
            if (knob == 0) setAudioWait.output = list[to];
            else if (knob == 1) setAudioWait.input = to == 0 ? QString() : list[to];
            else if (knob == 2) setAudioWait.rate = a.rates.value (to);
            else setAudioWait.buffer = a.buffers.value (to);
            if (setAudioWait.output == a.device && setAudioWait.input == QSettings().value ("input").toString()
                && setAudioWait.rate == (int) a.rate && setAudioWait.buffer == a.buffer)
                setAudioWait = {};                   // revenu a l'etat en place : plus rien n'attend
        }
        else if (knob == 4)
        {
            QSettings().setValue ("audio/fxTails", to == 0);
            engine->setFxTails (to == 0);
        }
        else if (knob == 5)
            QSettings().setValue ("audio/keepLoops", to == 1);
        else if (knob == 6)
            QSettings().setValue ("project/muteSolo", QStringList { "reset", "keep", "save" }[to]);
    }
    else if (setPage == SetHardware)
    {
        MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
        bool hw = true;
        if (knob == 0) h.curve = curves()[to].second;
        else if (knob == 2) h.brightness = to;
        else
        {
            hw = false;
            if (knob == 3)
            {
                QSettings().setValue ("controller/autoConnect", to == 0);
                if (maschine && opts.maschine)
                    maschine->setAutoConnect (to == 0);
            }
            else if (knob == 4 || knob == 5)
                setEncoderSpeed (knob - 4, to);
            else if (knob == 6)
                setViewFollowsMaschine (to == 0);
            else if (knob == 7)
                QSettings().setValue ("notes/showOn", to);
        }
        if (hw)
        {
            if (maschine)
                maschine->setHardware (h);
            else
                MaschineLink::saveHardware (h);
        }
    }
    refreshMaschine();
}

bool MainWindow::settingsKnob (int knob, int delta)
{
    if (maschineMode != ModeSettings || knob < 0 || knob > 7)
        return false;
    if (setPage == SetHardware && knob == 1)         // Minimum velocity : un nombre (1-127), 8 crans par pas
    {
        const int steps = knobUnits (knob, delta, 8);
        if (! steps)
            return true;
        MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
        h.minVelocity = std::clamp (h.minVelocity + steps, 1, 127);
        if (maschine)
            maschine->setHardware (h);
        else
            MaschineLink::saveHardware (h);
        setLast = knob;
        refreshMaschine();
        return true;
    }
    settingsStep (knob, knobUnits (knob, delta, keyStepCounts()));
    return true;
}

void MainWindow::settingsTurn (int d)
{
    // 4D : le dernier reglage touche, un choix par cran
    if (setPage == SetHardware && setLast == 1)
    {
        MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
        h.minVelocity = std::clamp (h.minVelocity + d, 1, 127);
        if (maschine)
            maschine->setHardware (h);
        else
            MaschineLink::saveHardware (h);
        refreshMaschine();
        return;
    }
    settingsStep (setLast, d);
}

bool MainWindow::settingsModeButton (const QString& name)
{
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (name == "nav_click" && ! setAsk && setPage == SetMidi && setMidiPage == 0 && setLast <= 1)
    {
        settingsTogglePort (setLast == 1);           // A5b : le port sous le curseur branche / debranche
        return true;
    }
    if ((name == "nav_prev" || name == "nav_next" || name == "nav_left" || name == "nav_right") && ! setAsk)
    {
        const int to = name == "nav_next" || name == "nav_right" ? 1 : 0;
        if (setPage == SetMidi && to != setMidiPage)  // A5b : page 2 = les groupes
        {
            setMidiPage = to;
            setMidiGroup = state.group;              // 31/12 : le groupe choisi d'abord (boutons A-H : un autre)
            setLast = to ? state.group % 8 : 0;
            knobAcc.fill (0);
            toast (to ? "MIDI GROUPS" : "MIDI PORTS");
        }
        else if (setPage == SetColor && to != setColorBank)
        {
            setColorBank = to;
            knobAcc.fill (0);
            toast (to ? "COLORS A2-H2" : "COLORS A-H");
        }
        refreshMaschine();
        return true;
    }
    if (! setAsk && setPage == SetMidi && setMidiPage == 1 && name == "screen_7")   // 31/12 : ce groupe, dans ce projet seulement
    {
        const int g = setMidiGroup;
        const bool own = state.groupMidi[(size_t) g].channel < 0;
        setGroupMidi ({ g }, own ? shownMidi (g) : session::State::GroupMidi {});
        return true;
    }
    if (! setAsk && setPage == SetMidi && setMidiPage == 1 && (name == "screen_5" || name == "screen_6")
        && engine->midiOutChannel (setMidiGroup) > 0)
    {
        const int g = setMidiGroup;
        session::State::GroupMidi m = shownMidi (g);
        if (name == "screen_5")
        {
            m.plusApp = ! m.plusApp;
            changeMidi (g, m);
            toast (QString ("%1 +APP %2").arg (groupName (g), engine->midiPlusAppOn (g) ? "ON" : "OFF"));
        }
        else
        {
            m.drums = ! m.drums;
            changeMidi (g, m);
            toast (QString ("%1 DRUMS %2").arg (groupName (g), engine->midiDrumsOn (g) ? "ON" : "OFF"));
        }
        refreshMaschine();
        return true;
    }
    if (! setAsk && setPage == SetColor && name == "screen_7")   // RESET : le groupe touche ; Shift : tous
    {
        if (maschineShift)
            customGroupColors().fill (QColor());
        else
            customGroupColors()[(size_t) setColorGroup] = QColor();
        settingsColorsChanged();
        toast (maschineShift ? QString ("ALL COLORS RESET") : groupName (setColorGroup) + " COLOR RESET");
        refreshMaschine();
        return true;
    }
    if (setAsk)                                      // « Apply? » : 7 YES, 8 NO ; le reste attend la reponse
    {
        if (name == "screen_7" || name == "screen_8")
        {
            if (name == "screen_7")
                settingsApplyAudio();
            settingsClose (true);
        }
        return true;
    }
    if (name == "screen_1" || name == "screen_2" || name == "screen_3" || name == "screen_4")
    {
        const int page = name.right (1).toInt() - 1;
        if (settingsTabReady (page) && page != setPage)
        {
            setPage = page;
            setLast = 0;
            knobAcc.fill (0);
            toast (QString ("SETTINGS ") + kTabs[page]);
        }
    }
    else if (name == "screen_7" && setPage == SetAudio && setAudioWait.on)
        settingsApplyAudio();
    else if (name == "screen_8")
    {
        settingsClose();
        return true;
    }
    refreshMaschine();
    return true;
}

QString MainWindow::settingsValue (int knob) const
{
    int cur = -1;
    const QStringList list = settingsChoices (knob, &cur);
    if (setPage == SetMidi && setMidiPage == 0 && knob <= 1)   // les entrees, les sorties branchees
    {
        const int n = (int) QSettings().value (knob == 1 ? "midi/out" : "midi/in").toString().split ('\n', Qt::SkipEmptyParts).size();
        return n == 0 ? QString ("none") : QString ("%1 on").arg (n);
    }
    if (setPage == SetMidi && setMidiPage == 1)      // « ch 3 +A D »
    {
        const int g = settingsGroupOf (knob), ch = engine->midiOutChannel (g);
        const QString own = state.groupMidi[(size_t) g].channel >= 0 ? "*" : "";   // 31/12 : * = ce projet seulement
        if (ch <= 0)
            return "App" + own;
        return QString ("ch %1").arg (ch) + own + (engine->midiPlusAppOn (g) ? " +A" : "") + (engine->midiDrumsOn (g) ? " D" : "");
    }
    if (setPage == SetColor && cur < 0)
        return "Custom";                             // couleur libre choisie sur l'ordinateur
    return cur >= 0 && cur < (int) list.size() ? list[cur] : QString ("-");
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintSettingsLights (fc::Mk3Lights& l) const
{
    l.setButton ("settings", fc::Shade::Bright);
    for (int k = 0; k < 4; ++k)
        l.setButton (QString ("screen_%1").arg (k + 1).toStdString().c_str(), setAsk || ! settingsTabReady (k) ? fc::Shade::Off
                                                                  : k == setPage ? fc::Shade::Bright : fc::Shade::Dim);
    const bool groups = ! setAsk && setPage == SetMidi && setMidiPage == 1 && engine->midiOutChannel (setMidiGroup) > 0;
    l.setButton ("screen_5", ! groups ? fc::Shade::Off : engine->midiPlusAppOn (setMidiGroup) ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_6", ! groups ? fc::Shade::Off : engine->midiDrumsOn (setMidiGroup) ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_7", setAsk || (setPage == SetAudio && setAudioWait.on) ? fc::Shade::Bright
                             : ! setAsk && setPage == SetMidi && setMidiPage == 1 ? (state.groupMidi[(size_t) setMidiGroup].channel >= 0 ? fc::Shade::Bright : fc::Shade::Dim)
                             : setPage == SetColor ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_8", setAsk ? fc::Shade::Bright : fc::Shade::Dim);
    const bool pages = ! setAsk && (setPage == SetMidi || setPage == SetColor);
    const int at = setPage == SetMidi ? setMidiPage : setColorBank;
    l.setButton ("nav_prev", pages && at > 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", pages && at < 1 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("midi_channel", setPage == SetMidi ? fc::Shade::Bright : fc::Shade::Dim);   // A5b : il ouvre la page MIDI
}

void MainWindow::paintSettingsHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    const fc::Rgb ink = rgb (acc);
    if (half == 0)
    {
        QStringList tabs;
        int active = 0;
        for (int k = 0; k < 4; ++k)
        {
            tabs << (setAsk || ! settingsTabReady (k) ? QString() : QString (kTabs[k]));
            if (k == setPage && ! setAsk)
                active |= 1 << k;
        }
        bar (c, "SETTINGS", "", tabs, active, acc);
    }
    else
    {
        QStringList keys { "", "", "", "BACK" };
        int active = 0;
        if (setAsk)
            keys = { "", "", "YES", "NO" };
        else if (setPage == SetAudio && setAudioWait.on)
        {
            keys[2] = "APPLY";
            active = 4;
        }
        else if (setPage == SetMidi && setMidiPage == 1)
        {
            if (engine->midiOutChannel (setMidiGroup) > 0)
            {
                keys[0] = "+APP";
                keys[1] = "DRUMS";
                active = (engine->midiPlusAppOn (setMidiGroup) ? 1 : 0) | (engine->midiDrumsOn (setMidiGroup) ? 2 : 0);
            }
            keys[2] = "PROJECT";                     // 31/12
            active |= state.groupMidi[(size_t) setMidiGroup].channel >= 0 ? 4 : 0;
        }
        else if (setPage == SetColor)
            keys[2] = maschineShift ? "RESET ALL" : "RESET";
        QString title = kTabs[setPage];
        if (setPage == SetMidi)
            title += setMidiPage == 0 ? " PORTS" : maschineShift ? " A2-H2" : " GROUPS";
        else if (setPage == SetColor)
            title += setColorBank == 0 ? " A-H" : " A2-H2";
        bar (c, title, "", keys, active, acc);
    }

    // Milieu : la liste du dernier reglage touche (sur l'ecran de son encodeur), sinon une information
    const bool listHere = setLast / 4 == half && ! setAsk;
    if (listHere)
    {
        int cur = -1;
        const QStringList list = settingsChoices (setLast, &cur);
        c.text (8, 32, settingsHint (setLast).left (58).toStdString(), kSoft);   // (le nom du reglage est en bas)
        if (setPage == SetHardware && setLast == 1)
        {
            MaschineLink::Hardware h = maschine ? maschine->hardware() : MaschineLink::loadHardware();
            c.text (16, 80, QString::number (h.minVelocity).toStdString(), fc::kWhite, 4);
        }
        else
        {
            const int rows = 6, first = std::clamp (cur - rows / 2, 0, std::max (0, (int) list.size() - rows));
            for (int k = 0; k < rows && first + k < (int) list.size(); ++k)
            {
                const int i = first + k, y = 54 + k * 26;
                if (i == cur)
                    c.fillRect (0, y - 4, 480, 24, setPage == SetAudio && setLast <= 3 && setAudioWait.on ? fc::Rgb { 235, 190, 110 } : ink);
                int tx = 16;
                if (setPage == SetColor)             // A5b : la couleur, devant son nom
                {
                    const QColor sw = i == 0 ? factoryGroupColor (settingsGroupOf (setLast)) : niColor (i - 1);
                    c.fillRect (10, y - 3, 34, 20, fc::kBlack);   // cadre : visible aussi sur la ligne surlignee
                    c.fillRect (12, y - 1, 30, 16, rgb (sw));
                    tx = 52;
                }
                c.text (tx, y, shortText (plain (list[i]), 48).toStdString(), i == cur ? fc::kBlack : fc::kWhite);
            }
            if (list.isEmpty())
                c.text (16, 60, setPage == SetMidi ? "(no MIDI port: is the audio engine running?)"
                                                   : "(nothing: is the audio engine running?)", kGrey);
        }
    }
    else if (setAsk && half == 1)
    {
        c.text (16, 60, "Apply the audio changes?", fc::kWhite, 2);
        c.text (16, 110, "7 YES: the sound stops a moment", kSoft);
        c.text (16, 134, "8 NO: nothing changes", kSoft);
    }
    else if (setPage == SetAudio)
    {
        const AudioState& a = engine->state();
        if (half == 0)
        {
            c.text (8, 32, "Now:", kSoft);
            c.text (16, 56, shortText (plain (a.device.isEmpty() ? QString ("(no audio)") : a.device), 52).toStdString(), fc::kWhite);
            if (a.valid())
                c.text (16, 80, QString ("%1 Hz  -  %2 samples  -  latency %3 ms").arg ((int) a.rate).arg (a.buffer)
                                    .arg (a.latencyMs, 0, 'f', 1).toStdString(), fc::kWhite);
        }
        else if (setAudioWait.on)
        {
            c.text (8, 32, "Waiting for 7 APPLY:", kAmber);
            int y = 56;
            auto line = [&] (const QString& what, const QString& was, const QString& now)
            {
                if (was != now && y < 190)
                {
                    c.text (16, y, shortText (plain (what + ": " + now), 52).toStdString(), fc::kWhite);
                    y += 24;
                }
            };
            line ("Output", a.device, setAudioWait.output);
            line ("Input", QSettings().value ("input").toString(), setAudioWait.input.isEmpty() ? QString ("(none)") : setAudioWait.input);
            line ("Sample rate", QString::number ((int) a.rate), QString::number (setAudioWait.rate));
            line ("Buffer", QString::number (a.buffer), QString::number (setAudioWait.buffer));
        }
        else
            c.text (8, 32, "Turn an encoder to change a setting", kSoft);
    }
    else if (setPage == SetMidi && half == 0)        // A5b : l'activite, comme Settings > MIDI
    {
        const MidiState& m = engine->midiState();
        c.text (8, 32, "Activity:", kSoft);
        c.text (16, 56, QString ("Received %1, sent %2").arg (m.inCount).arg (m.outCount).toStdString(), fc::kWhite);
        c.text (16, 80, (m.clockBpm > 0 ? QString ("Clock received: %1 BPM").arg (m.clockBpm, 0, 'f', 1)
                                        : QString ("No clock received")).toStdString(), fc::kWhite);
        c.text (8, 120, (setMidiPage == 0 ? QString ("> : the groups (external instrument)") : QString ("< : the ports")).toStdString(), kSoft);
    }
    else if (setPage == SetMidi)
        c.text (8, 32, (setMidiPage == 1 ? QString ("Turn: MIDI channel. Shift: A2-H2. * = this project only")
                                         : QString ("Applied at once. 8 BACK: close")).toStdString(), kSoft);
    else if (setPage == SetColor)
        c.text (8, 32, (half == 0 ? QString ("< > : groups A-H / A2-H2") : QString ("Turn: the color. 7 RESET: back to default")).toStdString(), kSoft);
    else
        c.text (8, 32, "Applied at once. 8 BACK: close", kSoft);

    // Bas : les 4 reglages de cet ecran, chacun au-dessus de son encodeur
    c.fillRect (0, 216, 480, 56, fc::Rgb { 30, 30, 38 });
    for (int k = 0; k < 4; ++k)
    {
        const int knob = half * 4 + k;
        const QString label = settingsLabel (knob);
        if (label.isEmpty())
            continue;
        const QString value = settingsValue (knob);
        bool waiting = false;                        // ce reglage-la attend 7 APPLY
        if (setPage == SetAudio && knob <= 3 && setAudioWait.on)
        {
            const AudioState& a = engine->state();
            waiting = knob == 0 ? setAudioWait.output != a.device
                    : knob == 1 ? setAudioWait.input != QSettings().value ("input").toString()
                    : knob == 2 ? setAudioWait.rate != (int) a.rate : setAudioWait.buffer != a.buffer;
        }
        if (setLast == knob && ! setAsk)
            c.fillRect (k * 120 + 2, 218, 116, 52, fc::Rgb { 52, 52, 64 });
        centered (c, k * 120, 120, 224, shortText (plain (value), 14) + (waiting ? "*" : ""), waiting ? kAmber : fc::kWhite);
        if (setPage == SetColor)                     // A5b : la couleur du groupe sous son nom
            c.fillRect (k * 120 + 40, 246, 40, 4, rgb (groupColor (settingsGroupOf (knob))));
        centered (c, k * 120, 120, 250, label, setPage == SetColor || (setPage == SetMidi && setMidiPage == 1)
                                                  ? rgb (groupColor (settingsGroupOf (knob))) : ink);
    }
}
