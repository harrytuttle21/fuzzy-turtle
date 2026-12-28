// ED3 (28/12) : Edit Sound sur un bloc audio : fenetre, tempo du bloc, coupe gardee, ecoute seule, autres blocs, Stop, Cmd+Z, projet.
#include "harness.h"
#define private public
#define protected public
#include "loop_dialog.h"
#include "multi_view.h"
#undef private
#undef protected
#include "transport.h"

FT_TEST_MAIN ("ed3_test", {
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
    ft::wait (50);
    QUdpSocket talk;
    const auto toApp = [&] (const QByteArray& m) { talk.writeDatagram (m, QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (50); };
    // Le moteur dit qu'un fichier est charge a cet emplacement
    const auto loaded = [&] (int slot, const QString& f, double seconds, float level = 0.5f) { QVariantList a { slot, f, (float) seconds, QString() }; for (int i = 0; i < 256; ++i) a << level * (i % 16 < 3 ? 1.0f : 0.3f); toApp (fuzzy::osc::message ("/fuzzy/proto/clip/loaded", a)); };
    const auto only = [&] (const char* what) { ft::wait (30); return fake.only (what); };
    const auto asks = [&] { std::vector<ft::OscMessage> l; for (const auto& m : only ("/fuzzy/proto/sound/render")) if (m.arg (0) > 0) l.push_back (m); return l; };
    const auto loads = [&] (int slot) { QStringList l; for (const auto& m : only ("/fuzzy/proto/clip/load")) if (m.arg (0) == slot) l << m.args[1].toString(); return l; };
    const auto near = [] (double v, double x, double e = 0.002) { return std::abs (v - x) < e; };
    const auto later = [] { ft::wait (260); };
    // Rendu fini, puis charge a cote
    const auto done = [&] (LoopDialog& d, const ft::OscMessage& m, double seconds)
    {
        QFile f (m.args[2].toString());
        f.open (QIODevice::WriteOnly);
        f.write ("RIFF " + QByteArray::number (m.arg (3)) + " " + QByteArray::number (m.args[9].toDouble()) + " " + QByteArray::number (m.args[10].toDouble()));
        f.close();
        toApp (fuzzy::osc::message ("/fuzzy/proto/sound/render", { m.arg (0), 2, 1.0f, 1.0f, QString() }));
        loaded (d.target.spare, m.args[2].toString(), seconds, 0.8f);
    };
    const auto edit = [&] (int track, int index, std::function<void (LoopDialog&)> inside)
    {
        fake.clear();
        QTimer::singleShot (60, w.get(), [&, inside]
        {
            auto* d = qobject_cast<LoopDialog*> (w->openLoopDialog);
            if (! ft::check (d != nullptr, "fenetre ouverte")) return;
            inside (*d);
            if (d->isVisible()) { ft::check (false, "la fenetre devait etre fermee"); d->reject(); }
        });
        w->editClip (track, index);
        ft::wait (40);
    };
    const auto shot = [] (QWidget& d, const char* name) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) { ft::wait (30); d.grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); } };
    const auto wavs = [&] { return QDir (folder + "/samples").entryList (QDir::Files, QDir::Name); };

    // Une boucle de 10 s (4 mesures a 96), posee a 4 s, coupee : de 2,5 a 7,5 s (2 mesures) ; collee encore deux fois, entiere
    w->addMultiTrack();
    w->addMultiTrack();
    w->addClip (0, loop, 4);
    w->addClip (0, loop, 20);
    w->addClip (1, loop, 40);
    for (auto& t : st.multi)
        for (auto& c : t.clips)
        {
            loaded (c.slot, loop, 10);
            c.bpm = 96;
        }
    const auto one = [&]() -> session::Clip& { return st.multi[0].clips[0]; };   // jamais gardee : une etape Undo partage la memoire
    one().fileIn = 2.5;
    one().keep = 5;
    one().fadeIn = 0.3;
    w->syncMultiTimeline();

    ft::section ("1. La fenetre d'un bloc");
    edit (0, 0, [&] (LoopDialog& d)
    {
        ft::check (d.windowTitle().contains ("Loop.wav") && ! d.fadeBoxes[0]->isVisible() && ! d.modes->button (0)->isVisible(), "ni modes de jeu ni fondus : " + d.windowTitle());
        ft::check (near (d.zoneStart(), 0.25) && near (d.zoneEnd(), 0.75) && ! d.wave->movable && ! d.wave->fades, "la partie visible du bloc, fixe, sans carres de fondu");
        ft::check (d.ready && d.newBpmBox->value() == 120 && near (d.bpmBox->value(), 96) && near (d.barsBox->value(), 2), "le bloc connait son tempo : 96, 2 mesures, vers 120");
        ft::check (d.othersBox != nullptr && ! d.othersBox->isChecked() && d.othersBox->text().contains ("(2)"), "case pour les 2 autres blocs, pas cochee");
        later();
        ft::check (asks().empty(), "ouvrir ne refait rien");
        shot (d, "ed3-ouvert.png");
        d.accept();
    });
    ft::check (one().file == loop && w->undoStack.empty() == false, "OK sans rien changer : rien");
    const int undos = (int) w->undoStack.size();

    ft::section ("2. Stretch : 96 vers 120");
    edit (0, 0, [&] (LoopDialog& d)
    {
        d.stretch->setChecked (true);
        d.normalize->setChecked (true);
        later();
        auto m = asks();
        ft::check (m.size() == 1 && m[0].args[1].toString() == loop && near (m[0].args[9].toDouble(), 0.8, 1e-5) && near (m[0].args[4].toDouble(), 2) && near (m[0].args[5].toDouble(), 6), "un rendu : x 0,8 ; Normalize mesure sur la partie visible (2 a 6 s)");
        done (d, m[0], 8);
        ft::check (d.seconds == 8 && loads (one().slot).isEmpty() && one().file == loop, "l'essai est charge a cote : le bloc ne change pas encore");
        shot (d, "ed3-stretch.png");
        fake.clear();
        auto* button = [&] { for (auto* b : d.findChildren<QPushButton*>()) if (b->text() == "Hold to preview") return b; return (QPushButton*) nullptr; }();
        emit button->pressed();
        auto spot = only ("/fuzzy/proto/clip/spot");
        ft::check (spot.size() == 1 && spot[0].arg (0) == 0 && spot[0].arg (2) == d.target.spare && near (spot[0].args[4].toDouble(), 2) && near (spot[0].args[5].toDouble(), 4) && only ("/fuzzy/proto/clip/play").size() == 1, "ecoute : l'essai seul, la partie visible, sur sa piste");
        ft::check (only ("/fuzzy/proto/clip/clear").size() == 16 && near (spot[0].args[6].toDouble(), 0.3), "les autres blocs se taisent ; ses fondus s'entendent");
        const float head = d.wave->playhead;
        fake.clear();
        emit button->released();
        spot = only ("/fuzzy/proto/clip/spot");
        ft::check (near (head, 0.25, 0.03) && d.wave->playhead < 0 && only ("/fuzzy/proto/clip/stop").size() == 1 && spot.size() == 3, "relache : arrete, et les 3 blocs sont remis en place");
        d.accept();
    });
    const QString wav = folder + "/samples/Loop_edit.wav";
    ft::check (one().file == wav && QFileInfo::exists (wav) && one().edited() && one().edit.original == loop, "le bloc joue le WAV du projet, l'original est retenu");
    ft::check (near (one().fileIn, 2) && near (one().keep, 4) && one().start == 4 && one().bpm == 120 && one().fadeIn == 0.3, "meme place, meme coupe (en 120), meme fondu ; son tempo est 120");
    ft::check (st.multi[0].clips[1].file == loop && st.multi[1].clips[0].file == loop, "les autres blocs n'ont pas change");
    ft::check (loads (one().slot).contains (wav) && (int) w->undoStack.size() == undos + 1, "le moteur le charge ; une etape Undo");
    { QFile f (loop); f.open (QIODevice::ReadOnly); ft::check (f.readAll() == "RIFF original", "l'original n'a pas change"); }
    loaded (one().slot, wav, 8);

    ft::section ("3. Undo, rouvrir, retour a l'original");
    w->undo (false);
    ft::check (st.multi[0].clips[0].file == loop && near (st.multi[0].clips[0].fileIn, 2.5) && st.multi[0].clips[0].bpm == 96 && ! st.multi[0].clips[0].edited(), "Undo : fichier, coupe et tempo d'avant");
    w->undo (true);
    ft::check (st.multi[0].clips[0].file == wav && near (st.multi[0].clips[0].keep, 4) && st.multi[0].clips[0].edited(), "Redo");
    st.multi[0].clips[0].keep = 2;                    // coupe autrement, sur la timeline
    edit (0, 0, [&] (LoopDialog& d)
    {
        ft::check (d.stretch->isChecked() && d.normalize->isChecked() && near (d.source, 10) && near (d.bpmBox->value(), 96), "les reglages sont la");
        d.accept();
    });
    ft::check (st.multi[0].clips[0].file == wav && asks().empty() && (int) w->undoStack.size() == undos + 1, "coupe autrement depuis : OK sans rien toucher ne refait rien");
    st.multi[0].clips[0].keep = 4;
    edit (0, 0, [&] (LoopDialog& d)
    {
        d.tuneBox->setValue (2);
        later();
        auto m = asks();
        ft::check (m.size() == 1 && m[0].args[1].toString() == loop, "refait depuis l'original, pas depuis le WAV modifie");
        done (d, m[0], 8);
        d.reject();
    });
    ft::check (st.multi[0].clips[0].file == wav && loads (st.multi[0].clips[0].slot).isEmpty() && wavs().size() == 1, "Cancel : le bloc n'a jamais bouge");
    edit (0, 0, [&] (LoopDialog& d) { d.original->click(); later(); ft::check (asks().empty(), "Back to Original : sans rendu"); d.accept(); });
    ft::check (st.multi[0].clips[0].file == loop && ! st.multi[0].clips[0].edited() && near (st.multi[0].clips[0].fileIn, 2.5) && near (st.multi[0].clips[0].keep, 5) && st.multi[0].clips[0].bpm == 96, "l'original, sa coupe et son tempo reviennent");
    loaded (st.multi[0].clips[0].slot, loop, 10);

    ft::section ("4. Aussi les autres blocs");
    edit (0, 1, [&] (LoopDialog& d) { d.stretch->setChecked (true); d.othersBox->setChecked (true); later(); done (d, asks()[0], 8); d.accept(); });
    bool all = true;
    for (const auto& t : st.multi) for (const auto& c : t.clips) all = all && c.edited() && c.bpm == 120 && c.file == st.multi[0].clips[0].file;
    ft::check (all && near (st.multi[0].clips[0].fileIn, 2) && st.multi[1].clips[0].start == 40 && st.multi[1].clips[0].keep == 0, "les trois blocs, chacun a sa place et avec sa coupe");
    w->undo (false);
    ft::check (st.multi[0].clips[0].file == loop && st.multi[1].clips[0].file == loop, "un seul Undo pour les trois");
    for (auto& t : st.multi) for (auto& c : t.clips) loaded (c.slot, loop, 10);

    ft::section ("5. Pendant la lecture");
    w->transport->play();
    ft::wait (50);
    edit (0, 0, [&] (LoopDialog& d)
    {
        fake.clear();
        for (auto* b : d.findChildren<QPushButton*>()) if (b->text() == "Hold to preview") { emit b->pressed(); emit b->released(); }
        ft::check (only ("/fuzzy/proto/clip/clear").empty() && only ("/fuzzy/proto/clip/stop").empty() && d.editInfo->text().contains ("Stop"), "pas d'ecoute seule pendant la lecture : " + d.editInfo->text());
        d.stretch->setChecked (true);
        later();
        done (d, asks()[0], 8);
        d.accept();
    });
    ft::check (st.multi[0].clips[0].file == loop && w->clipEdits.size() == 1 && loads (st.multi[0].clips[0].slot).isEmpty(), "OK : le bloc ne change pas pendant qu'on joue");
    w->transport->pause();
    ft::wait (60);
    ft::check (st.multi[0].clips[0].edited() && st.multi[0].clips[0].bpm == 120 && w->clipEdits.empty(), "au Stop : il change");
    w->undo (false);
    w->clipEdits.push_back ({ 0, 0, "autre.wav", { loop, wav, true }, false, w->project.file });
    const int steps = (int) w->undoStack.size();
    w->applyClipEdits();
    ft::check (st.multi[0].clips[0].file == loop && (int) w->undoStack.size() == steps, "le bloc a ete remplace entre-temps : on n'y touche pas");

    ft::section ("6. Projet, copier-coller, copies");
    w->undo (true);
    ft::check (st.multi[0].clips[0].edited(), "Redo");
    w->copyClip (0, 0, false);
    w->placeCopy (1, w->multiClipboard, 60);
    ft::check (st.multi[1].clips.back().edited() && st.multi[1].clips.back().edit.original == loop, "bloc colle : ses reglages suivent");
    w->project.fromApp (w->sequencer, st, 120);
    session::State back;
    int bpm = 0;
    w->project.toApp (w->sequencer, back, bpm);
    ft::check (back.multi[0].clips[0].edited() && back.multi[0].clips[0].edit.sameSound (st.multi[0].clips[0].edit) && ! back.multi[0].clips[1].edited(), "ecrit et relu ; un bloc pas modifie n'a pas de cle");
    const auto copies = w->copiesFor (tmp.path() + "/Copie.fuzzy", {});
    QStringList names;
    for (const auto& c : copies.files) names << QFileInfo (c.from).fileName();
    ft::check (names.contains ("Loop.wav") && names.filter ("Loop_edit").size() == 1, "Save With Samples : le WAV modifie et l'original : " + names.join (", "));
    w->useCopies (copies, false);
    ft::check (st.multi[0].clips[0].edited() && st.multi[0].clips[0].edit.original.startsWith (tmp.path() + "/Copie.fuzzy/"), "et les reglages suivent les copies");
    w->useCopies (copies, true);

    ft::section ("7. Menus");
    QStringList entries;
    const auto menu = [&] (const std::function<void()>& open) { entries.clear(); QTimer::singleShot (50, [&] { if (auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget())) { for (auto* a : m->actions()) entries << a->text() + (a->isEnabled() ? "" : " (gris)"); m->close(); } }); open(); };
    loaded (st.multi[0].clips[0].slot, st.multi[0].clips[0].file, 8);
    menu ([&] { emit w->multiView->clipMenuRequested (0, 0, QPoint (10, 10)); });
    ft::check (entries.contains ("Edit Sound..."), "Multi Audio : Edit Sound... : " + entries.join (" | "));
    menu ([&] { emit w->songView->audioClipMenu (0, 0, QPoint (10, 10)); });
    ft::check (entries.contains ("Edit Sound..."), "Songs : le meme menu");
    st.multi[0].clips[0].error = "x";
    menu ([&] { emit w->multiView->clipMenuRequested (0, 0, QPoint (10, 10)); });
    ft::check (entries.contains ("Edit Sound... (gris)"), "fichier absent : gris");
})
