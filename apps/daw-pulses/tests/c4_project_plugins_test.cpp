// C4 (23/12) : View > Project Plugins : une ligne par plugin (instruments et effets), ou il sert, son etat ; double-clic
// = aller au pad ou au mixeur ; mise a jour toute seule ; Copy List.
#include "harness.h"
#include "plugins.h"
#include "plugin_tester.h"

#include <QClipboard>
#include <QTreeWidget>

namespace
{
void put (const QString& path, const QByteArray& text)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}
QString sound (const QString& path, const char* name, const QString& file, bool synth, const char* format = "VST3")
{
    put (path, QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"%4\" file=\"%2\" manufacturer=\"Fz\" version=\"1.2\" uid=\"1\" isInstrument=\"%3\"/><STATE>abc</STATE></FUZZYPLUGIN>")
                    .arg (name, file).arg (synth).arg (format).toUtf8());
    return path;
}
}

FT_TEST_MAIN ("c4_project_plugins_test", {
    ft::FakeEngine fake;
    using S = session::State;
    QTemporaryDir dir;
    const QString here = dir.path() + "/Keys.vst3";
    const QString verb = dir.path() + "/Verb.vst3";
    put (here, "x");
    put (verb, "x");
    put (plugins::listFile(), ("<KNOWNPLUGINS><PLUGIN name=\"Keys\" format=\"VST3\" file=\"" + here + "\" uid=\"1\" isInstrument=\"1\"/></KNOWNPLUGINS>").toUtf8());
    auto w = ft::makeWindow();

    ft::section ("1. Projet sans plugin");
    ft::check (w->projectPlugins().isEmpty() && w->projectPluginsText().contains ("- none"), "rien");
    w->showProjectPlugins();
    auto* d = w->findChild<QDialog*> ("projectPlugins");
    ft::check (d != nullptr && d->isVisible(), "la fenetre s'ouvre");
    auto* tree = d->findChild<QTreeWidget*>();
    auto* count = d->findChild<QLabel*> ("pluginCount");
    const auto button = [&] (const char* text) { for (auto* b : d->findChildren<QPushButton*>()) if (b->text() == text) return b; return (QPushButton*) nullptr; };
    ft::check (tree->topLevelItemCount() == 0 && count->text() == "This project has no plugin." && ! button ("Test Project Plugins")->isEnabled(), count->text());

    ft::section ("2. Instruments et effets, partout ; la liste se met a jour toute seule");
    const auto at = [] (int g, int p) { return (size_t) S::index (g, p); };
    w->state.samples[at (0, 3)] = sound (dir.path() + "/p/a3.fzplugin", "Keys", here, true);
    w->state.samples[at (9, 1)] = sound (dir.path() + "/p/b1.fzplugin", "Keys", here, true);
    w->state.soundLabel[at (0, 3)] = "Bass";
    w->state.samples[at (2, 5)] = sound (dir.path() + "/p/c5.fzplugin", "OldSynth", "/nowhere/Old.vst3", true);
    w->state.samples[at (2, 6)] = "/x/Kick.wav";
    w->state.samples[at (2, 7)] = dir.path() + "/p/Lost.fzplugin";
    w->state.fxPath[S::kMasterFx][1] = sound (dir.path() + "/p/m.fzplugin", "Verb", verb, false);
    w->state.fxPath[1][0] = sound (dir.path() + "/p/g.fzplugin", "Verb", verb, false);
    w->state.fxBypass[1][0] = true;
    w->state.fxPath[(size_t) S::soundFxChain (0, 4)][2] = sound (dir.path() + "/p/s.fzplugin", "Echo", "Echo id", false, "AudioUnit");
    w->state.fxPath[(size_t) S::multiFxChain (2)][3] = sound (dir.path() + "/p/t.fzplugin", "Verb", verb, false);
    const auto all = w->projectPlugins();
    QStringList names;
    for (const auto& u : all) names << QString ("%1 x%2").arg (u.info.name).arg (u.places.size());
    ft::check (names == QStringList ({ "Keys x2", "Lost x1", "OldSynth x1", "Echo x1", "Verb x3" }), "instruments puis effets : " + names.join (", "));
    ft::wait (1300);
    ft::check (tree->topLevelItemCount() == 5 && count->text() == "Plugins: 5. Used in 8 place(s).", count->text());
    const auto row = [&] (const char* name) { const auto f = tree->findItems (name, Qt::MatchExactly); return f.isEmpty() ? new QTreeWidgetItem : f.first(); };
    ft::check (row ("Keys")->text (3) == QString::fromUtf8 ("A 03 · B2 01") && row ("Keys")->child (0)->text (0) == "Bass", row ("Keys")->text (3));
    ft::check (row ("Verb")->text (3) == QString::fromUtf8 ("Group B FX 1 · Master FX 2 · Multi Audio 3 FX 4"), row ("Verb")->text (3));
    ft::check (row ("Echo")->text (3) == "A 04 FX 3" && row ("Echo")->text (2) == "AU" && row ("Echo")->text (1) == "Effect", row ("Echo")->text (3));

    ft::section ("3. Status");
    ft::check (row ("Keys")->text (4).isEmpty(), "Keys : rien a signaler");
    ft::check (row ("OldSynth")->text (4).contains ("not on this computer") && row ("Echo")->text (4).contains ("not on this computer"), "absents (VST3 : le fichier ; AU : la liste)");
    ft::check (row ("Lost")->text (4).contains ("settings file not found"), "fichier des reglages perdu");
    ft::check (row ("Verb")->text (4) == "bypassed on 1 of 3" && row ("Verb")->child (0)->text (4) == "bypassed", row ("Verb")->text (4));
    w->pluginErrors.insert ((int) at (9, 1), "no licence");
    plugins::setTestResult (w->projectPlugins().first().info.key(), "ok", "1.2", {});
    row ("Keys")->setExpanded (true);
    ft::wait (1300);
    ft::check (row ("Keys")->text (4).contains ("did not open") && row ("Keys")->text (4).contains ("Test OK"), row ("Keys")->text (4).left (40));
    ft::check (row ("Keys")->isExpanded() && row ("Keys")->child (1)->text (4).contains ("did not open") && row ("Keys")->child (0)->text (4).isEmpty(), "deplie reste deplie ; l'endroit en cause");
    d->resize (900, 330);
    row ("Verb")->setExpanded (true);
    d->grab().save ("c4_plugins.png");

    ft::section ("4. Double-clic : y aller");
    w->selectGroup (5);
    emit tree->itemDoubleClicked (row ("Keys"), 0);
    ft::check (w->state.group == 5, "ligne de plusieurs endroits : elle se deplie seulement");
    emit tree->itemDoubleClicked (row ("Keys")->child (1), 0);
    ft::check (w->state.group == 9 && w->state.sound == 1, "B2 01 : groupe et son choisis");
    emit tree->itemDoubleClicked (row ("OldSynth"), 0);
    ft::check (w->state.group == 2 && w->state.sound == 5, "un seul endroit : la ligne suffit");
    w->mixerDock->hide();
    emit tree->itemDoubleClicked (row ("Verb")->child (0), 0);
    ft::check (w->state.group == 1 && ! w->mixerDock->isHidden(), "effet d'un groupe : Mixer");
    w->soundMixDock->hide();
    emit tree->itemDoubleClicked (row ("Echo"), 0);
    ft::check (w->state.group == 0 && w->state.sound == 4 && ! w->soundMixDock->isHidden(), "effet d'un son : Mix Sounds");
    w->multiDock->hide();
    emit tree->itemDoubleClicked (row ("Verb")->child (2), 0);
    ft::check (! w->multiDock->isHidden(), "effet d'une piste : Multi Audio");

    ft::section ("5. Copy List, une seule fenetre");
    button ("Copy List")->click();
    const QString text = QGuiApplication::clipboard()->text();
    ft::check (text.contains (QString::fromUtf8 ("- Keys (VST3, Fz, 1.2): A 03 · B2 01")) && text.indexOf ("Instruments") < text.indexOf ("Effects"), "texte copie");
    w->showProjectPlugins();
    ft::check (w->findChildren<QDialog*> ("projectPlugins").size() == 1, "deja ouverte : la meme");
    d->close();
    ft::wait (60);
    ft::check (w->findChild<QDialog*> ("projectPlugins") == nullptr, "fermee");
    return ft::finish ("c4_project_plugins_test");
})
