// A5a (22/12) : reglages sur la Maschine. SETTINGS ouvre (2e appui ou 8 BACK : ferme) ; Shift + SETTINGS : la
// fenetre de l'ordinateur (teste dans a1_test). Onglets 1 AUDIO, 3 HARDWARE (MIDI et COLOR : a5b_test). AUDIO : Output,
// Input, Sample rate, Buffer en attente jusqu'a 7 APPLY ; en fermant : « Apply? » 7 YES / 8 NO ; FX tails, Loops,
// Mute / Solo (choix du 22/12) tout de suite. HARDWARE : tout de suite. Les pads jouent pendant les reglages.
#include "harness.h"
#include "settings_dialog.h"

namespace
{
using S = session::State;

int lightOf (MainWindow& w, const char* name)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    const auto c = l.calibration().lights.find (name);
    return c == l.calibration().lights.end() ? -1 : (int) l.buttonFrame()[1 + (size_t) c->second.slot];
}

int audioSets (ft::FakeEngine& fake) { return (int) fake.only ("/fuzzy/proto/audio/set").size(); }
}

FT_TEST_MAIN ("a5a_test", {
    // Le fichier des reglages de la Maschine (partage avec le pilote) : garde, puis remis tel quel a la fin
    const QString hwFile = QDir::homePath() + "/.config/fuzzy-turtle/hardware.json";
    QFile saved (hwFile);
    const bool hadHw = saved.open (QIODevice::ReadOnly);
    const QByteArray hwBytes = hadHw ? saved.readAll() : QByteArray();
    saved.close();
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->multiDock->close();
    ft::wait (50);
    // la carte son vue par l'appli (le faux moteur ne repond pas)
    AudioState& a = w->engine->audio;
    a.device = "Built-in Output";
    a.outputs = { "Built-in Output", "MiniFuse 4", "Maschine MK3" };
    a.inputs = { "Built-in Microphone", "MiniFuse 4" };
    a.rate = 48000;
    a.buffer = 128;
    a.rates = { 44100, 48000, 96000 };
    a.buffers = { 64, 96, 128, 256, 512 };
    a.latencyMs = 5.3;
    QSettings().setValue ("input", QString());

    ft::section ("1. SETTINGS ouvre les reglages (onglet AUDIO), les pads jouent toujours");
    w->setMaschineMode (MainWindow::ModeMixer);      // on revient a ce mode en fermant
    ft::press (*w, "settings");
    ft::check (w->maschineMode == MainWindow::ModeSettings && w->setPage == MainWindow::SetAudio, "mode SETTINGS, AUDIO");
    ft::check (lightOf (*w, "settings") > lightOf (*w, "file"), "voyant SETTINGS vif");
    ft::check (! w->modeTakesPads(), "les pads jouent leur son");
    ft::screens (*w).save ("a5a_audio.png");

    ft::section ("2. AUDIO : Output en attente de 7 APPLY ; FX tails, Loops, Mute / Solo tout de suite");
    w->knobAcc.fill (0);
    fake.clear();
    w->soundKnob (1, 50);                            // encodeur 1 : Output suivant
    ft::check (w->setAudioWait.on && w->setAudioWait.output == "MiniFuse 4", "Output : MiniFuse 4 en attente");
    ft::check (audioSets (fake) == 0, "rien n'est envoye au moteur avant APPLY");
    w->soundKnob (4, 50);                            // Buffer : 256
    ft::check (w->setAudioWait.buffer == 256 && w->setAudioWait.rate == 48000, "Buffer 256 en attente, frequence gardee");
    ft::screens (*w).save ("a5a_audio_wait.png");
    ft::check (lightOf (*w, "screen_7") > 0, "7 APPLY allume");
    ft::press (*w, "screen_7");
    ft::wait (50);
    const auto sets = fake.only ("/fuzzy/proto/audio/set");
    ft::check (sets.size() == 1 && sets[0].args.value (0).toString() == "MiniFuse 4" && sets[0].arg (3) == 256,
               "APPLY : le moteur recoit MiniFuse 4, 256");
    ft::check (! w->setAudioWait.on && QSettings().value ("output").toString() == "MiniFuse 4", "retenu (Settings > Audio pareil)");
    a.device = "MiniFuse 4";                         // la reponse du moteur
    a.buffer = 256;
    w->soundKnob (5, 50);
    ft::check (! fxTailsRingOut(), "encodeur 5 : FX tails = Cut, tout de suite");
    w->soundKnob (5, -50);
    ft::check (fxTailsRingOut(), "et retour Ring out");
    w->soundKnob (6, 50);
    ft::check (keepLoopsOnOpen(), "encodeur 6 : Loops = Keep playing");
    w->soundKnob (6, -50);
    w->soundKnob (7, 100);
    ft::check (MainWindow::muteSoloRule() == "save", "encodeur 7 : Mute / Solo = Save with project");
    w->soundKnob (7, -100);
    ft::check (MainWindow::muteSoloRule() == "reset", "et retour Reset");

    ft::section ("3. Fermer avec un changement en attente : Apply? 7 YES / 8 NO");
    w->soundKnob (2, 50);                            // Input : Built-in Microphone
    ft::check (w->setAudioWait.on && w->setAudioWait.input == "Built-in Microphone", "Input en attente");
    fake.clear();
    ft::press (*w, "screen_8");
    ft::check (w->setAsk && w->maschineMode == MainWindow::ModeSettings, "8 BACK : la question, rien n'est ferme");
    ft::screens (*w).save ("a5a_ask.png");
    ft::press (*w, "screen_8");                      // NO
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeMixer && audioSets (fake) == 0 && ! w->setAudioWait.on,
               "NO : ferme, retour au MIXER, rien d'envoye");
    ft::press (*w, "settings");
    w->soundKnob (2, 50);
    ft::press (*w, "settings");                      // 2e appui : meme question
    ft::check (w->setAsk, "2e appui sur SETTINGS : la question aussi");
    ft::press (*w, "screen_7");                      // YES
    ft::wait (50);
    const auto yes = fake.only ("/fuzzy/proto/audio/set");
    ft::check (yes.size() == 1 && yes[0].args.value (1).toString() == "Built-in Microphone" && w->maschineMode == MainWindow::ModeMixer,
               "YES : applique puis ferme");
    QSettings().setValue ("input", QString());

    ft::section ("4. HARDWARE (bouton 3) : tout de suite");
    w->setMaschineMode (MainWindow::ModeNone);
    ft::press (*w, "settings");
    ft::press (*w, "screen_3");
    ft::check (w->setPage == MainWindow::SetHardware, "onglet HARDWARE");
    ft::press (*w, "screen_2");
    ft::check (w->setPage == MainWindow::SetMidi, "bouton 2 : MIDI (A5b)");
    ft::press (*w, "screen_3");
    const auto hw = [&] { return w->maschine->hardware(); };
    w->maschine->setHardware ({ 0.5, 1, 1 });        // depart connu : Soft, 1, Normal
    w->knobAcc.fill (0);
    w->soundKnob (1, 100);                           // Pad sensitivity : Soft -> Hard
    ft::check (std::abs (hw().curve - 1.6) < 1e-6, "encodeur 1 : Hard");
    const int minVel = hw().minVelocity;
    w->soundKnob (2, 80);                            // 8 crans par pas
    ft::check (hw().minVelocity == minVel + 10, QString ("encodeur 2 : Minimum velocity + 10 (%1)").arg (hw().minVelocity));
    w->soundKnob (3, 50);
    ft::check (hw().brightness == 2, "encodeur 3 : Lights High");
    w->soundKnob (4, 50);
    ft::check (! QSettings().value ("controller/autoConnect", true).toBool(), "encodeur 4 : Connect Manual");
    w->soundKnob (4, -50);
    w->soundKnob (6, 50);
    ft::check (w->encoderSpeed (1) == 2, "encodeur 6 : Encoder speed (PARAMS) Fast");
    w->soundKnob (7, 50);
    ft::check (! MainWindow::viewFollowsMaschine(), "encodeur 7 : View follows = No");
    w->soundKnob (7, -50);
    w->soundKnob (8, 100);
    ft::check (MainWindow::notesShowOn() == 2, "encodeur 8 : Notes on = Maschine and app");
    w->settingsTurn (-1);                            // 4D : le dernier reglage touche
    ft::check (MainWindow::notesShowOn() == 1, "4D : Notes on = App");
    w->soundKnob (5, -50);
    ft::check (w->encoderSpeed (0) == 0, "encodeur 5 : Encoder speed (sound) Slow");
    ft::screens (*w).save ("a5a_hardware.png");
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModeNone, "8 BACK : ferme (rien en attente)");

    ft::section ("5. Les encodeurs ne reglent plus le son pendant les reglages ; apres, si");
    w->state.sound = 1;
    w->state.soundVolume[(size_t) S::index (0, 1)] = 60;
    ft::press (*w, "settings");
    w->soundKnob (1, 200);
    ft::check (w->state.soundVolume[(size_t) S::index (0, 1)] == 60, "Volume inchange");
    ft::press (*w, "settings");
    ft::check (w->maschineMode == MainWindow::ModeNone, "2e appui : ferme");

    w.reset();
    if (hadHw)                                       // le fichier d'origine, tel quel
    {
        QFile back (hwFile);
        if (back.open (QIODevice::WriteOnly | QIODevice::Truncate))
            back.write (hwBytes);
    }
    else
        QFile::remove (hwFile);
    return ft::finish ("a5a_test");
})
