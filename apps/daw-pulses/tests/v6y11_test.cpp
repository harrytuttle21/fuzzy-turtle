// V6y11 (15/12) : « Loops when a project opens » (Settings > Audio : Stop / Keep playing) et
// « Load Kit » (menu du clic droit sur un pad), les kits du pilote.
#include "harness.h"
#include <QComboBox>

namespace {
void touch (const QString& path)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write ("x");
}
} // namespace

FT_TEST_MAIN ("v6y11_test", {
    QTemporaryDir dir;
    qputenv ("HOME", dir.path().toUtf8());           // ~/Music/Fuzzy Kits du test
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    const QString proj = dir.path() + "/AA.fuzzy/project.json";
    touch (proj);
    {
        QFile o (proj);
        o.open (QIODevice::WriteOnly);
        o.write ("{\"format\":\"fuzzy-proto\",\"version\":1,\"name\":\"AA\",\"bpm\":120,\"groups\":{}}");
    }
    const auto loop = [&] (int pad)                  // un Loop SP lance sur ce pad du groupe A
    {
        const size_t i = (size_t) pad - 1;
        w->selectGroup (0);
        w->state.samples[i] = "/tmp/x.wav";
        w->state.playMode[i] = session::State::LoopSP;
        w->state.hasInstrument[i] = true;
        ft::pad (*w, pad, true);
        ft::pad (*w, pad, false);
        return w->state.spLatched[i].load();
    };
    const auto offs = [&] (int pad)
    {
        int n = 0;
        for (const auto& m : fake.only ("/fuzzy/proto/off"))
            n += m.arg (0) == pad;
        return n;
    };

    ft::section ("1. Reglage");
    {
        SettingsDialog d (*w->engine, w.get());
        auto* box = d.findChild<QComboBox*> ("projectLoops");
        ft::check (box && box->count() == 2 && box->currentText() == "Stop", "Stop au depart");
        d.resize (620, 460);
        d.show();
        ft::wait (100);
        d.grab().save ("v6y11_settings.png");
        ft::check (d.width() <= 640, QString ("la fenetre ne s'elargit pas (%1 px)").arg (d.width()));
    }

    ft::section ("2. Stop : ouvrir un projet coupe la boucle");
    ft::check (loop (3), "Loop SP en marche");
    fake.clear();
    ft::check (! w->openProjectFile (dir.path() + "/rien.json", true) && w->state.spLatched[2], "projet illisible : la boucle continue");
    ft::check (w->openProjectFile (proj, true), "projet ouvert");
    ft::wait (100);
    ft::check (fake.count ("/fuzzy/proto/panic") == 1 && ! w->state.anySpLatched() && w->keptLoops.empty(), "tout est coupe");
    ft::check (loop (3), "Loop SP en marche");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    w->projectModified = false;
    fake.clear();
    w->newProject();
    ft::wait (100);
    ft::check (fake.count ("/fuzzy/proto/panic") == 1 && ! w->state.anySpLatched(), "New : coupe aussi");

    ft::section ("3. Keep playing : elle continue, STOP l'arrete");
    {
        SettingsDialog d (*w->engine, w.get());
        auto* box = d.findChild<QComboBox*> ("projectLoops");
        box->setCurrentIndex (1);
        emit box->activated (1);
        SettingsDialog again (*w->engine, w.get());
        ft::check (again.findChild<QComboBox*> ("projectLoops")->currentText() == "Keep playing", "choix garde");
    }
    ft::check (loop (3), "Loop SP en marche");
    fake.clear();
    w->openProjectFile (proj, true);
    w->selectGroup (1);                              // changer de groupe ne doit pas la couper
    w->selectGroup (0);
    ft::wait (500);
    ft::check (fake.count ("/fuzzy/proto/panic") == 0 && offs (3) == 0 && fake.count ("/fuzzy/proto/cut") == 0, "rien n'est coupe");
    ft::check (w->keptLoops.size() == 1 && ! w->state.anySpLatched(), "le pad du nouveau projet ne clignote pas");
    ft::check (loop (5), "une boucle du nouveau projet demarre");
    fake.clear();
    w->stopPressed();
    ft::wait (60);
    ft::check (offs (3) == 1 && offs (5) == 0 && w->keptLoops.empty() && w->state.spLatched[4], "STOP : l'ancienne s'arrete, la nouvelle continue");
    w->openProjectFile (proj, true);
    fake.clear();
    w->panicButton->click();
    ft::wait (60);
    ft::check (fake.count ("/fuzzy/proto/panic") == 1 && w->keptLoops.empty(), "PANIC : coupe");

    ft::section ("4. Load Kit");
    const QString kits = dir.path() + "/Music/Fuzzy Kits/";
    for (const char* f : { "B10 Tom.WAV", "a01 Kick.wav", "a02 Snare.flac", ".cache.wav", "notes.txt" })
        touch (kits + "Petit/" + f);
    for (int i = 1; i <= 20; ++i)
        touch (kits + QString ("Grand & Fort/%1.wav").arg (i, 2, 10, QChar ('0')));
    touch (kits + "Vide/lisez.txt");
    QStringList names;
    for (const QString& k : MainWindow::listKits())
        names << QFileInfo (k).fileName();
    ft::check (names == QStringList ({ "Fuzzy Acoustic", "Fuzzy Base Kit", "Fuzzy Boom", "Fuzzy Box", "Fuzzy Electro", "Fuzzy Lo-Fi", "Fuzzy Punch", "Grand & Fort", "Petit" }), "kits : " + names.join (", "));
    QMenu menu;
    w->fillKitMenu (&menu);
    ft::check (menu.actions().size() == 11 && menu.actions().last()->text() == "Other Folder...", "menu : 9 kits, trait, Other Folder...");
    QStringList texts;
    ft::readMenuAndPick (&texts, {});
    emit w->pads->menuRequested (2, w->pads->mapToGlobal (QPoint (50, 50)));
    ft::check (texts.contains ("Load Kit (16 pads of C)") || texts.contains ("Load Kit (16 pads of A)"), "entree dans le menu du pad");

    w->selectGroup (2);
    const size_t c = (size_t) session::State::index (2, 1);
    w->state.samples[c] = "/tmp/avant.wav";
    w->state.soundLabel[c] = "AVANT";
    w->state.playMode[c] = session::State::LoopSP;
    w->state.loopStart[c] = 0.5f;
    w->state.soundVolume[c] = 70;
    menu.actions()[8]->trigger();                    // Petit
    ft::wait (60);
    const auto file = [&] (int p) { return QFileInfo (w->state.samples[c + (size_t) p - 1]).fileName(); };
    ft::check (file (1) == "a01 Kick.wav" && file (2) == "a02 Snare.flac" && file (3) == "B10 Tom.WAV", "par ordre de nom, sans .cache ni notes.txt");
    ft::check (file (4).isEmpty() && w->state.effSynth (2, 4) == 0, "pads 4-16 vides");
    ft::check (w->state.playMode[c] == session::State::OneShot && w->state.soundLabel[c].isEmpty() && w->state.loopStart[c] == 0.0f, "One-shot, nom et zone remis a zero");
    ft::check (w->state.soundVolume[c] == 70, "le volume du pad est garde");
    ft::check (w->state.samples[0] != w->state.samples[c], "les autres groupes ne changent pas");
    w->grab().save ("v6y11_kit.png");
    w->undo (false);
    ft::check (w->state.samples[c] == "/tmp/avant.wav" && w->state.soundLabel[c] == "AVANT" && w->state.playMode[c] == session::State::LoopSP
               && w->state.loopStart[c] == 0.5f, "Ctrl / Cmd + Z : l'ancien son revient");
    w->loadKit (kits + "Grand & Fort");
    ft::check (file (16) == "16.wav", "20 fichiers : les 16 premiers");
    w->loadKit (MainWindow::listKits().filter ("Fuzzy Base Kit").value (0));
    ft::wait (60);
    w->grab().save ("v6y11_kit.png");
    ft::check (file (1) == "01 Kick.wav" && file (16) == "16 Zap.wav", "kit de test du pilote : 16 pads");
})
