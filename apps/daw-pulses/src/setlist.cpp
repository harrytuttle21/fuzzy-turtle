// Fuzzy DAW Pulses — Setlist : voir setlist.h. Licence : GPLv3.
#include "setlist.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace
{
QString tell (const char* text) { return QCoreApplication::translate ("Setlist", text); }

bool inside (const QString& path, const QString& dir)
{
    return QDir::cleanPath (path).startsWith (QDir::cleanPath (dir) + "/", Qt::CaseInsensitive);
}
}

bool Setlist::Title::found() const { return QFileInfo::exists (file()); }

QStringList Setlist::names (const QString& projectsDir)
{
    QStringList out;
    for (const QString& f : QDir (dirFor (projectsDir)).entryList ({ "*.fzsetlist" }, QDir::Files, QDir::Name | QDir::IgnoreCase))
        out << f.chopped (10);
    return out;
}

QString Setlist::cleanName (const QString& raw)
{
    QString out;
    for (const QChar c : raw.simplified())
        if (c.isPrint() && ! QStringLiteral ("/\\:*?\"<>|").contains (c))
            out += c;
    while (out.startsWith ('.'))
        out.remove (0, 1);
    return out.left (40).trimmed();
}

bool Setlist::load (const QString& path, const QString& projectsDir, QString& error)
{
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly))
    {
        error = tell ("Cannot open %1").arg (path);
        return false;
    }
    const QJsonObject o = QJsonDocument::fromJson (f.readAll()).object();
    if (o["format"].toString() != "fuzzy-setlist")
    {
        error = tell ("Not a Fuzzy setlist: %1").arg (path);
        return false;
    }
    *this = {};
    file = path;
    name = QFileInfo (path).completeBaseName();
    for (const auto& v : o["titles"].toArray())
    {
        const QJsonObject t = v.toObject();
        const QString p = t["path"].toString();
        if (p.isEmpty())
            continue;
        Title title { t["name"].toString (QFileInfo (p).completeBaseName()), QDir::cleanPath (QDir (projectsDir).filePath (p)) };
        // Range ailleurs sur cet ordinateur : le meme nom dans le dossier des projets
        if (const QString here = QDir::cleanPath (projectsDir + "/" + QFileInfo (p).fileName()); ! title.found() && QFileInfo::exists (here + "/project.json"))
            title.folder = here;
        titles.push_back (title);
    }
    return true;
}

bool Setlist::save (const QString& projectsDir, QString& error) const
{
    QJsonArray list;
    for (const Title& t : titles)
        list.append (QJsonObject { { "name", t.name }, { "path", inside (t.folder, projectsDir) ? QDir (projectsDir).relativeFilePath (t.folder) : t.folder } });
    QDir().mkpath (QFileInfo (file).absolutePath());
    QSaveFile out (file);
    if (! out.open (QIODevice::WriteOnly)
        || out.write (QJsonDocument (QJsonObject { { "format", "fuzzy-setlist" }, { "version", 1 }, { "titles", list } }).toJson()) < 0 || ! out.commit())
    {
        error = tell ("Cannot write %1").arg (file);
        return false;
    }
    return true;
}

void Setlist::add (const QString& folder)
{
    titles.push_back ({ QFileInfo (folder).completeBaseName(), QDir::cleanPath (folder) });
}

void Setlist::remove (int i)
{
    if (i < 0 || i >= (int) titles.size())
        return;
    titles.erase (titles.begin() + i);
    if (at == i)                                      // le titre ouvert n'est plus dans la liste : NEXT ouvre celui qui prend sa place
    {
        at = -1;
        place = i;
    }
    else if (at > i)
        --at;
    else if (at < 0 && place > i)
        --place;
}

void Setlist::move (int from, int to)
{
    const int n = (int) titles.size();
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return;
    const Title t = titles[(size_t) from];
    titles.erase (titles.begin() + from);
    titles.insert (titles.begin() + to, t);
    if (at == from)
        at = to;
    else if (at >= 0)
        at += (from < at ? -1 : 0) + (to <= at - (from < at ? 1 : 0) ? 1 : 0);
}

int Setlist::next() const
{
    for (int i = std::max (0, at >= 0 ? at + 1 : place); i < (int) titles.size(); ++i)
        if (titles[(size_t) i].found())
            return i;
    return -1;
}

int Setlist::previous() const
{
    for (int i = std::min ((int) titles.size(), at >= 0 ? at : place) - 1; i >= 0; --i)
        if (titles[(size_t) i].found())
            return i;
    return -1;
}

int Setlist::indexOf (const QString& projectFile) const
{
    if (projectFile.isEmpty())
        return -1;
    const QString want = QDir::cleanPath (projectFile);
    const auto same = [&want] (const Title& t) { return QDir::cleanPath (t.file()).compare (want, Qt::CaseInsensitive) == 0; };
    if (at >= 0 && at < (int) titles.size() && same (titles[(size_t) at]))
        return at;
    for (int i = 0; i < (int) titles.size(); ++i)
        if (same (titles[(size_t) i]))
            return i;
    return -1;
}

// ------------------------------------------------------------------------------ changements faits sur scene

QDateTime Setlist::stageDate (const QString& folder)
{
    const QFileInfo f (stageDir (folder) + "/project.json");
    return f.exists() ? f.lastModified() : QDateTime();
}

bool Setlist::keepStage (const QString& folder, QString& error)
{
    const QString stage = stageDir (folder), target = folder + "/project.json";
    QFile in (stage + "/project.json");
    if (! in.open (QIODevice::ReadOnly))
    {
        error = tell ("Cannot open %1").arg (in.fileName());
        return false;
    }
    const QByteArray text = in.readAll();
    in.close();
    // Les reglages des plugins d'abord, le projet en dernier : un arret au milieu laisse un projet lisible
    const QDir from (stage + "/plugins");
    QDir().mkpath (folder + "/plugins");
    for (const QString& f : from.entryList (QDir::Files))
    {
        QFile p (from.filePath (f));
        QSaveFile out (folder + "/plugins/" + f);
        if (! p.open (QIODevice::ReadOnly) || ! out.open (QIODevice::WriteOnly) || out.write (p.readAll()) < 0 || ! out.commit())
        {
            error = tell ("Cannot write %1").arg (out.fileName());
            return false;
        }
    }
    QFile::remove (folder + "/project.bak.json");     // comme un enregistrement
    QFile::copy (target, folder + "/project.bak.json");
    QSaveFile out (target);
    if (! out.open (QIODevice::WriteOnly) || out.write (text) < 0 || ! out.commit())
    {
        error = tell ("Cannot write %1").arg (target);
        return false;
    }
    dropStage (folder);
    return true;
}

bool Setlist::dropStage (const QString& folder)
{
    const QString stage = stageDir (folder);
    return folder.endsWith (".fuzzy", Qt::CaseInsensitive) && QFileInfo::exists (stage) && QDir (stage).removeRecursively();
}

// ------------------------------------------------------------------------------ un projet change de nom (NOM1)

namespace
{
bool samePlace (const QString& a, const QString& b) { return QDir::cleanPath (a).compare (QDir::cleanPath (b), Qt::CaseInsensitive) == 0; }
}

bool Setlist::folderMoved (const QString& from, const QString& to)
{
    bool any = false;
    for (Title& t : titles)
        if (samePlace (t.folder, from))
        {
            t.folder = QDir::cleanPath (to);
            t.name = QFileInfo (to).completeBaseName();
            any = true;
        }
    return any;
}

void Setlist::folderMovedEverywhere (const QString& projectsDir, const QString& from, const QString& to)
{
    for (const QString& n : names (projectsDir))
    {
        QFile f (fileFor (projectsDir, n));
        if (! f.open (QIODevice::ReadOnly))
            continue;
        QJsonObject o = QJsonDocument::fromJson (f.readAll()).object();
        f.close();
        QJsonArray list = o["titles"].toArray();
        bool any = false;
        for (int i = 0; i < list.size(); ++i)        // les autres titres restent ecrits comme ils etaient
        {
            QJsonObject t = list[i].toObject();
            if (! samePlace (QDir (projectsDir).filePath (t["path"].toString()), from))
                continue;
            t["path"] = inside (to, projectsDir) ? QDir (projectsDir).relativeFilePath (to) : to;
            t["name"] = QFileInfo (to).completeBaseName();
            list[i] = t;
            any = true;
        }
        if (! any)
            continue;
        o["titles"] = list;
        QSaveFile out (f.fileName());
        if (out.open (QIODevice::WriteOnly) && out.write (QJsonDocument (o).toJson()) >= 0)
            out.commit();
    }
}
