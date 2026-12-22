// Fuzzy John DAW Pulses — fenetre principale : tonalite et accords sur l'ecran droit de la Maschine (A4, 21/12).
// Quand KEYBOARD ou CHORDS est allume (et aucun autre mode), l'ecran droit montre la tonalite et les accords et
// les encodeurs 5 a 8 les reglent tout de suite (les pads jouent pendant ce temps) :
// 5 Root, 6 Scale (Shift : categorie), 7 type d'accords, 8 le choix de ce type. Un pas tous les ~50 crans
// (Encoder speed (sound) : Slow 76, Fast 32). Hors de ces modes : Shift + 5 = gamme, Shift + 6 = tonique (corriges).
// Licence : GPLv3.
#include "maschine_draw.h"

using namespace maschinedraw;

namespace
{
const char* const kRoots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

std::vector<int> allScales()                          // les gammes fournies (>= 0), puis les personnalisees (< 0)
{
    std::vector<int> v;
    for (int i = 0; i < (int) music::scales().size(); ++i)
        v.push_back (i);
    for (int k = 0; k < (int) music::customScales().size(); ++k)
        v.push_back (-k - 1);
    return v;
}

QString scaleBank (int scale)
{
    return scale < 0 ? QString ("Custom") : QString (music::scales()[(size_t) std::clamp (scale, 0, (int) music::scales().size() - 1)].bank);
}

QString scaleName (int scale)
{
    if (scale < 0)
        return -scale - 1 < (int) music::customScales().size() ? music::customScales()[(size_t) (-scale - 1)].name : QString ("?");
    return music::scales()[(size_t) std::clamp (scale, 0, (int) music::scales().size() - 1)].name;
}

QString typeName (int mode)
{
    static const char* names[] { "Off", "Harmonizer", "Chord Set", "Custom", "User" };
    return names[std::clamp (mode, 0, 4)];
}

QString shortText (const QString& t, int n) { return t.size() <= n ? t : t.left (n - 1) + "."; }
}

bool MainWindow::keysPageOn() const
{
    return (padKeyboard || padChords) && maschineMode == ModeNone && ! stepMode && ! noteRepeat->menu;
}

int MainWindow::keyStepCounts()
{
    const int speed = encoderSpeed (0);
    return speed == 0 ? 76 : speed == 2 ? 32 : 50;   // ~1/16 de tour par pas en Normal (~800 crans par tour)
}

std::vector<int> MainWindow::chordTypes() const
{
    std::vector<int> v;
    if (! padChords)
        v.push_back (0);                              // Off : seulement en KEYBOARD (en CHORDS : le bouton CHORDS)
    v.push_back (1);
    v.push_back (2);
    if (! music::customChords().empty())
        v.push_back (3);
    v.push_back (4);
    return v;
}

QStringList MainWindow::chordChoices() const
{
    QStringList out;
    switch (keySettings.chordMode)
    {
        case 1: for (const auto& h : music::harmonies()) out << h.name; break;
        case 2: for (const auto& s : music::chordSets()) out << s.name; break;
        case 3: for (const auto& c : music::customChords()) out << c.name; break;
        case 4: for (int b = 0; b < music::kUserBanks; ++b) out << QString ("User %1").arg (b + 1); break;
        default: break;
    }
    return out;
}

int MainWindow::chordChoice() const
{
    switch (keySettings.chordMode)
    {
        case 1: return keySettings.harmony;
        case 2: return keySettings.chordSet;
        case 3: return keySettings.customChord;
        case 4: return keySettings.userBank;
        default: return -1;
    }
}

void MainWindow::keyStep (int index, int steps)
{
    // A4 : un reglage de la tonalite ou des accords (index 4 a 7 = encodeurs 5 a 8), applique tout de suite
    if (! steps)
        return;
    if (index == 4)                                   // Root
        keySettings.root = ((keySettings.root + steps) % 12 + 12) % 12;
    else if (index == 5)                              // Scale (Shift : categorie)
    {
        const std::vector<int> list = allScales();
        int at = (int) (std::find (list.begin(), list.end(), keySettings.scale) - list.begin());
        if (at >= (int) list.size())
            at = 0;
        if (maschineShift)                            // premiere gamme de la categorie suivante / precedente
        {
            const QString bank = scaleBank (list[(size_t) at]);
            int i = at;
            const int dir = steps > 0 ? 1 : -1;
            while (i + dir >= 0 && i + dir < (int) list.size() && scaleBank (list[(size_t) (i + dir)]) == bank)
                i += dir;
            i = std::clamp (i + dir, 0, (int) list.size() - 1);
            const QString target = scaleBank (list[(size_t) i]);
            while (i > 0 && scaleBank (list[(size_t) (i - 1)]) == target)
                --i;
            at = i;
        }
        else
            at = std::clamp (at + steps, 0, (int) list.size() - 1);
        keySettings.scale = list[(size_t) at];
    }
    else if (index == 6)                              // type d'accords
    {
        const std::vector<int> types = chordTypes();
        int at = (int) (std::find (types.begin(), types.end(), keySettings.chordMode) - types.begin());
        if (at >= (int) types.size())
            at = 0;
        keySettings.chordMode = types[(size_t) std::clamp (at + steps, 0, (int) types.size() - 1)];
    }
    else if (index == 7)                              // le choix de ce type
    {
        const int n = (int) chordChoices().size();
        if (n == 0)
            return;
        const int v = std::clamp (chordChoice() + steps, 0, n - 1);
        if (keySettings.chordMode == 1) keySettings.harmony = v;
        else if (keySettings.chordMode == 2) keySettings.chordSet = v;
        else if (keySettings.chordMode == 3) keySettings.customChord = v;
        else if (keySettings.chordMode == 4) keySettings.userBank = v;
    }
    else
        return;
    keysLast = index;
    if (saveKeySettings)
        saveKeySettings();                            // groupe (et groupes lies), reglages, pads, ecrans
    refreshMaschine();
}

bool MainWindow::keysKnob (int index, int delta)
{
    if (! keysPageOn() || index < 4 || index > 7)
        return false;
    keyStep (index, knobUnits (index, delta, keyStepCounts()));
    return true;
}

void MainWindow::paintKeysRight (fc::Canvas& c, const QColor& acc) const
{
    const fc::Rgb ink = rgb (acc);
    header (c, QString ("%1  %2 %3").arg (padChords ? "CHORDS" : "KEYBOARD", kRoots[keySettings.root], scaleName (keySettings.scale)), {}, acc);
    // la liste du dernier reglage touche (le choix en cours en surbrillance)
    QStringList items;
    int current = 0;
    QString title;
    if (keysLast == 4)
    {
        for (const char* r : kRoots) items << r;
        current = keySettings.root;
        title = "Root";
    }
    else if (keysLast == 5)
    {
        const QString bank = scaleBank (keySettings.scale);
        for (int s : allScales())
            if (scaleBank (s) == bank)
            {
                if (s == keySettings.scale)
                    current = (int) items.size();
                items << scaleName (s);
            }
        title = "Scale : " + bank + "   (Shift: category)";
    }
    else if (keysLast == 6)
    {
        const std::vector<int> types = chordTypes();
        for (int t : types)
        {
            if (t == keySettings.chordMode)
                current = (int) items.size();
            items << typeName (t);
        }
        title = "Chords type";
    }
    else
    {
        items = chordChoices();
        current = std::max (0, chordChoice());
        title = typeName (keySettings.chordMode) + (items.isEmpty() ? QString ("   (choose a type with 7)") : QString());
    }
    c.text (8, 32, title.left (56).toStdString(), kSoft);
    const int rows = 6, first = std::clamp (current - rows / 2, 0, std::max (0, (int) items.size() - rows));
    for (int k = 0; k < rows && first + k < (int) items.size(); ++k)
    {
        const int i = first + k, y = 54 + k * 26;
        if (i == current)
            c.fillRect (0, y - 4, 480, 24, ink);
        c.text (16, y, items[i].left (52).toStdString(), i == current ? fc::kBlack : fc::kWhite);
    }
    // les 4 reglages, chacun au-dessus de son encodeur (5 a 8)
    const QString values[4] { kRoots[keySettings.root], shortText (scaleName (keySettings.scale), 14), typeName (keySettings.chordMode),
                              chordChoice() >= 0 && chordChoice() < (int) chordChoices().size() ? shortText (chordChoices()[chordChoice()], 14) : QString ("-") };
    const char* labels[4] { "Root", "Scale", "Chords", "Choice" };
    c.fillRect (0, 216, 480, 56, fc::Rgb { 30, 30, 38 });
    for (int k = 0; k < 4; ++k)
    {
        if (keysLast == 4 + k)
            c.fillRect (k * 120 + 2, 218, 116, 52, fc::Rgb { 52, 52, 64 });
        centered (c, k * 120, 120, 224, values[k], fc::kWhite);
        centered (c, k * 120, 120, 250, labels[k], ink);
    }
}
