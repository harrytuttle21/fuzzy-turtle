// Fuzzy John DAW Pulses — fenetre principale : les rythmes en fichiers (Drums 3, 22/12) : .fzdrum (dossier Drum
// Patterns, dans la liste des styles, aussi sur la Maschine), export et import MIDI de batterie, et les dossiers des
// kits, des rythmes et des groupes (Settings > General). Licence : GPLv3.
#include "main_window_local.h"

#include "drum_file.h"
#include "drum_styles.h"
#include "drums_view.h"

// ------------------------------------------------------------------------------ dossiers

QString MainWindow::kitsDir()
{
    const QString own = QSettings().value ("general/kitsDir").toString();
    return own.isEmpty() ? QDir::homePath() + "/Music/Fuzzy Kits" : own;
}

QString MainWindow::drumsDir()
{
    const QString own = QSettings().value ("general/drumsDir").toString();
    return own.isEmpty() ? QDir::homePath() + "/Music/Fuzzy Drums" : own;
}

QString MainWindow::folderShown (const QString& folder)
{
    const QString home = QDir::homePath() + "/";
    return QDir::toNativeSeparators (folder.startsWith (home) ? folder.mid (home.size()) : folder);
}

bool MainWindow::folderReady (const QString& folder, const QString& title)
{
    // Le dossier de depart est cree ; un dossier choisi qui n'est plus la (disque debranche) ne l'est jamais
    const bool own = folder.startsWith (QDir::homePath() + "/Music/Fuzzy ");
    if (QDir (folder).exists() || (own && QDir().mkpath (folder)))
        return true;
    QMessageBox::warning (this, title, tr ("This folder is not there: %1\nConnect its disk, or choose another folder in Settings > General.").arg (folderShown (folder)));
    return false;
}

QString MainWindow::groupStartDir() const
{
    if (! sessionGroupDir.isEmpty() && QDir (sessionGroupDir).exists())
        return sessionGroupDir;
    if (const QString own = QSettings().value ("general/groupsDir").toString(); ! own.isEmpty() && QDir (own).exists())
        return own;
    return QSettings().value ("groupDir", Project::defaultDir()).toString();
}

// ------------------------------------------------------------------------------ la liste : styles puis rythmes

int MainWindow::drumsStyleCount() const
{
    return (int) (drumstyles::all().size() + ownDrums.size());
}

MainWindow::StyleInfo MainWindow::drumsStyleInfo (int index) const
{
    const int fixed = (int) drumstyles::all().size();
    if (index < 0 || index >= drumsStyleCount())
        return {};
    if (index < fixed)
    {
        const auto& s = drumstyles::all()[(size_t) index];
        const int length = drumstyles::make (s, 0, [] (int) { return 36; }).length;
        return { s.name, s.bpm, s.meter, length / seq::kMeters[(size_t) s.meter].steps, s.swung(), false };
    }
    const auto& r = ownDrums[(size_t) (index - fixed)];
    const int steps = seq::kMeters[(size_t) r.parts[0].meter].steps;
    return { r.name.toStdString(), r.bpm, r.parts[0].meter, (r.parts[0].length + steps - 1) / steps, r.swung(), true };
}

int MainWindow::drumsFindStyle (const std::string& base) const
{
    if (const int k = drumstyles::find (base); k >= 0)
        return k;
    for (size_t i = 0; i < ownDrums.size(); ++i)
        if (! base.empty() && ownDrums[i].name.compare (QString::fromStdString (base), Qt::CaseInsensitive) == 0)
            return (int) (drumstyles::all().size() + i);
    return -1;
}

void MainWindow::drumsReadOwn()
{
    QStringList fixed;
    for (const auto& s : drumstyles::all())
        fixed << s.name;
    ownDrums = drumfile::list (drumsDir(), fixed);
    if (! drumsStyle)
        return;
    const QSignalBlocker block (drumsStyle);
    drumsStyle->clear();
    drumsStyle->addItem (tr ("Choose a style..."), -1);
    for (int i = 0; i < drumsStyleCount(); ++i)
    {
        if (i == fixed.size())
            drumsStyle->insertSeparator (drumsStyle->count());
        drumsStyle->addItem (QString::fromStdString (drumsStyleInfo (i).name), i);
    }
    drumsStyleSel = std::clamp (drumsStyleSel, 0, drumsStyleCount() - 1);
}

seq::Pattern MainWindow::drumsMakeStyle (int index, int variant, QStringList* absent) const
{
    const int g = state.group, fixed = (int) drumstyles::all().size();
    const auto noteOf = [this, g] (int pad) { return state.padNote (g, pad); };
    if (index < fixed)
    {
        const auto& style = drumstyles::all()[(size_t) index];
        for (const auto& l : style.parts[(size_t) variant])
            if (absent && drumsPadOf (l.pad) == 0 && ! absent->contains (DrumsView::roleName (l.pad)))
                *absent << DrumsView::roleName (l.pad);
        return drumstyles::make (style, variant, noteOf, [this] (int role) { return drumsPadOf (role); });
    }
    const auto& part = ownDrums[(size_t) (index - fixed)].parts[(size_t) variant];
    seq::Pattern none;
    none.length = 0;
    return part.length == 0 ? none : drumfile::make (part, drumsLineNames(), noteOf, absent);
}

QStringList MainWindow::drumsLineNames() const
{
    QStringList out = drumsRoles (state.group);
    for (int p = 1; p <= 16; ++p)
        if (out[p - 1].isEmpty() && ! state.samples[(size_t) state.index (state.group, p)].isEmpty())
            out[p - 1] = padName (state.group, p).left (16);
    return out;
}

// ------------------------------------------------------------------------------ .fzdrum

QString MainWindow::exportDrumPatternTo (const QString& path)
{
    const int g = state.group;
    drumfile::Rhythm r;
    r.bpm = bpmBox->value();
    int variant = -1;
    const std::string base = drumsBase (&variant);
    const auto noteOf = [this, g] (int pad) { return state.padNote (g, pad); };
    for (int v = 0; v < 3; ++v)                      // « Funk B » affiche : Funk A, B et Fill ; sinon ce pattern seul
        if (const int slot = variant >= 0 ? drumsVariantSlot (base, v) : v == 0 ? drumsShownPattern() : -1; slot >= 0)
            r.parts[(size_t) v] = drumfile::fromPattern (sequencer.patternAt (g, slot), drumsLineNames(), noteOf);
    if (r.parts[0].length == 0)                      // pas de A : le premier present devient A
        for (size_t v = 1; v < 3 && r.parts[0].length == 0; ++v)
            std::swap (r.parts[0], r.parts[v]);
    if (r.parts[0].lines.empty() && r.parts[1].lines.empty() && r.parts[2].lines.empty())
        return tr ("This pattern has no notes.");
    return drumfile::write (path, drumfile::toJson (r)) ? QString() : tr ("Cannot write %1").arg (QDir::toNativeSeparators (path));
}

void MainWindow::exportDrumPattern()
{
    const QString title = tr ("Export Drum Pattern"), base = drumsDir();
    if (! folderReady (base, title))
        return;
    int variant = -1;
    const std::string style = drumsBase (&variant);
    QString name = kitName (variant >= 0 ? QString::fromStdString (style) : PatternBar::patternName (sequencer, state.group, drumsShownPattern()));
    if (name.isEmpty())
        name = tr ("My Drums");
    QString path = QFileDialog::getSaveFileName (this, title, base + "/" + name + ".fzdrum", tr ("Fuzzy drums (*.fzdrum)"));
    if (path.isEmpty())
        return;
    if (! path.endsWith (".fzdrum", Qt::CaseInsensitive))
        path += ".fzdrum";
    if (const QString error = exportDrumPatternTo (path); ! error.isEmpty())
    {
        QMessageBox::warning (this, title, error);
        return;
    }
    drumsReadOwn();
    drumsStylesRefresh();
    toast ("DRUMS " + QFileInfo (path).completeBaseName().toUpper() + " EXPORTED");
    statusBar()->showMessage (tr ("Drum pattern exported: %1").arg (QDir::toNativeSeparators (path)), 6000);
}

bool MainWindow::importDrumPatternFrom (const QString& path)
{
    const QString title = tr ("Import Drum Pattern");
    QString error;
    drumfile::read (path, error);
    if (! error.isEmpty())
    {
        QMessageBox::warning (this, title, tr ("%1: %2").arg (QFileInfo (path).fileName(), error));
        return false;
    }
    if (! folderReady (drumsDir(), title))
        return false;
    // Range dans le dossier (jamais par-dessus un autre), puis charge comme un style
    QString own = QFileInfo (path).absoluteFilePath();
    if (QFileInfo (path).canonicalPath() != QFileInfo (drumsDir()).canonicalFilePath())
    {
        const auto bytes = [] (const QString& p) { QFile f (p); return f.open (QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        const QString name = QFileInfo (path).completeBaseName();
        own = drumsDir() + "/" + name + ".fzdrum";
        for (int n = 2; QFile::exists (own) && bytes (own) != bytes (path); ++n)
            own = QString ("%1/%2 %3.fzdrum").arg (drumsDir(), name).arg (n);
        if (! QFile::exists (own) && ! QFile::copy (path, own))
        {
            QMessageBox::warning (this, title, tr ("Cannot write %1").arg (QDir::toNativeSeparators (own)));
            return false;
        }
    }
    drumsReadOwn();
    for (size_t i = 0; i < ownDrums.size(); ++i)
        if (QFileInfo (ownDrums[i].path) == QFileInfo (own))
        {
            drumsLoadStyle ((int) (drumstyles::all().size() + i));
            return true;
        }
    return false;
}

void MainWindow::importDrumPattern()
{
    const QString path = QFileDialog::getOpenFileName (this, tr ("Import Drum Pattern"),
                                                       QDir (drumsDir()).exists() ? drumsDir() : QDir::homePath(), tr ("Fuzzy drums (*.fzdrum)"));
    if (! path.isEmpty())
        importDrumPatternFrom (path);
}

// ------------------------------------------------------------------------------ MIDI

QStringList MainWindow::exportDrumMidiTo (const QString& path, bool all, QString& error)
{
    const int g = state.group;
    int variant = -1;
    const std::string base = drumsBase (&variant);
    std::vector<std::pair<QString, int>> todo;       // fichier, pattern
    if (all && variant >= 0)
    {
        const QString start = path.endsWith (".mid", Qt::CaseInsensitive) ? path.chopped (4) : path;
        for (int v = 0; v < 3; ++v)
            if (const int slot = drumsVariantSlot (base, v); slot >= 0)
                todo.push_back ({ start + QString::fromStdString (drumstyles::patternName ("", v)) + ".mid", slot });
    }
    else
        todo.push_back ({ path, drumsShownPattern() });
    std::array<int, 16> notes {};
    for (int p = 1; p <= 16; ++p)
        notes[(size_t) p - 1] = engine->drumNote (g, p);
    QStringList done;
    for (const auto& [file, slot] : todo)
    {
        const seq::Pattern p = sequencer.patternAt (g, slot);
        if (! drumfile::write (file, drumfile::toMidi (p, notes, QFileInfo (file).completeBaseName(), bpmBox->value(), state.swing.load())))
        {
            error = tr ("Cannot write %1").arg (QDir::toNativeSeparators (file));
            return done;
        }
        done << file;
    }
    return done;
}

void MainWindow::exportDrumMidi()
{
    const QString title = tr ("Export Drums as MIDI");
    if (! folderReady (drumsDir(), title))
        return;
    int variant = -1, count = 0, longest = 0;
    const std::string base = drumsBase (&variant);
    for (int v = 0; v < 3 && variant >= 0; ++v)
        count += drumsVariantSlot (base, v) >= 0;
    bool all = false;
    if (count > 1)
    {
        QMessageBox box (QMessageBox::Question, title, tr ("Export the pattern shown, or the parts of \"%1\" (A, B, Fill), one file each?").arg (QString::fromStdString (base)), QMessageBox::NoButton, this);
        auto* one = box.addButton (tr ("This pattern"), QMessageBox::AcceptRole);
        auto* parts = box.addButton (tr ("A, B and Fill"), QMessageBox::AcceptRole);
        box.addButton (QMessageBox::Cancel);
        box.setDefaultButton (parts);
        box.exec();
        if (box.clickedButton() != one && box.clickedButton() != parts)
            return;
        all = box.clickedButton() == parts;
    }
    QString name = kitName (all ? QString::fromStdString (base) : PatternBar::patternName (sequencer, state.group, drumsShownPattern()));
    if (name.isEmpty())
        name = tr ("Drums");
    const QString asked = QSettings().value ("drumMidiDir", drumsDir()).toString();
    QString path = QFileDialog::getSaveFileName (this, title, (QDir (asked).exists() ? asked : drumsDir()) + "/" + name + ".mid", tr ("MIDI files (*.mid)"),
                                                 nullptr, all ? QFileDialog::DontConfirmOverwrite : QFileDialog::Options());
    if (path.isEmpty())
        return;
    if (! path.endsWith (".mid", Qt::CaseInsensitive))
        path += ".mid";
    if (all)                                         // le Finder n'a pas pu demander : les vrais noms viennent maintenant
    {
        QStringList there;
        for (int v = 0; v < 3; ++v)
            if (const QString f = path.chopped (4) + QString::fromStdString (drumstyles::patternName ("", v)) + ".mid"; drumsVariantSlot (base, v) >= 0 && QFile::exists (f))
                there << QFileInfo (f).fileName();
        if (! there.isEmpty() && QMessageBox::question (this, title, tr ("Replace these files?\n%1").arg (there.join ("\n"))) != QMessageBox::Yes)
            return;
    }
    QSettings().setValue ("drumMidiDir", QFileInfo (path).absolutePath());
    QString error;
    const QStringList files = exportDrumMidiTo (path, all, error);
    if (! error.isEmpty())
    {
        QMessageBox::warning (this, title, error);
        return;
    }
    for (int v = 0; v < 3; ++v)
        if (const int slot = all ? drumsVariantSlot (base, v) : drumsShownPattern(); slot >= 0)
            longest = std::max (longest, sequencer.patternAt (state.group, slot).length);
    toast (QString ("MIDI: %1 FILE%2 EXPORTED").arg (files.size()).arg (files.size() > 1 ? "S" : ""));
    statusBar()->showMessage (tr ("MIDI exported: %1").arg (QDir::toNativeSeparators (files.join (", ")))
                              + (longest > 128 ? tr (". Longer than 128 steps: too long for a clip of an MC-101 / MC-707") : QString()), 9000);
}

void MainWindow::importDrumMidi (const midi::File& file, const QString& name)
{
    const int g = state.group;
    int slot = -1;
    for (int i = 0; i < seq::kPatternSlots && slot < 0; ++i)
        if (! sequencer.hasPattern (g, i))
            slot = i;
    if (slot < 0)
    {
        toast ("NO ROOM: 1 FREE PATTERN NEEDED");
        return;
    }
    const QStringList roles = drumsRoles (g);
    QStringList absent;
    midi::Placed placed;
    const seq::Pattern p = midi::drums (file, [&] (int note)
    {
        int pad = 0;
        for (int k = 1; k <= 16 && pad == 0; ++k)    // la note de ce pad (celle de l'export), sinon le role voisin
            if (engine->drumNote (g, k) == note)
                pad = k;
        const int role = drumfile::roleOfNote (note);
        if (pad == 0 && role > 0)
            pad = drumsPadOf (role);
        if (pad == 0)
            if (const QString what = role > 0 ? DrumsView::roleName (role) : tr ("note %1").arg (note); ! absent.contains (what))
                absent << what;
        return pad;
    }, [this, g] (int pad) { return state.padNote (g, pad); }, placed);
    if (placed.notes == 0)
    {
        QMessageBox::information (this, tr ("Import MIDI"), tr ("No drum note of this file has a sound in this kit."));
        return;
    }
    rememberPatterns (g, tr ("Import MIDI"));
    sequencer.setPatternAt (g, slot, p);
    sequencer.setPatternName (g, slot, name.simplified().left (16).trimmed().toStdString());
    drumsChoose (slot);
    drumsStylesRefresh();
    showPatternState();
    refreshAll();
    toast (QString ("MIDI: %1 NOTES").arg (placed.notes));
    statusBar()->showMessage (tr ("MIDI: %1 note(s) in a new pattern, %2").arg (placed.notes).arg (seq::kMeters[(size_t) p.meter].name)
                              + (absent.isEmpty() ? QString() : tr (". Not in this kit: %1").arg (absent.join (", ")))
                              + (placed.skipped && absent.isEmpty() ? tr (". %1 left out (beyond 256 steps)").arg (placed.skipped) : QString()), 9000);
}
