// RC5b (18/12) : MIXER > FX sur la Maschine (comme le pilote) : 4 effets par voie, liste des effets,
// BYPASS, GRP OFF / MST OFF, deplacer, EDIT, REMOVE (2e appui), Shift + pad annuler / copier / coller.
#include "harness.h"

namespace
{
void write (const QString& path, const QByteArray& data)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    if (f.open (QIODevice::WriteOnly))
        f.write (data);
}
QByteArray element (const QString& name, bool instrument)
{
    return QString ("<PLUGIN name=\"%1\" format=\"VST3\" manufacturer=\"Maker\" version=\"1.0\" file=\"/x/%1.vst3\" isInstrument=\"%2\"/>")
        .arg (name).arg (instrument ? 1 : 0).toUtf8();
}
}

FT_TEST_MAIN ("rc5b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    using S = session::State;
    write (plugins::listFile(), "<?xml version=\"1.0\"?>\n<KNOWNPLUGINS>" + element ("Big Reverb", false) + element ("Tape Delay", false)
                                    + element ("Piano", true) + "</KNOWNPLUGINS>\n");
    const auto name = [&] (int chain, int slot) { return w->fxSlotName (chain, slot); };

    ft::section ("1. MIXER > 2 FX");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_7");                      // les groupes
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeMixer && w->mixerGroups(), "MIXER, les groupes");
    ft::press (*w, "screen_2");
    ft::check (w->mixFx && w->fxSel == QPoint (0, 0), "2 FX : vue des effets, groupe A, effet 1");
    ft::check (w->fxChainOf (0) == 0 && w->fxChainOf (7) == 7, "encodeurs 1-8 : groupes A-H");

    ft::section ("2. 5 ADD FX : la liste (sans les instruments)");
    ft::press (*w, "screen_5");
    const int first = (int) std::ranges::count_if (plugins::builtIn(), [] (const plugins::Info& p) { return ! p.instrument; });
    ft::check (w->mixFxList && w->fxItems.size() == 2 + first && w->fxItems.first().builtIn(), "liste : les effets maison, puis 2 effets (Piano exclu)");   // FX1
    w->fxListSel = first;
    w->soundKnob (5, 12);
    ft::check (w->fxListSel == first + 1, "encodeur 5 : effet suivant");
    ft::screens (*w).save ("rc5b_list.png");
    ft::press (*w, "screen_6");
    ft::wait (50);
    ft::check (! w->mixFxList && name (0, 0) == "Tape Delay", "6 LOAD : Tape Delay sur A, effet 1 (" + name (0, 0) + ")");
    w->soundKnob (1, 12);
    ft::check (w->fxSel == QPoint (0, 1), "encodeur 1 : effet 2 de A");
    ft::press (*w, "screen_5");
    w->fxListSel = first;
    ft::press (*w, "nav_click");
    ft::wait (50);
    ft::check (name (0, 1) == "Big Reverb", "4D clic : Big Reverb sur A, effet 2");
    ft::press (*w, "screen_5");
    ft::press (*w, "screen_7");
    ft::check (! w->mixFxList && w->mixerGroups(), "7 CANCEL : rien ne change");

    ft::section ("3. BYPASS, GRP OFF, MST OFF");
    ft::press (*w, "screen_1");
    ft::check (w->state.fxBypass[0][1], "1 BYPASS : Big Reverb en bypass");
    ft::screens (*w).save ("rc5b_fx.png");
    ft::press (*w, "screen_1");
    ft::check (! w->state.fxBypass[0][1], "1 BYPASS : remis ON");
    w->maschineShift = true;
    ft::press (*w, "screen_1");
    ft::check (w->state.fxChainOff[0], "Shift + 1 : GRP OFF (toute la voie A)");
    ft::press (*w, "screen_2");
    ft::check (w->state.fxChainOff[(size_t) S::kMasterFx] && w->mixFx, "Shift + 2 : MST OFF, la vue reste");
    ft::screens (*w).save ("rc5b_shift.png");
    ft::press (*w, "screen_1");
    ft::press (*w, "screen_2");
    ft::check (! w->state.fxChainOff[0] && ! w->state.fxChainOff[(size_t) S::kMasterFx], "remis ON");

    ft::section ("4. Shift + encodeur : deplacer ; Shift + pad 1 / 2 : annuler / refaire");
    w->soundKnob (1, -12);
    ft::check (name (0, 0) == "Big Reverb" && name (0, 1) == "Tape Delay" && w->fxSel == QPoint (0, 0), "Big Reverb passe en 1, le cadre suit");
    w->maschinePad (1, 100, true);
    w->maschinePad (1, 0, false);
    ft::wait (50);
    ft::check (name (0, 0) == "Tape Delay" && name (0, 1) == "Big Reverb", "Shift + pad 1 : UNDO");
    w->maschinePad (2, 100, true);
    w->maschinePad (2, 0, false);
    ft::wait (50);
    ft::check (name (0, 0) == "Big Reverb", "Shift + pad 2 : REDO");

    ft::section ("5. Shift + pad 11 / 12 : copier / coller");
    w->maschinePad (11, 100, true);
    w->maschinePad (11, 0, false);
    ft::wait (50);
    w->maschineShift = false;
    w->soundKnob (2, 12);
    ft::check (w->fxSel == QPoint (1, 0), "encodeur 2 : groupe B, effet 1");
    w->maschineShift = true;
    w->maschinePad (12, 100, true);
    w->maschinePad (12, 0, false);
    ft::wait (50);
    w->maschineShift = false;
    ft::check (name (1, 0) == "Big Reverb" && w->state.fxPath[1][0] != w->state.fxPath[0][0], "colle sur B : un effet a part");
    const int sound = w->state.sound;
    w->stepMode = true;                              // en mode STEP aussi
    w->maschineShift = true;
    w->maschinePad (12, 100, true);
    w->maschinePad (12, 0, false);
    ft::wait (50);
    w->maschineShift = false;
    w->stepMode = false;
    ft::check (w->state.sound == sound, "mode STEP : Shift + pad 12 ne choisit pas de son");

    ft::section ("6. 8 REMOVE (2e appui)");
    ft::press (*w, "screen_8");
    ft::check (! name (1, 0).isEmpty(), "1er appui : rien n'est retire");
    ft::screens (*w).save ("rc5b_remove.png");
    ft::press (*w, "screen_8");
    ft::check (name (1, 0).isEmpty(), "2e appui : retire");
    w->maschineShift = true;
    w->maschinePad (1, 100, true);
    w->maschinePad (1, 0, false);
    ft::wait (50);
    w->maschineShift = false;
    ft::check (name (1, 0) == "Big Reverb", "UNDO : remis");

    ft::section ("7. Pages : < > 1, 2, 3 = MASTER ; les sons");
    ft::press (*w, "nav_next");
    ft::check (w->mixPage == 1 && w->fxChainOf (0) == 8, "page 2 : groupes A2-H2");
    ft::press (*w, "nav_next");
    ft::check (w->mixPage == 2 && w->fxChainOf (0) == S::kMasterFx && w->fxChainOf (1) == -1 && w->fxSel.x() == S::kMasterFx,
               "page 3 : MASTER sous l'encodeur 1");
    ft::press (*w, "nav_next");
    ft::check (w->mixPage == 2, "pas de page 4");
    ft::screens (*w).save ("rc5b_master.png");
    ft::press (*w, "nav_prev");
    ft::press (*w, "nav_prev");
    ft::press (*w, "screen_7");
    ft::check (! w->mixerGroups() && w->fxChainOf (0) == S::soundFxChain (w->state.group, 1), "7 SOUNDS : effets des sons");
    ft::screens (*w).save ("rc5b_sounds.png");

    ft::section ("8. Sortir");
    ft::press (*w, "nav_next");
    ft::press (*w, "nav_next");
    ft::press (*w, "screen_2");
    ft::check (! w->mixFx && w->mixPage == 0, "2 : retour aux volumes, page 1");
    ft::press (*w, "screen_2");
    ft::press (*w, "screen_4");
    ft::check (! w->mixFx && w->mixPan, "4 PAN depuis FX : les pans");
    ft::press (*w, "screen_2");
    ft::press (*w, "mixer");
    ft::press (*w, "mixer");
    ft::check (w->maschineMode == MainWindow::ModeMixer && ! w->mixFx, "MIXER rouvert : les volumes");
    ft::press (*w, "mixer");
})
