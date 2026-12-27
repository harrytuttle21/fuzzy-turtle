// F1 (26/12) : la ligne AUDIO de Songs a l'en-tete de Multi Audio (volume, vumetre, pan, FX, hauteur, ordre) et ses options.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#undef private
#include "harness.h"
#include "transport.h"

#include <QCheckBox>
#include <QElapsedTimer>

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
}

FT_TEST_MAIN ("f1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    w->transport->setBpm (120);
    auto& st = w->state;
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    using H = audio::TrackHeader;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    seq::Scene sc;
    sc.used = true;
    sc.name = "Intro";
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 0, 1, 4 } });
    for (const char* name : { "Vocals", "Guitar", "Keys" })
    {
        w->addMultiTrack();
        session::Clip c;
        c.file = QString ("/x/%1.wav").arg (name);
        c.start = 2.0 * st.multi.size();
        c.length = 6;
        for (int i = 0; i < 256; ++i)
            c.peaks.append ((float) std::abs (std::sin (i * 0.3)));
        st.multi.back().name = name;
        st.multi.back().clips.append (c);
    }
    v->setAudioOpen (true);
    w->songDock->raise();
    w->refreshAll();
    ft::wait (80);

    ft::section ("1. Le meme en-tete que dans Multi Audio");
    ft::check (v->audioHeader (0).button (H::Arm).isEmpty() && ! m->buttonRect (0, 2).isEmpty(), "pas de R dans Songs ; toujours dans Multi Audio");
    for (const int width : { SongView::kLabelMin, SongView::kLabelDefault, SongView::kLabelMax })
    {
        v->setLabelWidth (width);
        const H h = v->audioHeader (0);
        const bool apart = ! h.button (H::Solo).intersects (h.button (H::Fx)) && ! h.button (H::Fx).intersects (h.pan()) && ! h.pan().intersects (h.meter())
                        && ! h.fader().isEmpty() && ! h.fader().intersects (h.pan()) && ! h.fader().adjusted (0, 0, 4, 0).intersects (h.meter());
        ft::check (apart && v->audioHeadRect (0).contains (h.meter()) && v->audioHeadRect (0).contains (h.pan()), QString ("colonne de %1 points : rien ne se touche").arg (width));
    }
    v->setLabelWidth (SongView::kLabelDefault);
    shot ("f1.png", w->songDock);

    ft::section ("2. Volume et pan");
    fake.clear();
    QRectF f = v->audioHeader (1).fader();
    drag (v, { f.left() + f.width() * 100 / 127, f.center().y() }, { f.left() + f.width() * 50 / 127, f.center().y() });
    ft::check (st.multi[1].volume == 50 && st.multi[0].volume == 100, QString ("volume tire a 50 (%1)").arg (st.multi[1].volume));
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/clip/track") > 0, "le moteur le recoit");
    for (int i = 0; i < 100 && ! w->projectModified; ++i)   // compare en arriere-plan, de temps en temps
        ft::wait (50);
    ft::check (w->projectModified, "le projet est a enregistrer");
    send (v, QEvent::MouseButtonDblClick, v->audioHeader (1).fader().center(), Qt::LeftButton);
    ft::check (st.multi[1].volume == 100 && v->headTrack < 0, "double-clic : 100");
    QPointF c = v->audioHeader (0).pan().center();
    drag (v, c, c - QPointF (0, 20));
    ft::check (st.multi[0].pan == 84, QString ("pan : 20 points vers le haut = R20 (%1)").arg (st.multi[0].pan));
    send (v, QEvent::MouseButtonDblClick, c, Qt::LeftButton);
    ft::check (st.multi[0].pan == 64, "double-clic : au centre");
    {
        f = v->audioHeader (2).fader();
        QWheelEvent e (f.center(), v->mapToGlobal (f.center()), {}, { 0, 120 }, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        const int bar = v->barWidth();
        QApplication::sendEvent (v, &e);
        ft::check (st.multi[2].volume == 101 && v->barWidth() == bar, "Cmd + molette sur le volume : + 1, sans zoomer");
    }

    ft::section ("3. M, S, FX, vumetre");
    drag (v, v->audioHeader (0).button (H::Mute).center(), v->audioHeader (0).button (H::Mute).center());
    ft::check (st.multi[0].mute && v->audioOptionOn (SongView::UnMute), "M ; A/M s'allume");
    drag (v, v->audioHeader (1).button (H::Solo).center(), v->audioHeader (1).button (H::Solo).center());
    ft::check (st.multi[1].solo && ! v->audioHeard (2) && v->audioOptionOn (SongView::UnSolo), "S ; A/S s'allume");
    drag (v, v->audioOptionRect (SongView::UnMute).center(), v->audioOptionRect (SongView::UnMute).center());
    drag (v, v->audioOptionRect (SongView::UnSolo).center(), v->audioOptionRect (SongView::UnSolo).center());
    ft::check (! st.multi[0].mute && ! st.multi[1].solo && ! v->audioOptionOn (SongView::UnMute) && ! v->audioOptionOn (SongView::UnSolo), "A/M et A/S remettent tout");
    int asked = -1;
    QObject::disconnect (m, &MultiView::trackFxRequested, nullptr, nullptr);   // sinon le menu attend
    QObject::connect (m, &MultiView::trackFxRequested, w.get(), [&] (int t, const QPoint&) { asked = t; });
    drag (v, v->audioHeader (2).button (H::Fx).center(), v->audioHeader (2).button (H::Fx).center());
    ft::check (asked == 2 && v->headTrack < 0, "FX : le menu des effets de cette piste");
    std::vector<float> peaks (16, 0.0f);
    peaks[1] = 0.5f;
    emit w->engine->multiMeters (peaks);
    ft::check (v->meters.level[1] > 0.4f && m->meters.level[1] > 0.4f, "vumetre dans les deux vues");
    ft::wait (3600);
    ft::check (v->meters.level[1] == 0 && ! v->meterTimer.isActive(), "il redescend, puis plus rien ne travaille");

    ft::section ("4. Hauteur et ordre des pistes");
    double y = v->audioHeadRect (0).bottom();
    drag (v, { 60, y - 1 }, { 60, y + 39 });
    ft::check (st.multi[0].height == 96 && std::abs (v->audioHeadRect (1).top() - v->audioHeadRect (0).top() - 96) < 0.01, QString ("bas de l'en-tete tire : 96 (%1)").arg (st.multi[0].height));
    ft::check (std::abs (m->trackHeight (0) - 96) < 0.01, "la meme dans Multi Audio");
    m->setAllTrackHeights (40);
    ft::check (v->audioHeader (0).fader().isEmpty() && v->audioH() == 24 + 3 * 40, "petites pistes : le volume se cache, comme dans Multi Audio");
    m->setAllTrackHeights (56);
    const auto names = [&] { QStringList out; for (const auto& t : st.multi) out << t.name; return out.join (" "); };
    drag (v, { 70, v->audioHeadRect (0).top() + 8 }, { 70, v->audioHeadRect (2).center().y() });
    ft::check (names() == "Guitar Keys Vocals", "nom tire tout en bas : " + names());
    drag (v, { 70, v->audioHeadRect (1).top() + 8 }, { 70, v->audioHeadRect (1).top() + 10 });
    ft::check (names() == "Guitar Keys Vocals", "simple clic sur le nom : rien ne bouge");

    ft::section ("5. Options sur la ligne AUDIO");
    const auto click = [&] (int k) { drag (v, v->audioOptionRect (k).center(), v->audioOptionRect (k).center()); };
    click (SongView::AddTrack);
    ft::check (st.multi.size() == 4, "+ Track");
    w->undo (false);
    ft::check (st.multi.size() == 3, "Cmd+Z");
    click (SongView::FreeRun);
    ft::check (! w->transport->multiFollowsSong() && w->multiFreeRun->isChecked() && v->audioOptionOn (SongView::FreeRun), "Free run : aussi coche dans Multi Audio");
    shot ("f1-free.png", w->songDock);
    click (SongView::FreeRun);
    ft::check (w->transport->multiFollowsSong(), "eteint");
    click (SongView::SoloAll);
    ft::check (st.soloAll && w->soloAllBox->isChecked(), "Solo affects all");
    st.groupSolo[0] = true;
    w->refreshMuteSolo();
    ft::check (! v->audioHeard (0), "un groupe en solo : les pistes audio sont grises");
    st.groupSolo[0] = false;
    click (SongView::SoloAll);
    w->refreshMuteSolo();
    ft::check (v->audioHeard (0), "tout revient");
    v->setAudioOpen (false);
    ft::check (v->audioOptionAt ({ v->audioOptionRect (0).center() }) < 0, "repliee : pas de boutons caches");
    v->setAudioOpen (true);
    ft::check (v->audioTip (v->audioHeader (0).fader().center()).contains ("100 (0.0 dB)") && v->audioTip (v->audioOptionRect (SongView::FreeRun).center()).contains ("straight on"), "info-bulles");

    ft::section ("6. Les vumetres ne redessinent que leur colonne");
    {
        QPixmap to (v->size());
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 20; ++i)
            v->render (&to);
        const double all = t.nsecsElapsed() / 20e6;
        const QRect part = v->audioHeadRect (0).united (v->audioHeadRect (2)).toRect();
        const QImage before = v->grab (part).toImage();
        t.restart();
        for (int i = 0; i < 20; ++i)
            v->render (&to, {}, QRegion (part));
        const double one = t.nsecsElapsed() / 20e6;
        const QImage whole = v->grab().toImage().copy (part);
        ft::check (one < all, QString ("tout : %1 ms, colonne : %2 ms").arg (all, 0, 'f', 2).arg (one, 0, 'f', 2));
        int off = 0;
        for (int yy = 0; yy < std::min (before.height(), whole.height()); ++yy)
            for (int xx = 0; xx < std::min (before.width(), whole.width()); ++xx)
                off += before.pixel (xx, yy) != whole.pixel (xx, yy);
        ft::check (off < 60, QString ("meme image dans les deux cas (%1 points d'ecart)").arg (off));
    }
    w->multiDock->raise();
    ft::wait (50);
    shot ("f1-multi.png", w->multiDock);
})
