// MA1 (01/01/2027) : plusieurs pistes audio choisies : le meme fondu, les memes effets ; Open Audio File... au clic droit.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#undef private
#include "harness.h"
#include "plugins.h"
#include "transport.h"

#include <QTemporaryDir>

namespace
{
void click (QWidget* v, QPointF p, Qt::KeyboardModifiers mods = Qt::NoModifier, QPointF to = {})
{
    const QPointF b = to.isNull() ? p : to;
    QMouseEvent down (QEvent::MouseButtonPress, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, mods);
    QApplication::sendEvent (v, &down);
    if (b != p)
        for (const QPointF& at : { (p + b) / 2, b })
        {
            QMouseEvent move (QEvent::MouseMove, at, v->mapToGlobal (at), Qt::NoButton, Qt::LeftButton, mods);
            QApplication::sendEvent (v, &move);
        }
    QMouseEvent up (QEvent::MouseButtonRelease, b, v->mapToGlobal (b), Qt::LeftButton, Qt::NoButton, mods);
    QApplication::sendEvent (v, &up);
    ft::wait (5);
}
}

FT_TEST_MAIN ("ma1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    auto& st = w->state;
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    seq::Scene sc;
    sc.used = true;
    sc.name = "Intro";
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 0, 1, 4 } });
    const auto block = [&] (const QString& name, double start, double length)
    {
        session::Clip c;
        c.file = tmp.path() + "/" + name + ".wav";
        QFile f (c.file);
        (void) f.open (QIODevice::WriteOnly);
        f.write ("x");
        c.start = start;
        c.length = length;
        for (int i = 0; i < 256; ++i)
            c.peaks.append ((float) std::abs (std::sin (i * 0.3)));
        return c;
    };
    for (const char* name : { "Vocals", "Guitar", "Keys", "Empty" })
    {
        w->addMultiTrack();
        st.multi.back().name = name;
    }
    st.multi[0].clips << block ("v2", 10, 6) << block ("v1", 0, 4);   // le dernier dans le temps n'est pas le dernier pose
    st.multi[1].clips << block ("g", 0, 12);
    st.multi[2].clips << block ("k", 2, 1.5);
    w->syncClips (true);                             // chaque son a son emplacement dans le moteur
    w->syncMultiTimeline();
    ft::wait (60);
    v->setAudioOpen (true);
    w->multiDock->show();
    w->refreshAll();
    ft::wait (80);
    const auto picks = [&] { QString out; for (const auto& t : st.multi) out += t.picked ? '1' : '0'; return out; };
    const auto names = [&] { QStringList out; for (const auto& t : st.multi) out << t.name; return out.join (" "); };
    const auto name = [&] (int t) { return m->headerRect (t).topLeft() + QPointF (60, 9); };
    const auto songName = [&] (int t) { return v->audioHeadRect (t).topLeft() + QPointF (60, 8); };

    ft::section ("1. Choisir des pistes");
    w->multiDock->raise();
    ft::wait (30);
    click (m, name (0));
    ft::check (picks() == "1000", "clic sur un nom : cette piste (" + picks() + ")");
    click (m, name (2), Qt::ControlModifier);
    ft::check (picks() == "1010", "Cmd + clic : une de plus");
    shot ("ma1-multi.png", w->multiDock);
    click (m, name (0), Qt::ControlModifier);
    ft::check (picks() == "0010", "Cmd + clic encore : elle sort du choix");
    click (m, name (0));
    click (m, name (2), Qt::ShiftModifier);
    ft::check (picks() == "1110", "Shift + clic : toutes entre les deux");
    click (m, name (1), Qt::ShiftModifier);
    ft::check (picks() == "1100", "Shift + clic plus pres : depuis la meme piste");
    click (m, { m->width() - 60.0, m->laneRect (3).center().y() });
    ft::check (picks() == "0000", "clic a cote : plus rien");
    const auto steps = w->undoStack.size();
    click (m, name (0), Qt::ControlModifier);
    click (m, name (0), Qt::NoModifier, name (1));
    ft::check (names() == "Guitar Vocals Keys Empty" && picks() == "0100", "glisser le nom deplace toujours la piste ; son contour la suit : " + names() + " " + picks());
    w->undo (false);
    ft::check (names() == "Vocals Guitar Keys Empty" && picks() == "1000" && w->undoStack.size() == steps, "Cmd+Z");
    w->songDock->raise();
    ft::wait (30);
    click (v, songName (1));
    click (v, songName (2), Qt::ControlModifier);
    ft::check (picks() == "0110", "pareil dans Songs (" + picks() + ")");
    shot ("ma1-songs.png", w->songDock);
    const auto song = w->sequencer.song().size();
    w->songDeleteBlocks();
    ft::check (w->sequencer.song().size() == song && st.multi.size() == 4, "Suppr avec des pistes choisies : aucune scene effacee, aucune piste non plus");
    click (v, songName (1), Qt::NoModifier, songName (2));
    ft::check (names() == "Vocals Keys Guitar Empty", "Songs : glisser le nom marche toujours : " + names());
    w->undo (false);
    click (v, { v->xOfRow (4), SongView::kRulerH + v->songH() / 2.0 });
    ft::check (picks() == "0000", "clic sur une scene : plus de piste choisie");

    ft::section ("2. Le meme fondu");
    w->pickTrack (0, false, false);
    w->pickTrack (2, true, false);
    w->pickTrack (3, true, false);
    fake.clear();
    const auto before = w->undoStack.size();
    w->fadeTracks (w->pickedWith (0), 3, true);
    ft::check (st.multi[0].clips[0].fadeOut == 3 && st.multi[0].clips[1].fadeOut == 0, "Fade Out : a la fin du dernier bloc dans le temps, lui seul");
    ft::check (st.multi[2].clips[0].fadeOut == 1.5, "bloc plus court que le fondu : tout le bloc");
    ft::check (st.multi[1].clips[0].fadeOut == 0, "une piste pas choisie ne change pas");
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/clip/spot") > 0 && fake.count ("/fuzzy/proto/clip/load") == 0, "le moteur recoit les fondus, sans relire les sons");
    ft::check (w->undoStack.size() == before + 1, "une seule etape");
    w->fadeTracks (w->pickedWith (0), 1, false);
    ft::check (st.multi[0].clips[1].fadeIn == 1 && st.multi[0].clips[0].fadeIn == 0 && st.multi[2].clips[0].fadeIn == 0, "Fade In : debut du premier bloc ; l'autre fondu reste");
    w->undo (false);
    ft::check (st.multi[0].clips[1].fadeIn == 0 && st.multi[0].clips[0].fadeOut == 3, "Cmd+Z : le Fade In seulement");
    fake.clear();
    w->undo (false);
    ft::wait (60);
    ft::check (st.multi[0].clips[0].fadeOut == 0 && st.multi[2].clips[0].fadeOut == 0, "Cmd+Z : toutes les pistes d'un coup");
    ft::check (fake.count ("/fuzzy/proto/clip/load") == 0, "sans relire les sons (pas de coupure en lecture)");
    w->undo (true);
    ft::check (st.multi[0].clips[0].fadeOut == 3 && st.multi[2].clips[0].fadeOut == 1.5, "Redo");
    w->fadeTracks (w->pickedWith (0), 0, true);
    ft::check (st.multi[0].clips[0].fadeOut == 0, "0 seconde : plus de fondu");

    ft::section ("3. Les menus");
    QStringList entries;
    QString press;
    double typed = -1;
    const auto menu = [&] (const std::function<void()>& show)
    {
        entries.clear();
        QTimer::singleShot (60, w.get(), [&]
        {
            auto* pop = qobject_cast<QMenu*> (QApplication::activePopupWidget());
            if (pop == nullptr)
                return;
            QAction* hit = nullptr;
            for (auto* a : pop->actions())
            {
                entries << a->text() + (a->isEnabled() ? "" : " (gris)");
                if (! press.isEmpty() && a->text() == press)
                    hit = a;
            }
            if (hit == nullptr)
                return (void) pop->close();
            if (typed >= 0)
                QTimer::singleShot (80, w.get(), [&]
                {
                    if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget()))
                    {
                        shot ("ma1-fade.png", d);
                        d->setDoubleValue (typed);
                        d->accept();
                    }
                });
            pop->setActiveAction (hit);
            QKeyEvent enter (QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent (pop, &enter);
        });
        show();
        ft::wait (20);
    };
    const auto right = [&] (QWidget* on, QPointF p) { QMouseEvent e (QEvent::MouseButtonPress, p, on->mapToGlobal (p), Qt::RightButton, Qt::RightButton, Qt::NoModifier); QApplication::sendEvent (on, &e); };
    w->multiDock->raise();
    ft::wait (30);
    press = "Fade Out of 3 Tracks...";
    typed = 2.5;
    menu ([&] { right (m, name (2)); });
    ft::check (st.multi[0].clips[0].fadeOut == 2.5 && st.multi[2].clips[0].fadeOut == 1.5, "clic droit > Fade Out of 3 Tracks... : 2,5 s tapees");
    ft::check (entries.contains ("Copy Effects to Selected Tracks (gris)") && entries.contains ("Only Keys: (gris)") && entries.contains ("Remove Track"), "aucun effet : copie grisee ; la suite dit pour quelle piste");
    press.clear();
    typed = -1;
    menu ([&] { right (m, name (1)); });
    ft::check (picks() == "0100" && entries.contains ("Fade Out...") && ! entries.contains ("Only Guitar: (gris)"), "clic droit sur une autre piste : elle seule, et cela se voit");
    menu ([&] { right (m, name (3)); });
    ft::check (entries.contains ("Fade Out... (gris)") && entries.first() == "Open Audio File...", "piste vide : pas de fondu, Open Audio File... en premier");
    menu ([&] { right (m, { m->xOf (5), m->laneRect (1).center().y() }); });
    ft::check (! entries.contains ("Open Audio File...") && entries.contains ("Copy"), "sur un son : le menu d'avant");

    ft::section ("4. Les memes effets");
    w->pickTrack (0, false, false);
    w->pickTrack (1, true, false);
    w->pickTrack (2, true, false);
    const auto plug = [&] (const char* id)
    {
        const QString f = tmp.path() + "/" + id + ".fzplugin";
        QFile out (f);
        (void) out.open (QIODevice::WriteOnly);
        out.write ((QString ("<FUZZYPLUGIN name=\"%1\"/>").arg (id)).toUtf8());
        return f;
    };
    const int c0 = session::State::multiFxChain (0), c1 = session::State::multiFxChain (1), c2 = session::State::multiFxChain (2), c3 = session::State::multiFxChain (3);
    const QString eq = plug ("Eq"), comp = plug ("Comp"), old = plug ("Old");
    st.fxPath[(size_t) c0][0] = eq;
    st.fxPath[(size_t) c0][2] = comp;
    st.fxBypass[(size_t) c0][2] = true;
    st.fxParams[(size_t) c0][0] = "1,2";
    st.fxPath[(size_t) c1][1] = old;
    w->syncFx();
    QObject::connect (w->engine, &EngineLink::stateChanged, w.get(), [] {});
    int saves = 0;
    QTimer answer;                                   // le faux moteur ne repond pas : on le fait pour lui
    fake.clear();
    QObject::connect (&answer, &QTimer::timeout, w.get(), [&]
    {
        fake.read();
        for (const auto& msg : fake.only ("/fuzzy/proto/fx/save"))
        {
            (void) msg;
            ++saves;
        }
        if (saves > 0)
            for (const QString& f : { eq, comp, old })
                emit w->engine->fxSaved (0, 0, f, true);
    });
    answer.start (20);
    QElapsedTimer took;
    took.start();
    w->copyTrackFx (0);
    const auto text = [] (const QString& f) { QFile in (f); (void) in.open (QIODevice::ReadOnly); return QString::fromUtf8 (in.readAll()); };
    const auto& p1 = st.fxPath[(size_t) c1];
    const auto& p2 = st.fxPath[(size_t) c2];
    ft::check (saves > 0 && took.elapsed() < 1900, QString ("les reglages du moment sont demandes au moteur d'abord (%1 ms)").arg (took.elapsed()));
    ft::check (text (p1[0]).contains ("Eq") && p1[1].isEmpty() && text (p1[2]).contains ("Comp") && text (p2[0]).contains ("Eq"), "les 4 cases, a la meme place ; l'ancien effet est remplace");
    ft::check (p1[0] != eq && p2[0] != eq && p1[0] != p2[0], "chaque piste a ses propres reglages");
    ft::check (st.fxBypass[(size_t) c1][2] && ! st.fxBypass[(size_t) c1][0] && st.fxParams[(size_t) c2][0] == "1,2", "Bypass et liens PARAMS suivent");
    ft::check (st.fxPath[(size_t) c0][0] == eq && st.fxPath[(size_t) c3][0].isEmpty(), "la piste de depart et les pistes pas choisies ne changent pas");
    ft::check (w->undoStack.back().label == "Copy Effects" && w->undoStack.back().fxRows.size() == 2, "une seule etape");
    const QString made = p1[0];
    w->movePaths (tmp.path(), "/elsewhere");
    ft::check (w->undoStack.back().fxRows[0].second.path[1] == "/elsewhere/Old.fzplugin" && st.fxPath[(size_t) c0][0] == "/elsewhere/Eq.fzplugin", "dossier du titre renomme : Cmd+Z suit");
    w->movePaths ("/elsewhere", tmp.path());
    w->undo (false);
    ft::check (p1[1] == old && p1[0].isEmpty() && p1[2].isEmpty() && p2[0].isEmpty() && ! st.fxBypass[(size_t) c1][2], "Cmd+Z : chaque piste retrouve ses effets");
    w->undo (true);
    ft::check (p1[0] == made && p1[1].isEmpty() && st.fxBypass[(size_t) c1][2], "Redo");
    w->undo (false);
    press.clear();
    menu ([&] { right (m, name (0)); });
    ft::check (entries.contains ("Copy Effects to Selected Tracks"), "au clic droit : possible");
    w->pickTrack (0, false, false);
    menu ([&] { right (m, name (0)); });
    ft::check (entries.contains ("Copy Effects to Selected Tracks (gris)"), "une seule piste choisie : grise");
    answer.stop();

    ft::section ("5. Open Audio File...");
    ft::check (w->openPlace (3, -1) == 0 && w->openPlace (3, 7.3) == 0, "piste vide : au debut, ou qu'on clique");
    m->snap = 1;                                     // Bar : 2 s a 120
    ft::check (std::abs (w->openPlace (2, 9.1) - 10) < 1e-6, QString ("piste avec un son : la ou on clique, a la mesure (%1)").arg (w->openPlace (2, 9.1)));
    ft::check (std::abs (w->openPlace (1, 12.4) - 12) < 1e-6 && std::abs (w->openPlace (2, 3.6) - 4) < 1e-6, "jamais sur le son d'avant");
    ft::check (std::abs (w->openPlace (0, -1) - 16) < 1e-6, "par le nom : apres le dernier son");
    for (const char* f : { "a", "b" })
        block (f, 0, 1);
    const auto open = [&] (const QStringList& files, const std::function<void()>& show)
    {
        QTimer::singleShot (300, w.get(), [&, files]
        {
            auto* d = qobject_cast<QFileDialog*> (QApplication::activeModalWidget());
            if (d == nullptr)
                return;
            d->setDirectory (tmp.path());
            QStringList quoted;
            for (const QString& f : files)
                quoted << "\"" + f + "\"";
            if (auto* edit = d->findChild<QLineEdit*> ("fileNameEdit"))
                edit->setText (quoted.join (' '));
            QTimer::singleShot (100, d, [d, files] { files.isEmpty() ? d->reject() : (void) QMetaObject::invokeMethod (d, "accept"); });
        });
        show();
        ft::wait (30);
    };
    press = "Open Audio File...";
    const auto stepsNow = w->undoStack.size();
    open ({}, [&] { menu ([&] { right (m, { m->xOf (7), m->laneRect (3).center().y() }); }); });
    ft::check (st.multi[3].clips.isEmpty() && w->undoStack.size() == stepsNow, "Cancel : rien ne change");
    open ({ "a.wav" }, [&] { menu ([&] { right (m, { m->xOf (7), m->laneRect (3).center().y() }); }); });
    ft::check (st.multi[3].clips.size() == 1 && st.multi[3].clips[0].start == 0 && st.multi[3].clips[0].file.endsWith ("/a.wav") && st.multi.size() == 4, "clic droit dans une piste vide : le son est au debut");
    w->undo (false);
    ft::check (st.multi[3].clips.isEmpty(), "Cmd+Z");
    w->songDock->raise();
    ft::wait (30);
    open ({ "a.wav", "b.wav" }, [&] { menu ([&] { const QPoint at = QPointF (v->xOfSec (3), v->audioLane (3).center().y()).toPoint(); QContextMenuEvent e (QContextMenuEvent::Mouse, at, v->mapToGlobal (at)); QApplication::sendEvent (v, &e); }); });
    ft::check (st.multi.size() == 5 && st.multi[3].clips.size() == 1 && st.multi[4].clips.size() == 1 && st.multi[4].name == "b" && st.multi[4].clips[0].start == 0, "Songs, deux fichiers : une piste chacun");
    w->undo (false);
    ft::check (st.multi.size() == 4 && st.multi[3].clips.isEmpty(), "Cmd+Z : les deux");
    w->multiDock->raise();
    w->multiDock->setFloating (true);
    w->multiDock->resize (1200, 700);
    ft::wait (60);
    open ({ "b.wav" }, [&] { menu ([&] { right (m, { m->width() / 2.0, m->trackTop (3) + m->trackHeight (3) + 40 }); }); });
    ft::check (st.multi.size() == 5 && st.multi[4].name == "b", QString ("sous les pistes : une piste neuve (%1, %2)").arg (st.multi.size()).arg (entries.join (" / ")));

    ft::section ("6. Le projet");
    w->pickTrack (0, false, false);
    session::State other;
    w->project.fromApp (w->sequencer, st, 120);
    ft::check (! QJsonDocument (w->project.data).toJson().contains ("picked"), "le choix n'est pas enregistre");
})
