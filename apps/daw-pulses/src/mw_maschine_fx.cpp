// Fuzzy John DAW Pulses — fenetre principale : MIXER > FX sur les ecrans de la Maschine (RC5b), comme le
// pilote (draw_mixer_fx, fx_button, fx_list, fx_shift_pad). Les fonctions d'effets sont celles du Mixer de
// l'ordinateur (setFx, removeFx, moveFx, toggleFxChain, openFxWindow, copyFx, pasteFx, rememberFx).
// Bouton 2 FX : 8 voies (groupes ou sons, page 3 = MASTER), 4 effets par voie ; l'encodeur de la voie
// choisit l'effet (Shift : le deplace) ; 1 BYPASS (Shift : GRP OFF), 2 FX (Shift : MST OFF), 5 ADD FX /
// REPLACE (liste : 4D / encodeur 5, 6 LOAD, 7 CANCEL), 6 EDIT, 8 REMOVE (2e appui) ; Shift + pad :
// 1 / 3 UNDO, 2 / 4 REDO, 11 COPY, 12 PASTE. Licence : GPLv3.
#include "maschine_draw.h"

using namespace maschinedraw;

namespace
{
using S = session::State;
constexpr qint64 kRemoveMs = 3000;                   // REMOVE : 2e appui dans les 3 s

QString plainText (const QString& text)
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += '?';
    return out;
}
}

int MainWindow::fxChainOf (int channel) const
{
    // La voie sous l'encodeur channel (0-7) ; -1 : aucune
    if (mixPage >= 2)
        return channel == 0 ? S::kMasterFx : -1;
    const int n = mixPage * 8 + channel;
    if (channel < 0 || channel > 7 || n > 15)
        return -1;
    return mixerGroups() ? n : S::soundFxChain (state.group, n + 1);
}

QString MainWindow::fxSlotName (int chain, int slot) const
{
    const QString& path = state.fxPath[(size_t) chain][(size_t) slot];
    if (path.isEmpty())
        return {};
    const QString name = plugins::nameOf (path);
    return name.isEmpty() ? "? " + QFileInfo (path).completeBaseName() : name;
}

QString MainWindow::fxChainLabel (int chain) const
{
    if (chain == S::kMasterFx)
        return "MASTER";
    if (chain < session::kGroups)
        return groupTitle (state, chain);
    const int i = chain - S::kSoundFxBase;
    return QString ("%1 %2").arg (i % 16 + 1, 2, 10, QChar ('0')).arg (padName (i / 16, i % 16 + 1));
}

void MainWindow::fxSetView (bool on)
{
    mixFx = on;
    mixFxList = false;
    fxRemoveMs = 0;
    if (! on && mixPage > 1)
        mixPage = 0;
    if (on)
    {
        mixPan = false;
        if (fxSel.x() < 0 || fxChainOf (0) < 0)
            fxSel = QPoint (fxChainOf (0), 0);
    }
    toast (on ? "MIXER FX" : "MIXER");
}

void MainWindow::fxListOpen()
{
    fxItems.clear();
    for (const auto& p : plugins::load())
        if (! p.instrument && plugins::usable (p))   // coche dans Settings > Plugins > Manager
            fxItems << p;
    if (fxItems.isEmpty())
    {
        toast ("No effect: check them in Settings > Plugins");
        return;
    }
    mixFxList = true;
    fxListSel = 0;
}

void MainWindow::fxListLoad()
{
    const int chain = fxSel.x(), slot = fxSel.y();
    mixFxList = false;
    if (chain < 0 || fxListSel < 0 || fxListSel >= fxItems.size())
        return;
    const plugins::Info chosen = fxItems[fxListSel];
    const QString file = plugins::newSound (chosen);
    if (file.isEmpty())
        return;
    rememberFx (chain, state.fxPath[(size_t) chain][(size_t) slot].isEmpty() ? tr ("Add Effect") : tr ("Replace Effect"));
    setFx (chain, slot, file);
    toast ("EFFECT " + chosen.name.toUpper() + " ON " + fxChainName (chain));
}

bool MainWindow::fxModeButton (const QString& name)
{
    // Vrai : le bouton a servi (MIXER > FX)
    const int chain = fxSel.x(), slot = fxSel.y();
    const bool has = chain >= 0 && ! state.fxPath[(size_t) chain][(size_t) slot].isEmpty();
    if (mixFxList)                                   // la liste des effets : 6 LOAD, 7 CANCEL, 4D
    {
        if (name == "screen_6" || name == "nav_click")
            fxListLoad();
        else if (name == "screen_7")
            mixFxList = false;
        else if (name == "nav_up" || name == "nav_down")
            fxListSel = std::clamp (fxListSel + (name == "nav_down" ? 1 : -1), 0, (int) fxItems.size() - 1);
        else if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
            return false;
        refreshMaschine();
        return true;
    }
    if (name == "screen_1")
    {
        if (maschineShift)                           // GRP OFF : toute la chaine de la voie choisie
        {
            if (chain >= 0)
                toggleFxChain (chain);
        }
        else if (! has)
            toast ("No effect here: 5 ADD FX");
        else
        {
            bool& b = state.fxBypass[(size_t) chain][(size_t) slot];
            b = ! b;
            syncFx();
            updateMixers();
            toast (fxSlotName (chain, slot).left (28) + (b ? ": BYPASS" : ": ON"));
        }
    }
    else if (name == "screen_2")
    {
        if (maschineShift)                           // MST OFF : toute la chaine du master
            toggleFxChain (S::kMasterFx);
        else
            fxSetView (false);
    }
    else if (name == "screen_5" && chain >= 0)
        fxListOpen();
    else if (name == "screen_6" && has && ! maschineShift)   // V6z2 (19/12) : 6 EDIT = page PARAMS de l'effet ; Shift + 6 : la fenetre
    {
        paramsOpen (1, chain, slot);
        return true;
    }
    else if (name == "screen_6" && has)              // EDIT : la fenetre du plugin, sur l'ordinateur
    {
        openFxWindow (chain, slot);
        toast (fxSlotName (chain, slot).left (24) + ": window on the computer");
    }
    else if (name == "screen_8" && has)              // REMOVE : confirme par un 2e appui
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (fxRemoveMs && now - fxRemoveMs < kRemoveMs && fxRemoveAt == fxSel)
        {
            const QString n = fxSlotName (chain, slot);
            removeFx (chain, slot);
            fxRemoveMs = 0;
            toast (n.left (24) + " removed");
        }
        else
        {
            fxRemoveMs = now;
            fxRemoveAt = fxSel;
            toast ("Press REMOVE again: " + fxSlotName (chain, slot).left (20));
        }
    }
    else
        return false;
    refreshMaschine();
    return true;
}

bool MainWindow::fxKnob (int index, int delta)
{
    if (maschineMode != ModeMixer || ! mixFx)
        return false;
    if (mixFxList)                                   // encodeur 5 : la liste
    {
        if (index == 4)
        {
            fxKnobAcc[4] += delta;
            const int n = fxKnobAcc[4] / 12;
            fxKnobAcc[4] %= 12;
            if (n)
                fxListSel = std::clamp (fxListSel + n, 0, (int) fxItems.size() - 1);
            refreshMaschine();
        }
        return true;
    }
    const int chain = fxChainOf (index);
    if (chain < 0)
        return true;
    int& acc = fxKnobAcc[(size_t) index];
    acc += delta;
    const int n = acc / 12;                          // un cran = une case
    acc %= 12;
    if (! n)
        return true;
    if (maschineShift)                               // Shift + encodeur : l'effet change de place
    {
        if (fxSel.x() != chain)
            fxSel = QPoint (chain, 0);
        else
        {
            const int to = fxSel.y() + (n > 0 ? 1 : -1);
            if (to >= 0 && to < S::kFxSlots && ! state.fxPath[(size_t) chain][(size_t) fxSel.y()].isEmpty())
            {
                moveFx (chain, fxSel.y(), to);
                fxSel.setY (to);
            }
        }
    }
    else
    {
        const int cur = fxSel.x() == chain ? fxSel.y() : (n > 0 ? -1 : S::kFxSlots);
        fxSel = QPoint (chain, std::clamp (cur + n, 0, S::kFxSlots - 1));
    }
    fxRemoveMs = 0;
    refreshMaschine();
    return true;
}

bool MainWindow::fxShiftPad (int pad)
{
    // Shift + pad dans MIXER > FX : 1 / 3 annuler, 2 / 4 refaire, 11 copier, 12 coller ; les autres : rien
    if (maschineMode != ModeMixer || ! mixFx)
        return false;
    if (mixFxList)
        return true;
    const int chain = fxSel.x(), slot = fxSel.y();
    if (pad >= 1 && pad <= 4)
    {
        undo (pad == 2 || pad == 4);
        toast (pad == 2 || pad == 4 ? "REDO" : "UNDO");
    }
    else if (pad == 11 && chain >= 0)
    {
        if (state.fxPath[(size_t) chain][(size_t) slot].isEmpty())
            toast ("No effect here to copy");
        else
        {
            copyFx (chain, slot);
            toast ("COPY " + fxSlotName (chain, slot).left (30));
        }
    }
    else if (pad == 12 && chain >= 0)
    {
        if (fxClipFile.isEmpty())
            toast ("Nothing to paste (Shift + pad 11 = copy)");
        else
        {
            pasteFx (chain, slot);
            toast (fxClipName.left (24) + " pasted");
        }
    }
    refreshMaschine();
    return true;
}

void MainWindow::paintFxLights (fc::Mk3Lights& l) const
{
    const int chain = fxSel.x(), slot = fxSel.y();
    const bool has = chain >= 0 && ! state.fxPath[(size_t) chain][(size_t) slot].isEmpty();
    l.setButton ("screen_1", mixFxList ? fc::Shade::Off : has || maschineShift ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_2", fc::Shade::Bright);
    l.setButton ("screen_4", fc::Shade::Dim);
    l.setButton ("screen_5", mixFxList ? fc::Shade::Off : fc::Shade::Dim);
    l.setButton ("screen_6", mixFxList || has ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_7", fc::Shade::Dim);
    l.setButton ("screen_8", ! mixFxList && has ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_prev", mixPage > 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", mixPage < 2 ? fc::Shade::Dim : fc::Shade::Off);
}

void MainWindow::paintFxHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    const bool groups = mixerGroups();
    const QColor band = groups ? QColor (58, 58, 66) : acc;
    const int selChain = fxSel.x(), selSlot = fxSel.y();
    const bool has = selChain >= 0 && ! state.fxPath[(size_t) selChain][(size_t) selSlot].isEmpty();
    if (half == 1 && mixFxList)                      // la liste des effets (ecran droit)
    {
        bar (c, QString ("FX %1 %2").arg (plainText (fxChainName (selChain))).arg (selSlot + 1), "", { "", "LOAD", "CANCEL", "" }, 0, band);
        const int rows = 12, top = std::clamp (fxListSel - rows / 2, 0, std::max (0, (int) fxItems.size() - rows));
        for (int k = 0; k < rows && top + k < fxItems.size(); ++k)
        {
            const int i = top + k, y = 32 + k * 18;
            if (i == fxListSel)
                c.fillRect (4, y - 1, 472, 18, rgb (acc));
            const plugins::Info& p = fxItems[i];
            const fc::Rgb ink = i == fxListSel ? fc::kBlack : fc::kWhite;
            c.text (10, y, plainText (p.name).left (34).toStdString(), ink);
            const std::string info = plainText (plugins::shortFormat (p.format) + " " + p.maker).left (20).toStdString();
            c.text (470 - fc::Canvas::textWidth (info), y, info, i == fxListSel ? fc::kBlack : kSoft);
        }
        c.text (8, 254, "4D / encoder 5: choose. 6 LOAD (or 4D click), 7 CANCEL", kSoft);
        return;
    }
    if (half == 0)
    {
        const bool off = selChain >= 0 && state.fxChainOff[(size_t) selChain];
        bar (c, QString ("FX %1").arg (mixPage >= 2 ? QString ("MASTER") : groups ? QString ("GROUPS") : "Group " + groupTitle (state, state.group)), "",
             { maschineShift ? "GRP OFF" : "BYPASS", maschineShift ? "MST OFF" : "FX", "TRACKER", "PAN" },
             (maschineShift ? (off ? 1 : 0) | (state.fxChainOff[(size_t) S::kMasterFx] ? 2 : 0) : 2), band);
    }
    else
        bar (c, "", "", { has ? "REPLACE" : "ADD FX", has ? (maschineShift ? "WINDOW" : "EDIT") : "", groups ? "SOUNDS" : "GROUPS",
                          has ? (fxRemoveMs && QDateTime::currentMSecsSinceEpoch() - fxRemoveMs < kRemoveMs ? "SURE?" : "REMOVE") : "" }, 0, band);
    for (int k = 0; k < 4; ++k)
    {
        const int ch = half * 4 + k, chain = fxChainOf (ch), x = k * 120;
        if (chain < 0)
            continue;
        const QColor col = chain == S::kMasterFx ? QColor (200, 200, 210) : chain < session::kGroups ? groupColor (chain) : acc;
        const bool chainOff = state.fxChainOff[(size_t) chain]
                              && std::any_of (state.fxPath[(size_t) chain].begin(), state.fxPath[(size_t) chain].end(), [] (const QString& p) { return ! p.isEmpty(); });
        QString label = plainText (fxChainLabel (chain)).simplified() + (chainOff ? " OFF" : "");
        if (label.size() > 13)
            label = label.left (12) + ".";
        centered (c, x, 120, 32, label, chainOff ? fc::Rgb { 210, 90, 80 } : fc::kWhite);
        for (int slot = 0; slot < S::kFxSlots; ++slot)
        {
            const int y = 52 + slot * 48;
            const QString name = fxSlotName (chain, slot);
            const bool chosen = chain == selChain && slot == selSlot;
            c.fillRect (x + 6, y, 108, 42, name.isEmpty() ? fc::Rgb { 14, 14, 18 } : fc::Rgb { 24, 24, 32 });
            c.frameRect (x + 6, y, 108, 42, chosen ? fc::kWhite : name.isEmpty() ? fc::Rgb { 50, 50, 58 } : rgb (col.darker (160)), chosen ? 2 : 1);
            if (name.isEmpty())
            {
                centered (c, x + 6, 108, y + 13, "-", kGrey);
                continue;
            }
            const bool bypass = state.fxBypass[(size_t) chain][(size_t) slot], dim = bypass || chainOff;
            QString n = plainText (name);
            if (n.size() > 12)
                n = n.left (11) + ".";
            c.text (x + 12, y + 4, n.toStdString(), dim ? fc::Rgb { 110, 110, 118 } : fc::kWhite);
            c.text (x + 12, y + 22, bypass ? "BYPASS" : "ON", dim ? fc::Rgb { 150, 150, 158 } : rgb (col));
        }
    }
    if (half == 0 && maschineShift)
        c.text (8, 254, "SHIFT + PAD: 1 UNDO 2 REDO 11 COPY 12 PASTE  ENC: MOVE", kAmber);
    if (half == 1)
    {
        QStringList master;
        for (int s = 0; s < S::kFxSlots; ++s)
            if (const QString n = fxSlotName (S::kMasterFx, s); ! n.isEmpty())
                master << plainText (n) + (state.fxBypass[(size_t) S::kMasterFx][(size_t) s] ? " (off)" : "");
        const bool off = state.fxChainOff[(size_t) S::kMasterFx];
        const QString line = QString ("page %1/3 < >  %2%3").arg (mixPage + 1).arg (off ? "MASTER FX BYPASS: " : "MASTER FX: ")
                                 .arg (master.isEmpty() ? QString ("-") : master.join (", "));
        c.text (8, 254, line.left (58).toStdString(), off ? fc::Rgb { 210, 90, 80 } : kSoft);
        if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s, au milieu
        {
            const std::string t = toastText.left (50).toStdString();
            const int w = fc::Canvas::textWidth (t) + 24;
            c.fillRect ((480 - w) / 2, 120, w, 30, fc::Rgb { 20, 20, 26 });
            c.frameRect ((480 - w) / 2, 120, w, 30, rgb (acc), 2);
            c.text ((480 - w) / 2 + 12, 127, t, fc::kWhite);
        }
    }
}
