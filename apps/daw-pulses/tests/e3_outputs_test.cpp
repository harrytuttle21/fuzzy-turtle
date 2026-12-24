// E3 (24/12) : sorties separees, cote appli : ligne OUT du Mixer (groupes et sons), menu, piste du Multi, metronome (Settings >
// Audio) ; ce qui part au moteur ; projet (3a) ; carte sans 3-4 ; son copie, groupes echanges, nouveau projet.
#include "harness.h"
#define private public
#define protected public
#include "mixer_view.h"
#include "settings_dialog.h"
#undef private
#undef protected

namespace
{
void click (QWidget* on, QPointF p)
{
    QMouseEvent e (QEvent::MouseButtonPress, p, on->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (on, &e);
}
}

FT_TEST_MAIN ("e3_outputs_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    ft::wait (80);
    const auto outs = [&] { ft::wait (50); QStringList s; for (const auto& m : fake.only ("/fuzzy/proto/out")) s << QString ("%1 %2 %3").arg (m.args.value (0).toInt()).arg (m.args.value (1).toInt()).arg (m.args.value (2).toInt()); return s; };
    auto& channels = w->engine->audio.channels;
    channels = QStringList ({ "Out 1", "Out 2", "Out 3", "Out 4" });

    ft::section ("1. Au depart : rien ne change");
    w->syncSamples (true);
    ft::check (outs().isEmpty(), "aucun message : un moteur neuf joue tout sur le Main");
    ft::check (w->mixer->outText (0) == std::pair (QString ("OUT 1-2"), 0) && w->soundMixer->outText (3) == std::pair (QString ("OUT GRP"), 0), "Mixer : OUT 1-2 ; Sounds : OUT GRP");

    ft::section ("2. Un groupe, un son, une piste, le metronome");
    w->setOutput (1, 0, 1);
    ft::check (outs() == QStringList ("1 0 1") && w->mixer->outText (0) == std::pair (QString ("OUT 3-4"), 1), "groupe A sur 3-4 : " + w->statusBar()->currentMessage());
    fake.clear();
    w->setOutput (0, 4, 0);
    w->setOutput (0, 5, 1);
    ft::check (outs() == QStringList ({ "0 4 0", "0 5 1" }) && w->soundMixer->outText (4).first == "OUT 1-2" && w->soundMixer->outText (5) == std::pair (QString ("OUT 3-4"), 1), "sons A-05 et A-06");
    session::MultiTrack track;
    track.name = "Bass";
    w->state.multi.push_back (track);
    fake.clear();
    w->setOutput (2, 0, 1);
    w->setOutput (3, 0, 1);
    ft::check (outs() == QStringList ({ "2 0 1", "3 0 1" }) && w->metronomeOut() == 1, "piste Bass et metronome");
    fake.clear();
    w->syncSamples();
    ft::check (outs().isEmpty(), "rien n'est renvoye deux fois");
    w->syncSamples (true);
    ft::check (outs().size() == 5, "moteur relance : les cinq reglages");

    ft::section ("3. Les menus");
    const auto texts = [&] (int kind, int index) { QMenu m; w->addOutputs (&m, kind, index); QStringList s; for (auto* a : m.actions()) if (! a->isSeparator()) s << (a->isChecked() ? "*" : "") + a->text(); return s; };
    const auto sound = texts (0, 5);
    ft::check (sound.size() == 5 && sound[0] == "Same as group A: 3-4" && sound[1] == "Main (1-2)" && sound[2] == "*3-4 only" && sound[3] == "Main + 3-4", sound.join (" / "));
    channels = QStringList ({ "Main L", "Main R", "Headphone L", "Headphone R" });
    ft::check (texts (1, 0).value (1) == "*3-4 Headphones only", "Maschine+ : son casque est nomme");
    channels = QStringList ({ "L", "R" });
    ft::check (texts (1, 0).value (1).contains ("plays on Main") && w->mixer->outText (0).second == 2, "carte a 2 sorties : " + texts (1, 0).value (1));
    channels = QStringList ({ "Out 1", "Out 2", "Out 3", "Out 4" });

    fake.clear();
    w->setOutput (0, 7, 101);
    w->setOutput (1, 1, 101);
    ft::check (outs() == QStringList ({ "0 7 101", "1 1 101" }) && w->soundMixer->outText (7) == std::pair (QString ("OUT + 3-4"), 1) && w->statusBar()->currentMessage().contains ("Main + 3-4"), "les deux a la fois : " + w->statusBar()->currentMessage());

    ft::section ("4. Clic dans le Mixer");
    for (auto* view : { w->mixer, w->soundMixer })
    {
        for (QWidget* p = view; p != nullptr; p = p->parentWidget())
            if (auto* d = qobject_cast<QDockWidget*> (p)) { d->show(); d->raise(); }
        ft::wait (150);
        QString menu;
        QTimer::singleShot (100, w.get(), [&menu] { if (auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget())) { menu = m->actions().first()->text(); m->close(); } });
        const QRectF line = view->outRect (1);
        click (view, line.center());
        ft::check (! menu.isEmpty(), "ligne OUT : le menu s'ouvre (" + menu + ")");
        bool apart = true;
        for (int k = 0; k < 4; ++k) apart &= ! view->fxRect (1, k).intersects (line);
        ft::check (apart && ! view->panRect (1).intersects (line) && ! view->fxLineRect (1).intersects (view->soundsMode ? line : QRectF()) && line.bottom() < view->height(), "a sa place : ni sur le pan, ni sur les effets");
        view->grab().save (view->soundsMode ? "e3_sounds.png" : "e3_mixer.png");
    }

    ft::section ("5. Le projet");
    Project p;
    QTemporaryDir dir;
    p.name = "OUTS";
    p.fromApp (w->sequencer, w->state, 120);
    QString error;
    ft::check (p.save (dir.path(), error), "enregistre");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    ft::check (w->state.groupOut[0] == 0 && w->state.soundOut[4] == -1 && w->state.soundOut[5] == -1 && w->metronomeOut() == 1, "nouveau projet : tout sur le Main ; le metronome garde son reglage (3a)");
    ft::wait (60);
    fake.clear();
    ft::check (w->openProjectFile (p.file, true), "rouvert");
    ft::check (w->state.groupOut[0] == 1 && w->state.soundOut[4] == 0 && w->state.soundOut[5] == 1 && w->state.soundOut[6] == -1 && w->state.soundOut[7] == 101 && w->state.groupOut[1] == 101 && w->state.multi.value (0).out == 1, "sorties retrouvees");
    const auto again = outs();
    ft::check (again.contains ("1 0 1") && again.contains ("0 4 0") && again.contains ("0 5 1") && again.contains ("2 0 1"), "et envoyees au moteur : " + again.join (" ; "));

    ft::section ("6. Copier un son, echanger deux groupes, vider");
    w->putSound (1, 1, w->takeSound (0, 6));
    ft::check (w->state.soundOut[16] == 1, "son copie : sa sortie le suit");
    w->emptySound (1, 1);
    ft::check (w->state.soundOut[16] == -1, "son vide : comme son groupe");

    ft::section ("7. Settings > Audio");
    SettingsDialog dialog (*w->engine);
    dialog.outputName = [&] (int pair) { return w->outputName (pair); };
    int chosen = -1;
    dialog.clickOutChosen = [&] (int pair) { chosen = pair; };
    dialog.refresh();
    auto* box = dialog.findChild<QComboBox*> ("clickOut");
    ft::check (box->count() == 3 && box->itemText (2) == "Main + 3-4" && box->currentText() == "3-4" && box->itemText (0) == "Main (1-2)", "Metronome output : " + box->currentText());
    box->setCurrentIndex (0);
    emit box->activated (0);
    ft::check (chosen == 0 && w->metronomeOut() == 0, "change tout de suite");
})
