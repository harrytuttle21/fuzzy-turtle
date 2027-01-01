// Fuzzy VJing Player — voir output_dialog.h. Licence : GPLv3.
#include "output_dialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <fuzzy/look.h>

namespace T = fuzzy::theme;

static QLabel* title (const QString& text)
{
    auto* l = new QLabel (text);
    l->setStyleSheet ("font-size: 15px; font-weight: 600;");
    return l;
}
static QLabel* note (int width)
{
    auto* l = new QLabel;
    l->setWordWrap (true);
    l->setFixedWidth (width);
    T::dress (l, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
    return l;
}

static QString copyOfPicture() { return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/panic.png"; }
static QImage readPicture (const QString& path)       // une photo de telephone est remise debout ; jamais plus grande que la sortie
{
    QImageReader r (path);
    r.setAutoTransform (true);
    const QImage i = r.read();
    return i.width() > 1920 || i.height() > 1080 ? i.scaled (1920, 1080, Qt::KeepAspectRatio, Qt::SmoothTransformation) : i;
}
static void keepPicture (const QImage& i)
{
    QDir().mkpath (QFileInfo (copyOfPicture()).absolutePath());
    if (! i.save (copyOfPicture())) QFile::remove (copyOfPicture());         // disque plein : l'original servira
}

OutputDialog::OutputDialog (Output& o, Engine& e, QWidget* parent) : QDialog (parent), output (o), engine (e)
{
    setWindowTitle (tr ("Output settings"));
    QSettings q;
    const int width = 560;
    auto* col = new QVBoxLayout (this);
    col->setContentsMargins (24, 22, 24, 20);
    col->setSpacing (10);
    col->setSizeConstraint (QLayout::SetFixedSize);

    col->addWidget (title (tr ("Screen")));
    screens = new QButtonGroup (this);
    screenRows = new QVBoxLayout;
    screenRows->setSpacing (8);
    col->addLayout (screenRows);
    none = note (width);
    none->setText (tr ("No second screen found. Plug the projector in (HDMI, or a USB-C adapter). If it shows the same picture as this computer, turn mirroring off in the system's display settings."));
    col->addWidget (none);
    listScreens();
    connect (&output, &Output::changed, this, &OutputDialog::listScreens);

    col->addSpacing (10);
    col->addWidget (title (tr ("Power used by the video")));
    auto* band = new QWidget;
    band->setObjectName ("segments");
    band->setAttribute (Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout (band);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (0);
    power = new QButtonGroup (this);
    int k = 0;
    for (const QString& name : { tr ("Share with sound"), tr ("Standard"), tr ("Full") })
    {
        auto* b = new QPushButton (name);
        b->setCheckable (true);
        b->setAutoDefault (false);
        b->setProperty ("segment", true);
        power->addButton (b, k++);
        row->addWidget (b, 1);
    }
    col->addWidget (band);
    help = note (width);
    help->setMinimumHeight (38);
    help->setAlignment (Qt::AlignTop);
    col->addWidget (help);
    const int now = std::clamp (q.value ("output/power", 0).toInt(), 0, 2);
    power->button (now)->setChecked (true);
    showPower (now);
    connect (power, &QButtonGroup::idClicked, this, [this] (int p)
    {
        QSettings().setValue ("output/power", p);
        showPower (p);
        emit powerChosen (p);
    });

    col->addWidget (title (tr ("Panic shows")));
    auto* two = new QHBoxLayout;
    two->setSpacing (10);
    black = new QPushButton (tr ("Black"));
    picture = new QPushButton;
    auto* which = new QButtonGroup (this);
    for (auto* b : { black, picture }) { b->setCheckable (true); b->setAutoDefault (false); which->addButton (b); two->addWidget (b, 1); }
    col->addLayout (two);
    small = new QLabel;                               // ce que le public verra
    small->setFixedSize (73, 42);
    T::dress (small, [] { return QString ("border: 1px solid %1;").arg (T::css (T::edge)); });
    small->setAlignment (Qt::AlignCenter);
    small->setAccessibleName (tr ("What Panic shows"));
    two->addWidget (small);
    const auto showPicture = [this]
    {
        bool lost = false;
        const QImage i = panicPicture (lost);
        QPixmap room (QSize (71, 40) * small->devicePixelRatioF());
        room.fill (Qt::black);
        if (! i.isNull())
        {
            QPainter p (&room);
            const QImage fit = i.scaled (room.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawImage ((room.width() - fit.width()) / 2, (room.height() - fit.height()) / 2, fit);
        }
        room.setDevicePixelRatio (small->devicePixelRatioF());
        small->setPixmap (room);
        const QString path = QSettings().value ("output/panicPicture").toString();
        picture->setText (path.isEmpty() ? tr ("A picture…") : picture->fontMetrics().elidedText (QFileInfo (path).fileName(), Qt::ElideMiddle, 220));
        (path.isEmpty() ? black : picture)->setChecked (true);
    };
    showPicture();
    connect (black, &QPushButton::clicked, this, [this, showPicture] { setPicture ({}); showPicture(); });
    connect (picture, &QPushButton::clicked, this, [this, showPicture]
    {
        const QString last = QFileInfo (QSettings().value ("output/panicPicture").toString()).absolutePath();
        const QString f = QFileDialog::getOpenFileName (this, tr ("Picture shown by Panic"), last, tr ("Pictures (*.png *.jpg *.jpeg)"));
        if (! f.isEmpty()) setPicture (f);
        showPicture();
    });

    col->addSpacing (10);
    hideMouse = new QCheckBox (tr ("Hide the mouse on the output"));
    hideMouse->setChecked (q.value ("output/hideMouse", true).toBool());
    connect (hideMouse, &QCheckBox::toggled, this, [this] (bool on) { QSettings().setValue ("output/hideMouse", on); output.setHideMouse (on); });
    comeBack = new QCheckBox (tr ("Come back by itself when the screen is plugged in again"));
    comeBack->setChecked (q.value ("output/comeBack", true).toBool());
    connect (comeBack, &QCheckBox::toggled, this, [] (bool on) { QSettings().setValue ("output/comeBack", on); });
    col->addWidget (hideMouse);
    col->addWidget (comeBack);

    col->addSpacing (14);
    auto* end = new QHBoxLayout;
    end->addStretch (1);
    pattern = new QPushButton (tr ("Test pattern"));
    pattern->setCheckable (true);
    pattern->setAutoDefault (false);
    connect (pattern, &QPushButton::toggled, this, [this] (bool on) { engine.setPattern (on); });
    auto* close = new QPushButton (tr ("Done"));
    close->setProperty ("main", true);
    close->setDefault (true);
    connect (close, &QPushButton::clicked, this, &QDialog::accept);
    end->addWidget (pattern);
    end->addWidget (close);
    col->addLayout (end);
}
void OutputDialog::showPower (int p)
{
    help->setText (p == 0 ? tr ("For a computer that also runs DAW Pulses: 1280 × 720 at 30 fps. The sound comes first.")
                 : p == 1 ? tr ("1920 × 1080 at 30 fps.") : tr ("1920 × 1080 at 60 fps (30 while the output is off). For a computer that only plays the video."));
}
void OutputDialog::listScreens()
{
    for (QAbstractButton* b : screens->buttons()) { screens->removeButton (b); b->hide(); b->deleteLater(); }
    const auto all = output.choices();
    const QString now = output.chosen();
    for (const auto& c : all)
    {
        auto* b = new QPushButton (c.name + "    " + c.info);
        b->setObjectName ("screen");
        b->setCheckable (true);
        b->setAutoDefault (false);
        b->setChecked (c.id == now);
        screens->addButton (b);
        screenRows->addWidget (b);
        connect (b, &QPushButton::clicked, this, [this, id = c.id]
        {
            const bool was = output.isOpen();
            // Plus tard : choisir refait cette liste, donc ce bouton
            QMetaObject::invokeMethod (this, [this, id, was] { output.choose (id); QString error; if (was) output.open (error); }, Qt::QueuedConnection);
        });
    }
    none->setVisible (all.size() == 1);
}
void OutputDialog::setPicture (const QString& path)
{
    QImage i;
    if (path.isEmpty()) QFile::remove (copyOfPicture());
    else if (i = readPicture (path); i.isNull())      // illisible : on garde celle d'avant
    {
        if (warn) warn (tr ("“%1” cannot be read: Panic did not change").arg (QFileInfo (path).fileName()));
        return;
    }
    else keepPicture (i);
    QSettings().setValue ("output/panicPicture", path);
    engine.setPanicPicture (i);
}
QImage OutputDialog::panicPicture (bool& lost)
{
    lost = false;
    const QString path = QSettings().value ("output/panicPicture").toString();
    if (path.isEmpty()) return {};
    if (const QImage kept (copyOfPicture()); ! kept.isNull()) return kept;
    const QImage i = readPicture (path);              // choisie avec une version d'avant la 0.7 : pas encore copiee
    if (! i.isNull()) keepPicture (i);
    lost = i.isNull();
    return i;
}
void OutputDialog::done (int r)
{
    engine.setPattern (false);
    QDialog::done (r);
}
