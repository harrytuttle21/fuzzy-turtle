// Fuzzy VJing Player — voir midi_dialog.h. Licence : GPLv3.
#include "midi_dialog.h"
#include "vj_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <fuzzy/look.h>

namespace T = fuzzy::theme;

static QLabel* title (const QString& text)
{
    auto* l = new QLabel (text);
    l->setStyleSheet ("font-size: 15px; font-weight: 600;");
    return l;
}
static QLabel* note (int width, const QString& text = {})
{
    auto* l = new QLabel (text);
    l->setWordWrap (true);
    l->setFixedWidth (width);
    T::dress (l, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    return l;
}

struct NoteBox : QSpinBox                             // « 36 (C1) »
{
    NoteBox() { setRange (0, 112); }
    QString textFromValue (int n) const override { return QString ("%1 (%2)").arg (n).arg (midi::nameOfNote (n)); }
    int valueFromText (const QString& t) const override { return t.section (' ', 0, 0).toInt(); }
    QValidator::State validate (QString&, int&) const override { return QValidator::Acceptable; }
};

MidiDialog::MidiDialog (VjWindow& window) : QDialog (&window), w (window)
{
    setWindowTitle (tr ("MIDI settings"));
    const int width = 560;
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (24, 22, 24, 20);
    col->setSpacing (10);
    col->setSizeConstraint (QLayout::SetFixedSize);

    col->addWidget (title (tr ("Devices the app listens to")));
    rows = new QVBoxLayout;
    rows->setSpacing (6);
    col->addLayout (rows);
    none = note (width, tr ("No MIDI device found. Plug one in: it appears here."));
    col->addWidget (none);
    last = note (width, tr ("Nothing received yet"));
    last->setMinimumHeight (34);
    last->setAlignment (Qt::AlignTop);
    col->addWidget (last);

    col->addWidget (title (tr ("Clips")));
    auto* line = new QHBoxLayout;
    line->setSpacing (10);
    notes = new QCheckBox (tr ("The 16 clips on 16 keys in a row, from key"));
    first = new NoteBox;
    first->setFixedWidth (92);
    first->setButtonSymbols (QAbstractSpinBox::NoButtons);           // au clavier, ou a la molette
    first->setAccessibleName (tr ("First key"));
    line->addWidget (notes);
    line->addWidget (first);
    line->addStretch (1);
    col->addLayout (line);
    notes->setChecked (w.midiMap.notes);
    first->setValue (w.midiMap.first);
    first->setEnabled (w.midiMap.notes);
    connect (notes, &QCheckBox::toggled, this, [this] (bool on) { w.midiMap.notes = on; w.midiMap.save(); first->setEnabled (on); });
    connect (first, &QSpinBox::valueChanged, this, [this] (int n) { w.midiMap.first = n; w.midiMap.save(); });
    col->addWidget (note (width, tr ("They play the 16 places of the bank you see, like the computer keyboard. Uncheck to use only what you learned.")));
    auto* second = new QHBoxLayout;
    second->setSpacing (10);
    group = new QCheckBox (tr ("The 16 pads of a DAW Pulses group, on"));
    channel = new QComboBox;
    channel->addItem (tr ("all channels"));
    for (int c = 1; c <= 16; ++c) channel->addItem (tr ("channel %1").arg (c));
    channel->setAccessibleName (tr ("Channel of the group"));
    second->addWidget (group);
    second->addWidget (channel);
    second->addStretch (1);
    col->addLayout (second);
    group->setChecked (w.midiMap.group);
    channel->setCurrentIndex (w.midiMap.groupChannel);
    channel->setEnabled (w.midiMap.group);
    connect (group, &QCheckBox::toggled, this, [this] (bool on) { w.midiMap.group = on; w.midiMap.save(); channel->setEnabled (on); });
    connect (channel, &QComboBox::currentIndexChanged, this, [this] (int c) { w.midiMap.groupChannel = c; w.midiMap.save(); });
    col->addWidget (note (width, tr ("Its pads and its patterns play the clips. In DAW Pulses: Settings, MIDI, Output “Fuzzy (virtual)”; the group on a MIDI channel, with “Drums” checked. Then check “Fuzzy” at the top of this window.")));

    col->addWidget (title (tr ("Tempo")));
    clock = new QCheckBox (tr ("Follow the tempo of a device (MIDI Clock)"));
    connect (clock, &QCheckBox::clicked, this, [this] (bool on) { w.setSource (on ? Engine::Midi : Engine::Own); });
    col->addWidget (clock);
    clockInfo = note (width);
    clockInfo->setMinimumHeight (34);
    clockInfo->setAlignment (Qt::AlignTop);
    col->addWidget (clockInfo);
    auto* tick = new QTimer (this);
    connect (tick, &QTimer::timeout, this, [this] { if (isVisible()) showClock(); });
    tick->start (300);

    col->addWidget (title (tr ("Learned controls")));
    learned = new QListWidget;
    learned->setFixedSize (width, 130);
    learned->setSelectionMode (QAbstractItemView::ExtendedSelection);
    T::dress (learned, []
    {
        return QString ("QListWidget { background: %1; border: 1px solid %4; border-radius: 6px; padding: 4px; font-size: 13px; } QListWidget::item { padding: 5px; } QListWidget::item:selected { background: %2; color: %3; }")
            .arg (T::css (T::panel), T::css (T::orange), T::css (T::onOrange), T::css (T::edge));
    });
    col->addWidget (learned);
    auto* row = new QHBoxLayout;
    row->setSpacing (10);
    learn = new QPushButton (tr ("Learn…"));
    forget = new QPushButton (tr ("Forget"));
    forgetAll = new QPushButton (tr ("Forget all…"));
    auto* done = new QPushButton (tr ("Done"));
    done->setDefault (true);
    done->setProperty ("main", true);
    for (auto* b : { learn, forget, forgetAll }) { b->setAutoDefault (false); row->addWidget (b); }
    row->addStretch (1);
    row->addWidget (done);
    col->addLayout (row);
    connect (done, &QPushButton::clicked, this, &QDialog::accept);
    connect (learn, &QPushButton::clicked, this, [this] { w.setLearning (true); if (w.isLearning()) accept(); });
    connect (forget, &QPushButton::clicked, this, [this]
    {
        for (const auto* i : learned->selectedItems()) w.midiMap.forget (i->data (Qt::UserRole).toString());
        w.midiMap.save();
        listLearned();
    });
    connect (forgetAll, &QPushButton::clicked, this, [this]
    {
        if (! w.ask (tr ("Forget all the learned controls?"), tr ("Forget"))) return;
        w.midiMap.clear();
        w.midiMap.save();
        listLearned();
    });
    connect (learned, &QListWidget::itemSelectionChanged, this, [this] { forget->setEnabled (! learned->selectedItems().isEmpty()); });
    connect (&w.midiIn, &midi::Input::devicesChanged, this, &MidiDialog::listDevices);
    listDevices();
    listLearned();
    showClock();
}
void MidiDialog::listDevices()
{
    const QStringList there = w.midiIn.present(), chosen = w.midiIn.listened();
    QStringList all = there;
    for (const QString& c : chosen) if (! all.contains (c)) all << c;
    for (auto* c : devices) { rows->removeWidget (c); c->hide(); c->deleteLater(); }
    devices.clear();
    for (const QString& name : all)
    {
        auto* c = new QCheckBox (there.contains (name) ? name : (midi::Map::isPulses (name) ? tr ("%1 (DAW Pulses is not sending)") : tr ("%1 (not plugged in)")).arg (name));
        if (midi::Map::isPulses (name) && there.contains (name)) c->setText (tr ("%1 (DAW Pulses)").arg (name));
        c->setChecked (chosen.contains (name));
        connect (c, &QCheckBox::toggled, this, [this, name] (bool on)
        {
            QStringList l = w.midiIn.listened();
            l.removeAll (name);
            if (on) l << name;
            QMetaObject::invokeMethod (&w.midiIn, [in = &w.midiIn, l] { in->setListened (l); }, Qt::QueuedConnection);      // la liste est refaite : pas pendant le clic
        });
        rows->addWidget (c);
        devices << c;
    }
    none->setVisible (all.isEmpty());
}
void MidiDialog::showClock()                          // meme sans le suivre : de quoi verifier que l'horloge arrive
{
    clock->setChecked (w.isFollowing() && ! w.onLink());
    const auto f = w.engine.heardClock();
    const QString who = midi::Map::isPulses (f.from) ? "DAW Pulses" : f.from;
    const QString t = f.locked ? tr ("Clock received from %1: %2 BPM").arg (who).arg (f.bpm, 0, 'f', 1) : tr ("No clock received. In DAW Pulses: Settings, MIDI, Clock “Send”. Then check “Fuzzy” at the top of this window.");
    if (clockInfo->text() != t) clockInfo->setText (t);
}
void MidiDialog::listLearned()
{
    notes->setChecked (w.midiMap.notes);
    first->setValue (w.midiMap.first);
    learned->clear();
    QList<std::pair<int, QString>> l;
    const auto& all = w.midiMap.all();
    const auto& order = VjWindow::commands();
    for (auto it = all.begin(); it != all.end(); ++it)
    {
        int at = 0;
        while (at < order.size() && order[at].id != *it) ++at;
        l << std::pair (at, it.key());
    }
    std::sort (l.begin(), l.end());
    for (const auto& [at, key] : l)
    {
        auto* i = new QListWidgetItem (VjWindow::nameOf (all[key]) + "  ←  " + midi::nameOfKey (key), learned);
        i->setData (Qt::UserRole, key);
    }
    forget->setEnabled (false);
    forgetAll->setEnabled (! l.isEmpty());
}
void MidiDialog::heard (const midi::Message& m, const QString& does)
{
    const QString value = m.isKnob() ? tr (", %1%").arg (qRound (m.value * 100)) : m.down ? QString() : tr (", released");
    last->setText (tr ("Received: %1%2").arg (midi::nameOfKey (m.key()), value) + "\n" + (does.isEmpty() ? tr ("It does nothing yet") : tr ("It controls: %1").arg (VjWindow::nameOf (does))));
}

// ------------------------------------------------------------------------------------------------ le voile
LearnOverlay::LearnOverlay (VjWindow& window, QWidget* page) : QWidget (page), w (window) { setCursor (Qt::PointingHandCursor); }
void LearnOverlay::paintEvent (QPaintEvent*)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.fillRect (rect(), QColor (0, 0, 0, 90));
    QFont f = font();
    f.setPixelSize (11);
    f.setWeight (QFont::Bold);
    p.setFont (f);
    for (const auto& [r, id] : w.learnTargets (this))
    {
        const QString key = w.midiMap.keyOf (id);
        const bool on = id == w.picked();
        const QRectF z = QRectF (r).adjusted (-1, -1, 1, 1);
        p.setPen (QPen (on || ! key.isEmpty() ? T::orange : QColor (T::pick ({ 200, 200, 215 }, T::text, T::text)), on ? 3 : 1.5, on || ! key.isEmpty() ? Qt::SolidLine : Qt::DashLine));
        p.setBrush (on ? QColor (255, 102, 0, 90) : Qt::transparent);
        p.drawRoundedRect (z, 6, 6);
        // Un clip pas appris garde sa note reglee d'avance : en gris
        const bool ready = key.isEmpty() && w.midiMap.notes && id.startsWith ("clip");
        if ((key.isEmpty() && ! ready) || on) continue;
        const QString kind = ready ? QString ("N") : key.section ('|', -3, -3);
        const int n = ready ? w.midiMap.first + id.mid (4).toInt() - 1 : key.section ('|', -1).toInt();
        const QString t = kind == "N" ? midi::nameOfNote (n) : kind == "C" ? QString ("CC%1").arg (n) : kind == "B" ? QString ("PB") : QString ("PC%1").arg (n + 1);
        const int wide = p.fontMetrics().horizontalAdvance (t) + 10;
        const QRectF tag (z.right() - wide, z.top(), wide, 16);
        p.setPen (Qt::NoPen);
        p.setBrush (ready ? T::soft : T::orange);
        p.drawRoundedRect (tag, 4, 4);
        p.setPen (ready ? T::bar : T::onOrange);
        p.drawText (tag, Qt::AlignCenter, t);
    }
}
void LearnOverlay::mousePressEvent (QMouseEvent* e)
{
    const QPoint at = e->position().toPoint();
    for (const auto& [r, id] : w.learnTargets (this)) if (r.contains (at)) return w.pick (id);
    if (elsewhere) elsewhere (at);
}
