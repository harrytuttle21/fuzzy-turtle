// A1 (20/12) : vitesse des encodeurs (son ~2 tours, Pitch 40 crans par demi-ton, Edit un demi-tour, reglage
// Encoder speed dans Settings > Hardware, MIXER inchange), Follow Off (vue Pattern, pages STEP de la Maschine),
// RESTART au debut de la zone de boucle de la Song, voyant SETTINGS et bouton SETTINGS = Settings > Hardware,
// mesure des crans par tour (FUZZY_KNOB_COUNT).
#include "harness.h"
#include "pattern_view.h"

#include <QComboBox>
#include <QWheelEvent>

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
}

FT_TEST_MAIN ("a1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    const size_t i1 = (size_t) S::index (0, 1);
    w->multiDock->close();                           // pas Multi Audio (ses encodeurs reglent ses pistes)
    ft::wait (30);
    w->state.sound = 1;

    ft::section ("1. Encodeurs du son, Normal (A1b) : 25 crans par unite (~4 tours de 800 crans), Shift 4 fois plus fin, Pitch 67 par demi-ton");
    ft::check (w->encoderSpeed (0) == 1 && w->encoderSpeed (1) == 1, "Normal par defaut");
    w->state.soundVolume[i1] = 0;
    w->soundKnob (1, 24);
    ft::check (w->state.soundVolume[i1] == 0, "24 crans : rien (Drums 1b : +1 des 8)");
    w->soundKnob (1, 1);
    ft::check (w->state.soundVolume[i1] == 1, "25 crans : +1");
    for (int k = 0; k < 100; ++k)
        w->soundKnob (1, 8);
    ft::check (w->state.soundVolume[i1] == 33, QString ("un tour (800 crans) : +32, un quart de la plage (%1)").arg (w->state.soundVolume[i1].load()));
    w->knobAcc.fill (0);                             // le reste du tour precedent (8 crans) est garde : on repart de zero
    ft::shift (*w, true);
    w->soundKnob (1, 99);
    ft::check (w->state.soundVolume[i1] == 33, "Shift : 99 crans, rien");
    w->soundKnob (1, 1);
    ft::shift (*w, false);
    ft::check (w->state.soundVolume[i1] == 34, "Shift : 100 crans pour 1");
    w->state.soundPitch[i1] = 64;
    w->soundKnob (3, 66);
    ft::check (w->state.soundPitch[i1] == 64, "Pitch : 66 crans, rien");
    w->soundKnob (3, 1);
    ft::check (w->state.soundPitch[i1] == 65, "Pitch : 67 crans = 1 demi-ton");
    ft::press (*w, "plug_in");
    w->state.soundCutoff[i1] = 64;
    w->soundKnob (4, 250);
    ft::check (w->state.soundCutoff[i1] == 74, "PLUG-IN, Cutoff : 250 crans = +10");
    ft::press (*w, "plug_in");

    ft::section ("2. MIXER : vitesse de la Drums 1b (8 crans par unite)");
    ft::press (*w, "mixer");
    std::atomic<int>* fader = w->mixerValue (0);
    if (fader)
        *fader = 64;
    w->soundKnob (1, -16);
    ft::check (fader && fader->load() == 62, QString ("MIXER : 16 crans = -2 (%1)").arg (fader ? fader->load() : -1));
    ft::press (*w, "mixer");

    ft::section ("3. Encoder speed (A1b) : Slow 38 crans par unite, Fast 16 ; Edit : 1 tour (Slow 2 tours, Fast 1/2)");
    w->setEncoderSpeed (0, 0);
    w->state.soundVolume[i1] = 10;
    w->soundKnob (1, 37);
    ft::check (w->state.soundVolume[i1] == 10, "Slow : 37 crans, rien");
    w->soundKnob (1, 1);
    ft::check (w->state.soundVolume[i1] == 11 && QSettings().value ("maschine/soundEncoderSpeed").toInt() == 0, "Slow : 38 crans pour 1, retenu");
    w->setEncoderSpeed (0, 2);
    w->soundKnob (1, 16);
    ft::check (w->state.soundVolume[i1] == 12, "Fast : 16 crans pour 1 (= Normal de l'A1)");
    w->setEncoderSpeed (0, 1);
    ft::check (std::abs (w->paramsStep() * 800.0f - 1.0f) < 1e-4f, "Edit Normal : 800 crans (un tour) = toute la plage");
    ft::shift (*w, true);
    ft::check (std::abs (w->paramsStep() * 4000.0f - 1.0f) < 1e-4f, "Edit + Shift : 5 fois plus fin");
    ft::shift (*w, false);
    w->setEncoderSpeed (1, 0);
    ft::check (std::abs (w->paramsStep() * 1600.0f - 1.0f) < 1e-4f, "Edit Slow : 1600 crans (2 tours)");
    w->setEncoderSpeed (1, 2);
    ft::check (std::abs (w->paramsStep() * 400.0f - 1.0f) < 1e-4f, "Edit Fast : 400 crans (un demi-tour)");
    w->setEncoderSpeed (1, 1);

    ft::section ("4. Voyant SETTINGS ; Shift + SETTINGS ouvre Settings > Hardware (Encoder speed)");
    ft::check (lightOf (*w, "settings") > 0, QString ("SETTINGS en demi-lumiere (%1)").arg (lightOf (*w, "settings")));
    bool hardwareShown = false, changed = false;
    QTimer::singleShot (400, [&]
    {
        if (QWidget* d = QApplication::activeModalWidget())
        {
            if (auto* box = d->findChild<QComboBox*> ("soundEncoderSpeed"))
            {
                hardwareShown = box->isVisible() && d->findChild<QComboBox*> ("editEncoderSpeed");
                d->grab().save ("a1_hardware.png");
                box->setCurrentIndex (2);
                emit box->activated (2);
                changed = w->encoderSpeed (0) == 2;
            }
            d->close();
        }
    });
    ft::shift (*w, true);                            // A5a : Shift + SETTINGS = la fenetre (SETTINGS seul : les pages de la Maschine)
    ft::press (*w, "settings");
    ft::shift (*w, false);
    ft::wait (600);
    ft::check (hardwareShown, "Shift + SETTINGS : la page Hardware, avec les deux reglages");
    ft::check (changed && QSettings().value ("maschine/soundEncoderSpeed").toInt() == 2, "Encoder speed choisi dans la page : applique et retenu");
    w->setEncoderSpeed (0, 1);

    ft::section ("5. Mesure des crans (FUZZY_KNOB_COUNT=1) : l'encodeur 1 compte et ne regle rien");
    w->knobCountOn = true;
    w->state.soundVolume[i1] = 50;
    w->soundKnob (1, 500);
    w->soundKnob (1, 497);
    ft::check (w->knobCount == 997 && w->state.soundVolume[i1] == 50, QString ("997 crans comptes (%1), volume inchange").arg (w->knobCount));
    ft::shift (*w, true);
    w->soundKnob (1, 1);
    ft::shift (*w, false);
    ft::check (w->knobCount == 0, "Shift + encodeur 1 : remise a zero");
    w->knobCountOn = false;

    ft::section ("6. Follow Off : la vue Pattern ne defile plus en lecture ; la molette marche");
    w->lengthBox->setValue (64);
    ft::wait (30);
    PatternView* pv = w->patternView;
    const int vis = pv->visibleRows();
    w->setViewFollow (true);
    pv->setPlaying (true);
    pv->setPlayRow (40);
    const int followPage = 40 / vis * vis;
    ft::check (vis < 64 && pv->firstRow (64) == followPage, QString ("Follow On : la page de la ligne 40 (%1 lignes visibles)").arg (vis));
    w->setViewFollow (false);
    ft::check (pv->firstRow (64) == followPage, "Follow Off en lecture : la page reste ou elle est");
    pv->setPlayRow (2);
    ft::check (pv->firstRow (64) == followPage, "la lecture avance : la page ne bouge pas");
    {
        QWheelEvent wheel (QPointF (10, 10), QPointF (10, 10), QPoint(), QPoint (0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        pv->wheelEvent (&wheel);
    }
    ft::check (pv->firstRow (64) == std::min (followPage + vis, 64 - vis), "molette en lecture : page suivante");
    w->setViewFollow (true);
    ft::check (pv->firstRow (64) == 0, "Follow On : la page de la ligne qui joue revient");
    pv->setPlaying (false);

    ft::section ("7. Follow Off : les pages STEP de la Maschine restent sur la page du curseur");
    w->setStepMode (true);
    w->patternView->setCurrentCell (3, 0);
    w->transport->play();
    w->stepPlayRow = 40;                             // l'horloge envoie ses lignes plus tard (file d'evenements)
    ft::check (w->stepPage() == 2, QString ("Follow On : la page de la ligne qui joue (%1)").arg (w->stepPage()));
    w->setViewFollow (false);
    w->stepPlayRow = 40;
    ft::check (w->stepPage() == 0, QString ("Follow Off : la page du curseur (%1)").arg (w->stepPage()));
    w->transport->stop();
    w->setViewFollow (true);
    w->setStepMode (false);
    ft::wait (50);

    ft::section ("8. RESTART / ⏮ : Song + Loop + zone de boucle : debut de la zone ; sinon le debut");
    w->sequencer.setSong ({ seq::SongEntry { 0 }, seq::SongEntry { 1 }, seq::SongEntry { 2 } });
    w->sequencer.setSongMode (true);
    w->sequencer.setSongLoop (true);
    w->sequencer.setSongLoopRange (1, 2);
    const int zoneRow = w->sequencer.entryRows (w->sequencer.song()[0]);
    w->sequencer.songSeekRow (zoneRow + 20);
    w->restartPressed();
    ft::check (w->sequencer.songCursorRow() == zoneRow, QString ("Loop + zone 2-3 : ligne %1 (%2)").arg (zoneRow).arg (w->sequencer.songCursorRow()));
    w->transport->stop();
    ft::wait (50);
    w->sequencer.setSongLoop (false);
    w->sequencer.songSeekRow (zoneRow + 20);
    w->restartPressed();
    ft::check (w->sequencer.songCursorRow() == 0, "Loop eteint : le debut de la Song");
    w->transport->stop();
    ft::wait (50);
    w->sequencer.setSongLoop (true);
    w->sequencer.setSongLoopRange (-1, -1);
    w->sequencer.songSeekRow (zoneRow + 20);
    ft::press (*w, "restart");                       // la Maschine passe par la meme fonction
    ft::check (w->sequencer.songCursorRow() == 0, "Loop sans zone : le debut de la Song");
    w->transport->stop();
    ft::wait (50);

    ft::section ("9. A1b : PLUG-IN : Volume, Pan, Pitch, Cutoff a largeur fixe (les noms ne bougent plus)");
    ft::press (*w, "plug_in");
    auto names = [&] (int vol, int pan)
    {
        w->state.soundVolume[i1] = vol;
        w->state.soundPan[i1] = pan;
        w->toastUntil = 0;
        const QImage img = ft::screens (*w);
        return std::pair { img.copy (0, 236, 64, 12), img.copy (124, 236, 40, 12) };   // « Volume », « Pan »
    };
    const auto a = names (7, 64), b = names (100, 0);
    ft::check (a.first == b.first, "Volume 7 / Volume 100 : le mot Volume au meme endroit");
    ft::check (a.second == b.second, "Pan C / Pan L64 : le mot Pan au meme endroit");
    ft::press (*w, "plug_in");

    return ft::finish ("a1_test");
})
