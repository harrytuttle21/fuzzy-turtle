// RC5d1 (18/12) : bouton FOLLOW de la Maschine = un seul Follow pour les vues Tracker et Song (ordinateur et
// ecrans de la Maschine, choix A b) ; le master agit aussi sur les pistes Multi Audio ; Shift + MUTE met
// aussi toutes les pistes Multi Audio en Mute (choix B c) ; RC5d2 : seulement tant que MUTE est tenu.
#include "harness.h"
#include <QPushButton>

namespace
{
int light (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : l.buttonFrame()[1 + (size_t) c->second.slot];
}

// Dernier volume (gain) de la piste t recu par le faux moteur (-1 : rien)
double lastTrackGain (ft::FakeEngine& fake, int t)
{
    fake.read();
    double g = -1;
    for (const auto& m : fake.messages)
        if (m.address == "/fuzzy/proto/clip/track" && m.args.size() >= 5 && m.arg (0) == t)
            g = m.args.value (3).toDouble();
    return g;
}
}

FT_TEST_MAIN ("rc5d1_test", {
    ft::FakeEngine fake;
    ft::check (fake.ok, "faux moteur sur le port 57390");
    auto w = ft::makeWindow();

    ft::section ("1. FOLLOW : un seul reglage, Tracker et Song");
    w->setViewFollow (true);
    ft::check (light (*w, "follow") > 0, "voyant FOLLOW allume");
    const int on = light (*w, "follow");
    ft::press (*w, "follow");
    ft::check (! w->viewFollow && w->toastText == "FOLLOW OFF", "FOLLOW : off, message");
    ft::check (! w->tracker->follow && ! w->songView->follow, "vues Tracker et Song : Follow off toutes les deux");
    ft::check (! w->trackerFollowButton->isChecked() && ! w->songFollowButton->isChecked(), "boutons Follow de l'ordinateur decoches");
    ft::check (light (*w, "follow") < on, "voyant FOLLOW doux");
    ft::check (! QSettings().value ("view/follow").toBool(), "garde");
    ft::press (*w, "follow");
    ft::check (w->viewFollow && w->tracker->follow && w->songView->follow && w->toastText == "FOLLOW ON", "FOLLOW encore : on partout");
    w->songFollowButton->click();
    ft::check (! w->viewFollow && ! w->tracker->follow && ! w->trackerFollowButton->isChecked(), "Follow de l'onglet Songs : le Tracker suit aussi");
    w->trackerFollowButton->click();
    ft::check (w->viewFollow && w->songView->follow && w->songFollowButton->isChecked(), "Follow de l'onglet Tracker : la Song suit aussi");

    ft::section ("2. Page TRACKER de la Maschine pendant la lecture");
    w->stepPlayRow = 40;
    const int cursor = w->patternView->selectedRow();
    ft::check (w->trackerCenter (true) == 40, "FOLLOW on : la ligne qui joue");
    ft::press (*w, "follow");
    ft::check (w->trackerCenter (true) == cursor, "FOLLOW off : le curseur reste");
    ft::check (w->trackerCenter (false) == cursor, "a l'arret : le curseur");
    ft::press (*w, "follow");
    w->stepPlayRow = -1;

    ft::section ("3. Master sur les pistes Multi Audio");
    w->addMultiTrack (false);
    w->addMultiTrack (false);
    w->state.multi[0].volume = 100;
    w->state.multi[1].volume = 80;
    w->state.masterVolume = 100;
    w->syncMultiTimeline();
    ft::wait (100);
    ft::check (std::abs (lastTrackGain (fake, 0) - 1.0) < 1e-3, "master 100 : piste 1 a 1.0");
    w->state.masterVolume = 50;
    w->syncSoundVolumes();                            // le minuteur de 40 ms
    ft::wait (100);
    ft::check (std::abs (lastTrackGain (fake, 0) - 0.5) < 1e-3 && std::abs (lastTrackGain (fake, 1) - 0.4) < 1e-3,
               QString ("master 50 : pistes a 0.5 et 0.4 (recu %1, %2)").arg (lastTrackGain (fake, 0)).arg (lastTrackGain (fake, 1)));
    w->state.masterVolume = 100;
    w->syncSoundVolumes();
    ft::wait (100);
    ft::check (std::abs (lastTrackGain (fake, 1) - 0.8) < 1e-3, "master 100 : piste 2 revient a 0.8");

    ft::section ("4. Shift + MUTE tenu : pistes Multi Audio en Mute, retour au relachement (RC5d2)");
    w->state.multi[1].mute = true;                    // deja coupee avant le geste
    w->refreshMuteSolo();
    ft::shift (*w, true);
    ft::button (*w, "mute", true);
    ft::check (w->state.multi[0].mute && w->state.multi[1].mute, "MUTE tenu : toutes les pistes Multi Audio en Mute");
    ft::check (w->toastText == "ALL OFF, MULTI AUDIO MUTED", "message : " + w->toastText);
    ft::shift (*w, false);                            // Shift relache d'abord : MUTE compte
    ft::check (w->state.multi[0].mute, "Shift relache, MUTE tenu : toujours en Mute");
    ft::button (*w, "mute", false);
    ft::check (! w->state.multi[0].mute, "MUTE relache : la piste 1 reprend");
    ft::check (w->state.multi[1].mute, "la piste 2, deja coupee avant, le reste");
    ft::check (! w->muteHeld, "MUTE n'est plus tenu");
    w->state.multi[1].mute = false;
    ft::shift (*w, true);
    ft::button (*w, "mute", true);
    w->maschineUnplugged();
    ft::check (! w->state.multi[0].mute, "Maschine debranchee pendant le geste : les pistes reprennent");
    w->state.multi.clear();
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::check (w->toastText == "ALL SOUNDS OFF", "sans piste Multi Audio : comme avant");
})
