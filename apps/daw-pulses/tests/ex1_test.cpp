// EX1 (27/12) : File > Export Audio > « Multi Audio only » : Song vide, aucune note, arret a la fin du dernier bloc, tout revient
// comme avant ; avertissement si l'audio depasse la fin de la Song.
#include <functional>
#include <memory>
#include <vector>
#include <QtWidgets>
#include "harness.h"
#include "transport.h"

FT_TEST_MAIN ("ex1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    auto& sq = w->sequencer;
    ft::giveInstruments (*w, 0);
    w->transport->setBpm (120);
    w->project.file = tmp.path() + "/P.fuzzy/project.json";
    QDir().mkpath (tmp.path() + "/P.fuzzy");
    // Un pattern plein de notes : on ne doit pas l'entendre
    seq::Cell c;
    c.note = 60;
    for (int r = 0; r < 16; ++r) sq.setCell (0, r, 0, c);
    const auto clip = [] (double start, double keep) { session::Clip k; k.file = "/x/a.wav"; k.start = start; k.length = 100; k.keep = keep; return k; };
    const auto track = [] (const QString& name, QVector<session::Clip> clips) { session::MultiTrack t; t.name = name; t.clips = clips; return t; };

    // Ouvre la fenetre d'export, la regarde, la ferme
    struct Seen { bool shown = false; bool song = false; bool alone = false; bool aloneOn = false; bool cut = false; bool groups = false; QString text; QString cutText; QString box; };
    const auto look = [&]
    {
        auto s = std::make_shared<Seen>();
        QTimer::singleShot (200, w.get(), [s]
        {
            QWidget* m = QApplication::activeModalWidget();
            if (auto* box = qobject_cast<QMessageBox*> (m)) { s->box = box->text(); box->reject(); return; }
            auto* d = qobject_cast<QDialog*> (m);
            if (! d) return;
            s->shown = true;
            const auto radios = d->findChildren<QRadioButton*>();
            auto* alone = d->findChild<QRadioButton*> ("exportAlone");
            s->song = radios.value (0)->isEnabled();
            s->alone = alone->isEnabled();
            s->aloneOn = alone->isChecked();
            s->text = alone->text();
            s->cut = d->findChild<QLabel*> ("exportCut")->isVisible();
            s->cutText = d->findChild<QLabel*> ("exportCut")->text();
            if (qEnvironmentVariableIsSet ("SHOT_DIR") && s->cut) d->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/ex1.png");
            alone->click();
            for (auto* b : d->findChildren<QCheckBox*>()) if (b->text().contains ("each group")) s->groups = b->isEnabled();
            d->reject();
        });
        w->exportAudio();
        return *s;
    };

    ft::section ("1. La fenetre");
    w->engine->audio.rate = 48000;
    sq.setSong ({});
    Seen s = look();
    ft::check (! s.shown && s.box.contains ("Nothing to export"), "Song vide et aucun audio : " + s.box);
    st.multi = { track ("Voice", { clip (0.5, 1.0) }), track ("Muted", { clip (0, 60) }) };
    st.multi[1].mute = true;
    ft::check (std::abs (w->audioEnd() - 1.5) < 1e-9, "fin : le dernier bloc qu'on entend, pas celui d'une piste coupee");
    s = look();
    ft::check (s.shown && ! s.song && s.alone && s.aloneOn && ! s.cut && ! s.groups, "Song vide : Multi Audio seul, deja choisi, sans fichiers de groupes : " + s.text);
    st.audioMute = true;
    ft::check (w->audioEnd() == 0, "tout l'audio coupe : rien");
    st.audioMute = false;
    seq::Scene sc;
    sc.used = true;
    sq.setScene (0, sc);
    sq.setSong ({ { 0, 1, 1 } });                    // une mesure : 2 s
    s = look();
    ft::check (s.song && ! s.aloneOn && ! s.cut, "avec une Song : elle est choisie ; l'audio finit avant, rien a dire");
    st.multi[0].clips.append (clip (10, 4));
    s = look();
    ft::check (s.cut && s.cutText.contains ("0:12") && s.cutText.contains ("to the end of the audio"), "l'audio depasse : " + s.cutText);
    st.multi[0].clips.removeLast();

    ft::section ("2. L'export, Song vide");
    sq.setSong ({});
    w->setSongMode (false);
    sq.setSongLoop (true);
    w->transport->setMetronome (true);
    w->transport->setMultiFollowsSong (true);
    fake.clear();
    w->startExport (false, true, true, 0, 24, false, true);
    ft::wait (60);
    const auto start = fake.only ("/fuzzy/proto/export/start");
    QStringList paths;
    for (const auto& a : start.empty() ? QVariantList() : start[0].args) if (! a.toString().isEmpty() && a.toString().endsWith (".wav")) paths << QFileInfo (a.toString()).fileName();
    ft::check (paths == QStringList { w->project.name + " - Audio.wav", "Multi 1 - Voice_audio.wav", "Multi 2 - Muted_audio.wav" }, "fichiers : " + paths.join (", "));
    ft::check (fake.count ("/fuzzy/proto/clip/play") == 0 && ! w->transport->playing(), "il attend le moteur");
    fake.clear();
    QElapsedTimer time;
    time.start();
    emit w->engine->exportReady (48000);
    ft::check (w->transport->playing() && ! sq.songMode(), "lecture, sans PLAY SONG");
    ft::wait (900);
    ft::check (w->transport->playing() && fake.hits().empty() && fake.count ("/fuzzy/proto/click") == 0, "aucune note, aucun metronome");
    while (w->transport->playing() && time.elapsed() < 4000) ft::wait (10);
    const qint64 took = time.elapsed();
    ft::check (took >= 1590 && took < 2000, QString ("arret tout seul a la fin du dernier bloc : %1 ms pour 1500").arg (took));
    ft::wait (120);
    ft::check (w->exportRun.phase == 4 && ! w->exportRun.cancelled && fake.count ("/fuzzy/proto/export/stop") == 1, "le moteur ferme les fichiers");
    QTimer::singleShot (150, [] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) b->reject(); });
    emit w->engine->exportDone (true, 0.5, 0, 1.5, { "/x/Audio.wav" });
    ft::wait (250);
    ft::check (w->exportRun.phase == 0 && ! sq.songMode() && sq.songLoop() && w->transport->metronome() && w->transport->multiFollowsSong(), "tout revient comme avant");

    ft::section ("3. Apres : la lecture normale");
    fake.clear();
    w->transport->play();
    ft::wait (700);
    ft::check (w->transport->playing() && ! fake.hits().empty(), "les patterns jouent de nouveau");
    w->transport->stop();

    ft::section ("4. PLAY SONG allume, puis Cancel");
    sq.setSong ({ { 0, 1, 4 } });
    w->setSongMode (true);
    fake.clear();
    w->startExport (false, false, false, 0, 24, false, true);
    ft::wait (30);
    emit w->engine->exportReady (48000);
    ft::wait (400);
    ft::check (w->transport->playing() && fake.hits().empty() && ! sq.songMode(), "la Song ne joue pas non plus");
    w->cancelExport();
    emit w->engine->exportDone (false, 0, 0, 0, {});
    ft::wait (100);
    ft::check (w->exportRun.phase == 0 && ! w->transport->playing() && sq.songMode() && fake.count ("/fuzzy/proto/export/cancel") == 1, "Cancel : arrete, PLAY SONG rallume");

    ft::section ("5. L'export de la Song n'a pas change");
    sq.setSong ({ { 0, 1, 1 } });
    fake.clear();
    w->startExport (false, false, false, 0, 24);
    ft::wait (30);
    emit w->engine->exportReady (48000);
    ft::wait (700);
    ft::check (sq.songMode() && ! fake.hits().empty() && w->transport->multiFollowsSong(), "la Song joue, avec ses notes");
    time.restart();
    while (w->transport->playing() && time.elapsed() < 4000) ft::wait (10);
    ft::wait (50);
    ft::check (w->exportRun.phase >= 3 && w->transport->reachedSongEnd(), "et s'arrete a sa fin");
    w->cancelExport();
    emit w->engine->exportDone (false, 0, 0, 0, {});
    ft::wait (50);
})
