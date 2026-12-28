// ED2 (28/12) : Edit Sound : Stretch (mesures ou BPM, vers le tempo du projet) et Tune ; Start et End, limite de 30 s, projet, relecture ;
// et le curseur de lecture avec Reverse, qui allait a l'envers.
#include "harness.h"
#define private public
#define protected public
#include "loop_dialog.h"
#undef private
#undef protected

FT_TEST_MAIN ("ed2_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto file = [&] (const QString& name, const QByteArray& text = "x") { const QString p = tmp.path() + "/" + name; QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (text); return p; };
    const QString loop = file ("sons/Loop.wav", "RIFF original");
    const QString folder = tmp.path() + "/Live.fuzzy";
    file ("Live.fuzzy/project.json", "{}");
    w->project.file = folder + "/project.json";
    w->bpmBox->setValue (120);
    w->selectGroup (0);
    st.samples[0] = loop;
    st.playMode[0] = session::State::Loop;
    w->syncSamples();
    QUdpSocket talk;
    double length = 10.0;                             // le son sur le pad, tel que le dit le moteur : 4 mesures a 96
    const auto toApp = [&] (const QByteArray& m) { talk.writeDatagram (m, QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (50); };
    const auto peaks = [&] { QVariantList a { 0, 1, (float) length }; for (int i = 0; i < 256; ++i) a << (0.2f + 0.6f * (i % 16 < 3 ? 1.0f : 0.2f)); toApp (fuzzy::osc::message ("/fuzzy/proto/sample/peaks", a)); };
    const auto asks = [&] { ft::wait (30); std::vector<ft::OscMessage> l; for (const auto& m : fake.only ("/fuzzy/proto/sound/render")) if (m.arg (0) > 0) l.push_back (m); return l; };
    // Le moteur a fini : le WAV est la, et le pad le joue (nouvelle duree)
    const auto done = [&] (const ft::OscMessage& m, double seconds) { QFile f (m.args[2].toString()); f.open (QIODevice::WriteOnly); f.write ("RIFF " + QByteArray::number (m.args[9].toDouble()) + " " + QByteArray::number (m.args[10].toDouble())); f.close(); toApp (fuzzy::osc::message ("/fuzzy/proto/sound/render", { m.arg (0), 2, 1.0f, 1.0f, QString() })); length = seconds; peaks(); };
    const auto near = [] (double v, double x, double e = 0.002) { return std::abs (v - x) < e; };
    const auto edit = [&] (std::function<void (LoopDialog&)> inside)
    {
        fake.clear();
        QTimer::singleShot (60, w.get(), [&, inside]
        {
            auto* d = qobject_cast<LoopDialog*> (w->openLoopDialog);
            if (! ft::check (d != nullptr, "fenetre ouverte")) return;
            peaks();
            inside (*d);
            if (d->isVisible()) { ft::check (false, "la fenetre devait etre fermee"); d->reject(); }
        });
        w->editSound (1);
        ft::wait (40);
    };
    const auto later = [] { ft::wait (260); };
    const auto shot = [] (QWidget& d, const char* name) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) { ft::wait (30); d.grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); } };

    ft::section ("1. Stretch par le nombre de mesures");
    edit ([&] (LoopDialog& d)
    {
        ft::check (! d.barsBox->isEnabled() && ! d.stretch->isChecked() && d.newBpmBox->value() == 120, "eteint au depart ; New BPM : le tempo du projet");
        ft::check (near (d.barsBox->value(), 4) && near (d.bpmBox->value(), 96) && asks().empty(), "les mesures proposees se voient deja, sans rien changer");
        shot (d, "ed2-off.png");
        d.stretch->setChecked (true);
        ft::check (near (d.barsBox->value(), 4) && near (d.bpmBox->value(), 96), QString ("10 s : 4 mesures proposees, donc 96 BPM : %1 / %2").arg (d.barsBox->value()).arg (d.bpmBox->value()));
        later();
        auto m = asks();
        ft::check (m.size() == 1 && near (m[0].args[9].toDouble(), 0.8, 1e-5) && near (m[0].args[10].toDouble(), 0) && near (m[0].args[5].toDouble(), 8), "96 vers 120 : duree x 0,8, soit 8 s");
        done (m[0], 8.0);
        later();
        ft::check (asks().size() == 1 && d.source == 10.0, "la nouvelle duree ne relance rien");
        shot (d, "ed2.png");
        d.barsBox->setFocus();
        d.barsBox->selectAll();
        for (const auto& [key, text] : std::vector<std::pair<int, QString>> { { Qt::Key_2, "2" }, { Qt::Key_Return, "\r" } })
        {
            QKeyEvent press (QEvent::KeyPress, key, Qt::NoModifier, text);
            QApplication::sendEvent (d.barsBox, &press);
        }
        ft::check (d.isVisible() && ! d.closing && near (d.barsBox->value(), 2), "taper 2 puis Entree : le nombre est pris, la fenetre reste ouverte");
        ft::check (near (d.bpmBox->value(), 48), "2 mesures : 48 BPM");
        later();
        m = asks();
        ft::check (m.size() == 2 && near (m[1].args[9].toDouble(), 0.4, 1e-5) && m[1].args[1].toString() == loop, "refait depuis l'original");
        d.barsBox->setValue (4);
        later();
        m = asks();
        done (m.back(), 8.0);
        d.accept();
    });
    ft::check (QFileInfo (st.samples[0]).fileName() == "Loop_edit.wav" && st.edited (0) && st.soundEdit[0].bars == 4 && near (st.soundEdit[0].bpm, 96, 0.001) && st.soundEdit[0].newBpm == 120, "garde avec le son");

    ft::section ("2. Rouvrir, Start et End");
    edit ([&] (LoopDialog& d)
    {
        later();
        ft::check (d.stretch->isChecked() && near (d.source, 10, 0.001) && near (d.barsBox->value(), 4) && asks().empty(), "tout est la, rien a refaire");
        emit d.wave->loopChanged (0.0f, 0.5f);        // la moitie, mais toujours 4 mesures : le son est a 192
        ft::check (near (d.barsBox->value(), 4) && near (d.bpmBox->value(), 192), "Start / End change : les mesures restent, le BPM suit");
        later();
        auto m = asks();
        ft::check (m.size() == 1 && near (m[0].args[9].toDouble(), 1.6, 1e-5) && near (m[0].args[5].toDouble() - m[0].args[4].toDouble(), 8), "la zone jouee dure toujours 4 mesures a 120 : 8 s");
        d.bpmBox->setValue (96);
        ft::check (near (d.barsBox->value(), 2), "BPM tape : 96, donc 2 mesures dans la zone");
        emit d.wave->loopChanged (0.0f, 1.0f);
        ft::check (near (d.bpmBox->value(), 96) && near (d.barsBox->value(), 4), "BPM tape : c'est lui qui reste");
        d.reject();
    });
    ft::check (st.soundEdit[0].bars == 4 && st.loopEnd[0] == 1.0f, "Cancel : rien n'a change");
    w->bpmBox->setValue (140);
    edit ([&] (LoopDialog& d)
    {
        later();
        ft::check (d.newBpmBox->value() == 120 && asks().empty() && d.projectTempo->isEnabled() && d.projectTempo->text().contains ("140"), "tempo du projet change : le son reste a 120, le bouton propose 140");
        d.projectTempo->click();
        later();
        auto m = asks();
        ft::check (d.newBpmBox->value() == 140 && m.size() == 1 && near (m[0].args[9].toDouble(), 96.0 / 140, 1e-4) && ! d.projectTempo->isEnabled(), "un clic : refait a 140");
        d.reject();
    });

    ft::section ("3. Tune, fondus, Reverse, retour a l'original");
    edit ([&] (LoopDialog& d)
    {
        d.tuneBox->setValue (-3.5);
        d.fadeBoxes[1]->setValue (1000);
        later();
        auto m = asks();
        ft::check (m.size() == 1 && near (m[0].args[10].toDouble(), -3.5) && near (m[0].args[9].toDouble(), 0.8, 1e-4) && near (m[0].args[7].toDouble(), 1), "Tune avec Stretch ; fondu de 1 s dans le son etire");
        d.newBpmBox->setValue (240);
        ft::check (d.fadeBoxes[1]->value() == 1000, "un autre tempo : le fondu garde sa duree");
        st.soundReverse[0] = true;
        emit d.wave->loopChanged (0.25f, 1.0f);
        d.barsBox->setValue (3);
        later();
        m = asks();
        ft::check (near (m.back().args[4].toDouble(), 0) && near (m.back().args[5].toDouble(), 3) && near (m.back().args[6].toDouble(), 1), "Reverse : zone et fondu retournes, dans la nouvelle duree (4 s)");
        st.soundReverse[0] = false;
        d.original->click();
        ft::check (! d.stretch->isChecked() && d.tuneBox->value() == 0 && ! d.barsBox->isEnabled(), "Back to Original : Stretch et Tune eteints aussi");
        length = 10;
        d.reject();
        length = 8;
    });
    edit ([&] (LoopDialog& d) { d.stretch->setChecked (false); d.tuneBox->setValue (2); later(); auto m = asks(); ft::check (m.size() == 1 && m[0].args[9].toDouble() == 1.0 && near (m[0].args[5].toDouble(), 10), "Tune seul : la duree d'origine"); d.reject(); });

    ft::section ("4. Limites");
    w->setPadSample (0, 1, loop);
    length = 28;
    edit ([&] (LoopDialog& d)
    {
        d.stretch->setChecked (true);
        d.bpmBox->setValue (140);
        d.newBpmBox->setValue (120);
        later();
        ft::check (asks().empty() && d.editInfo->text().contains ("30 s") && d.editInfo->text().contains ("Audio"), "plus de 30 s : refuse, et dit quoi faire : " + d.editInfo->text());
        d.accept();
        ft::check (d.isVisible(), "OK : la fenetre reste");
        d.newBpmBox->setValue (150);
        later();
        ft::check (asks().size() == 1 && asks()[0].args[11].toDouble() == 0, "plus court : fait, tout le fichier");
        d.bpmBox->setValue (1000);
        later();
        d.newBpmBox->setValue (20);
        ft::check (d.outSeconds() <= 28 * 4.0001, "jamais plus de 4 fois la duree");
        d.reject();
    });
    length = 30;
    edit ([&] (LoopDialog& d) { d.stretch->setChecked (true); d.bpmBox->setValue (90); later(); auto m = asks(); ft::check (m.size() == 1 && near (m[0].args[11].toDouble(), 30), "long fichier sur un pad (30 s lues) : on etire ces 30 s, Start et End restent justes"); d.reject(); });
    st.playMode[0] = session::State::Audio;
    length = 200;
    edit ([&] (LoopDialog& d) { d.stretch->setChecked (true); d.bpmBox->setValue (150); d.newBpmBox->setValue (100); later(); ft::check (asks().size() == 1, "en mode Audio : plus de 30 s, permis"); d.reject(); });
    st.playMode[0] = session::State::Loop;
    length = 8;

    ft::section ("5. Projet");
    w->undo (false);                                  // le son etire revient
    ft::check (st.edited (0) && st.soundEdit[0].newBpm == 120, "Undo rend le son etire et ses reglages");
    st.soundEdit[0].tune = 2.5;
    w->project.fromApp (w->sequencer, st, 140);
    session::State back;
    int bpm = 0;
    w->project.toApp (w->sequencer, back, bpm);
    ft::check (back.soundEdit[0].sameSound (st.soundEdit[0]) && back.soundEdit[0].bars == 4 && back.soundEdit[0].tune == 2.5 && back.soundEdit[0].newBpm == 120, "ecrit et relu");
    st.soundEdit[0] = { loop, st.samples[0], true, 0, 10, 0, 0 };
    w->project.fromApp (w->sequencer, st, 140);
    const QJsonObject o = w->project.data["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject()["edit"].toObject();
    ft::check (o["normalize"].toBool() && ! o.contains ("bpm") && ! o.contains ("tune"), "sans Stretch ni Tune : pas de cle en plus (comme l'ED1)");

    ft::section ("6. Curseur de lecture avec Reverse");
    w->setPadSample (0, 1, loop);
    st.playMode[0] = session::State::OneShot;
    st.loopStart[0] = 0.25f;
    st.loopEnd[0] = 0.75f;
    length = 4;
    for (const bool reverse : { false, true })
    {
        st.soundReverse[0] = reverse;
        edit ([&] (LoopDialog& d)
        {
            d.notePlayed (-1, true);
            const float first = d.wave->playhead;
            ft::wait (300);
            const float then = d.wave->playhead;
            ft::check (near (first, 0.25, 0.03) && then > first + 0.03 && then < 0.45, QString (reverse ? "Reverse : il part de Start et avance aussi : %1 puis %2" : "normal : il part de Start et avance : %1 puis %2").arg (first).arg (then));
            d.reject();
        });
    }
})
