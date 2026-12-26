// B1 (26/12) : une nouvelle piste audio recuperait les effets de la piste 1 du projet ouvert juste avant.
// Et les liens PARAMS des effets suivent leur piste (retirer, deplacer, Cmd+Z).
#include "harness.h"

FT_TEST_MAIN ("b1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    using S = session::State;
    QTemporaryDir tmp;
    QString error;
    auto& st = w->state;
    const auto save = [&] (const char* name)
    {
        w->project.name = name;
        w->project.fromApp (w->sequencer, st, 120);
        ft::check (w->project.save (tmp.path(), error), QString ("projet %1 enregistre %2").arg (name, error));
        return w->project.file;
    };
    const auto chain = [] (int t) { return (size_t) S::multiFxChain (t); };
    const auto left = [&]
    {
        int n = 0;
        for (int c = 0; c < S::kFxChains; ++c)
            for (int k = 0; k < S::kFxSlots; ++k)
                n += ! st.fxPath[(size_t) c][(size_t) k].isEmpty() || ! st.fxParams[(size_t) c][(size_t) k].isEmpty() || st.fxBypass[(size_t) c][(size_t) k];
        return n;
    };

    ft::section ("1. Projet A (piste 1 avec un effet), projet B tire de A, sans piste");
    w->addMultiTrack();
    st.fxPath[chain (0)][0] = "/x/REVERB.fzplugin";
    st.fxBypass[chain (0)][0] = true;
    st.fxChainOff[chain (0)] = true;
    st.fxParams[chain (0)][0] = "{\"plugin\":\"Reverb\"}";
    const QString a = save ("AAA");
    w->removeMultiTrack (0);
    const QString b = save ("BBB");
    w->openProjectFile (a, true);
    ft::check (st.multi.size() == 1 && st.fxPath[chain (0)][0].endsWith ("REVERB.fzplugin") && st.fxBypass[chain (0)][0] && st.fxChainOff[chain (0)], "A : sa piste et son effet");
    w->openProjectFile (b, true);
    ft::check (st.multi.isEmpty() && left() == 0 && ! st.fxChainOff[chain (0)], "B ouvert apres A : plus aucun effet de A");
    w->addMultiTrack();
    ft::check (! st.hasFx (S::multiFxChain (0)), "nouvelle piste : sans effet");
    for (int c = 0; c < S::kFxChains; ++c)
        st.fxPath[(size_t) c][0] = "/x/E.fzplugin";
    w->openProjectFile (b, true);
    ft::check (left() == 0, "toutes les voies pleines, puis B : tout est vide");

    ft::section ("2. Les liens PARAMS suivent leur piste");
    w->openProjectFile (b, true);
    for (int t = 0; t < 3; ++t)
    {
        w->addMultiTrack();
        st.fxPath[chain (t)][0] = QString ("/x/%1.fzplugin").arg (t);
        st.fxParams[chain (t)][0] = QString ("liens %1").arg (t);
    }
    const auto links = [&] { return QStringList { st.fxParams[chain (0)][0], st.fxParams[chain (1)][0], st.fxParams[chain (2)][0] }.join (","); };
    w->removeMultiTrack (0);
    ft::check (links() == "liens 1,liens 2,", "piste 1 retiree : " + links());
    w->undo (false);
    ft::check (links() == "liens 0,liens 1,liens 2" && st.multi.size() == 3, "Cmd+Z : " + links());
    w->moveMultiTrack (0, 2);
    ft::check (links() == "liens 1,liens 2,liens 0", "piste 1 mise en 3 : " + links());
    w->undo (false);
    ft::check (links() == "liens 0,liens 1,liens 2", "Cmd+Z : " + links());
})
