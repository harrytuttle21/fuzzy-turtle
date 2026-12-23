// P3a (23/12) : Settings > Plugins > Manager > Test Separate Processes : la fenetre, le compte rendu, Stop, Play. Ici un faux
// moteur en shell ; la vraie mesure est verifiee par process_link_tests (prototypes/pad-sound).
#include "harness.h"
#include "plugins.h"
#include "plugin_tester.h"

#include <QClipboard>
#include <QPlainTextEdit>

namespace
{
void put (const QString& path, const QByteArray& text)
{
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    f.close();
    QFile::setPermissions (path, QFile::permissions (path) | QFile::ExeOwner);
}
QString plug (const QString& path, const char* name)
{
    put (path, "<FUZZYPLUGIN name=\"" + QByteArray (name) + "\"><PLUGIN name=\"" + name + "\" format=\"VST3\" file=\"/x.vst3\" isInstrument=\"1\"/></FUZZYPLUGIN>");
    return path;
}
}

FT_TEST_MAIN ("p3a_process_test", {
    ft::FakeEngine fake;
    QTemporaryDir dir;
    const QString log = dir.path() + "/log.txt", engine = dir.path() + "/engine.sh";
    put (engine, ("#!/bin/sh\n[ \"$1\" = --test-processes ] || exit 0\necho \"$@\" > '" + log + "'\n"
                  "echo 'STEP 0 empty processes: 1'\necho 'LINE Computer: Mac'\necho 'LINE '\necho 'LINE 1 process: average 0.02 ms'\n"
                  "[ -f '" + dir.path() + "/slow' ] && exec sleep 30\n"
                  "[ -f '" + dir.path() + "/bad' ] && exit 2\n"
                  "echo 'LINE RESULT: OK, no late block'\necho PASS\n").toUtf8());
    auto w = ft::makeWindow();
    qputenv ("FUZZY_ENGINE", engine.toUtf8());
    w->state.samples[0] = plug (dir.path() + "/a b.fzplugin", "Keys");
    w->state.samples[5] = w->state.samples[0];
    w->state.fxPath[16][0] = plug (dir.path() + "/verb.fzplugin", "Verb");
    ft::check (w->projectPluginFiles().size() == 3, "3 plugins ouverts : 3 fichiers (le meme sur 2 pads compte 2 fois)");
    std::unique_ptr<QWidget> page (w->prefPlugins());
    page->findChild<QPushButton*> ("testSeparate")->click();
    ft::wait (30);
    auto* d = w->findChild<QDialog*> ("processTest");
    ft::check (d != nullptr, "le bouton du Manager ouvre la fenetre");
    auto* start = d->findChild<QPushButton*> ("startProcessTest");
    auto* stop = d->findChild<QPushButton*> ("stopProcessTest");
    auto* copy = d->findChild<QPushButton*> ("copyProcessTest");
    auto* report = d->findChild<QPlainTextEdit*> ("processReport");
    auto* status = d->findChild<QLabel*> ("processStatus");
    const auto end = [&] { for (int k = 0; k < 200 && w->processTest; ++k) ft::wait (20); };
    ft::check (start->isEnabled() && ! stop->isEnabled() && ! copy->isEnabled(), "au depart : Start seulement");
    start->click();
    end();
    ft::check (report->toPlainText().contains ("Computer: Mac\n\n1 process: average 0.02 ms\nRESULT: OK"), "compte rendu montre, lignes vides gardees");
    ft::check (status->text().startsWith ("Finished") && start->isEnabled() && copy->isEnabled(), "fini : " + status->text());
    QFile f (log);
    f.open (QIODevice::ReadOnly);
    const QString args = QString::fromUtf8 (f.readAll());
    ft::check (args.startsWith ("--test-processes --buffer ") && args.contains (" --rate ") && args.contains ("--files " + dir.path() + "/a b.fzplugin")
                   && args.trimmed().endsWith ("verb.fzplugin"), "tampon, frequence et fichiers donnes : " + args.left (60));
    copy->click();
    ft::check (QGuiApplication::clipboard()->text().startsWith ("Computer: Mac"), "Copy Result");
    d->grab().save ("p3a_fenetre.png");
    put (dir.path() + "/slow", "1");
    start->click();
    ft::wait (300);
    ft::check (w->processTest && stop->isEnabled() && ! start->isEnabled() && status->text().startsWith ("0%"), "en cours : " + status->text());
    stop->click();
    ft::check (! w->processTest && status->text() == "Test stopped.", "Stop");
    start->click();
    ft::wait (200);
    w->transport->play();
    ft::wait (50);
    ft::check (! w->processTest && status->text().contains ("playback started"), "Play arrete l'essai");
    w->transport->stop();
    start->click();
    ft::wait (200);
    d->close();
    ft::wait (100);
    ft::check (! w->processTest && ! w->findChild<QDialog*> ("processTest"), "fenetre fermee : essai arrete");
    QFile::remove (dir.path() + "/slow");
    put (dir.path() + "/bad", "1");
    w->showProcessTest();
    d = w->findChild<QDialog*> ("processTest");
    d->findChild<QPushButton*> ("startProcessTest")->click();
    end();
    ft::check (d->findChild<QLabel*> ("processStatus")->text().contains ("before the end"), "arret imprevu : dit, et ce qui est mesure reste");
    w->startProcessTest();
    w.reset();
    ft::check (true, "fermer l'appli pendant l'essai");
})
