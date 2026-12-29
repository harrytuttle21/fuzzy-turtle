// Fuzzy Hub — voir settings_dialog.h. Licence : GPLv3.
#include "settings_dialog.h"
#include "hub_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include <fuzzy/theme.h>

namespace T = fuzzy::theme;

SettingsDialog::SettingsDialog (HubWindow* hubWindow) : QDialog (hubWindow), window (hubWindow)
{
    setWindowTitle ("Settings");
    setMinimumWidth (640);
    auto* all = new QVBoxLayout (this);
    all->setContentsMargins (24, 20, 24, 20);
    all->setSpacing (12);
    const auto heading = [&] (const char* text)
    {
        auto* l = new QLabel (text);
        l->setStyleSheet (QString ("color: %1; font-size: 13px; font-weight: 700;").arg (T::css (T::orangeText)));
        all->addWidget (l);
    };
    heading ("Where the apps are");
    auto* grid = new QGridLayout;
    grid->setVerticalSpacing (6);
    grid->setHorizontalSpacing (12);
    grid->setColumnStretch (1, 1);
    int row = 0;
    for (const auto& a : hub::apps())
    {
        auto* name = new QLabel (a.name);
        name->setStyleSheet ("font-weight: 600;");
        auto* place = new QLabel;
        place->setObjectName (QString ("place_%1").arg (a.id));
        place->setStyleSheet (QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)));
        auto* reset = new QPushButton ("Automatic");
        reset->setObjectName (QString ("auto_%1").arg (a.id));
        reset->setToolTip ("Forget this place, look in the Applications folder again");
        reset->setAutoDefault (false);
        connect (reset, &QPushButton::clicked, this, [this, &a] { hub::setPlace (a, {}); window->refreshApps(); refresh(); });
        auto* change = new QPushButton;
        change->setObjectName (QString ("change_%1").arg (a.id));
        change->setAutoDefault (false);
        connect (change, &QPushButton::clicked, this, [this, &a] { window->locateApp (a); refresh(); });
        grid->addWidget (name, row, 0);
        grid->addWidget (place, row, 1);
        grid->addWidget (reset, row, 2);
        grid->addWidget (change, row, 3);
        places.push_back (place);
        automatic.push_back (reset);
        buttons.push_back (change);
        ++row;
    }
    all->addLayout (grid);
    all->addSpacing (6);
    heading ("Window");
    const auto box = [&] (const char* text, const char* key, bool start)
    {
        auto* b = new QCheckBox (text);
        b->setObjectName (key);
        b->setChecked (QSettings().value (key, start).toBool());
        connect (b, &QCheckBox::toggled, this, [this, key] (bool on) { QSettings().setValue (key, on); window->applySettings(); });
        all->addWidget (b);
    };
    box ("Show the apps that are not ready yet", "window/coming", true);
    box ("Put the Hub in the Dock when an app opens", "window/minimize", false);
    all->addSpacing (10);
    auto* end = new QHBoxLayout;
    end->addWidget (new QLabel ("Profile"));
    auto* profile = new QComboBox;
    profile->setObjectName ("profileBox");
    profile->addItem (QString ("Automatic (%1)").arg (hub::profileName (hub::profileOf (hub::machine()))), QString());
    for (auto p : { hub::Light, hub::Standard, hub::Pro }) profile->addItem (hub::profileName (p), hub::profileName (p));
    profile->setCurrentIndex (std::max (0, profile->findData (QSettings().value ("machine/profile").toString())));
    profile->setToolTip ("How powerful this computer is. The next Fuzzy apps will use it to choose their heavy functions");
    connect (profile, &QComboBox::currentIndexChanged, this, [this, profile] { QSettings().setValue ("machine/profile", profile->currentData()); window->applySettings(); });
    end->addWidget (profile);
    end->addStretch (1);
    auto* close = new QPushButton ("Close");
    close->setProperty ("main", true);
    close->setDefault (true);
    connect (close, &QPushButton::clicked, this, &QDialog::accept);
    end->addWidget (close);
    all->addLayout (end);
    refresh();
}

void SettingsDialog::refresh()
{
    for (size_t k = 0; k < places.size(); ++k)
    {
        const auto& a = hub::apps()[k];
        const QString place = hub::locate (a), own = hub::chosenPlace (a);
        const QString folder = QFileInfo (place).absolutePath();
        places[k]->setText (place.isEmpty() ? "Not found" : ! own.isEmpty() && own == place ? "Chosen by hand" : folder == "/Applications" ? "Applications folder" : places[k]->fontMetrics().elidedText (folder, Qt::ElideMiddle, 230));
        places[k]->setToolTip (place);
        automatic[k]->setVisible (! own.isEmpty());
        buttons[k]->setText (place.isEmpty() ? "Locate..." : "Change...");
        buttons[k]->setAccessibleName (QString ("Choose the place of %1").arg (a.name));
    }
}
