// Fuzzy John DAW Pulses — fenetre principale : MIDI OUT de chaque groupe (31/12/2026). Le reglage general
// (Settings > MIDI : midi/outChN, plusAppN, drumsN) vaut pour tous les projets ; un groupe peut avoir son propre choix
// dans un projet (State::groupMidi) : en concert, le groupe A joue un synthe externe dans un morceau et ses propres sons
// dans le suivant. Le moteur (EngineLink) ne connait que le resultat. Licence : GPLv3.
#include "main_window_local.h"

using GroupMidi = session::State::GroupMidi;

GroupMidi MainWindow::generalMidi (int g)
{
    const QSettings s;
    return { std::clamp (s.value (QString ("midi/outCh%1").arg (g), 0).toInt(), 0, 16),
             s.value (QString ("midi/plusApp%1").arg (g), false).toBool(), s.value (QString ("midi/drums%1").arg (g), false).toBool() };
}

GroupMidi MainWindow::shownMidi (int g) const
{
    const GroupMidi& own = state.groupMidi[(size_t) g];
    return own.channel >= 0 ? own : generalMidi (g);
}

void MainWindow::applyGroupMidi()
{
    for (int g = 0; g < kGroups; ++g)
    {
        const GroupMidi m = shownMidi (g);
        if (const int before = engine->midiOutChannel (g); before > 0 && before != m.channel)
            engine->midiQuiet (before);              // aucune note ne reste tenue sur l'ancien instrument
        engine->setMidiOutChannel (g, m.channel);
        engine->setMidiPlusApp (g, m.plusApp);
        engine->setMidiDrums (g, m.drums);
    }
    refreshInstruments();                            // V6s1b : un groupe au MIDI OUT joue meme ses sons vides
}

void MainWindow::changeMidi (int g, const GroupMidi& m)
{
    if (state.groupMidi[(size_t) g].channel >= 0)
        state.groupMidi[(size_t) g] = m;
    else
    {
        QSettings s;
        s.setValue (QString ("midi/outCh%1").arg (g), m.channel);
        s.setValue (QString ("midi/plusApp%1").arg (g), m.plusApp);
        s.setValue (QString ("midi/drums%1").arg (g), m.drums);
    }
    applyGroupMidi();
    refreshAll();
}

void MainWindow::setGroupMidi (const QList<int>& groups, const GroupMidi& m)
{
    QStringList names;
    for (int g : groups)
        if (g >= 0 && g < kGroups)
        {
            state.groupMidi[(size_t) g] = m;
            names << groupName (g);
        }
    applyGroupMidi();
    refreshAll();
    refreshMuteSolo();                               // le repere « MIDI » tout de suite
    toast (QString ("%1: %2").arg (names.join (" "), m.channel < 0 ? QString ("MIDI SAME AS GENERAL") : midiChoiceText (m).toUpper() + " (THIS PROJECT)"));
}

QString MainWindow::midiChoiceText (const GroupMidi& m)
{
    if (m.channel <= 0)
        return tr ("App sounds");
    return tr ("MIDI ch %1").arg (m.channel) + (m.plusApp ? tr (" + App") : QString()) + (m.drums ? tr (", Drums") : QString());
}

void MainWindow::fillMidiMenu (QMenu* menu, const QList<int>& groups)
{
    if (groups.isEmpty())
        return;
    const GroupMidi own = state.groupMidi[(size_t) groups.first()], general = generalMidi (groups.first());
    menu->setObjectName ("groupMidiMenu");
    const auto add = [&] (const QString& text, bool on, const GroupMidi& to)
    {
        auto* a = menu->addAction (text, this, [this, groups, to] { setGroupMidi (groups, to); });
        a->setCheckable (true);
        a->setChecked (on);
        return a;
    };
    auto* title = menu->addAction (tr ("In this project only:"));
    title->setEnabled (false);
    add (groups.size() > 1 ? tr ("Same as general (Settings > MIDI)") : tr ("Same as general (%1)").arg (midiChoiceText (general)), own.channel < 0, {});
    add (tr ("App sounds"), own.channel == 0, { 0, false, false });
    for (int c = 1; c <= 16; ++c)
        add (tr ("MIDI ch %1").arg (c), own.channel == c, { c, own.channel > 0 && own.plusApp, own.channel > 0 && own.drums });
    menu->addSeparator();
    auto* plus = add (tr ("+ App: the app sounds play too"), own.channel > 0 && own.plusApp, { own.channel, ! own.plusApp, own.drums });
    auto* drums = add (tr ("Drums: each pad sends its own drum note"), own.channel > 0 && own.drums, { own.channel, own.plusApp, ! own.drums });
    for (auto* a : { plus, drums })
        a->setEnabled (own.channel > 0);
}
