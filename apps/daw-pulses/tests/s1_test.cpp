// S1 (25/12) : 1a : groupes vides caches dans la timeline de Songs aussi (un seul reglage, garde) ;
// 2b : les notes du pattern allument les pads de l'ecran, tous les groupes en Pad mode, plus doucement qu'une frappe.
#include "harness.h"
#define private public
#define protected public
#include "pad_grid.h"
#undef private
#undef protected

namespace
{
void click (QWidget* v, const QPointF& p)
{
    QMouseEvent a (QEvent::MouseButtonPress, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent (v, &a);
    QMouseEvent b (QEvent::MouseButtonRelease, p, v->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, {});
    QApplication::sendEvent (v, &b);
    ft::wait (60);
}
}

FT_TEST_MAIN ("s1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    ft::giveInstruments (*w, 2);
    auto& sq = w->sequencer;
    seq::Pattern p;
    p.length = 16;
    for (int r = 0; r < 16; r += 8)
        p.rows[(size_t) r][0] = seq::Cell { 60, 100, 1, 0 };          // pad 1 : temps 1 et 3
    p.rows[4][1] = seq::Cell { 60, 100, 1, 0 };                       // pad 2 : temps 2
    p.rows[8][6] = seq::Cell { 60, 100, 6, 0 };                       // pad 7 : note longue
    sq.setPatternAt (0, 0, p);
    sq.setPatternAt (2, 0, p);
    seq::Scene s;
    s.used = true;
    s.pattern[0] = 0;
    s.pattern[2] = 0;
    sq.setScene (0, s);
    sq.setSong ({ { 0, 1, 4 }, { 0, 1, 4 } });
    w->bpmBox->setValue (120);
    w->metroButton->setChecked (false);
    w->resize (1470, 900);
    w->showLeftTab (7);
    ft::wait (300);
    auto* v = w->songView;

    ft::section ("1. Timeline : groupes vides caches, comme dans Columns");
    v->setColumns (false);
    v->update();
    ft::wait (150);
    ft::check (v->lanes() == std::vector<int> { 0, 2 }, "A et C (ils jouent) ; B, D a H caches");
    const QRectF row = v->emptyRow (2);
    ft::check (v->emptyGroups() == 6 && v->minimumHeight() >= row.bottom(), QString ("« + 6 empty groups » a sa place (%1 px)").arg (v->minimumHeight()));
    v->grab().save ("s1_timeline.png");
    w->selectGroup (4);
    ft::wait (100);
    ft::check (v->lanes() == std::vector<int> { 0, 2, 4 } && v->emptyGroups() == 5, "le groupe choisi reste visible, pour y mettre un pattern");
    w->selectGroup (0);
    ft::wait (100);
    QMouseEvent over (QEvent::MouseMove, v->emptyRow (2).center(), v->mapToGlobal (v->emptyRow (2).center()), Qt::NoButton, Qt::NoButton, {});
    QApplication::sendEvent (v, &over);
    ft::check (v->cursor().shape() == Qt::PointingHandCursor, "la main sur la ligne");
    click (v, v->emptyRow (2).center());
    ft::check (v->lanes().size() == 8 && QSettings().value ("song/showEmpty").toBool(), "clic : A a H, et le choix est garde");
    const QRectF hide = v->emptyRow (8);
    ft::wait (60);
    ft::check (v->minimumHeight() >= hide.bottom(), "« Hide empty groups » a sa place en bas");
    v->grab().save ("s1_timeline_all.png");
    v->setColumns (true);
    ft::wait (100);
    ft::check (v->lanes().size() == 8, "Columns : le meme choix (1a)");
    click (v, v->emptyRow (8).center());
    ft::check (v->lanes().size() == 2 && ! QSettings().value ("song/showEmpty").toBool(), "Hide empty groups dans Columns");
    v->setColumns (false);
    ft::wait (100);
    ft::check (v->lanes().size() == 2, "la timeline suit");
    {
        QSettings().setValue ("song/showEmpty", true);
        auto w2 = ft::makeWindow (false);
        ft::check (w2->songView->showEmpty, "garde a l'ouverture suivante");
        QSettings().setValue ("song/showEmpty", false);
    }
    sq.setSong ({});
    v->update();
    ft::wait (60);
    ft::check (v->lanes().size() == 8, "song vide : A a H");

    ft::section ("2. Pads : les notes du pattern les allument");
    auto* pads = w->pads;
    w->setSongMode (false);
    w->selectGroup (0);
    sq.selectPattern (0, 0, false);
    sq.selectPattern (2, 0, false);
    w->selectSound (5);
    ft::wait (100);
    ft::check (! pads->isLit (1), "a l'arret : rien");
    struct Seen { int on = 0, ms = 0; };
    std::array<Seen, 17> seen {};
    std::array<bool, 17> was {};
    const auto watch = [&] (int ms)
    {
        seen = {};
        was = {};
        QElapsedTimer t;
        t.start();
        qint64 last = 0;
        while (t.elapsed() < ms)
        {
            ft::wait (4);
            const int dt = (int) (t.elapsed() - last);
            last = t.elapsed();
            for (int k = 1; k <= 16; ++k)
            {
                const bool on = pads->isLit (k);
                seen[(size_t) k].on += on && ! was[(size_t) k];
                seen[(size_t) k].ms += on ? dt : 0;
                was[(size_t) k] = on;
            }
        }
    };
    w->transport->play();
    QImage im;
    for (int k = 0; k < 200 && im.isNull(); ++k)
    {
        ft::wait (5);
        if (pads->isLit (1))
            im = pads->grab().toImage();
    }
    const auto ink = [&] (const QImage& i, int pad) { const QRectF r = pads->padRect (pad); return i.pixelColor (QPoint ((int) r.left() + 12, (int) r.bottom() - 8)); };
    im.save ("s1_pads.png");
    const QColor lit = ink (im, 1), rest = ink (im, 3);
    pads->flash (1, true);
    const QColor hit = ink (pads->grab().toImage(), 1);
    pads->flash (1, false);
    ft::check (lit.value() > rest.value() + 40 && lit.value() < hit.value() - 40, QString ("allume : %1, entre eteint (%2) et frappe (%3)").arg (lit.value()).arg (rest.value()).arg (hit.value()));
    watch (4000);                                    // 2 mesures
    ft::check (seen[1].on >= 3 && seen[1].on <= 5 && seen[2].on >= 1 && seen[2].on <= 3, QString ("pad 1 : %1 fois, pad 2 : %2 fois en 2 mesures").arg (seen[1].on).arg (seen[2].on));
    ft::check (seen[3].on == 0 && seen[5].on == 0, "les autres : non");
    ft::check (seen[7].on >= 1 && seen[7].ms / seen[7].on > 2 * seen[2].ms / std::max (1, seen[2].on), QString ("note longue : allume plus longtemps (%1 ms, pad 2 : %2 ms)").arg (seen[7].ms / std::max (1, seen[7].on)).arg (seen[2].ms / std::max (1, seen[2].on)));

    ft::section ("3. Autre groupe, son coupe, Keyboard mode, liste, STOP");
    w->selectGroup (1);
    watch (2200);
    ft::check (seen[1].on == 0, "groupe B : rien (il ne joue pas)");
    w->selectGroup (2);
    watch (2200);
    ft::check (seen[1].on >= 1, "groupe C : aussi (2b : pas seulement un kit)");
    w->selectGroup (0);
    w->state.soundMute[(size_t) w->state.index (0, 1)] = true;
    ft::wait (300);
    watch (2200);
    ft::check (seen[1].on == 0 && seen[2].on >= 1, "son coupe (M) : son pad reste eteint");
    w->state.soundMute[(size_t) w->state.index (0, 1)] = false;
    w->setPadKeyboard (true);
    ft::wait (300);
    watch (2200);
    ft::check (seen[1].on == 0 && seen[2].on == 0, "Keyboard mode : les pads sont des notes, rien ne s'allume");
    w->setPadKeyboard (false);
    pads->setListMode (true);
    watch (2200);
    ft::check (seen[1].on >= 1, "en liste : les lignes aussi");
    pads->setListMode (false);
    for (int k = 0; k < 400 && ! pads->isLit (7); ++k)
        ft::wait (5);
    w->transport->stop();
    ft::wait (60);
    bool any = false;
    for (int k = 1; k <= 16; ++k)
        any = any || pads->isLit (k);
    ft::check (! any && ! pads->litTimer.isActive(), "STOP : tout s'eteint, plus de minuterie");
})
