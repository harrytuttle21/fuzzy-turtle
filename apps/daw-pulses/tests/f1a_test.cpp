// F1a (26/12) : « Songs » dans le menu View ; les notes des patterns plus discretes, et qu'on peut cacher.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#include "song_view.h"
#undef private
#include "harness.h"

FT_TEST_MAIN ("f1a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 900);
    w->songShowColumns (false);
    const auto shot = [&] (const char* name) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) w->songDock->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto action = [&] (QMenu& menu, const QString& text) -> QAction*
    {
        for (auto* a : menu.actions())
            if (a->text() == text && ! a->menu())
                return a;
        return nullptr;
    };

    ft::section ("1. View > Songs");
    {
        QMenu menu;
        w->buildViewMenu (&menu);
        auto* songs = action (menu, "Songs");
        ft::check (songs != nullptr, "la ligne est la");
        w->songDock->close();
        ft::wait (30);
        ft::check (! w->songDock->isVisible(), "onglet ferme");
        if (songs)
            songs->trigger();
        ft::wait (50);
        ft::check (w->songDock->isVisible() && ! w->songView->visibleRegion().isEmpty(), "View > Songs le rouvre, devant");
    }

    ft::section ("2. Notes des patterns : un quart de la case, et cachables");
    seq::Pattern p;
    p.length = 16;
    for (int r = 0; r < 16; r += 2)
    {
        p.rows[(size_t) r][0].note = 36;
        p.rows[(size_t) r][0].velocity = 127;
    }
    w->sequencer.setPatternAt (0, 0, p);
    seq::Scene sc;
    sc.used = true;
    sc.pattern.fill (seq::kOff);
    sc.pattern[0] = 0;
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 4 } });
    w->refreshAll();
    ft::wait (50);
    SongView* v = w->songView;
    v->setBarWidth (160);
    const auto image = [&] { return v->grab().toImage(); };
    const double x = v->xOfRow (24) + 0.7, bottom = v->lanesTop() + v->laneH - 3, box = v->laneH - 6;
    const auto light = [&] (const QImage& img, double y) { return QColor (img.pixel ((int) (x * img.devicePixelRatio()), (int) (y * img.devicePixelRatio()))).lightness(); };
    const QImage with = image();
    shot ("f1a-notes.png");
    v->setShowNotes (false);
    const QImage without = image();
    shot ("f1a-sans.png");
    ft::check (light (with, bottom - 2) > light (without, bottom - 2) + 10, "le trait est en bas de la case");
    ft::check (light (with, bottom - box * 0.4) == light (without, bottom - box * 0.4), "rien au-dessus : le nom reste lisible");
    ft::check (light (with, bottom - 2) < 170, QString ("il reste discret (%1)").arg (light (with, bottom - 2)));
    ft::check (! QSettings().value ("song/patternNotes").toBool(), "cachees : retenu");
    {
        QMenu menu;
        w->buildViewMenu (&menu);
        auto* a = action (menu, "Pattern Notes in Songs");
        ft::check (a && a->isCheckable() && ! a->isChecked(), "View > Pattern Notes in Songs : decoche");
        if (a)
            a->trigger();
        ft::check (v->showNotes && image() == with, "coche : elles reviennent");
    }
})
