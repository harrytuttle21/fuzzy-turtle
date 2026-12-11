// V6t1 (11/12) : effets par scene, effet par effet.
//   - « Store FX » garde aussi chaque effet charge (ON ou bypass) ;
//   - au demarrage de la scene, seuls les effets regles changent ; « - » = la scene n'y touche pas ;
//   - fenetre « Edit FX... » : bouton FX et chaque effet de chaque voie, « Take FX buttons now »,
//     Annuler ne change rien, OK annulable (Cmd+Z) ;
//   - projet : « A.2 » = 2e effet du groupe A ; un projet de la V6t (sans ces cles) reste lu.
#include "harness.h"

#include <QAbstractButton>
#include <QDialog>
#include <QJsonDocument>

namespace {
// La prochaine fenetre « Scene FX » : regle des listes (nom -> index), clique des boutons, puis OK / Annuler
void driveSceneFxDialog (std::vector<std::pair<QString, int>> sets, QStringList clicks, bool ok, const QString& shot = {})
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [=]
    {
        auto* dlg = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! dlg || dlg->objectName() != "sceneFxDialog")
        {
            if (++*tries < 300)
                QTimer::singleShot (10, *poll);
            return;
        }
        for (const QString& b : clicks)
            if (auto* btn = dlg->findChild<QPushButton*> (b))
                btn->click();
        for (const auto& [name, index] : sets)
            if (auto* cb = dlg->findChild<QComboBox*> (name))
                cb->setCurrentIndex (index);
        if (! shot.isEmpty())
            dlg->grab().save (shot);
        ok ? dlg->accept() : dlg->reject();
    };
    QTimer::singleShot (10, *poll);
}
} // namespace

FT_TEST_MAIN ("v6t1_scene_fx_slots_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int master = session::State::kMasterFx;
    QTemporaryDir tmp;
    for (int i : { 0, 1 })
    {
        seq::Scene sc;
        sc.used = true;
        sc.pattern[0] = 0;
        w->sequencer.setScene (i, sc);
    }
    w->state.fxPath[0][0] = "/fake/reverb.fzplugin"; // groupe A : reverb (1), delay (2)
    w->state.fxPath[0][1] = "/fake/delay.fzplugin";
    w->state.fxPath[(size_t) master][0] = "/fake/limiter.fzplugin";
    w->syncFx();
    w->refreshAll();
    ft::wait (100);
    auto& byp = w->state.fxBypass;

    ft::section ("Store FX : aussi chaque effet");
    byp[0][1] = true;                                // le delay de A en bypass, la reverb joue
    ft::readMenuAndPick (nullptr, "Store FX (FX buttons now)");
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (100);
    seq::Scene s2 = w->sequencer.scene (1);
    ft::check (s2.fxSlot[0][0] == seq::kFxOn && s2.fxSlot[0][1] == seq::kFxOff && s2.fxSlot[0][2] == seq::kFxKeep
               && s2.fxSlot[(size_t) master][0] == seq::kFxOn && s2.fx[0] == seq::kFxOn,
               "A : reverb ON, delay OFF, emplacement 3 vide = inchange ; master ON");
    bool tip = false;
    for (auto* b : w->patternBar->findChildren<QAbstractButton*>())
        tip = tip || b->toolTip().contains ("A delay off");
    ft::check (tip, "bulle d'aide : « A delay off »");

    ft::section ("Au demarrage : seuls les effets regles changent");
    byp[0][0] = byp[0][1] = false;
    w->syncFx();
    ft::wait (60);
    fake.clear();
    w->patternBar->chooseScene (1);
    ft::wait (100);
    ft::check (byp[0][1] && ! byp[0][0], "delay en bypass, reverb joue");
    ft::check (fake.count ("/fuzzy/proto/fx/bypass") >= 1, "envoye au moteur");

    ft::section ("Edit FX... : delay OFF seulement, le reste « - »");
    ft::readMenuAndPick (nullptr, "Edit FX...");
    driveSceneFxDialog ({ { "fx_0_0", 0 }, { "fx_0_1", 0 }, { "fx_0_2", 2 }, { "fx_16_0", 0 }, { "fx_16_1", 0 } }, {}, true,
                        "v6t1_scene_fx_dialog.png");
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (150);
    s2 = w->sequencer.scene (1);
    ft::check (s2.fx[0] == seq::kFxKeep && s2.fxSlot[0][0] == seq::kFxKeep && s2.fxSlot[0][1] == seq::kFxOff
               && s2.fx[(size_t) master] == seq::kFxKeep && s2.fxSlot[(size_t) master][0] == seq::kFxKeep,
               "S2 : seulement le delay de A (OFF)");
    byp[0][0] = true;                                // a la main : reverb en bypass, voie A coupee
    byp[0][1] = false;
    w->state.fxChainOff[0] = true;
    w->syncFx();
    w->patternBar->chooseScene (0);
    w->patternBar->chooseScene (1);
    ft::wait (100);
    ft::check (byp[0][1] && byp[0][0] && w->state.fxChainOff[0], "delay coupe ; reverb et bouton FX de A : laisses tels quels");
    w->state.fxChainOff[0] = false;
    byp[0][0] = false;
    w->syncFx();

    ft::section ("Annuler ne change rien ; Take FX buttons now ; Cmd+Z");
    const seq::Scene before = w->sequencer.scene (1);
    ft::readMenuAndPick (nullptr, "Edit FX...");
    driveSceneFxDialog ({ { "fx_0_1", 1 } }, {}, false);
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (150);
    ft::check (w->sequencer.scene (1).fxSlot == before.fxSlot && w->sequencer.scene (1).fx == before.fx, "Annuler : inchange");
    byp[(size_t) master][0] = true;                  // le limiter du master en bypass
    ft::readMenuAndPick (nullptr, "Edit FX...");
    driveSceneFxDialog ({}, { "sceneFxTake" }, true);
    w->patternBar->sceneMenu (1, QPoint (200, 200));
    ft::wait (150);
    s2 = w->sequencer.scene (1);
    ft::check (s2.fx[0] == seq::kFxOn && s2.fxSlot[0][0] == seq::kFxOn && s2.fxSlot[0][1] == seq::kFxOff   // delay : coupe par S2
               && s2.fxSlot[(size_t) master][0] == seq::kFxOff, "Take FX buttons now : l'etat du Mixer");
    w->undo (false);
    ft::wait (60);
    ft::check (w->sequencer.scene (1).fxSlot == before.fxSlot, "Cmd+Z : le reglage d'avant revient");

    ft::section ("Projet : « A.2 » ; projet V6t (sans effets) relu");
    {
        seq::Scene old = w->sequencer.scene (0);     // S1 au format V6t : seulement le bouton FX de A
        old.clearFx();
        old.fx[0] = seq::kFxOff;
        w->sequencer.setScene (0, old);
        Project p;
        p.name = "FX1";
        p.fromApp (w->sequencer, w->state, 120);
        QString err;
        ft::check (p.save (tmp.path(), err), "enregistre " + err);
        QFile f (Project::folderFor (tmp.path(), "FX1") + "/project.json");
        f.open (QIODevice::ReadOnly);
        const QJsonArray scenes = QJsonDocument::fromJson (f.readAll()).object()["scenes"].toArray();
        QJsonObject j1, j2;
        for (const auto& v : scenes)
            (v.toObject()["index"].toInt() == 0 ? j1 : j2) = v.toObject();
        ft::check (j1["fx"].toObject() == QJsonObject { { "A", "off" } }, "S1 : {\"A\": \"off\"} (format V6t)");
        ft::check (j2["fx"].toObject()["A.2"] == "off", "S2 : « A.2 » = off");
        Project back;
        back.load (Project::folderFor (tmp.path(), "FX1") + "/project.json", err);
        session::State st2;
        seq::Sequencer seq2;
        int bpm = 0;
        back.toApp (seq2, st2, bpm);
        const seq::Scene r1 = seq2.scene (0);
        ft::check (r1.fx[0] == seq::kFxOff && std::all_of (r1.fxSlot.begin(), r1.fxSlot.end(), [] (const auto& c)
                   { return std::all_of (c.begin(), c.end(), [] (signed char v) { return v == seq::kFxKeep; }); }),
                   "S1 relue : bouton FX de A, aucun effet");
        ft::check (seq2.scene (1).fxSlot == w->sequencer.scene (1).fxSlot, "S2 relue : identique");
    }
})
