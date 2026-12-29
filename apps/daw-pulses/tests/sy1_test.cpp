// SY1 (29/12) : Fuzzy Bass dans l'appli : listes (ordinateur, Maschine), pose sur un pad, projet ; listes par ordre alphabetique.
#include "harness.h"
#include "plugins.h"

#include <QListWidget>

FT_TEST_MAIN ("sy1_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    QDir().mkpath (shotDir);
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    using S = session::State;
    const auto dialog = [&] (int pad, std::function<void (QDialog*, QListWidget*)> f)
    {
        QTimer::singleShot (60, w.get(), [f]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            if (ft::check (d != nullptr && d->findChild<QListWidget*>() != nullptr, "la liste est ouverte")) f (d, d->findChild<QListWidget*>());
        });
        w->loadPluginDialog (pad);
        ft::wait (60);
    };
    const auto soundName = [&] (int g, int pad) { const QString f = st.samples[(size_t) S::index (g, pad)]; return plugins::isPluginSound (f) ? plugins::nameOf (f) : QString ("-"); };

    ft::section ("1. Les listes");
    const auto sorted = [] (const QList<plugins::Info>& l) { return std::is_sorted (l.begin(), l.end(), [] (const plugins::Info& a, const plugins::Info& b) { return a.name.compare (b.name, Qt::CaseInsensitive) < 0; }); };
    ft::check (sorted (plugins::builtIn()) && plugins::effects().size() == 7 && sorted (plugins::effects()), "effets maison : par ordre alphabetique");
    ft::check (plugins::instruments().size() == 2 && plugins::instruments().first().name == "Fuzzy Bass" && plugins::instruments().last().name == "Fuzzy Synth", "sans aucun plugin installe, Fuzzy Bass et Fuzzy Synth (SY2) sont la");
    ft::check (std::ranges::count (plugins::effects(), QString ("Fuzzy Bass"), &plugins::Info::name) == 0, "et pas dans les effets");
    dialog (3, [&] (QDialog* d, QListWidget* l)
    {
        ft::check (l->count() == 2 && l->item (0)->text() == "Fuzzy Bass   (built in)" && d->findChild<QPushButton*> ("morePlugins") != nullptr, "la fenetre s'ouvre, avec un bouton vers les reglages des plugins");
        d->accept();
    });
    ft::check (soundName (0, 3) == "Fuzzy Bass" && st.playMode[(size_t) S::index (0, 3)] == S::Gate, "pose sur le pad 3, la note tient");
    {
        QFile f (st.samples[(size_t) S::index (0, 3)]);
        f.open (QIODevice::ReadOnly);
        const auto text = QString::fromUtf8 (f.readAll());
        ft::check (text.contains ("fuzzy.bass") && text.contains ("isInstrument=\"1\"") && text.contains ("format=\"Fuzzy\""), "le fichier dit au moteur : un instrument maison");
    }
    w->undo (false);
    ft::wait (60);
    ft::check (soundName (0, 3) == "-", "Cmd+Z : enleve");
    w->undo (true);
    ft::wait (60);
    ft::check (soundName (0, 3) == "Fuzzy Bass", "et remis");

    ft::section ("2. Avec d'autres plugins");
    QFile list (plugins::listFile());
    QDir().mkpath (QFileInfo (plugins::listFile()).absolutePath());
    list.open (QIODevice::WriteOnly);
    list.write ("<KNOWNPLUGINS><PLUGIN name=\"Echo\" format=\"VST3\" manufacturer=\"Y\" file=\"/L/echo.vst3\" isInstrument=\"0\"/><PLUGIN name=\"Analog\" format=\"VST3\" manufacturer=\"Y\" file=\"/L/a.vst3\" isInstrument=\"1\"/></KNOWNPLUGINS>");
    list.close();
    dialog (4, [&] (QDialog* d, QListWidget* l)
    {
        ft::check (l->count() == 3 && l->item (0)->text().startsWith ("Fuzzy Bass") && l->item (1)->text().startsWith ("Fuzzy Synth") && l->item (2)->text().startsWith ("Analog") && d->findChild<QPushButton*> ("morePlugins") == nullptr, "Fuzzy reste en tete, meme devant Analog");
        d->findChild<QLineEdit*>()->setText ("ana");
        ft::check (l->currentRow() == 2, "Search : OK prend ce qui se voit");
        d->grab().save (shotDir + "/sy1_list.png");
        d->accept();
    });
    ft::check (soundName (0, 4) == "Analog", "Analog sur le pad 4");
    const auto fx = plugins::effects();
    ft::check (fx.size() == 8 && fx.first().name == "Fuzzy Compressor" && fx.last().name == "Echo", "effets : les Fuzzy d'abord, puis Echo");
    bool missing = false;
    for (const auto& u : w->projectPlugins()) missing |= u.info.builtIn() && u.absent;
    ft::check (! missing, "View > Project Plugins : Fuzzy Bass n'est jamais absent");

    ft::section ("3. Sur la Maschine");
    ft::press (*w, "plug_in");
    st.sound = 5;
    w->pluginOpenList (MainWindow::PlPlugin);
    ft::check (w->plItems.size() == 3 && w->plItems.first().name == "Fuzzy Bass", "PLUG-IN : en tete de liste");
    ft::screens (*w).save (shotDir + "/sy1_maschine.png");
    w->pluginLoad();
    ft::wait (60);
    ft::check (soundName (0, 5) == "Fuzzy Bass", "LOAD : sur le pad 5 (" + soundName (0, 5) + ")");
    ft::check (st.samples[(size_t) S::index (0, 5)] != st.samples[(size_t) S::index (0, 3)], "chaque pad a ses propres reglages");
})
