// Fuzzy John DAW Pulses — fenetre principale : mode PLUG-IN de la Maschine (RC6b), comme le pilote (plugin_button,
// plugin_knob de mk3_live.py) : ce qui joue sur les sons et comment.
// Boutons : 5 PLUGIN (plugins instruments), 6 KIT (kits), 8 SYNTH (sons de synthese) : 1er appui = la liste, 2e appui
// ou clic du 4D = LOAD ; 7 EDIT (V6z2 : page PARAMS ; Shift + 7 : fenetre du plugin) ou CANCEL (liste ouverte).
// Shift + PLUG-IN : la fenetre.
// Sons modifies (choix 1a) : la selection orange (SELECT + pad ici, ou Shift / Cmd + clic sur l'ordinateur), sinon le
// son choisi. Encodeurs (choix 2b) : 1-4 Volume, Pan, Pitch, Cutoff (comme ailleurs) ; 5 Mode (dans une liste :
// choisir), 6 Release, 7 Poly. Plusieurs sons : ils prennent tous la valeur du premier, modifiee. Licence : GPLv3.
#include "maschine_draw.h"

using namespace maschinedraw;

namespace
{
constexpr int kPlRows = 7;
const QStringList kSynths { "Kick", "Snare", "Closed HH", "Open HH", "Tone" };   // synthes du moteur (1-5)
const QStringList kModes { "ONE-SHOT", "GATE", "LOOP", "LOOP SP", "AUDIO", "AUDIO SP" };
constexpr std::array<int, 17> kReleases { 5, 10, 20, 30, 50, 75, 100, 150, 200, 300, 500, 750, 1000, 1500, 2000, 3000, 5000 };

QString plain (const QString& text)                  // les ecrans n'ont que l'alphabet simple
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += '?';
    return out;
}
QString shortText (const QString& text, int n) { return text.size() <= n ? text : text.left (n - 2) + ".."; }
QString panText (int v) { return v == 64 ? QString ("C") : v < 64 ? QString ("L%1").arg (64 - v) : QString ("R%1").arg (v - 64); }
QString pitchText (int v) { return v == 64 ? QString ("0") : QString ("%1%2").arg (v > 64 ? "+" : "").arg (v - 64); }
}

QList<int> MainWindow::pluginTargets() const
{
    const QList<int> sel = pads->selection();
    return sel.isEmpty() ? QList<int> { state.sound.load() } : sel;
}

void MainWindow::pluginPressed()
{
    if (maschineMode == ModePlugin)
    {
        setMaschineMode (ModeNone);
        return;
    }
    plList = PlNone;
    plAcc.fill (0);
    setMaschineMode (ModePlugin);
}

void MainWindow::pluginSelectPad (int pad)
{
    pads->toggleChosen (pad);
    const QList<int> t = pluginTargets();
    QStringList n;
    for (int s : t)
        n << QString ("%1").arg (s, 2, 10, QChar ('0'));
    toast (QString ("SOUND%1 %2").arg (t.size() > 1 ? "S" : "").arg (n.join (", ")));
    refreshSoundPanel();
    refreshMaschine();
}

// ------------------------------------------------------------------------------ listes

void MainWindow::pluginOpenList (int list)
{
    const int first = pluginTargets().value (0, state.sound);
    const QString src = state.samples[(size_t) state.index (state.group, first)];
    plSel = 0;
    if (list == PlPlugin)
    {
        plItems.clear();
        for (const auto& p : plugins::load())
            if (p.instrument && plugins::usable (p))   // coche dans Settings > Plugins > Manager
                plItems << p;
        if (plItems.isEmpty())
        {
            toast ("No instrument plugin: scan them in Settings > Plugins");
            return;
        }
        const QString cur = plugins::isPluginSound (src) ? plugins::nameOf (src) : QString();
        for (int k = 0; k < plItems.size(); ++k)
            if (plItems[k].name == cur)
                plSel = k;
    }
    else if (list == PlKit)
    {
        plKits = listKits();
        if (plKits.isEmpty())
        {
            toast ("No kit: folders of samples in " + folderShown (kitsDir()));
            return;
        }
    }
    else
    {
        const int eff = src.isEmpty() ? state.effSynth (state.group, first) : 0;
        plSel = eff > 0 ? eff - 1 : (int) kSynths.size();   // derniere ligne : None
    }
    plList = list;
    plAcc[4] = 0;
    refreshMaschine();
}

void MainWindow::pluginMove (int n)
{
    const int count = plList == PlPlugin ? (int) plItems.size() : plList == PlKit ? (int) plKits.size() : plList == PlSynth ? (int) kSynths.size() + 1 : 0;
    if (count && n)
        plSel = std::clamp (plSel + n, 0, count - 1);
    refreshMaschine();
}

void MainWindow::pluginLoad()
{
    const int g = state.group;
    const QList<int> targets = pluginTargets();
    std::vector<std::pair<int, int>> undoPads;
    for (int s : targets)
        undoPads.push_back ({ g, s });
    QStringList names;
    for (int s : targets)
        names << QString ("%1").arg (s, 2, 10, QChar ('0'));
    if (plList == PlPlugin && plSel < plItems.size())
    {
        const plugins::Info chosen = plItems[plSel];
        QList<QString> files;
        for (int k = 0; k < targets.size(); ++k)     // une instance par son
        {
            const QString f = plugins::newSound (chosen);
            if (f.isEmpty())
            {
                toast ("Cannot create the plugin file");
                return;
            }
            files << f;
        }
        rememberSounds (undoPads, {}, tr ("Load plugin"));
        for (int k = 0; k < targets.size(); ++k)
        {
            const size_t i = (size_t) state.index (g, targets[k]);
            state.playMode[i] = session::State::Gate;   // la note tient
            state.samples[i] = files[k];
        }
        syncSamples();
        refreshAll();
        toast (shortText ("PLUGIN " + plain (chosen.name).toUpper() + ": PLAY IT WITH THE KEYBOARD", 58));   // choix 3a : pas de fenetre
    }
    else if (plList == PlKit && plSel < plKits.size())
        loadKit (plKits[plSel]);                     // sur les 16 pads du groupe (annulable)
    else if (plList == PlSynth)
    {
        const int synth = plSel < kSynths.size() ? plSel + 1 : 0;   // 0 = None (son vide)
        rememberSounds (undoPads, {}, tr ("Synth"));
        for (int s : targets)
        {
            const size_t i = (size_t) state.index (g, s);
            state.samples[i].clear();
            state.synth[i] = synth == session::State::defaultSynth (s) && g < 8 ? -1 : synth;
            if (synth)
                state.playMode[i] = synth <= 4 ? session::State::OneShot : session::State::Gate;
        }
        syncSamples();
        refreshAll();
        toast ((synth ? kSynths[synth - 1] : QString ("No instrument")) + " on sound" + (targets.size() > 1 ? "s " : " ") + names.join (", "));
    }
    plList = PlNone;
    refreshSoundPanel();
    refreshMaschine();
}

// ------------------------------------------------------------------------------ boutons, encodeurs

bool MainWindow::pluginModeButton (const QString& name)
{
    if (name == "plug_in")                           // PLUG-IN : fermer ; Shift + PLUG-IN : la fenetre (on reste)
    {
        if (! maschineShift)
        {
            setMaschineMode (ModeNone);
            return true;
        }
        const int s = pluginTargets().value (0, state.sound);
        if (plugins::isPluginSound (state.samples[(size_t) state.index (state.group, s)]))
        {
            toast ("PLUGIN WINDOW");
            openPluginWindow (state.group, s);
        }
        else
            toast ("NO PLUGIN ON THIS SOUND");
        return true;
    }
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    static const QHash<QString, int> lists { { "screen_5", PlPlugin }, { "screen_6", PlKit }, { "screen_8", PlSynth } };
    if (lists.contains (name))
    {
        const int list = lists.value (name);
        if (plList == list)
            pluginLoad();                            // 2e appui : LOAD
        else
            pluginOpenList (list);
    }
    else if (name == "screen_7" && ! maschineShift && plList == PlNone)   // V6z2 (19/12, inverse de 1b) : 7 EDIT = page PARAMS ; Shift + 7 = la fenetre
    {
        const int s = pluginTargets().value (0, state.sound);
        if (plugins::isPluginSound (state.samples[(size_t) state.index (state.group, s)]))
        {
            paramsOpen (0, state.group, s);
            return true;
        }
        toast ("NO PLUGIN ON THIS SOUND");
    }
    else if (name == "screen_7")
    {
        if (plList != PlNone)                        // CANCEL
            plList = PlNone;
        else
        {
            const int s = pluginTargets().value (0, state.sound);
            if (plugins::isPluginSound (state.samples[(size_t) state.index (state.group, s)]))
            {
                toast ("PLUGIN WINDOW");
                openPluginWindow (state.group, s);  // EDIT : ses reglages sont enregistres avec le projet
            }
            else
                toast ("NO PLUGIN ON THIS SOUND");
        }
    }
    else if (plList != PlNone && name == "nav_click")   // clic du 4D : LOAD, comme dans le BROWSER
        pluginLoad();
    else if (plList != PlNone && (name == "nav_up" || name == "nav_down"))
        pluginMove (name == "nav_down" ? 1 : -1);
    refreshMaschine();
    return true;                                     // < > et les autres : rien ici
}

bool MainWindow::pluginKnob (int index, int delta)
{
    if (maschineMode != ModePlugin || index < 0 || index > 7)
        return false;
    if (index == 7)
        return true;                                 // 8 : rien
    const int g = state.group;
    const QList<int> targets = pluginTargets();
    const size_t first = (size_t) state.index (g, targets.value (0, state.sound));
    QStringList names;
    for (int s : targets)
        names << QString ("%1").arg (s, 2, 10, QChar ('0'));
    const QString who = QString ("sound%1 %2").arg (targets.size() > 1 ? "s" : "").arg (names.join (", "));
    if (index < 4)                                   // Volume, Pan, Pitch, Cutoff (comme ailleurs), pour tous
    {
        auto pick = [this] (int k, size_t i) -> std::atomic<int>& { return k == 0 ? state.soundVolume[i] : k == 1 ? state.soundPan[i] : k == 2 ? state.soundPitch[i] : state.soundCutoff[i]; };
        const int units = valueKnobUnits (index, delta, index == 2);   // A1 : ~2 tours = toute la plage (Encoder speed)
        if (! units)
            return true;
        const int v = std::clamp (pick (index, first).load() + units, index == 2 ? 40 : 0, index == 2 ? 88 : 127);
        for (int s : targets)
            pick (index, (size_t) state.index (g, s)) = v;
        static const char* labels[] { "VOLUME", "PAN", "PITCH", "CUTOFF" };
        refreshSoundPanel();
        toast (QString ("%1  %2 : %3").arg (labels[index], who, index == 1 ? panText (v) : index == 2 ? pitchText (v) : QString::number (v)));
        refreshMaschine();
        return true;
    }
    plAcc[(size_t) index] += delta;                  // Mode, Release, Poly et les listes : un pas par cran
    const int n = plAcc[(size_t) index] / 12;
    plAcc[(size_t) index] %= 12;
    if (! n)
        return true;
    if (index == 4 && plList != PlNone)
    {
        pluginMove (n);
        return true;
    }
    if (index == 4)                                  // Mode
    {
        int m = std::clamp ((int) state.playMode[first] + n, 0, session::State::kPlayModes - 1);
        for (int s : targets)
        {
            const size_t i = (size_t) state.index (g, s);
            state.playMode[i] = m >= session::State::Loop && state.samples[i].isEmpty() ? (int) session::State::Gate : m;   // boucles : samples seulement
        }
        syncSamples();
        refreshAll();
        refreshSpLoops();
        toast (QString ("MODE  %1 : %2").arg (who, kModes.value (state.playMode[first])));
    }
    else if (index == 5)                             // Release
    {
        const int now = state.releaseMs[first];
        int k = 0;
        for (int j = 0; j < (int) kReleases.size(); ++j)
            if (std::abs (kReleases[(size_t) j] - now) < std::abs (kReleases[(size_t) k] - now))
                k = j;
        const int v = kReleases[(size_t) std::clamp (k + n, 0, (int) kReleases.size() - 1)];
        for (int s : targets)
            state.releaseMs[(size_t) state.index (g, s)] = v;
        toast (QString ("RELEASE  %1 : %2 ms").arg (who).arg (v));
    }
    else if (index == 6)                             // Poly
    {
        const int v = std::clamp (state.poly (g, targets.value (0, state.sound)) + n, 1, 16);
        for (int s : targets)
            state.soundPoly[(size_t) state.index (g, s)] = v;
        toast (QString ("POLY  %1 : %2").arg (who).arg (v));
    }
    refreshSoundPanel();
    refreshMaschine();
    return true;
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintPluginLights (fc::Mk3Lights& l) const
{
    const int s = pluginTargets().value (0, state.sound);
    const bool edit = plugins::isPluginSound (state.samples[(size_t) state.index (state.group, s)]);
    l.setButton ("plug_in", fc::Shade::Bright);
    l.setButton ("screen_5", plList == PlPlugin ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_6", plList == PlKit ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_7", plList != PlNone || edit ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_8", plList == PlSynth ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("select", selectHeld ? fc::Shade::Bright : fc::Shade::Dim);
}

void MainWindow::paintPluginLeft (fc::Canvas& c, const QColor& acc) const
{
    const int g = state.group;
    const QList<int> targets = pluginTargets();
    header (c, "PLUG-IN  Group " + groupTitle (state, g), QString ("%1 sound%2").arg (targets.size()).arg (targets.size() > 1 ? "s" : ""), acc);
    for (int p = 1; p <= 16; ++p)                    // comme les pads : 13-16 en haut
    {
        const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 50;
        const bool chosen = targets.contains (p);
        const QColor own = state.padColor (g, p);
        const size_t i = (size_t) state.index (g, p);
        c.fillRect (x, y, 110, 44, chosen ? rgb (own) : fc::Rgb { 26, 26, 34 });
        c.frameRect (x, y, 110, 44, rgb (own.darker (150)));
        const bool silent = ! state.audible (g, p) || ! state.hasInstrument[i];
        const char tag = state.soundTag (g, p);
        const fc::Rgb ink = chosen ? fc::kBlack : silent ? fc::Rgb { 110, 110, 110 } : fc::kWhite;
        centered (c, x, 110, y + 4, shortText (QString ("%1 %2").arg (p, 2, 10, QChar ('0')).arg (plain (padLabel (p)).simplified()), 13), ink);
        const QString mode = tag == 'M' ? QString ("MUTE") : tag == 'S' ? QString ("SOLO") : kModes.value (state.playMode[i]);
        centered (c, x, 110, y + 23, mode, chosen ? fc::kBlack : tag == 'M' ? fc::Rgb { 230, 70, 70 } : tag == 'S' ? fc::Rgb { 240, 200, 40 } : kSoft);
    }
    // sous les encodeurs 1-4 (choix 2b) : la valeur, ou « mixed » si les sons different
    const auto one = [&] (auto value) -> QString
    {
        QSet<QString> v;
        for (int s : targets)
            v << value ((size_t) state.index (g, s));
        return v.size() == 1 ? *v.begin() : QString ("mixed");
    };
    // A1b : valeur sur 5 caracteres, calee a droite (« mixed » compris) : le nom ne bouge plus quand la valeur change
    const auto field = [] (const char* name, const QString& value) { return QString (name) + " " + value.rightJustified (5); };
    const QStringList labels {
        field ("Volume", one ([&] (size_t i) { return QString::number (state.soundVolume[i]); })),
        field ("Pan", one ([&] (size_t i) { return panText (state.soundPan[i]); })),
        field ("Pitch", one ([&] (size_t i) { return pitchText (state.soundPitch[i]); })),
        field ("Cutoff", one ([&] (size_t i) { return QString::number (state.soundCutoff[i]); })) };
    for (int k = 0; k < 4; ++k)
        centered (c, k * 120, 120, 236, labels[k], kSoft);
    c.text (8, 254, "SELECT + pads: several sounds", kGrey);
}

void MainWindow::paintPluginRight (fc::Canvas& c, const QColor& acc) const
{
    const int g = state.group;
    const QList<int> targets = pluginTargets();
    QStringList names;
    for (int s : targets)
        names << QString ("%1").arg (s, 2, 10, QChar ('0'));
    const auto toastLine = [&]
    {
        if (QDateTime::currentMSecsSinceEpoch() < toastUntil)
        {
            c.fillRect (0, 244, 480, 28, fc::Rgb { 30, 30, 38 });
            c.text (8, 250, toastText.left (58).toStdString(), rgb (acc));
        }
    };
    if (plList != PlNone)                            // une liste ouverte
    {
        const QStringList keys = plList == PlPlugin ? QStringList { "LOAD", "", "CANCEL", "" }
                               : plList == PlKit ? QStringList { "", "LOAD", "CANCEL", "" } : QStringList { "", "", "CANCEL", "LOAD" };
        bar (c, "", "", keys, 0, acc);
        c.text (8, 31, (plList == PlPlugin ? "Instrument plugins" : plList == PlKit ? "Kits (16 pads of the group)" : "Built-in sounds"), rgb (acc));
        QList<std::pair<QString, QString>> items;
        if (plList == PlPlugin)
            for (const auto& p : plItems)
                items << std::pair { p.name, (p.maker + " " + plugins::shortFormat (p.format)).trimmed() };
        else if (plList == PlKit)
            for (const QString& k : plKits)
                items << std::pair { QFileInfo (k).fileName(), QString ("%1 sounds").arg (kitFiles (k).size()) };
        else
        {
            for (int k = 0; k < kSynths.size(); ++k)
                items << std::pair { kSynths[k], k < 4 ? QString ("drum") : QString ("notes") };
            items << std::pair { QString ("None"), QString ("empty") };
        }
        const int top = std::max (0, std::min (plSel - kPlRows / 2, (int) items.size() - kPlRows));
        for (int k = 0; k < kPlRows && top + k < items.size(); ++k)
        {
            const int y = 50 + k * 21;
            const bool chosen = top + k == plSel;
            if (chosen)
                c.fillRect (4, y - 1, 472, 20, rgb (acc));
            c.text (12, y + 1, shortText (plain (items[top + k].first), 34).toStdString(), chosen ? fc::kBlack : fc::kWhite);
            const std::string info = shortText (plain (items[top + k].second), 22).toStdString();
            c.text (468 - fc::Canvas::textWidth (info), y + 1, info, chosen ? fc::kBlack : kSoft);
        }
        if (plList == PlPlugin)
            c.text (8, 202, QString ("%1 / %2 instrument plugins").arg (plSel + 1).arg (items.size()).toStdString(), kSoft);
        c.text (8, 218, shortText ("4D / encoder 5: choose. Click: LOAD on " + names.join (", "), 58).toStdString(), kSoft);
        toastLine();
        return;
    }
    const int s = targets.value (0, state.sound);
    const size_t i = (size_t) state.index (g, s);
    const QString src = state.samples[i];
    bar (c, "", "", { "PLUGIN", "KIT", plugins::isPluginSound (src) ? (maschineShift ? "WINDOW" : "EDIT") : "", "SYNTH" }, 0, acc);   // V6z2 : 7 = PARAMS, Shift + 7 = la fenetre
    c.text (8, 31, shortText ("Sounds: " + names.join (", "), 58).toStdString(), fc::kWhite);
    const int eff = state.effSynth (g, s);
    const QString what = plugins::isPluginSound (src) ? "Plugin: " + plugins::nameOf (src)
                       : session::isInstrumentPath (src) ? "Instrument: " + QFileInfo (src.section ('#', 0, 0)).fileName()
                       : ! src.isEmpty() ? "Sample: " + QFileInfo (src).fileName()
                       : eff ? "Synth: " + kSynths.value (eff - 1) : QString ("None (empty sound)");
    c.text (12, 58, shortText (plain (what), 28).toStdString(), fc::kWhite, 2);
    c.text (12, 100, "PLUGIN: instrument plugin. KIT: 16 samples.", kSoft);
    c.text (12, 118, "SYNTH: built-in sound. EDIT: knobs (Shift: window).", kSoft);
    c.text (12, 136, "ONE-SHOT: plays to its end. GATE: holds the", kSoft);
    c.text (12, 154, "note, then the release. LOOP SP / AUDIO SP:", kSoft);
    c.text (12, 172, "press = on / off.", kSoft);
    // sous les encodeurs 5-7 (choix 2b)
    const auto one = [&] (auto value) -> QString
    {
        QSet<QString> v;
        for (int t : targets)
            v << value ((size_t) state.index (g, t));
        return v.size() == 1 ? *v.begin() : QString ("mixed");
    };
    const QStringList labels {
        "Mode " + one ([&] (size_t k) { return kModes.value (state.playMode[k]); }),
        "Release " + one ([&] (size_t k) { return QString ("%1 ms").arg (state.releaseMs[k].load()); }),
        "Poly " + one ([&] (size_t k) { return QString::number (std::clamp (state.soundPoly[k].load(), 1, 16)); }), "" };
    for (int k = 0; k < 3; ++k)
        centered (c, k * 120, 120, 222, shortText (labels[k], 15), kSoft);
    toastLine();
}
