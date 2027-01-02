// Fuzzy Quick Audio Editor — la fenetre Export (voir export_dialog.h). Licence : GPLv3.
#include "export_dialog.h"
#include "wave_view.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <fuzzy/look.h>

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

ExportDialog::ExportDialog (const QString& baseName, const QString& folder, double r, int c, edit::Frames all, edit::Frames chosen,
                            const std::vector<Part>& cut, QWidget* parent)
    : QDialog (parent), base (baseName), parts (cut), place (folder), rate (r), channels (c), whole (all), selection (chosen)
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
        T::dress (l, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
        grid->addWidget (l, row, 0);
        auto* h = new QHBoxLayout;
        h->setSpacing (10);
        h->addWidget (w, qobject_cast<QLineEdit*> (w) != nullptr || qobject_cast<QLabel*> (w) != nullptr ? 1 : 0);
        if (extra != nullptr) h->addWidget (extra);
        if (qobject_cast<QLineEdit*> (w) == nullptr && qobject_cast<QLabel*> (w) == nullptr) h->addStretch();
        grid->addLayout (h, row++, 1);
    };
    line (tr ("What"), segments ({ tr ("Whole sound"), tr ("Selection only"), tr ("Each part") }, what, this));
    what->button (1)->setEnabled (selection > 0);
    what->button (2)->setEnabled (parts.size() > 1);
    if (parts.size() < 2) what->button (2)->setToolTip (tr ("Separate the sound with Split (S) first"));
    name = new QLineEdit (this);
    line (tr ("Name"), name);
    nameLabel = grid->itemAtPosition (row - 1, 0)->widget();
    auto* area = new QScrollArea (this);
    auto* inside = new QWidget;
    inside->setObjectName ("list");
    inside->setAttribute (Qt::WA_StyledBackground);
    auto* rows = new QVBoxLayout (inside);
    rows->setContentsMargins (14, 8, 14, 8);
    rows->setSpacing (4);
    for (const Part& p : parts)
    {
        auto* r = new QHBoxLayout;
        auto* box = new QCheckBox (inside);
        box->setChecked (true);
        box->setMinimumHeight (28);
        box->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect (box, &QCheckBox::toggled, this, [this] { refresh(); });
        auto* time = new QLabel (clockText (p.b - p.a, rate, false), inside);
        T::dress (time, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
        r->addWidget (box, 1);
        r->addWidget (time);
        rows->addLayout (r);
        boxes.push_back (box);
    }
    area->setWidget (inside);
    area->setWidgetResizable (true);
    area->setFrameShape (QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    area->setFixedHeight (std::min (200, 16 + 32 * (int) parts.size()));
    list = area;
    grid->addWidget (area, row++, 0, 1, 2);
    area->hide();
    busBox = new QCheckBox (tr ("Also one file per bus"), this);
    busBox->hide();
    connect (busBox, &QCheckBox::toggled, this, [this] { refresh(); });
    grid->addWidget (busBox, row++, 0, 1, 2);
    busNote = new QLabel (this);
    busNote->setWordWrap (true);
    busNote->hide();
    T::dress (busNote, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    grid->addWidget (busNote, row++, 0, 1, 2);
    where = new QLabel (this);
    where->setMinimumWidth (240);
    auto* choose = new QPushButton (tr ("Choose…"), this);
    choose->setAutoDefault (false);
    connect (choose, &QPushButton::clicked, this, [this]
    {
        if (const QString f = QFileDialog::getExistingDirectory (this, tr ("Export to"), place); ! f.isEmpty()) setFolder (f);
    });
    line (tr ("Folder"), where, choose);
    line (tr ("Format"), segments ({ "WAV", "AIFF", "FLAC", "MP3", "OGG" }, kinds, this));
    speed = new QLabel (this);
    T::dress (speed, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
    auto* q = new QWidget (this);
    auto* h = new QHBoxLayout (q);
    h->setContentsMargins (0, 0, 0, 0);
    h->addWidget (depthRow = segments ({ tr ("24-bit"), tr ("16-bit"), tr ("32-bit float") }, qualities, this));
    h->addWidget (mp3Row = segments ({ "320", "256", "192", "128" }, mp3, this));
    h->addWidget (oggRow = segments ({ "320", "192", "128" }, ogg, this));
    h->addWidget (speed);
    line (tr ("Quality"), q);

    tagBox = new QWidget (this);
    tagBox->setObjectName ("tags");
    tagBox->setAttribute (Qt::WA_StyledBackground);
    auto* t = new QGridLayout (tagBox);
    t->setContentsMargins (16, 12, 16, 14);
    t->setHorizontalSpacing (20);
    t->setVerticalSpacing (8);
    auto* head = new QLabel (tr ("Tags"), tagBox);
    head->setStyleSheet ("font-weight: 600;");
    auto* free = new QLabel (tr ("Optional"), tagBox);
    T::dress (free, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    t->addWidget (head, 0, 0);
    t->addWidget (free, 0, 1, Qt::AlignRight);
    const auto field = [&] (int r, const QString& words, QLineEdit*& e)
    {
        auto* l = new QLabel (words, tagBox);
        T::dress (l, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
        e = new QLineEdit (tagBox);
        t->addWidget (l, r, 0);
        t->addWidget (e, r, 1);
        return l;
    };
    titleLabel = field (1, tr ("Title"), title);
    partNote = new QLabel (tr ("The name of each part, with its track number"), tagBox);
    t->addWidget (partNote, 1, 1);
    field (2, tr ("Artist"), artist);
    field (3, tr ("Album"), album);
    t->setColumnStretch (1, 1);
    grid->addWidget (tagBox, row++, 0, 1, 2);

    soloNote = new QLabel (this);
    soloNote->setWordWrap (true);
    T::dress (soloNote, [] { return QString ("color: %1;").arg (T::css (T::orangeText)); });
    grid->addWidget (soloNote, row++, 0, 1, 2);
    soloNote->hide();
    problem = new QLabel (this);
    problem->setWordWrap (true);
    T::dress (problem, [] { return QString ("color: %1;").arg (T::css (T::orangeText)); });
    problem->hide();
    grid->addWidget (problem, row++, 0, 1, 2);
    auto* end = new QHBoxLayout;
    size = new QLabel (this);
    T::dress (size, [] { return QString ("color: %1;").arg (T::css (T::soft)); });
    auto* cancel = new QPushButton (tr ("Cancel"), this);
    cancel->setAutoDefault (false);
    ok = new QPushButton (tr ("Export"), this);
    ok->setProperty ("main", true);
    ok->setMinimumWidth (150);                        // « Export 12 Files », police du Mac comprise
    ok->setDefault (true);
    connect (cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect (ok, &QPushButton::clicked, this, &ExportDialog::accept);
    end->setSpacing (8);
    end->addWidget (size, 1);
    end->addWidget (cancel);
    end->addWidget (ok);
    grid->addLayout (end, row, 0, 1, 2);

    for (auto* g : { kinds, qualities, mp3, ogg, what }) connect (g, &QButtonGroup::idToggled, this, [this] { propose(); refresh(); });
    connect (name, &QLineEdit::textChanged, problem, &QWidget::hide);
    setFolder (place);
    propose();
    refresh();
    name->selectAll();
}
void ExportDialog::setSelection (edit::Frames a, edit::Frames b)
{
    selectionName.clear();
    if (parts.size() > 1) for (const Part& p : parts) if (p.a == a && p.b == b) selectionName = p.name;
    propose();
}
void ExportDialog::propose()
{
    const bool some = chosen() == selectionOnly && ! selectionName.isEmpty();
    if (! name->isModified())
    {
        const QString n = some ? base + " - " + selectionName : base + tr (" - edited");                // jamais le nom de l'original
        name->setText (n);
        for (int i = 2; QFileInfo::exists (file()); ++i) name->setText (n + QString (" %1").arg (i));
    }
    if (! title->isModified()) title->setText (some ? selectionName : base);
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
    audio::Format f;
    f.kind = (audio::Kind) kinds->checkedId();
    f.bits = qualities->checkedId() == 2 ? 32 : qualities->checkedId() == 1 ? 16 : 24;
    static const int rates[] = { 320, 256, 192, 128 }, vorbis[] = { 320, 192, 128 };
    f.kbps = f.kind == audio::ogg ? vorbis[ogg->checkedId()] : rates[mp3->checkedId()];
    if (tagged())
        f.tags = { chosen() == eachPart ? std::string() : title->text().trimmed().toStdString(), artist->text().trimmed().toStdString(), album->text().trimmed().toStdString(), 0 };
    return f;
}
bool ExportDialog::tagged() const { return kinds->checkedId() >= audio::flac; }
void ExportDialog::setTracks (const std::vector<bool>& ready, const QString& note)
{
    tracks = true;
    what->button (wholeSound)->setText (tr ("Mix"));
    what->button (eachPart)->setText (tr ("Each track"));
    what->button (eachPart)->setEnabled (true);
    what->button (eachPart)->setToolTip (tr ("One file per track, all the same length, with its volume and pan"));
    partNote->setText (tr ("The name of each track, with its number"));
    for (size_t i = 0; i < boxes.size() && i < ready.size(); ++i) boxes[i]->setChecked (ready[i]);
    soloNote->setText (note);
    refresh();
}
void ExportDialog::setBuses (const std::vector<std::pair<int, QString>>& full, const QStringList& dry, bool yes)
{
    buses = full;
    busBox->setChecked (yes && ! full.empty());
    QStringList names;
    for (const auto& [b, n] : full) names << (n.isEmpty() ? tr ("Bus %1").arg (b + 1) : n);
    busNote->setText (tr ("%1. %2All files have the same length: placed together, they give back the mix, without the volume and effects of the Master.")
                          .arg (names.join (", "), dry.isEmpty() ? QString() : tr ("No file for %1: nothing is sent there. ").arg (dry.join (", "))));
    refresh();
}
QString ExportDialog::soloText() const { return soloNote->text(); }
ExportDialog::What ExportDialog::chosen() const { return (What) what->checkedId(); }
void ExportDialog::pickPart (int n)
{
    what->button (eachPart)->setChecked (true);
    for (size_t i = 0; i < boxes.size(); ++i) boxes[i]->setChecked ((int) i == n);
}
QString ExportDialog::partFile (size_t i) const
{
    QString n = QString ("%1 - %2 %3").arg (base).arg (i + 1, 2, 10, QChar ('0')).arg (parts[i].name.trimmed());
    return n.replace ('/', '-').replace (':', '-') + audio::extensionOf ((audio::Kind) kinds->checkedId());
}
std::vector<ExportDialog::Target> ExportDialog::targets() const
{
    std::vector<Target> t;
    for (size_t i = 0; i < parts.size(); ++i) if (boxes[i]->isChecked()) t.push_back ({ place + "/" + partFile (i), parts[i].a, parts[i].b, parts[i].name, (int) i + 1, -1 });
    if (busBox->isChecked() && ! parts.empty())
        for (const auto& [b, n] : buses)
        {
            const QString shown = n.trimmed().isEmpty() ? tr ("Bus %1").arg (b + 1) : tr ("Bus %1 %2").arg (b + 1).arg (n.trimmed());
            t.push_back ({ place + "/" + QString ("%1 - %2").arg (base, shown).replace ('/', '-').replace (':', '-') + audio::extensionOf ((audio::Kind) kinds->checkedId()), 0, whole, n.trimmed().isEmpty() ? shown : n.trimmed(), (int) parts.size() + b + 1, b });
        }
    return t;
}
QString ExportDialog::file() const
{
    QString n = name->text().trimmed();
    n.replace ('/', '-').replace (':', '-');
    for (const char* e : { ".wav", ".aiff", ".aif", ".flac", ".mp3", ".ogg" }) if (n.endsWith (e, Qt::CaseInsensitive)) { n.chop ((int) strlen (e)); break; }
    return n.isEmpty() ? QString() : place + "/" + n + audio::extensionOf ((audio::Kind) kinds->checkedId());
}
void ExportDialog::refresh()
{
    const auto kind = (audio::Kind) kinds->checkedId();
    if (kind != audio::wav && qualities->checkedId() == 2) qualities->button (0)->setChecked (true);        // AIFF et FLAC s'arretent a 24 bits
    qualities->button (2)->setEnabled (kind == audio::wav);
    qualities->button (2)->setToolTip (kind == audio::wav ? QString() : tr ("WAV only"));
    depthRow->setVisible (kind <= audio::flac);
    mp3Row->setVisible (kind == audio::mp3);
    oggRow->setVisible (kind == audio::ogg);
    speed->setText (kind <= audio::flac ? QString ("%1 kHz").arg (rate / 1000, 0, 'g', 5) : tr ("kbit/s"));
    tagBox->setVisible (tagged());
    title->setVisible (chosen() != eachPart);
    partNote->setVisible (chosen() == eachPart);
    const bool each = chosen() == eachPart;
    const auto files = targets();
    soloNote->setVisible (tracks && ! each && ! soloNote->text().isEmpty());
    for (QWidget* w : { (QWidget*) name, nameLabel }) w->setVisible (! each);
    list->setVisible (each);
    busBox->setVisible (each && ! buses.empty());
    busNote->setVisible (each && ! buses.empty() && busBox->isChecked());
    for (size_t i = 0; i < parts.size(); ++i) boxes[i]->setText (partFile (i).replace ('&', "&&"));
    ok->setText (! each || files.empty() ? tr ("Export") : files.size() == 1 ? tr ("Export 1 File") : tr ("Export %1 Files").arg (files.size()));
    ok->setEnabled (! each || ! files.empty());
    edit::Frames n = chosen() == selectionOnly ? selection : whole;
    if (each) { n = 0; for (const auto& t : files) n += t.b - t.a; }
    const double mb = kind >= audio::mp3 ? (double) n / rate * format().kbps / 8000 : (double) n * channels * format().bits / 8 / 1e6 * (kind == audio::flac ? 0.6 : 1);
    size->setText (tr ("%1 · about %2 MB").arg (! each ? clockText (n, rate) : files.size() == 1 ? tr ("1 file") : tr ("%1 files").arg (files.size())).arg (mb, 0, 'f', mb < 10 ? 1 : 0));
    problem->hide();
    adjustSize();
}
void ExportDialog::accept()
{
    const auto say = [this] (const QString& t) { problem->setText (t); problem->show(); };
    QStringList files, there;
    if (chosen() == eachPart) for (const auto& t : targets()) files << t.file;
    else files << file();
    if (files.isEmpty() || files.front().isEmpty()) return say (tr ("Give the file a name."));
    if (! QFileInfo (place).isDir() || ! QFileInfo (place).isWritable()) return say (tr ("This folder cannot be written. Choose another one."));
    for (const QString& f : files)
    {
        if (isOriginal && isOriginal (f)) return say (tr ("“%1” is an original sound, and originals are never changed. Choose another name or folder.").arg (QFileInfo (f).fileName()));
        if (QFileInfo::exists (f)) there << f;
    }
    if (! there.isEmpty() && mayReplace && ! mayReplace (there)) return;
    QDialog::accept();
}
