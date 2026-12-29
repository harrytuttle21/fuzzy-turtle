// FX3 (28/12) : Fuzzy Maximizer dans l'appli : liste, master, Maschine (une page PARAMS).
#include "harness.h"
#include "mixer_view.h"
#include "plugins.h"

#include <QListWidget>

FT_TEST_MAIN ("fx3_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto ours = plugins::builtIn();
    ft::check (std::ranges::count (ours, QString ("Fuzzy Maximizer"), &plugins::Info::name) == 1, "dans la liste");
    QTimer::singleShot (60, w.get(), [&]
    {
        auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! ft::check (d != nullptr, "la liste est ouverte")) return;
        d->findChild<QLineEdit*>()->setText ("maxi");
        d->accept();
    });
    const int master = session::State::kMasterFx;
    w->chooseFx (master, 3);
    ft::wait (60);
    ft::check (plugins::nameOf (st.fxPath[(size_t) master][3]) == "Fuzzy Maximizer", "pose sur le master, 4e place");
    bool told = false;
    for (const auto& m : fake.only ("/fuzzy/proto/fx/set")) told |= m.arg (0) == master && m.arg (1) == 3;
    ft::check (told, "le moteur le recoit, sur le master");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_7");
    w->paramsOpen (1, master, 3);
    QList<EngineLink::PluginParam> list;
    const QStringList names { "Gain", "Ceiling", "Punch", "Release", "Auto Release", "Same Level" };
    for (const auto& n : names) list.append ({ n, "50 %", 0.5f, n.contains (" ") ? 2 : 0 });
    emit w->engine->paramsReceived (1, master, 3, 6, 0, list);
    ft::check (w->prmTotal == 6 && w->paramPages() - w->paramUserPages() == 1, "Maschine : tout sur une page");
    ft::screens (*w).save (shotDir + "/fx3_maschine.png");
})
