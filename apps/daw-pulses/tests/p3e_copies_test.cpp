// P3e (24/12) : copie automatique des reglages d'un plugin separe : au Stop, a la fermeture de sa fenetre, apres un encodeur (a
// l'arret) ; seulement les plugins touches ; relance avec la copie ; le projet n'est jamais modifie ; copies oubliees apres Save.
#include "harness.h"
#include "plugins.h"

namespace
{
QByteArray plug (const char* name, bool synth = true)
{
    return QString ("<PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\" version=\"1.2\" uid=\"1\" isInstrument=\"%2\"/>").arg (name).arg (synth).toUtf8();
}
QString put (const QString& path, const QByteArray& text)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    return path;
}
QByteArray sound (const char* name, const char* state, bool synth = true)
{
    return QString ("<FUZZYPLUGIN name=\"%1\">").arg (name).toUtf8() + plug (name, synth) + "<STATE>" + state + "</STATE></FUZZYPLUGIN>";
}
}

FT_TEST_MAIN ("p3e_copies_test", {
    ft::FakeEngine fake;
    QTemporaryDir dir;
    auto w = ft::makeWindow();
    plugins::setSeparate (true);
    w.reset();
    w = ft::makeWindow (false);
    put (plugins::listFile(), "<KNOWNPLUGINS>" + plug ("Kontakt 8") + plug ("Massive X") + plug ("Reverb", false) + "</KNOWNPLUGINS>");
    const QString kontakt = put (dir.path() + "/k.fzplugin", sound ("Kontakt 8", "saved"));
    const QString massive = put (dir.path() + "/m.fzplugin", sound ("Massive X", "saved"));
    const QString verb = put (dir.path() + "/v.fzplugin", sound ("Reverb", "saved", false));
    w->state.samples[4] = kontakt;
    w->state.samples[5] = massive;
    w->state.fxPath[16][1] = verb;
    w->selectGroup (0);
    w->refreshAll();
    w->syncSamples();
    w->syncFx();
    ft::wait (80);
    const auto asked = [&] { ft::wait (50); return fake.only ("/fuzzy/proto/plugin/copy"); };
    const auto lastSent = [&] (const char* address, int a, int b, int at) { ft::wait (60); QString file; for (const auto& m : fake.only (address)) if (m.args.value (0).toInt() == a && m.args.value (1).toInt() == b) file = m.args.value (at).toString(); return file; };
    // Le moteur ecrit la copie et repond
    const auto answer = [&] (const QString& file, const char* name, const char* state, bool ok = true) { if (ok) put (file, sound (name, state)); emit w->engine->pluginCopied (file, ok); };

    ft::section ("1. Seulement les plugins touches (1a), au Stop (2a)");
    w->transport->play();
    ft::wait (50);
    w->transport->stop();
    ft::wait (900);
    ft::check (asked().empty(), "rien touche : pas de copie");
    w->prmKind = 0; w->prmA = 0; w->prmB = 5;
    w->transport->play();
    w->touchPlugin (w->paramsFile());
    ft::wait (3300);
    ft::check (asked().empty() && w->touchedPlugins == QSet<QString> { kontakt }, "un encodeur pendant la lecture : rien avant le Stop");
    w->transport->stop();
    ft::wait (200);
    w->transport->play();
    ft::wait (900);
    ft::check (asked().empty(), "Stop puis Play tout de suite : toujours rien");
    w->transport->stop();
    ft::wait (900);
    auto all = asked();
    ft::check (all.size() == 1 && all[0].args.mid (0, 3) == QVariantList ({ 0, 0, 5 }), "Stop : Kontakt seulement");
    const QString copy = all.empty() ? QString() : all[0].args.value (3).toString();
    ft::check (! copy.startsWith (dir.path()) && copy.endsWith (".fzplugin") && w->touchedPlugins.isEmpty(), "dans un fichier a part");
    answer (copy, "Kontakt 8", "copied");
    ft::check (w->openFileOf (kontakt) == copy && w->openFileOf (massive) == massive && w->state.samples[4] == kontakt, "gardee ; le projet ne change pas");

    ft::section ("2. La relance reprend la copie");
    fake.clear();
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (lastSent ("/fuzzy/proto/sample", 0, 5, 2) == copy, "le moteur ouvre la copie");
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    ft::check (w->toastText == "KONTAKT 8 IS BACK" && w->statusBar()->currentMessage().contains ("automatic copy"), "ordinateur : " + w->statusBar()->currentMessage());
    emit w->engine->pluginCrashed (0, 0, 5, "Kontakt 8");
    ft::check (w->crashedPlugins.contains (4) && ! QFile::exists (copy) && w->openFileOf (kontakt) == kontakt, "2e plantage dans la minute : la copie est oubliee");
    fake.clear();
    w->restartPlugin (4);
    ft::check (lastSent ("/fuzzy/proto/sample", 0, 5, 2) == kontakt, "Restart Plugin : son dernier enregistrement");
    emit w->engine->pluginLoaded (0, 5, "Kontakt 8", "");
    ft::check (w->statusBar()->currentMessage().contains ("last save"), "ordinateur : " + w->statusBar()->currentMessage());

    ft::section ("3. La fenetre : copie en la fermant, meme pendant la lecture");
    fake.clear();
    w->transport->play();
    emit w->engine->pluginWindow (0, 0, 6, true);
    ft::check (asked().empty(), "ouverte : rien");
    emit w->engine->pluginWindow (0, 0, 6, false);
    all = asked();
    ft::check (all.size() == 1 && all[0].args.mid (0, 3) == QVariantList ({ 0, 0, 6 }), "fermee : Massive X");
    const QString first = all[0].args.value (3).toString();
    w->touchPlugin (massive);
    emit w->engine->pluginWindow (0, 0, 6, true);
    emit w->engine->pluginWindow (0, 0, 6, false);
    ft::check (asked().size() == 1 && w->touchedPlugins.contains (massive), "refermee pendant une copie : pas deux a la fois, ce sera la suivante");
    answer (first, "Massive X", "one");
    w->transport->stop();
    ft::wait (900);
    all = asked();
    const QString second = all.back().args.value (3).toString();
    answer (second, "Massive X", "two");
    ft::check (all.size() == 2 && w->openFileOf (massive) == second && ! QFile::exists (first), "au Stop : la nouvelle remplace l'ancienne");
    fake.clear();
    emit w->engine->pluginWindow (1, 16, 1, true);
    w->copyTouched();
    all = asked();
    ft::check (all.size() == 1 && all[0].args.mid (0, 3) == QVariantList ({ 1, 16, 1 }) && w->touchedPlugins.contains (verb), "effet, fenetre ouverte au Stop : copie, et encore a la fermeture");
    const QString fxCopy = all[0].args.value (3).toString();
    answer (fxCopy, "Reverb", "wet");
    w->moveFx (16, 1, 0);
    emit w->engine->pluginWindow (1, 16, 0, false);
    all = asked();
    ft::check (all.size() == 2 && all[1].args.mid (0, 3) == QVariantList ({ 1, 16, 0 }), "effet deplace : demande a sa nouvelle place");
    answer (all[1].args.value (3).toString(), "Reverb", "", false);
    ft::check (w->openFileOf (verb) == fxCopy && w->touchedPlugins.contains (verb), "copie ratee : l'ancienne reste, nouvel essai au prochain Stop");

    ft::section ("4. Tout le moteur redemarre : les copies aussi");
    fake.clear();
    emit w->engine->stopped ("test");
    w->syncSamples();
    ft::check (lastSent ("/fuzzy/proto/sample", 0, 6, 2) == second && lastSent ("/fuzzy/proto/sample", 0, 5, 2) == kontakt && lastSent ("/fuzzy/proto/fx/set", 16, 0, 2) == fxCopy, "Massive X et la reverb : leur copie ; Kontakt : son fichier");
    emit w->engine->pluginLoaded (0, 6, "Massive X", "");

    ft::section ("5. A l'arret : 3 s apres un encodeur");
    fake.clear();
    w->touchPlugin (kontakt);
    ft::wait (1500);
    ft::check (asked().empty(), "pas tout de suite");
    ft::wait (2000);
    all = asked();
    ft::check (all.size() == 1, "3 s apres : copie");
    const QString late = all[0].args.value (3).toString();

    ft::section ("6. Enregistrer : les copies ne servent plus");
    emit w->engine->pluginWindow (0, 0, 6, true);
    w->pluginErrors.insert (256 * 0 + 5, "it crashed");   // Massive X coupe : pas enregistre
    const QString folder = dir.path() + "/SONG.fuzzy";
    QTimer box;
    QObject::connect (&box, &QTimer::timeout, w.get(), [&] {
        if (auto* m = QApplication::activeModalWidget()) m->close();
        for (const auto& m : fake.only ("/fuzzy/proto/plugin/save")) emit w->engine->pluginSaved (m.args.value (0).toInt(), m.args.value (1).toInt(), put (m.args.value (2).toString(), sound ("Kontakt 8", "new")), true);
        for (const auto& m : fake.only ("/fuzzy/proto/fx/save")) emit w->engine->fxSaved (m.args.value (0).toInt(), m.args.value (1).toInt(), put (m.args.value (2).toString(), sound ("Reverb", "new", false)), true);
    });
    box.start (50);
    w->savePluginStates (folder);
    box.stop();
    const QString k2 = w->state.samples[4]; const QString m2 = w->state.samples[5]; const QString v2 = w->state.fxPath[16][0];
    ft::check (k2.startsWith (folder) && w->openFileOf (k2) == k2 && w->openFileOf (v2) == v2 && ! QFile::exists (fxCopy), "Kontakt et la reverb : enregistres, plus de copie");
    ft::check (m2.startsWith (folder) && w->openFileOf (m2) == second, "Massive X coupe : sa copie reste, avec le nouveau nom de fichier");
    ft::check (w->pluginWindows == QSet<QString> { m2 } && w->touchedPlugins.contains (m2), "sa fenetre aussi");
    put (late, sound ("Kontakt 8", "old"));
    emit w->engine->pluginCopied (late, true);
    ft::check (w->openFileOf (k2) == k2 && ! QFile::exists (late), "copie arrivee apres l'enregistrement : jetee");
    w->pluginErrors.clear();
    w->engine->keptInside = QStringList ("VST3|Kontakt 8");
    w->touchedPlugins.clear();
    w->touchPlugin (k2);
    ft::check (w->touchedPlugins.isEmpty(), "Keep in Engine : pas de copie");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());   // rien a enregistrer : pas de question
    w->project.markSaved();
    w->newProject();
    ft::check (w->settingsCopies.isEmpty() && w->pluginWindows.isEmpty() && ! QFile::exists (second), "autre projet : tout est oublie");
})
