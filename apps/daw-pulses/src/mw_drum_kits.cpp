// Fuzzy John DAW Pulses — fenetre principale : exporter un groupe en kit de batterie (Drums 2c2, 22/12).
// Un kit = un dossier de ~/Music/Fuzzy Kits : « 01 Kick.wav »... (un son par pad), roles.txt et kit.json (les reglages
// des sons, choix 3a : volume, pan, pitch, cutoff, mode...), remis par loadKit. Un kit sans kit.json se charge comme
// avant (volume, pan... des pads gardes). Le pilote lit les sons et ignore les deux autres fichiers. Licence : GPLv3.
#include "main_window_local.h"

#include "drums_view.h"

namespace
{
constexpr int kVolume = 100, kPan = 64, kPitch = 64, kCutoff = 90;   // un son neuf (SoundCopy)

// Liens et coupures entre les pads du kit (Closed HH coupe Open HH) : numeros de pads
QJsonArray padsIn (const std::array<std::uint64_t, 4>& mask, int g)
{
    QJsonArray out;
    for (int p = 1; p <= 16; ++p)
        if (const int i = session::State::index (g, p); mask[(size_t) i / 64] >> (i % 64) & 1)
            out.append (p);
    return out;
}

std::array<std::uint64_t, 4> maskOf (const QJsonArray& pads, int g)
{
    std::array<std::uint64_t, 4> m {};
    for (const auto& v : pads)
        if (const int p = v.toInt(); p >= 1 && p <= 16)
        {
            const int i = session::State::index (g, p);
            m[(size_t) i / 64] |= std::uint64_t (1) << (i % 64);
        }
    return m;
}
}

QString MainWindow::kitName (const QString& text)
{
    QString out;
    for (const QChar c : text)
        out += c.unicode() < 32 || QString ("/\\:*?\"<>|").contains (c) ? QChar (' ') : c;
    out = out.simplified().left (60);
    while (out.startsWith ('.'))
        out.remove (0, 1);
    while (out.endsWith ('.') || out.endsWith (' '))
        out.chop (1);
    return out.trimmed();
}

void MainWindow::exportKit()
{
    const int g = state.group;
    const QString base = kitsDir();
    if (! folderReady (base, tr ("Export Drum Kit")))
        return;
    QString start = kitName (state.groupLabel[(size_t) g]);
    if (start.isEmpty())
        start = tr ("My Kit");
    if (QDir (base + "/" + start).exists())          // premier nom libre
        for (int n = 2; n < 1000; ++n)
            if (! QDir (QString ("%1/%2 %3").arg (base, start).arg (n)).exists())
            {
                start += QString (" %1").arg (n);
                break;
            }
    QString name = start;
    for (;;)
    {
        bool ok = false;
        name = kitName (QInputDialog::getText (this, tr ("Export Drum Kit"), tr ("Name of the kit (group %1, folder %2):").arg (groupName (g), folderShown (base)),
                                               QLineEdit::Normal, name, &ok));
        if (! ok)
            return;
        if (name.isEmpty())
            continue;
        if (! QDir (base + "/" + name).exists())
            break;
        // jamais remplace : d'autres projets jouent peut-etre ses sons
        QMessageBox::information (this, tr ("Export Drum Kit"), tr ("The kit \"%1\" already exists. Choose another name.").arg (name));
    }
    // T1 (25/12) : Drums Roles eteint et pas de kit charge : on demande, au lieu d'ecrire les noms des sons sans le dire
    bool drumRoles = false;
    if (const auto& gp = state.groupPads[(size_t) g]; ! gp.roles && gp.roleNames.isEmpty())
    {
        QMessageBox box (QMessageBox::Question, tr ("Export Drum Kit"), tr ("Drums Roles is off for group %1. Which names should the kit keep?").arg (groupName (g)), QMessageBox::Cancel, this);
        box.setInformativeText (tr ("Drum roles (01 Kick, 02 Snare...): the drum styles find their sounds.\nSound names: for a grid of samples that is not a drum kit."));
        auto* yes = box.addButton (tr ("Drum Roles"), QMessageBox::AcceptRole);
        auto* names = box.addButton (tr ("Sound Names"), QMessageBox::ActionRole);
        box.setDefaultButton (yes);
        box.exec();
        if (box.clickedButton() != yes && box.clickedButton() != names)
            return;
        drumRoles = box.clickedButton() == yes;
    }
    QStringList skipped;
    QString error;
    const QString folder = exportKitTo (base, name, skipped, error, drumRoles);
    if (folder.isEmpty())
    {
        QMessageBox::warning (this, tr ("Export Drum Kit"), error + (skipped.isEmpty() ? QString() : "\n\n" + skipped.join ("\n")));
        return;
    }
    toast (QString ("KIT %1 EXPORTED").arg (name.toUpper()));
    statusBar()->showMessage (tr ("Kit exported: %1").arg (QDir::toNativeSeparators (folder)), 6000);
    if (! skipped.isEmpty())
        QMessageBox::information (this, tr ("Export Drum Kit"),
                                  tr ("The kit \"%1\" is ready. These pads have no sound file to copy, they stay empty in the kit:").arg (name)
                                      + "\n\n" + skipped.join ("\n"));
}

QString MainWindow::exportKitTo (const QString& base, const QString& name, QStringList& skipped, QString& error, bool drumRoles)
{
    const int g = state.group;
    const QString target = base + "/" + name, part = base + "/." + name + ".part";
    if (QDir (target).exists())
    {
        error = tr ("The kit \"%1\" already exists.").arg (name);
        return {};
    }
    struct Sound { int pad; QString from, to; };
    std::vector<Sound> sounds;
    QJsonObject settings;
    static const QRegularExpression number ("^\\d{1,2}[\\s._-]+");
    for (int p = 1; p <= 16; ++p)
    {
        const size_t i = (size_t) state.index (g, p);
        const QString sample = state.samples[i], shown = QString ("%1 %2").arg (p, 2, 10, QChar ('0')).arg (padName (g, p));
        if (sample.isEmpty())
        {
            if (state.effSynth (g, p) > 0)
                skipped << shown + tr (" (synth)");
            continue;
        }
        const bool plugin = sample.endsWith (".fzplugin", Qt::CaseInsensitive);
        if (plugin || session::isInstrumentPath (sample))
        {
            skipped << shown + (plugin ? tr (" (plugin)") : tr (" (instrument)"));
            continue;
        }
        if (! QFileInfo (sample).isFile())
        {
            skipped << shown + tr (" (file not found)");
            continue;
        }
        const SoundCopy s = takeSound (g, p);
        QString title = kitName (s.label.isEmpty() ? QFileInfo (state.sourceFile (i)).completeBaseName() : s.label);   // ED1 : sans « _edit »
        title.remove (number);                       // « 03 Closed HH » d'un autre kit : le numero du pad le remplace
        const QString to = QString ("%1%2.%3").arg (p, 2, 10, QChar ('0')).arg (title.isEmpty() ? QString() : " " + title, QFileInfo (sample).suffix());
        sounds.push_back ({ p, sample, to });
        QJsonObject o { { "mode", s.mode }, { "release", s.release }, { "volume", s.volume }, { "pan", s.pan }, { "pitch", s.pitch },
                        { "cutoff", s.cutoff }, { "reverse", s.reverse }, { "polyphony", s.poly },
                        { "loop", QJsonObject { { "start", s.loopStart }, { "end", s.loopEnd } } },
                        { "links", padsIn (s.links, g) }, { "cuts", padsIn (s.cuts, g) } };
        if (! s.label.isEmpty())
            o["label"] = s.label;
        o["color"] = s.color.isValid() ? s.color.name() : QString();
        settings[QString::number (p)] = o;
    }
    if (sounds.empty())
    {
        error = tr ("This group has no sound file to export.");
        return {};
    }
    // Tout est prepare a cote, puis le dossier prend son nom : jamais de kit a moitie fait dans la liste
    QDir (part).removeRecursively();
    const auto fail = [&] (const QString& what)
    {
        QDir (part).removeRecursively();
        error = tr ("Cannot write %1").arg (QDir::toNativeSeparators (what));
        return QString();
    };
    if (! QDir().mkpath (part))
        return fail (part);
    for (const Sound& s : sounds)
        if (! QFile::copy (s.from, part + "/" + s.to))
            return fail (part + "/" + s.to);
    const auto write = [&] (const QString& file, const QByteArray& data)
    {
        QSaveFile f (part + "/" + file);
        return f.open (QIODevice::WriteOnly) && f.write (data) == data.size() && f.commit();
    };
    QString roles = QString ("# %1 - roles of the pads: number, then name\n").arg (name);
    const QStringList& own = state.groupPads[(size_t) state.group].roleNames;
    for (const Sound& s : sounds)                    // ce que montre la grille : les roles, ou les noms des sons ;
    {                                                // Song 2a : les roles d'un kit charge, meme caches (les styles en ont besoin)
        QString kept = own.value (s.pad - 1);
        if (kept.isEmpty() && drumRoles)
            kept = drumsRole (s.pad);
        if (kept.isEmpty())
            kept = drumsRowName (s.pad, false);
        roles += QString ("%1 %2\n").arg (s.pad, 2, 10, QChar ('0')).arg (kept.remove (number));
    }
    if (! write ("roles.txt", roles.toUtf8()))
        return fail (part + "/roles.txt");
    const QJsonObject doc { { "format", "fuzzy-kit" }, { "version", 1 }, { "sounds", settings } };
    if (! write ("kit.json", QJsonDocument (doc).toJson (QJsonDocument::Indented)))
        return fail (part + "/kit.json");
    if (! QDir().rename (part, target))
        return fail (target);
    return target;
}

QString MainWindow::kitSettingsError (const QString& folder)
{
    QFile f (folder + "/kit.json");
    if (! f.exists())
        return {};
    if (! f.open (QIODevice::ReadOnly))
        return tr ("access refused");
    const QByteArray data = f.read (1 << 20);
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson (data, &e);
    if (e.error != QJsonParseError::NoError)
        return tr ("line %1: %2").arg (data.left (e.offset).count ('\n') + 1).arg (e.errorString());
    if (doc.object()["format"].toString() != "fuzzy-kit")
        return tr ("\"format\": \"fuzzy-kit\" is missing");
    return {};
}

QStringList MainWindow::ownKits()
{
    QStringList out;
    for (const QString& k : listKits())
        if (QFileInfo (k).absolutePath() == QDir::cleanPath (kitsDir()))
            out << k;
    return out;
}

void MainWindow::deleteKit()
{
    const QStringList kits = ownKits();
    if (kits.isEmpty())
    {
        QMessageBox::information (this, tr ("Delete Drum Kit"), tr ("There is no kit in %1. The kits that come with the application cannot be deleted.").arg (folderShown (kitsDir())));
        return;
    }
    QStringList names;
    for (const QString& k : kits)
        names << QFileInfo (k).fileName();
    bool ok = false;
    const QString name = QInputDialog::getItem (this, tr ("Delete Drum Kit"), tr ("Kit of %1 to delete:").arg (folderShown (kitsDir())), names, 0, false, &ok);
    const int at = (int) names.indexOf (name);
    if (! ok || at < 0)
        return;
    QStringList users;                               // groupes du projet ouvert qui jouent ses sons
    for (int g = 0; g < kGroups; ++g)
        for (int p = 1; p <= 16; ++p)
            if (state.sourceFile ((size_t) state.index (g, p)).startsWith (kits[at] + "/"))
            {
                users << groupName (g);
                break;
            }
    QMessageBox box (QMessageBox::Warning, tr ("Delete Drum Kit"), tr ("Move the kit \"%1\" to the trash?").arg (name), QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setInformativeText ((users.isEmpty() ? QString() : tr ("This project plays it (group %1).").arg (users.join (", ")) + "\n")
                            + tr ("Every project that uses this kit loses its sounds."));
    box.setDefaultButton (QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
        return;
    if (! QFile::moveToTrash (kits[at]))             // jamais efface pour de bon
    {
        QMessageBox::warning (this, tr ("Delete Drum Kit"), tr ("The kit could not be moved to the trash. Nothing was deleted.\n%1").arg (QDir::toNativeSeparators (kits[at])));
        return;
    }
    toast (QString ("KIT %1 DELETED").arg (name.toUpper()));
}

QStringList MainWindow::kitOrder (const QString& folder)
{
    QFile f (folder + "/kit.json");
    if (folder.isEmpty() || ! f.open (QIODevice::ReadOnly))
        return {};
    const QJsonObject doc = QJsonDocument::fromJson (f.read (1 << 20)).object();
    const QJsonArray pads = doc["format"].toString() == "fuzzy-kit" ? doc["pads"].toArray() : QJsonArray();
    QStringList out;
    bool any = false;
    for (int p = 0; p < 16 && ! pads.isEmpty(); ++p)
    {
        const QString name = QFileInfo (pads.at (p).toString()).fileName();   // jamais hors du dossier
        out << (! name.isEmpty() && QFileInfo (folder + "/" + name).isFile() ? name : QString());
        any = any || ! out.last().isEmpty();
    }
    return any ? out : QStringList();
}

QJsonObject MainWindow::kitSettings (const QString& folder)
{
    QFile f (folder + "/kit.json");
    if (folder.isEmpty() || ! f.open (QIODevice::ReadOnly))
        return {};
    const QJsonObject doc = QJsonDocument::fromJson (f.read (1 << 20)).object();
    return doc["format"].toString() == "fuzzy-kit" ? doc["sounds"].toObject() : QJsonObject();
}

void MainWindow::applyKitSettings (int g, const QJsonObject& now, const QJsonObject& before)
{
    for (int p = 1; p <= 16; ++p)
    {
        const size_t i = (size_t) state.index (g, p);
        const QString key = QString::number (p);
        if (const QJsonObject old = before[key].toObject(); ! old.isEmpty())
        {
            // Le kit d'avant avait pose ses reglages : ceux qui n'ont pas ete touches depuis partent avec lui
            const auto back = [&old] (auto& value, const char* what, int fresh) { if (value == old[what].toInt (fresh)) value = fresh; };
            back (state.soundVolume[i], "volume", kVolume);
            back (state.soundPan[i], "pan", kPan);
            back (state.soundPitch[i], "pitch", kPitch);
            back (state.soundCutoff[i], "cutoff", kCutoff);
            back (state.releaseMs[i], "release", 150);
            back (state.soundPoly[i], "polyphony", session::State::kPoly);
            const auto links = maskOf (old["links"].toArray(), g), cuts = maskOf (old["cuts"].toArray(), g);
            for (size_t w = 0; w < 4; ++w)
            {
                state.linkMask[i][w] = state.linkMask[i][w] & ~links[w];
                state.cutMask[i][w] = state.cutMask[i][w] & ~cuts[w];
            }
            if (const QColor c = session::colorFrom (old["color"].toString()); c.isValid() && state.soundColor[i] == c)
                state.soundColor[i] = QColor();
        }
        if (const QJsonObject o = now[key].toObject(); ! o.isEmpty() && ! state.samples[i].isEmpty())
        {
            SoundCopy s = takeSound (g, p);          // le sample vient d'etre pose par loadKit
            // seulement ce que dit kit.json : un kit peut ne donner que ses coupures (Closed HH coupe Open HH)
            const auto take = [&o] (int& value, const char* what, int lo, int hi) { value = std::clamp (o[what].toInt (value), lo, hi); };
            take (s.mode, "mode", 0, session::State::kPlayModes - 1);
            take (s.release, "release", 5, 5000);
            take (s.volume, "volume", 0, 127);
            take (s.pan, "pan", 0, 127);
            take (s.pitch, "pitch", 0, 127);
            take (s.cutoff, "cutoff", 0, 127);
            take (s.poly, "polyphony", 1, 16);
            s.reverse = o["reverse"].toBool (s.reverse);
            s.loopStart = (float) std::clamp (o["loop"].toObject()["start"].toDouble (s.loopStart), 0.0, 1.0);
            s.loopEnd = (float) std::clamp (o["loop"].toObject()["end"].toDouble (s.loopEnd), 0.0, 1.0);
            if (o.contains ("links"))
                s.links = maskOf (o["links"].toArray(), g);
            if (o.contains ("cuts"))
                s.cuts = maskOf (o["cuts"].toArray(), g);
            s.label = o["label"].toString().simplified().left (kSoundLabelMax).trimmed();
            if (o.contains ("color"))
                s.color = session::colorFrom (o["color"].toString());
            putSound (g, p, s);
        }
    }
}
