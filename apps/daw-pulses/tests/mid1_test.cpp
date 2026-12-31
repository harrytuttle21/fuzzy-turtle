// 31/12 (0.9.36) : (1) une case dont on clique les fleches rend le clavier ; (2) MIDI OUT d'un groupe pour un seul
// projet ; (3) plusieurs sorties MIDI a la fois.
#include "harness.h"
#include "elided_label.h"

#include <QJsonDocument>
#include <QTemporaryDir>

namespace
{
using GroupMidi = session::State::GroupMidi;

void clickAt (QWidget* b, QPoint p)
{
    QWidget* to = b->childAt (p) ? b->childAt (p) : b;
    const QPointF at = to->mapFrom (b, p), g = b->mapToGlobal (p);
    b->setFocus (Qt::MouseFocusReason);
    QMouseEvent d (QEvent::MouseButtonPress, at, g, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (to, &d);
    QMouseEvent u (QEvent::MouseButtonRelease, at, g, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (to, &u);
    ft::wait (60);
}

bool playsKey (MainWindow& w)
{
    QWidget* to = QApplication::focusWidget() ? QApplication::focusWidget() : &w;
    QKeyEvent d (QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, "d");
    QApplication::sendEvent (to, &d);
    const bool on = ! w.keyNotes.isEmpty();
    QKeyEvent u (QEvent::KeyRelease, Qt::Key_D, Qt::NoModifier, "d");
    QApplication::sendEvent (to, &u);
    return on;
}

QString badge (MainWindow& w, int g)
{
    for (auto* b : w.groupColDock->findChildren<QPushButton*>())
        if (b->property ("groupAbs").isValid() && b->property ("groupAbs").toInt() == g)
            return dynamic_cast<ElidedButton*> (b)->badgeText();
    return {};
}

QJsonObject midiIn (const QString& file, const QString& group)
{
    QFile f (file);
    (void) f.open (QIODevice::ReadOnly);
    return QJsonDocument::fromJson (f.readAll()).object()["groups"].toObject()[group].toObject()["midi_out"].toObject();
}
}

FT_TEST_MAIN ("mid1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const auto saveAs = [&tmp] (MainWindow& win, const QString& name)
    {
        win.project.name = name;
        win.project.file.clear();
        win.project.fromApp (win.sequencer, win.state, win.bpmBox->value());
        QString error;
        ft::check (win.project.save (tmp.path(), error), "projet " + name + " enregistre " + error);
        return tmp.path() + "/" + name + ".fuzzy/project.json";
    };
    auto w = ft::makeWindow();
    w->activateWindow();
    ft::giveInstruments (*w, 0);
    ft::wait (400);

    ft::section ("1. Un clic sur les fleches d'une case : le clavier joue encore");
    ft::check (playsKey (*w), "au depart : D joue une note");
    for (QSpinBox* b : { w->octaveSpin, w->velocitySpin, w->padsSpin, w->bpmBox, w->lengthBox })
    {
        const int before = b->value();
        clickAt (b, QPoint (b->width() - 6, 5));
        ft::check (b->value() != before && ! b->hasFocus() && playsKey (*w), QString ("fleche (%1) : valeur changee, D joue").arg (b->text()));
    }
    clickAt (w->bpmBox, QPoint (12, w->bpmBox->height() / 2));
    ft::check (w->bpmBox->hasFocus() && ! playsKey (*w), "clic dans le chiffre : la case attend une valeur");
    w->bpmBox->clearFocus();

    ft::section ("2. MIDI OUT d'un groupe : reglage general, ou ce projet seulement");
    QSettings().setValue ("midi/outCh7", 1);         // H : la video, dans tous les morceaux
    w->loadMidi();
    w->refreshAll();
    ft::check (w->engine->midiOutChannel (7) == 1 && w->engine->midiOutChannel (0) == 0, "general : H canal 1, A sons de l'appli");
    fake.clear();
    w->setGroupMidi ({ 0 }, { 2, false, true });
    ft::wait (700);
    ft::check (w->engine->midiOutChannel (0) == 2 && w->engine->midiDrumsOn (0) && ! w->engine->midiPlusAppOn (0), "A : canal 2 dans ce projet, Drums");
    ft::check (badge (*w, 0) == "MIDI" && badge (*w, 7) == "MIDI" && badge (*w, 1).isEmpty(), "reperes MIDI : A et H");
    ft::check (QSettings().value ("midi/outCh0", 0).toInt() == 0, "le reglage general de A n'a pas change");
    ft::check (w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "le projet est modifie");
    const QString one = saveAs (*w, "ONE");
    ft::check (midiIn (one, "A")["channel"].toInt() == 2 && midiIn (one, "H").isEmpty(), "dans le projet : A seulement");

    w->project.markSaved();
    w->newProject();
    ft::wait (200);
    ft::check (w->engine->midiOutChannel (0) == 0 && w->engine->midiOutChannel (7) == 1, "nouveau projet : A sons de l'appli, H toujours canal 1");
    w->setGroupMidi ({ 7 }, { 0, false, false });
    const QString two = saveAs (*w, "TWO");
    ft::check (w->engine->midiOutChannel (7) == 0 && midiIn (two, "H")["channel"].toInt (-1) == 0, "H : sons de l'appli dans celui-la");

    ft::check (w->openProjectFile (one, true) && w->engine->midiOutChannel (0) == 2 && w->engine->midiDrumsOn (0) && w->engine->midiOutChannel (7) == 1, "on rouvre ONE : A canal 2, H canal 1");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    fake.clear();
    ft::check (w->openProjectFile (two, true) && w->engine->midiOutChannel (0) == 0 && w->engine->midiOutChannel (7) == 0, "puis TWO : A et H internes");
    ft::wait (150);
    {
        QList<int> quiet;
        for (const auto& m : fake.only ("/fuzzy/proto/midi/quiet"))
            quiet << m.args.value (0).toInt();
        ft::check (quiet.contains (2) && quiet.contains (1), "les canaux 2 et 1 se taisent : aucune note ne reste tenue");
    }
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "ouvrir ne modifie pas le projet");

    ft::section ("Copier, deplacer, effacer un groupe ; menu ; revenir au general");
    w->setGroupMidi ({ 0 }, { 5, true, false });
    w->transferGroup (0, 1, MainWindow::Transfer::Swap);
    ft::check (w->engine->midiOutChannel (1) == 5 && w->engine->midiPlusAppOn (1) && w->engine->midiOutChannel (0) == 0, "echange A et B : le choix suit");
    w->transferGroup (1, 2, MainWindow::Transfer::Copy);
    ft::check (w->engine->midiOutChannel (1) == 5 && w->engine->midiOutChannel (2) == 5, "copie B vers C : les deux");
    w->deleteGroups ({ 1 }, false);
    ft::check (w->engine->midiOutChannel (1) == 0 && w->state.groupMidi[1] == GroupMidi {}, "B efface : reglage general");
    {
        QMenu menu;
        w->fillMidiMenu (&menu, { 2 });
        const auto find = [&menu] (const QString& start) { for (auto* a : menu.actions()) if (a->text().startsWith (start)) return a; return (QAction*) nullptr; };
        ft::check (find ("MIDI ch 5")->isChecked() && find ("+ App")->isChecked() && ! find ("Drums")->isChecked() && ! find ("Same as general")->isChecked(), "menu de C : canal 5, + App");
        find ("Drums")->trigger();
        ft::check (w->state.groupMidi[2] == GroupMidi { 5, true, true }, "Drums coche, le reste ne change pas");
        QMenu again;
        w->fillMidiMenu (&again, { 2, 3 });
        for (auto* a : again.actions())
            if (a->text().startsWith ("Same as general"))
                a->trigger();
        ft::check (w->engine->midiOutChannel (2) == 0 && w->state.groupMidi[2] == GroupMidi {} && w->state.groupMidi[3] == GroupMidi {}, "Same as general : deux groupes d'un coup");
    }

    ft::section ("Settings > MIDI : le general, et ce que le projet change");
    w->setGroupMidi ({ 0 }, { 2, false, false });
    {
        std::unique_ptr<QWidget> page (w->prefMidi());
        auto* a = page->findChild<QComboBox*> ("midiOutCh0");
        ft::check (a && a->currentIndex() == 0, "la liste de A montre le general (App sounds)");
        auto* own = page->findChild<QLabel*> ("midiOwn");
        ft::check (own && own->text().contains ("A: MIDI ch 2"), "« This project has its own choice for A: MIDI ch 2 »");
        a->setCurrentIndex (4);
        emit a->activated (4);
        ft::check (QSettings().value ("midi/outCh0").toInt() == 4 && w->engine->midiOutChannel (0) == 2, "changer le general : ce projet garde son choix");
        page->resize (900, 700);
        page->grab().save ("mid1_settings.png");
    }
    w->setGroupMidi ({ 0 }, {});
    ft::check (w->engine->midiOutChannel (0) == 4, "sans choix a lui : le general, canal 4");

    ft::section ("Maschine : SETTINGS > MIDI, page 2, 7 PROJECT");
    w->selectGroup (1);
    w->settingsPressed();
    w->onMaschineButton ("screen_2", true);
    w->onMaschineButton ("nav_next", true);
    ft::check (w->setMidiPage == 1 && w->setMidiGroup == 1, "page des groupes, sur B (le groupe choisi)");
    w->onMaschineButton ("screen_7", true);
    ft::check (w->state.groupMidi[1].channel == 0, "7 PROJECT : B a son choix dans ce projet");
    w->settingsStep (1, 3);
    ft::check (w->state.groupMidi[1].channel == 3 && QSettings().value ("midi/outCh1", 0).toInt() == 0, "encodeur 2 : canal 3, ce projet seulement");
    ft::check (w->settingsValue (1).contains ("ch 3*"), "a l'ecran : ch 3*");
    {
        fuzzy::control::Canvas left, right;
        w->mainScreenPainter (left, right);
    }
    w->selectGroup (2);
    ft::check (w->setMidiGroup == 2, "bouton de groupe C : la page suit");
    w->settingsStep (2, 6);
    ft::check (QSettings().value ("midi/outCh2").toInt() == 6 && w->state.groupMidi[2].channel < 0, "sans PROJECT : le general, comme avant");
    w->selectGroup (1);
    w->onMaschineButton ("screen_7", true);
    ft::check (w->state.groupMidi[1] == GroupMidi {} && w->engine->midiOutChannel (1) == 0, "7 encore : B comme les autres");

    ft::section ("3. Plusieurs sorties a la fois");
    w->onMaschineButton ("nav_prev", true);
    w->engine->midi.inputs = QStringList { "MiniFuse", "Fuzzy (virtual)" };
    w->engine->midi.outputs = QStringList { "MiniFuse", "Fuzzy (virtual)" };
    QSettings().setValue ("midi/out", "MiniFuse");   // reglage d'avant : un seul nom
    ft::check (w->settingsValue (1) == "1 on", "ancien reglage : une sortie");
    w->settingsStep (1, 1);
    w->onMaschineButton ("nav_click", true);
    ft::check (QSettings().value ("midi/out").toString() == "MiniFuse\nFuzzy (virtual)" && w->settingsValue (1) == "2 on", "clic du 4D : la 2e s'ajoute");
    ft::wait (100);
    {
        const auto sets = fake.only ("/fuzzy/proto/midi/set");
        ft::check (! sets.empty() && sets.back().args.value (1).toString() == "MiniFuse\nFuzzy (virtual)", "le moteur recoit les deux noms");
        std::unique_ptr<QWidget> page (w->prefMidi());
        auto* outs = page->findChild<QComboBox*> ("midiOutputs");
        int on = 0;
        for (auto* a : outs->findChildren<QAction*>())
            on += a->isCheckable() && a->isChecked() ? 1 : 0;
        ft::check (on == 2, "Settings > MIDI : deux cases cochees");
    }
    w->settingsPressed();
    QSettings().setValue ("midi/noEcho", true);
    w->setGroupMidi ({ 0 }, { 2, false, false });
    w->selectGroup (0);
    w->midiPadsMode = true;
    w->midiDrumKeys = false;
    w->engine->midi.output = "MiniFuse\nFuzzy (virtual)";
    fake.clear();
    w->onMidiNote (1, w->midiPadBase, 100, "MiniFuse");
    w->onMidiNote (1, w->midiPadBase, 0, "MiniFuse");
    ft::wait (150);
    {
        const auto notes = fake.only ("/fuzzy/proto/midi/note");
        ft::check (notes.size() == 1 && notes[0].args.value (0).toInt() == 2 && notes[0].args.value (4).toString() == "MiniFuse", "sans echo : la note part vers l'autre sortie, pas vers la MiniFuse");
    }
    w->engine->midi.output = "MiniFuse";
    fake.clear();
    w->onMidiNote (1, w->midiPadBase, 100, "MiniFuse");
    w->onMidiNote (1, w->midiPadBase, 0, "MiniFuse");
    ft::wait (150);
    ft::check (fake.only ("/fuzzy/proto/midi/note").empty(), "une seule sortie : rien, comme avant");
    w->engine->process.kill();
})
