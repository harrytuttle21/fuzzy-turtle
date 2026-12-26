// Fuzzy John DAW Pulses — fenetre principale : page SCENE FX sur l'ecran droit de la Maschine (RC5c), comme
// le pilote (draw_scene_fx, V6t2). Memes donnees que la fenetre « Edit FX... » de la scene (editSceneFx) :
// une ligne par voie qui a des effets (groupes, puis master) ; cases : bouton FX, effets 1-4, chacune
// « - » (la scene n'y touche pas), ON ou OFF. Mode SCENE : 6 FX ouvre / ferme ; 4D pousse = la case,
// 4D tourne = la valeur ; 5 TAKE (Shift : ALL -) ; 7 GRID remplace la page ; 8 NAME la cache le temps du nom. Licence : GPLv3.
#include "maschine_draw.h"

using namespace maschinedraw;

namespace
{
constexpr int kRows = 5, kCols = seq::kSceneFxSlots + 1;
}

bool MainWindow::sfxActive() const
{
    return sfxOn && maschineMode == ModeScene && nameEdit == NameNone && ! gridOn;
}

QList<int> MainWindow::sfxVoices() const
{
    // Les voies qui ont au moins un effet : groupes 0-15, bus 17-20 (BUS3a), puis le master (16) ; leur chaine : seq::sceneFxChain
    QList<int> out;
    for (int line = 0; line < seq::kSceneFxChains; ++line)
    {
        const int c = seq::sceneFxAt (line);
        const auto& paths = state.fxPath[(size_t) seq::sceneFxChain (c)];
        if (std::any_of (paths.begin(), paths.end(), [] (const QString& f) { return ! f.isEmpty(); }))
            out << c;
    }
    return out;
}

void MainWindow::sfxOnOff()
{
    if (sfxOn)
    {
        sfxOn = false;
        toast ("SCENE FX closed");
    }
    else
    {
        const int cur = sequencer.currentScene();
        if (cur < 0 || ! sequencer.scene (cur).used)
        {
            toast ("Choose a scene first");
            return;
        }
        sfxOn = true;
        gridOn = false;                              // la page remplace la grille et le nom
        nameEdit = NameNone;
        sfxRow = sfxCol = 0;
        toast (sfxVoices().isEmpty() ? "No effect yet: MIXER > 2 FX" : "SCENE FX: 4D = choose, turn = - / ON / OFF");
    }
    refreshMaschine();
}

void MainWindow::sfxChange (const std::function<void (seq::Scene&)>& change, const QString& label, bool oneUndo)
{
    // Change la scene choisie ; un seul Cmd+Z par suite de crans sur la meme case
    const int cur = sequencer.currentScene();
    if (cur < 0 || ! sequencer.scene (cur).used)
    {
        toast ("Choose a scene first");
        return;
    }
    seq::Scene s = sequencer.scene (cur);
    if (s.locked)
    {
        toast (QString ("S%1 is locked").arg (cur + 1));
        return;
    }
    const seq::Scene before = s;
    change (s);
    if (s.fx == before.fx && s.fxSlot == before.fxSlot)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QPoint cell (sfxRow * 8 + sfxCol, cur);
    if (! oneUndo || now - sfxEditMs > 1000 || sfxEditCell != cell)
        rememberPatterns (-1, tr ("Scene %1 FX").arg (cur + 1));
    sfxEditMs = oneUndo ? now : 0;
    sfxEditCell = cell;
    sequencer.setScene (cur, s);
    emit patternBar->changed();
    if (! label.isEmpty())
        toast (QString ("S%1: %2").arg (cur + 1, 2, 10, QChar ('0')).arg (label));
}

void MainWindow::sfxTurn (int delta)
{
    const QList<int> voices = sfxVoices();
    if (voices.isEmpty() || delta == 0)
        return;
    sfxRow = std::clamp (sfxRow, 0, (int) voices.size() - 1);
    const int chain = voices[sfxRow];
    if (sfxCol > 0 && state.fxPath[(size_t) seq::sceneFxChain (chain)][(size_t) sfxCol - 1].isEmpty())
    {
        toast ("No effect here");
        return;
    }
    sfxChange ([&] (seq::Scene& s)
    {
        signed char& v = sfxCol == 0 ? s.fx[(size_t) chain] : s.fxSlot[(size_t) chain][(size_t) sfxCol - 1];
        v = (signed char) std::clamp (v + (delta > 0 ? 1 : -1), (int) seq::kFxKeep, (int) seq::kFxOff);   // - / ON / OFF
    }, {}, true);
    refreshMaschine();
}

void MainWindow::sfxTake()
{
    // 5 TAKE : la scene prend l'etat du Mixer (bouton FX et chaque effet charge), comme « Take FX buttons now »
    const QList<int> voices = sfxVoices();
    if (voices.isEmpty())
    {
        toast ("No effect yet: MIXER > 2 FX");
        return;
    }
    sfxChange ([&] (seq::Scene& s)
    {
        for (int c : voices)
        {
            const size_t at = (size_t) seq::sceneFxChain (c);
            s.fx[(size_t) c] = state.fxChainOff[at] ? seq::kFxOff : seq::kFxOn;
            for (int k = 0; k < seq::kSceneFxSlots; ++k)
                if (! state.fxPath[at][(size_t) k].isEmpty())
                    s.fxSlot[(size_t) c][(size_t) k] = state.fxBypass[at][(size_t) k] ? seq::kFxOff : seq::kFxOn;
        }
    }, "FX taken from the Mixer", false);
}

bool MainWindow::sfxButton (const QString& name)
{
    // Mode SCENE : 6 ouvre / ferme la page ; dans la page : 5 TAKE / ALL -, 4D pousse ; vrai : a servi
    if (maschineMode != ModeScene)
        return false;
    if (name == "screen_6" && nameEdit == NameNone)
    {
        if (gridOn)                                  // depuis la grille : la page la remplace
            gridOn = false;
        sfxOnOff();
        return true;
    }
    if (! sfxActive())
        return false;
    if (name == "screen_5")
    {
        if (maschineShift)
            sfxChange ([] (seq::Scene& s) { s.clearFx(); }, "FX all -", false);
        else
            sfxTake();
    }
    else if (name == "nav_up" || name == "nav_down")
        sfxRow = std::clamp (sfxRow + (name == "nav_down" ? 1 : -1), 0, std::max (0, (int) sfxVoices().size() - 1));
    else if (name == "nav_left" || name == "nav_right")
        sfxCol = std::clamp (sfxCol + (name == "nav_right" ? 1 : -1), 0, kCols - 1);
    else if (name == "nav_click")
        ;                                            // rien : tourner change la valeur
    else
        return false;
    refreshMaschine();
    return true;
}

void MainWindow::paintSceneFx (fc::Canvas& c, const QColor& acc) const
{
    const int cur = sequencer.currentScene();
    const bool has = cur >= 0 && sequencer.scene (cur).used;
    const seq::Scene s = has ? sequencer.scene (cur) : seq::Scene();
    const QString title = has ? QString ("SCENE FX  S%1 %2").arg (cur + 1, 2, 10, QChar ('0')).arg (QString::fromStdString (s.name))
                              : QString ("SCENE FX  no scene");
    const QString lock = has && s.locked ? "LOCKED" : "";
    statusLine (c, bar (c, title, lock, { maschineShift ? "ALL -" : "TAKE", "FX", "GRID", "NAME" }, 2, acc), title, lock);
    const QList<int> voices = sfxVoices();
    if (voices.isEmpty())
    {
        c.text (12, 90, "No effect in this project.", fc::kWhite);
        c.text (12, 112, "Add them with MIXER > 2 FX.", kSoft);
        return;
    }
    const int row = std::clamp (sfxRow, 0, (int) voices.size() - 1);
    const int top = std::clamp (row - 2, 0, std::max (0, (int) voices.size() - kRows));
    for (int r = 0; r < kRows && top + r < voices.size(); ++r)
    {
        const int chain = voices[top + r], y = 52 + r * 38, bus = seq::sceneFxBus (chain);
        const size_t at = (size_t) seq::sceneFxChain (chain);
        const bool rowSel = top + r == row;
        const QString label = bus >= 0 ? QString ("BUS%1").arg (bus + 1) : chain == session::State::kMasterFx ? QString ("MST") : session::groupName (chain);
        const QColor col = bus >= 0 ? session::busColor (bus) : chain == session::State::kMasterFx ? QColor (200, 200, 210) : groupColor (chain);
        c.text (6, y + 9, label.toStdString(), rowSel ? rgb (acc) : rgb (col));
        for (int k = 0; k < kCols; ++k)
        {
            const int x = 46 + k * 87;
            const bool loaded = k == 0 || ! state.fxPath[at][(size_t) k - 1].isEmpty();
            const signed char v = ! loaded ? seq::kFxKeep : k == 0 ? s.fx[(size_t) chain] : s.fxSlot[(size_t) chain][(size_t) k - 1];
            const bool sel = rowSel && k == sfxCol;
            QString name = k == 0 ? QString ("FX button") : loaded ? fxSlotName ((int) at, k - 1) : QString();
            if (name.size() > 10)
                name = name.left (9) + ".";
            const QString value = ! loaded ? "." : v == seq::kFxKeep ? "-" : v == seq::kFxOff ? "OFF" : "ON";
            fc::Rgb ink = ! loaded || v == seq::kFxKeep ? fc::Rgb { 110, 110, 118 } : v == seq::kFxOff ? fc::Rgb { 240, 140, 60 } : fc::Rgb { 90, 210, 120 };
            if (sel)
            {
                c.fillRect (x, y, 83, 35, rgb (acc));
                ink = fc::kBlack;
            }
            else
                c.frameRect (x, y, 83, 35, loaded ? fc::Rgb { 60, 60, 72 } : fc::Rgb { 34, 34, 40 });
            centered (c, x, 83, y + 1, name, sel ? fc::kBlack : kSoft);
            centered (c, x, 83, y + 18, value, ink);
        }
    }
    QString foot = "4D: push = choose, turn = - / ON / OFF";
    if (voices.size() > kRows)
        foot = QString ("%1-%2/%3  ").arg (top + 1).arg (std::min (top + kRows, (int) voices.size())).arg (voices.size()) + foot;
    c.text (6, 254, foot.toStdString(), kSoft);
    if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s, au milieu
    {
        const std::string t = toastText.left (50).toStdString();
        const int w = fc::Canvas::textWidth (t) + 24;
        c.fillRect ((480 - w) / 2, 120, w, 30, fc::Rgb { 20, 20, 26 });
        c.frameRect ((480 - w) / 2, 120, w, 30, rgb (acc), 2);
        c.text ((480 - w) / 2 + 12, 127, t, fc::kWhite);
    }
}
