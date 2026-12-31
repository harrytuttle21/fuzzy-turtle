// Fuzzy Hub — HUB1 et HUB2 : trouver les applis, les ouvrir, projets recents, reglages. Rien n'est vraiment lance. Licence : GPLv3.
#include "hub_window.h"
#include "settings_dialog.h"
#include "../../daw-pulses/src/osc.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QMenu>
#include <QTest>
#include <QUdpSocket>
#include <cstdio>
#include <fuzzy/look.h>

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const QString& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toUtf8().constData()); std::fflush (stdout); }
void section (const char* t) { std::printf ("\n-- %s\n", t); }
void wait (int ms) { QTest::qWait (ms); }
void touch (const QString& path) { QDir().mkpath (QFileInfo (path).absolutePath()); QFile f (path); if (f.open (QIODevice::WriteOnly)) f.write ("{}"); }
void press (QWidget* w) { QTest::mouseClick (w, Qt::LeftButton); }
}

int main (int argc, char** argv)
{
    QTemporaryDir tmp;
    qputenv ("HOME", tmp.path().toUtf8());
    qputenv ("XDG_CONFIG_HOME", (tmp.path() + "/config").toUtf8());
    const QString folder = tmp.path() + "/Applications", other = tmp.path() + "/Elsewhere";
    qputenv ("FUZZY_HUB_APPS", folder.toUtf8());
    QSettings::setDefaultFormat (QSettings::IniFormat);              // sur un Mac aussi : jamais ses vrais reglages
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, tmp.path() + "/config");
    qputenv ("FUZZY_HUB_DAW", "Hub test");
    qputenv ("FUZZY_THEME_FILE", (tmp.path() + "/shared/theme.json").toUtf8());                 // sur un Mac aussi : jamais le vrai fichier commun
    qputenv ("FUZZY_DAW_PORT", "57397");
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy Hub");
    const QString shots = qEnvironmentVariable ("SHOT_DIR", tmp.path());
    QDir().mkpath (shots);

    for (const char* a : { "Fuzzy DAW Pulses", "Fuzzy Audio Converter", "Fuzzy Deck Connect" })
        touch (folder + "/" + a + ".app/Contents/MacOS/" + a);
    QStringList files;
    for (int i = 1; i <= 8; ++i) { files << tmp.path() + QString ("/music/Song %1.fuzzy/project.json").arg (i); touch (files.back()); }
    files.insert (1, tmp.path() + "/music/Gone.fuzzy/project.json");
    {
        QSettings daw (QSettings::IniFormat, QSettings::UserScope, "Hub test", "DAW Pulses");
        daw.setValue ("recentProjects", files);
    }

    QStringList launched, given, revealed, running;
    std::function<void (const QString&)> answer;
    HubWindow w;
    w.programs = [&] { return running; };
    w.launch = [&] (const QString& p, const QStringList& a, std::function<void (const QString&)> done) { launched << p; given = a; answer = done; };
    w.reveal = [&] (const QString& p) { revealed << p; };
    w.QWidget::show();
    wait (100);
    const auto card = [&] (const char* id) { for (auto* c : w.cards) if (QString (c->app.id) == id) return c; return w.cards[0]; };
    auto *daw = card ("daw"), *converter = card ("converter"), *commander = card ("commander"), *deck = card ("deck"), *editor = card ("audio");
    check (w.cards.size() == 6 && editor->state == AppCard::Missing && ! hub::comingApps().contains ("Quick Audio Editor"), "AE1 : le Quick Audio Editor a sa carte, plus dans « Not ready yet »");

    auto* vjing = card ("vjing");
    check (vjing->app.id == QString ("vjing") && vjing->state == AppCard::Missing && ! QPixmap (":/icons/vjing.png").isNull() && hub::comingApps() == QStringList { "Quick Video Editor" }, "VJ1c : le VJing Player a sa carte et son icone, plus dans « Not ready yet »");

    section ("1. Les applis");
    check (daw->state == AppCard::Installed && converter->state == AppCard::Installed && deck->state == AppCard::Installed && commander->state == AppCard::Missing, "trois trouvees dans le dossier Applications, une introuvable");
    w.grab().save (shots + "/hub_1.png");
    press (daw);
    check (launched == QStringList { folder + "/Fuzzy DAW Pulses.app" } && daw->state == AppCard::Opening, "clic : DAW Pulses s'ouvre");
    press (daw);
    check (launched.size() == 1, "deuxieme clic pendant l'ouverture : pas lancee deux fois");
    answer ({});
    check (daw->state == AppCard::Opening, "partie : on attend de la voir");
    running << folder + "/Fuzzy DAW Pulses.app/Contents/Helpers/fuzzy_pad_sound";
    w.refreshApps();
    check (daw->state == AppCard::Opening, "son moteur seul ne compte pas");
    running << folder + "/Fuzzy DAW Pulses.app/Contents/MacOS/Fuzzy DAW Pulses";
    wait (1200);
    check (daw->state == AppCard::Running && w.message->text().contains ("DAW Pulses is open") && ! w.isMinimized(), "vue toute seule en une seconde : Running");
    w.grab().save (shots + "/hub_2.png");
    press (daw);
    check (launched.size() == 2 && daw->state == AppCard::Running, "clic quand elle est ouverte : sa fenetre passe devant");
    answer ({});
    check (w.message->text().contains ("already open"), "et c'est dit");
    running.clear();
    w.refreshApps();
    check (daw->state == AppCard::Installed, "quittee : Installed");

    section ("2. Ce qui rate");
    press (converter);
    answer ("no such file");
    check (converter->state == AppCard::Installed && w.message->text().contains ("no such file"), "l'ouverture rate : la raison est affichee, on peut reessayer");
    press (deck);
    answer ({});
    QDir (folder + "/Fuzzy Deck Connect.app").removeRecursively();
    w.refreshApps();
    check (deck->state == AppCard::Missing, "effacee entre-temps : Not found");
    w.choose = [&] (const hub::App&) { return QString(); };
    press (commander);
    check (commander->state == AppCard::Missing && hub::chosenPlace (commander->app).isEmpty(), "Locate... annule : rien ne change");
    touch (other + "/run_macos.command");
    w.choose = [&] (const hub::App&) { return other + "/run_macos.command"; };
    press (commander);
    check (commander->state == AppCard::Installed && commander->place == other + "/run_macos.command", "Locate... : un script, trouve");
    press (commander);
    answer ({});
    check (commander->state == AppCard::Installed && launched.back() == other + "/run_macos.command", "un script s'ouvre, sans attendre une fenetre");
    w.choose = [&] (const hub::App&) { return QCoreApplication::applicationFilePath(); };
    press (deck);
    check (deck->state == AppCard::Missing, "le Hub lui-meme : refuse");

    section ("3. Clavier");
    launched.clear();
    converter->setFocus();
    QTest::keyClick (converter, Qt::Key_Return);
    check (launched.size() == 1, "Entree ouvre l'appli choisie");
    answer ({});
    w.refreshApps();

    section ("4. Projets recents");
    check (w.rows.size() == 8 && w.rows[0]->project.name == "Song 1" && w.rows[1]->project.name == "Song 2", "8 projets, dans l'ordre ; le projet efface n'y est pas");
    {
        QMenu menu;
        w.rows[1]->fillMenu (menu);
        check (menu.actions().size() == 2, "clic droit : Open, et son dossier");
        menu.actions()[1]->trigger();
        check (revealed == QStringList { files[2] } && w.message->text().contains ("Song 2"), "son dossier est montre");
    }
    const QDateTime now (QDate (2026, 12, 29), QTime (21, 0));
    check (hub::whenText (now.addSecs (-3600), now) == "Today, 20:00" && hub::whenText (now.addDays (-1), now) == "Yesterday, 21:00" && hub::whenText (now.addDays (-7), now) == "22 December" && hub::whenText (now.addDays (-400), now) == "24 November 2025", "dates : Today, Yesterday, 22 December, 24 November 2025");
    {
        QSettings d (QSettings::IniFormat, QSettings::UserScope, "Hub test", "DAW Pulses");
        check (d.value ("recentProjects").toStringList() == files && d.allKeys().size() == 1, "les reglages de DAW Pulses ne sont pas touches");
        d.clear();
    }
    w.refreshProjects();
    wait (50);
    check (w.rows.empty() && w.findChild<QLabel*> ("projectHelp") != nullptr, "aucun projet : une phrase");

    section ("5. Ouvrir un projet (HUB2)");
    const hub::Project song { "Song 3", files[3], QDateTime::currentDateTime() };
    launched.clear();
    w.openProject (song);
    check (launched == QStringList { folder + "/Fuzzy DAW Pulses.app" } && given == QStringList { files[3] } && daw->state == AppCard::Opening, "DAW Pulses fermee : lancee avec le projet");
    w.openProject (song);
    check (launched.size() == 1, "encore un clic pendant qu'elle demarre : pas lancee deux fois");
    answer ({});
    running = { folder + "/Fuzzy DAW Pulses.app/Contents/MacOS/Fuzzy DAW Pulses" };
    w.refreshApps();
    check (daw->state == AppCard::Running, "elle est ouverte");
    launched.clear();
    QUdpSocket fake;                                 // DAW Pulses, pour de faux
    fake.bind (QHostAddress::LocalHost, 57397);
    QStringList asked, ids;
    QString say = "ok", why;
    QObject::connect (&fake, &QUdpSocket::readyRead, &fake, [&]
    {
        while (fake.hasPendingDatagrams())
        {
            QByteArray data ((int) fake.pendingDatagramSize(), 0);
            fake.readDatagram (data.data(), data.size());
            QString address;
            QVariantList a;
            if (! fuzzy::osc::parse (data, address, a) || address != "/fuzzy/open") continue;
            asked << a[0].toString();
            ids << a[1].toString();
            if (say == "deaf" && asked.size() < 3) continue;          // les deux premiers messages se perdent
            if (say != "mute") fake.writeDatagram (fuzzy::osc::message ("/fuzzy/opened", { a[1], say == "deaf" ? "ok" : say, why }), QHostAddress::LocalHost, (quint16) a[2].toInt());
        }
    });
    w.openProject (song);
    wait (100);
    check (asked == QStringList { files[3] } && w.message->text().contains ("sent to DAW Pulses") && launched == QStringList { folder + "/Fuzzy DAW Pulses.app" } && given.isEmpty(), "deja ouverte : elle recoit le projet, sa fenetre passe devant");
    asked.clear(); ids.clear();
    say = "deaf";
    w.openProject (song);
    wait (1100);
    check (asked.size() == 3 && ids[0] == ids[2] && w.message->text().contains ("sent to DAW Pulses"), "messages perdus : redemande, avec le meme numero");
    say = "error"; why = "an export is running";
    w.openProject (song);
    wait (100);
    check (w.message->text().contains ("an export is running"), "elle refuse : la raison est affichee");
    say = "mute";
    launched.clear();
    w.openProject (song);
    w.openProject (song);
    wait (2200);
    check (w.message->text().contains ("0.9.34") && launched.isEmpty(), "pas de reponse (vieille version) : c'est dit, rien n'est lance en double");
    say = "ok"; why.clear();
    running = { other + "/build/Fuzzy DAW Pulses.app/Contents/MacOS/Fuzzy DAW Pulses" };
    w.refreshApps();
    w.openProject (song);
    wait (100);
    check (launched == QStringList { other + "/build/Fuzzy DAW Pulses.app" } && w.message->text().contains ("sent to"), "ouverte depuis le dossier de compilation : c'est celle-la qui recoit, pas une deuxieme");
    running.clear();
    const auto plist = [&] (const char* v) { QFile f (folder + "/Fuzzy DAW Pulses.app/Contents/Info.plist"); if (f.open (QIODevice::WriteOnly)) f.write (QByteArray ("<dict>\n<key>CFBundleShortVersionString</key>\n\t<string>") + v + "</string></dict>"); };
    launched.clear();
    plist ("0.9.33");
    w.openProject (song);
    check (launched.isEmpty() && w.message->text().contains ("0.9.33"), "version trop vieille : dit, au lieu d'ouvrir un autre morceau");
    plist ("0.10.0");
    w.openProject (song);
    check (launched.size() == 1, "0.10.0 est plus recente que 0.9.34 : lancee");
    answer ("no");
    w.refreshApps();

    section ("6. Settings");
    {
        SettingsDialog d (&w);
        d.QWidget::show();
        wait (100);
        d.grab().save (shots + "/hub_settings.png");
        check (d.findChild<QLabel*> ("place_commander")->text() == "Chosen by hand" && d.findChild<QPushButton*> ("auto_commander")->isVisible() && ! d.findChild<QPushButton*> ("auto_daw")->isVisible(), "la place choisie a la main se voit");
        press (d.findChild<QPushButton*> ("auto_commander"));
        check (commander->state == AppCard::Missing && d.findChild<QLabel*> ("place_commander")->text() == "Not found", "Automatic : la place est oubliee");
        w.choose = [&] (const hub::App&) { return other + "/run_macos.command"; };
        press (d.findChild<QPushButton*> ("change_commander"));
        check (commander->state == AppCard::Installed, "Locate... depuis Settings");
        d.findChild<QCheckBox*> ("window/coming")->setChecked (false);
        check (! w.coming->isVisible(), "applis pas pretes : cachees");
        d.findChild<QCheckBox*> ("window/minimize")->setChecked (true);
        d.findChild<QComboBox*> ("profileBox")->setCurrentIndex (1);
        check (w.profile->text().contains ("Light") && hub::profile() == hub::Light, "profil choisi : Light");
    }
    press (daw);
    answer ({});
    running << folder + "/Fuzzy DAW Pulses.app/Contents/MacOS/Fuzzy DAW Pulses";
    w.refreshApps();
    check (w.isMinimized(), "case cochee : le Hub se range quand l'appli est ouverte");
    w.showNormal();

    section ("7. La machine, les tailles");
    using hub::Machine;
    check (hub::profileOf (Machine { "M2", 8, 16, true, true }) == hub::Pro && hub::profileOf (Machine { "Ryzen", 16, 32, false, true }) == hub::Standard && hub::profileOf (Machine { "Pi 5", 4, 8, true, false }) == hub::Light && hub::profileOf (Machine { "Mac", 2, 4, false, true }) == hub::Light && hub::profileOf (Machine { "M1", 8, 8, true, true }) == hub::Pro, "M1 et M2 : Pro ; Ryzen : Standard ; Pi 5 et 4 Go : Light");
    wait (1500);
    check (w.ram->value() > 0 && w.disk->text().endsWith ("GB free") && hub::machine().cores > 0 && hub::machine().memoryGB > 0.5, "memoire, disque, processeur : " + w.chip->text() + ", " + w.disk->text());
    check (! hub::runningPrograms().isEmpty() && hub::isRunning (QCoreApplication::applicationFilePath(), hub::runningPrograms()), "vraie liste des programmes : ce test s'y trouve");
    for (const QSize z : { QSize (900, 560), QSize (1280, 720), QSize (1600, 1000) })
    {
        w.resize (z);
        wait (60);
        bool ok = true;
        for (auto* a : w.cards) for (auto* b : w.cards) ok &= a == b || ! a->geometry().intersects (b->geometry());
        check (ok && editor->mapTo (&w, QPoint (editor->width(), 0)).x() <= w.width() - 20 - 300 - 24 && w.size() == z, QString ("fenetre %1 x %2 : rien ne se touche").arg (z.width()).arg (z.height()));
        w.grab().save (shots + QString ("/hub_%1.png").arg (z.width()));
    }
    section ("8. Les themes (TH1)");
    {
        namespace T = fuzzy::theme;
        using T::Choice;
        check (T::look == T::Look::dark && HubWindow::themeChoice() == Choice::dark && HubWindow::appsChoice() == Choice::hub && T::commonChoice() == Choice::dark && QFile::exists (T::commonFile()), "au depart : Dark, et les applis comme le Hub");
        w.resize (960, 640);
        const auto still = [&] { w.setFocus(); wait (60); w.cpu->set (0); w.ram->set (0); w.disk->clear(); return w.grab().toImage(); };
        wait (6200);                                  // le dernier message s'efface
        const QImage dark = still();
        SettingsDialog d (&w);
        d.QWidget::show();
        auto *hubBox = d.findChild<QComboBox*> ("theme/hub"), *apps = d.findChild<QComboBox*> ("theme/apps");
        check (hubBox->count() == 4 && apps->count() == 5 && hubBox->currentText() == "Dark" && apps->currentText() == "Same as the Hub", "deux reglages : le Hub, et les autres applis");
        const auto choose = [&] (QComboBox* b, const char* n) { b->setCurrentIndex (b->findText (n)); wait (30); };
        const auto left = [&] (const QStringList& old)
        {
            QStringList bad;
            for (QWidget* x : QApplication::allWidgets())
            {
                const auto* l = qobject_cast<QLabel*> (x);
                for (const QString& c : old) if (x->styleSheet().contains (c) || (l != nullptr && l->text().contains ("color:" + c))) bad << c + " " + x->styleSheet();
            }
            for (const QString& b : bad) std::printf ("  reste : %s\n", qPrintable (b));
            return bad.isEmpty();
        };
        const auto mine = [] { return QStringList { T::css (T::soft), T::css (T::text), T::css (T::orangeText), T::css (T::dim), T::css (T::bar) }; };
        w.say ("Something to read");
        for (const char* n : { "Light", "High Contrast" })
        {
            const QStringList old = mine();
            choose (hubBox, n);
            check (left (old) && T::commonChoice() == HubWindow::themeChoice() && T::look == (n[0] == 'L' ? T::Look::light : T::Look::contrast), QString (n) + " : tout suit, et les applis recoivent le meme");
            w.grab().save (shots + QString ("/hub_theme_%1.png").arg (n[0]));
            d.grab().save (shots + QString ("/hub_settings_%1.png").arg (n[0]));
        }
        choose (apps, "Light");
        check (T::commonChoice() == Choice::light && T::look == T::Look::contrast, "un theme choisi pour les applis : le Hub garde le sien");
        choose (hubBox, "Dark");
        check (T::commonChoice() == Choice::light && T::look == T::Look::dark, "le Hub change : les applis gardent le leur");
        choose (apps, "System");
        check (T::commonChoice() == Choice::system, "System pour les applis : chacune suit l'ordinateur");
        choose (apps, "Same as the Hub");
        check (T::commonChoice() == Choice::dark, "de nouveau comme le Hub");
        choose (hubBox, "Light");
        {
            QFile::remove (T::commonFile());
            HubWindow v;
            check (T::look == T::Look::light && T::commonChoice() == Choice::light, "retenu a l'ouverture suivante, et le fichier commun est refait");
        }
        choose (hubBox, "Dark");
        d.close();
        for (QLabel* l : { w.message }) l->clear();
        wait (6200);
        const QImage again = still();
        dark.save (shots + "/hub_theme_D0.png");
        again.save (shots + "/hub_theme_D.png");
        int other = dark.size() == again.size() ? 0 : -1;
        for (int y = 0; y < dark.height() && other >= 0; ++y) for (int x = 0; x < dark.width(); ++x) other += dark.pixel (x, y) != again.pixel (x, y);
        check (other == 0, QString ("retour a Dark : la meme image qu'au depart (%1 points)").arg (other));
        qputenv ("FUZZY_THEME_FILE", "/proc/nowhere/theme.json");
        w.applyTheme();
        check (w.message->text().contains ("cannot be written"), "fichier commun impossible a ecrire : c'est dit");
        qputenv ("FUZZY_THEME_FILE", (tmp.path() + "/shared/theme.json").toUtf8());
    }
    w.close();
    HubWindow again;
    check (again.size() == QSize (1600, 1000) || again.width() >= 900, "au lancement suivant : sa taille est retrouvee");
    std::printf ("\nhub_test : %d controles, %d echec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
