// Bug signale le 09/12 (19 h 19) : on ouvre un projet, on va dans Songs : la liste des scenes a
// gauche est vide. Elle apparait apres un passage par Scenes (clic sur une scene, cadenas...).
// Le test ouvre un projet qui a des scenes et regarde la liste de la vue Song tout de suite.
#include <QListWidget>
#include <QTemporaryDir>
#include "harness.h"

namespace {
QStringList listed (MainWindow& w)
{
    QStringList out;
    for (int i = 0; i < w.songSceneList->count(); ++i)
        out << w.songSceneList->item (i)->text();
    return out;
}
} // namespace

FT_TEST_MAIN ("song_scene_list_test", {
    auto w = ft::makeWindow();
    QTemporaryDir tmp;
    QString file;
    {
        // un projet avec les scenes 1 et 3 (la fenetre, elle, n'a encore aucune scene)
        seq::Sequencer sq;
        session::State st;
        seq::Scene sc;
        sc.used = true;
        sc.pattern.fill (0);
        sc.name = "Intro";
        sq.setScene (0, sc);
        sc.name = "Drop";
        sq.setScene (2, sc);
        Project p;
        p.fromApp (sq, st, 120);
        p.name = "SCENES";
        QString err;
        ft::check (p.save (tmp.path(), err), "projet ecrit " + err);
        file = p.file;
    }
    ft::section ("Avant : la liste de la vue Song");
    std::printf ("   %s\n", qPrintable (listed (*w).join (" | ")));

    ft::section ("Ouvrir le projet, puis l'onglet Songs");
    w->openProjectFile (file, true);
    w->songDock->show();
    w->songDock->raise();
    ft::wait (200);
    std::printf ("   scenes du projet : 1 %d, 3 %d\n", (int) w->sequencer.scene (0).used, (int) w->sequencer.scene (2).used);
    std::printf ("   liste : %s\n", qPrintable (listed (*w).join (" | ")));
    ft::check (listed (*w) == QStringList ({ "S1 Intro", "S3 Drop" }), "la liste montre les 2 scenes du projet");

    ft::section ("Nouveau projet : la liste se vide");
    w->project.fromApp (w->sequencer, w->state, 120);
    w->project.markSaved();
    w->newProject();
    ft::wait (200);
    std::printf ("   liste : %s\n", qPrintable (listed (*w).join (" | ")));
    ft::check (listed (*w) == QStringList ({ "(no scene yet)" }), "plus aucune scene");

    ft::section ("Rouvrir le projet");
    w->openProjectFile (file, true);
    ft::wait (200);
    ft::check (listed (*w) == QStringList ({ "S1 Intro", "S3 Drop" }), "la liste montre de nouveau les 2 scenes");

    ft::section ("Annuler (Cmd+Z) une scene ajoutee");
    w->rememberPatterns (0, "test");                  // comme le gestionnaire de patterns : scenes gardees
    {
        seq::Scene sc;
        sc.used = true;
        sc.pattern.fill (0);
        sc.name = "Outro";
        w->sequencer.setScene (4, sc);
        w->patternsChanged();
    }
    ft::check (listed (*w).contains ("S5 Outro"), "la scene 5 ajoutee est dans la liste");
    w->undo (false);
    ft::wait (150);
    std::printf ("   apres Cmd+Z : scene 5 %d, liste : %s\n", (int) w->sequencer.scene (4).used, qPrintable (listed (*w).join (" | ")));
    ft::check (! w->sequencer.scene (4).used && ! listed (*w).contains ("S5 Outro"), "apres Cmd+Z : la scene 5 a disparu de la liste");
})
