// Fuzzy John DAW Pulses — fenetre principale : fiche du projet et memo de jeu (RC4b4).
// Onglet Notes : la fiche du projet (BPM et tonalite du projet, accords par partie, point important, notes),
// et le memo de la scene ou du pattern en cours (point important, notes). Bouton NOTES de la Maschine :
// ecran gauche la fiche, ecran droit le memo (celui de la scene s'il existe, sinon celui du pattern, sinon
// celui du projet). Licence : GPLv3.
#include "maschine_draw.h"
#include "live_notes.h"
#include "setlist_view.h"
#include "pattern_bar.h"
#include "song_view.h"
#include "transport.h"

#include <QButtonGroup>
#include <QPlainTextEdit>
#include <QWheelEvent>

using namespace maschinedraw;

namespace
{
const char* const kParts[5] { "Intro", "Verse", "Chorus", "Bridge", "Outro" };

constexpr int kTextSizes[] { 13, 15, 18, 22, 27, 33, 40 };   // N2 : texte de l'onglet Notes, en points

// Cmd + molette (ou deux doigts) sur la page : un cran de taille
class TextWheel : public QObject
{
public:
    using QObject::QObject;
    std::function<void (int)> step;

    bool eventFilter (QObject*, QEvent* e) override
    {
        if (e->type() != QEvent::Wheel)
            return false;
        auto* w = static_cast<QWheelEvent*> (e);
        if (! (w->modifiers() & Qt::ControlModifier))
        {
            turned = 0;
            return false;
        }
        if (w->phase() != Qt::ScrollMomentum)        // l'elan du trackpad apres le geste : ignore
            turned += w->angleDelta().y();
        if (std::abs (turned) >= 120)
        {
            step (turned > 0 ? 1 : -1);
            turned = 0;
        }
        return true;
    }

private:
    int turned = 0;
};

// Les ecrans n'ont que l'alphabet simple : « Été » s'affiche « Ete »
QString plain (const QString& text)
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c == '\n' || (c.unicode() >= 32 && c.unicode() < 127))
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += c == QChar (0x2019) ? QChar ('\'') : QChar ('?');
    return out;
}

// Coupe un texte en lignes de largeur maxi (mots entiers ; un mot trop long est coupe)
QStringList wrap (const QString& text, int width, int scale)
{
    QStringList lines;
    const auto fits = [&] (const QString& s) { return fc::Canvas::textWidth (s.toStdString(), scale) <= width; };
    for (const QString& para : plain (text).split ('\n'))
    {
        QString line;
        for (QString word : para.split (' ', Qt::SkipEmptyParts))
        {
            while (! fits (word))                    // mot plus long que la ligne
            {
                int n = word.size() - 1;
                while (n > 1 && ! fits (word.left (n)))
                    --n;
                if (! line.isEmpty())
                    lines << std::exchange (line, {});
                lines << word.left (n);
                word = word.mid (n);
            }
            const QString next = line.isEmpty() ? word : line + ' ' + word;
            if (fits (next))
                line = next;
            else
            {
                lines << line;
                line = word;
            }
        }
        lines << line;
    }
    while (! lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines;
}

QString sceneLabel (int i, const seq::Scene& s)
{
    return QString ("S%1 %2").arg (i + 1, 2, 10, QChar ('0')).arg (QString::fromStdString (s.name)).trimmed();
}
}

int MainWindow::notesShowOn()
{
    return std::clamp (QSettings().value ("notes/showOn", 2).toInt(), 0, 2);
}

QString MainWindow::notesKeyText() const
{
    static const char* roots[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto& k = state.groupKey[(size_t) state.group];
    QString scale;
    if (k.scale >= 0 && k.scale < (int) music::scales().size())
        scale = music::scales()[(size_t) k.scale].name;
    else if (k.scale < 0 && -k.scale - 1 < (int) music::customScales().size())
        scale = music::customScales()[(size_t) (-k.scale - 1)].name;
    return (QString (roots[std::clamp (k.root, 0, 11)]) + " " + scale).trimmed();
}

// ------------------------------------------------------------------------------ onglet Notes

QWidget* MainWindow::buildNotesTab()
{
    auto* page = new QWidget;
    page->setObjectName ("notesTab");
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (10, 8, 10, 8);
    col->setSpacing (6);
    // Quelle fiche : le projet, la scene en cours, le pattern du groupe choisi
    auto* top = new QHBoxLayout;
    auto* which = new QButtonGroup (page);
    QStringList names { tr ("Project"), tr ("Scene"), tr ("Pattern") };
    for (int k = 0; k < 3; ++k)
    {
        auto* b = new QPushButton (names[k]);
        b->setObjectName (QString ("notesSheet%1").arg (k));
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setChecked (k == 0);
        which->addButton (b, k);
        top->addWidget (b);
    }
    auto* target = new QLabel;
    target->setObjectName ("notesTarget");
    target->setStyleSheet ("color: #a8a8b4;");
    top->addWidget (target, 1);
    // N2 (3a) : taille du texte de la page : A- et A+, ou Cmd + molette ; gardee au lancement suivant
    auto* smaller = new QPushButton (QStringLiteral ("A-"));
    auto* bigger = new QPushButton (QStringLiteral ("A+"));
    smaller->setObjectName ("notesSmaller");
    bigger->setObjectName ("notesBigger");
    smaller->setToolTip (tr ("Smaller text (or Cmd + mouse wheel)"));
    bigger->setToolTip (tr ("Bigger text (or Cmd + mouse wheel)"));
    for (auto* b : { smaller, bigger })
    {
        b->setFocusPolicy (Qt::NoFocus);
        top->addWidget (b);
    }
    col->addLayout (top);

    // Fiche du projet : BPM, tonalite (ceux du projet, choix 2b), accords par partie
    auto* projectBox = new QWidget;
    auto* grid = new QGridLayout (projectBox);
    grid->setContentsMargins (0, 0, 0, 0);
    grid->setHorizontalSpacing (8);
    grid->setVerticalSpacing (4);
    auto* bpm = new QLabel;
    bpm->setObjectName ("notesBpm");
    auto* key = new QLabel;
    key->setObjectName ("notesKey");
    for (auto* l : { bpm, key })
        l->setToolTip (tr ("From the project: tempo, and the key of the chosen group (Keyboard tab)"));
    auto* info = new QHBoxLayout;
    info->addWidget (new QLabel (tr ("Tempo")));
    info->addSpacing (4);
    info->addWidget (bpm);
    info->addSpacing (16);
    info->addWidget (new QLabel (tr ("Key")));
    info->addSpacing (4);
    info->addWidget (key);
    info->addStretch (1);
    grid->addLayout (info, 0, 0, 1, 2);
    std::array<QLineEdit*, 5> chords {};
    for (int k = 0; k < 5; ++k)
    {
        chords[(size_t) k] = new QLineEdit;
        chords[(size_t) k]->setObjectName (QString ("notesChords%1").arg (k));
        grid->addWidget (new QLabel (tr (kParts[k])), k + 1, 0);
        grid->addWidget (chords[(size_t) k], k + 1, 1);
        connect (chords[(size_t) k], &QLineEdit::textEdited, page, [this, k] (const QString& t) { state.notes.chords[(size_t) k] = t; refreshMaschine(); });
    }
    grid->setColumnStretch (1, 1);
    col->addWidget (projectBox);

    auto* importantLabel = new QLabel (tr ("Important"));
    col->addWidget (importantLabel);
    auto* important = new QLineEdit;
    important->setObjectName ("notesImportant");
    important->setStyleSheet ("QLineEdit { background: #3a2c10; color: #f0c060; border: 1px solid #b08020; font-weight: bold; }");
    col->addWidget (important);
    col->addWidget (new QLabel (tr ("Notes")));
    auto* notes = new QPlainTextEdit;
    notes->setObjectName ("notesText");
    notes->setTabChangesFocus (true);
    notes->setMinimumHeight (60);
    col->addWidget (notes, 1);
    auto* none = new QLabel;
    none->setObjectName ("notesNone");
    none->setStyleSheet ("color: #a8a8b4;");
    col->addWidget (none);

    const auto resizeText = [page, notes, smaller, bigger] (int dir)
    {
        const int count = (int) std::size (kTextSizes);
        int at = 0;                                  // la plus proche de la taille gardee
        const int kept = QSettings().value ("notes/textSize", kTextSizes[0]).toInt();
        while (at + 1 < count && kTextSizes[at + 1] <= kept)
            ++at;
        at = std::clamp (at + dir, 0, count - 1);
        const int px = kTextSizes[at];
        if (dir != 0)
            QSettings().setValue ("notes/textSize", px);
        page->setStyleSheet (QString ("#notesTab QLabel, #notesTab QLineEdit, #notesTab QPlainTextEdit { font-size: %1px; } #notesTab #notesTarget { font-size: 13px; }").arg (px));
        notes->setMinimumHeight (std::max (60, px * 3));
        smaller->setEnabled (at > 0);
        bigger->setEnabled (at < count - 1);
    };
    resizeText (0);
    connect (smaller, &QPushButton::clicked, page, [resizeText] { resizeText (-1); });
    connect (bigger, &QPushButton::clicked, page, [resizeText] { resizeText (1); });
    auto* wheel = new TextWheel (page);
    wheel->step = resizeText;
    for (auto* w : page->findChildren<QWidget*>())   // les champs aussi (et l'interieur du champ Notes)
        w->installEventFilter (wheel);
    page->installEventFilter (wheel);

    // Ce que l'onglet modifie : ecrit tout de suite (le projet devient « modifie » par la comparaison habituelle)
    struct Target { int sheet = 0, group = -1, index = -1; bool operator== (const Target&) const = default; };
    auto shown = std::make_shared<Target>();
    const auto current = [this]
    {
        Target t { notesSheet, -1, -1 };
        if (notesSheet == 1)
        {
            const int s = sequencer.currentScene();
            t.index = s >= 0 && sequencer.scene (s).used ? s : -1;
        }
        else if (notesSheet == 2)
        {
            t.group = state.group;
            t.index = sequencer.currentPattern (state.group);
        }
        return t;
    };
    const auto writeMemo = [this, shown] (const std::function<void (seq::Memo&)>& change)
    {
        if (shown->sheet == 1 && shown->index >= 0)
        {
            seq::Scene s = sequencer.scene (shown->index);
            if (! s.used)
                return;
            change (s.memo);
            sequencer.setScene (shown->index, s);
        }
        else if (shown->sheet == 2 && shown->index >= 0)
        {
            seq::Memo m = sequencer.patternMemo (shown->group, shown->index);
            change (m);
            sequencer.setPatternMemo (shown->group, shown->index, m);
        }
        refreshMaschine();
    };
    connect (important, &QLineEdit::textEdited, page, [this, shown, writeMemo] (const QString& t)
    {
        if (shown->sheet == 0)
        {
            state.notes.important = t;
            refreshMaschine();
        }
        else
            writeMemo ([&t] (seq::Memo& m) { m.important = t.toStdString(); });
    });
    connect (notes, &QPlainTextEdit::textChanged, page, [this, shown, notes, writeMemo]
    {
        if (notes->property ("filling").toBool())
            return;
        const QString t = notes->toPlainText();
        if (shown->sheet == 0)
        {
            state.notes.notes = t;
            refreshMaschine();
        }
        else
            writeMemo ([&t] (seq::Memo& m) { m.notes = t.toStdString(); });
    });

    notesRefresh = [this, shown, current, projectBox, target, bpm, key, chords, important, notes, none, importantLabel] (bool all)
    {
        bpm->setText (tr ("%1 BPM").arg (bpmBox ? bpmBox->value() : 120));
        key->setText (QString ("%1  (%2 %3)").arg (notesKeyText(), tr ("group"), groupName (state.group)));
        const Target now = current();
        const bool moved = ! (now == *shown);
        *shown = now;
        projectBox->setVisible (now.sheet == 0);
        QString where, imp, text;
        bool usable = true;
        if (now.sheet == 0)
        {
            where = project.name.isEmpty() ? tr ("This project") : project.name;
            imp = state.notes.important;
            text = state.notes.notes;
            for (int k = 0; k < 5; ++k)
                if (all || moved || ! chords[(size_t) k]->hasFocus())
                    if (chords[(size_t) k]->text() != state.notes.chords[(size_t) k])
                        chords[(size_t) k]->setText (state.notes.chords[(size_t) k]);
        }
        else if (now.index < 0)
        {
            usable = false;
            where = tr ("No scene");
        }
        else
        {
            const seq::Memo m = now.sheet == 1 ? sequencer.scene (now.index).memo : sequencer.patternMemo (now.group, now.index);
            where = now.sheet == 1 ? sceneLabel (now.index, sequencer.scene (now.index))
                                   : QString ("%1 %2 %3").arg (groupName (now.group)).arg (now.index + 1, 2, 10, QChar ('0'))
                                         .arg (QString::fromStdString (sequencer.patternName (now.group, now.index))).trimmed();
            imp = QString::fromStdString (m.important);
            text = QString::fromStdString (m.notes);
        }
        target->setText (where);
        none->setText (usable ? QString() : tr ("Launch or choose a scene to write its memo."));
        none->setVisible (! usable);
        for (QWidget* w : std::initializer_list<QWidget*> { important, notes, importantLabel })
            w->setEnabled (usable);
        if (all || moved || ! important->hasFocus())
            if (important->text() != imp)
                important->setText (imp);
        if (all || moved || ! notes->hasFocus())
            if (notes->toPlainText() != text)
            {
                notes->setProperty ("filling", true);
                notes->setPlainText (text);
                notes->setProperty ("filling", false);
            }
    };
    connect (which, &QButtonGroup::idClicked, page, [this] (int k)
    {
        notesSheet = k;
        notesRefresh (true);
    });
    // La scene et le pattern en cours changent en jouant : l'onglet suit (et le tempo)
    auto* follow = new QTimer (page);
    connect (follow, &QTimer::timeout, page, [this, page]
    {
        if (page->isVisible())
            notesRefresh (false);
    });
    follow->start (300);
    return page;
}

// ------------------------------------------------------------------------------ Live Notes (N1)

void MainWindow::buildLiveNotes()
{
    notesView = new LiveNotes;
    notesView->playPause = [this] { playButton->click(); };   // comme le bouton du haut (decompte, rien a jouer...)
    liveNotesDock = makeDock (tr ("Live Notes"), "liveNotesDock", notesView);
    connect (transport, &Transport::row, notesView, [this] { refreshLiveNotes(); });
    connect (transport, &Transport::playingChanged, notesView, [this] { refreshLiveNotes(); });
    connect (liveNotesDock, &QDockWidget::visibilityChanged, notesView, [this] { refreshLiveNotes(); });
    auto* follow = new QTimer (notesView);           // a l'arret : scene choisie, notes ecrites, tempo, curseur du morceau
    connect (follow, &QTimer::timeout, notesView, [this] { refreshLiveNotes(); });
    follow->start (300);
}

void MainWindow::showLowDock (QDockWidget* dock)
{
    // Une disposition enregistree avant ne connait pas ce panneau : il se range avec Notes, sinon en bas
    if (! dock->isFloating() && ! dock->isVisible())
    {
        QDockWidget* with = nullptr;
        for (auto* d : { notesDock, arpDock, soundDock, keysTabDock })
            if (! with && d->isVisible() && ! d->isFloating())
                with = d;
        if (with)
            moveTab (with, dock);
        else
            addDockWidget (Qt::BottomDockWidgetArea, dock);
    }
    dock->show();
    dock->raise();
}

void MainWindow::showLiveNotes()
{
    showLowDock (liveNotesDock);
    liveKeys = true;                                 // N1a : les fleches tout de suite, sans clic dans la vue
    liveKeysFor = notesView;
    notesView->setFocus();
    refreshLiveNotes();
}

void MainWindow::liveKeysPress (QWidget* w, const QPoint& at)
{
    // Dans la vue (ou sa barre de titre), ou sur son onglet : elle prend les fleches. Barre du haut (Play, Stop, tempo...) et cadre
    // de la fenetre : rien ne change. Ailleurs : les fleches reprennent leur travail
    if (! liveNotesDock || w == this)
        return;
    if (auto* bar = qobject_cast<QTabBar*> (w); bar && bar->property ("dockTabs").toBool())
    {
        const int tab = bar->tabAt (at);
        if (tab < 0)
            return;
        const bool set = setlistDock && bar->tabText (tab) == setlistDock->windowTitle();   // SL1
        liveKeys = set || bar->tabText (tab) == liveNotesDock->windowTitle();
        liveKeysFor = set ? setlistView->notes : notesView;
        if (liveKeys)                                // une fois l'onglet devant : plus de champ de saisie actif ailleurs
            QTimer::singleShot (0, notesView, [this] { if (liveKeysOn()) liveKeysFor->setFocus(); });
        return;
    }
    for (QWidget* x = w; x && x != this; x = x->parentWidget())
        if (qobject_cast<QToolBar*> (x))
            return;
    const bool set = setlistDock && (w == setlistDock || setlistDock->isAncestorOf (w));   // SL1
    liveKeys = set || w == liveNotesDock || liveNotesDock->isAncestorOf (w);
    liveKeysFor = set ? setlistView->notes : notesView;
}

bool MainWindow::liveKeysOn() const
{
    return liveKeys && liveKeysFor && ! liveKeysFor->visibleRegion().isEmpty();
}

void MainWindow::refreshLiveNotes()
{
    if (! notesView || ! songView || ! songView->banner)
        return;
    const bool seen = ! notesView->visibleRegion().isEmpty(), set = setlistView && ! setlistView->visibleRegion().isEmpty();
    if (! seen && ! set)
        return;
    const LiveNotes::Now n = liveNotesNow();
    if (seen)
        notesView->setNow (n);
    if (set)                                         // SL1 : les memes notes dans la vue Setlist
        refreshSetlist (&n);
}

LiveNotes::Now MainWindow::liveNotesNow() const
{
    LiveNotes::Now n;
    if (! songView || ! songView->banner)
        return n;
    const auto title = [this] (int s)
    {
        const seq::Scene sc = sequencer.scene (s);
        return PatternBar::namesOnly && ! sc.name.empty() ? QString::fromStdString (sc.name) : sceneLabel (s, sc);
    };
    const auto color = [this] (int s)
    {
        const seq::Scene sc = sequencer.scene (s);
        return sc.used ? seq::sceneColor (s, sc.color) : QColor (150, 150, 162);
    };
    const auto song = sequencer.song();
    n.playing = transport->playing();
    n.key = notesKeyText();
    n.bpm = tr ("%1 BPM").arg (bpmBox ? bpmBox->value() : 120);
    int scene = sequencer.currentScene(), pattern = sequencer.currentPattern (state.group), next = -1;
    double whole = -1;
    if (sequencer.songMode() && ! song.empty())      // PLAY SONG : le bloc qui joue, ou celui du curseur
    {
        const auto at = static_cast<SongBanner*> (songView->banner)->now();
        const int count = (int) song.size();
        if (at.entry >= 0 && at.entry < count)
        {
            n.song = true;
            n.entry = at.entry;
            n.at = at.at;
            scene = song[(size_t) at.entry].scene;
            const seq::Scene sc = sequencer.scene (scene);
            if (! at.playing && sc.used && sc.pattern[(size_t) state.group] >= 0)   // a l'arret : le pattern qu'il jouera
                pattern = sc.pattern[(size_t) state.group];
            n.part = at.tail ? 0.999 : double (at.row) / at.rows;   // MA2 : l'audio seul : les notes restent a leur derniere ligne
            n.block = double (at.playing ? at.row + 1 : at.row) / at.rows;
            whole = at.total > 0 ? double (at.at) / at.total : 0;
            n.total = whole;
            const auto grid = sequencer.songBars();
            const int bar = grid.plain || at.entry >= (int) grid.meters.size() ? seq::kRowsPerBar : grid.steps (at.entry);
            n.bars = at.tail ? tr ("audio only") : tr ("bar %1 of %2").arg (at.row / bar + 1).arg ((int) std::ceil (at.rows / double (bar) - 0.001));
            n.time = songView->timeOf (at.at) + " / " + songView->timeOf (at.total);
            if (at.next >= 0 && at.next < count)
                next = song[(size_t) at.next].scene;
            else
                n.nextTitle = tr ("END");
        }
    }
    else
        next = sequencer.queuedScene();
    const NotesMemo m = notesMemoFor (scene, pattern, 0);   // la scene, sinon le pattern, sinon le projet
    const bool used = scene >= 0 && sequencer.scene (scene).used;
    n.title = used ? title (scene) : project.name.isEmpty() ? tr ("Live Notes") : project.name;
    n.color = used ? color (scene) : QColor (150, 150, 162);
    n.whole = m.where == "PROJECT";
    if (n.whole)
        n.part = whole;                              // les notes du projet durent tout le morceau, pas un bloc
    n.from = n.whole ? tr ("project notes") : m.where.startsWith ("PATTERN")
                 ? tr ("pattern %1").arg (QString ("%1 %2").arg (groupName (state.group)).arg (pattern + 1, 2, 10, QChar ('0'))) : QString();
    n.important = m.important.simplified();
    for (size_t k = 0; k < n.chords.size(); ++k)     // N3 (choix 2a) : toujours, meme si la scene a ses propres notes
        n.chords[k] = state.notes.chords[k].simplified();
    n.section = used ? LiveNotes::sectionOf (QString::fromStdString (sequencer.scene (scene).name)) : -1;
    if (n.section >= 0 && n.chords[(size_t) n.section].isEmpty())
        n.section = -1;                              // champ vide : aucun repere
    n.lines = m.notes.split ('\n');
    while (! n.lines.isEmpty() && n.lines.last().trimmed().isEmpty())
        n.lines.removeLast();
    while (! n.lines.isEmpty() && n.lines.first().trimmed().isEmpty())
        n.lines.removeFirst();
    if (next >= 0)
    {
        n.nextTitle = title (next);
        n.nextColor = color (next);
        n.nextImportant = QString::fromStdString (sequencer.scene (next).memo.important);
    }
    return n;
}

// ------------------------------------------------------------------------------ Maschine : bouton NOTES

void MainWindow::notesPressed()
{
    const int on = notesShowOn();
    if (on != 0 && notesDock)                        // App, ou Maschine and app : l'onglet devant
    {
        notesDock->show();
        notesDock->raise();
    }
    if (on == 1)
    {
        toast ("NOTES: in the app (Settings > General)");
        return;
    }
    if (maschineMode == ModeNotes)
        setMaschineMode (ModeNone, true);
    else
    {
        notesSource = notesScroll = 0;               // a chaque ouverture : auto (choix b3), debut des notes
        setMaschineMode (ModeNotes, true);
    }
}

MainWindow::NotesMemo MainWindow::notesMemoFor (int s, int p, int source) const
{
    // b3 : le memo de la scene s'il existe, sinon celui du pattern du groupe choisi ; sinon la fiche du projet
    const int g = state.group;
    const seq::Scene sc = s >= 0 ? sequencer.scene (s) : seq::Scene();
    const seq::Memo pm = sequencer.patternMemo (g, p);
    const auto make = [] (const QString& where, const seq::Memo& m)
    {
        return NotesMemo { where, QString::fromStdString (m.important), QString::fromStdString (m.notes) };
    };
    const QString sceneWhere = sc.used ? "SCENE " + sceneLabel (s, sc) : QString ("NO SCENE");
    const QString patWhere = QString ("PATTERN %1 %2").arg (groupName (g)).arg (p + 1, 2, 10, QChar ('0'));
    const NotesMemo project { "PROJECT", state.notes.important, state.notes.notes };
    switch (source)
    {
    case 1: return project;
    case 2: return sc.used ? make (sceneWhere, sc.memo) : NotesMemo { sceneWhere, {}, {} };
    case 3: return make (patWhere, pm);
    default: break;
    }
    if (sc.used && ! sc.memo.empty())
        return make (sceneWhere, sc.memo);
    if (! pm.empty())
        return make (patWhere, pm);
    return project;
}

bool MainWindow::notesModeButton (const QString& name)
{
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (name == "nav_up" || name == "nav_down")
        notesMove (name == "nav_down" ? 1 : -1);
    else if (name == "screen_8")
    {
        setMaschineMode (ModeNone, true);
        return true;
    }
    else if (name == "screen_5" || name == "screen_6" || name == "screen_7")
    {
        const int source = name == "screen_5" ? 1 : name == "screen_6" ? 2 : 3;
        notesSource = notesSource == source ? 0 : source;   // 2e appui : retour a auto
        notesScroll = 0;
        toast (notesSource == 0 ? QString ("NOTES: AUTO (scene, pattern, project)") : "NOTES: " + notesMemo().where);
    }
    refreshMaschine();
    return true;
}

void MainWindow::notesMove (int d)
{
    notesPart = std::clamp (notesPart + d, 0, 4);
    refreshMaschine();
}

bool MainWindow::notesKnob (int index, int delta)
{
    // RC4b4c : encodeurs de l'ecran droit : 5 la partie, 6 les notes ; 1-4 gardent leur travail
    if (maschineMode != ModeNotes || (index != 4 && index != 5))
        return false;
    notesKnobAcc += delta;
    const int n = notesKnobAcc / 12;
    notesKnobAcc %= 12;
    if (n && index == 4)
        notesMove (n);
    else if (n)
    {
        notesScroll = std::max (0, notesScroll + n);
        refreshMaschine();
    }
    return true;
}

void MainWindow::paintNotesLights (fc::Mk3Lights& l) const
{
    l.setButton ("notes", fc::Shade::Bright);
    l.setButton ("pattern", fc::Shade::Dim);
    l.setButton ("scene", fc::Shade::Dim);
    for (int k = 0; k < 3; ++k)
        l.setButton (QString ("screen_%1").arg (5 + k).toStdString(), notesSource == k + 1 ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_8", fc::Shade::Dim);
}

void MainWindow::paintNotesRight (fc::Canvas& c, const QColor& acc) const
{
    // RC4b4c : tout sur l'ecran droit (l'ecran gauche garde les pads, Keyboard, Chords ou STEP) :
    // bandeau, boutons, Important, les 5 parties (celle qu'on joue en double), 2 ou 3 lignes de notes
    const NotesMemo m = notesMemo();
    QString where = m.where == "PROJECT" ? QString ("NOTES") : m.where;
    const QString right = plain (notesKeyText()) + QString ("  %1 BPM").arg (bpmBox ? bpmBox->value() : 120);
    where = plain (where).left (std::max (6, 57 - (int) right.size() - 2));
    // RC5a1 : les 4 legendes dans le bandeau ; le titre, la tonalite et le tempo sur la ligne dessous
    statusLine (c, bar (c, where, right, { "PROJECT", "SCENE", "PATTERN", "CLOSE" }, notesSource > 0 ? 1 << (notesSource - 1) : 0, acc), where, right, 30);
    int y = 50;
    const QString imp = plain (m.important).simplified();
    if (! imp.isEmpty())                             // le point important : grand, sur fond ambre
    {
        const QStringList lines = wrap (imp, 456, 1);
        const bool large = fc::Canvas::textWidthLarge (imp.toStdString()) <= 456;
        const int h = large ? 26 : std::min<int> (2, lines.size()) * 16 + 4;
        c.fillRect (4, y, 472, h, fc::Rgb { 200, 140, 30 });
        if (large)
            c.textLarge (12, y + 1, imp.toStdString(), fc::Rgb { 26, 18, 4 });
        else
            for (int n = 0; n < std::min<int> (2, lines.size()); ++n)
                c.text (12, y + 2 + n * 16, (n == 1 && lines.size() > 2 ? lines[n] + " .." : lines[n]).toStdString(), fc::Rgb { 26, 18, 4 });
        y += h + 3;
    }
    for (int k = 0; k < 5; ++k)                      // les accords du projet, toujours
    {
        const bool on = k == notesPart;
        const int h = on ? 34 : 26;
        if (on)
            c.fillRect (4, y, 472, h, rgb (acc));
        c.text (10, y + (h - 16) / 2, QString (kParts[k]).toUpper().toStdString(), on ? fc::kBlack : kSoft);
        const QString chords = plain (state.notes.chords[(size_t) k]).simplified();
        const fc::Rgb ink = on ? fc::kBlack : fc::kWhite;
        const std::string t = chords.isEmpty() ? std::string ("-") : chords.toStdString();
        constexpr int x = 74, room = 480 - x - 6;
        if (chords.isEmpty())
            c.text (x, y + (h - 16) / 2, t, on ? fc::kBlack : kGrey);
        else if (on && fc::Canvas::textWidth (t, 2) <= room)
            c.text (x, y + 1, t, ink, 2);
        else if (fc::Canvas::textWidthLarge (t) <= room)
            c.textLarge (x, y + (h - 24) / 2, t, ink);
        else
            c.text (x, y + (h - 16) / 2, wrap (chords, room - 24, 1).value (0).toStdString() + (fc::Canvas::textWidth (t) > room ? " .." : ""), ink);
        y += h;
    }
    y += 3;
    const QStringList lines = wrap (m.notes, 464, 1);
    const int room = std::max (0, (272 - y) / 16);
    const int first = std::clamp (notesScroll, 0, std::max (0, (int) lines.size() - room));
    for (int n = 0; n < room && first + n < lines.size(); ++n)
    {
        const bool more = n == room - 1 && first + n + 1 < lines.size();
        c.text (8, y + n * 16, (more ? lines[first + n].left (54) + " .." : lines[first + n]).toStdString(), fc::Rgb { 200, 200, 208 });
    }
    if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s, en bas
    {
        c.fillRect (0, 250, 480, 22, fc::Rgb { 30, 30, 38 });
        c.text (8, 253, toastText.left (58).toStdString(), rgb (acc));
    }
}
