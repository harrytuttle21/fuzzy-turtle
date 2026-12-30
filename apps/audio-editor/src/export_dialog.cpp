// Fuzzy Quick Audio Editor — la fenetre Export (voir export_dialog.h). Licence : GPLv3.
#include "export_dialog.h"
#include "wave_view.h"

#include <QButtonGroup>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <fuzzy/theme.h>

namespace T = fuzzy::theme;

QWidget* segments (const QStringList& names, QButtonGroup*& group, QWidget* parent)
{
    auto* box = new QWidget (parent);
    box->setObjectName ("segments");
    box->setAttribute (Qt::WA_StyledBackground);
    box->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto* row = new QHBoxLayout (box);
    row->setContentsMargins (2, 2, 2, 2);
    row->setSpacing (2);
    group = new QButtonGroup (box);
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = new QPushButton (names[i], box);
        b->setCheckable (true);
        b->setChecked (i == 0);
        b->setAutoDefault (false);
        b->setProperty ("segment", true);
        group->addButton (b, i);
        row->addWidget (b);
    }
    return box;
}

ExportDialog::ExportDialog (const QString& baseName, const QString& folder, double r, int c, edit::Frames all, edit::Frames chosen, QWidget* parent)
    : QDialog (parent), place (folder), rate (r), channels (c), whole (all), selection (chosen)
{
    setWindowTitle (tr ("Export"));
    setMinimumWidth (580);
    auto* grid = new QGridLayout (this);
    grid->setContentsMargins (28, 24, 28, 24);
    grid->setHorizontalSpacing (20);
    grid->setVerticalSpacing (16);
    grid->setColumnStretch (1, 1);
    int row = 0;
    const auto line = [&] (const QString& text, QWidget* w, QWidget* extra = nullptr)
    {
        auto* l = new QLabel (text);
        l->setStyleSheet (QString ("color: %1;").arg (T::css (T::soft)));
        grid->addWidget (l, row, 0);
        auto* h = new QHBoxLayout;
        h->setSpacing (10);
        h->addWidget (w, qobject_cast<QLineEdit*> (w) != nullptr || qobject_cast<QLabel*> (w) != nullptr ? 1 : 0);
        if (extra != nullptr) h->addWidget (extra);
        if (qobject_cast<QLineEdit*> (w) == nullptr && qobject_cast<QLabel*> (w) == nullptr) h->addStretch();
        grid->addLayout (h, row++, 1);
    };
    name = new QLineEdit (this);
    line (tr ("Name"), name);
    where = new QLabel (this);
    where->setMinimumWidth (240);
    auto* choose = new QPushButton (tr ("Choose…"), this);
    choose->setAutoDefault (false);
    connect (choose, &QPushButton::clicked, this, [this]
    {
        if (const QString f = QFileDialog::getExistingDirectory (this, tr ("Export to"), place); ! f.isEmpty()) setFolder (f);
    });
    line (tr ("Folder"), where, choose);
    line (tr ("Format"), segments ({ "WAV", "AIFF" }, kinds, this));
    auto* speed = new QLabel (QString ("%1 kHz").arg (rate / 1000, 0, 'g', 5), this);
    speed->setStyleSheet (QString ("color: %1;").arg (T::css (T::soft)));
    auto* q = segments ({ tr ("24-bit"), tr ("16-bit"), tr ("32-bit float") }, qualities, this);
    auto* both = new QWidget (this);
    auto* h = new QHBoxLayout (both);
    h->setContentsMargins (0, 0, 0, 0);
    h->addWidget (q);
    h->addWidget (speed);
    line (tr ("Quality"), both);
    line (tr ("What"), segments ({ tr ("Whole sound"), tr ("Selection only") }, what, this));
    what->button (1)->setEnabled (selection > 0);

    problem = new QLabel (this);
    problem->setWordWrap (true);
    problem->setStyleSheet (QString ("color: %1;").arg (T::css (T::orangeText)));
    problem->hide();
    grid->addWidget (problem, row++, 0, 1, 2);
    auto* end = new QHBoxLayout;
    size = new QLabel (this);
    size->setStyleSheet (QString ("color: %1;").arg (T::css (T::soft)));
    auto* cancel = new QPushButton (tr ("Cancel"), this);
    cancel->setAutoDefault (false);
    auto* ok = new QPushButton (tr ("Export"), this);
    ok->setProperty ("main", true);
    ok->setDefault (true);
    connect (cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect (ok, &QPushButton::clicked, this, &ExportDialog::accept);
    end->setSpacing (8);
    end->addWidget (size, 1);
    end->addWidget (cancel);
    end->addWidget (ok);
    grid->addLayout (end, row, 0, 1, 2);

    for (auto* g : { kinds, qualities, what }) connect (g, &QButtonGroup::idToggled, this, [this] { refresh(); });
    connect (name, &QLineEdit::textChanged, problem, &QWidget::hide);
    QString proposed = baseName + tr (" - edited");   // jamais le nom de l'original
    refresh();
    setFolder (place);
    name->setText (proposed);
    for (int i = 2; QFileInfo::exists (file()); ++i) name->setText (proposed + QString (" %1").arg (i));
    name->selectAll();
}
void ExportDialog::setFolder (const QString& f)
{
    place = f;
    where->setText (where->fontMetrics().elidedText (QDir::toNativeSeparators (f), Qt::ElideMiddle, 300));
    where->setToolTip (f);
    problem->hide();
}
audio::Format ExportDialog::format() const
{
    const int q = qualities->checkedId();
    return { kinds->checkedId() == 1, q == 2 ? 32 : q == 1 ? 16 : 24 };
}
bool ExportDialog::selectionOnly() const { return what->checkedId() == 1; }
QString ExportDialog::file() const
{
    QString n = name->text().trimmed();
    n.replace ('/', '-').replace (':', '-');
    for (const char* e : { ".wav", ".aiff", ".aif" }) if (n.endsWith (e, Qt::CaseInsensitive)) { n.chop ((int) strlen (e)); break; }
    return n.isEmpty() ? QString() : place + "/" + n + (kinds->checkedId() == 1 ? ".aiff" : ".wav");
}
void ExportDialog::refresh()
{
    const bool aiff = kinds->checkedId() == 1;        // l'AIFF s'arrete a 24 bits
    if (aiff && qualities->checkedId() == 2) qualities->button (0)->setChecked (true);
    qualities->button (2)->setEnabled (! aiff);
    qualities->button (2)->setToolTip (aiff ? tr ("WAV only") : QString());
    const edit::Frames n = selectionOnly() ? selection : whole;
    const double mb = (double) n * channels * format().bits / 8 / 1e6;
    size->setText (tr ("%1 · about %2 MB").arg (clockText (n, rate)).arg (mb, 0, 'f', mb < 10 ? 1 : 0));
    problem->hide();
}
void ExportDialog::accept()
{
    const QString f = file();
    const auto say = [this] (const QString& t) { problem->setText (t); problem->show(); };
    if (f.isEmpty()) return say (tr ("Give the file a name."));
    if (isOriginal && isOriginal (f)) return say (tr ("This is an original sound, and originals are never changed. Choose another name."));
    if (! QFileInfo (place).isDir() || ! QFileInfo (place).isWritable()) return say (tr ("This folder cannot be written. Choose another one."));
    if (QFileInfo::exists (f) && mayReplace && ! mayReplace (f)) return;
    QDialog::accept();
}
