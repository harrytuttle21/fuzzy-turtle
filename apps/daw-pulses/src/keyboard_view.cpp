// Fuzzy John DAW Pulses — onglet Keyboard. Licence : GPLv3.
#include "keyboard_view.h"
#include "music_tables.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDateTime>
#include <QSettings>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <set>

namespace music {

namespace {
bool isBlack (int n)
{
    const int pc = n % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

const std::vector<int>& steps (const KeySettings& k)
{
    return scaleSteps (k.scale);
}

// k-ieme note de la gamme a partir de « base » (k peut depasser l'octave)
int degreeNote (int base, const std::vector<int>& s, int k)
{
    const int n = (int) s.size();
    const int oct = (int) std::floor (k / (double) n);
    return base + s[(size_t) (((k % n) + n) % n)] + 12 * oct;
}
}

std::vector<Custom>& customScales()
{
    static std::vector<Custom> list;
    return list;
}

std::vector<Custom>& customChords()
{
    static std::vector<Custom> list;
    return list;
}

namespace {
// « Nom|0,2,4,5 » <-> Custom
std::vector<Custom> readList (const QStringList& items)
{
    std::vector<Custom> out;
    for (const QString& item : items)
    {
        const QString name = item.section ('|', 0, 0);
        std::vector<int> notes;
        for (const QString& n : item.section ('|', 1).split (',', Qt::SkipEmptyParts))
            notes.push_back (n.toInt());
        if (! name.isEmpty() && ! notes.empty())
            out.push_back ({ name, notes });
    }
    return out;
}

QStringList writeList (const std::vector<Custom>& list)
{
    QStringList out;
    for (const Custom& c : list)
    {
        QStringList notes;
        for (int n : c.notes)
            notes << QString::number (n);
        out << c.name + "|" + notes.join (',');
    }
    return out;
}
}

void loadCustom()
{
    QSettings s;
    customScales() = readList (s.value ("custom/scales").toStringList());
    customChords() = readList (s.value ("custom/chords").toStringList());
}

std::vector<std::vector<std::vector<int>>>& userChords()
{
    static std::vector<std::vector<std::vector<int>>> banks (kUserBanks, std::vector<std::vector<int>> (12));
    return banks;
}

QString userChordsFile()
{
    // Reglage (Settings) sinon : le dossier du pilote Maschine, en remontant depuis l'app,
    // puis ~/Developer/fuzzy-turtle ; a defaut, un fichier dans le dossier des reglages de l'app
    const QString set = QSettings().value ("keys/userChordsFile").toString();
    if (! set.isEmpty())
        return set;
    QDir d (QCoreApplication::applicationDirPath());
    for (int up = 0; up < 8; ++up)
    {
        if (d.exists ("prototypes/maschine-hid"))
            return d.filePath ("prototypes/maschine-hid/user_chords.json");
        if (! d.cdUp())
            break;
    }
    const QString dev = QDir::homePath() + "/Developer/fuzzy-turtle/prototypes/maschine-hid";
    if (QDir (dev).exists())
        return dev + "/user_chords.json";
    return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/user_chords.json";
}

void loadUserChords()
{
    auto& banks = userChords();
    for (auto& b : banks)
        for (auto& c : b)
            c.clear();
    QFile f (userChordsFile());
    if (! f.open (QIODevice::ReadOnly))
        return;
    const QJsonArray list = QJsonDocument::fromJson (f.readAll()).object()["banks"].toArray();
    for (int b = 0; b < kUserBanks && b < list.size(); ++b)
    {
        const QJsonArray chords = list[b].toArray();
        for (int c = 0; c < 12 && c < chords.size(); ++c)
            for (const auto& n : chords[c].toArray())
                banks[(size_t) b][(size_t) c].push_back (n.toInt());
    }
}

bool saveUserChords()
{
    QJsonArray list;
    for (const auto& b : userChords())
    {
        QJsonArray chords;
        for (const auto& c : b)
        {
            QJsonArray notes;
            for (int n : c)
                notes.append (n);
            chords.append (notes);
        }
        list.append (chords);
    }
    const QString path = userChordsFile();
    QDir().mkpath (QFileInfo (path).absolutePath());
    QSaveFile f (path);
    return f.open (QIODevice::WriteOnly) && f.write (QJsonDocument (QJsonObject { { "banks", list } }).toJson (QJsonDocument::Indented)) >= 0
           && f.commit();
}

int userCount (int bank)
{
    int n = 0;
    for (const auto& c : userChords()[(size_t) std::clamp (bank, 0, kUserBanks - 1)])
        n += c.empty() ? 0 : 1;
    return n;
}

void saveCustom()
{
    QSettings s;
    s.setValue ("custom/scales", writeList (customScales()));
    s.setValue ("custom/chords", writeList (customChords()));
}

const std::vector<int>& scaleSteps (int scale)
{
    if (scale < 0 && -scale - 1 < (int) customScales().size())
        return customScales()[(size_t) (-scale - 1)].notes;
    return scales()[(size_t) std::clamp (scale, 0, (int) scales().size() - 1)].steps;
}

int customScaleId (int index)
{
    return -index - 1;
}

bool inScale (int note, const KeySettings& k)
{
    const int pc = ((note - k.root) % 12 + 12) % 12;
    const auto& s = steps (k);
    return std::find (s.begin(), s.end(), pc) != s.end();
}

QList<int> chordFor (int note, const KeySettings& k)
{
    QList<int> out;
    if (k.chordMode == 1)                            // Harmonizer : degres de la gamme empiles
    {
        const auto& s = steps (k);
        const int base = k.root + 12 * (int) std::floor ((note - k.root) / 12.0);
        // degre de la note (la note de la gamme juste en dessous si elle n'y est pas)
        int deg = 0;
        for (int d = 0; d < (int) s.size(); ++d)
            if (base + s[(size_t) d] <= note)
                deg = d;
        const Harmony& h = harmonies()[(size_t) std::clamp (k.harmony, 0, (int) harmonies().size() - 1)];
        const int first = degreeNote (base, s, deg);
        if (h.degrees.empty())                       // Oct +1 / -1... : la note doublee
            out << first << first + h.octave;
        else
            for (int d : h.degrees)
                out << degreeNote (base, s, deg + d);
    }
    else if (k.chordMode == 3 && k.customChord < (int) customChords().size())   // accord personnalise
    {
        for (int i : customChords()[(size_t) k.customChord].notes)
            out << note + i;
    }
    else if (k.chordMode == 4)                       // User : 12 accords perso (pads 1-12)
    {
        const int index = ((note - k.root) % 12 + 12) % 12;
        const int base = note - index;               // la tonique de cette octave (comme le pilote)
        for (int i : userChords()[(size_t) std::clamp (k.userBank, 0, kUserBanks - 1)][(size_t) index])
            out << base + i;
    }
    else if (k.chordMode == 2)                       // Chord Set : 12 accords sur les 12 notes de l'octave
    {
        const ChordSet& set = chordSets()[(size_t) std::clamp (k.chordSet, 0, (int) chordSets().size() - 1)];
        const int index = ((note - k.root) % 12 + 12) % 12;
        const int base = note - index;               // la tonique de cette octave
        const Chord& c = set.chords[(size_t) index];
        int lowest = 999;
        for (int i : c.intervals)
            lowest = std::min (lowest, base + c.root + i);
        if (c.bass >= 0 && lowest < 999)             // basse : dans l'octave juste sous l'accord
        {
            int b = lowest - 1;
            while (((b - base - c.bass) % 12 + 12) % 12 != 0)
                --b;
            out << b;
        }
        for (int i : c.intervals)
            out << base + c.root + i;
    }
    else
        out << note;
    QList<int> clean;
    for (int n : out)
        if (n >= 0 && n <= 127 && ! clean.contains (n))
            clean << n;
    return clean;
}

QList<int> notesOf (const seq::Cell& c)
{
    QList<int> out;
    if (c.note >= 0)
        out << c.note;
    for (const int n : c.extra)
        if (n >= 0 && c.note >= 0 && ! out.contains (n))
            out << n;
    return out;
}

QString chordTitle (const QList<int>& notes)
{
    if (notes.size() < 2)
        return {};
    const QString name = chordName (notes);          // sans nom connu : la liste des notes, separees par des espaces
    return name.contains (' ') || name.back().isSpace() ? QString() : name;
}

QString chordTip (const QList<int>& notes)
{
    if (notes.size() < 2)
        return {};
    QList<int> sorted = notes;
    std::sort (sorted.begin(), sorted.end());
    QStringList names;
    for (const int n : sorted)
        names << session::noteName (n);
    const QString name = chordTitle (notes);
    return (name.isEmpty() ? QString() : name + "     ") + names.join ("  ");
}

QString chordName (QList<int> notes)
{
    std::sort (notes.begin(), notes.end());
    if (notes.isEmpty())
        return {};
    // Essai de chaque note comme fondamentale : on cherche un accord connu
    for (int root : notes)
    {
        std::set<int> pcs;
        for (int n : notes)
            pcs.insert (((n - root) % 12 + 12) % 12);
        for (const ChordName& c : chordNames())
        {
            const std::set<int> want (c.intervals.begin(), c.intervals.end());
            if (pcs == want)
            {
                QString name = session::noteName (root);
                name.chop (name.endsWith ('-') ? 2 : 1);  // sans l'octave
                while (! name.isEmpty() && (name.back().isDigit() || name.back() == '-'))
                    name.chop (1);
                QString out = name + c.suffix;
                if (root != notes.first())           // renversement : la basse
                {
                    QString bass = session::noteName (notes.first());
                    while (! bass.isEmpty() && (bass.back().isDigit() || bass.back() == '-'))
                        bass.chop (1);
                    out += "/" + bass;
                }
                return out;
            }
        }
    }
    QStringList names;
    for (int n : notes)
        names << session::noteName (n);
    return names.join ("  ");
}

QString scaleLabel (int index)
{
    if (index < 0)
        return -index - 1 < (int) customScales().size() ? QString ("Custom : %1").arg (customScales()[(size_t) (-index - 1)].name)
                                                          : QString ("Custom : ?");
    const Scale& s = scales()[(size_t) std::clamp (index, 0, (int) scales().size() - 1)];
    return QString ("%1 : %2").arg (s.bank, s.name);
}

QString chordLabel (const KeySettings& k)
{
    switch (k.chordMode)
    {
        case 1: return QString ("Harmonizer %1").arg (harmonies()[(size_t) std::clamp (k.harmony, 0, (int) harmonies().size() - 1)].name);
        case 2: return QString ("Chord Set %1").arg (chordSets()[(size_t) std::clamp (k.chordSet, 0, (int) chordSets().size() - 1)].name);
        case 4: return QString ("User %1").arg (k.userBank + 1);
        case 3: return k.customChord < (int) customChords().size() ? QString ("Custom : %1").arg (customChords()[(size_t) k.customChord].name)
                                                                   : QString ("Custom : ?");
        default: return QString ("Chords off");
    }
}

} // namespace music

KeyboardView::KeyboardView (const session::State& st, const music::KeySettings& k, QWidget* parent)
    : QWidget (parent), state (st), keys (k)
{
    setAttribute (Qt::WA_OpaquePaintEvent);          // OPT1 : il remplit tout son cadre : rien a redessiner derriere
    tick.setInterval (40);
    connect (&tick, &QTimer::timeout, this, [this]
    {
        // Allumages du pattern termines : on rafraichit
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (auto it = flashes.begin(); it != flashes.end();)
            if (it.value() <= now)
                it = flashes.erase (it);
            else
                ++it;
        if (isVisible() && look() != drawn)          // OPT1
            update();
    });
    tick.start();
}

void KeyboardView::setActive (int note, bool on)
{
    if (on)
        held.insert (note);
    else
        held.remove (note);
    update();
}

void KeyboardView::flash (int note, int ms)
{
    flashes[note] = std::max (flashes.value (note), QDateTime::currentMSecsSinceEpoch() + std::max (60, ms));
    update();
}

QList<int> KeyboardView::activeNotes() const
{
    QList<int> out = held.values();
    for (auto it = flashes.begin(); it != flashes.end(); ++it)
        if (! out.contains (it.key()))
            out << it.key();
    return out;
}

int KeyboardView::firstNote() const
{
    return std::clamp (12 * state.octave.load(), 0, 127 - 12 * kOctaves);   // une octave sous celle jouee
}

QRectF KeyboardView::keyRect (int note) const
{
    const int first = firstNote();
    const int whites = 7 * kOctaves + 1;
    const double w = width() / (double) whites, h = height() - kTop;
    auto whiteIndex = [] (int n)                     // rang de la touche blanche
    {
        static const int idx[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        return (n / 12) * 7 + idx[n % 12];
    };
    const int wi = whiteIndex (note) - whiteIndex (first);
    if (! music::isBlack (note))
        return { wi * w, (double) kTop, w, h };
    return { (wi + 1) * w - w * 0.32, (double) kTop, w * 0.64, h * 0.6 };
}

namespace music { bool isBlackKey (int n); }

int KeyboardView::noteAt (const QPointF& p) const
{
    const int first = firstNote(), last = first + 12 * kOctaves;
    for (int n = first; n <= last; ++n)              // noires d'abord (dessus)
        if (music::isBlackKey (n) && keyRect (n).contains (p))
            return n;
    for (int n = first; n <= last; ++n)
        if (! music::isBlackKey (n) && keyRect (n).contains (p))
            return n;
    return -1;
}

namespace music {
bool isBlackKey (int n) { return isBlack (n); }
}

KeyboardView::Look KeyboardView::look() const
{
    Look l;
    l.color = session::groupColor (state.group);
    l.active = activeNotes();
    QList<int>& active = l.active;
    QList<int>& soft = l.soft;
    const ArpLights arp = arpLights ? arpLights() : ArpLights();
    for (int n : arp.keys)                           // touche MIDI donnee a l'Arp : tenue, mais c'est lui qui joue
        if (! flashes.contains (n))
            active.removeAll (n);
    for (int n : arp.sounding)
        if (! active.contains (n))
            active << n;
    for (int n : arp.held)
        if (! active.contains (n) && ! soft.contains (n))
            soft << n;
    std::sort (active.begin(), active.end());        // (l'ordre d'un QSet change tout seul)
    std::sort (soft.begin(), soft.end());
    l.named = arp.held.isEmpty() ? active : arp.held;   // les notes tenues : le nom ne change pas a chaque pas de l'Arp
    l.arp = arp.on;
    l.colorScale = colorScale;
    l.first = firstNote();
    l.sound = state.sound;
    l.root = keys.root;
    for (int n = 0; n < 12 && keys.scale != 0; ++n)
        if (music::inScale (n, keys))
            l.scale |= 1u << n;
    static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    l.keys = QString ("%1 %2   |   %3").arg (roots[keys.root]).arg (music::scaleLabel (keys.scale)).arg (music::chordLabel (keys));
    l.labels = keyLabels;
    return l;
}

void KeyboardView::paintEvent (QPaintEvent*)
{
    ++paints;
    drawn = look();
    const QColor color = drawn.color;
    const QList<int>& active = drawn.active;
    const QList<int>& soft = drawn.soft;
    const QList<int>& named = drawn.named;
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    g.fillRect (rect(), QColor (16, 16, 20));
    double nameX = 10;
    if (drawn.arp)
    {
        const QRectF badge (10, (kTop - 4) / 2.0 - 10, 40, 20);
        g.setPen (Qt::NoPen);
        g.setBrush (color);
        g.drawRoundedRect (badge, 4, 4);
        QFont bf = font();
        bf.setPixelSize (12);
        bf.setBold (true);
        g.setFont (bf);
        g.setPen (QColor (15, 15, 15));
        g.drawText (badge, Qt::AlignCenter, QStringLiteral ("ARP"));
        nameX = badge.right() + 10;
    }

    // En haut : l'accord ou les notes jouees, en grand ; a droite : gamme et accords
    QFont big = font();
    big.setPixelSize (28);
    big.setBold (true);
    g.setFont (big);
    g.setPen (color);
    g.drawText (QRectF (nameX, 0, width() * 0.55 + 10 - nameX, kTop - 4), Qt::AlignVCenter | Qt::AlignLeft,
                named.isEmpty() ? QStringLiteral ("—") : music::chordName (named));
    QFont small = font();
    small.setPixelSize (12);
    g.setFont (small);
    g.setPen (QColor (150, 150, 160));
    // E1 (24/12) : le numero du son a une place fixe (les chiffres n'ont pas tous la meme largeur) : rien ne bouge en le changeant
    const QString before = "   |   SND ";
    int digits = 0;
    for (int d = 0; d < 10; ++d)
        digits = std::max (digits, g.fontMetrics().horizontalAdvance (QString (2, QChar ('0' + d))));
    const double numberX = width() - 10 - digits, beforeX = numberX - g.fontMetrics().horizontalAdvance (before);
    g.drawText (QRectF (numberX, 0, digits + 4, kTop - 4), Qt::AlignVCenter | Qt::AlignLeft, QString ("%1").arg (drawn.sound, 2, 10, QChar ('0')));
    g.drawText (QRectF (beforeX, 0, numberX - beforeX + 4, kTop - 4), Qt::AlignVCenter | Qt::AlignLeft, before);
    g.drawText (QRectF (width() * 0.35, 0, beforeX - width() * 0.35, kTop - 4), Qt::AlignVCenter | Qt::AlignRight, drawn.keys);

    // Touches : blanches puis noires ; gamme teintee, tonique marquee, notes jouees allumees
    const int first = drawn.first, last = first + 12 * kOctaves;
    for (const bool black : { false, true })
        for (int n = first; n <= last; ++n)
        {
            if (music::isBlackKey (n) != black)
                continue;
            const QRectF r = keyRect (n).adjusted (1, 0, -1, -1);
            QColor fill = black ? QColor (34, 34, 40) : QColor (232, 232, 236);
            const bool scaleNote = (drawn.scale >> (n % 12)) & 1u;
            if (scaleNote && colorScale)
                fill = black ? color.darker (220) : color.lighter (185);   // dans la gamme (Color)
            if (active.contains (n))
                fill = color;                         // jouee
            const bool isSoft = soft.contains (n);    // tenue, l'Arp la joue : a moitie, avec un bord de couleur
            if (isSoft)
                fill = black ? color.darker (190) : color.lighter (150);
            g.setPen (isSoft ? QPen (color, 2) : QPen (QColor (10, 10, 12)));
            g.setBrush (fill);
            g.drawRoundedRect (r, 3, 3);
            if (scaleNote && (n - keys.root) % 12 != 0 && ! active.contains (n))   // Color ou non : les points restent
            {   // touches classiques : la gamme en petits points
                g.setPen (Qt::NoPen);
                g.setBrush (color.darker (black ? 100 : 130));
                const double d = std::min (r.width() * 0.22, 6.0);
                g.drawEllipse (QPointF (r.center().x(), r.bottom() - (black ? 10 : 24)), d / 2, d / 2);
            }
            if ((n - keys.root) % 12 == 0)            // tonique : point
            {
                g.setPen (Qt::NoPen);
                g.setBrush (active.contains (n) ? QColor (15, 15, 15) : color);
                const double d = std::min (r.width() * 0.35, 9.0);
                g.drawEllipse (QPointF (r.center().x(), r.bottom() - (black ? 10 : 24)), d / 2, d / 2);
            }
            if (keyLabels.contains (n))                // lettre de l'ordinateur (PC KEYS)
            {
                g.setPen (active.contains (n) ? QColor (15, 15, 15) : black ? QColor (220, 220, 226) : QColor (40, 40, 46));
                QFont lf = font();
                lf.setPixelSize (12);
                lf.setBold (true);
                g.setFont (lf);
                // en bas des touches noires, sous les noires pour les blanches (pas de chevauchement)
                const QRectF box = black ? QRectF (r.left(), r.bottom() - 22, r.width(), 18)
                                         : QRectF (r.left(), r.top() + r.height() * 0.62, r.width(), 18);
                g.drawText (box, Qt::AlignCenter, keyLabels[n]);
                QFont sf = font();
                sf.setPixelSize (12);
                g.setFont (sf);
            }
            if (! black && n % 12 == 0)               // nom des do
            {
                g.setPen (QColor (60, 60, 66));
                g.drawText (r.adjusted (0, 0, 0, -4), Qt::AlignBottom | Qt::AlignHCenter, session::noteName (n));
            }
        }
}

void KeyboardView::mousePressEvent (QMouseEvent* e)
{
    mouseNote = noteAt (e->position());
    if (mouseNote >= 0)
        emit keyPressed (mouseNote);
}

void KeyboardView::mouseReleaseEvent (QMouseEvent*)
{
    if (mouseNote >= 0)
        emit keyReleased (mouseNote);
    mouseNote = -1;
}
