// 08/12 : volume des sons plugins (Mix Sounds, Mixer, master). Beaucoup de plugins ignorent la force
// de frappe : un son plugin garde la velocite jouee, et son volume part au moteur
// (/fuzzy/proto/sound/volume : groupe, son, pour mille). Les sons samples ne changent pas.
#include "harness.h"

namespace {

int lastVolume (ft::FakeEngine& fake, int group, int sound)
{
    int v = -1;
    for (const auto& m : fake.only ("/fuzzy/proto/sound/volume"))
        if (m.arg (0) == group && m.arg (1) == sound)
            v = m.arg (2);
    return v;
}

int lastHitVelocity (ft::FakeEngine& fake, int sound)
{
    const auto h = fake.hits (sound);
    return h.empty() ? -1 : h.back().arg (1);
}

} // namespace

FT_TEST_MAIN ("plugin_volume_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int a5 = session::State::index (0, 5), a6 = session::State::index (0, 6);
    w->state.samples[(size_t) a5] = "/tmp/none/A-05.fzplugin";        // son plugin
    w->state.samples[(size_t) a6] = "/tmp/none/snare.wav";            // son sample
    ft::wait (120);

    ft::section ("Son plugin : volume du son -> moteur, force de frappe gardee");
    fake.clear();
    w->state.soundVolume[(size_t) a5] = 50;
    ft::wait (120);
    ft::check (lastVolume (fake, 0, 5) == 500, QString ("volume envoye : %1 (500 attendu)").arg (lastVolume (fake, 0, 5)));
    ft::pad (*w, 5, true, 100, 30);
    ft::pad (*w, 5, false, 100, 30);
    ft::check (lastHitVelocity (fake, 5) == 100, QString ("velocite envoyee : %1 (100 = jouee)").arg (lastHitVelocity (fake, 5)));

    ft::section ("Groupe et master s'ajoutent (50 % x 50 % x 80 % = 200)");
    w->state.groupVolume[0] = 50;
    w->state.masterVolume = 80;
    ft::wait (120);
    ft::check (lastVolume (fake, 0, 5) == 200, QString ("volume envoye : %1").arg (lastVolume (fake, 0, 5)));

    ft::section ("Rien n'est renvoye si rien ne change");
    fake.clear();
    ft::wait (200);
    ft::check (fake.count ("/fuzzy/proto/sound/volume") == 0, QString ("messages : %1").arg (fake.count ("/fuzzy/proto/sound/volume")));

    ft::section ("Volume 0 : silence (pas de note)");
    w->state.soundVolume[(size_t) a5] = 0;
    ft::wait (120);
    fake.clear();
    ft::pad (*w, 5, true, 100, 30);
    ft::pad (*w, 5, false, 100, 30);
    ft::check (fake.hits (5).empty(), "aucune note envoyee");

    ft::section ("Son sample : comme avant (le volume reduit la force de frappe)");
    w->state.groupVolume[0] = 100;
    w->state.masterVolume = 100;
    w->state.soundVolume[(size_t) a6] = 50;
    fake.clear();
    ft::pad (*w, 6, true, 100, 30);
    ft::pad (*w, 6, false, 100, 30);
    ft::check (lastHitVelocity (fake, 6) == 50, QString ("velocite du sample : %1 (50 attendu)").arg (lastHitVelocity (fake, 6)));
    ft::wait (120);
    ft::check (lastVolume (fake, 0, 6) == -1, "aucun volume moteur pour un son sample");

    ft::section ("Le son n'est plus un plugin : son volume moteur revient a 1000");
    w->state.soundVolume[(size_t) a5] = 70;
    ft::wait (120);
    w->state.samples[(size_t) a5] = "/tmp/none/kick.wav";
    ft::wait (120);
    ft::check (lastVolume (fake, 0, 5) == 1000, QString ("volume moteur : %1").arg (lastVolume (fake, 0, 5)));

    ft::section ("Moteur redemarre : tous les volumes des plugins sont renvoyes");
    w->state.samples[(size_t) a5] = "/tmp/none/A-05.fzplugin";
    ft::wait (120);
    w->engine->process.kill();
    w->engine->process.waitForFinished (2000);
    ft::wait (120);
    fake.clear();
    w->engine->process.start ("sleep", { "600" });
    w->engine->process.waitForStarted (2000);
    ft::wait (150);
    ft::check (lastVolume (fake, 0, 5) == 700, QString ("renvoye apres redemarrage : %1").arg (lastVolume (fake, 0, 5)));
})
