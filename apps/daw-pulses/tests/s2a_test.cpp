// S2a (26/12) : l'audio dans la timeline de Songs : voir, deplier, deplacer, rogner, deposer, annuler ; aimantation commune.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#undef private
#include "harness.h"
#include "audio_blocks.h"
#include "transport.h"

#include <QComboBox>
#include <QMimeData>

namespace
{
void send (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButtons held, Qt::KeyboardModifiers mods)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, mods);
    QApplication::sendEvent (v, &e);
}
void press (QWidget* v, QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier) { send (v, QEvent::MouseButtonPress, p, Qt::LeftButton, m); }
void move (QWidget* v, QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier) { send (v, QEvent::MouseMove, p, Qt::LeftButton, m); }
void release (QWidget* v, QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier) { send (v, QEvent::MouseButtonRelease, p, Qt::NoButton, m); }
void drag (QWidget* v, QPointF a, QPointF b, Qt::KeyboardModifiers m = Qt::NoModifier)
{
    press (v, a, m);
    move (v, (a + b) / 2, m);
    move (v, b, m);
    release (v, b, m);
    ft::wait (20);
}
bool near (double a, double b) { return std::abs (a - b) < 0.0011; }
}

FT_TEST_MAIN ("s2a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    QTemporaryDir tmp;
    w->resize (1500, 900);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    seq::Scene sc;
    sc.used = true;
    sc.name = "Intro";
    w->sequencer.setScene (0, sc);
    sc.name = "Refrain";
    w->sequencer.setScene (2, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 2, 1, 4 }, { 0, 1, 4 } });
    w->songDock->raise();
    w->refreshAll();
    ft::wait (100);
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    auto& st = w->state;
    const double top = SongView::kRulerH + v->songH();
    const auto shot = [&] (const char* name) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) w->songDock->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };

    ft::section ("1. Rien tant qu'il n'y a pas d'audio");
    ft::check (! v->audioShown() && v->audioH() == 0 && v->lanesTop() == top, "sans audio : la timeline ne change pas");
    const auto clip = [&] (const char* name, double start, double length)
    {
        session::Clip c;
        c.file = tmp.path() + "/" + name;
        c.start = start;
        c.length = length;
        c.bpm = 120;
        for (int i = 0; i < 256; ++i)
            c.peaks.append ((float) (0.25 + 0.7 * std::abs (std::sin (i * 0.21))));
        return c;
    };
    w->addMultiTrack();
    w->addMultiTrack();
    ft::check (v->audioShown(), "F1 : la ligne vient des la premiere piste, meme vide");
    st.multi[0].name = "Vocals";
    st.multi[1].name = "Guitar";
    st.multi[0].clips.append (clip ("voix.wav", 2, 6));
    st.multi[1].clips.append (clip ("guitare.wav", 8, 8));
    w->multiChanged();
    ft::check (v->audioShown() && v->audioH() == 40 && v->lanesTop() == top + 40, "un bloc : la ligne AUDIO, repliee, 40 points");
    shot ("s2a-repliee.png");

    ft::section ("2. Deplier, replier, vue Columns");
    drag (v, { 30, top + 20 }, { 30, top + 20 });
    ft::check (v->audioOpen && v->audioH() == 24 + 2 * 56 && QSettings().value ("song/audioOpen").toBool(), "clic sur AUDIO : une ligne par piste, retenu");
    ft::check (v->lanesTop() == top + 136, "les groupes descendent");
    w->songShowColumns (true);
    ft::check (! v->audioShown(), "Columns : pas de ligne audio");
    w->songShowColumns (false);
    ft::wait (30);
    shot ("s2a-depliee.png");

    ft::section ("3. Deplacer");
    const auto mid = [&] (int t, int i) { return v->audioClipRect (t, i).center(); };
    const double bar = v->barPx;                     // a 120 : une mesure = 2 s
    QPointF a = mid (0, 0);
    press (v, a);
    ft::check (v->audioPicked() && v->audioTrack == 0, "clic : le bloc est choisi");
    move (v, a + QPointF (bar * 1.1, 0));
    move (v, a + QPointF (bar * 1.1, 0));
    ft::check (near (v->guide, 4) && near (st.multi[0].clips[0].start, 2), "pendant le geste : le trait est a 4 s, le bloc n'a pas encore bouge");
    ft::check (v->placeText (v->guide).startsWith ("bar 3") && v->placeText (v->guide).contains ("Intro"), "le repere : " + v->placeText (v->guide));
    ft::check (v->placeText (8).contains ("Refrain") && v->placeText (8).startsWith ("bar 5"), "scene suivante : " + v->placeText (8));
    ft::check (v->placeText (8.625).startsWith ("bar 5.2.2"), "au milieu d'un temps : " + v->placeText (8.625));
    ft::check (v->placeText (100).startsWith ("bar 51") && ! v->placeText (100).contains ("S"), "apres la fin du morceau : " + v->placeText (100));
    shot ("s2a-geste.png");
    release (v, a + QPointF (bar * 1.1, 0));
    ft::check (near (st.multi[0].clips[0].start, 4) && v->guide < 0, "lache : a la mesure 3");
    w->undo (false);
    ft::check (near (st.multi[0].clips[0].start, 2), "Cmd+Z : revenu a 2 s");
    a = mid (0, 0);
    drag (v, a, a + QPointF (bar * 3, 56));
    ft::check (st.multi[0].clips.isEmpty() && st.multi[1].clips.size() == 2 && near (st.multi[1].clips[1].start, 8), "vers l'autre piste");
    ft::check (v->audioTrack == 1 && v->audioClip == 1, "il reste choisi");
    w->undo (false);
    ft::check (st.multi[0].clips.size() == 1 && near (st.multi[0].clips[0].start, 2) && ! v->audioPicked(), "Cmd+Z : revenu sur sa piste");
    a = mid (0, 0);
    drag (v, a, a - QPointF (bar * 6, 0));
    ft::check (near (st.multi[0].clips[0].start, 0), "jamais avant le debut");
    w->undo (false);

    ft::section ("4. Aimantation, la meme dans les deux vues");
    w->setAudioSnap (audio::SnapBeat);
    ft::check (m->snap == audio::SnapBeat && v->audioSnap == audio::SnapBeat && w->multiSnap->currentText() == "Snap: Beat", "Beat partout");
    a = mid (0, 0);
    drag (v, a, a + QPointF (bar * 0.27, 0));
    ft::check (near (st.multi[0].clips[0].start, 2.5), QString ("Beat : 2,5 s (%1)").arg (st.multi[0].clips[0].start));
    w->setAudioSnap (audio::SnapStep);
    v->setBarWidth (160);                            // une double croche : 10 points
    a = mid (0, 0);
    drag (v, a, a + QPointF (12, 0));
    ft::check (near (st.multi[0].clips[0].start, 2.625), QString ("1/16 : 2,625 s (%1)").arg (st.multi[0].clips[0].start));
    ft::check (near (m->snapped (3.07), 3.125) && near (v->snapSec (3.07), 3.125), "Multi Audio cale au meme endroit");
    w->setAudioSnap (audio::SnapBar);
    a = mid (0, 0);
    drag (v, a, a + QPointF (7, 0), Qt::ControlModifier);
    ft::check (near (st.multi[0].clips[0].start, 2.625 + 7 / 160.0 * 2), "Cmd tenu : libre");
    v->setBarWidth ((int) bar);
    w->multiSnap->setCurrentIndex (3);
    emit w->multiSnap->activated (3);
    ft::check (v->audioSnap == audio::SnapOff && QSettings().value ("audio/snap").toInt() == audio::SnapOff, "Off choisi dans Multi Audio : Songs suit, retenu");
    ft::check (near (v->snapSec (3.07), 3.07), "Off : rien ne colle");
    w->setAudioSnap (audio::SnapBar);
    ft::check (w->sequencer.song().size() == 3, "la Song n'a pas change");

    ft::section ("5. Raccourcir par les bords");
    st.multi[0].clips[0].start = 2;
    QRectF r = v->audioClipRect (0, 0);
    drag (v, { r.right() - 2, r.center().y() }, { r.right() - bar, r.center().y() });
    ft::check (near (st.multi[0].clips[0].shown(), 4) && near (st.multi[0].clips[0].start, 2), QString ("fin : 4 s jouees (%1)").arg (st.multi[0].clips[0].shown()));
    r = v->audioClipRect (0, 0);
    drag (v, { r.left() + 2, r.center().y() }, { r.left() + bar, r.center().y() });
    const session::Clip& c0 = st.multi[0].clips[0];
    ft::check (near (c0.start, 4) && near (c0.fileIn, 2) && near (c0.shown(), 2), "debut : la fin ne bouge pas, l'entree dans le fichier suit");
    w->undo (false);
    w->undo (false);
    ft::check (near (st.multi[0].clips[0].shown(), 6) && near (st.multi[0].clips[0].fileIn, 0), "deux Cmd+Z : entier");

    ft::section ("6. Mute, Solo, double-clic");
    QPointF b = v->audioMuteBox (1, false).center();
    drag (v, b, b);
    ft::check (st.multi[1].mute && ! st.multi[0].mute && ! v->audioHeard (1), "M de la piste 2");
    drag (v, b, b);
    b = v->audioMuteBox (0, true).center();
    drag (v, b, b);
    ft::check (st.multi[0].solo && ! v->audioHeard (1) && v->audioHeard (0), "S de la piste 1");
    drag (v, b, b);
    ft::check (! st.multi[0].solo && ! st.multi[1].mute, "tout remis");
    w->multiDock->hide();
    send (v, QEvent::MouseButtonDblClick, mid (1, 0), Qt::LeftButton, Qt::NoModifier);
    ft::wait (20);
    ft::check (w->multiDock->isVisible() && m->selTrack == 1 && m->selClip == 0, "double-clic : Multi Audio, sur ce bloc");
    w->songDock->raise();
    ft::wait (20);

    ft::section ("7. Touches : Suppr, copier, coller, dupliquer");
    a = mid (0, 0);
    drag (v, a, a);
    w->songDeleteBlocks();
    ft::check (st.multi[0].clips.isEmpty() && w->sequencer.song().size() == 3, "Suppr : le bloc audio, pas la scene");
    w->undo (false);
    ft::check (st.multi[0].clips.size() == 1, "Cmd+Z : revenu");
    a = mid (0, 0);
    drag (v, a, a);
    w->songDuplicateBlocks();
    ft::check (st.multi[0].clips.size() == 2 && near (st.multi[0].clips[1].start, 8) && v->audioClip == 1, "Cmd+D : a la suite, sur la mesure");
    ft::check (w->sequencer.song().size() == 3, "pas de scene en plus");
    w->undo (false);
    a = mid (0, 0);
    drag (v, a, a);
    w->songCopyBlocks (false);
    w->songPasteBlocks();
    ft::check (st.multi[0].clips.size() == 2 && w->sequencer.song().size() == 3, "Cmd+C, Cmd+V : un bloc audio");
    w->undo (false);
    v->selectOnly (1);
    ft::check (! v->audioPicked(), "choisir une scene : plus d'audio choisi");
    w->songCopyBlocks (false);
    w->songPasteBlocks();
    ft::check (w->sequencer.song().size() == 4 && st.multi[0].clips.size() == 1, "puis copier une scene : colle une scene");
    w->undo (false);

    ft::section ("8. Fichier du Finder");
    QStringList names;
    for (const char* n : { "un.wav", "deux.wav", "notes.txt" })
    {
        names << tmp.path() + "/" + n;
        QFile f (names.last());
        f.open (QIODevice::WriteOnly);
        f.write ("x");
    }
    const auto drop = [&] (QPointF p, const QString& file)
    {
        QMimeData mime;
        mime.setUrls ({ QUrl::fromLocalFile (file) });
        QDragEnterEvent in (p.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &in);
        QDragMoveEvent over (p.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &over);
        const bool shown = v->guide >= 0;
        if (file.endsWith ("un.wav"))
            shot ("s2a-depot.png");
        QDropEvent out (p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &out);
        ft::wait (20);
        return shown;
    };
    const double x20 = v->xOfSec (20.1);
    ft::check (drop ({ x20, v->audioLane (1).center().y() }, names[0]) && st.multi[1].clips.size() == 2 && near (st.multi[1].clips[1].start, 20), "sur la piste 2, mesure 11");
    ft::check (v->guide < 0 && ! v->dropFiles, "le trait est parti");
    drop ({ x20, top + 10 }, names[1]);
    ft::check (st.multi.size() == 3 && st.multi[2].clips.size() == 1, "sur l'en-tete : nouvelle piste");
    ft::check (! drop ({ x20, top + 10 }, names[2]) && st.multi.size() == 3, "un .txt : refuse");
    w->undo (false);
    ft::check (st.multi.size() == 2, "Cmd+Z : la piste repart");
    while (! st.multi.isEmpty())
    {
        st.multi[0].clips.clear();                   // sinon il demande une confirmation
        w->removeMultiTrack (0);
    }
    ft::check (! v->audioShown() && ! v->audioPicked(), "plus de piste : plus de ligne");
    drop ({ v->xOfSec (4.1), v->lanesTop() + 30 }, names[0]);
    ft::check (st.multi.size() == 1 && near (st.multi[0].clips[0].start, 4) && v->audioShown(), "projet sans audio : deposer cree la piste");
    v->setAudioOpen (false);
    st.multi[0].clips[0].length = 4;
    a = mid (0, 0);
    drag (v, a, a + QPointF (bar, 0));
    ft::check (near (st.multi[0].clips[0].start, 6), "repliee avec une seule piste : on deplace aussi");

    ft::section ("8b. Temps de dessin (16 pistes, 64 blocs)");
    {
        const auto keep = st.multi;
        const auto cost = [&]
        {
            QPixmap to (v->size());
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < 20; ++i)
                v->render (&to);
            return t.nsecsElapsed() / 20e6;
        };
        st.multi.clear();
        const double none = cost();
        for (int t = 0; t < 16; ++t)
        {
            session::MultiTrack track;
            track.name = QString ("Audio %1").arg (t + 1);
            for (int i = 0; i < 4; ++i)
                track.clips.append (clip ("x.wav", i * 8, 7.5));
            st.multi.append (track);
        }
        const double folded = cost();
        v->setAudioOpen (true);
        const double split = cost();
        v->setAudioOpen (false);
        st.multi = keep;
        ft::check (folded - none < 15 && split - none < 40, QString ("sans : %1 ms, repliee : %2 ms, depliee : %3 ms").arg (none, 0, 'f', 1).arg (folded, 0, 'f', 1).arg (split, 0, 'f', 1));
    }

    ft::section ("9. Morceau en 3/4, Free run, Song vide");
    seq::Pattern waltz;
    waltz.meter = seq::meterNamed ("3/4");
    waltz.length = seq::kMeters[(size_t) waltz.meter].steps;
    w->sequencer.setPatternAt (0, 5, waltz);
    seq::Scene three;
    three.used = true;
    three.name = "Valse";
    three.pattern.fill (seq::kOff);
    three.pattern[0] = 5;
    w->sequencer.setScene (4, three);
    w->sequencer.setSong ({ { 4, 4, 0 } });
    w->refreshAll();
    ft::check (near (v->snapSec (2.9), 3) && near (m->snapped (2.9), 3), QString ("mesures de 1,5 s : cale a 3 s (%1)").arg (v->snapSec (2.9)));
    ft::check (v->placeText (3).startsWith ("bar 3 ") && v->placeText (3).contains ("Valse"), "repere : " + v->placeText (3));
    w->transport->setMultiFollowsSong (false);
    shot ("s2a-free.png");
    w->transport->setMultiFollowsSong (true);
    w->sequencer.setSong ({});
    w->refreshAll();
    shot ("s2a-vide.png");
    ft::check (v->placeText (0) == "bar 1", "Song vide : " + v->placeText (0));
})
