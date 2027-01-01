// Fuzzy John DAW Pulses — fenetre principale : mode FILE de la Maschine (RC4b2e, choix 2 du 17/12) : ouvrir un
// projet sans toucher l'ordinateur. Ecran gauche : les lieux (projets recents, dossier Projects, disques externes,
// dossier personnel), puis le contenu d'un dossier ; ecran droit : le projet ouvert et les boutons.
// 4D tourne / encodeur 1 : choisir ; clic : LOAD (RC4b2g) ; 4D droite : entrer ; 4D gauche ou < : remonter ; Shift + < : les lieux.
// SL2 : bouton 1 SETLIST (mw_maschine_setlist.cpp), bouton 2 FILES : cette page.
// Shift + FILE : enregistrer. Memes gestes que le pilote (mk3_live.py). Licence : GPLv3.
#include "maschine_draw.h"
#include "maschine_text.h"
#include <QStorageInfo>
#include <filesystem>

using namespace maschinedraw;
using maschinetext::plain, maschinetext::shortText;

namespace
{
constexpr int kRows = 9, kRecents = 5;

QString sameName (const QString& path) { return QDir::cleanPath (path).normalized (QString::NormalizationForm_C); }

bool isProject (const QString& folder) { return QFile::exists (folder + "/project.json"); }
}

QStringList MainWindow::mountedDisks()
{
    QStringList out;
    for (const QStorageInfo& v : QStorageInfo::mountedVolumes())
    {
        const QString root = v.rootPath();
        if (v.isValid() && v.isReady() && ! root.section ('/', -1).startsWith ("com.apple")
            && (root.startsWith ("/Volumes/") || root.startsWith ("/media/") || root.startsWith ("/run/media/") || root.startsWith ("/mnt/")))
            out << root;
    }
    out.sort (Qt::CaseInsensitive);
    return out;
}

// ------------------------------------------------------------------------------ la liste

QList<MainWindow::FileItem> MainWindow::filePlaces() const
{
    QList<FileItem> out;
    auto add = [&out] (FileKind kind, const QString& label, const QString& path, const QString& info)
    {
        for (const FileItem& i : std::as_const (out))
            if (sameName (i.path) == sameName (path))
                return;
        if (! path.isEmpty() && (kind == FileProject ? isProject (path) : QFileInfo (path).isDir()))
            out << FileItem { kind, label, QDir::cleanPath (path), info };
    };
    QSettings s;
    QStringList recents = s.value ("recentProjects").toStringList();
    if (recents.isEmpty())
        recents << s.value ("lastProject").toString();
    for (const QString& file : std::as_const (recents))
        if (out.size() < kRecents && ! file.isEmpty())
            add (FileProject, QFileInfo (QFileInfo (file).absolutePath()).completeBaseName(), QFileInfo (file).absolutePath(), "recent");
    add (FilePlace, "Projects folder", projectsDir(), "folder");
    for (const QString& d : diskList())
        add (FilePlace, QDir (d).dirName() == "mmcblk0p1" ? QString ("SD card") : QDir (d).dirName(), d, "disk");   // RC4b2f : carte SD de la Maschine+
    add (FilePlace, "Driver projects", Project::repoDir(), "folder");
    add (FilePlace, "My folders", QDir::homePath(), "folder");
    return out;
}

void MainWindow::fileRefresh (const QString& select)
{
    fileError.clear();
    fileItems.clear();
    if (! fileDir.isEmpty())
    {
        std::error_code ec;                          // QDir ne dit pas pourquoi un dossier est vide
        std::filesystem::directory_iterator probe (std::filesystem::path (fileDir.toStdU16String()), ec);
        if (ec)
            fileError = QFileInfo (fileDir).exists() ? "Cannot read this folder (macOS rights?)" : "Folder or disk not found";
        const QDir dir (fileDir);
        QStringList folders;
        for (const QString& name : dir.entryList (QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase | QDir::LocaleAware))
            if (name.endsWith (".fuzzy", Qt::CaseInsensitive))
            {
                if (isProject (dir.filePath (name)))   // les projets d'abord
                    fileItems << FileItem { FileProject, name.left (name.size() - 6), dir.filePath (name), {} };
            }
            else if (! name.endsWith (".app"))
                folders << name;
        for (const QString& name : std::as_const (folders))
            fileItems << FileItem { FileFolder, name, dir.filePath (name), "folder" };
    }
    else
        fileItems = filePlaces();
    fileSel = std::clamp (fileSel, 0, std::max (0, (int) fileItems.size() - 1));
    for (int k = 0; k < fileItems.size() && ! select.isEmpty(); ++k)
        if (sameName (fileItems[k].path) == sameName (select))
        {
            fileSel = k;
            break;
        }
}

void MainWindow::fileMove (int n)
{
    if (titlesPage())                                   // SL2
    {
        titlesMove (n);
        return;
    }
    if (fileAsk.isEmpty() && ! fileItems.isEmpty() && n != 0)
        fileSel = std::clamp (fileSel + n, 0, (int) fileItems.size() - 1);
    refreshMaschine();
}

void MainWindow::fileEnter()
{
    if (const FileItem item = fileItems.value (fileSel); item.kind != FileProject && ! item.path.isEmpty())
    {
        fileDir = item.path;
        fileSel = 0;
        fileRefresh();
    }
}

void MainWindow::fileBack (bool places)
{
    if (fileDir.isEmpty())
        return;
    // Dossier du dessus ; depuis le haut d'un lieu (dossier Projects, disque...) : la liste des lieux
    const QString came = fileDir;
    bool top = false, inside = false;
    for (const FileItem& p : filePlaces())
        if (p.kind == FilePlace)
        {
            top |= sameName (p.path) == sameName (came);
            inside |= sameName (came).startsWith (sameName (p.path) + "/");
        }
    fileDir = places || top || ! inside ? QString() : QFileInfo (came).absolutePath();
    fileSel = 0;
    fileRefresh (came);
}

// ------------------------------------------------------------------------------ boutons

void MainWindow::filePressed()
{
    if (maschineShift)                               // Shift + FILE : enregistrer, depuis n'importe quel mode
    {
        fileSave();
        return;
    }
    if (maschineMode == ModeFile)
    {
        setMaschineMode (ModeNone, true);
        return;
    }
    fileAsk.clear();
    fileKnobAcc = 0;
    filesPage = filesWanted || setlist.file.isEmpty();   // SL2 : une setlist est ouverte : sa page d'abord
    setMaschineMode (ModeFile);
    titlesShow (filesPage);
}

bool MainWindow::fileSave()
{
    if (project.file.isEmpty())                      // jamais enregistre : la fenetre Save As de l'ordinateur
        toast ("SAVE: choose the name on the computer");
    const bool ok = saveProject();
    toast (ok ? "SAVED: " + plain (project.name) : QString ("NOT SAVED"));
    if (maschineMode == ModeFile)
        fileRefresh (fileItems.value (fileSel).path);
    refreshMaschine();
    return ok;
}

void MainWindow::fileLoad (const QString& folder)
{
    fileAsk.clear();
    if (! openProjectFile (folder + "/project.json", true))
    {
        toast ("CANNOT READ THIS PROJECT");
        refreshMaschine();
        return;
    }
    setMaschineMode (ModeNone, true);
    fileLoadedMs = QDateTime::currentMSecsSinceEpoch();
    const int missing = (int) missingFiles().size();
    toast ("LOADED: " + plain (project.name) + (missing > 0 ? QString ("  (%1 file%2 missing)").arg (missing).arg (missing > 1 ? "s" : "") : QString()));
    if (missing > 0)                                 // la liste s'ouvre sur l'ordinateur, sans bloquer
        QTimer::singleShot (0, this, [this] { offerMissingFiles (false); });
    refreshMaschine();
}

bool MainWindow::fileModeButton (const QString& name)
{
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (! fileAsk.isEmpty())                         // projet pas enregistre : 5 SAVE, 6 CANCEL, 8 DON'T SAVE
    {                                                // (6 = la place de LOAD : un double appui ne perd rien)
        const QString folder = fileAsk;
        const auto go = [this, &folder] { titlesPage() ? titlesOpen (fileAskTitle, true) : fileLoad (folder); };   // SL2
        if (name == "screen_5")
        {
            if (fileSave())
                go();
        }
        else if (name == "screen_6")
            fileAsk.clear();
        else if (name == "screen_8")
            go();
    }
    else if (name == "screen_1" || name == "screen_2")   // SL2
    {
        filesWanted = name == "screen_2";
        titlesShow (filesWanted);
    }
    else if (titlesPage())
        titlesButton (name);
    else if (name == "nav_up" || name == "nav_down")
        fileMove (name == "nav_down" ? 1 : -1);
    else if (name == "nav_click")                    // RC4b2g : clic = LOAD (la question, elle, ignore le clic)
        return fileModeButton ("screen_6");
    else if (name == "nav_right")                    // sur un projet : rien
        fileEnter();
    else if (name == "nav_left" || name == "nav_prev")
        fileBack (name == "nav_prev" && maschineShift);
    else if (name == "screen_5")
        fileSave();
    else if (name == "screen_7")
        setMaschineMode (ModeNone, true);
    else if (name == "screen_6")
    {
        const FileItem item = fileItems.value (fileSel);
        if (item.path.isEmpty())
            toast ("Nothing to open here");
        else if (item.kind != FileProject)
            fileEnter();
        else if (project.modified (sequencer, state, bpmBox->value()))
            fileAsk = item.path;
        else
            fileLoad (item.path);
    }
    refreshMaschine();
    return true;
}

bool MainWindow::fileKnob (int index, int delta)
{
    if (maschineMode != ModeFile)
        return false;
    if (index == 0)                                  // encodeur 1 : choisir ; les autres : rien (pas a l'ecran)
    {
        fileKnobAcc += delta;
        const int n = fileKnobAcc / 12;
        fileKnobAcc %= 12;
        if (n)
            fileMove (n);
    }
    return true;
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintFileLights (fc::Mk3Lights& l) const
{
    const bool ask = ! fileAsk.isEmpty();
    l.setButton ("file", fc::Shade::Bright);
    l.setButton ("pattern", fc::Shade::Dim);
    l.setButton ("scene", fc::Shade::Dim);
    l.setButton ("screen_1", ask ? fc::Shade::Off : titlesPage() ? fc::Shade::Bright : fc::Shade::Dim);   // SL2
    l.setButton ("screen_2", ask ? fc::Shade::Off : titlesPage() ? fc::Shade::Dim : fc::Shade::Bright);
    if (titlesPage() && ! ask)
    {
        paintSetLights (l);
        return;
    }
    l.setButton ("nav_prev", ask || titlesPage() || fileDir.isEmpty() ? fc::Shade::Off : fc::Shade::Dim);
    l.setButton ("screen_5", fc::Shade::Dim);
    l.setButton ("screen_6", fc::Shade::Dim);
    l.setButton ("screen_7", ask ? fc::Shade::Off : fc::Shade::Dim);
    l.setButton ("screen_8", ask ? fc::Shade::Dim : fc::Shade::Off);
}

void MainWindow::paintFileLeft (fc::Canvas& c, const QColor& acc) const
{
    if (titlesPage())                                   // SL2
    {
        paintSetLeft (c, acc);
        return;
    }
    const int projects = (int) std::count_if (fileItems.begin(), fileItems.end(), [] (const FileItem& i) { return i.kind == FileProject; });
    const QString place = plain (fileDir.isEmpty() ? QString ("Places") : fileDir == QDir::homePath() ? QString ("My folders") : QDir (fileDir).dirName());
    const QString count = QString ("%1 project%2").arg (projects).arg (projects == 1 ? "" : "s");
    if (fileAsk.isEmpty())                           // SL2 : un nom long passe avant le nombre de projets
        bar (c, shortText (place, 28), place.size() <= 15 ? count : QString(), { "SETLIST", "FILES", "", "" }, 2, acc);
    else
        header (c, "FILE  " + shortText (place, 34), count, acc);
    if (! fileError.isEmpty())
        c.text (12, 40, fileError.toStdString(), fc::Rgb { 240, 100, 100 });
    else if (fileItems.isEmpty())
        c.text (12, 40, "No project and no folder here.", fc::kWhite);
    const QString open = project.file.isEmpty() ? QString() : sameName (QFileInfo (project.file).absolutePath());
    const int top = std::max (0, std::min (fileSel - kRows / 2, (int) fileItems.size() - kRows));
    for (int k = 0; k < kRows && top + k < fileItems.size(); ++k)
    {
        const FileItem& item = fileItems[top + k];
        const int y = 31 + k * 22;
        const bool chosen = top + k == fileSel;
        if (chosen)
            c.fillRect (4, y - 1, 472, 21, rgb (acc));
        const fc::Rgb ink = chosen ? fc::kBlack : fc::kWhite, soft = chosen ? fc::kBlack : kSoft;
        if (item.kind != FileProject)                // petit dossier
        {
            c.fillRect (12, y + 3, 8, 3, soft);
            c.fillRect (12, y + 5, 17, 10, soft);
        }
        else if (sameName (item.path) == open)       // le projet ouvert
            c.text (14, y + 1, ">", chosen ? fc::kBlack : fc::Rgb { 60, 230, 110 });
        c.text (36, y + 1, shortText (plain (item.label), 44).toStdString(), ink);
        const std::string info = item.info.toStdString();
        c.text (468 - fc::Canvas::textWidth (info), y + 1, info, soft);
    }
    c.text (8, 234, "4D wheel / encoder 1: choose. 4D click: LOAD / open", kSoft);
    c.text (8, 252, "4D left or < : folder above. Shift + < : places, disks", kSoft);
}

void MainWindow::paintFileRight (fc::Canvas& c, const QColor& acc) const
{
    const FileItem item = fileItems.value (fileSel);
    const bool ask = ! fileAsk.isEmpty();
    if (titlesPage() && ! ask)                          // SL2
    {
        paintSetRight (c, acc);
        return;
    }
    const QString run = transport->playing() ? "PLAYING" : "STOPPED";
    const QStringList keys = ask ? QStringList { "SAVE", "CANCEL", "", "DON'T SAVE" }
                                 : QStringList { "SAVE", item.kind == FileProject || item.path.isEmpty() ? "LOAD" : "OPEN", "CANCEL", "" };
    statusLine (c, bar (c, "OPEN PROJECT", run, keys, 0, acc), "OPEN PROJECT", run);   // RC5a1
    const QString name = plain (project.name);
    c.text (12, 58, shortText (name, 28).toStdString(), fc::kWhite, 2);
    c.text (12, 94, project.file.isEmpty() ? "never saved" : ask || projectModified ? "not saved" : "everything is saved",
            project.file.isEmpty() || ask || projectModified ? kAmber : fc::Rgb { 60, 230, 110 });
    if (! project.file.isEmpty())
    {
        QString where = QFileInfo (QFileInfo (project.file).absolutePath()).absolutePath();
        if (where.startsWith (QDir::homePath() + "/"))
            where = "~" + where.mid (QDir::homePath().size());
        where = plain (where);
        c.text (12, 112, ("in " + (where.size() <= 54 ? where : ".." + where.right (52))).toStdString(), kSoft);
    }
    if (ask)
    {
        c.fillRect (12, 138, 456, 84, fc::Rgb { 14, 14, 20 });
        c.frameRect (12, 138, 456, 84, rgb (acc), 2);
        centered (c, 12, 456, 152, "Save the changes before opening", fc::kWhite);
        centered (c, 12, 456, 174, shortText (plain (QFileInfo (fileAsk).completeBaseName()), 50) + " ?", rgb (acc));
        centered (c, 12, 456, 198, "5 SAVE    6 CANCEL    8 DON'T SAVE", kSoft);
    }
    else
    {
        c.text (12, 146, "LOAD: open the chosen project (the music stops).", kSoft);
        c.text (12, 164, "SAVE: save the open project where it is.", kSoft);
        c.text (12, 182, "Shift + FILE: save, from any mode.", kSoft);
        c.text (12, 200, "CANCEL or FILE: leave.", kSoft);
    }
    if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s
    {
        c.fillRect (0, 244, 480, 28, fc::Rgb { 30, 30, 38 });
        c.text (8, 250, toastText.left (58).toStdString(), rgb (acc));
    }
}
