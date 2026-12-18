// Fuzzy John DAW Pulses — fenetre principale : fiche du projet et memo de jeu (RC4b4).
// Onglet Notes : la fiche du projet (BPM et tonalite du projet, accords par partie, point important, notes),
// et le memo de la scene ou du pattern en cours (point important, notes). Bouton NOTES de la Maschine :
// ecran gauche la fiche, ecran droit le memo (celui de la scene s'il existe, sinon celui du pattern, sinon
// celui du projet). Licence : GPLv3.
#include "maschine_draw.h"

#include <QButtonGroup>
#include <QPlainTextEdit>

using namespace maschinedraw;

namespace
{
const char* const kParts[5] { "Intro", "Verse", "Chorus", "Bridge", "Outro" };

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
        chords[(size_t) k]->setPlaceholderText (k == 0 ? tr ("Am  F  C  G") : QString());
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
    important->setPlaceholderText (tr ("Bell sample on pad A 12 at bar 17 of the chorus"));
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
        notesSource = 0;                             // a chaque ouverture : auto (choix b3)
        setMaschineMode (ModeNotes, true);
    }
}

MainWindow::NotesMemo MainWindow::notesMemo() const
{
    // b3 : le memo de la scene s'il existe, sinon celui du pattern du groupe choisi ; sinon la fiche du projet
    const int s = sequencer.currentScene(), g = state.group, p = sequencer.currentPattern (g);
    const seq::Scene sc = s >= 0 ? sequencer.scene (s) : seq::Scene();
    const seq::Memo pm = sequencer.patternMemo (g, p);
    const auto make = [] (const QString& where, const seq::Memo& m)
    {
        return NotesMemo { where, QString::fromStdString (m.important), QString::fromStdString (m.notes) };
    };
    const QString sceneWhere = sc.used ? "SCENE " + sceneLabel (s, sc) : QString ("NO SCENE");
    const QString patWhere = QString ("PATTERN %1 %2").arg (groupName (g)).arg (p + 1, 2, 10, QChar ('0'));
    const NotesMemo project { "PROJECT", state.notes.important, state.notes.notes };
    switch (notesSource)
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
    if (maschineMode != ModeNotes)
        return false;
    if (index == 0)                                  // encodeur 1 : la partie ; les autres : rien
    {
        notesKnobAcc += delta;
        const int n = notesKnobAcc / 12;
        notesKnobAcc %= 12;
        if (n)
            notesMove (n);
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

void MainWindow::paintNotesLeft (fc::Canvas& c, const QColor& acc) const
{
    header (c, "NOTES  " + plain (project.name).left (24), QString ("%1 BPM").arg (bpmBox ? bpmBox->value() : 120), acc);
    c.text (12, 34, "KEY", kSoft);
    c.text (60, 34, plain (notesKeyText()).toStdString(), fc::kWhite);
    const std::string grp = QString ("group %1").arg (groupName (state.group)).toStdString();
    c.text (468 - fc::Canvas::textWidth (grp), 34, grp, kSoft);
    for (int k = 0; k < 5; ++k)
    {
        const int y = 56 + k * 34;
        const bool on = k == notesPart;
        if (on)
            c.fillRect (4, y - 3, 472, 30, rgb (acc));
        const fc::Rgb ink = on ? fc::kBlack : fc::kWhite;
        c.text (12, y + 6, QString (kParts[k]).toUpper().toStdString(), on ? fc::kBlack : kSoft);
        QString chords = plain (state.notes.chords[(size_t) k]).simplified();
        if (chords.isEmpty())
        {
            c.text (100, y + 6, "-", on ? fc::kBlack : kGrey);
            continue;
        }
        const int scale = fc::Canvas::textWidth (chords.toStdString(), 2) <= 366 ? 2 : 1;   // gros si ca tient
        const QStringList lines = wrap (chords, 366, 1);
        if (scale == 2)
            c.text (100, y, chords.toStdString(), ink, 2);
        else
            for (int n = 0; n < std::min<int> (2, lines.size()); ++n)
                c.text (100, y + n * 13, (n == 1 && lines.size() > 2 ? lines[n] + " .." : lines[n]).toStdString(), ink);
    }
    c.text (8, 234, "4D wheel / up, down / encoder 1: the part you play", kSoft);
    c.text (8, 252, "Write the notes in the app: Notes tab", kSoft);
}

void MainWindow::paintNotesRight (fc::Canvas& c, const QColor& acc) const
{
    const NotesMemo m = notesMemo();
    header (c, plain (m.where).left (30), notesSource == 0 ? "AUTO" : "", acc);
    softKeys (c, { "PROJECT", "SCENE", "PATTERN", "CLOSE" }, notesSource > 0 ? 1 << (notesSource - 1) : 0, acc);
    int y = 54;
    if (! m.important.trimmed().isEmpty())           // le point important : gros, sur fond ambre
    {
        QStringList lines = wrap (m.important, 448, 2);
        int scale = 2;
        if (lines.size() > 2)
        {
            lines = wrap (m.important, 448, 1);
            scale = 1;
        }
        lines = lines.mid (0, scale == 2 ? 2 : 4);
        const int lh = scale == 2 ? 24 : 13, h = (int) lines.size() * lh + 10;
        c.fillRect (8, y, 464, h, fc::Rgb { 200, 140, 30 });
        for (int n = 0; n < lines.size(); ++n)
            c.text (16, y + 5 + n * lh, lines[n].toStdString(), fc::Rgb { 26, 18, 4 }, scale);
        y += h + 8;
    }
    const QStringList lines = wrap (m.notes, 456, 1);
    const int room = (240 - y) / 15;
    for (int n = 0; n < std::min<int> (room, lines.size()); ++n)
        c.text (12, y + n * 15, (n == room - 1 && lines.size() > room ? lines[n] + " .." : lines[n]).toStdString(), fc::kWhite);
    if (m.important.trimmed().isEmpty() && m.notes.trimmed().isEmpty())
        c.text (12, y, notesSource == 2 && m.where == "NO SCENE" ? "No scene is playing." : "Nothing written here yet.", kSoft);
    if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s
    {
        c.fillRect (0, 244, 480, 28, fc::Rgb { 30, 30, 38 });
        c.text (8, 250, toastText.left (58).toStdString(), rgb (acc));
    }
    else
        c.text (8, 252, "PROJECT / SCENE / PATTERN: show it (again: AUTO)", kSoft);
}
