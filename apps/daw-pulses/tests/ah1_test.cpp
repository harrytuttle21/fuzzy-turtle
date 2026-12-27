// AH1 (27/12) : pistes audio au plus court (18 points : nom, M, S) ou au plus haut (220), dans Songs et Multi Audio.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#include "multi_view.h"
#undef private
#include "harness.h"
#include "transport.h"

namespace
{
void click (QWidget* v, QPointF p)
{
    for (const auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
    {
        QMouseEvent e (type, p, v->mapToGlobal (p), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent (v, &e);
    }
    ft::wait (15);
}
}

FT_TEST_MAIN ("ah1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    auto& st = w->state;
    SongView* v = w->songView;
    MultiView* m = w->multiView;
    using H = audio::TrackHeader;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    seq::Scene sc;
    sc.used = true;
    sc.name = "Intro";
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 8 } });
    const std::vector<int> mine { 40, 96, 56, 130 };
    for (int t = 0; t < 4; ++t)
    {
        session::MultiTrack tr;
        tr.name = QStringList { "Guitar", "A very long name of a track", "Keys", "Vocals" }[t];
        tr.height = mine[(size_t) t];
        tr.sends[0] = t == 1 ? 80 : 0;
        session::Clip c;
        c.file = "/x/take.wav"; c.start = 1.0 + t; c.length = c.keep = 9;
        for (int i = 0; i < 400; ++i) c.peaks << 0.2f + 0.6f * float (std::abs (std::sin (i * 0.2)));
        tr.clips.append (c);
        st.multi.append (tr);
    }
    v->setAudioOpen (true);
    w->showLeftTab (7);
    w->multiChanged();
    ft::wait (60);
    const auto heights = [&] { std::vector<int> h; for (const auto& t : st.multi) h.push_back (t.height); return h; };
    const std::vector<int> low (4, 18);
    const std::vector<int> high (4, 220);
    auto* shortest = w->findChild<QPushButton*> ("tracksShortest");
    auto* tallest = w->findChild<QPushButton*> ("tracksTallest");
    const auto option = [&] (int k) { click (v, v->audioOptionRect (k).center()); };

    ft::section ("1. Au plus court, depuis Songs");
    ft::check (shortest && tallest && ! shortest->isChecked() && ! v->audioOptionOn (SongView::Shortest), "deux boutons, eteints");
    option (SongView::Shortest);
    ft::check (heights() == low && v->audioH() == v->audioHeadH() + 4 * 18, "les 4 pistes a 18 points");
    ft::check (shortest->isChecked() && ! tallest->isChecked() && v->audioOptionOn (SongView::Shortest), "bouton allume dans les deux vues");
    ft::check (std::abs (m->trackHeight (2) - 18) < 0.01, "la meme hauteur dans Multi Audio");
    shot ("ah1-songs.png", v);

    ft::section ("2. Ce qui reste dans l'en-tete");
    for (int view = 0; view < 2; ++view)
    {
        const H h = view == 0 ? v->audioHeader (1) : m->header (1);
        const QRectF box = view == 0 ? v->audioHeadRect (1) : m->headerRect (1);
        ft::check (box.contains (h.button (H::Mute)) && box.contains (h.button (H::Solo)) && ! h.button (H::Mute).intersects (h.button (H::Solo)) && ! h.button (H::Solo).intersects (h.meter()), view == 0 ? "Songs : M et S dans la piste, a part" : "Multi Audio : pareil");
        ft::check (h.pan().isEmpty() && h.fader().isEmpty() && h.sends().isEmpty() && h.button (H::Fx).isEmpty() && h.partAt ({ 1, 1 }) == H::None, "volume, pan, FX, envois : caches, et rien a toucher par erreur");
    }
    click (v, v->audioHeader (1).button (H::Mute).center());
    ft::check (st.multi[1].mute && ! st.multi[0].mute && ! st.multi[2].mute && heights() == low, "clic sur M : la bonne piste");
    w->multiDock->show(); w->multiDock->raise();
    ft::wait (60);
    click (m, m->header (2).button (H::Solo).center());
    ft::check (st.multi[2].solo && heights() == low, "Multi Audio : clic sur S");
    click (m, m->header (1).button (H::Mute).center());
    ft::check (! st.multi[1].mute, "et M");
    st.multi[2].solo = false;
    shot ("ah1-multi.png", w->multiDock);

    ft::section ("3. Le meme bouton : les hauteurs d'avant");
    shortest->click();
    ft::check (heights() == mine && ! shortest->isChecked(), "elles reviennent, une par une");
    tallest->click();
    ft::check (heights() == high && tallest->isChecked() && std::abs (v->audioHeadRect (1).height() - 220) < 0.01, "au plus haut : 220");
    shortest->click();
    ft::check (heights() == low && ! tallest->isChecked(), "de l'un a l'autre directement");
    shortest->click();
    ft::check (heights() == mine, "puis les siennes, pas 220");

    ft::section ("4. Piste ajoutee, projet rouvert");
    shortest->click();
    session::MultiTrack more;
    more.name = "New";
    st.multi.append (more);
    shortest->click();
    ft::check (st.multi[4].height == 18 && st.multi[1].height == 18, "une piste ajoutee a 56 : le bouton les met d'abord toutes a 18");
    shortest->click();
    ft::check (heights() == std::vector<int> { 40, 96, 56, 130, 56 }, "encore une fois : les siennes sont toujours la, et 56 pour la nouvelle");
    st.multi.removeLast();
    m->setAllTrackHeights (18);
    QString error;
    w->project.name = "P";
    w->project.fromApp (w->sequencer, st, 120);
    ft::check (w->project.save (tmp.path(), error), "enregistre " + error);
    const QString path = w->project.file;
    for (auto& t : st.multi) t.height = 56;
    w->openProjectFile (path, true);
    ft::check (heights() == low, "rouvert : toujours a 18");
    w->heightsProject = "autre";
    w->multiChanged();
    shortest->click();
    ft::check (heights() == std::vector<int> (4, 56), "projet ouvert deja au plus court : le bouton rend la hauteur normale");

    ft::section ("5. Tirer une piste, le Zoom V");
    ft::check (MultiView::kMinHeight == H::kMinHeight && MultiView::kMaxHeight == H::kMaxHeight, "memes limites partout");
    m->setAllTrackHeights (18);
    ft::check (m->resizeBandAt ({ 40, m->headerRect (0).bottom() }) == 0 && m->resizeBandAt (m->header (0).button (H::Mute).center()) < 0, "le bas de l'en-tete se tire encore, sans gener M");
    st.multi.clear();
    shortest->click();
    ft::check (true, "aucune piste : rien, pas de plantage");
})
