// Fuzzy VJing Player — voir output_dialog.h. Licence : GPLv3.
#include "output_dialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <fuzzy/theme.h>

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
    l->setStyleSheet (QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)));
    return l;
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
    const auto showPicture = [this]
    {
        const QString path = QSettings().value ("output/panicPicture").toString();
        picture->setText (path.isEmpty() ? tr ("A picture…") : picture->fontMetrics().elidedText (QFileInfo (path).fileName(), Qt::ElideMiddle, 220));
        (path.isEmpty() ? black : picture)->setChecked (true);
    };
    showPicture();
    connect (black, &QPushButton::clicked, this, [this, showPicture] { setPicture ({}); showPicture(); });
    connect (picture, &QPushButton::clicked, this, [this, showPicture]
    {
        const QString f = QFileDialog::getOpenFileName (this, tr ("Picture shown by Panic"), {}, tr ("Pictures (*.png *.jpg *.jpeg)"));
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
                 : p == 1 ? tr ("1920 × 1080 at 30 fps.") : tr ("1920 × 1080 at 60 fps. For a computer that only plays the video."));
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
    const QImage i = path.isEmpty() ? QImage() : QImage (path);
    QSettings().setValue ("output/panicPicture", i.isNull() ? QString() : path);
    engine.setPanicPicture (i);
}
void OutputDialog::done (int r)
{
    engine.setPattern (false);
    QDialog::done (r);
}
