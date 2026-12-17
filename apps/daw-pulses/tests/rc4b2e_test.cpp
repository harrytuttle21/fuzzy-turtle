// RC4b2e (17/12) : mode FILE de la Maschine : parcourir les dossiers et les disques, ouvrir un projet, enregistrer
#include "harness.h"

namespace
{
QString fileName (MainWindow& w) { return w.fileItems.value (w.fileSel).label; }
QStringList names (MainWindow& w)
{
    QStringList l;
    for (const auto& i : w.fileItems)
        l << i.label;
    return l;
}
void choose (MainWindow& w, const QString& label)
{
    for (int k = 0; k < w.fileItems.size(); ++k)
        if (w.fileItems[k].label == label)
            w.fileMove (k - w.fileSel);
    ft::check (fileName (w) == label, "choisi : " + label);
}
QString makeProject (MainWindow& w, const QString& dir, const QString& name, int bpm)
{
    QDir().mkpath (dir);
    Project p;
    p.name = name;
    p.fromApp (w.sequencer, w.state, bpm);
    QString error;
    p.save (dir, error);
    return QFileInfo (p.file).absolutePath();
}
int bpmIn (const QString& folder)
{
    QFile f (folder + "/project.json");
    f.open (QIODevice::ReadOnly);
    return QJsonDocument::fromJson (f.readAll()).object()["bpm"].toInt();
}
}

int main (int argc, char** argv)
{
    QApplication app (argc, argv);
    ft::resetSettings();
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString projects = tmp.path() + "/Projects", disk = tmp.path() + "/LIVE SSD";
    auto w = ft::makeWindow();
    const QString one = makeProject (*w, projects, "ONE", 101), gig = makeProject (*w, disk + "/Sets", "GIG", 102);
    QDir().mkpath (disk + "/Sets/Vieux");
    QDir().mkpath (QDir::fromNativeSeparators (disk) + QString::fromUtf8 ("/Été"));
    QSettings().setValue ("projectsDir", projects);
    QSettings().setValue ("recentProjects", QStringList { gig + "/project.json", "/nowhere/X.fuzzy/project.json" });
    w->diskList = [disk] { return QDir (disk).exists() ? QStringList { disk } : QStringList(); };
    w->project.markSaved();
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();

    ft::section ("1. Ouvrir FILE, parcourir");
    const int view = w->currentView();
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeFile && w->currentView() == view, "FILE ouvre le mode, la vue de l'appli ne change pas");
    ft::check (names (*w).mid (0, 3) == QStringList { "GIG", "Projects folder", "LIVE SSD" } && names (*w).last() == "My folders",
               "les lieux : " + names (*w).join (", "));
    ft::screens (*w).save ("/tmp/rc4b2e_places.png");
    choose (*w, "LIVE SSD");
    ft::press (*w, "nav_right");
    ft::check (w->fileDir == disk && names (*w).size() == 2, "4D a droite : dans le disque : " + names (*w).join (", "));
    ft::screens (*w).save ("/tmp/rc4b2e_disk.png");
    choose (*w, "Sets");
    ft::press (*w, "screen_6");
    ft::check (names (*w) == QStringList { "GIG", "Vieux" } && fileName (*w) == "GIG", "LOAD sur un dossier : on y entre, projets d'abord");
    ft::press (*w, "nav_right");
    ft::check (w->maschineMode == MainWindow::ModeFile && w->bpmBox->value() != 102, "4D a droite sur un projet : rien");
    const int sound = w->state.sound;
    w->soundKnob (1, 12);
    ft::check (fileName (*w) == "Vieux" && w->state.sound == sound, "encodeur 1 : choisir");
    w->soundKnob (1, -12);
    for (int k = 2; k <= 8; ++k)
        w->soundKnob (k, 40);
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "encodeurs 2-8 : rien (pas a l'ecran)");
    ft::check (! w->modeTakesPads(), "les pads jouent toujours leur son");
    ft::press (*w, "nav_left");
    ft::check (w->fileDir == disk && fileName (*w) == "Sets", "4D a gauche : dossier du dessus, Sets reste choisi");
    ft::press (*w, "nav_left");
    ft::check (w->fileDir.isEmpty() && fileName (*w) == "LIVE SSD", "puis les lieux");
    choose (*w, "LIVE SSD");
    ft::press (*w, "nav_right");
    choose (*w, "Sets");
    ft::press (*w, "nav_right");
    ft::shift (*w, true);
    ft::press (*w, "nav_prev");
    ft::shift (*w, false);
    ft::check (w->fileDir.isEmpty(), "Shift + < : les lieux tout de suite");

    ft::section ("2. Ouvrir un projet");
    choose (*w, "GIG");
    ft::press (*w, "nav_click", 200);                // RC4b2g : clic 4D = LOAD
    ft::press (*w, "nav_click");                     // double clic : le 2e ne fait rien
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "double clic : aucune note ajoutee");
    ft::check (w->bpmBox->value() == 102 && w->project.file == gig + "/project.json" && w->maschineMode == MainWindow::ModeNone,
               "LOAD : le projet du disque est ouvert, retour a l'ecran normal");
    w->bpmBox->setValue (90);
    ft::press (*w, "file");
    ft::check (w->fileDir.isEmpty() && fileName (*w) == "GIG", "FILE rouvre la derniere liste, le projet ouvert choisi");
    choose (*w, "Projects folder");
    ft::press (*w, "nav_right");
    ft::press (*w, "screen_6");
    ft::check (w->fileAsk == one && w->bpmBox->value() == 90, "pas enregistre : question, rien n'est ouvert");
    ft::screens (*w).save ("/tmp/rc4b2e_ask.png");
    ft::press (*w, "nav_left");
    ft::press (*w, "nav_click");
    ft::press (*w, "screen_7");
    ft::check (w->fileAsk == one && w->fileDir == projects, "pendant la question : seuls 5, 6 et 8 repondent");
    ft::press (*w, "screen_6");
    ft::check (w->fileAsk.isEmpty() && w->bpmBox->value() == 90 && bpmIn (gig) == 102, "6 CANCEL (double appui sur LOAD) : rien n'est perdu");
    ft::press (*w, "screen_6");
    ft::press (*w, "screen_5", 200);
    ft::check (bpmIn (gig) == 90 && w->bpmBox->value() == 101 && w->project.file == one + "/project.json", "5 SAVE : enregistre sur le disque, puis ouvre l'autre");
    w->bpmBox->setValue (77);
    ft::press (*w, "file");
    ft::check (w->fileDir == projects && fileName (*w) == "ONE", "FILE revient dans le meme dossier");
    ft::press (*w, "screen_6");
    ft::press (*w, "screen_8", 200);
    ft::check (w->bpmBox->value() == 101 && bpmIn (one) == 101, "8 DON'T SAVE : les changements sont oublies");

    ft::section ("3. Shift + FILE, sortir, disque debranche");
    w->bpmBox->setValue (111);
    ft::shift (*w, true);
    ft::press (*w, "file", 200);
    ft::shift (*w, false);
    ft::check (bpmIn (one) == 111 && w->maschineMode == MainWindow::ModeNone, "Shift + FILE enregistre, sans ouvrir le mode");
    ft::press (*w, "file");
    ft::press (*w, "screen_7");
    ft::check (w->maschineMode == MainWindow::ModeNone, "7 CANCEL : sortir");
    ft::press (*w, "file");
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeNone, "FILE encore : sortir");
    ft::press (*w, "file");
    ft::press (*w, "keyboard");
    ft::check (w->maschineMode == MainWindow::ModeNone && w->padKeyboard, "KEYBOARD : quitte FILE et passe en Keyboard");
    ft::press (*w, "pad_mode");
    ft::press (*w, "file");
    ft::press (*w, "pattern");
    ft::check (w->maschineMode == MainWindow::ModePattern, "PATTERN depuis FILE : mode Pattern");
    ft::press (*w, "file");
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeNone, "FILE depuis PATTERN, puis sortir");
    ft::press (*w, "file");
    w->fileDir = disk + "/Sets";
    w->fileRefresh();
    QDir (disk).removeRecursively();
    ft::press (*w, "screen_6", 100);
    ft::check (w->project.file == one + "/project.json" && w->toastText.contains ("CANNOT"), "disque debranche : message, le projet ouvert reste");
    ft::screens (*w).save ("/tmp/rc4b2e_gone.png");
    w->fileRefresh();
    ft::check (! w->fileError.isEmpty(), "la liste dit pourquoi elle est vide");
    ft::press (*w, "file");
    ft::press (*w, "file");
    ft::check (w->fileDir.isEmpty() && ! names (*w).contains ("LIVE SSD"), "FILE : retour aux lieux, sans ce disque");
    return ft::finish ("rc4b2e_test");
}
