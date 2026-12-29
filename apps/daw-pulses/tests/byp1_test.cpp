// BYP1 (29/12) : le bouton Bypass de la fenetre d'un effet Fuzzy : le meme reglage que dans le Mixer.
#include "harness.h"
#include "mixer_view.h"

FT_TEST_MAIN ("byp1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    st.fxPath[1][2] = "Fuzzy EQ.fzplugin";
    w->syncFx();
    ft::wait (40);
    fake.clear();
    emit w->engine->fxBypassAsked (1, 2);
    ft::wait (60);
    auto sent = fake.only ("/fuzzy/proto/fx/bypass");
    ft::check (st.fxBypass[1][2] && sent.size() == 1 && sent[0].arg (0) == 1 && sent[0].arg (1) == 2 && sent[0].arg (2) == 1, "bouton de la fenetre : coupe dans le projet, et dit au moteur");
    fake.clear();
    emit w->mixer->fxBypassClicked (1, 2);
    ft::wait (60);
    sent = fake.only ("/fuzzy/proto/fx/bypass");
    ft::check (! st.fxBypass[1][2] && sent.size() == 1 && sent[0].arg (2) == 0, "Bypass du Mixer : le rallume (le meme reglage)");
    fake.clear();
    emit w->engine->fxBypassAsked (1, 0);
    emit w->engine->fxBypassAsked (-1, 0);
    emit w->engine->fxBypassAsked (99999, 2);
    emit w->engine->fxBypassAsked (1, 9);
    ft::wait (60);
    ft::check (! st.fxBypass[1][0] && fake.count ("/fuzzy/proto/fx/bypass") == 0, "case vide ou hors limites : rien");
})
