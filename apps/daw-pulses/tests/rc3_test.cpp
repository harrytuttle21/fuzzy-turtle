// RC3 : MIDI : « + App sounds », « Drum notes », plusieurs entrees, pas de retour a l'appareil qui joue
#include "harness.h"
#include <QMenu>

namespace
{
// Notes envoyees en MIDI, en texte : « canal:note »
QStringList midiSent (ft::FakeEngine& fake, const char* address = "/fuzzy/proto/midi/note")
{
    ft::wait (60);
    QStringList out;
    for (auto& m : fake.only (address))
        out << QString ("%1:%2").arg ((int) m.arg (0)).arg ((int) m.arg (1));
    return out;
}
QList<QRect> places (QWidget* page)
{
    QList<QRect> l;
    for (auto* b : page->findChildren<QWidget*>())
        if (qobject_cast<QComboBox*> (b) || qobject_cast<QCheckBox*> (b) || qobject_cast<QLabel*> (b))
            l << b->geometry();
    return l;
}
void pad (MainWindow& w, int p) { w.playPad (p, 100, true); w.playPad (p, 100, false); }

void run()
{
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->state.samples[4] = "/x/kick.wav";                 // son 5 : un sample ; son 9 : vide
    w->state.samples[8].clear();
    w->state.group = 0;
    ft::wait (300);

    ft::section ("1. + App sounds");
    QSettings().setValue ("midi/outCh0", 3);             // 31/12 : par le reglage, comme Settings > MIDI
    w->applyGroupMidi();
    w->refreshInstruments();
    const bool empty9 = w->state.effSynth (0, 9) == 0;
    fake.clear();
    pad (*w, 5);
    ft::check (midiSent (fake).size() == 1 && fake.hits().empty(), "decoche : MIDI seulement (comme avant)");
    w->engine->setMidiPlusApp (0, true);
    fake.clear();
    pad (*w, 5);
    ft::check (midiSent (fake).size() == 1 && fake.hits (5).size() == 1, "coche : MIDI et son interne");
    ft::check (midiSent (fake, "/fuzzy/proto/midi/off").size() == 1 && fake.count ("/fuzzy/proto/off") == 1, "fin de note aux deux");
    fake.clear();
    pad (*w, 9);
    ft::check (midiSent (fake).size() == 1 && (int) fake.hits (9).size() == (empty9 ? 0 : 1), "son vide : MIDI seulement");
    w->state.group = 1;
    w->state.samples[16 + 4] = "/x/kick.wav";
    w->refreshInstruments();
    fake.clear();
    pad (*w, 5);
    ft::check (midiSent (fake).isEmpty() && fake.hits (5).size() == 1, "autre groupe : pas touche");
    w->state.group = 0;

    ft::section ("2. Drum notes");
    w->engine->setMidiPlusApp (0, false);
    w->engine->setMidiDrums (0, true);
    fake.clear();
    for (int p = 1; p <= 16; ++p)
        pad (*w, p);
    const QStringList notes = midiSent (fake), offs = midiSent (fake, "/fuzzy/proto/midi/off");
    ft::check (notes.mid (0, 4) == QStringList { "3:36", "3:38", "3:42", "3:46" }, "pads 1-4 : Kick, Snare, Closed HH, Open HH");
    ft::check (notes.size() == 16 && QSet<QString> (notes.begin(), notes.end()).size() == 16, "16 pads : 16 notes differentes");
    ft::check (offs.size() >= 12 && offs == notes.mid (16 - offs.size()), "les fins de note portent les memes notes");
    w->engine->setMidiDrums (0, false);

    ft::section ("3. Pas de retour a l'appareil qui joue");
    w->engine->midi.output = "MC-101";
    w->midiChannel = 0;
    w->midiPadsMode = false;
    fake.clear();
    w->onMidiNote (1, 60, 100, "MC-101");
    w->onMidiNote (1, 60, 0, "MC-101");
    ft::check (midiSent (fake).size() == 1, "No echo decoche (depart) : renvoyee, comme avant");
    QSettings().setValue ("midi/noEcho", true);
    for (const bool padsMode : { true, false })
    {
        w->midiPadsMode = padsMode;
        w->state.sound = 5;
        const int n = padsMode ? w->midiPadBase + 4 : 60;
        const QString mode = padsMode ? "pads : " : "clavier : ";
        fake.clear();
        w->onMidiNote (1, n, 100, "MC-101");
        w->onMidiNote (1, n, 0, "MC-101");
        ft::check (midiSent (fake).isEmpty() && midiSent (fake, "/fuzzy/proto/midi/off").isEmpty() && fake.hits().empty(),
                   qPrintable (mode + "jouee sur la MC-101 : rien ne lui revient"));
        w->engine->setMidiPlusApp (0, true);
        fake.clear();
        w->onMidiNote (1, n, 100, "MC-101");
        w->onMidiNote (1, n, 0, "MC-101");
        ft::check (midiSent (fake).isEmpty() && fake.hits (5).size() == 1, qPrintable (mode + "+ App sounds : le son interne joue"));
        w->engine->setMidiPlusApp (0, false);
        fake.clear();
        w->onMidiNote (1, n, 100, "Komplete Kontrol M32");
        w->onMidiNote (1, n, 0, "Komplete Kontrol M32");
        ft::check (midiSent (fake).size() == 1 && midiSent (fake, "/fuzzy/proto/midi/off").size() == 1, qPrintable (mode + "jouee sur un autre clavier : envoyee"));
    }

    ft::section ("4. Settings > MIDI");
    QSettings().setValue ("midi/in", "M32");             // reglage d'avant la RC3 : un seul nom
    w->engine->midi.inputs = QStringList { "M32", "MC-101", "Fuzzy (virtual)" };
    w->engine->midi.outputs = QStringList { "MC-101", "Fuzzy (virtual)" };
    QWidget* page = w->prefMidi();
    page->resize (1010, 520);
    page->show();
    ft::wait (80);
    auto* list = page->findChild<QComboBox*> ("midiInputs")->findChild<QMenu*>();
    ft::check (list && list->actions().size() == 3 && list->actions()[0]->isChecked() && ! list->actions()[1]->isChecked(),
               "l'entree deja choisie reste cochee");
    fake.clear();
    list->actions()[1]->trigger();
    ft::wait (60);
    const auto sets = fake.only ("/fuzzy/proto/midi/set");
    ft::check (sets.size() == 1 && sets[0].args[0].toString() == "M32\nMC-101", "2e case : les deux noms partent au moteur");
    ft::check (QSettings().value ("midi/in").toString() == "M32\nMC-101", "enregistre");
    const auto before = places (page);
    w->engine->midi.inputs = QStringList { "M32", "Fuzzy (virtual)" };
    emit w->engine->midiStateChanged();
    ft::wait (60);
    ft::check (list->actions().size() == 3 && list->actions()[2]->text() == "MC-101 (not connected)" && list->actions()[2]->isChecked(),
               "MC-101 eteinte : sa case reste, « not connected »");
    ft::check (places (page) == before, "rien ne se deplace");
    auto* plus0 = page->findChild<QCheckBox*> ("midiPlusApp0");
    auto* plus1 = page->findChild<QCheckBox*> ("midiPlusApp1");
    auto* drums0 = page->findChild<QCheckBox*> ("midiDrums0");
    ft::check (plus0 && plus0->isEnabled() && plus1 && ! plus1->isEnabled(), "cases actives seulement pour un groupe envoye en MIDI");
    plus0->setChecked (true);
    drums0->setChecked (true);
    ft::check (w->engine->midiPlusAppOn (0) && w->engine->midiDrumsOn (0), "cases -> moteur");
    ft::check (page->minimumSizeHint().width() <= 1010 && page->minimumSizeHint().height() <= 520,
               qPrintable (QString ("la page tient dans la fenetre (%1 x %2)").arg (page->minimumSizeHint().width()).arg (page->minimumSizeHint().height())));
    for (auto* l : page->findChildren<QLabel*>())
        if (l->text() == "H2")
        {
            QWidget* menu = nullptr;                 // le menu juste a droite de la lettre
            for (auto* b : page->findChildren<QComboBox*>())
                if (std::abs (b->mapTo (page, b->rect().center()).y() - l->mapTo (page, l->rect().center()).y()) < 6
                    && b->mapTo (page, QPoint()).x() > l->mapTo (page, QPoint()).x())
                    menu = b;
            ft::check (menu && menu->mapTo (page, QPoint()).x() - l->mapTo (page, QPoint (l->width(), 0)).x() <= 12, "la lettre colle a son menu");
        }
    page->grab().save ("rc3_midi.png");
    delete page;
    w->engine->setMidiPlusApp (0, false);
    w->engine->setMidiDrums (0, false);
    w->loadMidi();
    ft::check (w->engine->midiPlusAppOn (0) && w->engine->midiDrumsOn (0) && ! w->engine->midiPlusAppOn (1), "relus au lancement");

    ft::section ("5. Appareil allume apres l'appli");
    w->engine->midi.input = "M32";
    w->midiSetupSent = true;
    w->midiReopened = 0;
    fake.clear();
    emit w->engine->midiStateChanged();
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/midi/set") == 0, "absente : rien a faire");
    w->engine->midi.inputs << "MC-101";
    emit w->engine->midiStateChanged();
    emit w->engine->midiStateChanged();
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/midi/set") == 1, "elle arrive : demandee au moteur, une seule fois");
}
}

FT_TEST_MAIN ("rc3_test", { run(); })
