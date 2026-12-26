// F2 (26/12) : dans Songs : fondus des blocs audio, Cmd+Z du volume et du pan, tete de lecture de l'audio quand il va seul,
// curseur apres la fin du morceau, apercu + regle + ligne SONG toujours visibles ; View > Mix Sounds.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#undef private
#include "harness.h"
#include "transport.h"

#include <QElapsedTimer>
#include <QScrollArea>

namespace
{
void send (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButtons held)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b)
{
    send (v, QEvent::MouseButtonPress, a, Qt::LeftButton);
    if (a != b)
    {
        send (v, QEvent::MouseMove, (a + b) / 2, Qt::LeftButton);
        send (v, QEvent::MouseMove, b, Qt::LeftButton);
    }
    send (v, QEvent::MouseButtonRelease, b, Qt::NoButton);
    ft::wait (10);
}
bool near (double a, double b, double by = 0.02) { return std::abs (a - b) < by; }
}

FT_TEST_MAIN ("f2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    auto& st = w->state;
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0].note = 36;
    seq::Scene sc;
    sc.used = true;
    for (int g = 0; g < 8; ++g)
    {
        w->sequencer.setPatternAt (g, 0, p);
        sc.pattern[(size_t) g] = 0;
    }
    sc.name = "Intro";
    w->sequencer.setScene (0, sc);
    sc.name = "Refrain";
    w->sequencer.setScene (1, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 1, 1, 4 } });
    for (const char* name : { "Vocals", "Guitar" })
    {
        w->addMultiTrack();
        session::Clip c;
        c.file = QString ("/x/%1.wav").arg (name);
        c.start = 2.0 * st.multi.size();
        c.length = 6;
        for (int i = 0; i < 256; ++i)
            c.peaks.append ((float) (0.3 + 0.6 * std::abs (std::sin (i * 0.3))));
        st.multi.back().name = name;
        st.multi.back().clips.append (c);
    }
    v->setAudioOpen (true);
    w->songDock->raise();
    w->refreshAll();
    ft::wait (80);
    v->setBarWidth (100);                            // 2 s : 50 points par seconde

    ft::section ("1. Fondus");
    const auto handle = [&] (int t, int side)
    {
        double in = 0;
        double out = 0;
        v->audioClipFades (t, 0, in, out);
        return audio::fadeHandle (v->audioClipRect (t, 0), in * v->pxPerSec(), out * v->pxPerSec(), side).center();
    };
    auto& c0 = st.multi[0].clips[0];
    QPointF h = handle (0, 0);
    drag (v, h, h + QPointF (50, 0));
    ft::check (near (st.multi[0].clips[0].fadeIn, 1, 0.12) && c0.fadeOut == 0 && near (c0.start, 2), QString ("ouverture tiree : 1 s environ (%1), le bloc n'a pas bouge").arg (c0.fadeIn));
    h = handle (0, 1);
    drag (v, h, h - QPointF (100, 0));
    ft::check (near (c0.fadeOut, 2, 0.12) && near (c0.shown(), 6), QString ("fermeture : 2 s environ (%1), le bloc garde sa longueur").arg (c0.fadeOut));
    shot ("f2-fondus.png", w->songDock);
    h = handle (0, 0);
    drag (v, h, h + QPointF (600, 0));
    ft::check (near (c0.fadeIn + c0.fadeOut, 6), "les deux fondus ne se croisent pas");
    w->undo (false);
    ft::check (near (c0.fadeIn, 1, 0.12), "Cmd+Z : un fondu a la fois");
    w->undo (false);
    w->undo (false);
    ft::check (c0.fadeIn == 0 && c0.fadeOut == 0, "tout revient");
    {
        m->reveal (0, 0, 2);
        const QRectF a = m->clipRect (0, 0);
        ft::check (m->fadeHandleRect (0, 0, 0) == audio::fadeHandle (a, 0, 0, 0), "Multi Audio : les memes poignees");
    }
    const QRectF body = v->audioClipRect (0, 0);
    drag (v, body.center(), body.center() + QPointF (100, 0));
    ft::check (near (c0.start, 4), "ailleurs dans le bloc : on le deplace toujours");
    w->undo (false);

    ft::section ("2. Cmd+Z du volume et du pan, dans les deux vues");
    const auto steps = [&] { return (int) w->undoStack.size(); };
    int before = steps();
    QRectF f = v->audioHeader (0).fader();
    drag (v, { f.left() + f.width() * 100 / 127, f.center().y() }, { f.left() + f.width() * 40 / 127, f.center().y() });
    ft::check (st.multi[0].volume == 40 && steps() == before + 1, "volume tire dans Songs : une seule etape");
    w->undo (false);
    ft::check (st.multi[0].volume == 100, "Cmd+Z : 100");
    w->undo (true);
    ft::check (st.multi[0].volume == 40, "Cmd+Shift+Z : 40");
    w->undo (false);
    before = steps();
    QPointF k = v->audioHeader (1).pan().center();
    drag (v, k, k - QPointF (0, 30));
    ft::check (st.multi[1].pan == 94 && steps() == before + 1, "pan : une etape");
    w->undo (false);
    ft::check (st.multi[1].pan == 64 && st.multi[1].volume == 100, "Cmd+Z : au centre");
    w->multiDock->raise();
    ft::wait (30);
    before = steps();
    f = m->faderRect (1);
    drag (m, { f.left() + f.width() * 100 / 127, f.center().y() }, { f.left() + f.width() * 60 / 127, f.center().y() });
    ft::check (st.multi[1].volume == 60 && steps() == before + 1, QString ("Multi Audio : volume (%1)").arg (st.multi[1].volume));
    w->undo (false);
    ft::check (st.multi[1].volume == 100, "Cmd+Z");
    drag (m, m->panRect (0).center(), m->panRect (0).center() - QPointF (0, 10));
    w->undo (false);
    ft::check (st.multi[0].pan == 64, "Multi Audio : pan, Cmd+Z");
    before = steps();
    f = m->faderRect (1);
    const QPointF same (f.left() + f.width() * 100 / 127, f.center().y());
    drag (m, same, same);
    ft::check (steps() == before, "clic sans rien changer : pas d'etape");
    w->mixLast.clear();
    for (int i = 0; i < 5; ++i)
    {
        QWheelEvent e (f.center(), m->mapToGlobal (f.center()), {}, { 0, -120 }, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent (m, &e);
    }
    ft::check (st.multi[1].volume == 95 && steps() == before + 1, "5 crans de molette : une seule etape");
    w->undo (false);
    ft::check (st.multi[1].volume == 100, "Cmd+Z : 100");
    before = steps();
    st.multi[0].mute = true;
    emit m->trackMuteSoloChanged();
    ft::check (steps() == before, "M et S : pas d'etape (choix 1a)");
    st.multi[0].mute = false;
    emit m->trackMuteSoloChanged();
    w->songDock->raise();
    ft::wait (30);

    ft::section ("3. Ou en est l'audio, PLAY SONG eteint ; curseur apres la fin");
    w->setSongMode (false);
    ft::check (v->audioAlone() && v->audioHeadX() < 0, "a l'arret, au debut : pas de trait");
    const double y = SongView::kRulerH - 8;
    drag (v, { v->xOfSec (18.1), y }, { v->xOfSec (18.1), y });
    ft::check (near (w->transport->multiSeconds(), 18, 0.13) && near (v->audioHeadX(), v->xOfSec (w->transport->multiSeconds()), 0.5),
               QString ("clic apres la fin (16 s) : l'audio partira de 18 s (%1)").arg (w->transport->multiSeconds()));
    shot ("f2-tete.png", w->songDock);
    ft::check (near (m->playheadSeconds(), w->transport->multiSeconds()), "Multi Audio montre la meme place");
    drag (v, { v->xOfSec (5.05), y }, { v->xOfSec (5.05), y });
    ft::check (near (w->transport->multiSeconds(), 5, 0.13) && w->sequencer.songCursorRow() == 40, "dans le morceau, a l'arret : le curseur et l'audio ensemble");
    w->transport->play();
    ft::wait (300);
    const double x1 = v->audioHeadX();
    ft::wait (300);
    ft::check (v->audioHeadX() > x1 + 5, "en lecture : le trait avance");
    const double now = w->transport->multiSeconds();
    drag (v, { v->xOfSec (18.1), y }, { v->xOfSec (18.1), y });
    drag (v, { v->xOfSec (12.1), y }, { v->xOfSec (12.1), y });
    ft::check (w->transport->multiSeconds() < now + 1.5, "en lecture : un clic ne fait pas sauter l'audio");
    w->transport->stop();
    w->setSongMode (true);
    ft::check (! v->audioAlone() && v->audioHeadX() < 0, "PLAY SONG allume : une seule tete, l'orange");
    drag (v, { v->xOfSec (18.1), y }, { v->xOfSec (18.1), y });
    ft::check (w->sequencer.songCursorRow() == 127, QString ("PLAY SONG : apres la fin, le curseur reste au bout, comme avant (%1)").arg (w->sequencer.songCursorRow()));
    w->transport->setMultiFollowsSong (false);
    ft::check (v->audioAlone(), "Free run : l'audio a sa tete a lui");
    w->transport->setMultiFollowsSong (true);
    w->setSongMode (false);

    ft::section ("4. Regle et scenes toujours visibles");
    auto* view = v->parentWidget();
    QScrollArea* area = nullptr;
    for (QWidget* q = view; q && ! area; q = q->parentWidget())
        area = qobject_cast<QScrollArea*> (q);
    m->setAllTrackHeights (200);
    v->update();
    ft::wait (80);
    ft::check (area && area->verticalScrollBar()->maximum() > 150, QString ("il y a de quoi descendre (%1)").arg (area ? area->verticalScrollBar()->maximum() : -1));
    const QRect top (0, 0, view->width() - 20, SongView::kRulerH + v->songH());
    const QImage still = view->grab (top).toImage();
    ft::check (v->stuck() == 0, "en haut : rien ne change");
    area->verticalScrollBar()->setValue (150);
    ft::wait (40);
    const QImage kept = view->grab (top).toImage();
    int off = 0;
    for (int yy = 0; yy < still.height(); ++yy)
        for (int xx = 0; xx < still.width(); ++xx)
            off += still.pixel (xx, yy) != kept.pixel (xx, yy);
    ft::check (v->stuck() == 150 && off < 40, QString ("descendu de 150 : le haut est le meme (%1 points d'ecart)").arg (off));
    shot ("f2-fixe.png", w->songDock);
    v->selectOnly (0);
    const QPointF second (v->xOfSec (10), 150 + SongView::kRulerH + 15);
    drag (v, second, second);
    ft::check (v->selected == 1, "clic sur une scene de la partie fixe : elle est choisie");
    drag (v, { v->xOfSec (7.05), 150 + y }, { v->xOfSec (7.05), 150 + y });
    ft::check (w->sequencer.songCursorRow() == 56, QString ("clic sur la regle : le curseur (%1)").arg (w->sequencer.songCursorRow()));
    {
        const QRectF fr = v->audioHeader (1).pan();   // un geste commence dessous passe sous la partie fixe
        area->verticalScrollBar()->setValue (std::min (area->verticalScrollBar()->maximum(), (int) fr.top() - SongView::kRulerH - v->songH() - 10));
        ft::wait (40);
        k = v->audioHeader (1).pan().center();
        ft::check (v->unstuck (k) == k, "le pan est sous la partie fixe");
        drag (v, k, k - QPointF (0, 40));
        ft::check (st.multi[1].pan == 104, QString ("pan tire jusque dans la partie fixe : + 40, sans saut (%1)").arg (st.multi[1].pan));
        w->undo (false);
        const QPointF hidden (100, v->stuck() + 20);
        ft::check (v->unstuck (hidden).y() == 20, "ce qui est cache dessous ne se clique pas");
    }
    {
        QMimeData mime;
        mime.setData ("application/x-fuzzy-scene", "1");
        const QPoint at ((int) v->xOfSec (15.9), (int) v->stuck() + SongView::kRulerH + 15);
        QDragEnterEvent in (at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &in);
        QDragMoveEvent over (at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &over);
        QDropEvent out (at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &out);
        ft::wait (20);
        ft::check (w->sequencer.song().size() == 3 && over.isAccepted(), "scene deposee sur la partie fixe : ajoutee");
        w->undo (false);
    }
    w->songShowColumns (true);
    ft::wait (60);
    area->verticalScrollBar()->setValue (area->verticalScrollBar()->maximum());
    ft::wait (40);
    ft::check (v->stuck() == area->verticalScrollBar()->value() || v->stuck() == 0, "Columns : pareil");
    shot ("f2-columns.png", w->songDock);
    w->songShowColumns (false);
    area->verticalScrollBar()->setValue (0);
    m->setAllTrackHeights (56);

    ft::section ("5. Temps de dessin du trait de l'audio");
    {
        v->update();
        ft::wait (40);
        QPixmap to (v->size());
        QElapsedTimer t;
        const auto cost = [&] (const QRegion& r)
        {
            t.start();
            for (int i = 0; i < 20; ++i)
                v->render (&to, {}, r);
            return t.nsecsElapsed() / 20e6;
        };
        const double all = cost (QRegion (v->rect())), strip = cost (QRegion (400, SongView::kRulerH + v->songH(), 15, (int) v->audioH()));
        ft::check (strip < all && strip < 3, QString ("tout : %1 ms, la bande : %2 ms").arg (all, 0, 'f', 2).arg (strip, 0, 'f', 2));
    }

    ft::section ("6. View > Mix Sounds");
    QMenu menu;
    w->buildViewMenu (&menu);
    QAction* mix = nullptr;
    for (auto* a : menu.actions())
        if (a->text() == "Mix Sounds")
            mix = a;
    w->soundMixDock->close();
    if (mix)
        mix->trigger();
    ft::wait (40);
    ft::check (mix && w->soundMixDock->isVisible(), "il rouvre l'onglet");
})
