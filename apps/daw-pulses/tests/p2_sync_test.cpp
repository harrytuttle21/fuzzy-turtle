// P2 (23/12) : les plugins suivent le morceau : a chaque ligne, tempo, position (du morceau en PLAY SONG, sinon depuis
// Play : choix 1a) et signature du pattern de chaque groupe (2a) ; bouton Sync par plugin (3a), garde dans le projet.
#include "harness.h"
#include "plugins.h"

namespace
{
using S = session::State;
QString make (const QString& path, const char* name)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\"/><STATE>s</STATE></FUZZYPLUGIN>").arg (name).toUtf8());
    return path;
}
const char* kRow = "/fuzzy/proto/transport/row";
const char* kSync = "/fuzzy/proto/plugin/sync";
QString bar (const ft::OscMessage& m, int g) { const int v = m.arg (2 + g); return QString ("%1/%2 %3").arg (v >> 16).arg ((v >> 8) & 255).arg (v & 255); }
QString syncs (ft::FakeEngine& fake)
{
    QStringList out;
    for (const auto& m : fake.only (kSync))
        out << QString ("%1,%2,%3=%4").arg (m.arg (0)).arg (m.arg (1)).arg (m.arg (2)).arg (m.arg (3));
    return out.join (" ");
}
bool follows (const std::vector<ft::OscMessage>& rows, int from)
{
    for (size_t k = 0; k < rows.size(); ++k)
        if (rows[k].arg (1) != from + (int) k)
            return false;
    return ! rows.empty();
}
}

FT_TEST_MAIN ("p2_sync_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    const auto at = [] (int g, int p) { return (size_t) S::index (g, p); };
    const auto pattern = [] (int length, int meter)
    {
        seq::Pattern p;
        p.length = length;
        return meter == seq::kMeter44 ? p : seq::Sequencer::withMeter (p, meter);
    };

    ft::section ("1. Play : une position a chaque ligne, avant ses notes");
    sq.setPattern (0, pattern (16, seq::kMeter44));
    for (int r = 0; r < 16; r += 4)
    {
        seq::Cell c;
        c.note = 60;
        c.velocity = 100;
        sq.setCell (0, r, 0, c);
    }
    sq.setPattern (1, pattern (16, seq::kMeter34));
    sq.setPattern (2, pattern (32, seq::kMeter78));
    sq.setGroupOff (0, false);
    sq.setGroupOff (1, false);
    sq.setGroupOff (2, false);
    w->bpmBox->setValue (150);
    ft::wait (60);
    fake.clear();
    w->transport->play();
    ft::wait (2200);
    auto rows = fake.only (kRow);
    ft::check (rows.size() >= 18 && follows (rows, 0), QString ("%1 lignes, une par une depuis 0").arg (rows.size()));
    ft::check (std::abs (rows[0].args[0].toDouble() - 150) < 0.01 && rows[0].args.size() == 18, "tempo 150, 16 groupes");
    ft::check (bar (rows[13], 0) == "4/4 13" && bar (rows[17], 0) == "4/4 1", "A : " + bar (rows[13], 0) + ", " + bar (rows[17], 0));
    ft::check (bar (rows[11], 1) == "3/4 11" && bar (rows[13], 1) == "3/4 1", "B : " + bar (rows[13], 1));
    ft::check (bar (rows[13], 2) == "7/8 13" && bar (rows[15], 2) == "7/8 1", "C : " + bar (rows[15], 2));
    ft::check (bar (rows[13], 9) == "4/4 13", "groupe sans rien : 4/4");
    int lastRow = -1;
    bool order = true;
    int hits = 0;
    QStringList which;
    for (const auto& m : fake.messages)
    {
        if (m.address == kRow) lastRow = m.arg (1);
        if (m.address == "/fuzzy/proto/hit" && m.arg (2) == 60) { ++hits; order = order && lastRow % 4 == 0; which << QString ("%1:%2").arg (lastRow).arg (m.arg (2)); }
    }
    ft::check (hits >= 4 && order, QString ("la position part avant les notes de sa ligne (%1)").arg (which.join (" ")));

    ft::section ("2. Tempo change en lecture, pause, reprise, Stop");
    w->bpmBox->setValue (100);
    ft::wait (500);
    ft::check (std::abs (fake.only (kRow).back().args[0].toDouble() - 100) < 0.01, "100 des la ligne suivante");
    w->transport->pause();
    ft::wait (80);
    const int stopAt = fake.only (kRow).back().arg (1);
    const auto states = fake.only ("/fuzzy/proto/transport");
    ft::check (! states.empty() && states.back().arg (0) == 0, "pause : le moteur est prevenu");
    fake.clear();
    ft::wait (300);
    ft::check (fake.count (kRow) == 0, "a l'arret : plus de position");
    w->transport->play();
    ft::wait (400);
    ft::check (follows (fake.only (kRow), stopAt + 1), "reprise : la ligne suivante");
    w->transport->stop();
    ft::wait (50);
    fake.clear();
    w->transport->play();
    ft::wait (300);
    ft::check (follows (fake.only (kRow), 0), "Stop puis Play : depuis 0");
    w->transport->stop();

    ft::section ("3. PLAY SONG : la position dans le morceau (choix 1a)");
    seq::Scene scene;
    scene.pattern[0] = sq.currentPattern (0);
    sq.setScene (0, scene);
    sq.setScene (1, scene);
    sq.setSong ({ { 0, 2, 0 }, { 1, 1, 0 } });
    sq.setSongMode (true);
    sq.setSongLoop (true);
    sq.songSeekRow (44);
    w->bpmBox->setValue (200);
    ft::wait (60);
    fake.clear();
    w->transport->play();
    ft::wait (700);
    rows = fake.only (kRow);
    QStringList seen;
    for (const auto& m : rows) seen << QString::number (m.arg (1));
    ft::check (seen.join (" ").startsWith ("44 45 46 47 0 1 2"), "depuis le curseur, puis retour de boucle : " + seen.join (" "));
    w->transport->stop();
    sq.setSongMode (false);

    ft::section ("4. Bouton Sync : allume par defaut, dit au moteur une seule fois");
    const QString a3 = make (tmp.path() + "/a3.fzplugin", "Keys"), a4 = make (tmp.path() + "/a4.fzplugin", "Pad"), fx = make (tmp.path() + "/fx.fzplugin", "Echo");
    w->state.samples[at (0, 3)] = a3;
    w->state.samples[at (0, 4)] = a4;
    fake.clear();
    w->syncSamples();
    w->setFx (1, 0, fx);
    ft::wait (60);
    ft::check (syncs (fake).isEmpty() && plugins::syncOn (a3), "tout juste charges : ils suivent, rien a dire");
    w->selectSound (1);
    ft::wait (30);
    ft::check (! w->pluginSyncButton->isEnabled() && ! w->pluginSyncButton->isChecked(), "son sans plugin : bouton gris");
    w->selectSound (3);
    ft::wait (30);
    ft::check (w->pluginSyncButton->isEnabled() && w->pluginSyncButton->isChecked(), "A 03 : bouton allume");
    fake.clear();
    w->pluginSyncButton->click();
    ft::wait (50);
    ft::check (syncs (fake) == "0,0,3=0" && ! plugins::syncOn (a3), "clic : eteint : " + syncs (fake));
    w->syncSamples();
    ft::wait (50);
    ft::check (syncs (fake) == "0,0,3=0", "pas redit pour rien");
    w->setPluginSync ({ fx }, false);
    ft::wait (50);
    ft::check (syncs (fake) == "0,0,3=0 1,1,0=0", "effet : " + syncs (fake));
    fake.clear();
    w->sentSamples = {};
    w->syncSamples (true);                           // moteur relance
    ft::wait (120);
    ft::check (syncs (fake) == "0,0,3=0 1,1,0=0", "moteur relance : redit");
    {
        fake.read();
        int load = -1;
        int off = -1;
        for (int k = 0; k < (int) fake.messages.size(); ++k)
        {
            if (fake.messages[(size_t) k].args.contains (QVariant (a3))) load = k;
            if (fake.messages[(size_t) k].address == kSync && off < 0) off = k;
        }
        ft::check (load >= 0 && off > load, "apres le chargement du plugin");
    }
    fake.clear();
    w->moveFx (1, 0, 2);
    w->syncFx();
    ft::wait (50);
    ft::check (syncs (fake).isEmpty() && ! plugins::syncOn (w->state.fxPath[1][2]), "effet deplace : le bouton le suit, rien a redire");

    ft::section ("5. Copier, projet, enregistrement");
    const QString copy = plugins::copySound (a3);
    ft::check (copy != a3 && ! plugins::syncOn (copy) && plugins::syncOn (plugins::copySound (a4)), "une copie garde le reglage");
    w->fxClipFile = fx;
    w->pasteFx (2, 0);
    ft::check (! plugins::syncOn (w->state.fxPath[2][0]) && w->state.fxPath[2][0] != fx, "effet colle aussi");
    w->project.name = "P";
    w->project.fromApp (sq, w->state, 120);
    QString error;
    w->project.save (tmp.path(), error);
    ft::check (error.isEmpty() && ! w->project.modified (sq, w->state, 120), "projet a jour " + error);
    w->setPluginSync ({ a4 }, false);
    ft::check (w->project.modified (sq, w->state, 120), "Sync change : le projet est a enregistrer");
    w->setPluginSync ({ a4 }, true);
    w->project.fromApp (sq, w->state, 120);
    for (const QString& f : { a3, a4, fx }) plugins::setSyncOn (f, true);
    int bpm = 0;
    w->project.toApp (sq, w->state, bpm);
    ft::check (! plugins::syncOn (a3) && plugins::syncOn (a4) && ! plugins::syncOn (w->state.fxPath[1][2]), "projet relu : A 03 et l'effet eteints, A 04 allume");
    // Enregistrement apres un echange de pads : A-03 et A-04 s'echangent leurs fichiers
    const QString folder = tmp.path() + "/P.fuzzy", t3 = folder + "/plugins/A-03.fzplugin", t4 = folder + "/plugins/A-04.fzplugin";
    make (t3, "Keys");
    make (t4, "Pad");
    plugins::setSyncOn (t3, false);
    plugins::setSyncOn (t4, true);
    w->state.samples[at (0, 3)] = t4;
    w->state.samples[at (0, 4)] = t3;
    for (auto& c : w->state.fxPath) for (auto& f : c) f.clear();
    QObject::connect (w->engine, &EngineLink::pluginSaved, w.get(), [] (int, int, const QString&, bool) {});
    QTimer::singleShot (200, w.get(), [&] { emit w->engine->pluginSaved (0, 3, t3, true); emit w->engine->pluginSaved (0, 4, t4, true); });
    w->savePluginStates (folder);
    ft::check (w->state.samples[at (0, 3)] == t3 && plugins::syncOn (t3) && ! plugins::syncOn (t4), "pads echanges puis enregistres : chacun garde son reglage");

    ft::section ("6. Maschine (PARAMS, bouton 4 SYNC), menu du pad, Project Plugins");
    w->syncSamples();
    w->selectSound (4);
    ft::press (*w, "plug_in");
    ft::press (*w, "screen_7");
    ft::wait (40);
    ft::check (w->maschineMode == MainWindow::ModeParams, "page PARAMS");
    ft::screens (*w).save ("p2_params_off.png");
    fake.clear();
    ft::press (*w, "screen_4");
    ft::wait (50);
    ft::check (plugins::syncOn (t4) && syncs (fake).endsWith ("0,0,4=1"), "4 SYNC : allume : " + syncs (fake));
    ft::screens (*w).save ("p2_params_on.png");
    ft::press (*w, "screen_4");
    ft::check (! plugins::syncOn (t4) && ! w->pluginSyncButton->isChecked(), "encore : eteint, bouton de l'ordinateur a jour");
    ft::press (*w, "screen_8");
    ft::check (w->projectPluginsText().contains ("[") && w->projectPluginsText().contains ("Sync off"), "Project Plugins : Sync off");
    w->grab().save ("p2_window.png");
    return ft::finish ("p2_sync_test");
})
