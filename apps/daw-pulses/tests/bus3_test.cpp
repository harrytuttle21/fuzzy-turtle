// BUS3a (26/12) : bouton FX d'un bus : plus rien n'y entre, la queue finit (choix 1a) ; effets des bus par scene : depart de la scene,
// fenetre « Edit FX... », Store FX, info-bulle, Cmd+Z, projet (cle a part) et ancien projet, page SCENE FX de la Maschine.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "maschine_link.h"
#include "mixer_view.h"
#undef private
#undef protected
#include "harness.h"

#include <QJsonDocument>

namespace
{
void drive (std::vector<std::pair<QString, int>> sets, QStringList clicks, bool ok, std::function<void (QDialog*)> look = {})
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [=]
    {
        auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! d || d->objectName() != "sceneFxDialog")
        {
            if (++*tries < 300)
                QTimer::singleShot (10, *poll);
            return;
        }
        for (const QString& b : clicks)
            if (auto* button = d->findChild<QPushButton*> (b))
                button->click();
        for (const auto& [name, index] : sets)
            if (auto* box = d->findChild<QComboBox*> (name))
                box->setCurrentIndex (index);
        if (look)
            look (d);
        ok ? d->accept() : d->reject();
    };
    QTimer::singleShot (10, *poll);
}
}

FT_TEST_MAIN ("bus3_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    using S = session::State;
    const size_t b1 = (size_t) S::busFxChain (0);
    const size_t b2 = (size_t) S::busFxChain (1);
    constexpr size_t s1 = S::kMasterFx + 1;                 // leur place dans la scene
    constexpr size_t s2 = S::kMasterFx + 2;
    const auto shot = [&] (const char* name, const QImage& i) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) i.save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto sends = [&] { ft::wait (50); QStringList l; for (const auto& x : fake.only ("/fuzzy/proto/bus/send")) l << QString ("%1 %2 %3 %4").arg (x.args.value (0).toInt()).arg (x.args.value (1).toInt()).arg (x.args.value (2).toInt()).arg (x.args.value (3).toDouble(), 0, 'f', 2); return l; };
    st.busName[0] = "Reverb";
    st.fxPath[0][0] = "/fake/comp.fzplugin";
    st.fxPath[S::kMasterFx][0] = "/fake/limiter.fzplugin";
    st.fxPath[b1][0] = "/fake/room.fzplugin";
    st.fxPath[b2][0] = "/fake/delay.fzplugin";
    st.fxPath[b2][1] = "/fake/filter.fzplugin";
    st.groupSend[0] = { 80, 40, 0, 0 };
    st.soundSend[2] = { 50, 0, 0, 0 };
    w->addMultiTrack();
    st.multi[0].sends = { 60, 0, 0, 0 };
    w->syncFx();
    w->syncBuses();
    w->refreshAll();
    ft::wait (80);

    ft::section ("1. Bouton FX d'un bus : ferme (choix 1a)");
    fake.clear();
    w->toggleFxChain ((int) b1);
    QStringList l = sends();
    ft::check (st.busClosed (0) && ! st.busClosed (1) && l.contains ("1 0 0 0.00") && l.contains ("0 2 0 0.00") && l.contains ("2 0 0 0.00") && l.size() == 3, "eteint : groupe, son et piste n'envoient plus au bus 1 : " + l.join (" ; "));
    ft::check (fake.only ("/fuzzy/proto/fx/chain").empty(), "la reverb tourne toujours : sa queue finit");
    ft::check (st.groupSend[0][0] == 80 && w->statusBar()->currentMessage().contains ("1 Reverb"), "les cases gardent leur valeur : " + w->statusBar()->currentMessage());
    fake.clear();
    w->toggleFxChain ((int) b1);
    ft::check (sends().contains ("1 0 0 0.80") && ! st.busClosed (0), "rallume : les envois reviennent");
    fake.clear();
    w->toggleFxChain (0);
    ft::check (fake.only ("/fuzzy/proto/fx/chain").size() <= 1 && sends().isEmpty() && (ft::wait (40), fake.only ("/fuzzy/proto/fx/chain").size() == 1), "groupe A : son bouton FX comme avant (court-circuit)");
    w->toggleFxChain (0);
    st.fxBypass[b2][0] = true;
    ft::check (! st.busClosed (1), "un effet sur deux coupe : le bus reste ouvert");
    st.fxBypass[b2][1] = true;
    fake.clear();
    w->syncFx();
    ft::check (st.busClosed (1) && sends() == QStringList ("1 0 1 0.00"), "tous coupes : ferme aussi (pas de copie du son sec)");
    st.fxBypass[b2] = {};
    w->syncFx();
    st.fxChainOff[b1] = true;
    st.fxPath[b1][0].clear();
    ft::check (! st.busClosed (0), "bus sans effet : jamais ferme");
    st.fxPath[b1][0] = "/fake/room.fzplugin";
    st.fxChainOff[b1] = false;
    w->syncFx();

    ft::section ("2. Une scene coupe un bus, une autre le rallume");
    for (int i : { 0, 1, 2 })
    {
        seq::Scene sc;
        sc.used = true;
        sc.pattern[0] = 0;
        if (i < 2)
            sc.fx[s1] = i == 0 ? seq::kFxOff : seq::kFxOn;
        if (i == 0)
            sc.fxSlot[s2][0] = seq::kFxOff;
        w->sequencer.setScene (i, sc);
    }
    fake.clear();
    w->patternBar->chooseScene (0);
    ft::wait (100);
    ft::check (st.fxChainOff[b1] && st.busClosed (0) && st.fxBypass[b2][0] && ! st.fxBypass[b2][1] && ! st.fxChainOff[S::kMasterFx] && ! st.fxChainOff[0] && sends().contains ("1 0 0 0.00"), "couplet : reverb coupee, delay du bus 2 en bypass, le reste intact");
    w->patternBar->chooseScene (2);
    ft::wait (100);
    ft::check (st.fxChainOff[b1], "scene sans reglage : rien ne bouge");
    fake.clear();
    w->patternBar->chooseScene (1);
    ft::wait (100);
    ft::check (! st.fxChainOff[b1] && st.fxBypass[b2][0] && sends().contains ("1 0 0 0.80"), "refrain : la reverb revient, le bus 2 reste comme il est");
    st.fxBypass[b2] = {};
    w->syncFx();
    {
        const QString keep = st.fxPath[b1][0];
        st.fxPath[b1][0].clear();
        w->patternBar->chooseScene (0);
        ft::wait (60);
        ft::check (! st.fxChainOff[b1], "effet retire du bus depuis : la scene n'y touche pas");
        st.fxPath[b1][0] = keep;
        w->patternBar->chooseScene (1);
        ft::wait (60);
        st.fxBypass[b2] = {};
        w->syncFx();
    }

    ft::section ("3. Edit FX..., Store FX, Cmd+Z");
    QStringList order;
    ft::readMenuAndPick (nullptr, "Edit FX...");
    drive ({ { "fx_18_1", 2 }, { "fx_17_0", 0 } }, {}, true, [&] (QDialog* d)
    {
        shot ("bus3-edit.png", d->grab().toImage());
        for (auto* x : d->findChildren<QLabel*>())
            if (x->text() == "Group A" || x->text() == "1 Reverb" || x->text() == "Bus 2" || x->text() == "Master")
                order << x->text();
    });
    w->patternBar->sceneMenu (2, QPoint (200, 200));
    ft::wait (150);
    ft::check (order == QStringList ({ "Group A", "1 Reverb", "Bus 2", "Master" }), "lignes : " + order.join (", "));
    seq::Scene got = w->sequencer.scene (2);
    ft::check (got.fxSlot[s2][0] == seq::kFxOff && got.fx[s1] == seq::kFxKeep && got.fx[s2] == seq::kFxKeep, "scene 3 : seulement le delay du bus 2");
    w->undo (false);
    ft::wait (40);
    ft::check (! w->sequencer.scene (2).hasFx(), "Cmd+Z");
    st.fxChainOff[b1] = true;
    ft::readMenuAndPick (nullptr, "Edit FX...");
    drive ({}, { "sceneFxTake" }, true);
    w->patternBar->sceneMenu (2, QPoint (200, 200));
    ft::wait (150);
    got = w->sequencer.scene (2);
    ft::check (got.fx[s1] == seq::kFxOff && got.fx[s2] == seq::kFxOn && got.fxSlot[s2][1] == seq::kFxOn && got.fx[0] == seq::kFxOn, "Take FX buttons now : les bus aussi");
    seq::Scene none = got;
    none.clearFx();
    w->sequencer.setScene (2, none);
    ft::readMenuAndPick (nullptr, "Store FX (FX buttons now)");
    w->patternBar->sceneMenu (2, QPoint (200, 200));
    ft::wait (100);
    ft::check (w->sequencer.scene (2).fx == got.fx && w->sequencer.scene (2).fxSlot == got.fxSlot, "Store FX : pareil");
    bool tip = false;
    for (auto* b : w->patternBar->findChildren<QAbstractButton*>())
        tip = tip || b->toolTip().contains ("1 Reverb off");
    ft::check (tip, "info-bulle : « 1 Reverb off »");

    ft::section ("4. Le projet");
    QTemporaryDir dir;
    QString error;
    Project p;
    p.name = "BUS3";
    p.fromApp (w->sequencer, st, 120);
    ft::check (p.save (dir.path(), error), "enregistre");
    QFile f (p.file);
    const bool opened = f.open (QIODevice::ReadOnly);
    const QJsonArray scenes = QJsonDocument::fromJson (f.readAll()).object()["scenes"].toArray();
    const QJsonObject j = scenes.at (0).toObject();
    ft::check (opened && j["bus_fx"].toObject() == QJsonObject ({ { "1", "off" }, { "2.1", "off" } }) && ! j.contains ("fx"), "les bus ont leur propre cle, que le pilote ne perd pas");
    Project back;
    session::State other;
    seq::Sequencer seq2;
    int bpm = 0;
    back.load (p.file, error);
    back.toApp (seq2, other, bpm);
    bool same = true;
    for (int i : { 0, 1, 2 }) same &= seq2.scene (i).fx == w->sequencer.scene (i).fx && seq2.scene (i).fxSlot == w->sequencer.scene (i).fxSlot;
    ft::check (same && other.fxChainOff[b1], "relu : identique");
    seq::Scene old;
    old.used = true;
    old.fx[0] = seq::kFxOff;
    w->sequencer.setScene (0, old);
    p.fromApp (w->sequencer, st, 120);
    p.save (dir.path(), error);
    QFile f2 (p.file);
    f2.open (QIODevice::ReadOnly);
    const QJsonObject k = QJsonDocument::fromJson (f2.readAll()).object()["scenes"].toArray().at (0).toObject();
    ft::check (k["fx"].toObject() == QJsonObject ({ { "A", "off" } }) && ! k.contains ("bus_fx"), "scene sans bus : ecrite comme avant");

    ft::section ("5. Maschine, page SCENE FX (sans la machine)");
    ft::check (w->sfxVoices() == QList<int> ({ 0, 17, 18, 16 }), "A, BUS1, BUS2, MASTER");
    w->sequencer.setCurrentScene (2);
    w->maschineMode = MainWindow::ModeScene;
    w->sfxOn = true;
    w->sfxRow = 1;
    w->sfxCol = 0;
    fuzzy::control::Canvas c;
    w->paintSceneFx (c, QColor (252, 140, 40));
    shot ("bus3-maschine.png", ft::toImage (c));
    w->sfxTurn (-1);
    ft::check (w->sequencer.scene (2).fx[s1] == seq::kFxOn, "4D tourne : BUS1 de OFF a ON");
})
