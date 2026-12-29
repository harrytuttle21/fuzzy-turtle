// SC1 (29/12) : Side-chain de Fuzzy Compressor cote appli : les noms des pads envoyes au moteur, l'encodeur qui saute les pads vides.
#include "harness.h"
#include "plugins.h"
#include <fuzzy/effects.h>

FT_TEST_MAIN ("sc1_test", {
    namespace c = fzfx::comp;
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    QDir().mkpath (shotDir);
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    using S = session::State;

    ft::section ("1. Les noms");
    w->placesSent.fill ({});
    fake.clear();
    st.groupLabel[0] = "DRUMS";
    st.soundLabel[(size_t) S::index (0, 1)] = QString::fromUtf8 ("Kick é");
    { seq::Cell n; n.note = 60; w->sequencer.setCell (0, 0, 0, n); }
    w->syncPlaceNames();
    ft::wait (60);
    auto sent = fake.only ("/fuzzy/proto/names");
    ft::check (sent.size() == 16, QString ("16 groupes envoyes : %1").arg (sent.size()));
    const auto of = [&] (int g) -> ft::OscMessage { for (const auto& m : sent) if (m.arg (0) == g) return m; return {}; };
    ft::check (of (0).args.size() == 18 && of (0).args[1].toString() == "A DRUMS" && of (0).args[2].toString() == QString::fromUtf8 ("Kick é") && of (0).args[3].toString() == "Snare", "groupe A : son nom, puis ses pads");
    ft::check (of (5).args.size() == 18 && of (5).args[1].toString() == "F" && of (5).args[2].toString().isEmpty(), "groupe vide : aucun pad dans la liste");
    fake.clear();
    w->syncPlaceNames();
    ft::wait (40);
    ft::check (fake.count ("/fuzzy/proto/names") == 0, "rien n'a change : rien n'est renvoye");
    st.soundLabel[(size_t) S::index (0, 2)] = "Caisse";
    ft::wait (1300);
    sent = fake.only ("/fuzzy/proto/names");
    ft::check (sent.size() == 1 && of (0).args.size() == 18 && of (0).args[3].toString() == "Caisse", "un nom change : ce groupe seulement, dans la seconde");

    ft::section ("2. L'encodeur saute ce qui est vide");
    const int kick = c::keyOf (0, 1);
    ft::check (w->nextTrigger (0, 1) == c::keyOf (0, 0) && w->nextTrigger (0, 2) == kick && w->nextTrigger (kick, -2) == 0 && w->nextTrigger (kick, -9) == 0, "Off, groupe A, A-01");
    ft::check (w->nextTrigger (c::keyOf (0, 16), 1) == c::keyOf (0, 16), "apres le dernier son : il s'arrete (les groupes vides sont sautes)");
    st.samples[(size_t) S::index (2, 3)] = home.path() + "/tom.wav";
    w->syncPlaceNames();
    ft::check (w->nextTrigger (c::keyOf (0, 16), 1) == c::keyOf (2, 0), "un son dans C : le groupe C vient apres A");

    ft::section ("3. Page PARAMS de la Maschine");
    st.fxPath[1][0] = "Fuzzy Compressor.fzplugin";
    w->prmKind = 1; w->prmA = 1; w->prmB = 0;
    w->paramsOpen (1, 1, 0);
    QList<EngineLink::PluginParam> list;
    for (const char* n : { "Threshold", "Ratio", "Attack", "Release", "Knee", "Makeup", "Mix", "Low Cut" }) list.append ({ n, "50 %", 0.5f, 0 });
    list.append ({ "Side-chain", "Off", 0, c::kKeys });
    emit w->engine->paramsReceived (1, 1, 0, 9, 0, list);
    ft::check (w->prmTotal == 9 && w->paramPages() - w->paramUserPages() == 2, "deux pages : les 8 boutons, puis Side-chain");
    w->prmPage = w->paramUserPages() + 1;
    fake.clear();
    w->paramsKnob (0, 24);
    ft::wait (60);
    const auto set = fake.only ("/fuzzy/proto/params/set");
    ft::check (! set.empty() && c::key (set.back().args.last().toFloat()) == kick, QString ("deux crans : A-01 (%1 message)").arg (set.size()));
    emit w->engine->paramChanged (1, 1, 0, 8, c::keyValue (kick), "A-01 Kick");
    ft::screens (*w).save (shotDir + "/sc1_maschine.png");
    ft::check (w->prmCache[8].text == "A-01 Kick", "le nom du pad a l'ecran");
})
