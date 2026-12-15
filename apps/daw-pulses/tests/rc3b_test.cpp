// RC3b : touches du clavier de l'ecran (jamais bloquees allumees) ; Inputs en menu deroulant a cases
#include "harness.h"
#include <QMenu>

namespace
{
void run()
{
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& m = *w;
    m.midiPadsMode = false;
    m.midiChannel = 0;
    m.state.group = 0;
    m.state.sound = 3;
    m.state.samples[2] = "/x/a.wav";
    m.refreshInstruments();
    const auto lit = [&] { return m.keyboardView->activeNotes(); };
    const auto on = [&] (int n) { m.onMidiNote (1, n, 100); };
    const auto off = [&] (int n) { m.onMidiNote (1, n, 0); };

    ft::section ("1. Notes MIDI");
    on (60);
    ft::check (lit() == QList<int> { 60 }, "appui : allumee");
    off (60);
    ft::check (lit().isEmpty(), "relachee : eteinte");
    on (60); on (60); off (60);
    ft::check (lit().isEmpty(), "2 debuts, 1 fin : eteinte");
    on (62);
    m.panicPressed();
    ft::check (lit().isEmpty(), "fin perdue : PANIC l'eteint");
    on (62);
    m.stopPressed();
    ft::check (lit().isEmpty(), "fin perdue : Stop l'eteint");
    on (62);
    m.releaseAllKeys();
    ft::check (lit().isEmpty(), "on change d'application : eteinte");

    ft::section ("2. Loop SP");
    m.state.playMode[2] = session::State::LoopSP;
    for (const bool midi : { true, false })
    {
        const QString who = midi ? "MIDI : " : "clavier de l'ecran : ";
        const auto press = [&] { if (midi) { on (64); off (64); } else { m.playKey (64, 100, true); m.playKey (64, 0, false); } };
        press();
        ft::check (lit() == QList<int> { 64 } && m.spKeys.size() == 1, qPrintable (who + "la boucle tourne : touche allumee"));
        press();
        ft::check (lit().isEmpty() && m.spKeys.isEmpty(), qPrintable (who + "2e appui : eteinte"));
        press();
        m.stopSpLoops();
        ft::check (lit().isEmpty(), qPrintable (who + "boucles arretees : eteinte"));
        press();
        m.panicPressed();
        ft::check (lit().isEmpty(), qPrintable (who + "PANIC : eteinte"));
    }
    m.state.playMode[2] = session::State::Gate;

    ft::section ("3. Inputs");
    m.engine->midi.inputs = QStringList { "Maschine MK3", "MiniFuse 4", "MC-101", "Fuzzy (virtual)" };
    m.engine->midi.outputs = QStringList { "MC-101" };
    QWidget* page = m.prefMidi();
    page->resize (1010, 520);
    page->show();
    ft::wait (80);
    auto* box = page->findChild<QComboBox*> ("midiInputs");
    auto* menu = box->findChild<QMenu*>();
    QComboBox* out = nullptr;
    for (auto* b : page->findChildren<QComboBox*>())
        if (b != box && b->x() == box->x() && (! out || b->y() < out->y()))
            out = b;
    ft::check (out && out->height() == box->height() && out->width() == box->width() && out->y() - box->geometry().bottom() >= 4,
               "meme taille que Output, et pas colle a lui");
    page->grab().save ("rc3b_none.png");
    box->showPopup();
    ft::wait (60);
    ft::check (menu->isVisible() && menu->width() >= box->width(), "le menu s'ouvre");
    for (int i : { 1, 2 })
    {
        const QPointF at = menu->actionGeometry (menu->actions()[i]).center();
        for (auto type : { QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
        {
            QMouseEvent e (type, at, menu->mapToGlobal (at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                           type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, {});
            QApplication::sendEvent (menu, &e);
        }
    }
    ft::check (menu->isVisible(), "il reste ouvert quand on coche");
    ft::check (QSettings().value ("midi/in").toString() == "MiniFuse 4\nMC-101", "2 clics : 2 appareils");
    menu->grab().save ("rc3b_menu.png");
    m.engine->midi.inputs << "Nouveau";
    emit m.engine->midiStateChanged();
    ft::check (menu->isVisible() && menu->actions().size() == 5 && menu->actions()[1]->isChecked(), "un appareil arrive, menu ouvert : ajoute");
    box->hidePopup();
    ft::wait (40);
    page->grab().save ("rc3b_midi.png");
    delete page;
}
}

FT_TEST_MAIN ("rc3b_test", { run(); })
