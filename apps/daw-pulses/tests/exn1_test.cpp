// EXN1 (28/12) : noms des fichiers exportes (_loop, _norm, _audio avant « .wav »), et fichiers deja presents : Replace, Keep Both, Cancel
#include <functional>
#include <memory>
#include <vector>
#include <QtWidgets>
#include "harness.h"
#include "transport.h"

FT_TEST_MAIN ("exn1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    w->engine->audio.rate = 48000;
    w->project.name = "TEST";
    w->project.file = tmp.path() + "/P.fuzzy/project.json";
    QDir().mkpath (tmp.path() + "/P.fuzzy");
    seq::Scene sc;
    sc.used = true;
    sq.setScene (0, sc);
    sq.setSong ({ { 0, 1, 1 }, { 0, 1, 1 } });
    sq.setSongLoopRange (1, 1);
    w->state.groupLabel[0] = "Kick";
    session::MultiTrack t;
    t.name = "Voice";
    session::Clip k;
    k.file = "/x/a.wav";
    k.length = 2;
    k.keep = 2;
    t.clips = { k };
    w->state.multi = { t };

    // Demande un export ; rend les chemins demandes au moteur
    const auto start = [&] (bool loop, bool audio, bool norm)
    {
        fake.clear();
        w->startExport (loop, true, true, 0, 24, true, audio, norm);
        ft::wait (40);
        QStringList l;
        for (const auto& x : fake.only ("/fuzzy/proto/export/start")) for (int i = 1; i < x.args.size(); ++i) if (x.args[i].toString().endsWith (".wav")) l << x.args[i].toString();
        return l;
    };
    const auto names = [] (const QStringList& l) { QStringList n; for (const auto& p : l) n << QFileInfo (p).fileName(); return n; };
    const auto end = [&] { w->exportRun.phase = 4; w->finishExport (false, 0, 0, 0, {}); };

    ft::section ("1. Les noms");
    struct Case { bool loop; bool audio; bool norm; QString mix; QString group; QString track; };
    for (const Case& c : { Case { false, false, false, "TEST - Mix.wav", "Group A - Kick.wav", "Multi 1 - Voice.wav" },
                           Case { true, false, false, "TEST - Mix_loop.wav", "Group A - Kick_loop.wav", "Multi 1 - Voice_loop.wav" },
                           Case { false, false, true, "TEST - Mix_norm.wav", "Group A - Kick_norm.wav", "Multi 1 - Voice_norm.wav" },
                           Case { true, false, true, "TEST - Mix_loop_norm.wav", "Group A - Kick_loop_norm.wav", "Multi 1 - Voice_loop_norm.wav" },
                           Case { false, true, true, "TEST - Audio_norm.wav", "", "Multi 1 - Voice_audio_norm.wav" } })
    {
        const QStringList n = names (start (c.loop, c.audio, c.norm));
        end();
        ft::check (n.value (0) == c.mix && (c.group.isEmpty() || n.contains (c.group)) && n.contains (c.track) && n.last() == QString ("Bus 4") + c.track.mid (15),
                   QStringList { n.value (0), c.track, n.value (n.size() - 1) }.join (", "));
    }

    ft::section ("2. Fichiers deja la");
    // Le dossier porte l'heure a la seconde : on prepare ceux des 20 prochaines secondes
    const auto write = [] (const QString& path, const QByteArray& what) { QDir().mkpath (QFileInfo (path).absolutePath()); QFile f (path); if (f.open (QIODevice::WriteOnly)) f.write (what); };
    const auto read = [] (const QString& path) { QFile f (path); return f.open (QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const auto prepare = [&]
    {
        QDir (w->exportBase()).removeRecursively();
        for (int s = 0; s < 20; ++s)
        {
            const QString d = w->exportBase() + "/TEST " + QDateTime::currentDateTime().addSecs (s).toString ("yyyy-MM-dd HH'h'mm'm'ss") + " loop/";
            write (d + "TEST - Mix_loop.wav", "old mix");
            write (d + "Group A - Kick_loop.wav", "old kick");
        }
    };
    const auto answer = [&] (const QString& button)
    {
        auto text = std::make_shared<QString>();
        QTimer::singleShot (150, w.get(), [text, button]
        {
            auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget());
            if (! b) return;
            *text = b->text();
            if (qEnvironmentVariableIsSet ("SHOT_DIR")) b->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/exn1.png");
            for (auto* x : b->buttons()) if (x->text().remove ('&') == button) { x->click(); return; }
            b->reject();
        });
        return text;
    };
    prepare();
    auto text = answer ("Cancel");
    w->transport->setMetronome (true);
    QStringList l = start (true, false, false);
    ft::check (text->contains ("2 file") && text->contains ("TEST - Mix_loop.wav") && text->contains ("Group A - Kick_loop.wav"), "la question vient avant l'export : " + text->section ("\n", 0, 0));
    ft::check (l.isEmpty() && w->exportRun.phase == 0 && w->transport->metronome(), "Cancel : rien n'est lance ni change");

    prepare();
    text = answer ("Keep Both");
    l = start (true, false, false);
    ft::check (names (l).contains ("TEST - Mix_loop 2.wav") && names (l).contains ("Group A - Kick_loop 2.wav") && read (QFileInfo (l.value (0)).absolutePath() + "/TEST - Mix_loop.wav") == "old mix", "Keep Both : " + names (l).value (0) + ", l'ancien reste");
    end();

    prepare();
    text = answer ("Replace");
    l = start (true, false, false);
    ft::check (names (l).value (0) == "TEST - Mix_loop.wav" && ! QFile::exists (l.value (0)) && w->exportRun.previous.size() == 2, "Replace : les anciens sont gardes a cote pendant l'export");
    write (l.value (0), "half");
    w->cancelExport();
    emit w->engine->exportDone (false, 0, 0, 0, {});
    ft::wait (60);
    ft::check (w->exportRun.phase == 0 && read (l.value (0)) == "old mix" && read (l.value (1)) == "old kick" && ! QFile::exists (l.value (0) + ".previous"), "puis Cancel : les anciens reviennent");

    prepare();
    text = answer ("Replace");
    l = start (true, false, false);
    write (l.value (0), "new mix");
    w->exportRun.phase = 4;
    QTimer::singleShot (150, [] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) b->reject(); });
    emit w->engine->exportDone (true, 0.5, 0, 1, { l.value (0) });
    ft::wait (220);
    ft::check (read (l.value (0)) == "new mix" && ! QFile::exists (l.value (1)) && QDir (QFileInfo (l.value (0)).absolutePath()).entryList (QDir::Files).size() == 1, "export fini : remplaces, rien d'autre ne reste");
})
