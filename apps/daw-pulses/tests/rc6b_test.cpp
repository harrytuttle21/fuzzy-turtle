// RC6b (19/12) : mode PLUG-IN de la Maschine dans l'appli, comme le pilote (choix 1a, 2b, 3a, 4a)
#include "harness.h"

namespace
{
using S = session::State;

void selectPad (MainWindow& w, int pad)              // SELECT + pad
{
    ft::button (w, "select", true);
    ft::pad (w, pad, true);
    ft::pad (w, pad, false);
    ft::button (w, "select", false);
    ft::wait (30);
}
}

FT_TEST_MAIN ("rc6b_test", {
    ft::FakeEngine fake;
    const QString list = plugins::listFile(), backup = list + ".rc6b-test";
    QFile::remove (backup);
    const bool had = QFile::rename (list, backup);
    QDir().mkpath (QFileInfo (list).absolutePath());
    {
        QFile f (list);
        f.open (QIODevice::WriteOnly);
        f.write ("<?xml version=\"1.0\"?>\n<KNOWNPLUGINS><PLUGIN name=\"Lofi Keys 2\" format=\"VST3\" manufacturer=\"Clark Audio\" "
                 "file=\"/x/Lofi Keys 2.vst3\" isInstrument=\"1\"/><PLUGIN name=\"Crushy\" format=\"VST3\" manufacturer=\"M\" "
                 "file=\"/x/Crushy.vst3\" isInstrument=\"0\"/></KNOWNPLUGINS>\n");
    }
    auto w = ft::makeWindow();
    const int g = 0;
    auto idx = [g] (int s) { return (size_t) S::index (g, s); };
    w->selectSound (1);
    w->showLeftTab (1);
    ft::wait (50);

    ft::section ("1. PLUG-IN ouvre le mode ; la vue Sound suit (choix 4a)");
    ft::press (*w, "plug_in");
    ft::check (w->maschineMode == MainWindow::ModePlugin, "mode PLUG-IN");
    ft::check (! w->soundUi.title->visibleRegion().isEmpty(), "la vue Sound est devant");
    ft::check (w->pluginTargets() == QList<int> { 1 }, "son vise : le son choisi");
    ft::screens (*w).save ("rc6b_plugin.png");

    ft::section ("2. Encodeurs 1-4 : Volume, Pan, Pitch, Cutoff, comme ailleurs (choix 2b)");
    const int v1 = w->state.soundVolume[idx (1)];
    w->soundKnob (1, -10 * 25);                     // A1b : 25 crans par unite en Normal (Drums 1b : 8)
    ft::check (w->state.soundVolume[idx (1)] == v1 - 10, "encodeur 1 : volume du son 1");

    ft::section ("3. SELECT + pads : plusieurs sons (choix 1a)");
    fake.clear();
    selectPad (*w, 5);
    selectPad (*w, 6);
    ft::check (w->pluginTargets() == QList<int> { 5, 6 }, "sons 5 et 6 choisis");
    ft::check (w->pads->selection() == QList<int> { 5, 6 }, "la meme selection (cadre orange) que sur l'ordinateur");
    ft::check (fake.hits().empty(), "SELECT + pad ne joue rien");
    w->state.soundVolume[idx (6)] = 80;
    w->soundKnob (1, 3 * 25);
    ft::check (w->state.soundVolume[idx (5)] == w->state.soundVolume[idx (5)] && w->state.soundVolume[idx (5)] == w->state.soundVolume[idx (6)],
               QString ("encodeur 1 : les deux prennent la valeur du premier, modifiee : %1 / %2").arg (w->state.soundVolume[idx (5)].load()).arg (w->state.soundVolume[idx (6)].load()));

    ft::section ("4. Encodeurs 5-7 : Mode, Release, Poly");
    w->state.soundPoly[(size_t) w->state.index (g, 5)] = w->state.soundPoly[(size_t) w->state.index (g, 6)] = 4;   // POLY1 : 16 au depart, on ne monte plus
    w->state.playMode[idx (5)] = S::OneShot;
    w->soundKnob (5, 12);
    ft::check (w->state.playMode[idx (5)] == S::Gate && w->state.playMode[idx (6)] == S::Gate, "encodeur 5 : GATE pour les deux");
    w->soundKnob (5, 12);
    ft::check (w->state.playMode[idx (5)] == S::Gate, "pas de boucle sans sample : reste GATE");
    w->state.releaseMs[idx (5)] = 300;
    w->soundKnob (6, 12);
    ft::check (w->state.releaseMs[idx (5)] == 500 && w->state.releaseMs[idx (6)] == 500, "encodeur 6 : release 500 ms");
    w->soundKnob (7, 24);
    ft::check (w->state.poly (g, 5) == 6 && w->state.poly (g, 6) == 6, "encodeur 7 : poly 6");
    ft::screens (*w).save ("rc6b_two_sounds.png");

    ft::section ("5. 8 SYNTH : liste, clic = LOAD, UNDO");
    ft::press (*w, "screen_8");
    ft::check (w->plList == MainWindow::PlSynth, "liste des sons de synthese");
    w->pluginMove (-10);                             // Kick
    ft::screens (*w).save ("rc6b_list.png");
    ft::press (*w, "nav_click");
    ft::check (w->plList == MainWindow::PlNone && w->state.effSynth (g, 5) == 1 && w->state.effSynth (g, 6) == 1
               && w->state.playMode[idx (5)] == S::OneShot, "Kick sur 5 et 6, ONE-SHOT");
    w->undo (false);
    ft::check (w->state.effSynth (g, 5) == 5, "UNDO : son d'avant");

    ft::section ("6. 5 PLUGIN : liste des instruments, 2e appui = LOAD, sans fenetre (choix 3a)");
    ft::press (*w, "screen_5");
    ft::check (w->plList == MainWindow::PlPlugin && w->plItems.size() == plugins::instruments().size() && w->plItems.first().builtIn() && w->plItems.last().name == "Lofi Keys 2", "les synthes maison, puis 1 instrument (l'effet n'y est pas)");   // SY1
    w->plSel = (int) w->plItems.size() - 1;
    fake.clear();
    ft::press (*w, "screen_5");
    ft::wait (50);
    ft::check (plugins::isPluginSound (w->state.samples[idx (5)]) && plugins::isPluginSound (w->state.samples[idx (6)])
               && w->state.samples[idx (5)] != w->state.samples[idx (6)], "une instance par son");
    ft::check (w->state.playMode[idx (5)] == S::Gate, "la note tient (GATE)");
    ft::check (fake.count ("/fuzzy/proto/plugin/edit") == 0, "pas de fenetre ouverte");
    ft::shift (*w, true);                            // V6z2 : Shift + 7 = la fenetre (7 seul : la page PARAMS)
    ft::press (*w, "screen_7");
    ft::shift (*w, false);
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/plugin/edit") == 1, "Shift + 7 EDIT : la fenetre du plugin");
    ft::shift (*w, true);
    ft::press (*w, "plug_in");
    ft::shift (*w, false);
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/plugin/edit") == 2 && w->maschineMode == MainWindow::ModePlugin, "Shift + PLUG-IN : la fenetre, le mode reste");

    ft::section ("7. 6 KIT : sur les 16 pads du groupe ; 7 CANCEL ferme la liste");
    ft::press (*w, "screen_6");
    ft::check (w->plList == MainWindow::PlKit && ! w->plKits.isEmpty(), "liste des kits");
    ft::press (*w, "screen_7");
    ft::check (w->plList == MainWindow::PlNone, "CANCEL");
    ft::press (*w, "screen_6");
    ft::press (*w, "screen_6");
    ft::check (! w->state.samples[idx (1)].isEmpty() && w->state.samples[idx (1)].endsWith (".wav"), "kit charge : " + QFileInfo (w->state.samples[idx (1)]).fileName());

    ft::section ("8. PLUG-IN ferme ; ailleurs SELECT + pad choisit toujours le son");
    ft::press (*w, "plug_in");
    ft::check (w->maschineMode == MainWindow::ModeNone, "ferme");
    w->pads->clearSelection();
    selectPad (*w, 9);
    ft::check (w->state.sound == 9 && w->pads->selection().isEmpty(), "SELECT + pad hors PLUG-IN : son 9 choisi (V6s1e)");

    QFile::remove (list);
    if (had)
        QFile::rename (backup, list);
})
