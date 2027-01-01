// Fuzzy Quick Audio Editor — choisir un effet, regler la liste des plugins (voir plugin_panel.h). Licence : GPLv3.
#include "plugin_panel.h"
#include "export_dialog.h"
#include "fx_panel.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDateTime>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>
#include <fuzzy/look.h>

#include <cmath>

namespace T = fuzzy::theme;

namespace
{
constexpr int kStar = 34;                             // la place de l'etoile, a gauche
enum Role { maker = Qt::UserRole, format, liked, starred };                             // starred : cette ligne a une etoile

class Row : public QStyledItemDelegate                // etoile, nom, marque, format
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint (const QStyleOptionViewItem&, const QModelIndex&) const override { return { 100, 34 }; }
    void paint (QPainter* g, const QStyleOptionViewItem& o, const QModelIndex& i) const override
    {
        g->save();
        g->setRenderHint (QPainter::Antialiasing);
        const QRect r = o.rect;
        if (o.state & (QStyle::State_Selected | QStyle::State_MouseOver))
        {
            g->setPen (Qt::NoPen);
            g->setBrush (o.state & QStyle::State_Selected ? T::buttonOver : T::button);
            g->drawRoundedRect (r, 6, 6);
        }
        const bool star = i.data (starred).toBool();
        if (star)
        {
            QPainterPath p;
            const QPointF c (r.left() + 18, r.center().y() + 1);
            for (int k = 0; k < 10; ++k)
            {
                const double a = -M_PI / 2 + k * M_PI / 5, far = k % 2 == 0 ? 7.5 : 3.3;
                const QPointF at = c + QPointF (far * std::cos (a), far * std::sin (a));
                k == 0 ? p.moveTo (at) : p.lineTo (at);
            }
            p.closeSubpath();
            const bool on = i.data (liked).toBool();
            g->setPen (QPen (on ? T::orange : T::dim, 1.4));
            g->setBrush (on ? QBrush (T::orange) : QBrush (Qt::NoBrush));
            g->drawPath (p);
        }
        QFont f = o.font;
        f.setPixelSize (12);
        const QFontMetrics small (f);
        const QString m = i.data (maker).toString();
        const int right = r.right() - 10, side = m.isEmpty() ? 0 : std::min (small.horizontalAdvance (m), 130) + 12;
        g->setFont (f);
        g->setPen (T::soft);
        g->drawText (QRect (right - 36, r.top(), 36, r.height()), Qt::AlignRight | Qt::AlignVCenter, i.data (format).toString());
        if (side > 0) g->drawText (QRect (right - 46 - side, r.top(), side, r.height()), Qt::AlignRight | Qt::AlignVCenter, small.elidedText (m, Qt::ElideRight, 130));
        f.setPixelSize (14);
        f.setWeight (QFont::DemiBold);
        g->setFont (f);
        g->setPen (T::text);
        const int left = r.left() + (star ? kStar : 12);
        g->drawText (QRect (left, r.top(), right - 56 - side - left, r.height()), Qt::AlignVCenter, QFontMetrics (f).elidedText (i.data (Qt::DisplayRole).toString(), Qt::ElideRight, right - 56 - side - left));
        g->restore();
    }
};
QLabel* words (QWidget* parent, const QString& t = {})
{
    auto* l = new QLabel (t, parent);
    T::dress (l, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    return l;
}
}

PluginPicker::PluginPicker (plugins::Search& s, QWidget* parent) : QFrame (parent, Qt::Popup), searching (s)
{
    setObjectName ("popup");
    setFixedWidth (400);
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (14, 14, 14, 12);
    col->setSpacing (10);
    col->addWidget (segments ({ tr ("Fuzzy"), tr ("Plugins"), tr ("Favorites") }, tabs, this), 0, Qt::AlignLeft);
    search = new QLineEdit (this);
    search->setPlaceholderText (tr ("Search"));
    search->installEventFilter (this);
    col->addWidget (search);
    list = new QListWidget (this);
    list->setItemDelegate (new Row (list));
    list->setMouseTracking (true);
    list->setFocusPolicy (Qt::NoFocus);
    list->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode (QAbstractItemView::ScrollPerPixel);
    list->setFixedHeight (34 * 8);
    T::dress (list, [] { return QString ("QListWidget { background: transparent; border: none; } QListWidget::item { border: none; }"); });
    list->viewport()->installEventFilter (this);
    col->addWidget (list);
    auto* foot = new QHBoxLayout;
    from = words (this);
    from->setWordWrap (true);
    foot->addWidget (from, 1);
    find = new QPushButton (tr ("Search Now"), this);
    settings = new QPushButton (tr ("Plugin Settings…"), this);
    for (auto* b : { find, settings }) { b->setObjectName ("small"); b->setFixedHeight (30); b->setAutoDefault (false); foot->addWidget (b); }
    col->addLayout (foot);
    connect (tabs, &QButtonGroup::idClicked, this, [this] (int n) { showTab (n); });
    connect (search, &QLineEdit::textChanged, this, &PluginPicker::filter);
    connect (search, &QLineEdit::returnPressed, this, [this] { if (list->currentRow() >= 0) choose (list->currentRow()); });
    connect (find, &QPushButton::clicked, this, [this] { searching.start(); fill(); });
    connect (settings, &QPushButton::clicked, this, [this] { hide(); emit settingsWanted(); });
    connect (&searching, &plugins::Search::progress, this, [this] { if (isVisible()) fill(); });
    connect (&searching, &plugins::Search::done, this, [this] { if (isVisible()) fill(); });
}
void PluginPicker::open (QWidget* near)
{
    search->clear();
    showTab (std::clamp (QSettings().value ("plugins/tab").toInt(), 0, 2));
    adjustSize();
    QPoint at = near->mapToGlobal (QPoint (near->width() + 8, near->height() / 2 - height() / 2));
    const QRect room = near->screen()->availableGeometry();
    at.setY (std::clamp (at.y(), room.top() + 8, std::max (room.top() + 8, room.bottom() - height() - 8)));
    at.setX (std::min (at.x(), room.right() - width() - 8));
    move (at);
    show();
    search->setFocus();
}
void PluginPicker::showTab (int n)
{
    tabs->button (n)->setChecked (true);
    QSettings().setValue ("plugins/tab", n);
    if (n != fuzzy && ! plugins::known() && plugins::inUse() == plugins::own && ! searching.running()) searching.start();       // la premiere fois
    fill();
    search->setFocus();
}
void PluginPicker::fill()
{
    const int tab = tabs->checkedId();
    list->clear();
    shown.clear();
    const auto add = [&] (const QString& n, const QString& m, const QString& f, bool star, bool on)
    {
        auto* i = new QListWidgetItem (n, list);
        i->setData (maker, m);
        i->setData (format, f);
        i->setData (starred, star);
        i->setData (liked, on);
    };
    if (tab == fuzzy)
        for (const std::string& kind : fuzzyEffects()) { add (effectName (kind), {}, {}, false, false); shown.push_back ({ QString::fromStdString (kind), {}, {}, {}, {}, false }); }
    else
        for (const plugins::Info& p : plugins::usable())
        {
            const bool on = plugins::has (plugins::kFavorites, p.key());
            if (tab == favorites && ! on) continue;
            add (p.name, p.maker, p.short_(), true, on);
            shown.push_back (p);
        }
    const bool daw = plugins::inUse() == plugins::daw;
    find->setVisible (tab == others && shown.empty() && ! daw && ! searching.running());
    from->setText (tab == fuzzy ? tr ("Made for this app: always there")
                 : searching.running() ? fontMetrics().elidedText (searching.now(), Qt::ElideRight, 230)
                 : tab == favorites && shown.empty() ? tr ("Click a star in Plugins to find it here")
                 : shown.empty() ? (daw ? tr ("DAW Pulses has found no effect") : tr ("No effect found"))
                 : daw ? tr ("%1 effects · list of DAW Pulses").arg (shown.size()) : tr ("%1 effects · own search").arg (shown.size()));
    filter();
}
void PluginPicker::filter()
{
    const QStringList parts = search->text().split (' ', Qt::SkipEmptyParts);
    int first = -1;
    for (int i = 0; i < list->count(); ++i)
    {
        auto* x = list->item (i);
        const QString all = x->text() + " " + x->data (maker).toString();
        const bool seen = std::all_of (parts.begin(), parts.end(), [&] (const QString& p) { return all.contains (p, Qt::CaseInsensitive); });
        x->setHidden (! seen);
        if (seen && first < 0) first = i;
    }
    list->setCurrentRow (first);
}
int PluginPicker::count() const { int n = 0; for (int i = 0; i < list->count(); ++i) n += list->item (i)->isHidden() ? 0 : 1; return n; }
void PluginPicker::take (int row) { for (int i = 0; i < list->count(); ++i) if (! list->item (i)->isHidden() && row-- == 0) return choose (i); }
void PluginPicker::choose (int row)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const plugins::Info p = shown[(size_t) row];
    const bool ours = tabs->checkedId() == fuzzy;
    hide();
    if (ours) emit fuzzyChosen (p.name);
    else emit pluginChosen (p);
}
bool PluginPicker::eventFilter (QObject* o, QEvent* e)
{
    if (o == list->viewport() && e->type() == QEvent::MouseButtonRelease)
    {
        const QPoint at = static_cast<QMouseEvent*> (e)->pos();
        const int row = list->row (list->itemAt (at));
        if (row < 0) return true;
        if (list->item (row)->data (starred).toBool() && at.x() < kStar)
        {
            const QString key = shown[(size_t) row].key();
            const bool on = ! plugins::has (plugins::kFavorites, key);
            plugins::put (plugins::kFavorites, key, on);
            list->item (row)->setData (liked, on);
            return true;
        }
        choose (row);
        return true;
    }
    if (o == search && e->type() == QEvent::KeyPress)
        if (const int k = static_cast<QKeyEvent*> (e)->key(); k == Qt::Key_Up || k == Qt::Key_Down)
        {
            for (int i = list->currentRow() + (k == Qt::Key_Down ? 1 : -1); i >= 0 && i < list->count(); i += k == Qt::Key_Down ? 1 : -1)
                if (! list->item (i)->isHidden()) { list->setCurrentRow (i); break; }
            return true;
        }
    return QFrame::eventFilter (o, e);
}

// ------------------------------------------------------------------------------------------------ Plugin Settings
PluginDialog::PluginDialog (plugins::Search& s, QWidget* parent) : QDialog (parent), searching (s)
{
    setWindowTitle (tr ("Plugin Settings"));
    resize (820, 600);
    askFolder = [this] { return QFileDialog::getExistingDirectory (this, tr ("A folder that holds VST3 plugins")); };
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (28, 22, 28, 22);
    col->setSpacing (14);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing (20);
    grid->setVerticalSpacing (12);
    grid->setColumnStretch (1, 1);
    int row = 0;
    const auto line = [&] (const QString& t, std::initializer_list<QWidget*> all, QWidget* wide = nullptr)
    {
        grid->addWidget (words (this, t), row, 0, wide != nullptr && all.size() == 1 ? Qt::AlignTop : Qt::Alignment());
        auto* h = new QHBoxLayout;
        h->setSpacing (10);
        for (QWidget* w : all) h->addWidget (w, w == wide ? 1 : 0);
        if (wide == nullptr) h->addStretch();
        grid->addLayout (h, row++, 1);
    };
    line (tr ("List"), { segments ({ tr ("Automatic"), tr ("DAW Pulses"), tr ("Own search") }, source, this) });
    source->button (plugins::source())->setChecked (true);
    now = words (this);
    now->setWordWrap (true);
    line ({}, { now }, now);
    vst = new QCheckBox ("VST3", this);
    au = new QCheckBox ("AU", this);
    line (tr ("Formats"), { vst, au });
    folders = words (this);
    add = new QPushButton (tr ("Add Folder…"), this);
    clear = new QPushButton (tr ("Clear"), this);
    find = new QPushButton (tr ("Search Now"), this);
    line (tr ("More folders"), { folders, add, clear, find }, folders);
    own = new QCheckBox (tr ("Each in its own process"), this);
    own->setToolTip (tr ("A plugin that crashes stops alone: the app and your edits stay open.\nOff: plugins run inside the app; one that crashes closes it."));
    own->setChecked (plugins::ownProcess());
    line (tr ("Safety"), { own });
    col->addLayout (grid);
    table = new QTableWidget (0, 6, this);
    table->setHorizontalHeaderLabels ({ {}, tr ("Effect"), tr ("Maker"), tr ("Format"), tr ("Own process"), tr ("State") });
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize (34);
    table->setShowGrid (false);
    table->setSelectionMode (QAbstractItemView::NoSelection);
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->setFocusPolicy (Qt::NoFocus);
    for (const auto& [c, w] : { std::pair { 0, 34 }, { 2, 170 }, { 3, 64 }, { 4, 100 }, { 5, 190 } }) table->setColumnWidth (c, w);
    table->horizontalHeader()->setSectionResizeMode (1, QHeaderView::Stretch);
    table->horizontalHeader()->setHighlightSections (false);
    table->horizontalHeader()->setFixedHeight (34);
    table->horizontalHeader()->setDefaultAlignment (Qt::AlignLeft | Qt::AlignVCenter);
    T::dress (table, [] { return QString ("QTableWidget { background: %1; border: 1px solid %2; border-radius: 8px; } QTableWidget::item { padding: 0 6px; border-top: 1px solid %2; }"
                                          "QHeaderView, QHeaderView::section { background: %1; color: %3; border: none; padding: 6px; font-size: 12px; font-weight: 400; }")
                                        .arg (T::css (T::back), T::css (T::line), T::css (T::soft)); });
    col->addWidget (table, 1);
    auto* foot = new QHBoxLayout;
    foot->addStretch();
    auto* done = new QPushButton (tr ("Done"), this);
    done->setProperty ("main", true);
    done->setDefault (true);
    done->setMinimumWidth (84);
    foot->addWidget (done);
    col->addLayout (foot);
    for (auto* b : { add, clear, find }) b->setAutoDefault (false);

    connect (done, &QPushButton::clicked, this, &QDialog::accept);
    connect (source, &QButtonGroup::idClicked, this, [this] (int n)
    {
        plugins::setSource ((plugins::Source) n);
        if (plugins::inUse() == plugins::own && ! plugins::known()) searching.start();
        refresh();
    });
    for (const auto& [box, name] : { std::pair { vst, QString ("VST3") }, { au, QString ("AudioUnit") } })
    {
        box->setChecked (! plugins::has (plugins::kFormatsOff, name));
        connect (box, &QCheckBox::toggled, this, [this, n = name] (bool on) { plugins::put (plugins::kFormatsOff, n, ! on); refresh(); });
    }
    connect (add, &QPushButton::clicked, this, [this] { if (const QString f = askFolder(); ! f.isEmpty()) { plugins::put (plugins::kFolders, f, true); refresh(); searching.start(); } });
    connect (clear, &QPushButton::clicked, this, [this] { QSettings().remove (plugins::kFolders); refresh(); searching.start(); });
    connect (find, &QPushButton::clicked, this, [this] { searching.start(); });
    connect (own, &QCheckBox::toggled, this, [this] (bool on) { plugins::setOwnProcess (on); rulesChanged = true; refresh(); });
    connect (&searching, &plugins::Search::progress, this, [this] (const QString& t) { now->setText (t); for (auto* b : { add, clear, find }) b->setEnabled (false); });
    connect (&searching, &plugins::Search::done, this, [this] (const QString& error) { refresh(); if (! error.isEmpty()) now->setText (error); });
    refresh();
}
void PluginDialog::refresh()
{
    const bool daw = plugins::inUse() == plugins::daw, forced = plugins::source() != plugins::automatic;
    const auto list = plugins::all();
    const QStringList more = QSettings().value (plugins::kFolders).toStringList(), dead = plugins::crashed();
    const QFileInfo file (plugins::fileInUse());
    now->setText (searching.running() ? searching.now()
                : daw && ! file.exists() ? tr ("DAW Pulses has no list on this computer. Search in DAW Pulses (Settings > Plugins), or choose Own search.")
                : ! file.exists() ? tr ("Nothing searched yet.")
                : (daw ? tr ("The list of DAW Pulses: %1 effects, searched on %2.") : tr ("Own search: %1 effects, searched on %2.")).arg (list.size()).arg (QLocale (QLocale::English).toString (file.lastModified().date(), "d MMMM yyyy"))
                  + (forced ? QString() : daw ? tr (" Without it, this app searches by itself.") : tr (" DAW Pulses has no list on this computer.")));
    folders->setText (daw ? tr ("Only for Own search") : more.isEmpty() ? tr ("None") : more.size() == 1 ? more.front() : tr ("%1 folders").arg (more.size()));
    folders->setToolTip (more.join ('\n'));
    add->setEnabled (! daw && ! searching.running());
    clear->setVisible (! daw && ! more.isEmpty());
    clear->setEnabled (! searching.running());
    find->setEnabled (! daw && ! searching.running());
    table->setColumnHidden (4, ! own->isChecked());
    table->setRowCount (0);
    const auto box = [this] (int r, int c, bool on, const QString& tip, std::function<void (bool)> then)
    {
        auto* holder = new QWidget;
        auto* h = new QHBoxLayout (holder);
        h->setContentsMargins (10, 0, 0, 0);
        auto* b = new QCheckBox (holder);
        b->setChecked (on);
        b->setToolTip (tip);
        h->addWidget (b);
        table->setCellWidget (r, c, holder);
        connect (b, &QCheckBox::toggled, this, std::move (then));
    };
    const auto cell = [this] (int r, int c, const QString& t, const QColor& color, bool bold = false)
    {
        auto* i = new QTableWidgetItem (t);
        i->setForeground (color);
        i->setToolTip (t);
        if (bold) { QFont f = table->font(); f.setWeight (QFont::DemiBold); i->setFont (f); }
        table->setItem (r, c, i);
    };
    for (const plugins::Info& p : list)
    {
        if (plugins::has (plugins::kFormatsOff, p.format)) continue;
        const int r = table->rowCount();
        table->insertRow (r);
        const QString key = p.key(), name = p.format + "|" + p.name;
        box (r, 0, ! plugins::has (plugins::kOff, key), tr ("Show it in the list of effects"), [key] (bool on) { plugins::put (plugins::kOff, key, ! on); });
        cell (r, 1, p.name, T::text, true);
        cell (r, 2, p.maker, T::soft);
        cell (r, 3, p.short_(), T::soft);
        box (r, 4, ! plugins::has (plugins::kInside, name), tr ("Off: this one runs inside the app"), [this, name] (bool on) { plugins::put (plugins::kInside, name, ! on); rulesChanged = true; });
        const bool there = p.format == "AudioUnit" || QFileInfo::exists (p.file);
        cell (r, 5, there ? tr ("Ready") : tr ("Not found"), there ? T::soft : T::alert);
    }
    for (const QString& id : dead)
    {
        const int r = table->rowCount();
        table->insertRow (r);
        cell (r, 1, QFileInfo (id).completeBaseName(), T::text, true);
        cell (r, 3, id.endsWith (".vst3", Qt::CaseInsensitive) ? "VST3" : "AU", T::soft);
        cell (r, 5, tr ("Crashed in the search"), T::alert);
        if (daw) continue;
        auto* again = new QPushButton (tr ("Try Again"));
        again->setObjectName ("small");
        again->setAutoDefault (false);
        table->setCellWidget (r, 2, again);
        connect (again, &QPushButton::clicked, this, [this, id] { if (plugins::forgetCrash (id)) searching.start(); });
    }
}
