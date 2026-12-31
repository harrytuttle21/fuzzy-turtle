// SL1 (31/12, 0.9.37) : vue Setlist : enchainer les titres (3a), NEXT tenu 1 s en lecture (4a), changements de scene gardes a part
// sans question (5a), le titre attend PLAY (6a), les notes dans la meme vue ; ranger, verifier, Keep / Discard.
#include "harness.h"
#include "plugins.h"

#include <QJsonDocument>

namespace
{
QByteArray bytes (const QString& f)
{
    QFile in (f);
    return in.open (QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}
void put (const QString& f, const QByteArray& b)
{
    QDir().mkpath (QFileInfo (f).absolutePath());
    QFile out (f);
    if (out.open (QIODevice::WriteOnly))
        out.write (b);
}
QJsonObject json (const QString& f) { return QJsonDocument::fromJson (bytes (f)).object(); }
void mouse (QWidget* v, QEvent::Type t, QPointF p, Qt::MouseButtons held = Qt::LeftButton)
{
    QMouseEvent e (t, p, v->mapToGlobal (p), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, t == QEvent::MouseButtonRelease ? Qt::NoButton : held, {});
    QApplication::sendEvent (v, &e);
}
void click (QWidget* v, QPointF p)
{
    mouse (v, QEvent::MouseButtonPress, p);
    mouse (v, QEvent::MouseButtonRelease, p);
}
void click (QWidget* v) { click (v, QRectF (v->rect()).center()); }
bool until (const std::function<bool()>& ok, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (! ok() && t.elapsed() < ms)
        ft::wait (5);
    return ok();
}
}

FT_TEST_MAIN ("sl1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString dir = tmp.path() + "/Projects";
    QDir().mkpath (dir);
    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", dir);
    w->metroButton->setChecked (false);
    auto& sq = w->sequencer;
    auto* v = w->setlistView;
    // Une fenetre qui s'ouvre pendant un enchainement : interdit (elle est notee, et fermee)
    int windows = 0;
    QTimer watch;
    QObject::connect (&watch, &QTimer::timeout, [&windows] { if (auto* m = QApplication::activeModalWidget()) { ++windows; m->close(); } });
    watch.start (20);

    ft::section ("Les projets du test");
    const auto project = [&] (const QString& name, int bpm, int rows, bool song, const QString& important)
    {
        w->project.markSaved();
        w->project.fromApp (sq, w->state, w->bpmBox->value());
        w->project.markSaved();
        w->newProject();
        ft::giveInstruments (*w, 0);
        w->bpmBox->setValue (bpm);
        seq::Pattern p;
        p.length = rows;
        p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
        sq.setPatternAt (0, 0, p);
        sq.setPatternAt (0, 1, p);
        for (int i = 0; i < 2; ++i)
        {
            seq::Scene s;
            s.used = true;
            s.name = i ? "Fin" : "Debut";
            s.pattern[0] = i;
            sq.setScene (i, s);
        }
        if (song)
            sq.setSong ({ { 0, 2, 0 }, { 1, 1, 3 } });
        sq.setSongMode (song);
        w->state.notes.important = important;
        w->state.notes.notes = "Ligne 1\nLigne 2\nLigne 3\nLigne 4";
        w->state.groupKey[0].root = 9;
        w->state.groupKey[0].scale = 2;
        w->project.name = name;
        w->project.file.clear();
        w->project.fromApp (sq, w->state, bpm);
        QString error;
        ft::check (w->project.save (dir, error), name + " enregistre " + error);
        return dir + "/" + name + ".fuzzy";
    };
    const QString one = project ("ONE", 240, 32, true, "Partir au clic");
    const double seconds = sq.songBars().rows.back() / 4.0 * 60 / 240;
    const QString two = project ("TWO", 120, 16, false, "Le groupe A joue la MC-101");
    const QString three = project ("THREE", 100, 16, true, "");
    const auto s1 = Project::summary (one + "/project.json"), s2 = Project::summary (two + "/project.json");
    ft::check (s1.ok && s1.bpm == 240 && std::abs (s1.seconds - seconds) < 0.001 && s1.keys[0] == "A Minor" && s1.important == "Partir au clic",
               QString ("resume de ONE sans l'ouvrir : %1 s (l'appli : %2), %3").arg (s1.seconds).arg (seconds).arg (s1.keys[0]));
    ft::check (s2.ok && s2.seconds < 0, "TWO : pas de song, pas de duree");

    ft::section ("La vue : fermee au depart, menu View > Setlist, creer une liste");
    ft::check (! w->setlistDock->isVisible(), "fermee au depart");
    QAction* menu = nullptr;
    for (auto* a : w->findChildren<QAction*>())
        if (a->text() == "Setlist" && a->shortcut() == QKeySequence ("Ctrl+Shift+E"))
            menu = a;
    ft::check (menu != nullptr, "menu View > Setlist, Cmd+Maj+E");
    if (menu)
        menu->trigger();
    ft::wait (200);
    ft::check (w->setlistDock->isVisible() && v->newButton->isVisible() && ! v->nextButton->isVisible(), "sans setlist : un bouton pour en creer une");
    v->grab().save ("sl1_vide.png");
    ft::check (w->setlistCreate ("  Concert 12/01  ") && w->setlist.name == "Concert 1201" && v->editing(), "nom sans signe interdit ; on est dans Edit");
    for (const QString& f : { two, one, dir + "/PERDU.fuzzy", three })
        w->setlist.add (f);
    w->setlistChanged();
    const QString file = dir + "/Setlists/Concert 1201.fzsetlist";
    ft::check (json (file)["titles"].toArray().size() == 4 && json (file)["titles"].toArray()[0].toObject()["path"].toString() == "TWO.fuzzy", "enregistree, chemins relatifs");

    ft::section ("Ranger : tirer un titre, l'enlever");
    w->setlistDock->setFloating (true);
    w->setlistDock->resize (1280, 800);
    ft::wait (300);
    auto* list = v->list;
    ft::check (list->rows.size() == 4 && list->rows[2].trouble == TitleList::Trouble::NotFound, "4 lignes, PERDU : Not found");
    v->grab().save ("sl1_edit.png");
    const auto at = [&] (int i) { return QPointF (120, list->rowRect (i).center().y()); };
    mouse (list, QEvent::MouseButtonPress, at (1));
    mouse (list, QEvent::MouseMove, at (0));
    mouse (list, QEvent::MouseButtonRelease, at (0));
    ft::wait (30);
    ft::check (w->setlist.titles[0].name == "ONE" && w->setlist.titles[1].name == "TWO" && json (file)["titles"].toArray()[0].toObject()["name"].toString() == "ONE", "ONE tire en premier, enregistre");
    ft::check (w->setlist.at == 3, QString ("THREE, ouvert, est reconnu dans la liste (%1)").arg (w->setlist.at));
    w->setlist.move (3, 0);
    ft::check (w->setlist.at == 0 && w->setlist.titles[0].name == "THREE", "le titre ouvert suit quand on le deplace");
    w->setlist.move (1, 2);
    ft::check (w->setlist.at == 0 && w->setlist.titles[2].name == "ONE", "deux autres echanges : il ne bouge pas");
    w->setlist.move (2, 1);
    w->setlist.move (0, 3);
    ft::check (w->setlist.at == 3 && w->setlist.titles[0].name == "ONE" && w->setlist.titles[1].name == "TWO", "retour a ONE, TWO, PERDU, THREE");
    w->setlistChanged();

    ft::section ("Enchainer a l'arret : un clic ; le titre attend PLAY, au debut");
    click (v->editButton);
    ft::wait (50);
    ft::check (! v->editing() && v->nextButton->isVisible() && ! v->nextButton->isEnabled(), "THREE est le dernier : NEXT est eteint");
    click (list, at (0));
    ft::check (until ([&] { return w->project.name == "ONE"; }) && w->bpmBox->value() == 240 && ! w->transport->playing(), "clic sur ONE : ouvert, silence");
    ft::check (until ([&] { return ! w->setlistRun.opening; }) && w->setlistRun.fresh && w->setlist.at == 0, "pret, il attend PLAY");
    ft::check (v->nextButton->isEnabled() && ! v->nextButton->holds(), "NEXT : un clic suffit a l'arret");
    ft::check (v->notes->isVisible() && list->isVisible() && v->notes->now.important == "Partir au clic", "les notes et la liste dans la meme vue");
    ft::wait (100);
    v->grab().save ("sl1_pret.png");

    ft::section ("En lecture : NEXT court ne coupe rien ; tenu 1 s : TWO");
    click (v->playButton);
    ft::check (until ([&] { return w->transport->playing(); }) && v->nextButton->holds(), "PLAY ; NEXT demande maintenant un appui long");
    until ([&] { return sq.songPlayRow() > 20; });
    ft::check (v->notes->line() >= 0 && v->notes->now.total > 0.1, "les notes avancent avec le morceau");
    v->grab().save ("sl1_joue.png");
    click (v->nextButton);
    ft::wait (60);
    ft::check (w->transport->playing() && w->project.name == "ONE" && w->setlistRun.message.contains ("hold NEXT"), "appui court : ca joue toujours, un message");
    click (list, at (1));
    ft::check (w->transport->playing() && w->project.name == "ONE", "un clic dans la liste non plus");
    click (v->prevButton);
    ft::check (w->transport->playing() && w->project.name == "ONE", "PREV non plus");
    // Jouer n'est pas modifier : pattern choisi, groupe coupe, octave, mode Pads
    sq.selectPattern (1, 3, true);
    sq.setGroupOff (2, ! sq.groupOff (2));
    w->state.groupMute[3] = true;
    w->state.groupKey[0].octave = 5;
    w->state.groupPads[0].mode = 1;
    mouse (v->nextButton, QEvent::MouseButtonPress, { 40, 20 });
    ft::wait (600);
    ft::check (w->transport->playing() && w->project.name == "ONE", "0,6 s : pas encore");
    ft::check (until ([&] { return w->project.name == "TWO"; }, 1500) && ! w->transport->playing(), "1 s : la musique s'arrete, TWO s'ouvre");
    mouse (v->nextButton, QEvent::MouseButtonRelease, { 40, 20 });
    ft::check (w->project.name == "TWO" && windows == 0, "le doigt se leve : rien de plus ; aucune fenetre");
    ft::check (! QFileInfo::exists (one + "/stage"), "ONE : seulement joue : rien n'est garde a part");
    ft::check (w->setlist.titles[0].played && list->rows[0].kind == TitleList::Kind::Played && list->rows[1].kind == TitleList::Kind::Current, "ONE : Played");
    ft::check (w->setlistRun.next == 3 && list->rows[3].kind == TitleList::Kind::Next, "PERDU n'est pas la : le suivant est THREE");
    ft::check (sq.songCursorRow() == 0, "debut du morceau");

    ft::section ("Changements de scene : gardes a part, sans question ; le projet ne bouge pas");
    const QByteArray before = bytes (two + "/project.json");
    w->state.groupVolume[0] = 71;
    ft::check (w->project.modified (sq, w->state, w->bpmBox->value()), "volume change dans TWO");
    click (v->nextButton);
    ft::check (until ([&] { return w->project.name == "THREE"; }) && windows == 0, "NEXT : THREE, aucune question");
    ft::check (bytes (two + "/project.json") == before, "TWO : le projet est intact, octet par octet");
    ft::check (json (two + "/stage/project.json")["groups"].toObject()["A"].toObject()["volume"].toInt() == 71, "le nouveau volume est dans TWO.fuzzy/stage");
    ft::check (json (two + "/stage/project.json")["groups"].toObject()["A"].toObject()["key"] == json (two + "/project.json")["groups"].toObject()["A"].toObject()["key"], "ce que jouer change n'y est pas");
    ft::wait (60);
    ft::check (list->rows[1].changed && list->rows[1].right == "Changed on stage", "TWO : Changed on stage");
    ft::check (! v->nextButton->isEnabled() && v->nextButton->under == "last title", "dernier titre");
    click (v->prevButton);
    ft::check (until ([&] { return w->project.name == "TWO"; }) && w->state.groupVolume[0] == 100, "PREV : TWO se rouvre comme repete (100)");

    ft::section ("Plugins : avancement, un plugin absent, reglages touches sur scene");
    const auto ours = plugins::instruments();
    const QString synth = plugins::newSound (ours[0]), other = plugins::newSound (ours[0]);
    until ([&] { return ! w->setlistRun.opening; });
    w->state.samples[(size_t) w->state.index (0, 5)] = synth;
    w->state.fxPath[0][1] = plugins::newSound (plugins::builtIn()[0]);
    w->state.samples[(size_t) w->state.index (1, 1)] = other;
    w->engine->process.kill();                       // (sans moteur : les fichiers sont copies tels quels)
    w->engine->process.waitForFinished();
    windows = 0;
    w->saveProject();
    w->engine->process.start ("sleep", { "600" });
    w->engine->process.waitForStarted (2000);
    ft::check (QFile::exists (two + "/plugins/A-05.fzplugin") && QFile::exists (two + "/plugins/FX-A-2.fzplugin"), "TWO enregistre avec 2 synthes et un effet");
    click (v->prevButton);
    ft::check (until ([&] { return w->project.name == "ONE"; }), "ONE");
    until ([&] { return ! w->setlistRun.opening; });
    windows = 0;
    click (v->nextButton);
    until ([&] { return w->project.name == "TWO"; });
    ft::check (w->setlistRun.opening && w->setlistRun.waiting.size() == 3 && v->now.state == "Opening... plugins 0 of 3", "3 plugins attendus : " + v->now.state);
    v->grab().save ("sl1_ouvre.png");
    emit w->engine->pluginLoaded (0, 5, "Fuzzy Bass", "");
    ft::check (v->now.state == "Opening... plugins 1 of 3", v->now.state);
    emit w->engine->fxLoaded (0, 1, "Fuzzy Chorus", "");
    emit w->engine->pluginLoaded (1, 1, "Ghost", "not found");
    ft::wait (100);
    ft::check (! w->setlistRun.opening && windows == 0 && w->setlistRun.message.contains ("did not open"), "un plugin absent : un message, pas de fenetre : " + w->setlistRun.message);
    ft::check (v->now.state == "Ready: press PLAY" && ! w->transport->playing(), "pret : il attend PLAY");
    emit w->engine->pluginLoaded (1, 1, "Ghost", "crashed while opening");
    ft::wait (100);
    ft::check (windows == 0 && w->project.name == "TWO", "une erreur qui arrive plus tard : pas de fenetre non plus");
    w->touchPlugin (two + "/plugins/A-05.fzplugin");  // un encodeur de la page PARAMS
    const QByteArray synthBefore = bytes (two + "/plugins/A-05.fzplugin");
    fake.clear();
    QTimer answer;                                   // le moteur ecrit l'etat du synthe, puis repond
    QObject::connect (&answer, &QTimer::timeout, [&]
    {
        for (const auto& m : fake.only ("/fuzzy/proto/plugin/save"))
        {
            put (m.args[2].toString(), "NEW SETTINGS");
            answer.stop();
            emit w->engine->pluginSaved (m.arg (0), m.arg (1), m.args[2].toString(), true);
            return;
        }
    });
    answer.start (20);
    click (v->nextButton);
    ft::check (until ([&] { return w->project.name == "THREE"; }) && windows == 0, "NEXT : THREE");
    ft::check (bytes (two + "/stage/plugins/A-05.fzplugin") == "NEW SETTINGS" && bytes (two + "/plugins/A-05.fzplugin") == synthBefore, "le reglage du synthe est garde a part, le projet est intact");
    ft::check (json (two + "/stage/project.json")["groups"].toObject()["A"].toObject()["sounds"].toObject()["5"].toObject()["sample"].toString() == "plugins/A-05.fzplugin", "chemin relatif, pret pour Keep");
    ft::check (QFile::exists (two + "/stage-before/project.json"), "les changements d'avant (volume 71) restent une fois de plus a cote");

    ft::section ("Un plugin bloque n'arrete pas le concert");
    click (v->prevButton);
    until ([&] { return w->project.name == "TWO"; });
    for (int k : w->setlistRun.waiting.values())
        w->setlistPluginDone (k, "x", "");
    Setlist::dropStage (two);
    w->touchPlugin (two + "/plugins/A-05.fzplugin");
    {
        QElapsedTimer t;
        t.start();
        click (v->nextButton);
        ft::check (until ([&] { return w->project.name == "THREE"; }) && t.elapsed() < 2600, QString ("sans reponse du moteur : THREE apres %1 ms").arg (t.elapsed()));
        ft::check (! QFileInfo::exists (two + "/stage") && ! QFileInfo::exists (two + "/stage-new"), "rien a garder, rien ne traine");
    }

    ft::section ("Apres le concert : Keep, Discard");
    click (v->prevButton);
    until ([&] { return w->project.name == "TWO"; });
    w->state.groupVolume[0] = 66;
    click (v->nextButton);
    until ([&] { return w->project.name == "THREE"; });
    click (v->editButton);
    ft::wait (60);
    v->grab().save ("sl1_edit2.png");
    ft::check (! list->buttonRect (1, TitleList::Keep).isEmpty() && list->buttonRect (0, TitleList::Keep).isEmpty(), "Keep et Discard : sur TWO seulement");
    click (list, list->buttonRect (1, TitleList::Keep).center());
    ft::check (json (two + "/project.json")["groups"].toObject()["A"].toObject()["volume"].toInt() == 66 && QFile::exists (two + "/project.bak.json") && ! QFileInfo::exists (two + "/stage"),
               "Keep : 66 dans le projet, l'ancien dans project.bak.json");
    ft::wait (60);
    ft::check (! list->rows[1].changed, "TWO n'est plus « Changed »");
    put (one + "/stage/project.json", "{}");
    w->setlistRun.dirty = true;
    w->refreshSetlist();
    const QByteArray oneBefore = bytes (one + "/project.json");
    watch.stop();
    QTimer::singleShot (150, [] { if (auto* m = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) m->button (QMessageBox::Yes)->click(); });
    click (list, list->buttonRect (0, TitleList::Discard).center());
    ft::check (! QFileInfo::exists (one + "/stage") && bytes (one + "/project.json") == oneBefore, "Discard (avec une question) : ONE comme avant");
    watch.start (20);

    ft::section ("Check all titles");
    {
        QJsonObject o = json (one + "/project.json");
        QJsonObject g = o["groups"].toObject();
        QJsonObject a = g["A"].toObject();
        QJsonObject s = a["sounds"].toObject();
        s["9"] = QJsonObject { { "sample", "/nulle/part/kick.wav" } };
        a["sounds"] = s;
        g["A"] = a;
        o["groups"] = g;
        put (one + "/project.json", QJsonDocument (o).toJson());
    }
    click (v->checkButton);
    ft::wait (60);
    ft::check (list->rows[0].right == "1 sample missing" && list->rows[1].trouble == TitleList::Trouble::None && list->rows[2].right == "Not found", "ONE : 1 sample missing ; TWO : rien ; PERDU : Not found");
    ft::check (w->setlistRun.message == "2 of 4 titles need your attention", w->setlistRun.message);
    v->grab().save ("sl1_check.png");
    click (list, list->buttonRect (2, TitleList::Remove).center());
    ft::check (w->setlist.titles.size() == 3 && json (file)["titles"].toArray().size() == 3, "x : PERDU n'est plus dans la liste");

    ft::section ("6b en reglage : le titre part tout seul");
    click (v->autoButton);
    click (v->editButton);
    click (list, QPointF (120, list->rowRect (0).center().y()));
    until ([&] { return w->project.name == "ONE"; });
    ft::check (! w->transport->playing() && until ([&] { return w->transport->playing(); }, 1500), "Play by itself : ONE part une fois pret");
    w->stopPressed();
    QSettings().setValue ("setlist/autoPlay", false);
    ft::check (! w->setlist.titles[1].played, "ouvrir le premier titre : les « Played » s'effacent");

    ft::section ("Un projet hors de la liste : la question, comme partout");
    until ([&] { return ! w->setlistRun.opening; });
    w->project.markSaved();
    w->project.fromApp (sq, w->state, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    w->state.groupVolume[0] = 50;
    windows = 0;
    click (v->nextButton);
    ft::wait (200);
    ft::check (windows == 1 && w->project.name == "UNTITLED", QString ("Save the changes? (Cancel : on reste) : %1").arg (windows));
    w->state.groupVolume[0] = 100;
    ft::check (w->openProjectFile (three + "/project.json", true), "Open Project...");
    w->refreshSetlist();
    ft::check (w->setlist.at == 2, "... sa place est retrouvee dans la liste");

    ft::section ("Le dossier des projets sur un autre ordinateur ; fleches ; dans la fenetre");
    {
        const QString there = tmp.path() + "/Autre Mac/Projects";
        QDir().mkpath (tmp.path() + "/Autre Mac");
        QDir().rename (dir, there);
        Setlist s;
        QString error;
        ft::check (s.load (there + "/Setlists/Concert 1201.fzsetlist", there, error) && s.titles[0].found() && s.titles[2].found(), "les titres se retrouvent");
        QDir().rename (there, dir);
    }
    w->openProjectFile (two + "/project.json", true);
    w->setlistDock->setFloating (false);
    w->showSetlist();
    ft::wait (300);
    ft::check (v->compact() && ! v->notesShown() && v->listShown(), QString ("dans la fenetre : la liste (%1 x %2)").arg (v->width()).arg (v->height()));
    v->grab().save ("sl1_petit_liste.png");
    w->grab().save ("sl1_fenetre.png");
    click (v->notesButton);
    ft::wait (60);
    ft::check (v->notesShown() && ! v->listShown() && v->notes->isVisible(), "Notes : a la place de la liste");
    v->grab().save ("sl1_petit_notes.png");
    click (v->notes);
    const int line = v->notes->line();
    QKeyEvent down (QEvent::KeyPress, Qt::Key_Down, {});
    QApplication::sendEvent (w.get(), &down);
    ft::check (v->notes->line() != line, "fleches : les notes de cette vue defilent");
    w->project.fromApp (sq, w->state, w->bpmBox->value());
    w->project.markSaved();
})
