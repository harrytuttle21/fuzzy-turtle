// Fuzzy John DAW Pulses — fenetre principale : tonalite et accords sur l'ecran droit de la Maschine (A4, 21/12).
// Quand KEYBOARD ou CHORDS est allume (et aucun autre mode), l'ecran droit montre la tonalite et les accords et
// les encodeurs 5 a 8 les reglent tout de suite (les pads jouent pendant ce temps) :
// 5 Root, 6 Scale (Shift : categorie), 7 type d'accords, 8 le choix de ce type. Un pas tous les ~50 crans
// (Encoder speed (sound) : Slow 76, Fast 32). Hors de ces modes : Shift + 5 = gamme, Shift + 6 = tonique (corriges).
// C1 (22/12) : au repos, l'ecran droit montre un clavier de 3 octaves (comme draw_keyboard du pilote) : touches jouees
// allumees selon leur force, points de la gamme, nom de la note ou de l'accord ; la liste d'un reglage le remplace 2 s
// apres un encodeur 5-8. Aussi sur les pages ARP et STEPS (la, le bandeau du bas = les encodeurs de la page).
// Licence : GPLv3.
#include "maschine_draw.h"
#include "keyboard_view.h"
#include "note_repeat.h"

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
    keysListUntil = QDateTime::currentMSecsSinceEpoch() + kKeysListMs;   // C1 : sa liste, puis le clavier revient
    if (saveKeySettings)
        saveKeySettings();                            // groupe (et groupes lies), reglages, pads, ecrans
    refreshMaschine();
}

bool MainWindow::keysKnob (int index, int delta)
{
    if (! keysPageOn() || index < 4 || index > 7)
        return false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (keysLast != index || now >= keysListUntil)   // C1 (choix 3a) : la liste des que l'encodeur bouge
    {
        keysLast = index;
        if (maschine)
            maschine->updateScreens();
    }
    keysListUntil = now + kKeysListMs;
    keyStep (index, knobUnits (index, delta, keyStepCounts()));
    return true;
}

bool MainWindow::rightKeysOn() const
{
    return keysPageOn() || (arpPageOpen() && maschineMode == ModeNone);
}

int MainWindow::keysLow() const
{
    return std::clamp (12 * (state.octave + 1), 0, 84);   // l'octave jouee par les pads, et 2 de plus
}

std::array<MainWindow::KeyLight, 128> MainWindow::keyLights (QList<int>* named) const
{
    std::array<KeyLight, 128> out {};
    QList<int> held, sounding;
    auto force = [this] (int n) { const int f = keyForce[(size_t) n].load(); return f > 0 ? f : 100; };
    // 1. tenues, jouees par l'Arp : allumees doucement (celle qui sonne passe devant)
    for (const QList<int>& notes : arpKeyNotes)
        for (int n : notes)
            if (n >= 0 && n < 128)
            {
                out[(size_t) n] = { force (n), false };
                if (! held.contains (n))
                    held << n;
            }
    if (keyboardView)
    {
        // 2. notes du pattern (le son choisi), puis notes tenues (pads, clavier, souris, MIDI)
        for (int n : keyboardView->flashNotes())
            if (n >= 0 && n < 128)
            {
                out[(size_t) n] = { 100, true };
                sounding << n;
            }
        for (int n : keyboardView->heldNotes())
            if (n >= 0 && n < 128)
            {
                if (! arpKeyNotes.contains (n))       // MIDI + Arp : la touche est tenue, l'Arp joue ses notes
                    out[(size_t) n] = { force (n), true };
                if (! held.contains (n))
                    held << n;
            }
    }
    // 3. notes de l'Arp et du REPEAT, au moment ou elles sonnent
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int n = 0; n < 128; ++n)
        if (now < arpUntil[(size_t) n].load())
        {
            out[(size_t) n] = { std::max (1, arpForce[(size_t) n].load()), true };
            if (! sounding.contains (n))
                sounding << n;
        }
    if (named)
        *named = held.isEmpty() ? sounding : held;
    return out;
}

QString MainWindow::keysTickKey() const
{
    // Ce que montre le clavier dessine : s'il change, on redessine (vide : autre ecran)
    if (! rightKeysOn())
        return {};
    if (QDateTime::currentMSecsSinceEpoch() < keysListUntil && keysPageOn())
        return QStringLiteral ("list");
    QString key = "keys";
    const auto lights = keyLights();
    for (int n = 0; n < 128; ++n)
        if (lights[(size_t) n].force > 0)
            key += QString (" %1:%2%3").arg (n).arg (lights[(size_t) n].force / 16).arg (lights[(size_t) n].sounding ? "s" : "");
    return key;
}

void MainWindow::keysTick()
{
    const QString key = keysTickKey();
    if (key == keysShown)
        return;
    keysShown = key;
    if (key.isEmpty())
        return;
    ++keysRefreshes;
    maschine->updateScreens();
}

void MainWindow::paintKeysBoard (fc::Canvas& c, const QColor& acc) const
{
    const fc::Rgb ink = rgb (acc);
    QList<int> named;
    const auto lights = keyLights (&named);
    const int low = keysLow(), high = low + 36;
    // au-dessus : la note ou l'accord ; une fleche si une note est hors des 3 octaves
    if (! named.isEmpty())
    {
        std::sort (named.begin(), named.end());
        const QString name = named.size() == 1 ? session::noteName (named.first()) : music::chordName (named);
        const bool small = fc::Canvas::textWidth (name.toStdString(), 2) > 400;
        centered (c, 0, 480, small ? 40 : 32, name.left (50), ink, small ? 1 : 2);
    }
    bool below = false, above = false;
    for (int n = 0; n < 128; ++n)
        if (lights[(size_t) n].force > 0)
        {
            below |= n < low;
            above |= n >= high;
        }
    if (below)
        c.text (8, 32, "<", ink, 2);
    if (above)
        c.text (456, 32, ">", ink, 2);
    // une touche : plus la note est forte, plus elle est vive ; tenue mais jouee par l'Arp : douce
    auto lit = [&acc] (const KeyLight& k)
    {
        const double f = k.sounding ? 0.40 + 0.60 * std::min (k.force, 127) / 127.0 : 0.28;
        return fc::Rgb { (uint8_t) (acc.red() * f), (uint8_t) (acc.green() * f), (uint8_t) (acc.blue() * f) };
    };
    // Chord Set et User : des accords tout faits, pas ceux de la gamme (comme le pilote : pas de points)
    const bool dots = ! (padChords && (keySettings.chordMode == 2 || keySettings.chordMode == 4));
    auto dot = [&] (int n)                            // 0 : rien, 1 : dans la gamme, 2 : la tonique
    {
        if (! dots)
            return 0;
        if ((n - keySettings.root) % 12 == 0)
            return 2;
        return keySettings.scale != 0 && music::inScale (n, keySettings) ? 1 : 0;
    };
    static const int white[7] { 0, 2, 4, 5, 7, 9, 11 };
    const int top = 66, bottom = 196, blackH = 78;
    auto left = [] (int w) { return (w * 480 + 10) / 21; };   // 21 touches blanches
    for (int w = 0; w < 21; ++w)
    {
        const int n = low + 12 * (w / 7) + white[w % 7], x0 = left (w), x1 = left (w + 1) - 2;
        const KeyLight k = lights[(size_t) n];
        c.fillRect (x0, top, x1 - x0, bottom - top, k.force > 0 ? lit (k) : fc::Rgb { 222, 222, 226 });
        if (const int d = dot (n))
        {
            const int r = d == 2 ? 10 : 5;
            c.fillRect ((x0 + x1 - r) / 2, bottom - 14 - r / 2, r, r, k.force > 0 ? fc::kWhite : fc::Rgb { 60, 60, 66 });
        }
        if (w % 7 == 0)
            c.text (x0 + 1, bottom + 2, session::noteName (n).toStdString(), kSoft);
    }
    for (int w = 0; w < 21; ++w)
    {
        const int pc = white[w % 7];
        if (pc == 4 || pc == 11)                      // pas de noire a droite de E et B
            continue;
        const int n = low + 12 * (w / 7) + pc + 1, x = left (w + 1) - 1;
        const KeyLight k = lights[(size_t) n];
        c.fillRect (x - 8, top, 16, blackH, fc::kBlack);
        c.fillRect (x - 7, top, 14, blackH - 1, k.force > 0 ? lit (k) : fc::Rgb { 26, 26, 30 });
        if (const int d = dot (n))
        {
            const int r = d == 2 ? 8 : 4;
            c.fillRect (x - r / 2, top + blackH - 12 - r / 2, r, r, fc::Rgb { 205, 205, 210 });
        }
    }
}

void MainWindow::paintKeysBand (fc::Canvas& c, const QColor& acc) const
{
    // En bas : les 4 encodeurs sous cet ecran (5 a 8), chacun au-dessus du sien
    const fc::Rgb ink = rgb (acc);
    c.fillRect (0, 216, 480, 56, fc::Rgb { 30, 30, 38 });
    QString values[4], labels[4];
    int touched = -1;
    if (arpPageOpen())                               // pages ARP et STEPS : 5 Chance (STEPS), 7 Steps, 8 Swing (nrStepsKnob)
    {
        const session::ArpPattern& p = state.soundArp[(size_t) currentSoundIndex()].pattern;
        if (arpStepsOpen())
        {
            labels[0] = "Chance";
            values[0] = QString ("%1%").arg (p.steps[(size_t) std::clamp (nrStep, 0, 15)].chance);
        }
        labels[2] = "Steps";
        values[2] = QString::number (p.count);
        labels[3] = "Swing";
        values[3] = QString ("%1%").arg (p.swing);
    }
    else
    {
        const QStringList choices = chordChoices();
        const int choice = chordChoice();
        labels[0] = "Root";
        values[0] = kRoots[keySettings.root];
        labels[1] = "Scale";
        values[1] = shortText (scaleName (keySettings.scale), 14);
        labels[2] = "Chords";
        values[2] = typeName (keySettings.chordMode);
        labels[3] = "Choice";
        values[3] = choice >= 0 && choice < (int) choices.size() ? shortText (choices[choice], 14) : QString ("-");
        touched = keysLast - 4;
    }
    for (int k = 0; k < 4; ++k)
    {
        if (touched == k)
            c.fillRect (k * 120 + 2, 218, 116, 52, fc::Rgb { 52, 52, 64 });
        centered (c, k * 120, 120, 224, values[k], fc::kWhite);
        centered (c, k * 120, 120, 250, labels[k], ink);
    }
}

void MainWindow::paintKeysRight (fc::Canvas& c, const QColor& acc) const
{
    const fc::Rgb ink = rgb (acc);
    // page ARP en Pad mode : les pads jouent les 16 sons ; le clavier montre les notes du son choisi
    const QString what = padChords ? "CHORDS" : padKeyboard ? "KEYBOARD" : "PADS";
    header (c, QString ("%1  %2 %3").arg (what, kRoots[keySettings.root], scaleName (keySettings.scale)),
            QString ("Oct %1").arg (state.octave.load()), acc);
    paintKeysBand (c, acc);
    if (! keysPageOn() || QDateTime::currentMSecsSinceEpoch() >= keysListUntil)
    {
        paintKeysBoard (c, acc);                      // C1 : le clavier (la liste : 2 s apres un encodeur 5-8)
        return;
    }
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
}
