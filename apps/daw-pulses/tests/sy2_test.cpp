// SY2 (29/12) : Fuzzy Synth dans l'appli : pose par la Maschine, trois pages PARAMS.
#include "harness.h"
#include "plugins.h"

FT_TEST_MAIN ("sy2_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    QDir().mkpath (shotDir);
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    using S = session::State;
    ft::press (*w, "plug_in");
    st.sound = 7;
    w->pluginOpenList (MainWindow::PlPlugin);
    ft::check (w->plItems.size() == 2 && w->plItems[1].name == "Fuzzy Synth", "PLUG-IN : Fuzzy Bass, puis Fuzzy Synth");
    w->pluginMove (1);
    w->pluginLoad();
    ft::wait (60);
    const QString file = st.samples[(size_t) S::index (0, 7)];
    ft::check (plugins::nameOf (file) == "Fuzzy Synth" && plugins::infoOf (file).instrument, "LOAD : sur le pad 7");
    ft::check (st.playMode[(size_t) S::index (0, 7)] == S::Gate, "la note tient");
    w->paramsOpen (0, 0, 7);
    QList<EngineLink::PluginParam> list;
    const QStringList names { "Cutoff", "Resonance", "Filter Env", "Filter Decay", "Unison", "Chorus", "LFO Depth", "Volume" };
    for (const auto& n : names) list.append ({ n, "50 %", 0.5f, 0 });
    emit w->engine->paramsReceived (0, 0, 7, 24, 0, list);
    ft::check (w->prmTotal == 24 && w->paramPages() - w->paramUserPages() == 3, "Maschine : 24 reglages, trois pages");
    ft::screens (*w).save (shotDir + "/sy2_maschine.png");
})
