// Fuzzy John DAW Pulses — Transpose Notes (T1, 25/12) : la fenetre. Licence : GPLv3.
#include "transpose_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace
{
// Une note en toutes lettres (C2) ; 0 : toutes les notes bougent
class NoteBox : public QSpinBox
{
public:
    explicit NoteBox (int note)
    {
        setRange (0, 126);
        setSpecialValueText (QObject::tr ("-"));
        setValue (note);
        setFocusPolicy (Qt::StrongFocus);
    }
protected:
    QString textFromValue (int v) const override { return session::noteName (v); }
    int valueFromText (const QString& t) const override
    {
        for (int n = 1; n <= 126; ++n)
            if (session::noteName (n).compare (t.trimmed(), Qt::CaseInsensitive) == 0)
                return n;
        return t.trimmed() == specialValueText() ? 0 : value();
    }
    QValidator::State validate (QString&, int&) const override { return QValidator::Acceptable; }
    void wheelEvent (QWheelEvent* e) override { hasFocus() ? QSpinBox::wheelEvent (e) : e->ignore(); }   // la liste defile
};
}

bool TransposeDialog::movesByDefault (const session::State& st, int g, int s, const seq::NoteUse& use)
{
    if (st.followsPadShift (g, s))                   // plugin, instrument, synthe jouable, sortie MIDI
        return true;
    const bool sample = ! st.samples[(size_t) st.index (g, s)].isEmpty();
    // sample joue comme un instrument (au moins 3 hauteurs), hors d'un kit de batterie
    return sample && st.groupPads[(size_t) g].roleNames.isEmpty() && use.pitches >= 3;
}

bool TransposeDialog::movesNow (const session::State& st, int g, int s, const seq::NoteUse& use)
{
    const int kept = st.soundMoves[(size_t) st.index (g, s)];
    return kept == 0 ? movesByDefault (st, g, s, use) : kept == 1;
}

TransposeDialog::TransposeDialog (const seq::Sequencer& seqr, const session::State& st, const QList<int>& groups,
                                  std::function<QString (int, int)> name, QWidget* parent)
    : QDialog (parent), sequencer (seqr), state (st), nameOf (std::move (name))
{
    setWindowTitle (tr ("Transpose Notes"));
    for (int g = 0; g < session::kGroups; ++g)
    {
        use[(size_t) g] = sequencer.noteUse (g);
        for (int s = 1; s <= 16; ++s)
        {
            const size_t i = (size_t) state.index (g, s);
            moves[i] = movesNow (state, g, s, use[(size_t) g][(size_t) s - 1]);
            keep[i] = state.soundKeepBelow[i];
        }
    }
    setStyleSheet ("QPushButton:disabled { color: #55555f; background: #141418; }"
                   "QTableWidget::indicator, QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid #9a9aa6; border-radius: 3px; background: #141418; }"
                   "QTableWidget::indicator:checked, QCheckBox::indicator:checked { background: #fc8c28; border-color: #fc8c28; }"
                   "QCheckBox::indicator:disabled { border-color: #55555f; background: #26262e; }");
    auto* col = new QVBoxLayout (this);
    auto* intro = new QLabel (tr ("Moves the recorded notes in all the patterns of these groups."));
    col->addWidget (intro);

    auto* gr = new QHBoxLayout;
    gr->setSpacing (4);
    gr->addWidget (new QLabel (tr ("Groups")));
    for (int g = 0; g < session::kGroups; ++g)
    {
        auto* b = groupButtons[(size_t) g] = new QPushButton (session::groupName (g));
        b->setCheckable (true);
        b->setObjectName ("keys");
        b->setStyleSheet ("padding: 0px;");
        b->setFixedSize (32, 26);
        b->setAutoDefault (false);
        bool any = false;
        for (const auto& u : use[(size_t) g])
            any = any || u.notes > 0;
        b->setEnabled (any);
        b->setToolTip (any ? state.groupLabel[(size_t) g] : tr ("No notes in this group"));
        b->setChecked (any && groups.contains (g));
        gr->addWidget (b);
        connect (b, &QPushButton::toggled, this, [this] { if (! filling) fill(); });
    }
    all = new QPushButton (tr ("All"));
    all->setAutoDefault (false);
    gr->addWidget (all);
    gr->addStretch (1);
    col->addLayout (gr);
    connect (all, &QPushButton::clicked, this, [this]
    {
        filling = true;
        for (auto* b : groupButtons)
            b->setChecked (b->isEnabled());
        filling = false;
        fill();
    });

    auto* by = new QHBoxLayout;
    by->addWidget (new QLabel (tr ("Key")));
    static const QStringList names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    from = new QComboBox;
    to = new QComboBox;
    for (auto* b : { from, to })
    {
        b->addItems (names);
        b->setMinimumContentsLength (3);
        b->setMinimumWidth (b->fontMetrics().horizontalAdvance ("C#") + 52);
    }
    const int key = ((groups.isEmpty() ? 0 : state.groupKey[(size_t) groups.first()].root) % 12 + 12) % 12;
    from->setCurrentIndex (key);
    to->setCurrentIndex (key);
    by->addWidget (from);
    by->addWidget (new QLabel (tr ("to")));
    by->addWidget (to);
    by->addSpacing (16);
    by->addWidget (new QLabel (tr ("Semitones")));
    step = new QSpinBox;
    step->setRange (-48, 48);
    step->setMinimumWidth (70);
    by->addWidget (step);
    for (const int o : { -12, 12 })
    {
        auto* b = new QPushButton (o < 0 ? tr ("- Octave") : tr ("+ Octave"));
        b->setAutoDefault (false);
        connect (b, &QPushButton::clicked, this, [this, o] { step->setValue (step->value() + o); });
        by->addWidget (b);
    }
    by->addStretch (1);
    col->addLayout (by);
    connect (from, &QComboBox::activated, this, [this] { keyChanged(); });
    connect (to, &QComboBox::activated, this, [this] { keyChanged(); });
    connect (step, &QSpinBox::valueChanged, this, [this] (int v)
    {
        to->setCurrentIndex (((from->currentIndex() + v) % 12 + 12) % 12);
        refresh();
    });

    table = new QTableWidget (0, 4);
    table->setHorizontalHeaderLabels ({ tr ("Sound"), tr ("Notes"), tr ("From - to"), tr ("Keep below") });
    table->horizontalHeaderItem (3)->setToolTip (tr ("The notes below this one do not move: the function keys of some instruments\n"
                                                     "(slap, slide, mute...). Kept in the project for each sound."));
    table->verticalHeader()->hide();
    table->setSelectionMode (QAbstractItemView::NoSelection);
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode (0, QHeaderView::Stretch);
    for (int c = 1; c < 4; ++c)
        table->horizontalHeader()->setSectionResizeMode (c, QHeaderView::ResizeToContents);
    table->setMinimumHeight (260);
    col->addWidget (table, 1);
    connect (table, &QTableWidget::itemChanged, this, [this] (QTableWidgetItem* it)
    {
        if (filling || it->column() != 0)
            return;
        moves[(size_t) it->data (Qt::UserRole).toInt()] = it->checkState() == Qt::Checked;
        refresh();
    });
    auto* hint = new QLabel (tr ("Untick the drum kits played by a plugin (Kontakt...): the app cannot recognize them. "
                                 "Audio loops, Multi Audio, the notes of the pads and the chords written in the Notes tab do not change."));
    hint->setWordWrap (true);
    hint->setObjectName ("hint");
    col->addWidget (hint);
    root = new QCheckBox (tr ("The Root of these groups (Keyboard tab) follows"));
    root->setChecked (true);
    col->addWidget (root);
    info = new QLabel;
    info->setWordWrap (true);
    info->setMinimumHeight (2 * info->fontMetrics().lineSpacing());
    col->addWidget (info);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    ok = buttons->button (QDialogButtonBox::Ok);
    ok->setText (tr ("Transpose"));
    connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    col->addWidget (buttons);
    resize (720, 560);
    fill();
}

void TransposeDialog::keyChanged()
{
    // Au plus pres : de C vers G : 5 vers le bas, pas 7 vers le haut (les boutons Octave font le reste)
    int d = ((to->currentIndex() - from->currentIndex()) % 12 + 12) % 12;
    if (d > 6)
        d -= 12;
    if (step->value() == d)
        refresh();
    else
        step->setValue (d);
}

void TransposeDialog::fill()
{
    filling = true;
    table->setRowCount (0);
    for (int g = 0; g < session::kGroups; ++g)
        for (int s = 1; s <= 16 && groupButtons[(size_t) g]->isChecked(); ++s)
        {
            const seq::NoteUse& u = use[(size_t) g][(size_t) s - 1];
            if (u.notes == 0)
                continue;
            const int r = table->rowCount(), i = state.index (g, s);
            table->insertRow (r);
            auto* name = new QTableWidgetItem (QString ("%1 %2  %3").arg (session::groupName (g)).arg (s, 2, 10, QChar ('0')).arg (nameOf (g, s)));
            name->setData (Qt::UserRole, i);
            name->setFlags (Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            name->setCheckState (moves[(size_t) i] ? Qt::Checked : Qt::Unchecked);
            table->setItem (r, 0, name);
            table->setItem (r, 1, new QTableWidgetItem (QString::number (u.notes)));
            table->setItem (r, 2, new QTableWidgetItem (u.low == u.high ? session::noteName (u.low) : session::noteName (u.low) + " - " + session::noteName (u.high)));
            auto* box = new NoteBox (keep[(size_t) i]);
            box->setToolTip (table->horizontalHeaderItem (3)->toolTip());
            box->setMinimumWidth (84);
            connect (box, &QSpinBox::valueChanged, this, [this, i] (int v) { keep[(size_t) i] = v; refresh(); });
            table->setCellWidget (r, 3, box);
        }
    filling = false;
    refresh();
}

TransposePlan TransposeDialog::plan() const
{
    TransposePlan p;
    p.step = step->value();
    for (int g = 0; g < session::kGroups; ++g)
        if (groupButtons[(size_t) g]->isChecked())
        {
            p.groups << g;
            for (int s = 1; s <= 16; ++s)
                p.moves[(size_t) state.index (g, s)] = moves[(size_t) state.index (g, s)] && use[(size_t) g][(size_t) s - 1].notes > 0;
        }
    p.keepBelow = keep;
    p.root = root->isChecked();
    return p;
}

void TransposeDialog::refresh()
{
    const TransposePlan p = plan();
    root->setEnabled (p.step % 12 != 0);
    seq::NoteShift shift;
    shift.step = p.step;
    for (size_t i = 0; i < shift.from.size(); ++i)
        if (p.moves[i])
            shift.from[i] = shift.floor[i] = p.keepBelow[i];
    const seq::ShiftCheck c = sequencer.checkShift (shift);
    QString text;
    if (c.track >= 0)                                // une note ne peut pas bouger : rien ne bougera
    {
        const int g = c.track / 16, s = c.track % 16 + 1;
        const QString who = QString ("%1 %2 %3").arg (session::groupName (g)).arg (s, 2, 10, QChar ('0')).arg (nameOf (g, s));
        const int target = c.note + p.step;
        text = target < 0 || target > 127 ? tr ("Not possible: %1 of %2 would leave the keyboard. Untick this sound, or choose another octave.").arg (session::noteName (c.note), who)
                                          : tr ("Not possible: %1 of %2 would go into its function keys (below %3). Choose another octave.")
                                                .arg (session::noteName (c.note), who, session::noteName (p.keepBelow[(size_t) c.track]));
    }
    else if (p.step == 0)
        text = tr ("Choose the new key, or a number of semitones.");
    else
        text = c.notes == 0 ? tr ("No note to move.") : tr ("%1 note(s) will move by %2%3 semitone(s). Undo puts everything back.").arg (c.notes).arg (p.step > 0 ? "+" : "").arg (p.step);
    info->setStyleSheet (c.track >= 0 ? "color: #ff8a70; font-weight: bold;" : "");
    info->setText (text);
    ok->setEnabled (c.track < 0 && c.notes > 0 && p.step != 0);
}
