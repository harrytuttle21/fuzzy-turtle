// 31/12 (0.9.35) : un groupe vide envoye au MIDI OUT restait allume, dans tous les morceaux ; il est gris, avec un repere
// « MIDI ». Et au demarrage, l'interieur des panneaux est redessine plusieurs fois (trait noir sur Mac, invisible ici).
#include "harness.h"
#include "elided_label.h"

namespace
{
struct PaintCounter : QObject
{
    int paints = 0;
    bool eventFilter (QObject*, QEvent* e) override
    {
        paints += e->type() == QEvent::Paint ? 1 : 0;
        return false;
    }
};

ElidedButton* nameOf (MainWindow& w, int g)
{
    for (auto* b : w.groupColDock->findChildren<QPushButton*>())
        if (b->property ("groupAbs").isValid() && b->property ("groupAbs").toInt() == g)
            return dynamic_cast<ElidedButton*> (b);
    return nullptr;
}

bool grey (MainWindow& w, int g) { return nameOf (w, g)->styleSheet().contains ("rgba(150,150,160"); }

int groupLight (MainWindow& w, int i)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    return l.buttonFrame()[1 + (size_t) (l.calibration().groupSlot + i)];
}

void toMidi (MainWindow& w, int g, int channel)      // comme Settings > MIDI
{
    w.engine->setMidiOutChannel (g, channel);
    QSettings().setValue (QString ("midi/outCh%1").arg (g), channel);
    w.refreshInstruments();
    w.refreshAll();
    ft::wait (700);                                  // le releve des 500 ms
}
}

FT_TEST_MAIN ("grp1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (1200);

    ft::section ("Le demarrage redessine l'interieur des panneaux");
    {
        PaintCounter c;
        QWidget* inside = nameOf (*w, 4);
        inside->installEventFilter (&c);
        ft::wait (3200);                             // rien ne bouge : seuls les redessins prevus
        inside->removeEventFilter (&c);
        ft::check (c.paints >= 3, QString ("redessine sans rien toucher (%1 fois)").arg (c.paints));
        ft::check (! w->dockRepaintQueued, "rien en attente");
    }

    ft::section ("H vide, envoye au MIDI OUT : gris, avec le repere");
    const int greyLight = groupLight (*w, 6);
    ft::check (w->groupEmpty (7) && grey (*w, 7) && nameOf (*w, 7)->badgeText().isEmpty(), "au depart : gris, sans repere");
    toMidi (*w, 7, 1);
    ft::check (w->groupEmpty (7) && grey (*w, 7), "vide et au MIDI OUT : gris");
    ft::check (nameOf (*w, 7)->badgeText() == "MIDI", "repere MIDI dans la colonne");
    ft::check (w->groupButtons[7]->text() == "H\nMIDI" && w->groupButtons[7]->styleSheet().contains ("transparent"), "bloc Groups : gris, MIDI");
    ft::check (groupLight (*w, 7) == greyLight, "Maschine : blanc doux, comme un groupe vide");
    ft::check (w->state.hasInstrument[(size_t) session::State::index (7, 1)], "ses pads jouent toujours l'instrument externe");
    w->groupColDock->grab();
    ft::check (nameOf (*w, 7)->toolTip().contains ("channel 1"), "info-bulle : le canal");
    w->selectGroup (7);
    ft::wait (100);
    ft::check (grey (*w, 7), "choisi : gris clair, pas en couleur");
    w->grab().save ("grp1_h_choisi.png");

    ft::section ("Des sons ou des notes : en couleur, le repere reste");
    w->sequencer.setCell (7, 0, 0, { 36, 100, 1, 0 });
    ft::wait (700);
    ft::check (! w->groupEmpty (7) && ! grey (*w, 7) && nameOf (*w, 7)->badgeText() == "MIDI", "une note : en couleur, MIDI");
    w->sequencer.setCell (7, 0, 0, {});
    w->state.synth[(size_t) session::State::index (7, 1)] = 1;
    ft::check (! w->groupEmpty (7), "un son de l'appli : pas vide");
    w->state.synth[(size_t) session::State::index (7, 1)] = 0;
    w->setPadSample (7, 1, "/tmp/kick.wav");
    ft::check (! w->groupEmpty (7), "un sample : pas vide");
    w->setPadSample (7, 1, "");
    ft::wait (700);
    ft::check (w->groupEmpty (7) && grey (*w, 7), "sample retire : de nouveau gris");

    ft::section ("Un nom long se coupe avant le repere");
    w->state.groupLabel[7] = "Videos du concert de samedi";
    w->refreshMuteSolo();
    ft::wait (100);
    w->grab().save ("grp1_nom_long.png");
    ft::check (nameOf (*w, 7)->toolTip().contains ("Videos du concert") && nameOf (*w, 7)->toolTip().contains ("channel 1"), "info-bulle : le nom entier et le canal");
    ft::check (w->groupButtons[7]->text() == "H MIDI\nVideos du concert de samedi", "bloc Groups : MIDI apres la lettre");
    w->state.groupLabel[7].clear();

    ft::section ("Nouveau projet, puis nouveau lancement");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    ft::wait (700);
    ft::check (w->groupEmpty (7) && grey (*w, 7) && nameOf (*w, 7)->badgeText() == "MIDI", "autre morceau : gris, MIDI");
    w.reset();
    w = ft::makeWindow (false);
    ft::wait (700);
    ft::check (w->groupEmpty (7) && grey (*w, 7) && nameOf (*w, 7)->badgeText() == "MIDI", "au lancement suivant : gris, MIDI");
    toMidi (*w, 7, 0);
    ft::check (nameOf (*w, 7)->badgeText().isEmpty() && w->groupButtons[7]->text() == "H", "MIDI OUT coupe : plus de repere");
    w->engine->process.kill();
})
