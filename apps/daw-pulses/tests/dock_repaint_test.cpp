// 08/12 : trait noir vertical. Quand un panneau ancre change de taille (ex. nom de groupe long),
// macOS laissait l'ancien trait du separateur a l'ecran. Maintenant tout le panneau est redessine.
// Sans ecran, on ne voit pas le trait : on verifie que le redessin est demande puis fait. La vraie
// verification est sur le Mac (renommer un groupe avec un nom long).
#include "harness.h"

namespace {

struct PaintCounter : QObject
{
    int paints = 0;
    bool eventFilter (QObject*, QEvent* e) override
    {
        if (e->type() == QEvent::Paint)
            ++paints;
        return false;
    }
};

} // namespace

FT_TEST_MAIN ("dock_repaint_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (200);
    ft::check (w->groupColDock->isVisible() && ! w->groupColDock->isFloating(), "colonne des groupes visible et ancree");

    ft::section ("La colonne des groupes s'elargit : les autres panneaux sont redessines");
    std::map<QWidget*, QSize> sizes;
    std::map<QWidget*, std::unique_ptr<PaintCounter>> counters;
    for (auto* d : w->findChildren<QDockWidget*> (QString(), Qt::FindDirectChildrenOnly))
        if (d->isVisible() && ! d->isFloating() && d != w->groupColDock && d->widget() && ! d->widget()->visibleRegion().isEmpty())
        {
            sizes[d->widget()] = d->widget()->size();
            counters[d->widget()] = std::make_unique<PaintCounter>();
            d->widget()->installEventFilter (counters[d->widget()].get());
        }
    const int width = w->groupColDock->width();
    w->resizeDocks ({ w->groupColDock }, { width + 60 }, Qt::Horizontal);
    QApplication::sendPostedEvents();
    ft::check (w->dockRepaintQueued, "redessin demande");
    ft::wait (250);
    int unchanged = 0, repainted = 0;
    for (auto& [c, size] : sizes)
    {
        c->removeEventFilter (counters[c].get());
        if (c->size() == size)
        {
            ++unchanged;
            repainted += counters[c]->paints > 0 ? 1 : 0;
        }
    }
    std::printf ("  largeur %d -> %d ; %d panneau(x) visibles de taille inchangee, %d redessine(s)\n",
                 width, w->groupColDock->width(), unchanged, repainted);
    // (sans ecran, tous les panneaux visibles changent de taille ici : le trait lui-meme ne se voit que sur le Mac)
    ft::check (repainted == unchanged, "les panneaux de taille inchangee sont redessines aussi");
    ft::check (! w->dockRepaintQueued, "rien en attente");

    ft::section ("Renommer un groupe avec un nom long");
    ft::typeInNextNameBox ("POLAWIND");
    w->renameGroup (2);
    ft::wait (300);
    ft::check (session::groupTitle (w->state, 2).contains ("POLAWIND"), "groupe renomme : " + session::groupTitle (w->state, 2));
})
