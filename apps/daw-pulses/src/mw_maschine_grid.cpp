// Fuzzy John DAW Pulses — fenetre principale : SCENE GRID sur les ecrans de la Maschine (RC4c), comme le pilote
// (draw_scene_grid, grid_*) : bouton 7 en mode SCENE ; en haut 8 scenes de la banque par ecran, au milieu
// 4 groupes par ecran (la banque du groupe choisi) avec leurs patterns, en bas les groupes. Un cadre blanc :
// sur les scenes (4D tourne / gauche-droite ; clic = choisir, sans lancer ; bas = ses patterns), puis sur
// les patterns (4D tourne / haut-bas, encodeurs 1-8 = colonnes, gauche / droite = groupe, clic = entre /
// sort ; haut depuis le 1er = retour aux scenes). Pads : SCENE = choisir (et lancer) la scene ; PATTERN =
// le pattern entre / sort de la scene choisie. La logique est celle de la Scene Grid de l'ordinateur
// (gridChooseScene, gridToggle). Licence : GPLv3.
#include "maschine_draw.h"

#include "scene_grid_view.h"

using namespace maschinedraw;

namespace
{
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

bool MainWindow::gridActive() const
{
    return gridOn && (maschineMode == ModePattern || maschineMode == ModeScene) && nameEdit == NameNone;
}

void MainWindow::gridOnOff()
{
    gridOn = ! gridOn;
    if (gridOn)
    {
        sfxOn = false;                               // RC5c : la grille remplace la page SCENE FX
        gridScene = sequencer.currentScene() >= 0 ? sequencer.currentScene() : patternBar->sceneBank * seq::kSlotsPerBank;   // rien n'est lance
        sceneGrid->setScene (gridScene);
        sceneGrid->update();
        gridLevel = 0;                               // le cadre part des scenes, sur la scene choisie
        gridCur = gridScene;
        gridSlot.fill (-1);
    }
    toast (gridOn ? "GRID on: 4D = scene, CLICK = choose" : "SCENE GRID off");
    refreshMaschine();
}

int MainWindow::gridBankStart() const
{
    return state.group >= 8 ? 8 : 0;
}

QList<int> MainWindow::gridPats (int g) const
{
    QList<int> out;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (sequencer.hasPattern (g, i))
            out << i;
    return out;
}

int MainWindow::gridSlotOf (int g) const
{
    // Pattern sous le cadre : le dernier choisi, sinon celui de la scene, sinon le premier ; -1 : aucun
    const QList<int> pats = gridPats (g);
    if (pats.contains (gridSlot[(size_t) g]))
        return gridSlot[(size_t) g];
    const seq::Scene s = sequencer.scene (gridScene);
    const int member = s.used ? s.pattern[(size_t) g] : -1;
    return pats.contains (member) ? member : pats.value (0, -1);
}

void MainWindow::gridMoveScene (int n)
{
    gridCur = std::clamp (gridCur + n, 0, seq::kPatternSlots - 1);   // ni choisie ni lancee : le clic la choisit
    patternBar->sceneBank = gridCur / seq::kSlotsPerBank;
    patternBar->refresh (true);
}

void MainWindow::gridMovePattern (int n)
{
    const int g = state.group;
    const QList<int> pats = gridPats (g);
    const int s = gridSlotOf (g);
    if (s < 0)
    {
        toast (QString ("Group %1: no pattern").arg (groupName (g)));
        return;
    }
    gridSlot[(size_t) g] = pats[std::clamp ((int) pats.indexOf (s) + n, 0, (int) pats.size() - 1)];
}

void MainWindow::gridTurn (int n)
{
    gridLevel == 0 ? gridMoveScene (n) : gridMovePattern (n);
    refreshMaschine();
}

void MainWindow::gridEnter()
{
    if (gridLevel == 0)                              // la scene sous le cadre : choisie (sans la lancer), puis ses patterns
    {
        gridScene = gridCur;
        sceneGrid->setScene (gridScene);
        sceneGrid->update();
        gridLevel = 1;
        gridSlot.fill (-1);
        toast (QString ("S%1 %2: pick its patterns").arg (gridScene + 1, 2, 10, QChar ('0')).arg (sequencer.scene (gridScene).used ? "chosen" : "empty"));
        return;
    }
    const int g = state.group, s = gridSlotOf (g);
    if (s < 0)
    {
        toast (QString ("Group %1: no pattern").arg (groupName (g)));
        return;
    }
    gridSlot[(size_t) g] = s;
    gridToggle (g, s, true);
}

bool MainWindow::gridNavButton (const QString& name)
{
    if (! gridActive() || ! QStringList { "nav_up", "nav_down", "nav_left", "nav_right", "nav_click" }.contains (name))
        return false;
    if (name == "nav_click")
        gridEnter();
    else if (gridLevel == 0)
    {
        if (name == "nav_left" || name == "nav_right")
            gridMoveScene (name == "nav_right" ? 1 : -1);
        else if (name == "nav_down")                 // les patterns de la scene deja choisie
            gridLevel = 1;
    }
    else if (name == "nav_left" || name == "nav_right")   // groupe voisin, dans la banque (s'arrete au bord)
        selectGroup (std::clamp (state.group + (name == "nav_right" ? 1 : -1), gridBankStart(), gridBankStart() + 7));
    else if (name == "nav_down")
        gridMovePattern (1);
    else                                             // en haut : du 1er pattern, retour aux scenes
    {
        const QList<int> pats = gridPats (state.group);
        const int s = gridSlotOf (state.group);
        if (s < 0 || pats.indexOf (s) == 0)
        {
            gridLevel = 0;
            gridCur = gridScene;
            patternBar->sceneBank = gridCur / seq::kSlotsPerBank;
            patternBar->refresh (true);
        }
        else
            gridMovePattern (-1);
    }
    refreshMaschine();
    return true;
}

bool MainWindow::gridKnob (int index, int delta)
{
    // Encodeur 1-8 : la colonne du dessus ; le cadre y va et descend / monte dans ses patterns
    if (! gridActive() || index < 0 || index > 7)
        return false;
    int& acc = gridKnobAcc[(size_t) index];
    acc += delta;
    const int n = acc / 12;
    acc %= 12;
    if (n)
    {
        gridLevel = 1;
        if (state.group != gridBankStart() + index)
            selectGroup (gridBankStart() + index);
        gridMovePattern (n);
        refreshMaschine();
    }
    return true;
}

bool MainWindow::gridPad (int pad)
{
    // Pad seul (sans Shift, ERASE, DUPLICATE, SELECT) : la grille ; sinon le mode fait son travail habituel
    if (! gridActive() || maschineShift || eraseHeld || duplicateHeld || selectHeld)
        return false;
    if (maschineMode == ModeScene)
    {
        const int i = patternBar->sceneBank * seq::kSlotsPerBank + pad - 1;
        gridChooseScene (i, true);
        gridCur = i;
    }
    else
    {
        const int i = patternBar->patternBank * seq::kSlotsPerBank + pad - 1;
        gridSlot[(size_t) state.group] = i;
        gridToggle (state.group, i, true);
    }
    return true;
}

void MainWindow::paintGridLights (fc::Mk3Lights& l) const
{
    const int g = state.group;
    const seq::Scene gs = sequencer.scene (gridScene);
    for (int p = 1; p <= 16; ++p)
    {
        if (maschineMode == ModeScene)               // la scene choisie vive, les pleines douces
        {
            const int i = patternBar->sceneBank * seq::kSlotsPerBank + p - 1;
            const seq::Scene s = sequencer.scene (i);
            l.setPad (p, session::niHueOf (seq::sceneColor (i, s.color)), i == gridScene ? fc::Shade::Bright : s.used ? fc::Shade::Dim : fc::Shade::Off);
        }
        else                                         // dans la scene choisie : vif
        {
            const int i = patternBar->patternBank * seq::kSlotsPerBank + p - 1;
            l.setPad (p, groupHue (g), gs.used && gs.pattern[(size_t) g] == i ? fc::Shade::Bright
                                       : sequencer.hasPattern (g, i) ? fc::Shade::Dim : fc::Shade::Off);
        }
    }
}

void MainWindow::paintGridHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    const int si = gridScene;
    const seq::Scene sc = sequencer.scene (si);
    const bool onScenes = gridLevel == 0;
    const bool scenes = maschineMode == ModeScene;
    if (half == 0)
    {
        const QString name = sc.used ? plainText (QString::fromStdString (sc.name)) : QString ("(empty)");
        bar (c, QString ("GRID S%1 %2").arg (si + 1, 2, 10, QChar ('0')).arg (name),
             onScenes ? "TURN: scene  CLICK: choose" : "TURN/ENC: pattern  CLICK: in/out", {}, 0, acc);
    }
    else
    {
        const QStringList keys = scenes ? QStringList { "LOCK", "", "GRID", "NAME" } : QStringList { "", "", "GROUP", "NAME" };
        const int active = scenes ? (scenesLocked() ? 1 : 0) | 4 : 0;
        bar (c, QString ("Bank %1/4").arg (patternBar->sceneBank + 1), "", keys, active, acc);
    }
    const QColor dimAcc = acc.darker (330);
    for (int k = 0; k < 8; ++k)                      // les scenes de la banque : 8 par ecran
    {
        const int i = patternBar->sceneBank * seq::kSlotsPerBank + half * 8 + k;
        const int x = 4 + k * 59, y = 30;
        const seq::Scene s = sequencer.scene (i);
        if (i == si)
            c.fillRect (x, y, 55, 20, rgb (acc));
        else if (s.used)
            c.fillRect (x, y, 55, 20, rgb (dimAcc));
        else
            c.frameRect (x, y, 55, 20, fc::Rgb { 50, 50, 60 }, 1);
        if (onScenes && i == gridCur)                // le cadre du 4D
            c.frameRect (x - 2, y - 2, 59, 24, fc::kWhite, 2);
        const QString t = (i == sequencer.currentScene() ? ">" : "") + QString ("S%1").arg (i + 1)
                          + (s.used && s.locked ? "*" : "") + (s.used && s.hasFx() ? "F" : "");
        centered (c, x, 55, y + 2, t, i == si ? fc::kBlack : s.used ? fc::kWhite : kGrey);
    }
    const int bank = gridBankStart();
    for (int col = 0; col < 4; ++col)                // 4 groupes par ecran
    {
        const int g = bank + half * 4 + col, x = 4 + col * 119;
        const QColor color = groupColor (g);
        const QList<int> pats = gridPats (g);
        const int member = sc.used ? sc.pattern[(size_t) g] : seq::kOff;
        const bool framed = ! onScenes && g == state.group;
        const int cur = framed ? gridSlotOf (g) : -1;
        const int keep = cur >= 0 ? cur : member;
        int first = 0;
        if (pats.indexOf (keep) >= 8)                // le pattern de la scene (ou du cadre) reste visible
            first = (int) pats.indexOf (keep) - 7;
        if (framed && pats.isEmpty())
        {
            c.frameRect (x - 2, 54, 117, 22, fc::kWhite, 2);
            c.text (x + 5, 57, "no pattern", kSoft);
        }
        for (int row = 0; row < 8 && first + row < pats.size(); ++row)
        {
            const int i = pats[first + row], y = 56 + row * 21;
            const bool on = member == i;
            c.fillRect (x, y, 113, 18, on ? rgb (color) : fc::Rgb { 40, 40, 48 });
            if (i == cur)
                c.frameRect (x - 2, y - 2, 117, 22, fc::kWhite, 2);
            QString name = plainText (QString::fromStdString (sequencer.patternName (g, i))).trimmed();
            if (name.isEmpty())
                name = QString ("Pattern %1").arg (i + 1);
            c.text (x + 5, y + 1, name.left (13).toStdString(), on ? fc::kBlack : fc::Rgb { 160, 160, 170 });
        }
        if (sc.used && member == seq::kFree)         // libre dans cette scene : bords pointilles
            for (int yy = 56; yy < 222; yy += 8)
            {
                c.fillRect (x, yy, 1, 4, rgb (color));
                c.fillRect (x + 112, yy, 1, 4, rgb (color));
            }
        if (pats.size() > first + 8)
            c.text (x + 98, 222, "..", kSoft);
        const bool chosen = g == state.group;        // en bas : le groupe et son nom
        c.fillRect (x, 236, 113, 34, chosen ? rgb (color) : fc::Rgb { 30, 30, 36 });
        c.text (x + 5, 237, groupName (g).toStdString(), chosen ? fc::kBlack : rgb (color));
        c.text (x + 5, 253, plainText (state.groupLabel[(size_t) g]).left (13).toStdString(), chosen ? fc::kBlack : fc::Rgb { 210, 210, 216 });
    }
    if (half == 1 && QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s, au milieu
    {
        const std::string t = toastText.left (50).toStdString();
        const int w = fc::Canvas::textWidth (t) + 24;
        c.fillRect ((480 - w) / 2, 120, w, 30, fc::Rgb { 20, 20, 26 });
        c.frameRect ((480 - w) / 2, 120, w, 30, rgb (acc), 2);
        c.text ((480 - w) / 2 + 12, 127, t, fc::kWhite);
    }
}
