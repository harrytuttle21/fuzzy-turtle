// ED1 (28/12) : Edit Sound : Normalize, Fade In, Fade Out d'un pad : fenetre, poignees, demandes au (faux) moteur, WAV dans le projet,
// Cmd+Z, retour a l'original, Cancel, Reverse, erreurs, projet jamais enregistre, SAMPLING, enregistrement et relecture, copies.
#include "harness.h"
#define private public
#define protected public
#include "loop_dialog.h"
#undef private
#undef protected

FT_TEST_MAIN ("ed1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto file = [&] (const QString& name, const QByteArray& text = "x") { const QString p = tmp.path() + "/" + name; QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (text); return p; };
    const QString kick = file ("sons/Kick.wav", "RIFF original");
    const QString folder = tmp.path() + "/Live.fuzzy";
    file ("Live.fuzzy/project.json", "{}");
    w->project.file = folder + "/project.json";
    w->selectGroup (0);
    st.samples[0] = kick;
    w->syncSamples();
    QUdpSocket talk;
    const auto toApp = [&] (const QByteArray& m) { talk.writeDatagram (m, QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (50); };
    const auto peaks = [&] (double seconds = 2.0) { QVariantList a { 0, 1, (float) seconds }; for (int i = 0; i < 256; ++i) a << 0.5f; toApp (fuzzy::osc::message ("/fuzzy/proto/sample/peaks", a)); };
    const auto asks = [&] { ft::wait (30); std::vector<ft::OscMessage> l; for (const auto& m : fake.only ("/fuzzy/proto/sound/render")) if (m.arg (0) > 0) l.push_back (m); return l; };
    const auto loads = [&] { ft::wait (30); QStringList l; for (const auto& m : fake.only ("/fuzzy/proto/sample")) if (m.arg (0) == 0 && m.arg (1) == 1) l << m.args[2].toString(); return l; };
    const auto says = [&] (int id, int stage, float gain = 1, const QString& error = {}) { toApp (fuzzy::osc::message ("/fuzzy/proto/sound/render", { id, stage, 1.0f, gain, error })); };
    const auto done = [&] (const ft::OscMessage& m, float gain = 1.5f, const QByteArray& sound = {}) { QFile f (m.args[2].toString()); f.open (QIODevice::WriteOnly); f.write (sound.isEmpty() ? QByteArray ("RIFF ") + QByteArray::number (m.args[3].toInt()) + " " + QByteArray::number (m.args[6].toDouble()) + " " + QByteArray::number (m.args[7].toDouble()) : sound); f.close(); says (m.arg (0), 2, gain); };
    const auto near = [] (const QVariant& v, double x) { return std::abs (v.toDouble() - x) < 0.002; };
    const auto wavs = [&] { return QDir (folder + "/samples").entryList (QDir::Files, QDir::Name); };
    const auto undos = [&] { return (int) w->undoStack.size(); };
    // La fenetre bloque (exec) : ce qu'on y fait se passe dans une fonction lancee juste apres
    const auto edit = [&] (std::function<void (LoopDialog&)> inside, bool withPeaks = true)
    {
        fake.clear();
        QTimer::singleShot (60, w.get(), [&, inside]
        {
            auto* d = qobject_cast<LoopDialog*> (w->openLoopDialog);
            if (! ft::check (d != nullptr, "fenetre ouverte")) return;
            if (withPeaks) peaks();
            inside (*d);
            if (d->isVisible()) { ft::check (false, "la fenetre devait etre fermee"); d->reject(); }
        });
        w->editSound (1);
        ft::wait (40);
    };
    const auto norm = [] (LoopDialog& d) { return d.findChild<QCheckBox*> ("editNormalize"); };
    const auto box = [] (LoopDialog& d, bool out) { return d.findChild<QSpinBox*> (out ? "editFadeOut" : "editFadeIn"); };
    const auto said = [] (LoopDialog& d) { return d.findChild<QLabel*> ("editInfo")->text(); };
    const auto shot = [] (QWidget& d, const char* name) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) { ft::wait (30); d.grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); } };

    ft::section ("1. La fenetre");
    edit ([&] (LoopDialog& d)
    {
        ft::check (! norm (d)->isEnabled(), "avant la forme d'onde : la duree n'est pas connue, rien a regler");
        peaks();
        ft::check (norm (d)->isEnabled() && ! norm (d)->isChecked() && box (d, false)->value() == 0 && ! d.original->isEnabled(), "puis : tout a zero, Back to Original gris");
        ft::wait (300);
        ft::check (asks().empty(), "ouvrir ne refait rien");
        d.accept();
    }, false);
    ft::check (undos() == 0 && st.samples[0] == kick && loads().isEmpty(), "OK sans rien changer : rien, meme pas d'etape Undo");

    ft::section ("2. Normalize et fondus");
    edit ([&] (LoopDialog& d)
    {
        norm (d)->setChecked (true);
        box (d, false)->setValue (100);
        box (d, true)->setValue (500);
        ft::wait (260);
        auto m = asks();
        ft::check (m.size() == 1, "trois gestes rapides : un seul rendu");
        ft::check (m[0].args[1].toString() == kick && m[0].args[2].toString() != kick && ! m[0].args[2].toString().startsWith (folder), "a partir de l'original, vers un fichier d'essai hors du projet");
        ft::check (m[0].arg (3) == 1 && near (m[0].args[4], 0) && near (m[0].args[5], 2) && near (m[0].args[6], 0.1) && near (m[0].args[7], 0.5), "normaliser, zone et fondus");
        ft::check (loads().isEmpty(), "le pad garde son son tant que ce n'est pas pret");
        done (m[0]);
        ft::check (loads() == QStringList { m[0].args[2].toString() } && said (d) == "+3.5 dB", "puis on l'entend : " + said (d));
        done (m[0]);
        ft::check (loads().size() == 1, "la fin redite par le moteur ne recharge pas");
        ft::check (st.samples[0] == kick && wavs().isEmpty(), "rien dans le projet avant OK");
        shot (d, "ed1.png");
        // La poignee du fondu d'ouverture, a la souris
        auto* v = d.wave;
        const double full = v->width() - 20;
        const QPointF from = audio::fadeHandle (v->fadeBox(), v->fadeIn * full, v->fadeOut * full, 0).center();
        const auto mouse = [&] (QEvent::Type t, const QPointF& p) { QMouseEvent e (t, p, v->mapToGlobal (p), Qt::LeftButton, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent (v, &e); };
        mouse (QEvent::MouseButtonPress, from);
        mouse (QEvent::MouseMove, QPointF (10 + full * 0.25, from.y()));
        mouse (QEvent::MouseButtonRelease, QPointF (10 + full * 0.25, from.y()));
        ft::check (std::abs (box (d, false)->value() - 500) < 5 && st.loopStart[0] == 0.0f, "poignee tiree : Fade In 500 ms, Start n'a pas bouge");
        ft::wait (260);
        m = asks();
        ft::check (m.size() == 2 && near (m[1].args[6], 0.5), "un nouveau rendu");
        d.accept();                                   // trop tot : elle attend la fin
        ft::check (d.isVisible(), "OK pendant le rendu : la fenetre attend");
        done (m[1]);
    });
    const QString wav = folder + "/samples/Kick_edit.wav";
    ft::check (st.samples[0] == wav && QFileInfo::exists (wav) && loads().last() == wav, "WAV dans le projet, et le pad le joue : " + st.samples[0]);
    ft::check (st.edited (0) && st.soundEdit[0].original == kick && st.soundEdit[0].normalize && std::abs (st.soundEdit[0].fadeIn - 0.5) < 0.005, "original et reglages gardes");
    ft::check (w->padName (0, 1) == "Kick", "le pad s'appelle toujours Kick");
    { QFile f (kick); f.open (QIODevice::ReadOnly); ft::check (f.readAll() == "RIFF original", "l'original n'a pas change"); }

    ft::section ("3. Cmd+Z, Cmd+Shift+Z");
    ft::check (undos() == 1, "une etape");
    w->undo (false);
    ft::check (st.samples[0] == kick && ! st.edited (0) && loads().last() == kick, "Undo : l'original");
    w->undo (true);
    ft::check (st.samples[0] == wav && st.edited (0), "Redo : le son modifie, avec ses reglages");

    ft::section ("4. Rouvrir : toujours depuis l'original");
    edit ([&] (LoopDialog& d)
    {
        ft::check (norm (d)->isChecked() && std::abs (box (d, false)->value() - 500) < 5 && box (d, true)->value() == 500 && d.original->isEnabled(), "les reglages sont la");
        ft::wait (260);
        ft::check (asks().empty(), "rien a refaire");
        box (d, true)->setValue (200);
        ft::wait (260);
        auto m = asks();
        ft::check (m.size() == 1 && m[0].args[1].toString() == kick, "refait depuis l'original, pas depuis le WAV deja modifie");
        done (m[0]);
        box (d, true)->setValue (500);
        ft::wait (260);
        ft::check (asks().size() == 1 && loads().last() == wav, "revenu aux reglages d'avant : le meme WAV, sans rendu");
        d.reject();
    });
    ft::check (st.samples[0] == wav && undos() == 1 && wavs() == QStringList { "Kick_edit.wav" }, "Cancel : rien n'a change");
    edit ([&] (LoopDialog& d) { box (d, true)->setValue (200); ft::wait (260); done (asks()[0]); d.reject(); });
    ft::check (loads().last() == wav && st.samples[0] == wav, "Cancel apres un essai : le pad reprend son son");
    edit ([&] (LoopDialog& d) { box (d, true)->setValue (200); ft::wait (260); done (asks()[0]); d.accept(); });
    ft::check (st.samples[0] == folder + "/samples/Kick_edit (2).wav" && QFileInfo::exists (wav), "autres reglages : un autre WAV, le premier reste (Cmd+Z)");
    edit ([&] (LoopDialog& d) { box (d, true)->setValue (500); ft::wait (260); done (asks()[0]); d.accept(); });
    ft::check (st.samples[0] == wav && wavs().size() == 2, "un rendu identique a un WAV deja la : il sert encore, pas de copie (3)");
    edit ([&] (LoopDialog& d) { d.original->click(); ft::wait (260); ft::check (asks().empty() && loads().last() == kick, "Back to Original : on entend l'original, sans rendu"); d.accept(); });
    ft::check (st.samples[0] == kick && ! st.edited (0) && st.soundEdit[0].original.isEmpty(), "OK : le pad joue l'original");
    w->undo (false);
    ft::check (st.samples[0] == wav && st.edited (0), "Undo : le son modifie revient");

    ft::section ("5. Start, End, Reverse");
    edit ([&] (LoopDialog& d)
    {
        emit d.wave->loopChanged (0.25f, 0.35f);      // 0,2 s : les fondus (0,5 + 0,5) ne tiennent plus
        ft::check (box (d, false)->value() == 200 && box (d, true)->value() == 0, "zone plus courte : les fondus sont ramenes a sa longueur");
        ft::wait (260);
        auto m = asks();
        ft::check (m.size() == 1 && near (m[0].args[4], 0.5) && near (m[0].args[5], 0.7), "le son est refait pour la nouvelle zone");
        d.reject();
    });
    ft::check (st.loopStart[0] == 0.0f && st.loopEnd[0] == 1.0f, "Cancel : la zone d'avant");
    const int before = undos();
    edit ([&] (LoopDialog& d) { d.original->click(); emit d.wave->loopChanged (0.1f, 0.6f); d.accept(); });
    w->undo (false);
    ft::check (undos() == before && st.loopStart[0] == 0.0f && st.loopEnd[0] == 1.0f && st.samples[0] == wav, "Cmd+Z : le son, Start et End ensemble");
    w->undo (true);
    st.soundReverse[0] = true;
    edit ([&] (LoopDialog& d)
    {
        box (d, false)->setValue (100);
        ft::wait (260);
        auto m = asks();
        ft::check (m.size() == 1 && near (m[0].args[4], 0.8) && near (m[0].args[5], 1.8) && near (m[0].args[6], 0) && near (m[0].args[7], 0.1), "Reverse : zone retournee, et l'ouverture entendue est a la fin du fichier");
        done (m[0]);
        d.accept();
    });
    edit ([&] (LoopDialog& d) { ft::check (box (d, false)->value() == 100 && box (d, true)->value() == 0, "rouvert : Fade In 100, comme on l'entend"); ft::wait (260); ft::check (asks().empty(), "rien a refaire"); d.reject(); });
    st.soundReverse[0] = false;
    w->setPadSample (0, 1, kick);
    st.loopStart[0] = 0.0f;
    st.loopEnd[0] = 1.0f;

    ft::section ("6. Ce qui rate");
    edit ([&] (LoopDialog& d)
    {
        norm (d)->setChecked (true);
        d.accept();
        auto m = asks();
        ft::check (m.size() == 1 && d.isVisible(), "OK tout de suite : le rendu part, la fenetre attend");
        says (m[0].arg (0), 3, 1, "cannot write: is the disk full?");
        ft::check (d.isVisible() && said (d).contains ("disk full"), "rate : dit, et la fenetre reste : " + said (d));
        d.patience = 200;
        d.accept();
        ft::wait (800);
        ft::check (d.isVisible() && said (d).contains ("no answer"), "moteur muet : dit aussi");
        d.reject();
    });
    ft::check (st.samples[0] == kick && ! st.edited (0), "le pad garde son son");
    const QString lost = file ("sons/Lost.wav");
    st.samples[0] = wav;
    st.soundEdit[0] = { lost, wav, true, 0, 2, 0, 0 };
    QFile::remove (lost);
    edit ([&] (LoopDialog& d) { ft::check (! norm (d)->isEnabled() && said (d).contains ("Lost.wav"), "original introuvable : dit, reglages gris"); d.accept(); });
    ft::check (st.samples[0] == wav, "et le son modifie joue toujours");
    w->setPadSample (0, 1, kick);
    edit ([&] (LoopDialog& d) { const QString other = file ("sons/Autre.wav"); norm (d)->setChecked (true); ft::wait (260); auto m = asks(); st.samples[0] = other; done (m[0]); d.accept(); });
    ft::check (QFileInfo (st.samples[0]).fileName() == "Autre.wav" && ! st.edited (0), "un autre son pose pendant ce temps (Maschine) : on n'y touche pas");
    w->setPadSample (0, 1, kick);

    ft::section ("7. Projet jamais enregistre, et SAMPLING");
    w->project.file.clear();
    edit ([&] (LoopDialog& d)
    {
        norm (d)->setChecked (true);
        ft::wait (260);
        done (asks()[0]);
        QString asked;
        QTimer::singleShot (60, [&] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { asked = b->text(); b->button (QMessageBox::Cancel)->click(); } });
        d.accept();
        ft::check (d.isVisible() && asked.contains ("Save the project first"), "OK : enregistrer d'abord ; Cancel : la fenetre reste");
        ft::press (*w, "sampling");
        ft::check (d.isVisible() && QApplication::activeModalWidget() == &d, "SAMPLING : aucune question ne s'ouvre, la fenetre reste");
        w->project.file = folder + "/project.json";
        ft::press (*w, "sampling");
        ft::check (w->openLoopDialog == nullptr || ! d.isVisible(), "projet enregistre : SAMPLING ferme et garde");
    });
    ft::check (st.edited (0) && st.soundEdit[0].normalize, "le son est modifie");

    ft::section ("8. Projet, copie, autres vues");
    w->project.fromApp (w->sequencer, st, 120);
    const QJsonObject sd = w->project.data["groups"].toObject()["A"].toObject()["sounds"].toObject()["1"].toObject();
    ft::check (sd["sample"].toString() == st.samples[0] && sd["edit"].toObject()["sample"].toString() == kick, "projet : « sample » est le son modifie (pilote), « edit » l'original");
    const QString now = st.samples[0];
    session::State back;
    int bpm = 0;
    w->project.toApp (w->sequencer, back, bpm);
    ft::check (back.edited (0) && back.soundEdit[0].sameSound (st.soundEdit[0]) && back.soundEdit[0].normalize, "relu pareil");
    st.samples[1] = kick;
    w->project.fromApp (w->sequencer, st, 120);
    ft::check (! w->project.data["groups"].toObject()["A"].toObject()["sounds"].toObject()["2"].toObject().contains ("edit"), "son pas modifie : pas de cle");
    w->transferSound (0, 1, 1, 3, MainWindow::Transfer::Copy);
    ft::check (st.edited (18) && st.soundEdit[18].original == kick, "copie sur un autre pad : reglages et original suivent");
    w->setPadSample (0, 1, kick);
    ft::check (! st.edited (0), "un autre fichier charge : plus d'edition");
    w->undo (false);
    ft::check (st.edited (0) && st.samples[0] == now, "Undo la rend");
    const auto copies = w->copiesFor (tmp.path() + "/Copie.fuzzy", {});
    QStringList names;
    for (const auto& c : copies.files) names << QFileInfo (c.from).fileName();
    ft::check (names.contains ("Kick.wav") && names.contains (QFileInfo (now).fileName()), "Save With Samples : le son modifie et son original");
    w->useCopies (copies, false);
    ft::check (st.edited (0) && st.samples[0].startsWith (tmp.path() + "/Copie.fuzzy/") && st.soundEdit[0].original.startsWith (tmp.path() + "/Copie.fuzzy/"), "et l'edition suit les copies");
    w->useCopies (copies, true);
    w->resetSound (0, 1);
    ft::check (st.samples[0] == kick && ! st.edited (0), "Reset Sound Settings : l'original (Start et End repartent de zero)");
    ft::check (w->soundUi.editSound->text() == "Edit Sound...", "onglet Sound : Edit Sound...");
})
