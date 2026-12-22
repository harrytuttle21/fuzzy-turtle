// Fuzzy John DAW Pulses — fenetre principale : reglages sur la Maschine (A5a, 22/12), comme la page SETTINGS
// validee pour le pilote en novembre. SETTINGS ouvre (2e appui ou 8 BACK : ferme) ; Shift + SETTINGS : la fenetre
// Settings de l'ordinateur. Boutons 1-4 : onglets AUDIO, MIDI, HARDWARE, COLOR (MIDI et COLOR : A5b).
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
}

bool MainWindow::settingsTabReady (int page)
{
    return page == SetAudio || page == SetHardware;   // A5a ; MIDI et COLOR : A5b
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
    if (knob < 0 || knob > 7)
        return {};
    return setPage == SetAudio ? audio[knob] : setPage == SetHardware ? hardware[knob] : "";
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
    if (setPage == SetAudio)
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

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintSettingsLights (fc::Mk3Lights& l) const
{
    l.setButton ("settings", fc::Shade::Bright);
    for (int k = 0; k < 4; ++k)
        l.setButton (QString ("screen_%1").arg (k + 1).toStdString().c_str(), setAsk || ! settingsTabReady (k) ? fc::Shade::Off
                                                                  : k == setPage ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_5", fc::Shade::Off);
    l.setButton ("screen_6", fc::Shade::Off);
    l.setButton ("screen_7", setAsk || (setPage == SetAudio && setAudioWait.on) ? fc::Shade::Bright : fc::Shade::Off);
    l.setButton ("screen_8", setAsk ? fc::Shade::Bright : fc::Shade::Dim);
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
        const QStringList keys = setAsk ? QStringList { "", "", "YES", "NO" }
                                        : QStringList { "", "", setPage == SetAudio && setAudioWait.on ? "APPLY" : "", "BACK" };
        bar (c, kTabs[setPage], "", keys, setAsk ? 0 : (setPage == SetAudio && setAudioWait.on ? 4 : 0), acc);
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
                c.text (16, y, shortText (plain (list[i]), 52).toStdString(), i == cur ? fc::kBlack : fc::kWhite);
            }
            if (list.isEmpty())
                c.text (16, 60, "(nothing: is the audio engine running?)", kGrey);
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
        int cur = -1;
        const QStringList list = settingsChoices (knob, &cur);
        const QString value = cur >= 0 && cur < (int) list.size() ? list[cur] : QString ("-");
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
        centered (c, k * 120, 120, 250, label, ink);
    }
}
