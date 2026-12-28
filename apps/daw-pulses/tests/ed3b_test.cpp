// ED3b (28/12) : tous les blocs audio au tempo du projet : liste, tempos a corriger, calculs, un seul Undo, Cancel, erreurs, menus.
#include "harness.h"
#define private public
#include "multi_view.h"
#undef private
#include "transport.h"

FT_TEST_MAIN ("ed3b_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto file = [&] (const QString& name, const QByteArray& text = "x") { const QString p = tmp.path() + "/" + name; QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (text); return p; };
    const QString drums = file ("sons/Drums.wav", "RIFF drums");
    const QString bass = file ("sons/Bass.wav", "RIFF bass");
    const QString voice = file ("sons/Voice.wav", "RIFF voice");
    const QString folder = tmp.path() + "/Live.fuzzy";
    file ("Live.fuzzy/project.json", "{}");
    w->project.file = folder + "/project.json";
    w->bpmBox->setValue (120);
    ft::wait (50);
    QUdpSocket talk;
    const auto toApp = [&] (const QByteArray& m) { talk.writeDatagram (m, QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (50); };
    const auto asks = [&] { ft::wait (30); std::vector<ft::OscMessage> l; for (const auto& m : fake.only ("/fuzzy/proto/sound/render")) if (m.arg (0) > 0) l.push_back (m); return l; };
    const auto near = [] (double v, double x, double e = 0.002) { return std::abs (v - x) < e; };
    const auto clip = [&] (int t, int i) -> session::Clip& { return st.multi[t].clips[i]; };
    const auto done = [&] (const ft::OscMessage& m, int stage = 2, const QString& error = {})
    {
        if (stage == 2) { QFile f (m.args[2].toString()); f.open (QIODevice::WriteOnly); f.write ("RIFF " + m.args[1].toString().toUtf8() + QByteArray::number (m.args[9].toDouble()) + " " + QByteArray::number (m.args[10].toDouble())); f.close(); }
        toApp (fuzzy::osc::message ("/fuzzy/proto/sound/render", { m.arg (0), stage, 1.0f, 1.0f, error }));
    };
    struct Win { QDialog* d; QTableWidget* table; QPushButton* go; QLabel* info; QPushButton* cancel; };
    const auto open = [&] (std::function<void (Win&)> inside)
    {
        fake.clear();
        QTimer::singleShot (60, w.get(), [&, inside]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            if (! ft::check (d != nullptr && d->objectName() == "stretchAll", "la liste est ouverte")) return;
            Win x { d, d->findChild<QTableWidget*> ("stretchTable"), d->findChild<QPushButton*> ("stretchGo"), d->findChild<QLabel*> ("stretchInfo"), d->findChild<QDialogButtonBox*>()->button (QDialogButtonBox::Cancel) };
            inside (x);
            if (d->isVisible()) { ft::check (false, "la fenetre devait etre fermee"); d->reject(); }
        });
        w->openStretchAll();
        ft::wait (40);
    };
    const auto checked = [] (Win& x) { QString s; for (int k = 0; k < x.table->rowCount(); ++k) s += x.table->item (k, 0)->checkState() == Qt::Checked ? "1" : "0"; return s; };
    const auto tempo = [] (Win& x, int k) { return qobject_cast<QDoubleSpinBox*> (x.table->cellWidget (k, 3)); };

    // Piste 0 : batterie a 96, trois fois ; piste 1 : basse deposee a 120 (en fait 100), voix deja a 120
    w->addMultiTrack();
    w->addMultiTrack();
    for (const double at : { 0.0, 10.0, 20.0 }) w->addClip (0, drums, at);
    w->addClip (1, bass, 0);
    w->addClip (1, voice, 30);
    for (auto& t : st.multi)
        for (auto& c : t.clips) { c.length = 10; c.error.clear(); c.bpm = c.file == drums ? 96 : 120; for (int i = 0; i < 256; ++i) c.peaks.append (0.5f); }
    clip (0, 1).fileIn = 2.5;
    clip (0, 1).keep = 5;
    w->undoStack.clear();

    ft::section ("1. La liste");
    open ([&] (Win& x)
    {
        ft::check (x.table->rowCount() == 5 && checked (x) == "11100", "cinq blocs ; coches : ceux qui ne sont pas au tempo du projet : " + checked (x));
        ft::check (x.table->item (0, 4)->text() == "x 0.80" && x.table->item (4, 4)->text() == "already there" && x.table->item (1, 2)->text().startsWith ("bar 6"), "nouvelle duree, place : " + x.table->item (1, 2)->text());
        ft::check (x.go->text() == "Stretch 3 block(s)" && x.go->isEnabled(), "bouton : " + x.go->text());
        tempo (x, 3)->setValue (100);
        ft::check (checked (x) == "11110", "la basse etait a 100 : corrigee, elle se coche");
        tempo (x, 0)->setValue (90);
        ft::check (tempo (x, 1)->value() == 90 && tempo (x, 2)->value() == 90 && tempo (x, 3)->value() == 100, "corriger un bloc corrige ceux du meme son, pas les autres");
        tempo (x, 0)->setValue (96);
        tempo (x, 3)->setValue (20);
        ft::check (checked (x) == "11100" && x.table->item (3, 4)->text().contains ("4 times"), "trop loin : refuse et dit");
        tempo (x, 3)->setValue (100);
        x.table->item (2, 0)->setCheckState (Qt::Unchecked);
        ft::check (x.go->text() == "Stretch 3 block(s)" && checked (x) == "11010", "un bloc decoche");
        if (qEnvironmentVariableIsSet ("SHOT_DIR")) { ft::wait (30); x.d->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/ed3b.png"); }
        x.go->click();
        auto m = asks();
        ft::check (m.size() == 1 && m[0].args[1].toString() == drums && near (m[0].args[9].toDouble(), 0.8, 1e-5), "premier calcul : la batterie");
        ft::check (clip (0, 0).file == drums && ! QFileInfo::exists (folder + "/samples/Drums_edit.wav"), "rien ne change avant la fin");
        done (m[0]);
        m = asks();
        ft::check (m.size() == 2 && m[1].args[1].toString() == bass && near (m[1].args[9].toDouble(), 100.0 / 120, 1e-5), "la batterie, deux blocs : un seul calcul ; puis la basse");
        done (m[1]);
    });
    ft::check (clip (0, 0).edited() && clip (0, 0).file == clip (0, 1).file && clip (0, 2).file == drums && clip (1, 0).edited() && clip (1, 1).file == voice, "seulement les blocs coches");
    ft::check (clip (0, 1).start == 10 && near (clip (0, 1).fileIn, 2) && near (clip (0, 1).keep, 4) && clip (0, 1).bpm == 120 && clip (1, 0).bpm == 120, "place et coupe gardees, tempo 120");
    ft::check (w->undoStack.size() == 1, "une seule etape");
    w->undo (false);
    ft::check (clip (0, 0).file == drums && clip (0, 0).bpm == 96 && clip (1, 0).file == bass && clip (1, 0).bpm == 120, "Undo : tout revient");
    w->undo (true);
    ft::check (clip (1, 0).edited() && clip (0, 0).edited(), "Redo");

    ft::section ("2. Un autre tempo : toujours depuis l'original, reglages gardes");
    clip (1, 0).edit.tune = 3;
    clip (1, 0).edit.normalize = true;
    clip (1, 0).edit.from = 1;
    clip (1, 0).edit.to = 5;
    w->bpmBox->setValue (96);
    ft::wait (60);
    open ([&] (Win& x)
    {
        ft::check (checked (x) == "11011", "projet a 96 : le bloc reste a 96 n'est pas coche : " + checked (x));
        x.table->item (4, 0)->setCheckState (Qt::Unchecked);
        x.go->click();
        const auto m = asks();
        ft::check (m.size() == 1 && m[0].args[1].toString() == bass && near (m[0].args[9].toDouble(), 100.0 / 96, 1e-5), "la basse part de l'original, 100 vers 96 ; la batterie revient a 96 : aucun calcul");
        ft::check (m[0].arg (3) == 1 && near (m[0].args[10].toDouble(), 3) && near (m[0].args[4].toDouble(), 1.25) && near (m[0].args[5].toDouble(), 6.25), "Normalize et Tune gardes, sur le meme passage");
        done (m[0]);
    });
    ft::check (clip (0, 0).file == drums && ! clip (0, 0).edited() && clip (0, 0).bpm == 96 && near (clip (0, 1).fileIn, 2.5), "la batterie rejoue le fichier d'origine");
    ft::check (clip (1, 0).edit.tune == 3 && near (clip (1, 0).edit.bpm, 100) && clip (1, 0).bpm == 96, "la basse est a 96");

    ft::section ("3. Cancel, erreurs, moteur muet");
    w->bpmBox->setValue (110);
    ft::wait (60);
    const auto files = [&] { QStringList l; for (const auto& t : st.multi) for (const auto& c : t.clips) l << c.file; return l; };
    const QStringList before = files();
    const auto steps = w->undoStack.size();
    const int made = (int) QDir (folder + "/samples").entryList (QDir::Files).size();
    open ([&] (Win& x) { x.go->click(); done (asks()[0]); x.cancel->click(); });
    ft::check (files() == before && w->undoStack.size() == steps && (int) QDir (folder + "/samples").entryList (QDir::Files).size() == made, "Cancel en route : aucun bloc, aucun fichier");
    w->convertPatience = 200;
    open ([&] (Win& x) { x.go->click(); ft::wait (900); ft::check (x.info->text().contains ("no answer") && x.go->isEnabled(), "moteur muet : dit, on peut recommencer"); x.cancel->click(); });
    w->convertPatience = 15000;
    ft::check (files() == before, "rien n'a change");
    QString warned;
    open ([&] (Win& x)
    {
        for (const int k : { 0, 1, 2 }) if (k > 0) x.table->item (k, 0)->setCheckState (Qt::Unchecked);
        x.table->item (4, 0)->setCheckState (Qt::Unchecked);
        x.go->click();
        done (asks()[0], 3, "cannot read this file");
        QTimer::singleShot (150, w.get(), [&] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { warned = b->text(); b->accept(); } });
        done (asks()[1]);
    });
    ft::wait (200);
    ft::check (clip (0, 0).file == before[0] && clip (1, 0).file != before[3] && warned.contains ("Drums.wav"), "un fichier illisible : les autres sont faits, et c'est dit : " + warned);
    clip (1, 0).edit.original = tmp.path() + "/absent.wav";
    w->bpmBox->setValue (130);
    ft::wait (60);
    open ([&] (Win& x) { ft::check (x.table->item (3, 4)->text().contains ("original") && x.table->item (3, 0)->checkState() == Qt::Unchecked, "original absent : grise et dit"); x.cancel->click(); });

    ft::section ("4. Lecture et menus");
    open ([&] (Win& x)
    {
        for (int k = 1; k < 5; ++k) x.table->item (k, 0)->setCheckState (Qt::Unchecked);
        x.go->click();
        w->transport->play();                         // depuis la Maschine
        ft::press (*w, "sampling");
        ft::check (x.d->isVisible(), "SAMPLING ne ferme pas cette fenetre");
        done (asks()[0]);
    });
    ft::check (clip (0, 0).file == drums && w->clipEdits.size() == 1, "Play lance entre-temps : le bloc attend");
    fake.clear();
    w->openStretchAll();
    ft::check (QApplication::activeModalWidget() == nullptr, "pendant la lecture : la liste ne s'ouvre pas");
    QStringList entries;
    const auto menu = [&] (const std::function<void()>& show) { entries.clear(); QTimer::singleShot (50, w.get(), [&] { if (auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget())) { for (auto* a : m->actions()) entries << a->text() + (a->isEnabled() ? "" : " (gris)"); m->close(); } }); show(); };
    menu ([&] { emit w->multiView->clipMenuRequested (0, 0, QPoint (10, 10)); });
    ft::check (entries.contains ("Stretch Blocks to the Project Tempo... (press Stop first) (gris)"), "menu grise pendant la lecture");
    w->transport->pause();
    ft::wait (60);
    ft::check (clip (0, 0).edited() && clip (0, 0).bpm == 130, "au Stop : il change");
    menu ([&] { emit w->multiView->clipMenuRequested (0, -1, QPoint (10, 10)); });
    ft::check (entries.contains ("Stretch Blocks to the Project Tempo..."), "Multi Audio : clic droit sur une piste vide");
    menu ([&] { emit w->multiView->trackMenuRequested (0, QPoint (10, 10)); });
    ft::check (entries.contains ("Stretch Blocks to the Project Tempo..."), "en-tete de piste");
    menu ([&] { emit w->songView->audioClipMenu (0, 0, QPoint (10, 10)); });
    ft::check (entries.contains ("Stretch Blocks to the Project Tempo..."), "Songs");
})
