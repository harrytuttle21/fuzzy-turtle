// FX2 (28/12) : Fuzzy Delay et Fuzzy Reverb dans l'appli : liste, bus d'effets, Maschine (deux pages PARAMS).
#include "harness.h"
#include "mixer_view.h"
#include "plugins.h"

#include <QListWidget>
#include <QXmlStreamReader>

FT_TEST_MAIN ("fx2_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto name = [&] (int c, int k) { return st.fxPath[(size_t) c][(size_t) k].isEmpty() ? QString ("-") : plugins::nameOf (st.fxPath[(size_t) c][(size_t) k]); };
    const auto pick = [&] (int chain, int slot, const QString& search)
    {
        QTimer::singleShot (60, w.get(), [&, search]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            if (! ft::check (d != nullptr, "la liste est ouverte")) return;
            d->findChild<QLineEdit*>()->setText (search);
            d->accept();
        });
        w->chooseFx (chain, slot);
        ft::wait (60);
    };

    ft::section ("1. La liste, un bus, une voie");
    const auto ours = plugins::builtIn();
    ft::check (std::ranges::count (ours, QString ("Fuzzy Delay"), &plugins::Info::name) == 1 && std::ranges::count (ours, QString ("Fuzzy Reverb"), &plugins::Info::name) == 1, "Delay et Reverb dans la liste");
    const int bus = session::State::busFxChain (0);
    pick (bus, 0, "verb");
    pick (2, 0, "delay");
    ft::check (name (bus, 0) == "Fuzzy Reverb" && name (2, 0) == "Fuzzy Delay", "Reverb sur le bus 1, Delay sur le groupe C");
    {
        QFile f (st.fxPath[(size_t) bus][0]);
        f.open (QIODevice::ReadOnly);
        const auto text = QString::fromUtf8 (f.readAll());
        ft::check (text.contains ("fuzzy.reverb") && ! text.contains ("<STATE"), "fichier neuf, sans reglages : le moteur met Mix a 100 % sur un bus");
    }
    bool told = false;
    for (const auto& m : fake.only ("/fuzzy/proto/fx/set")) told |= m.arg (0) == bus;
    ft::check (told, "le moteur sait que c'est sur le bus");

    ft::section ("2. Sur la Maschine : 10 reglages, deux pages");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_7");
    w->paramsOpen (1, 2, 0);
    QList<EngineLink::PluginParam> list;
    const QStringList names { "Time", "Feedback", "Low Cut", "High Cut", "Mod", "Width", "Duck", "Mix", "Mode", "Hold" };
    for (const auto& n : names) list.append ({ n, "50 %", 0.5f, n == "Time" ? 14 : 0 });
    emit w->engine->paramsReceived (1, 2, 0, 10, 0, list.mid (0, 8));
    ft::check (w->prmTotal == 10 && w->paramPages() - w->paramUserPages() == 2, "8 boutons sur la 1re page, Mode et Hold sur la 2e");
    ft::screens (*w).save (shotDir + "/fx2_maschine.png");
})
