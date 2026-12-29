// FX1 (28/12) : les effets maison dans l'appli : listes (Mixer, Maschine), projet, Project Plugins, « Save With Samples », sans aucun plugin installe.
#include "harness.h"
#include "mixer_view.h"
#include "plugins.h"

#include <QListWidget>
#include <QXmlStreamReader>

FT_TEST_MAIN ("fx1_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    const auto name = [&] (int c, int k) { return st.fxPath[(size_t) c][(size_t) k].isEmpty() ? QString ("-") : plugins::nameOf (st.fxPath[(size_t) c][(size_t) k]); };
    const auto dialog = [&] (int chain, int slot, std::function<void (QDialog*, QListWidget*)> inside)
    {
        QTimer::singleShot (60, w.get(), [&, inside]
        {
            auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget());
            auto* l = d ? d->findChild<QListWidget*>() : nullptr;
            if (! ft::check (l != nullptr, "la liste est ouverte")) { if (d) d->reject(); return; }
            inside (d, l);
        });
        w->chooseFx (chain, slot);
        ft::wait (60);
    };

    ft::section ("1. Aucun plugin sur cet ordinateur");
    ft::check (plugins::load().isEmpty() && plugins::builtIn().size() >= 3 && plugins::effects().size() >= 7 && plugins::effects().first().builtIn(), "les effets maison sont la, sans recherche");
    dialog (0, 0, [&] (QDialog* d, QListWidget* l)
    {
        ft::check (l->item (0)->text() == "Fuzzy Compressor   (built in)" && l->item (1)->text().startsWith ("Fuzzy Delay") && l->item (6)->text().startsWith ("Fuzzy Transient"), "en tete de liste, par ordre alphabetique (SY1) : " + l->item (0)->text());
        ft::check (d->findChild<QPushButton*> ("morePlugins") != nullptr, "un bouton mene aux reglages des plugins");
        QDir().mkpath (shotDir);
        d->grab().save (shotDir + "/fx1_list.png");
        d->findChild<QLineEdit*>()->setText ("filter");
        ft::check (l->item (0)->isHidden() && ! l->item (3)->isHidden(), "Search : seul le Filter reste");
        ft::check (l->currentRow() == 3, "et il est choisi : OK suffit");
        d->accept();
    });
    ft::check (name (0, 0) == "Fuzzy Filter", "pose sur le groupe A : " + name (0, 0));
    dialog (0, 1, [&] (QDialog* d, QListWidget* l) { l->setCurrentRow (0); d->findChild<QLineEdit*>()->setText ("zzz"); d->accept(); });
    ft::check (name (0, 1) == "-", "recherche sans resultat puis OK : rien n'est pose");
    dialog (0, 1, [&] (QDialog* d, QListWidget* l) { l->setCurrentRow (0); d->accept(); });
    dialog (session::State::kMasterFx, 0, [&] (QDialog* d, QListWidget* l) { l->setCurrentRow (6); d->accept(); });
    ft::check (name (0, 1) == "Fuzzy Compressor" && name (session::State::kMasterFx, 0) == "Fuzzy Transient", "un autre a cote, un sur le master");
    const auto sent = fake.only ("/fuzzy/proto/fx/set");
    ft::check (sent.size() >= 3, "le moteur les recoit comme un plugin");
    {
        QFile f (st.fxPath[0][0]);
        f.open (QIODevice::ReadOnly);
        QXmlStreamReader x (&f);
        x.readNextStartElement(); x.readNextStartElement();
        const auto a = x.attributes();
        ft::check (x.name() == QLatin1String ("PLUGIN") && a.value ("format") == QLatin1String ("Fuzzy") && a.value ("file") == QLatin1String ("fuzzy.filter") && a.value ("isInstrument") == QLatin1String ("0"), "le fichier dit au moteur lequel ouvrir");
    }
    w->undo (false);
    ft::wait (60);
    ft::check (name (session::State::kMasterFx, 0) == "-" && name (0, 1) == "Fuzzy Compressor", "Cmd+Z retire le dernier");
    w->undo (true);
    ft::wait (60);

    ft::section ("2. Project Plugins, erreurs, Save With Samples");
    {
        const auto all = w->projectPlugins();
        bool missing = false;
        for (const auto& u : all) missing |= u.absent;
        ft::check (all.size() == 3 && ! missing, "View > Project Plugins : trois, aucun absent");
    }
    QFile list (plugins::listFile());
    QDir().mkpath (QFileInfo (plugins::listFile()).absolutePath());
    list.open (QIODevice::WriteOnly);
    list.write ("<KNOWNPLUGINS><PLUGIN name=\"Echo\" format=\"VST3\" manufacturer=\"Y\" file=\"/L/echo.vst3\" isInstrument=\"0\"/><PLUGIN name=\"Piano\" format=\"VST3\" manufacturer=\"Y\" file=\"/L/p.vst3\" isInstrument=\"1\"/></KNOWNPLUGINS>");
    list.close();
    {
        const auto all = w->projectPlugins();
        bool missing = false;
        for (const auto& u : all) missing |= u.absent;
        ft::check (! missing, "avec d'autres plugins connus : toujours aucun absent");
        const auto fx = plugins::effects();
        ft::check (fx.last().name == "Echo" && std::all_of (fx.begin(), fx.end() - 1, [] (const plugins::Info& p) { return p.builtIn() && ! p.instrument; }), "les plugins cochés suivent les effets maison (pas les instruments)");
    }
    ft::check (plugins::whyNotOpened (st.fxPath[0][0], "not in this version") == "not in this version", "effet inconnu d'une vieille version : le message du moteur, tel quel");
    dialog (1, 0, [&] (QDialog* d, QListWidget*) { ft::check (d->findChild<QPushButton*> ("morePlugins") == nullptr, "des plugins sont connus : plus de bouton"); d->reject(); });
    {
        QString said;
        QTimer::singleShot (80, w.get(), [&] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) { said = b->text(); b->accept(); } });
        w->tellCopies ({}, {});
        ft::wait (120);
        ft::check (said.isEmpty(), "Save With Samples : rien a installer sur l'autre ordinateur" + said);
    }

    ft::section ("3. Sur la Maschine");
    ft::press (*w, "mixer");
    ft::press (*w, "screen_7");
    ft::press (*w, "screen_2");
    w->fxSel = QPoint (2, 0);
    ft::press (*w, "screen_5");
    ft::check (w->mixFxList && w->fxItems.first().name == "Fuzzy Compressor", "MIXER > FX > ADD FX : en tete de liste");
    ft::screens (*w).save (shotDir + "/fx1_maschine.png");
    w->soundKnob (5, 12);
    ft::press (*w, "screen_6");
    ft::wait (50);
    ft::check (name (2, 0) == "Fuzzy Delay", "LOAD : sur le groupe C");
})
