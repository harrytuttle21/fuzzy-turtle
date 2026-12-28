// NOR1 (27/12) : File > Export Audio > « Normalize » : la case, l'ordre au moteur, la fenetre d'attente, Cancel, le compte rendu ;
// et l'avertissement de saturation (4a) quand la case est eteinte. Le son lui-meme : normalize_tests (moteur).
#include <functional>
#include <memory>
#include <vector>
#include <QtWidgets>
#include "harness.h"
#include "transport.h"

FT_TEST_MAIN ("nor1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    w->engine->audio.rate = 48000;
    w->transport->setBpm (240);
    w->project.file = tmp.path() + "/P.fuzzy/project.json";
    QDir().mkpath (tmp.path() + "/P.fuzzy");
    seq::Scene sc;
    sc.used = true;
    sq.setScene (0, sc);
    sq.setSong ({ { 0, 1, 1 } });                    // une mesure : 1 s
    const auto shot = [] (const char* name, QWidget* d) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) d->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };

    // La fenetre : coche ou pas, puis Export ou Cancel
    struct Seen { bool there = false; bool on = false; };
    const auto window = [&] (bool tick, bool go)
    {
        auto s = std::make_shared<Seen>();
        QTimer::singleShot (150, w.get(), [s, tick, go, shot]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            if (! d) return;
            auto* b = d->findChild<QCheckBox*> ("exportNormalize");
            s->there = b != nullptr;
            s->on = b && b->isChecked();
            if (b) b->setChecked (tick);
            for (auto* t : d->findChildren<QSpinBox*>()) t->setValue (0);
            if (tick) shot ("nor1.png", d);
            go ? d->accept() : d->reject();
        });
        w->exportAudio();
        return *s;
    };
    // Fait finir l'export, rend le texte du compte rendu
    const auto finish = [&] (bool ok, double peak, const QStringList& files, const char* name)
    {
        auto text = std::make_shared<QString>();
        QTimer::singleShot (150, w.get(), [text, shot, name] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { *text = b->text(); shot (name, b); b->reject(); } });
        emit w->engine->exportDone (ok, peak, 0, 1.0, files);
        ft::wait (220);
        return *text;
    };
    const auto playAll = [&]
    {
        emit w->engine->exportReady (48000);
        QElapsedTimer t;
        t.start();
        while (w->exportRun.phase < 4 && t.elapsed() < 5000) ft::wait (10);
    };
    const auto asked = [&] { const auto l = fake.only ("/fuzzy/proto/export/start"); return l.empty() ? QVariantList() : l[0].args; };

    ft::section ("1. La case");
    Seen s = window (false, true);
    ft::check (s.there && ! s.on, "eteinte au depart");
    ft::wait (60);
    ft::check (asked().size() == 38 && asked().last().toString().isEmpty() && ! w->exportRun.normalize, "eteinte : le meme ordre qu'avant");
    playAll();
    QString text = finish (true, 0.9, { "/x/Mix.wav" }, "nor1-a.png");
    ft::check (! text.contains ("Warning") && ! text.contains ("Normalized"), "mix sous 0 dB : rien a dire");

    ft::section ("2. Normaliser");
    fake.clear();
    window (true, true);
    ft::wait (60);
    ft::check (asked().size() == 39 && asked().last().toInt() == 1 && w->exportRun.normalize, "cochee : demande au moteur, apres les chemins");
    playAll();
    ft::check (w->exportRun.phase == 4 && fake.count ("/fuzzy/proto/export/stop") == 1, "le morceau est fini, le moteur ferme");
    emit w->engine->exportNormalizing (0.4, 2.0, 2.0);
    ft::wait (260);
    ft::check (w->exportRun.dialog && w->exportRun.dialog->labelText().contains ("Normalizing... 40 %") && w->exportRun.dialog->value() == 400, "la fenetre dit : " + (w->exportRun.dialog ? w->exportRun.dialog->labelText() : QString()));
    ft::check (std::abs (w->exportProgress() - 0.4) < 1e-9, "la Maschine aussi (40 %)");
    w->exportRun.news -= std::chrono::seconds (5);
    emit w->engine->exportNormalizing (0.8, 2.0, 2.0);
    w->exportRun.news -= std::chrono::seconds (4);
    ft::wait (260);
    ft::check (w->exportRun.phase == 4, "long, mais le moteur donne des nouvelles : on attend");
    text = finish (true, 0.446, { "/x/Mix.wav", "/x/Group A.wav" }, "nor1-b.png");
    ft::check (text.contains ("Normalized: +6.0 dB") && ! text.contains ("other files") && ! text.contains ("Warning"), text.section ("\n\n", 2));
    ft::check (window (false, false).on, "la case est gardee pour la prochaine fois");

    ft::section ("3. Mix trop fort");
    w->startExport (false, true, false, 0, 24, false, false, true);
    playAll();
    emit w->engine->exportNormalizing (1.0, 0.5, 0.25);
    text = finish (true, 1.78, { "/x/Mix.wav", "/x/Group A.wav" }, "nor1-c.png");
    ft::check (text.contains ("Normalized: -6.0 dB") && text.contains ("The other files: -12.0 dB") && ! text.contains ("Warning"), text.section ("\n\n", 2));
    for (const int bits : { 24, 32 })
    {
        w->startExport (false, false, false, 0, bits);
        playAll();
        text = finish (true, 1.2, { "/x/Mix.wav" }, "nor1-d.png");
        ft::check (text.contains ("goes 1.6 dB over the limit") && text.contains ("tick Normalize"), QString ("sans la case, %1 bits : ").arg (bits) + text.section ("\n\n", 2));
    }

    ft::section ("4. Cancel, silence du moteur");
    fake.clear();
    w->startExport (false, false, false, 0, 24, false, false, true);
    playAll();
    emit w->engine->exportNormalizing (0.2, 2.0, 2.0);
    w->cancelExport();
    ft::wait (260);
    ft::check (fake.count ("/fuzzy/proto/export/cancel") == 1 && w->exportRun.dialog && w->exportRun.dialog->labelText().contains ("Cancelling"), "Cancel pendant la fin : dit au moteur");
    const QString late = tmp.path() + "/Mix.wav";
    QFile f (late);
    ft::check (f.open (QIODevice::WriteOnly), "un fichier fini juste avant");
    f.close();
    emit w->engine->exportDone (true, 0.5, 0, 1, { late });
    ft::wait (60);
    ft::check (w->exportRun.phase == 0 && ! QFile::exists (late), "Cancel arrive trop tard : le fichier est efface, comme annonce");
    w->startExport (false, false, false, 0, 24, false, false, true);
    playAll();
    emit w->engine->exportNormalizing (0.2, 2.0, 2.0);
    QString error;
    QTimer::singleShot (400, w.get(), [&error] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { error = b->text(); b->reject(); } });
    w->exportRun.news -= std::chrono::seconds (7);
    ft::wait (700);
    ft::check (w->exportRun.phase == 0 && error.contains ("did not close"), "plus de nouvelles depuis 6 s : on rend la main");

    ft::section ("5. La place sur le disque");
    ft::check (std::abs (MainWindow::exportSpace (60, 48000, 1, 24) / 1e6 - 40.32) < 0.01, "une minute, un fichier : 23 Mo de travail et 17 pour le fichier fini");
    ft::check (w->exportBase() == QDir (tmp.path() + "/P.fuzzy").filePath ("Exports"), "le dossier des exports n'a pas change");
})
