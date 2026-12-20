// A3 (20/12) : vues detachees : barre de titre de l'appli (double-clic : agrandir a tout l'ecran sans la barre des
// menus ni le Dock / taille d'avant ; clic droit : Maximize, Previous size, Put back in the window) ; dans la
// fenetre : la barre de Qt, comme avant. Barre du haut : PLAY SONG et FOLLOW apres Count-in, Repeat et Swing apres METRO.
#include "harness.h"
#include "dock_title_bar.h"

#include <QCheckBox>
#include <QDockWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QScreen>
#include <QToolButton>

namespace
{
int xOf (QWidget* w)
{
    return w->mapTo (w->window(), QPoint (0, 0)).x();
}
}

FT_TEST_MAIN ("a3_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (300);

    ft::section ("1. Barre du haut : Count-in, PLAY SONG, FOLLOW, SOLO, tempo, METRO, Repeat, Swing");
    const QList<QWidget*> order { w->countInBox, w->songTransportButton, w->followButton, w->soloLamp, w->bpmBox,
                                  w->metroButton, w->repeatButton, w->swingBox };
    bool inOrder = true;
    QStringList xs;
    for (int i = 0; i < order.size(); ++i)
    {
        xs << QString::number (xOf (order[i]));
        if (i > 0 && xOf (order[i]) <= xOf (order[i - 1]))
            inOrder = false;
    }
    ft::check (inOrder, "dans l'ordre (x : " + xs.join (", ") + ")");
    if (auto* bar = w->findChild<QFrame*> ("transport"))
        bar->grab().save ("a3_transport.png");

    ft::section ("2. Une vue dans la fenetre : la barre de titre de Qt (rien ne change)");
    QDockWidget* d = w->trackerDock;
    w->trackerDock->show();
    ft::wait (100);
    ft::check (! d->isFloating() && d->titleBarWidget() == nullptr, "pas de barre de l'appli dans la fenetre");

    ft::section ("3. Vue detachee : barre de l'appli (titre, bouton x)");
    d->setFloating (true);
    d->resize (500, 300);
    d->move (100, 100);
    ft::wait (300);
    auto* bar = dynamic_cast<DockTitleBar*> (d->titleBarWidget());
    ft::check (bar != nullptr, "barre de l'appli posee");
    if (! bar)
        return ft::finish ("a3_test");
    ft::check (bar->findChild<QLabel*>() && bar->findChild<QLabel*>()->text() == d->windowTitle(), "titre : " + d->windowTitle());
    auto* close = bar->findChild<QToolButton*>();
    ft::check (close && ! close->toolTip().isEmpty() && ! bar->toolTip().isEmpty(), "bouton x et barre avec leur legende");
    d->grab().save ("a3_floating.png");

    ft::section ("4. Double-clic : tout l'ecran (sans barre des menus ni Dock), puis la taille d'avant");
    const QRect before = d->geometry();
    {
        QMouseEvent dbl (QEvent::MouseButtonDblClick, QPointF (40, 10), bar->mapToGlobal (QPointF (40, 10)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (bar, &dbl);
    }
    ft::wait (100);
    const QRect avail = d->screen()->availableGeometry();
    ft::check (d->isFloating() && d->geometry() == avail, QString ("agrandie : %1 x %2 (ecran %3 x %4) ; toujours detachee")
               .arg (d->width()).arg (d->height()).arg (avail.width()).arg (avail.height()));
    {
        QMouseEvent dbl (QEvent::MouseButtonDblClick, QPointF (40, 10), bar->mapToGlobal (QPointF (40, 10)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (bar, &dbl);
    }
    ft::wait (100);
    ft::check (d->geometry() == before, "2e double-clic : taille et place d'avant");

    ft::section ("5. Clic droit : Maximize / Previous size grises au bon moment ; Put back in the window");
    QStringList seen;
    bool maxOn = false, prevOn = true;
    QTimer::singleShot (200, [&]
    {
        if (auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget()))
        {
            for (QAction* a : m->actions())
                if (! a->isSeparator())
                {
                    seen << a->text();
                    if (a->text() == "Maximize") maxOn = a->isEnabled();
                    if (a->text() == "Previous size") prevOn = a->isEnabled();
                }
            m->close();
        }
    });
    w->dockTitleMenu (d, bar->mapToGlobal (QPoint (40, 10)));
    ft::check (seen == QStringList ({ "Maximize", "Previous size", "Put back in the window" }), "menu : " + seen.join (" / "));
    ft::check (maxOn && ! prevOn, "pas agrandie : Maximize actif, Previous size grise");
    w->toggleDockMaximized (d);
    QTimer::singleShot (200, [&]
    {
        if (auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget()))
        {
            for (QAction* a : m->actions())
            {
                if (a->text() == "Maximize") maxOn = a->isEnabled();
                if (a->text() == "Previous size") prevOn = a->isEnabled();
            }
            for (QAction* a : m->actions())
                if (a->text() == "Put back in the window")
                    a->trigger();
            m->close();
        }
    });
    w->dockTitleMenu (d, bar->mapToGlobal (QPoint (40, 10)));
    ft::wait (300);
    ft::check (! maxOn && prevOn, "agrandie : Maximize grise, Previous size actif");
    ft::check (! d->isFloating(), "Put back in the window : la vue est revenue dans la fenetre");
    ft::check (d->titleBarWidget() == nullptr && ! w->dockMaxed.contains (d), "barre de Qt de nouveau, plus d'etat agrandi");

    return ft::finish ("a3_test");
})
