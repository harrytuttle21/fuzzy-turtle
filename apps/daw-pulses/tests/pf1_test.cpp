// PF1 (29/12) : la vue Live FX (les 8 effets) : ruban a la souris, HOLD, reglages gardes, messages au moteur, PANIC, autre projet.
#include "harness.h"
#include "live_fx.h"
#include <QDockWidget>
#include <QWheelEvent>

namespace L = fzfx::live;

FT_TEST_MAIN ("pf1_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir tmp;
    QDir().mkpath (shotDir);
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (500);
    auto* v = w->liveFx;
    const auto mouse = [&] (QEvent::Type t, QPointF at, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QMouseEvent e (t, at, v->mapToGlobal (at), Qt::LeftButton, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, mods);
        QApplication::sendEvent (v, &e);
    };
    const auto press = [&] (QPointF at) { mouse (QEvent::MouseButtonPress, at); };
    const auto drag = [&] (QPointF at, Qt::KeyboardModifiers m = Qt::NoModifier) { mouse (QEvent::MouseMove, at, m); };
    const auto lift = [&] (QPointF at) { mouse (QEvent::MouseButtonRelease, at); };
    const auto strips = [&] { ft::wait (40); return fake.only ("/fuzzy/proto/live/strip"); };

    ft::section ("1. La vue");
    ft::check (! w->liveFxDock->isVisible(), "fermee au depart : rien ne change dans la fenetre");
    w->showLiveFx();
    ft::wait (200);
    ft::check (w->liveFxDock->isVisible() && ! w->liveFxDock->isFloating() && v->effect() == L::FilterFx, "View > Live FX : dans les onglets du bas, sur Filter");
    w->grab().save (shotDir + "/pf1_fenetre.png");
    w->liveFxDock->setFloating (true);
    w->liveFxDock->resize (900, 380);
    ft::wait (200);
    bool apart = true;
    for (int a = 0; a < L::kCount; ++a)
    {
        apart &= QRectF (v->rect()).contains (v->effectRect (a)) && ! v->effectRect (a).intersects (v->holdRect()) && ! v->effectRect (a).intersects (v->stripRect());
        for (int b = 0; b < a; ++b) apart &= ! v->effectRect (a).intersects (v->effectRect (b));
    }
    for (int k = 0; k < L::kKnobs; ++k) apart &= QRectF (v->rect()).contains (v->knobRect (k)) && ! v->knobRect (k).intersects (v->stripRect());
    ft::check (apart, "8 effets, HOLD, ruban et 4 reglages : rien ne se touche");

    ft::section ("2. Le ruban");
    const QRectF s = v->stripRect();
    const auto at = [&] (double x) { return QPointF (s.x() + 10 + (s.width() - 20) * x, s.center().y()); };
    fake.clear();
    press (at (0.25));
    v->grab().save (shotDir + "/pf1_filter.png");
    drag (at (0.10));
    auto got = strips();
    ft::check (got.size() == 2 && got[0].arg (0) == L::FilterFx && std::abs (got[0].args[1].toDouble() - 0.25) < 0.01 && got[0].arg (2) == 1 && std::abs (got[1].args[1].toDouble() - 0.10) < 0.01, "doigt pose, puis glisse : le moteur suit");
    fake.clear();
    lift (at (0.10));
    got = strips();
    ft::check (got.size() == 1 && got[0].arg (2) == 0 && ! v->touched(), "doigt leve : normal");
    press (at (0.5) + QPointF (0, 0));
    drag (QPointF (s.right() + 300, s.y() - 200));
    ft::check (v->touched() && strips().back().args[1].toDouble() == 1.0, "la souris sort de la vue en glissant : au bout du ruban, pas perdue");
    lift (QPointF (s.right() + 300, s.y() - 200));
    ft::check (! v->touched(), "relachee dehors : normal");

    ft::section ("3. HOLD");
    press (v->holdRect().center());
    lift (v->holdRect().center());
    press (at (0.8));
    lift (at (0.8));
    ft::check (v->holding() && v->touched(), "HOLD : l'effet reste, doigt leve");
    w->liveFxDock->hide();
    ft::check (v->touched(), "vue fermee avec HOLD : il reste (voulu)");
    w->liveFxDock->show();
    fake.clear();
    press (v->holdRect().center());
    lift (v->holdRect().center());
    ft::check (! v->holding() && ! v->touched() && strips().back().arg (2) == 0, "HOLD eteint : normal");
    v->setHold (true);
    v->touch (0.9f);
    w->panicPressed();
    ft::check (! v->touched() && ! v->holding(), "PANIC : plus d'effet, plus de HOLD");
    QString error;
    w->project.name = "SUITE";
    w->project.fromApp (w->sequencer, w->state, 120);
    ft::check (w->project.save (tmp.path(), error), "projet enregistre " + error);
    v->setHold (true);
    v->touch (0.9f);
    ft::check (w->openProjectFile (w->project.file, true) && ! v->touched() && ! v->holding(), "autre morceau ouvert : l'effet du precedent ne reste pas");
    press (at (0.3));
    w->liveFxDock->hide();
    ft::check (! v->touched(), "vue fermee pendant le geste, sans HOLD : normal");
    w->liveFxDock->show();
    ft::wait (60);

    ft::section ("4. Les effets et leurs reglages");
    v->setHold (true);
    v->touch (0.3f);
    fake.clear();
    press (v->effectRect (L::Echo).center());
    got = strips();
    ft::check (v->effect() == L::Echo && ! v->touched() && got.size() == 1 && got[0].arg (0) == L::Echo && got[0].arg (2) == 0, "autre effet : le premier est lache, le moteur sait lequel est choisi");
    v->setHold (false);
    fake.clear();
    const QPointF k1 = v->knobRect (1).center();
    const float before = v->value (L::Echo, 1);
    press (k1);
    drag (k1 - QPointF (0, 30));
    lift (k1);
    ft::wait (40);
    const auto set = fake.only ("/fuzzy/proto/live/set");
    ft::check (std::abs (v->value (L::Echo, 1) - before - 0.1f) < 1e-4f && ! set.empty() && set.back().arg (0) == L::Echo && set.back().arg (1) == 1, "Feedback : 30 points = 10 %, dit au moteur");
    mouse (QEvent::MouseButtonDblClick, k1);
    ft::check (v->value (L::Echo, 1) == before, "double-clic : depart");
    const QPointF k0 = v->knobRect (0).center();
    QWheelEvent up (k0, v->mapToGlobal (k0), {}, { 0, 120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent (v, &up);
    ft::check (L::echoText (v->value (L::Echo, 0)) == "1/4", "Time, un cran de molette : 1/8 D -> 1/4");
    press (at (0.6));
    v->grab().save (shotDir + "/pf1_echo.png");
    lift (at (0.6));

    ft::section ("4 bis. Pitch, Tape Stop, Stutter, Reverse");
    const auto orange = [&] (double x)               // la lumiere du ruban a cet endroit
    {
        const QColor c = v->grab().toImage().pixelColor (QPointF (at (x).x() * v->devicePixelRatioF(), (s.y() + 12) * v->devicePixelRatioF()).toPoint());
        return c.red() > 200 && c.blue() < 60;
    };
    for (const auto& [f, name] : { std::pair { L::Pitch, "pitch" }, { L::TapeStop, "tapestop" }, { L::Stutter, "stutter" }, { L::ReverseFx, "reverse" } })
    {
        press (v->effectRect (f).center());
        fake.clear();
        press (at (0.62));
        v->grab().save (shotDir + QString ("/pf1_%1.png").arg (name));
        got = strips();
        ft::check (v->effect() == f && got.size() == 1 && got[0].arg (0) == f && got[0].arg (2) == 1, QString ("%1 : choisi, joue : %2").arg (name, QString::fromStdString (L::say (f, 0.62f, v->value (f, 0)))));
        if (f == L::Stutter) ft::check (orange (0.62) && orange (0.66) && ! orange (0.5) && ! orange (0.8), "Stutter : la case de la longueur est allumee, pas le reste");
        if (f == L::TapeStop) ft::check (orange (0.1) && ! orange (0.8), "Tape Stop : allume jusqu'au doigt");
        lift (at (0.62));
    }
    press (v->effectRect (L::Pitch).center());
    v->setKnob (0, 0);
    ft::check (L::mark (L::Pitch, 4, v->value (L::Pitch, 0)) == "+2", "Pitch, Range 2 : le bout du ruban dit +2");
    press (v->effectRect (L::Echo).center());

    ft::section ("5. Moteur relance, lancement suivant, petites tailles");
    fake.clear();
    w->syncFx (true);
    ft::wait (80);
    ft::check (fake.count ("/fuzzy/proto/live/set") == 32 && fake.count ("/fuzzy/proto/live/strip") == 1, "moteur relance : les 32 reglages, et le ruban lache");
    for (const QSize z : { QSize (300, 260), QSize (420, 260), QSize (1500, 700) })
    {
        w->liveFxDock->resize (z);
        ft::wait (60);
        v->grab().save (shotDir + QString ("/pf1_%1.png").arg (z.width()));
        bool clear = true;
        for (int a = 0; a < L::kCount; ++a) for (int b = 0; b < a; ++b) clear &= ! v->effectRect (a).intersects (v->effectRect (b)) && ! v->effectRect (a).intersects (v->holdRect());
        ft::check (clear && v->effectRect (0).width() > 30, QString ("effets separes, larges de %1").arg (v->effectRect (0).width(), 0, 'f', 0));
        ft::check (v->stripRect().width() > 100 && v->stripRect().bottom() < v->height(), QString ("vue de %1 x %2 : le ruban se voit").arg (v->width()).arg (v->height()));
    }
    LiveFx again;
    ft::check (again.effect() == L::Echo && L::echoText (again.value (L::Echo, 0)) == "1/4" && ! again.touched() && ! again.holding(), "au lancement suivant : l'effet et ses reglages, jamais le doigt ni HOLD");
})
