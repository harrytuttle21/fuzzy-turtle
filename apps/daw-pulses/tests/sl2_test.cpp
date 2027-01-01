// SL2 (1/01, 0.9.45) : la setlist sur la Maschine : FILE = SETLIST (bouton 1) ou FILES (bouton 2) ; PREV, NEXT (tenu 1 s pendant la
// lecture), 4D pour choisir, clic pour ouvrir a l'arret ; la vue Setlist de l'ordinateur reste fermee.
#include "harness.h"

namespace
{
bool until (const std::function<bool()>& ok, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (! ok() && t.elapsed() < ms)
        ft::wait (5);
    return ok();
}
// Ce que dit une legende allumee ou non : la couleur au milieu d'un bouton du bandeau
QRgb at (const QImage& i, int x, int y) { return i.pixel (x, y) & 0xffffff; }
}

FT_TEST_MAIN ("sl2_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString dir = tmp.path() + "/Projects";
    const QString shots = qEnvironmentVariable ("SHOT_DIR", ".");
    QDir().mkpath (dir);
    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", dir);
    w->diskList = [] { return QStringList(); };
    w->metroButton->setChecked (false);
    auto& sq = w->sequencer;
    int windows = 0;
    QTimer watch;
    QObject::connect (&watch, &QTimer::timeout, [&windows] { if (auto* m = QApplication::activeModalWidget()) { ++windows; m->close(); } });
    watch.start (20);

    const auto project = [&] (const QString& name, int bpm, bool song, const QString& important)
    {
        w->project.markSaved();
        w->project.fromApp (sq, w->state, w->bpmBox->value());
        w->project.markSaved();
        w->newProject();
        ft::giveInstruments (*w, 0);
        w->bpmBox->setValue (bpm);
        seq::Pattern p;
        p.length = 64;
        p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
        sq.setPatternAt (0, 0, p);
        seq::Scene s;
        s.used = true;
        s.name = "Verse";
        s.pattern[0] = 0;
        sq.setScene (0, s);
        if (song)
            sq.setSong ({ { 0, 8, 0 } });
        sq.setSongMode (song);
        w->state.notes.important = important;
        w->state.groupKey[0].root = 9;
        w->state.groupKey[0].scale = 2;
        w->project.name = name;
        w->project.file.clear();
        w->project.fromApp (sq, w->state, bpm);
        QString error;
        ft::check (w->project.save (dir, error), name + " enregistre " + error);
    };
    const auto ready = [&] { until ([&] { return ! w->setlistRun.opening; }); ft::wait (750); };   // un double appui est ignore 0,7 s

    ft::section ("Sans setlist : FILE ouvre FILES, comme avant ; SETLIST dit quoi faire");
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeFile && ! w->titlesPage() && ! w->fileItems.isEmpty(), "FILES");
    ft::press (*w, "screen_1");
    ft::check (w->titlesPage(), "bouton 1 : SETLIST");
    ft::screens (*w).save (shots + "/sl2_vide.png");
    for (const char* b : { "screen_5", "screen_6", "nav_click", "nav_down", "nav_left", "nav_right" })
        ft::press (*w, b);
    ft::check (w->titlesPage() && windows == 0, "aucun bouton n'ouvre quoi que ce soit");
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModeNone, "BACK : ecran normal");

    const QStringList names { "INTRO", "ORBIT", "SIGNAL", "LANDER", "AIRLOCK", "NEBULA", "RETURN", "UN-NOM-TRES-LONG-DE-24-L", "ZENITH" };
    int bpm = 118;
    for (const QString& n : names)
        project (n, bpm += 2, n != "LANDER", n == "ORBIT" ? QString::fromUtf8 ("Le groupe A joue la MC-101, attendre le batteur après le premier refrain") : QString());
    w->project.markSaved();
    w->setlistCreate ("Concert 12 January");
    for (const QString& n : names)
        w->setlist.add (dir + "/" + n + ".fuzzy");
    w->setlist.add (dir + "/PERDU.fuzzy");
    w->setlistChanged();
    w->setlistDock->hide();
    w->openProjectFile (dir + "/INTRO.fuzzy/project.json", true);
    ft::wait (100);
    ft::check (! w->setlistDock->isVisible(), "la vue Setlist est fermee sur l'ordinateur");

    ft::section ("FILE : la setlist ; titre ouvert, suivant");
    const int view = w->currentView();
    ft::press (*w, "file");
    ft::check (w->titlesPage() && w->currentView() == view, "FILE : SETLIST d'abord, l'ordinateur ne change pas de vue");
    ft::check (w->setlist.at == 0 && w->setlistRun.next == 1 && w->setlistRun.rows.size() == 10, "les titres sont lus sans la vue de l'ordinateur");
    auto rows = w->setlistRows (false);
    ft::check (rows[0].right == "Ready" && rows[1].kind == TitleList::Kind::Next && rows[9].right == "Not found", "INTRO : Ready, ORBIT : suivant, PERDU : Not found");
    ft::screens (*w).save (shots + "/sl2_pret.png");
    fuzzy::control::Mk3Lights lights;
    w->paintFileLights (lights);

    ft::section ("A l'arret : NEXT, 4D et clic, PREV");
    ft::press (*w, "screen_6");
    ft::check (until ([&] { return w->project.name == "ORBIT"; }) && w->titlesPage() && ! w->transport->playing(), "NEXT : ORBIT, on reste sur la page, silence");
    ready();
    ft::screens (*w).save (shots + "/sl2_orbit.png");
    w->fileMove (2);
    ft::check (w->titlesSel == 3, "4D : LANDER choisi");
    ft::screens (*w).save (shots + "/sl2_choisir.png");
    w->soundKnob (1, 12);
    ft::check (w->titlesSel == 4, "encodeur 1 : pareil");
    w->soundKnob (1, -36);
    ft::check (w->titlesSel == -1, "revenu sur le titre ouvert");
    w->fileMove (-50);
    ft::check (w->titlesSel == 0, "pas avant le premier");
    w->fileMove (50);
    ft::check (w->titlesSel == 9, "pas apres le dernier");
    ft::screens (*w).save (shots + "/sl2_bas.png");
    ft::press (*w, "nav_click");
    ft::check (w->project.name == "ORBIT" && w->setlistRun.message.contains ("not found"), "un titre absent : un message, ORBIT reste");
    w->fileMove (-7);
    w->setlistRun.message.clear();
    ft::press (*w, "nav_click");
    ft::check (until ([&] { return w->project.name == "SIGNAL"; }) && w->titlesSel == -1, "clic : SIGNAL est ouvert");
    ft::press (*w, "nav_click");
    ft::press (*w, "screen_6");
    ft::check (w->project.name == "SIGNAL" && w->setlistRun.message.isEmpty(), "double appui : le 2e ne fait rien");
    ready();
    ft::press (*w, "screen_5");
    ft::check (until ([&] { return w->project.name == "ORBIT"; }), "PREV : ORBIT");
    ready();

    ft::section ("En lecture : NEXT tenu 1 s, rien d'autre ne coupe");
    ft::press (*w, "play");
    ft::check (until ([&] { return w->transport->playing(); }) && w->titlesPage(), "PLAY : la page reste");
    ft::wait (700);
    rows = w->setlistRows (false);
    ft::check (rows[1].right == "Playing" && w->liveNotesNow().total > 0, "Playing, la barre avance");
    ft::screens (*w).save (shots + "/sl2_joue.png");
    ft::press (*w, "screen_6", 200);
    ft::check (w->transport->playing() && w->project.name == "ORBIT" && w->setlistRun.message.contains ("hold NEXT"), "appui court : un message, ca joue");
    ft::screens (*w).save (shots + "/sl2_court.png");
    ft::press (*w, "screen_5");
    w->fileMove (2);
    ft::press (*w, "nav_click");
    ft::check (w->transport->playing() && w->project.name == "ORBIT", "PREV et le clic non plus");
    w->fileMove (-2);
    ft::button (*w, "screen_6", true);
    ft::wait (600);
    ft::screens (*w).save (shots + "/sl2_tenu.png");
    ft::check (w->titlesHoldTimer.isActive() && w->transport->playing(), "0,6 s : pas encore");
    ft::press (*w, "mixer");
    ft::wait (700);
    ft::button (*w, "screen_6", false);
    ft::check (w->transport->playing() && w->project.name == "ORBIT" && ! w->titlesHoldTimer.isActive(), "une autre page entre-temps : NEXT est oublie");
    while (w->maschineMode != MainWindow::ModeNone)
        w->setMaschineMode (MainWindow::ModeNone);
    ft::press (*w, "file");
    ft::check (w->titlesPage(), "FILE : SETLIST");
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeNone, "2e appui : on sort");
    ft::press (*w, "file");
    ft::button (*w, "screen_6", true);
    ft::check (until ([&] { return w->project.name == "SIGNAL"; }, 1600) && ! w->transport->playing(), "1 s : la musique s'arrete, SIGNAL s'ouvre");
    ft::wait (1300);
    ft::button (*w, "screen_6", false);
    ft::check (w->project.name == "SIGNAL" && ! w->transport->playing(), "le doigt reste, puis se leve : rien de plus");
    rows = w->setlistRows (false);
    ft::check (rows[1].right == "Played" && w->titlesPage() && windows == 0, "ORBIT : Played ; aucune fenetre");

    ft::section ("Changement de scene : garde a part, sans question");
    ready();
    w->state.groupVolume[0] = 71;
    ft::press (*w, "screen_6");
    ft::check (until ([&] { return w->project.name == "LANDER"; }) && windows == 0 && QFileInfo::exists (dir + "/SIGNAL.fuzzy/stage/project.json"), "LANDER ; le volume de SIGNAL est dans stage");
    ready();
    ft::check (w->liveNotesNow().total < 0, "LANDER n'a pas de Song : pas de barre");
    ft::screens (*w).save (shots + "/sl2_lander.png");

    ft::section ("Dernier titre, nom long");
    w->fileMove (4);
    ft::wait (700);
    ft::press (*w, "nav_click");
    until ([&] { return w->project.name.startsWith ("UN-NOM"); });
    ready();
    ft::wait (700);
    ft::screens (*w).save (shots + "/sl2_long.png");
    ft::press (*w, "screen_6");
    until ([&] { return w->project.name == "ZENITH"; });
    ready();
    ft::check (w->setlistRun.next == -1, "PERDU est absent : ZENITH est le dernier");
    ft::press (*w, "screen_6");
    ft::check (w->project.name == "ZENITH" && w->setlistRun.message == "Last title", "NEXT : Last title");
    w->setlistRun.messageUntil = 0;
    ft::wait (2100);
    ft::screens (*w).save (shots + "/sl2_dernier.png");

    ft::section ("FILES, la derniere page choisie, debranchee");
    ft::press (*w, "screen_2");
    ft::check (! w->titlesPage() && ! w->fileItems.isEmpty(), "bouton 2 : FILES");
    ft::screens (*w).save (shots + "/sl2_files.png");
    ft::press (*w, "screen_7");
    ft::press (*w, "file");
    ft::check (w->maschineMode == MainWindow::ModeFile && ! w->titlesPage(), "FILE rouvre la derniere page choisie");
    ft::press (*w, "screen_1");
    ft::check (w->titlesPage(), "SETLIST");

    ft::section ("Un projet hors de la liste, pas enregistre : la question est sur la Maschine");
    project ("BROUILLON", 90, false, "");
    w->setlist.place = 2;
    w->bpmBox->setValue (91);
    ft::press (*w, "screen_2");
    ft::press (*w, "screen_1");
    ft::check (w->setlist.at == -1, "BROUILLON n'est pas dans la liste");
    ft::screens (*w).save (shots + "/sl2_hors.png");
    ft::press (*w, "screen_6");
    ft::check (! w->fileAsk.isEmpty() && w->project.name == "BROUILLON" && windows == 0, "NEXT : la question, sans fenetre sur l'ordinateur");
    ft::screens (*w).save (shots + "/sl2_question.png");
    ft::press (*w, "screen_1");
    ft::press (*w, "nav_click");
    ft::press (*w, "nav_down");
    ft::check (! w->fileAsk.isEmpty() && w->project.name == "BROUILLON", "les autres boutons attendent la reponse");
    ft::press (*w, "screen_6");
    ft::check (w->fileAsk.isEmpty() && w->project.name == "BROUILLON" && w->titlesPage(), "6 CANCEL : rien n'a change");
    ft::press (*w, "screen_6");
    ft::press (*w, "screen_5");
    ft::check (until ([&] { return w->setlist.at >= 0; }) && windows == 0 && Project::summary (dir + "/BROUILLON.fuzzy/project.json").bpm == 91, "5 SAVE : enregistre (91), puis " + w->project.name);
    ready();
    w->openProjectFile (dir + "/BROUILLON.fuzzy/project.json", true);
    w->bpmBox->setValue (99);
    ft::press (*w, "screen_6");
    ft::press (*w, "screen_8");
    ft::check (until ([&] { return w->setlist.at >= 0; }) && windows == 0 && Project::summary (dir + "/BROUILLON.fuzzy/project.json").bpm == 91, "8 DON'T SAVE : 91 reste");
    ready();

    ft::section ("Maschine debranchee pendant l'appui");
    ft::press (*w, "play");
    until ([&] { return w->transport->playing(); });
    const QString open = w->project.name;
    ft::button (*w, "screen_6", true);
    w->maschineUnplugged();
    ft::wait (1200);
    ft::check (w->project.name == open && w->transport->playing(), "la musique continue");
    w->stopPressed();
    w->project.markSaved();
    w->project.fromApp (sq, w->state, w->bpmBox->value());
    w->project.markSaved();
})
