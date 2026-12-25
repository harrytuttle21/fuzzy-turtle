// W1 (25/12) : fenetres des plugins gardees pretes, cote appli : l'option (eteinte au depart), l'exception par plugin, une fenetre
// qui a fait planter le moteur jamais gardee, ce qui part au moteur, la ligne memoire. Le moteur : remote_plugin_tests, section 13.
#include "harness.h"
#include "plugins.h"

#include <QCheckBox>
#include <QTreeWidget>

namespace
{
QByteArray plug (const char* name) { return QString ("<PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\" version=\"1.2\" uid=\"1\" isInstrument=\"1\"/>").arg (name).toUtf8(); }
}

FT_TEST_MAIN ("w1_windows_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    {
        QDir().mkpath (QFileInfo (plugins::listFile()).absolutePath());
        QFile f (plugins::listFile());
        f.open (QIODevice::WriteOnly);
        f.write ("<KNOWNPLUGINS>" + plug ("Kontakt 8") + plug ("Massive X") + "</KNOWNPLUGINS>");
    }
    const QString rules = "/fuzzy/proto/plugin/windows";
    const auto last = [&] { ft::wait (60); const auto all = fake.only (rules); return all.empty() ? QVariantList() : all.back().args; };
    const auto names = [&] { QStringList l; const auto a = last(); for (int i = 1; i < a.size(); ++i) l << a[i].toString(); return l; };

    ft::section ("1. Eteinte au depart");
    ft::check (! plugins::keepWindows(), "option eteinte");
    w->sendWindowRules();
    ft::check (last().value (0).toInt() == 0, "au moteur : aucune fenetre gardee");
    fake.clear();
    w->syncFx (true);
    ft::check (fake.only (rules).empty() ? (ft::wait (60), ! fake.only (rules).empty()) : true, "envoye au demarrage du moteur");

    ft::section ("2. Settings > Plugins");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    auto* keep = page->findChild<QCheckBox*> ("keepWindows");
    auto* close = page->findChild<QPushButton*> ("alwaysClose");
    auto* info = page->findChild<QLabel*> ("windowInfo");
    auto* list = page->findChild<QTreeWidget*>();
    ft::check (keep && close && info && ! keep->isChecked() && ! close->isEnabled(), keep ? keep->text() : QString());
    keep->click();
    ft::check (plugins::keepWindows() && last().value (0).toInt() == 4 && names().isEmpty(), "allumee : les 4 dernieres, tout de suite");
    list->findItems ("Kontakt 8", Qt::MatchExactly).first()->setSelected (true);
    ft::check (close->isEnabled() && ! close->isChecked(), "un plugin choisi : exception possible");
    close->click();
    ft::check (names() == QStringList ("VST3|Kontakt 8") && list->findItems ("Kontakt 8", Qt::MatchExactly).first()->text (4).contains ("Window always closed") && close->isChecked(), "Always Close : au moteur, et c'est ecrit");
    list->clearSelection();
    list->findItems ("Massive X", Qt::MatchExactly).first()->setSelected (true);
    ft::check (! close->isChecked(), "un autre plugin : pas d'exception");
    emit w->engine->keptWindows (3, 850, 0);
    ft::check (info->text() == "Kept now: 3. Memory: audio engine 850 MB", info->text());
    emit w->engine->keptWindows (2, 90, 1300);
    ft::check (info->text().endsWith ("plugins 1300 MB"), info->text());
    page->resize (1000, 680);
    page->show();
    ft::wait (100);
    page->grab().save ("w1_settings.png");
    fake.clear();
    ft::wait (1200);
    ft::check (! fake.only ("/fuzzy/proto/plugin/windows/ask").empty(), "page ouverte : la memoire est demandee chaque seconde");
    page->hide();
    ft::wait (50);
    fake.clear();
    ft::wait (1300);
    ft::check (fake.only ("/fuzzy/proto/plugin/windows/ask").empty(), "page fermee : plus rien");

    ft::section ("3. Fenetre qui a fait planter le moteur");
    QSettings().setValue ("plugins/badWindows", QStringList ("Massive X"));
    w->sendWindowRules();
    ft::check (names() == QStringList ({ "VST3|Kontakt 8", "Massive X" }), "jamais gardee : " + names().join (", "));

    ft::section ("4. Eteindre");
    keep->click();
    ft::check (! plugins::keepWindows() && last().value (0).toInt() == 0, "eteinte : le moteur libere les fenetres");
    page.reset();
    emit w->engine->keptWindows (1, 1, 1);
    ft::check (true, "page detruite : pas de plantage");
})
