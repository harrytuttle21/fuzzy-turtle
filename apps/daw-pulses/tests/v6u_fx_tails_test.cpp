// V6u (11/12) : FX tails. Settings > Audio > « FX tails » : Ring out (par defaut) = un effet qu'on
// coupe (bypass, bouton FX, scene) laisse finir sa queue de reverb / delay ; Cut = coupe net (avant).
//   - reglage de l'ordinateur (QSettings « audio/fxTails »), envoye au moteur : /fuzzy/proto/fx/tails 1 / 0 ;
//   - envoye tout de suite quand on le change, et a chaque (re)demarrage du moteur (syncFx (true)).
#include "harness.h"

#include "settings_dialog.h"

#include <QComboBox>

FT_TEST_MAIN ("v6u_fx_tails_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (100);

    ft::section ("Reglage de depart : Ring out, envoye au moteur au demarrage");
    fake.clear();
    w->syncFx (true);                                // comme au (re)demarrage du moteur
    ft::wait (100);
    auto sent = fake.only ("/fuzzy/proto/fx/tails");
    ft::check (sent.size() == 1 && sent.back().arg (0) == 1, "moteur demarre : fx/tails 1 (Ring out)");
    fake.clear();
    w->syncFx();                                     // simple mise a jour : pas renvoye
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/fx/tails") == 0, "mise a jour ordinaire : rien de plus");

    ft::section ("Settings > Audio : la liste FX tails");
    {
        SettingsDialog d (*w->engine, w.get());
        auto* box = d.findChild<QComboBox*> ("fxTails");
        ft::check (box != nullptr, "la liste « FX tails » existe (page Audio)");
        if (box == nullptr)
            return ft::finish ("v6u_fx_tails_test");
        ft::check (box->count() == 2 && box->itemText (0) == "Ring out" && box->itemText (1) == "Cut",
                   "choix : Ring out, Cut");
        ft::check (box->currentIndex() == 0, "Ring out choisi au depart");
        d.resize (620, 460);
        d.show();
        ft::wait (100);
        d.grab().save ("v6u_fx_tails_settings.png");
        fake.clear();
        box->setCurrentIndex (1);
        emit box->activated (1);                     // l'utilisateur choisit Cut
        ft::wait (100);
        sent = fake.only ("/fuzzy/proto/fx/tails");
        ft::check (sent.size() == 1 && sent.back().arg (0) == 0, "Cut : envoye tout de suite (fx/tails 0)");
        ft::check (! QSettings().value ("audio/fxTails", true).toBool(), "Cut garde dans les reglages");
    }
    {
        SettingsDialog d (*w->engine, w.get());
        auto* box = d.findChild<QComboBox*> ("fxTails");
        ft::check (box != nullptr && box->currentIndex() == 1, "fenetre rouverte : Cut");
        fake.clear();
        w->syncFx (true);
        ft::wait (100);
        sent = fake.only ("/fuzzy/proto/fx/tails");
        ft::check (sent.size() == 1 && sent.back().arg (0) == 0, "moteur redemarre : Cut renvoye (fx/tails 0)");
        fake.clear();
        box->setCurrentIndex (0);
        emit box->activated (0);                     // retour a Ring out
        ft::wait (100);
        sent = fake.only ("/fuzzy/proto/fx/tails");
        ft::check (sent.size() == 1 && sent.back().arg (0) == 1, "Ring out : fx/tails 1");
        ft::check (QSettings().value ("audio/fxTails", false).toBool(), "Ring out garde");
    }
})
