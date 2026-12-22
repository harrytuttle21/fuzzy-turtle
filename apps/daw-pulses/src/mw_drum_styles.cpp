// Fuzzy John DAW Pulses — fenetre principale : les styles de la boite a rythmes (Drums 2a, 22/12).
// Charger un style : 3 patterns (« Funk A », « Funk B », « Funk Fill ») dans des cases libres du groupe choisi
// (choix 5a), A choisi ; en lecture il part a la fin du pattern qui joue. Le style essaye juste avant est retire
// s'il n'a pas ete modifie et n'est dans aucune scene (choix 1a). A / B / FILL se reperent par leur nom.
// Maschine (M1a) : 5 A, 6 B, 7 FILL, 8 STYLE (liste au 4D, clic charge). Licence : GPLv3.
#include "maschine_draw.h"

#include "drum_styles.h"
#include "drums_view.h"

using namespace maschinedraw;

namespace
{
bool samePattern (const seq::Pattern& a, const seq::Pattern& b)
{
    return a == b;
}

bool sameText (const std::string& a, const std::string& b)
{
    return QString::fromStdString (a).compare (QString::fromStdString (b), Qt::CaseInsensitive) == 0;
}
}

// ------------------------------------------------------------------------------ A / B / FILL

int MainWindow::drumsShownPattern() const
{
    // Le pattern qui joue, ou celui qui attend la fin du precedent
    const int queued = sequencer.queuedPattern (state.group);
    return queued >= 0 ? queued : sequencer.currentPattern (state.group);
}

std::string MainWindow::drumsBase (int* variant) const
{
    // Le nom commun (« Funk ») du pattern choisi ; s'il n'est pas un A / B / Fill : le dernier style charge ici
    std::string base;
    int v = -1;
    if (! drumstyles::split (sequencer.patternName (state.group, drumsShownPattern()), base, v))
    {
        v = -1;
        base = drumTrials[(size_t) state.group].base;
    }
    if (variant)
        *variant = v;
    return base;
}

int MainWindow::drumsVariantSlot (const std::string& base, int variant) const
{
    if (! base.empty())
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (sequencer.hasPattern (state.group, i)
                && sameText (sequencer.patternName (state.group, i), drumstyles::patternName (base, variant)))
                return i;
    return -1;
}

void MainWindow::drumsChoose (int slot)
{
    // Toujours allumer (dans la barre des patterns, un 2e clic sur le pattern choisi l'eteint)
    sequencer.selectPattern (state.group, slot, transport->playing());
    sequencer.setCurrentScene (-1);
    modeChanged();
}

bool MainWindow::drumsOnce() const
{
    return sequencer.oncePattern (state.group) >= 0;
}

void MainWindow::drumsVariant (int variant, bool loop)
{
    static const char* names[3] { "A", "B", "FILL" };
    const int slot = drumsVariantSlot (drumsBase(), variant);
    if (slot < 0)
    {
        toast (QString ("NO %1 PATTERN: CHOOSE A STYLE").arg (names[variant]));
        drumsStylesRefresh();
        return;
    }
    if (variant == drumstyles::Fill && transport->playing() && ! loop)
    {
        // Drums 2b (6c, 1a, 2a) : une fois, tout de suite, puis retour au pattern d'avant
        int back = drumsShownPattern();
        if (back == slot && ! drumsOnce())           // le Fill tournait en boucle : il finit, puis A (ou B)
        {
            const std::string base = drumsBase();
            back = drumsVariantSlot (base, drumstyles::A) >= 0 ? drumsVariantSlot (base, drumstyles::A) : drumsVariantSlot (base, drumstyles::B);
            if (back >= 0)
                drumsChoose (back);
        }
        else
            sequencer.playOnce (state.group, slot);
        if (back >= 0)
        {
            int v = -1;
            std::string base;
            const bool named = drumstyles::split (sequencer.patternName (state.group, back), base, v);
            toast ("FILL > " + (named ? QString (names[v]) : PatternBar::patternName (sequencer, state.group, back).toUpper()));
        }
        drumsStylesRefresh();
        drumsShownKey = -1;                          // STOP avant la ligne suivante : l'affichage est refait quand meme
        refreshMaschine();
        return;
    }
    drumsChoose (slot);
    toast (PatternBar::patternName (sequencer, state.group, slot).toUpper()
           + (sequencer.queuedPattern (state.group) == slot || drumsOnce() ? ": NEXT" : "")
           + (variant == drumstyles::Fill && loop ? ", LOOP" : ""));
}

// ------------------------------------------------------------------------------ charger un style

bool MainWindow::drumTrialIntact (int g, int k) const
{
    // La case k (A, B, Fill) du dernier style charge est-elle restee telle quelle, hors des scenes ?
    const DrumTrial& t = drumTrials[(size_t) g];
    const int slot = t.places[(size_t) k];
    if (k > 0 && slot < 0)                           // Drums 3 : un rythme .fzdrum sans B ou sans Fill
        return ! t.base.empty() && t.places[0] >= 0;
    if (t.base.empty() || slot < 0 || ! sequencer.hasPattern (g, slot)
        || sequencer.patternName (g, slot) != drumstyles::patternName (t.base, k) || ! sequencer.patternMemo (g, slot).empty()
        || ! samePattern (sequencer.patternAt (g, slot), t.patterns[(size_t) k]))
        return false;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (const seq::Scene s = sequencer.scene (i); s.used && s.pattern[(size_t) g] == slot)
            return false;
    return true;
}

void MainWindow::drumsLoadStyle (int index)
{
    if (index < 0 || index >= drumsStyleCount())
        return;
    const StyleInfo style = drumsStyleInfo (index);
    const int g = state.group;
    const QString title = QString::fromStdString (style.name).toUpper();
    DrumTrial& trial = drumTrials[(size_t) g];
    const bool other = trial.base != style.name;
    const bool drop = other && drumTrialIntact (g, 0) && drumTrialIntact (g, 1) && drumTrialIntact (g, 2);
    const int there = drumsVariantSlot (style.name, drumstyles::A);

    std::vector<int> free;
    for (int i = 0; i < seq::kPatternSlots; ++i)
        if (! sequencer.hasPattern (g, i))
            free.push_back (i);
    QStringList absent;                              // Drums 2c1 : roles que ce kit n'a pas
    std::array<seq::Pattern, 3> made;
    size_t need = 0;
    for (int v = 0; v < 3 && there < 0; ++v)
    {
        made[(size_t) v] = drumsMakeStyle (index, v, &absent);
        need += made[(size_t) v].length > 0;
    }
    if (there < 0 && free.size() < need)
    {
        toast (QString ("NO ROOM: %1 FREE PATTERN%2 NEEDED").arg (need).arg (need > 1 ? "S" : ""));
        drumsStylesRefresh();
        return;
    }
    if (there < 0 || drop)
        rememberPatterns (g, tr ("Drum style"));     // un seul Undo : nouveaux patterns et essai retire
    const DrumTrial old = trial;
    int target = there;
    if (there < 0)
    {
        DrumTrial now;
        now.base = style.name;
        size_t next = 0;
        for (int v = 0; v < 3; ++v)
        {
            if (made[(size_t) v].length == 0)
                continue;
            const int slot = free[next++];
            now.places[(size_t) v] = slot;
            now.patterns[(size_t) v] = made[(size_t) v];
            sequencer.setPatternAt (g, slot, now.patterns[(size_t) v]);
            sequencer.setPatternName (g, slot, drumstyles::patternName (style.name, v));
        }
        target = now.places[0];
        trial = std::move (now);
    }
    else if (other)
        trial = {};                                  // deja la avant : il n'est pas un essai
    sequencer.selectPattern (g, target, transport->playing());
    sequencer.setCurrentScene (-1);
    if (drop)
    {
        // Celui qui joue encore est retire quand le nouveau est parti (drumsStylesTick)
        for (DrumTrash& t : drumTrash)               // deux choix avant la fin du pattern : c'est le dernier qu'on attend
            if (t.group == g && t.next == old.places[0])
            {
                t.next = target;
                t.nextName = drumstyles::patternName (style.name, 0);
            }
        for (int v = 0; v < 3; ++v)
            if (old.places[(size_t) v] >= 0)
                drumTrash.push_back ({ g, old.places[(size_t) v], drumstyles::patternName (old.base, v), old.patterns[(size_t) v],
                                   target, drumstyles::patternName (style.name, 0) });
        drumsEmptyTrash();
    }
    modeChanged();
    drumsStylesRefresh();

    bool sounds = false;
    for (int p = 1; p <= 14; ++p)
        sounds = sounds || state.hasInstrument[(size_t) state.index (g, p)];
    QString text = title + (sequencer.queuedPattern (g) == target ? ": NEXT" : "");
    if (! sounds)
        text = title + ": NO SOUNDS, LOAD A KIT";
    else if (style.swung && state.swing.load() > 0)   // choix 3a : la lecture ne change pas, un message previent
        text += QString (", SHUFFLE %1% IS ADDED").arg (state.swing.load());
    toast (text);
    statusBar()->showMessage (tr ("%1 (suggested %2 BPM)").arg (text).arg (style.bpm)
                              + (absent.isEmpty() ? QString() : tr (". Not in this kit: %1").arg (absent.join (", "))), 6000);
}

void MainWindow::drumsEmptyTrash()
{
    std::vector<DrumTrash> keep;
    for (const DrumTrash& t : drumTrash)
    {
        // Annule, renomme, modifie, ou range dans une scene entre-temps : on n'y touche plus
        if (sequencer.patternName (t.group, t.next) != t.nextName || sequencer.patternName (t.group, t.slot) != t.name
            || ! sequencer.hasPattern (t.group, t.slot) || ! samePattern (sequencer.patternAt (t.group, t.slot), t.pattern))
            continue;
        bool used = false;
        for (int i = 0; i < seq::kPatternSlots && ! used; ++i)
            if (const seq::Scene s = sequencer.scene (i); s.used && s.pattern[(size_t) t.group] == t.slot)
                used = true;
        if (sequencer.oncePattern (t.group) == t.slot)   // Drums 2b : ce Fill joue encore
        {
            keep.push_back (t);
            continue;
        }
        if (used || sequencer.queuedPattern (t.group) == t.slot)   // choisi de nouveau : il est garde
            continue;
        if (sequencer.currentPattern (t.group) == t.slot)
        {
            if (sequencer.queuedPattern (t.group) >= 0)            // le suivant n'est pas encore parti
                keep.push_back (t);
            continue;
        }
        sequencer.removePattern (t.group, t.slot);
    }
    drumTrash = std::move (keep);
}

void MainWindow::drumsStylesTick()
{
    // A chaque ligne jouee et toutes les 500 ms : le pattern en attente est-il parti ?
    if (! drumTrash.empty())
    {
        const size_t before = drumTrash.size();
        drumsEmptyTrash();
        if (drumTrash.size() != before && patternBar)
            patternBar->refresh (true);
    }
    const int key = state.group * 1000 + sequencer.currentPattern (state.group) * 4
                  + (drumsOnce() ? modeBlink ? 2 : 1 : 0);   // Drums 2b : le pattern qui revient clignote
    if (drumsView && key != drumsShownKey)
    {
        drumsShownKey = key;
        drumsRefresh();                              // longueur, mesures, A / B / FILL
        refreshMaschine();
    }
}

void MainWindow::drumsForgetTrials()
{
    drumTrials.assign ((size_t) session::kGroups, DrumTrial());
    drumTrash.clear();
}

// ------------------------------------------------------------------------------ onglet Drums

QWidget* MainWindow::buildDrumStyles()
{
    auto* line = new QWidget;
    auto* row = new QHBoxLayout (line);
    row->setContentsMargins (0, 0, 0, 0);
    auto* label = new QLabel (tr ("Drums Pattern"));
    label->setObjectName ("hint");
    row->addWidget (label);
    struct StyleCombo : QComboBox                    // Drums 3 : le dossier est relu a l'ouverture de la liste
    {
        std::function<void()> beforeOpen;
        void showPopup() override { if (beforeOpen) beforeOpen(); QComboBox::showPopup(); }
    };
    auto* styles = new StyleCombo;
    styles->beforeOpen = [this] { drumsReadOwn(); drumsStylesRefresh(); };
    drumsStyle = styles;
    drumsReadOwn();
    drumsStyle->setMaxVisibleItems (30);
    drumsStyle->setMinimumWidth (170);
    drumsStyle->setFocusPolicy (Qt::ClickFocus);
    drumsStyle->setToolTip (tr ("Load a rhythm: 3 new patterns (A, B, Fill) in this group. The style tried just before is removed "
                                "if you did not change it or use it in a scene. Undo works."));
    connect (drumsStyle, &QComboBox::activated, this, [this] (int i)
    {
        const int style = drumsStyle->itemData (i).toInt();
        if (style >= 0 && sequencer.songMode() && patternBar->patternClicked)
            patternBar->patternClicked();            // comme un clic sur un pattern : Play joue les patterns
        drumsLoadStyle (style);
        drumsStylesRefresh();
    });
    row->addWidget (drumsStyle);
    static const char* names[3] { "A", "B", "FILL" };
    for (int v = 0; v < 3; ++v)
    {
        auto* b = new QPushButton (names[v]);
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedWidth (v == 2 ? 60 : 44);
        b->setToolTip (v == 2 ? tr ("While playing: the Fill plays once, right now, then A or B comes back. Again: once more. Shift + click: loop.")
                              : tr ("Play the pattern \"%1\" of this style (while playing: at the end of the pattern)").arg (names[v]));
        connect (b, &QPushButton::clicked, this, [this, v]
        {
            if (patternBar->patternClicked)
                patternBar->patternClicked();
            drumsVariant (v, QApplication::keyboardModifiers() & Qt::ShiftModifier);
            drumsStylesRefresh();
        });
        drumsVariantButtons << b;
        row->addWidget (b);
    }
    drumsBpmHint = new QLabel;
    drumsBpmHint->setObjectName ("hint");
    row->addSpacing (8);
    row->addWidget (drumsBpmHint);
    row->addStretch (1);
    auto* roles = new QPushButton (tr ("Edit Roles"));   // Drums 2c1
    roles->setFocusPolicy (Qt::NoFocus);
    roles->setToolTip (tr ("Open roles.txt, in the folder of the kit: one line per pad (13 Shaker). "
                           "Save the file: the names change here, and the styles follow the roles."));
    connect (roles, &QPushButton::clicked, this, &MainWindow::drumsEditRoles);
    row->addWidget (roles);
    return line;
}

void MainWindow::drumsStylesRefresh()
{
    if (! drumsStyle)
        return;
    int variant = -1;
    const std::string base = drumsBase (&variant);
    const int style = drumsFindStyle (base);
    const QSignalBlocker block (drumsStyle);
    drumsStyle->setCurrentIndex (std::max (0, drumsStyle->findData (variant >= 0 ? style : -1)));
    for (int v = 0; v < drumsVariantButtons.size(); ++v)
    {
        drumsVariantButtons[v]->setEnabled (drumsVariantSlot (base, v) >= 0);
        drumsVariantButtons[v]->setChecked (drumsOnce() ? v == drumstyles::Fill || (v == variant && modeBlink) : v == variant);
    }
    drumsBpmHint->setText (style >= 0 && variant >= 0 ? tr ("Suggested: %1 BPM").arg (drumsStyleInfo (style).bpm) : QString());
}

// ------------------------------------------------------------------------------ Maschine

bool MainWindow::drumsStyleButton (const QString& name)
{
    if (name == "screen_5" || name == "screen_6" || name == "screen_7")
        drumsVariant (name == "screen_5" ? 0 : name == "screen_6" ? 1 : 2, maschineShift);
    else if (name == "screen_8")
    {
        drumsStyleList = ! drumsStyleList;
        if (drumsStyleList)
        {
            drumsReadOwn();
            drumsStylesRefresh();
            drumsStyleSel = std::max (0, drumsFindStyle (drumsBase()));
        }
    }
    else if (drumsStyleList && name == "nav_click")
        drumsLoadStyle (drumsStyleSel);
    else
        return false;
    return true;
}

void MainWindow::paintDrumStyles (fc::Canvas& c, const QColor& acc) const
{
    const int count = drumsStyleCount();
    int variant = -1;
    const int loaded = drumsFindStyle (drumsBase (&variant)), rows = 8;
    const int first = std::clamp (drumsStyleSel - rows / 2, 0, count - rows);
    c.text (12, 34, QString ("STYLE %1/%2").arg (drumsStyleSel + 1).arg (count).toStdString(), kSoft);
    c.text (200, 34, "BPM", kSoft);
    c.text (270, 34, "BARS", kSoft);
    for (int i = 0; i < rows; ++i)
    {
        const int k = first + i, y = 54 + i * 23;
        const StyleInfo s = drumsStyleInfo (k);
        const bool chosen = k == drumsStyleSel;
        const fc::Rgb ink = chosen ? fc::kBlack : fc::kWhite;
        if (chosen)
            c.fillRect (4, y, 464, 22, rgb (acc));
        c.text (12, y + 3, s.name, ink);
        c.text (200, y + 3, std::to_string (s.bpm), ink);
        c.text (270, y + 3, std::to_string (s.bars) + (s.meter != seq::kMeter44 ? std::string ("  ") + seq::kMeters[(size_t) s.meter].name : std::string()), ink);
        if (k == loaded && variant >= 0)
            c.text (370, y + 3, "LOADED", ink);
        else if (s.own)
            c.text (370, y + 3, "MY DRUMS", chosen ? ink : kSoft);
    }
    c.fillRect (472, 54 + first * 8 * 23 / count, 4, rows * 8 * 23 / count, rgb (acc));
    c.text (12, 246, QString ("4D: choose   click: load   project: %1 BPM").arg (bpmBox->value()).toStdString(), kSoft);
}
