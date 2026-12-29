// FX4 (29/12) : Fuzzy EQ dans l'appli : liste, un son, Maschine (deux pages PARAMS).
#include "harness.h"
#include "mixer_view.h"
#include "plugins.h"

#include <QListWidget>

FT_TEST_MAIN ("fx4_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto ours = plugins::builtIn();
    ft::check (std::ranges::count (ours, QString ("Fuzzy EQ"), &plugins::Info::name) == 1, "dans la liste");
    QTimer::singleShot (60, w.get(), [&]
    {
        auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        if (! ft::check (d != nullptr, "la liste est ouverte")) return;
        d->findChild<QLineEdit*>()->setText ("eq");
        d->accept();
    });
    const int snare = session::State::soundFxChain (0, 2);
    w->chooseFx (snare, 0);
    ft::wait (60);
    ft::check (plugins::nameOf (st.fxPath[(size_t) snare][0]) == "Fuzzy EQ", "pose sur le son A2");
    bool told = false;
    for (const auto& m : fake.only ("/fuzzy/proto/fx/set")) told |= m.arg (0) == snare && m.arg (1) == 0;
    ft::check (told, "le moteur le recoit, sur ce son");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_7");
    w->paramsOpen (1, snare, 0);
    QList<EngineLink::PluginParam> list;
    const QStringList names { "Low Cut", "Low Gain", "Mid 1 Freq", "Mid 1 Gain", "Mid 2 Freq", "Mid 2 Gain", "High Gain", "High Cut" };
    for (const auto& n : names) list.append ({ n, "50 %", 0.5f, 0 });
    emit w->engine->paramsReceived (1, snare, 0, 13, 0, list);
    ft::check (w->prmTotal == 13 && w->paramPages() - w->paramUserPages() == 2, "Maschine : 13 reglages, deux pages");
    ft::screens (*w).save (shotDir + "/fx4_maschine.png");
})
