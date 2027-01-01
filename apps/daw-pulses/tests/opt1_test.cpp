// OPT1 (1/01, 0.9.46) : les vues ne se redessinent que si ce qu'elles montrent change : clavier, Tracker, Steps. Chaque cas est
// compare a un dessin force : l'image doit etre la meme. Et l'attente d'un export n'arrete plus le suivant.
#include "harness.h"
#include "keyboard_view.h"
#include "pattern_view.h"
#include "step_view.h"
#include "tracker_view.h"

FT_TEST_MAIN ("opt1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    QSettings().setValue ("projectsDir", tmp.path());
    auto& sq = w->sequencer;
    auto& st = w->state;
    ft::giveInstruments (*w, 0);
    ft::giveInstruments (*w, 1);
    w->metroButton->setChecked (false);
    seq::Pattern p;
    p.length = 32;
    for (int r = 0; r < 32; r += 4) p.rows[(size_t) r][0] = seq::Cell { 60, 100, 1, 0 };
    sq.setPatternAt (0, 0, p);

    // L'ecran (ce que la fenetre a dessine pour cette vue) est-il celui d'un dessin force ?
    const auto right = [&] (QWidget* v)
    {
        const QPoint at = v->mapTo (v->window(), QPoint (0, 0));
        const QImage seen = v->screen()->grabWindow (v->window()->winId(), at.x(), at.y(), v->width(), v->height()).toImage().convertToFormat (QImage::Format_RGB32);
        const QImage want = v->grab().toImage().convertToFormat (QImage::Format_RGB32);
        return ! seen.isNull() && seen == want;
    };

    ft::section ("Clavier : rien ne bouge, rien n'est redessine");
    w->maschineShowTab (1);
    ft::wait (600);
    auto* k = w->keyboardView;
    ft::check (k->isVisible(), "il est a l'ecran");
    int before = k->paints;
    ft::wait (1000);
    ft::check (k->paints - before <= 2, QString ("a l'arret, 1 s : %1 dessins (avant : 25)").arg (k->paints - before));
    const auto changes = [&] (const QString& what, const std::function<void()>& act)
    {
        const int n = k->paints;
        act();
        ft::wait (120);
        const bool drew = k->paints > n;
        ft::check (drew && right (k), what + (drew ? "" : " : pas redessine"));
        ft::wait (60);
    };
    changes ("une note jouee par le pattern s'allume", [&] { k->flash (60, 400); });
    before = k->paints;
    ft::wait (500);
    ft::check (k->paints > before && k->paints <= before + 2 && k->flashNotes().isEmpty() && right (k), "puis s'eteint, sans redessiner sans arret");
    changes ("une note tenue", [&] { k->setActive (64, true); });
    changes ("un accord : son nom", [&] { k->setActive (60, true); k->setActive (67, true); });
    changes ("relache", [&] { k->setActive (60, false); k->setActive (64, false); k->setActive (67, false); });
    changes ("son choisi (sans prevenir le clavier)", [&] { st.sound = 7; });
    changes ("octave (sans prevenir)", [&] { st.octave = 5; });
    changes ("groupe (sans prevenir) : sa couleur", [&] { st.group = 1; });
    st.group = 0;
    st.octave = 3;
    st.sound = 1;
    ft::wait (120);
    changes ("gamme du clavier de l'ordinateur", [&] { w->pcChordKeys.root = 2; w->pcChordKeys.scale = 2; });
    changes ("mode d'accords", [&] { w->pcChordKeys.chordMode = 1; });
    changes ("Arp : une note qui sonne", [&] { w->arpUntil[62] = QDateTime::currentMSecsSinceEpoch() + 500; });
    before = k->paints;
    ft::wait (700);
    ft::check (k->paints > before && right (k), "et s'eteint a la fin");
    w->pcChordKeys = w->keySettings;

    ft::section ("Tracker : pareil, et il suit tout ce qui change ailleurs");
    w->maschineShowTab (5);
    ft::wait (600);
    auto* t = w->tracker;
    ft::check (! t->visibleRegion().isEmpty(), "il est a l'ecran");
    before = t->paints;
    ft::wait (1000);
    ft::check (t->paints == before && ! t->stale(), QString ("a l'arret, 1 s : %1 dessins (avant : 15)").arg (t->paints - before));
    const auto follows = [&] (const QString& what, const std::function<void()>& act)
    {
        const int n = t->paints;
        act();
        ft::wait (160);
        ft::check (t->paints > n && ! t->stale() && right (t), what + (t->paints > n ? "" : " : pas redessine"));
    };
    follows ("une note ecrite (enregistrement)", [&] { sq.setCell (0, 2, 0, seq::Cell { 62, 90, 1, 0 }); });
    follows ("sa velocite seule", [&] { sq.setCell (0, 2, 0, seq::Cell { 62, 91, 1, 0 }); });
    follows ("un accord", [&] { seq::Cell c { 62, 91, 1, 0 }; c.extra[0] = 65; c.extra[1] = 69; sq.setCell (0, 2, 0, c); });
    follows ("longueur du pattern", [&] { sq.setPatternLength (0, 16); });
    follows ("autre pattern (Maschine)", [&] { sq.selectPattern (0, 3, false); });
    follows ("retour au premier", [&] { sq.selectPattern (0, 0, false); });
    follows ("son choisi", [&] { st.sound = 4; });
    follows ("Mute d'un son", [&] { st.soundMute[2] = true; });
    follows ("Solo d'un son", [&] { st.soundSolo[3] = true; });
    st.soundMute[2] = false;
    st.soundSolo[3] = false;
    follows ("groupe choisi", [&] { st.group = 1; });
    follows ("retour", [&] { st.group = 0; st.sound = 1; });
    follows ("curseur", [&] { w->patternView->setCurrentCell (6, 1); });
    follows ("selection", [&] { w->patternView->setSelection ({ QPoint (0, 0), QPoint (0, 4) }); });
    w->patternView->clearSelection();

    ft::section ("En lecture : la ligne qui joue avance");
    sq.setPatternLength (0, 32);
    w->bpmBox->setValue (120);
    w->transport->play();
    ft::wait (300);
    before = t->paints;
    const int keys = k->paints;
    ft::wait (2000);
    ft::check (t->paints - before >= 14, QString ("Tracker : %1 dessins en 2 s, 16 lignes jouees").arg (t->paints - before));
    ft::check (k->paints - keys <= 20, QString ("clavier : %1 dessins (avant : 50 au moins)").arg (k->paints - keys));
    w->stopPressed();
    ft::wait (300);
    ft::check (k->flashNotes().isEmpty() && right (k), "STOP : aucune touche ne reste allumee");

    ft::section ("Piano Roll : Track et Steps");
    w->maschineShowTab (3);
    for (QWidget* v : { (QWidget*) w->stepView, (QWidget*) w->rollTracker })
    {
        QWidget* x = v;
        while (x && x->parentWidget())
        {
            if (auto* s = qobject_cast<QStackedWidget*> (x->parentWidget())) s->setCurrentWidget (x);
            x = x->parentWidget();
        }
        if (auto* d = w->rollDock) { d->show(); d->raise(); }
        ft::wait (500);
        const bool steps = v == w->stepView;
        const QString name = steps ? "Steps" : "Track";
        ft::check (! v->visibleRegion().isEmpty(), name + " est a l'ecran");
        const auto count = [&] { return steps ? w->stepView->paints : w->rollTracker->paints; };
        int n = count();
        ft::wait (800);
        ft::check (count() == n, QString ("%1, a l'arret : %2 dessins").arg (name).arg (count() - n));
        sq.setCell (0, 9, 0, seq::Cell { steps ? 70 : 72, 90, 1, 0 });
        ft::wait (160);
        ft::check (count() > n && right (v), name + " : une note ecrite ailleurs se voit");
        n = count();
        st.sound = steps ? 2 : 3;
        ft::wait (160);
        ft::check (count() > n && right (v), name + " : le son choisi aussi");
        st.sound = 1;
    }

    ft::section ("Export : l'attente du premier n'arrete plus le suivant");
    w->project.file = tmp.path() + "/P.fuzzy/project.json";
    QDir().mkpath (tmp.path() + "/P.fuzzy");
    w->engine->audio.rate = 48000;
    seq::Scene sc;
    sc.used = true;
    sc.pattern[0] = 0;
    sq.setScene (0, sc);
    sq.setSong ({ { 0, 1, 1 } });
    w->bpmBox->setValue (240);
    int windows = 0;
    QTimer watch;
    QObject::connect (&watch, &QTimer::timeout, [&windows] { if (auto* m = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { ++windows; m->reject(); } });
    watch.start (50);
    w->startExport (false, false, false, 0, 24);
    QElapsedTimer first;
    first.start();
    emit w->engine->exportReady (48000);
    while (w->exportRun.phase < 4 && first.elapsed() < 5000) ft::wait (5);
    emit w->engine->exportDone (true, 0.5, 0, 1.0, { "/x/a.wav" });
    ft::wait (100);
    ft::check (w->exportRun.phase == 0 && windows == 1, QString ("premier export fini en %1 ms").arg (first.elapsed()));
    while (first.elapsed() < 3000) ft::wait (10);
    w->startExport (false, false, false, 0, 24);
    while (first.elapsed() < 4600) ft::wait (10);
    ft::check (w->exportRun.phase == 1 && windows == 1, "4 s apres le premier : le deuxieme attend toujours le moteur");
    ft::wait (3200);
    ft::check (w->exportRun.phase == 0 && windows == 2, "4 s apres le sien, sans moteur : il rend la main, comme avant");
    w->project.fromApp (sq, st, w->bpmBox->value());
    w->project.markSaved();
})
