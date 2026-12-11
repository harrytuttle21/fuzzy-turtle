// V6t (10/12) : couper des effets par scene (bouton FX de la voie : groupes et master).
//   - menu de la scene : « Store FX (FX buttons now) » garde l'etat des voies qui ont des effets ;
//     « Clear FX » l'efface ; Cmd+Z annule ;
//   - la scene regle les boutons FX quand elle demarre vraiment : a l'arret tout de suite ; en
//     lecture quand ses patterns partent (pas avant) ; une scene sans reglage ne change rien ;
//   - projet : cle « fx » de la scene ({"A": "off", "MASTER": "on"}), comme le pilote.
#include "harness.h"

#include "scene_view.h"
#include "scene_grid_view.h"

#include <QJsonDocument>

FT_TEST_MAIN ("v6t_scene_fx_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);                       // 16 lignes = 2 s
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int master = session::State::kMasterFx;
    QTemporaryDir tmp;

    // deux scenes : S1 = pattern 1 du groupe A, S2 = pattern 2 du groupe A (une note chacun)
    w->sequencer.setCell (0, 0, 0, { 60, 100, 1, 0 });
    for (int i : { 0, 1 })
    {
        seq::Scene sc;
        sc.used = true;
        sc.pattern[0] = i;
        w->sequencer.setScene (i, sc);
    }
    w->sequencer.choose (0, 1, false);
    w->sequencer.setCell (0, 0, 0, { 62, 100, 1, 0 });
    w->sequencer.choose (0, 0, false);
    // des effets sur le groupe A et le master (pas sur B)
    w->state.fxPath[0][0] = "/fake/reverb.fzplugin";
    w->state.fxPath[(size_t) master][0] = "/fake/delay.fzplugin";
    w->syncFx();
    w->refreshAll();
    ft::wait (100);

    ft::section ("Store FX : l'etat des boutons FX des voies qui ont des effets");
    w->state.fxChainOff[0] = true;                   // A : coupe ; master : ON ; B : pas d'effet
    w->state.fxChainOff[(size_t) master] = false;
    QStringList texts;
    ft::readMenuAndPick (&texts, "Store FX (FX buttons now)");
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (100);
    ft::check (texts.contains ("Clear FX (off)"), "avant : Clear FX grise");
    seq::Scene s2 = w->sequencer.scene (1);
    ft::check (s2.fx[0] == seq::kFxOff && s2.fx[(size_t) master] == seq::kFxOn && s2.fx[1] == seq::kFxKeep,
               QString ("S2 : A off, master on, B inchange (%1 %2 %3)").arg (s2.fx[0]).arg (s2.fx[(size_t) master]).arg (s2.fx[1]));
    ft::check (! w->sequencer.scene (0).hasFx(), "S1 : pas de reglage");
    w->undo (false);                                 // Cmd+Z
    ft::wait (60);
    ft::check (! w->sequencer.scene (1).hasFx(), "Cmd+Z : le reglage part");
    w->undo (true);
    ft::wait (60);
    ft::check (w->sequencer.scene (1).fx[0] == seq::kFxOff, "Redo : il revient");

    ft::section ("A l'arret : la scene lancee regle tout de suite les boutons FX");
    w->state.fxChainOff[0] = false;
    w->state.fxChainOff[(size_t) master] = true;
    w->syncFx();
    ft::wait (60);
    fake.clear();
    w->patternBar->chooseScene (1);
    ft::wait (100);
    ft::check (w->state.fxChainOff[0] && ! w->state.fxChainOff[(size_t) master], "A coupe, master rallume");
    ft::check (fake.count ("/fuzzy/proto/fx/chain") >= 2, QString ("envoye au moteur (%1 messages)").arg (fake.count ("/fuzzy/proto/fx/chain")));
    w->state.fxChainOff[0] = false;
    w->syncFx();
    w->patternBar->chooseScene (0);                  // S1 : sans reglage
    ft::wait (100);
    ft::check (! w->state.fxChainOff[0] && ! w->state.fxChainOff[(size_t) master], "S1 sans reglage : rien ne change");

    ft::section ("En lecture : quand les patterns de la scene partent, pas avant");
    ft::press (*w, "play");
    ft::wait (300);
    ft::check (w->transport->playing(), "lecture");
    w->patternBar->chooseScene (1);                  // en attente de la fin du pattern
    ft::wait (60);
    ft::check (w->sequencer.queuedScene() == 1 && ! w->state.fxChainOff[0], "S2 en attente : effets encore ON");
    QElapsedTimer t;
    t.start();
    qint64 started = -1, applied = -1;
    bool early = false;
    while (t.elapsed() < 3000 && applied < 0)
    {
        ft::wait (5);
        if (started < 0 && w->sequencer.currentScene() == 1)
            started = t.elapsed();
        if (w->state.fxChainOff[0])
        {
            applied = t.elapsed();
            early = started < 0;
        }
    }
    ft::check (applied >= 0 && ! early, QString ("applique quand S2 part (depart %1 ms, effets %2 ms)").arg (started).arg (applied));
    ft::check (applied - started <= 80, QString ("au plus 80 ms apres le depart (%1 ms)").arg (applied - started));
    ft::press (*w, "stop");
    ft::wait (100);

    ft::section ("Projet : cle fx de la scene");
    {
        Project p;
        p.name = "FXTEST";
        p.fromApp (w->sequencer, w->state, 120);
        QString err;
        ft::check (p.save (tmp.path(), err), "projet enregistre " + err);
        QFile f (Project::folderFor (tmp.path(), "FXTEST") + "/project.json");
        f.open (QIODevice::ReadOnly);
        const QJsonArray scenes = QJsonDocument::fromJson (f.readAll()).object()["scenes"].toArray();
        QJsonObject s1, s2j;
        for (const auto& v : scenes)
            (v.toObject()["index"].toInt() == 0 ? s1 : s2j) = v.toObject();
        ft::check (! s1.contains ("fx"), "S1 : pas de cle fx");
        // V6t1 : Store FX garde aussi chaque effet charge (« A.1 », « MASTER.1 »)
        ft::check (s2j["fx"].toObject() == QJsonObject { { "A", "off" }, { "A.1", "on" }, { "MASTER", "on" }, { "MASTER.1", "on" } },
                   "S2 : " + QString (QJsonDocument (s2j["fx"].toObject()).toJson (QJsonDocument::Compact)));
        Project back;
        back.load (Project::folderFor (tmp.path(), "FXTEST") + "/project.json", err);
        session::State st2;
        seq::Sequencer seq2;
        int bpm = 0;
        back.toApp (seq2, st2, bpm);
        ft::check (seq2.scene (1).fx == w->sequencer.scene (1).fx && ! seq2.scene (0).hasFx(), "relu : identique");
    }

    ft::section ("Clear FX, repere FX (image)");
    w->sceneGrid->resize (900, 300);
    w->sceneGrid->grab().save ("v6t_scene_grid.png");
    w->sceneView->resize (700, 300);
    w->sceneView->grab().save ("v6t_scene_list.png");
    ft::readMenuAndPick (nullptr, "Clear FX");
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (100);
    ft::check (! w->sequencer.scene (1).hasFx(), "Clear FX : plus de reglage");
})
