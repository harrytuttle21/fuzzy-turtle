// MA2 (01/01/2027) : le repere END (la song finit avec l'audio) et « Loop This Block » ; sans eux, rien ne change.
#include <functional>
#include <memory>
#include <random>
#include <vector>
#include <QtWidgets>
#include "harness.h"
#include "transport.h"
#include "setlist.h"

namespace
{
using End = seq::SongEnd;
struct Step { int hits = 0, song = -1; bool ended = false; bool operator== (const Step&) const = default; };
Step step (seq::Sequencer& q, int row)
{
    Step s;
    s.hits = (int) q.hitsForRow (row, 30).size();
    s.song = q.lastSongRow();
    s.ended = q.takeSongEnd();
    return s;
}
void fill (seq::Sequencer& q, std::mt19937& rnd)
{
    q.reset();
    for (int sc = 0; sc < 4; ++sc)
    {
        seq::Scene s;
        s.used = true;
        for (int g = 0; g < 2; ++g)
        {
            s.pattern[(size_t) g] = (int) (rnd() % 3);
            seq::Pattern p;
            p.length = 8 << (rnd() % 3);
            for (int r = 0; r < p.length; r += 1 + (int) (rnd() % 3))
                p.rows[(size_t) r][0].note = 60;
            q.setPatternAt (g, s.pattern[(size_t) g], p);
        }
        q.setScene (sc, s);
    }
    std::vector<seq::SongEntry> song;
    for (int i = 0, n = 1 + (int) (rnd() % 4); i < n; ++i)
        song.push_back ({ (int) (rnd() % 4), 1, (double) (rnd() % 3) });
    q.setSong (song);
    q.setSongMode (true);
    q.setSongLoop (rnd() % 2);
    q.songStartFrom (0);
}
void mouse (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButton b, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : b, type == QEvent::MouseButtonRelease ? Qt::NoButton : b, mods);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    mouse (v, QEvent::MouseButtonPress, a, Qt::LeftButton, mods);
    if (a != b)
    {
        mouse (v, QEvent::MouseMove, (a + b) / 2, Qt::LeftButton, mods);
        mouse (v, QEvent::MouseMove, b, Qt::LeftButton, mods);
    }
    mouse (v, QEvent::MouseButtonRelease, b, Qt::LeftButton, mods);
    ft::wait (10);
}
}

FT_TEST_MAIN ("ma2_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    auto& st = w->state;
    auto& sq = w->sequencer;
    MultiView* m = w->multiView;
    SongView* v = w->songView;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };

    ft::section ("1. Le sequenceur : sans END, rien ne change");
    {
        std::mt19937 rnd (7);
        int same = 0;
        int tails = 0;
        for (int k = 0; k < 60; ++k)
        {
            const auto seed = rnd();
            auto a = std::make_unique<seq::Sequencer>();
            auto b = std::make_unique<seq::Sequencer>();
            std::mt19937 ra (seed);
            std::mt19937 rb (seed);
            fill (*a, ra);
            fill (*b, rb);
            b->setSongEnd ({ End::Fixed, (double) (seed % 20) });   // avant la fin des scenes : comme s'il n'y en avait pas
            if (b->songTail() > 0) { ++tails; b->setSongEnd ({ End::Audio, 0 }); }
            bool ok = true;
            for (int r = 0; r < 400 && ok; ++r)
            {
                if (seed % 3 == 0 && r == 37) { a->songStartFrom (0, true); b->songStartFrom (0, true); }
                if (seed % 5 == 0 && r == 90) { a->setSongLoopRange (0, 0); b->setSongLoopRange (0, 0); }
                ok = step (*a, r) == step (*b, r);
                int ea = 0; int ra2 = 0; int eb = 0; int rb2 = 0;
                a->songPosition (ea, ra2); b->songPosition (eb, rb2);
                ok = ok && ea == eb && ra2 == rb2 && a->songPlayRow() == b->songPlayRow() && a->pulse (r, 0).inBar == b->pulse (r, 0).inBar;
            }
            same += ok ? 1 : 0;
        }
        ft::check (same == 60, QString ("60 morceaux au hasard, END avant la fin des scenes : identiques (%1)").arg (same));
    }
    {
        auto q = std::make_unique<seq::Sequencer>();
        const auto fresh = [&] (bool loop)
        {
            q->reset();
            seq::Scene s;
            s.used = true;
            s.pattern[0] = 0;
            seq::Pattern p;
            for (int r = 0; r < 16; ++r) p.rows[(size_t) r][0].note = 60;
            q->setPatternAt (0, 0, p);
            q->setScene (0, s);
            q->setSong ({ { 0, 1, 2 } });            // 32 lignes
            q->setSongMode (true);
            q->setSongLoop (loop);
            q->songStartFrom (0);
            q->takeSeekRow();
            q->setSongEnd ({ End::Fixed, 42.3 });    // 11 lignes de plus
        };
        fresh (false);
        ft::check (q->songTail() == 11, "END entre deux lignes : la suivante");
        bool ok = true;
        for (int r = 0; r < 43; ++r)
        {
            const Step s = step (*q, r);
            ok = ok && s.song == r && ! s.ended && (r < 32 ? s.hits > 0 : s.hits == 0);
        }
        ft::check (ok, "les scenes jouent, puis plus de patterns ; la place avance sans saut");
        ft::check (q->pulse (40, 0).inBar == 8, "le metronome reste juste");
        ft::check (step (*q, 43).ended, "a END : fin du morceau");
        fresh (true);
        for (int r = 0; r < 43; ++r) step (*q, r);
        const Step back = step (*q, 43);
        ft::check (back.song == 0 && back.hits > 0 && ! back.ended, "avec Loop : retour au debut");
        fresh (true);
        q->setSongLoopRange (0, 0);
        for (int r = 0; r < 42; ++r) step (*q, r);
        ft::check (q->rowPart() == 1 && step (*q, 42).song == 42 && std::abs (q->rowPart() - 0.3) < 1e-9 && step (*q, 43).song == 0 && q->rowPart() == 1,
                   "MA2a : zone de boucle avec la derniere scene : jusqu'a END, et la derniere ligne s'arrete juste a lui");
        fresh (true);
        q->setSong ({ { 0, 1, 1 }, { 0, 1, 1 }, { 0, 1, 1 } });
        q->setSongEnd ({ End::Fixed, 53.25 });
        q->setSongLoopRange (1, 2);
        for (int r = 0; r < 54; ++r) step (*q, r);
        ft::check (step (*q, 54).song == 16, "zone de deux scenes : retour a la premiere des deux");
        fresh (true);
        q->setSong ({ { 0, 1, 1 }, { 0, 1, 1 } });
        q->setSongLoopRange (0, 0);
        for (int r = 0; r < 16; ++r) step (*q, r);
        ft::check (step (*q, 16).song == 0, "zone sans la derniere scene : END ne compte pas");
        fresh (false);
        for (int r = 0; r < 43; ++r) step (*q, r);
        ft::check (q->rowPart() == 1, "sans Loop : la ligne reste entiere");
        fresh (false);
        for (int r = 0; r < 36; ++r) step (*q, r);
        q->songStartFrom (0, true);                  // saut demande apres les scenes
        bool quiet = true;
        for (int r = 36; r < 48; ++r) quiet = quiet && step (*q, r).hits == 0;
        const Step jumped = step (*q, 48);
        ft::check (quiet && jumped.song == 0 && jumped.hits > 0, "saut demande apres les scenes : silence jusqu'a la mesure, puis le bloc");
        fresh (false);
        q->songSeekRow (37);
        ft::check (q->songCursorRow() == 37 && q->takeSeekRow() == 37, "curseur pose avant END");
        const Step s = step (*q, 37);
        ft::check (s.song == 37 && s.hits == 0 && step (*q, 38).song == 38, "Play part de la");
        q->resetPlayback();
        ft::check (q->songCursorRow() == 37 && q->takeSeekRow() == 37 && step (*q, 37).song == 37, "apres Stop aussi");
        q->setSongEnd ({});
        ft::check (q->songCursorRow() < 32, "END enleve : le curseur revient dans les scenes");
    }

    // Un morceau : 2 mesures de scenes (4 s), l'audio finit a 5,3 s
    ft::giveInstruments (*w, 0);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    w->transport->setMultiFollowsSong (true);
    seq::Cell note;
    note.note = 60;
    for (int r = 0; r < 16; ++r) sq.setCell (0, r, 0, note);
    seq::Scene sc;
    sc.used = true;
    sc.name = "Verse";
    sc.pattern[0] = 0;
    sq.setScene (0, sc);
    sq.setSong ({ { 0, 1, 1 }, { 0, 1, 1 } });
    w->setSongMode (true);
    const auto block = [&] (const QString& name, double start, double length)
    {
        session::Clip c;
        c.file = tmp.path() + "/" + name + ".wav";
        c.start = start;
        c.length = length;
        for (int i = 0; i < 256; ++i) c.peaks.append ((float) std::abs (std::sin (i * 0.3)));
        return c;
    };
    for (const char* name : { "Vocals", "Pad" })
    {
        w->addMultiTrack();
        st.multi.back().name = name;
    }
    st.multi[0].clips << block ("voice", 0.5, 1.7);
    st.multi[1].clips << block ("pad", 1, 4.3);
    w->syncClips (true);
    w->syncMultiTimeline();
    w->multiDock->show();
    v->setAudioOpen (true);
    w->refreshAll();
    ft::wait (100);

    QStringList entries;
    const auto menu = [&] (const QString& press, const std::function<void()>& show)
    {
        entries.clear();
        QTimer::singleShot (60, w.get(), [&entries, press]
        {
            auto* pop = qobject_cast<QMenu*> (QApplication::activePopupWidget());
            if (pop == nullptr) return;
            QAction* hit = nullptr;
            for (auto* a : pop->actions())
            {
                entries << a->text() + (a->isEnabled() ? "" : " (gris)");
                if (! press.isEmpty() && a->text().startsWith (press)) hit = a;
            }
            if (hit == nullptr) return (void) pop->close();
            pop->setActiveAction (hit);
            QKeyEvent enter (QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent (pop, &enter);
        });
        show();
        ft::wait (20);
    };
    const auto ruler = [&] { mouse (m, QEvent::MouseButtonPress, { m->xOf (7), 8 }, Qt::RightButton); };
    const auto onBlock = [&] (int t) { mouse (m, QEvent::MouseButtonPress, { m->xOf (st.multi[t].clips[0].start + 0.5), m->laneRect (t).center().y() }, Qt::RightButton); };

    ft::section ("2. Poser END");
    w->multiDock->raise();
    ft::wait (40);
    const auto steps = w->undoStack.size();
    menu ("", ruler);
    ft::check (entries.contains ("END at the End of the Audio (0:05.30)") && entries.contains ("Remove END (gris)")
               && entries.contains ("Loop All the Audio (turn PLAY SONG off first) (gris)"), "clic droit sur la regle : " + entries.join (" / "));
    menu ("END at", ruler);
    ft::check (std::abs (w->songEndSeconds() - 5.3) < 1e-3 && sq.songTail() == 11 && sq.songEnd().kind == End::Audio, QString ("END a la fin du dernier son (%1 s)").arg (w->songEndSeconds()));
    ft::check (w->undoStack.size() == steps + 1, "une etape");
    shot ("ma2-multi.png", w->multiDock);
    st.multi[1].clips[0].start = 2;
    w->multiChanged();
    ft::check (std::abs (w->songEndSeconds() - 6.3) < 1e-3, "le son bouge : END le suit");
    st.multi[1].mute = true;
    w->multiChanged();
    ft::check (std::abs (w->songEndSeconds() - 6.3) < 1e-3, "piste coupee en jouant : END ne bouge pas");
    st.multi[1].mute = false;
    st.multi[1].clips[0].error = "disk lost";
    w->multiChanged();
    ft::check (std::abs (w->songEndSeconds() - 6.3) < 1e-3, "fichier perdu : le morceau ne raccourcit pas");
    st.multi[1].clips[0].error.clear();
    st.multi[1].clips[0].start = 1;
    w->multiChanged();
    ft::check (std::abs (w->songEndSeconds() - 5.3) < 1e-3, "il revient : END aussi");
    w->undo (false);
    ft::check (w->songEndSeconds() < 0 && sq.songTail() == 0, "Cmd+Z : plus de END");
    w->undo (true);
    ft::check (std::abs (w->songEndSeconds() - 5.3) < 1e-3, "Redo");
    const auto flag = [&] { return QPointF (m->xOf (w->songEndSeconds()) + 15, 10); };
    drag (m, flag(), QPointF (m->xOf (8) + 1, 10));
    ft::check (sq.songEnd().kind == End::Fixed && std::abs (w->songEndSeconds() - 8) < 1e-3, QString ("drapeau tire : a la mesure (%1)").arg (w->songEndSeconds()));
    drag (m, flag(), QPointF (m->xOf (1), 10));
    ft::check (std::abs (w->songEndSeconds() - 4) < 1e-3, "jamais avant la fin des scenes");
    drag (m, flag(), QPointF (m->xOf (5.3) + 4, 10));
    ft::check (sq.songEnd().kind == End::Audio && std::abs (w->songEndSeconds() - 5.3) < 1e-3, "tout pres de la fin de l'audio : il s'y colle, et la suit");
    const auto now = w->undoStack.size();
    drag (m, flag(), flag());
    ft::check (w->undoStack.size() == now, "simple clic sur le drapeau : rien");
    drag (m, flag(), QPointF (m->xOf (6.37), 10), Qt::ControlModifier);
    ft::check (std::abs (w->songEndSeconds() - 6.37) < 0.03, "Cmd : libre");
    w->undo (false);
    w->songDock->raise();
    ft::wait (40);
    const auto songFlag = [&] { return v->endFlagRect().center(); };
    ft::check (! v->endFlagRect().isEmpty(), "le meme drapeau dans Songs");
    shot ("ma2-songs.png", w->songDock);
    drag (v, songFlag(), QPointF (v->xOfSec (8), songFlag().y()));
    ft::check (std::abs (w->songEndSeconds() - 8) < 1e-3, "tire dans Songs");
    w->undo (false);
    int a = -1;
    int b = -1;
    sq.songLoopRange (a, b);
    ft::check (a < 0 && std::abs (w->songEndSeconds() - 5.3) < 1e-3, "sans toucher a la zone de boucle ; Cmd+Z");
    menu ("", [&] { QContextMenuEvent e (QContextMenuEvent::Mouse, QPointF (v->xOfSec (3), 30).toPoint(), v->mapToGlobal (QPointF (v->xOfSec (3), 30).toPoint())); QApplication::sendEvent (v, &e); });
    ft::check (entries.contains ("Clear loop zone (gris)") && entries.contains ("Remove END"), "clic droit sur la regle de Songs : les deux");
    const double off = v->xOfSec (4.9);
    drag (v, { off, 40 }, { off, 40 });
    ft::check (sq.songCursorRow() == 39, QString ("curseur pose entre les scenes et END (%1)").arg (sq.songCursorRow()));
    const auto at = static_cast<SongBanner*> (v->banner)->now();
    ft::check (at.tail && at.total == 43 && at.at == 39, "en haut de Songs : audio only, et le temps jusqu'a END");
    sq.songSeekRow (0);

    ft::section ("3. La lecture");
    w->transport->setMetronome (false);              // ses coups comptent comme des notes
    fake.clear();
    w->transport->stop();
    sq.songSeekRow (16);                             // la 2e scene, pour aller plus vite
    sq.setSongLoop (false);
    QElapsedTimer time;
    time.start();
    w->transport->play();
    ft::wait (2150);
    const auto late = fake.hits().size();
    ft::check (w->transport->playing(), "les scenes sont finies, l'audio continue");
    const auto live = w->liveNotesNow();
    ft::check (live.bars == "audio only" && (live.part > 0.99 || live.whole) && live.time.endsWith ("0:05"), "Live Notes : " + live.bars + ", " + live.time);
    while (w->transport->playing() && time.elapsed() < 6000) ft::wait (5);
    ft::check (std::abs (time.elapsed() - 3375) < 120, QString ("arret a END : %1 ms (attendu : 3375)").arg (time.elapsed()));
    QStringList extra;
    for (size_t i = late; i < fake.hits().size(); ++i) extra << QString ("%1 ms").arg (fake.hits()[i].ms - fake.hits()[0].ms);
    ft::check (fake.hits().size() == late, QString ("aucune note apres les scenes (%1, puis %2)").arg (late).arg (extra.join (" ")));
    ft::check (fake.count ("/fuzzy/proto/clip/play") == 1, "l'audio n'a jamais saute");
    ft::wait (60);
    sq.setSongLoop (true);
    sq.songSeekRow (34);
    fake.clear();
    w->transport->play();
    ft::wait (1400);
    ft::check (w->transport->playing() && fake.count ("/fuzzy/proto/clip/play") == 2 && ! fake.hits().empty(), "Loop : l'audio et les scenes repartent ensemble au debut");
    w->transport->stop();
    for (const bool zone : { true, false })          // MA2a : sa capture du 1er janvier, 14 h 19 : la boucle repartait avant ou apres la fin de l'audio
    {
        sq.setSongLoopRange (zone ? 1 : -1, zone ? 1 : -1);
        sq.songSeekRow (32);                         // l'audio finit a 5,3 s : 1,3 s plus loin
        ft::wait (40);
        fake.clear();
        w->transport->play();
        ft::wait (zone ? 4800 : 1700);
        const auto plays = fake.only ("/fuzzy/proto/clip/play");
        const auto firstHit = fake.hits().empty() ? 0 : fake.hits()[0].ms;
        w->transport->stop();
        const auto gap = [&] (size_t i) { return plays.size() > i ? (double) (plays[i].ms - plays[i - 1].ms) : -1.0; };
        ft::check (std::abs (gap (1) - 1300) < 12 && plays.size() > 1 && std::abs (plays[1].args[0].toDouble() - (zone ? 2 : 0)) < 1e-6
                   && std::abs ((double) (firstHit - plays[1].ms)) < 12, QString (zone ? "zone sur la derniere scene : retour a la fin de l'audio (%1 ms, attendu 1300), les notes avec lui" : "sans zone : pareil, au debut du morceau (%1 ms)").arg (gap (1)));
        if (zone)
            ft::check (std::abs (gap (2) - 3300) < 12, QString ("et le tour d'apres aussi (%1 ms, attendu 3300)").arg (gap (2)));
    }
    sq.setSongLoopRange (1, 1);
    sq.songSeekRow (0);
    w->setSongMode (false);
    w->transport->updateMultiLoop();
    double lf = 0;
    double lt = 0;
    w->transport->multiLoop (lf, lt);
    ft::check (lf == 2 && std::abs (lt - 5.3) < 1e-3, "PLAY SONG eteint, avec la zone : pareil");
    w->setSongMode (true);
    w->songDock->raise();
    ft::wait (30);
    shot ("ma2a-songs.png", w->songDock);
    ft::check (std::abs (v->zoneEndX (1) - v->xOfSec (5.3)) < 0.01, "la bande de la zone va jusqu'a END");
    drag (v, { v->xOfSec (5.3) - 8, 30 }, { v->xOfSec (1), 30 });
    sq.songLoopRange (a, b);
    ft::check (a == 1 && b == 1 && std::abs (w->songEndSeconds() - 5.3) < 1e-3, QString ("son bord se tire a cote du drapeau, END ne bouge pas (%1 %2)").arg (a).arg (b));
    drag (v, { v->xOfSec (2), 30 }, { v->xOfSec (0.5), 30 });
    sq.songLoopRange (a, b);
    ft::check (a == 0 && b == 1, "le bord gauche aussi");
    w->multiDock->raise();
    ft::wait (30);
    shot ("ma2a-multi.png", w->multiDock);
    sq.setSongLoopRange (-1, -1);
    w->setSongMode (false);
    w->transport->updateMultiLoop();
    w->transport->multiLoop (lf, lt);
    ft::check (lf == 0 && std::abs (lt - 5.3) < 1e-3, "PLAY SONG eteint : la boucle du Multi va jusqu'a END, sans arrondi");
    w->setSongMode (true);

    ft::section ("4. Le projet");
    w->project.file = tmp.path() + "/P.fuzzy/project.json";
    QDir().mkpath (tmp.path() + "/P.fuzzy");
    auto all = sq.allSongs();
    all.push_back (all[0]);
    all[1].name = "Short";
    all[1].end = {};
    sq.setAllSongs (all, 0);
    w->project.fromApp (sq, st, 120);
    const QJsonObject saved = w->project.data;
    ft::check (saved["song_end_audio"].toBool() && std::abs (saved["song_end"].toDouble() - 42.4) < 1e-3 && ! saved["songs"].toArray()[1].toObject().contains ("end"), "enregistre, pour chaque version");
    {
        auto q = std::make_unique<seq::Sequencer>();
        auto other = std::make_unique<session::State>();
        Project p;
        p.data = saved;
        int tempo = 120;
        p.toApp (*q, *other, tempo);
        ft::check (q->songEnd() == sq.songEnd() && q->songTail() == 11, "relu, avant meme que les fichiers soient charges");
        q->setAudioEnd (8, false);
        ft::check (q->songTail() == 11, "fichiers pas encore lus : il reste");
        q->switchSong (1);
        ft::check (q->songTail() == 0, "l'autre version n'a pas de END");
        sq.setSongEnd ({});
        p.fromApp (sq, st, 120);
        ft::check (! p.data.contains ("song_end") && ! p.data.contains ("song_end_audio"), "enleve : plus de trace dans le projet");
        sq.setSongEnd (q->allSongs()[0].end);
    }
    sq.setAllSongs ({ sq.allSongs()[0] }, 0);

    ft::section ("5. Loop This Block");
    w->multiDock->raise();
    ft::wait (40);
    menu ("", [&] { onBlock (0); });
    ft::check (entries.contains ("Loop This Block (turn PLAY SONG off first) (gris)") && entries.contains ("END Here (end of this block) (gris)"), "PLAY SONG allume : grise");
    menu ("END Here", [&] { onBlock (1); });
    ft::check (sq.songEnd().kind == End::Fixed && std::abs (w->songEndSeconds() - 5.3) < 1e-3, "END Here : la fin de ce son");
    w->setSongMode (false);
    sq.setSongLoop (false);
    menu ("Loop This Block", [&] { onBlock (0); });
    w->transport->multiLoop (lf, lt);
    ft::check (sq.songLoop() && lf == 0.5 && std::abs (lt - 2.2) < 1e-9, QString ("la boucle a la duree exacte du son : %1 a %2").arg (lf).arg (lt));
    ft::check (std::abs (w->transport->multiSeconds() - 0.5) < 1e-9, "la tete se pose a son debut");
    shot ("ma2-loop.png", w->multiDock);
    st.multi[0].clips[0].start = 1.1;
    w->multiChanged();
    w->transport->multiLoop (lf, lt);
    ft::check (std::abs (lf - 1.1) < 1e-9 && std::abs (lt - 2.8) < 1e-9, "le son bouge : la boucle aussi");
    w->transport->stop();
    fake.clear();
    w->transport->play();
    ft::wait (100);
    const auto played = fake.only ("/fuzzy/proto/clip/play");
    ft::check (played.size() == 1 && std::abs (played[0].args[0].toDouble() - 1.1) < 1e-3, "Play part du debut de la boucle");
    ft::wait (1900);
    const double head = w->transport->multiSeconds();
    ft::check (head > 1.1 && head < 1.7 && fake.count ("/fuzzy/proto/clip/play") == 1, QString ("la tete tourne, le moteur fait le tour tout seul (%1)").arg (head));
    w->transport->stop();
    w->project.fromApp (sq, st, 120);
    ft::check (w->project.data["multi"].toArray()[0].toObject()["clips"].toArray()[0].toObject()["loop"].toBool(), "garde dans le projet");
    w->setLoopOn (false);
    w->transport->multiLoop (lf, lt);
    ft::check (lf < 0, "bouton Loop eteint : plus de boucle");
    w->setLoopOn (true);
    w->setSongMode (true);
    w->transport->updateMultiLoop();
    w->transport->multiLoop (lf, lt);
    ft::check (lf < 0, "PLAY SONG allume : la Song commande");
    w->setSongMode (false);
    menu ("Loop All the Audio", ruler);
    w->transport->multiLoop (lf, lt);
    ft::check (lf == 0 && std::abs (lt - 5.3) < 1e-9 && ! st.multi[0].clips[0].loop, "Loop All the Audio");
    menu ("Remove Audio Loop", ruler);
    w->transport->multiLoop (lf, lt);
    ft::check (lf == 0 && std::abs (lt - 5.3) < 1e-3 && ! st.loopAllAudio, "enlevee : la boucle d'avant (toute la Song)");

    ft::section ("6. L'export");
    w->engine->audio.rate = 48000;
    w->setSongMode (true);
    w->moveSongEnd ({ End::Audio, 42.4 });
    st.multi[0].clips[0].loop = true;
    w->multiChanged();
    struct Seen { QStringList rows; QString on; bool cut = false; bool tail = true; };
    const auto look = [&] (const char* name)
    {
        auto s = std::make_shared<Seen>();
        QTimer::singleShot (200, w.get(), [s, name, &shot]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            if (! d) return;
            for (auto* r : d->findChildren<QRadioButton*>())
                if (r->isVisible())
                {
                    s->rows << r->text() + (r->isEnabled() ? "" : " (gris)");
                    if (r->isChecked()) s->on = r->text();
                }
            s->cut = d->findChild<QLabel*> ("exportCut")->isVisible();
            shot (name, d);
            if (auto* t = d->findChild<QRadioButton*> ("exportTurn"); t->isEnabled()) { t->click(); s->tail = d->findChild<QSpinBox*>()->isEnabled(); }
            d->reject();
        });
        w->exportAudio();
        return *s;
    };
    Seen seen = look ("ma2-export.png");
    ft::check (seen.on == "Song, to END (0:05.30)" && ! seen.cut && ! seen.tail && seen.rows.contains ("Audio loop (0:01.70)"), "END pose : deja choisi ; " + seen.rows.join (" / "));
    w->moveSongEnd ({});
    seen = look ("ma2-export-none.png");
    ft::check (seen.on == "Song: scenes only (0:04)" && seen.cut && seen.rows.contains ("Song, to the end of the audio (0:05.30)"), "sans END : comme avant, avec un choix de plus");
    const auto finished = [&] { QTimer::singleShot (100, [] { if (auto* x = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) x->reject(); }); emit w->engine->exportDone (true, 0.5, 0, 1.7, { "/x/a.wav" }); ft::wait (200); };
    sq.setSongLoop (true);
    w->startExport (false, false, false, 0, 24, false, false, false, 5.3);
    ft::wait (40);
    time.restart();
    fake.clear();
    emit w->engine->exportReady (48000);
    while (w->transport->playing() && time.elapsed() < 8000) ft::wait (5);
    ft::check (std::abs (time.elapsed() - 5375) < 150 && w->transport->reachedSongEnd(), QString ("la song jusqu'au bout de l'audio, une fois : %1 ms").arg (time.elapsed()));
    ft::wait (50);
    finished();
    ft::check (w->exportRun.phase == 0 && sq.songEnd().kind == End::None && sq.songLoop() && sq.songMode(), "apres : pas de END, Loop et PLAY SONG comme avant");
    w->moveSongEnd ({ End::Audio, 42.4 });
    sq.setSongLoopRange (1, 1);
    w->startExport (true, false, false, 0, 24, false, false, false);
    ft::wait (40);
    time.restart();
    emit w->engine->exportReady (48000);
    while (w->transport->playing() && time.elapsed() < 8000) ft::wait (5);
    ft::check (std::abs (time.elapsed() - 3375) < 150, QString ("MA2a : Song loop, zone avec la derniere scene : jusqu'a END (%1 ms)").arg (time.elapsed()));
    ft::wait (50);
    finished();
    ft::check (sq.songEnd().kind == End::Audio, "END est toujours la apres");
    ft::wait (900);                                  // l'attente du moteur de l'export d'avant (4 s) est finie : sinon elle arrete celui-ci
    sq.setSongLoopRange (-1, -1);
    w->moveSongEnd ({});
    fake.clear();
    w->startExport (false, true, false, 2000, 24, false, true, false, 0, true);
    ft::wait (40);
    const auto asked = fake.only ("/fuzzy/proto/export/start");
    const QVariantList args = asked.empty() ? QVariantList() : asked[0].args;
    ft::check (args.size() > 2 && args.last().toInt() == 1 && args[args.size() - 2].toInt() == 0 && args[1].toString().endsWith (" - Audio_loop.wav") && args[2].toString().isEmpty(), "un tour de la boucle : demande au moteur, sans fichier de groupe ; " + args.value (1).toString().section ('/', -1));
    time.restart();
    emit w->engine->exportReady (48000);
    ft::wait (30);
    const auto from = fake.only ("/fuzzy/proto/clip/play");
    const auto loop = fake.only ("/fuzzy/proto/clip/loop");
    ft::check (! from.empty() && std::abs (from.back().args[0].toDouble() - 1.1) < 1e-3 && ! loop.empty() && std::abs (loop.back().args[1].toDouble() - 2.8) < 1e-3, "l'audio seul, en boucle");
    while (w->transport->playing() && time.elapsed() < 8000) ft::wait (5);
    ft::check (std::abs (time.elapsed() - 3600) < 250 && fake.hits().empty(), QString ("un tour pour rien, un tour ecrit, aucune note : %1 ms").arg (time.elapsed()));
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/export/stop") == 1, "le moteur ferme le fichier");
    finished();
    ft::check (w->exportRun.phase == 0 && sq.songMode() && w->transport->multiFollowsSong(), "tout revient comme avant");
})
