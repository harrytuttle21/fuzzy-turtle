// RC4b3 (17/12) : plugins qui ne s'ouvrent pas : leurs reglages sont gardes, et copies par Save As
#include "harness.h"
#include "plugins.h"

namespace
{
using S = session::State;

// Faux moteur qui repond aux enregistrements : emplacement ouvert = il ecrit « ENGINE », sinon refus
struct Answers
{
    Answers (MainWindow& window, ft::FakeEngine& engine) : w (window), fake (engine)
    {
        QObject::connect (&timer, &QTimer::timeout, [this] { step(); });
        timer.start (10);
    }
    void step()
    {
        fake.read();
        auto todo = std::exchange (fake.messages, {});
        for (const auto& m : todo)
        {
            const bool fx = m.address == "/fuzzy/proto/fx/save";
            if (! fx && m.address != "/fuzzy/proto/plugin/save")
                continue;
            const int slot = fx ? 256 + m.arg (0) * 4 + m.arg (1) : m.arg (0) * 16 + m.arg (1) - 1;
            const QString file = m.args.value (2).toString();
            asked << QFileInfo (file).fileName();
            const bool ok = open.contains (slot);
            if (ok)
            {
                QFile f (file);
                f.open (QIODevice::WriteOnly);
                f.write (("<FUZZYPLUGIN name=\"Open\"><STATE>ENGINE-" + QString::number (slot) + "</STATE></FUZZYPLUGIN>").toUtf8());
            }
            if (fx) emit w.engine->fxSaved (m.arg (0), m.arg (1), file, ok);
            else    emit w.engine->pluginSaved (m.arg (0), m.arg (1), file, ok);
        }
    }
    MainWindow& w;
    ft::FakeEngine& fake;
    QTimer timer;
    QSet<int> open;                                  // emplacements dont le plugin est ouvert
    QStringList asked;                               // fichiers demandes au moteur
};

QString make (const QString& path, const QString& name, const QString& state)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"VST3\" file=\"/Library/Audio/Plug-Ins/VST3/%1.vst3\"/>"
                      "<STATE>%2</STATE></FUZZYPLUGIN>").arg (name, state).toUtf8());
    return path;
}
QString stateOf (const QString& path)
{
    QFile f (path);
    if (! f.open (QIODevice::ReadOnly))
        return "(no file)";
    const QString t = QString::fromUtf8 (f.readAll());
    return t.section ("<STATE>", 1).section ("</STATE>", 0, 0);
}
struct CloseBoxes                                    // ferme les fenetres, garde leurs textes
{
    CloseBoxes()
    {
        QObject::connect (&t, &QTimer::timeout, [this]
        {
            auto* top = QApplication::activeModalWidget();
            if (auto* b = qobject_cast<QMessageBox*> (top)) { texts << b->text(); b->accept(); }
            else if (top && top->objectName() == "unsavedPlugins") { ++lists; static_cast<QDialog*> (top)->accept(); }
        });
        t.start (30);
    }
    QTimer t;
    QStringList texts;
    int lists = 0;
};

void saveAs()
{
    ft::section ("1. Save As : un plugin pas ouvert est copie dans le nouveau projet");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    const QString p = tmp.path() + "/OLD.fuzzy/plugins/", q = tmp.path() + "/NEW.fuzzy";
    const int multi = S::multiFxChain (0);
    w->state.samples[S::index (0, 5)] = make (p + "A-05.fzplugin", "Lost", "lost-A05");
    w->state.samples[S::index (0, 6)] = make (p + "A-06.fzplugin", "Good", "good-A06");
    w->state.fxPath[(size_t) multi][0] = make (p + "FX-MULTI-01-1.fzplugin", "LostFx", "lost-fx");
    w->syncSamples();
    ft::wait (100);
    emit w->engine->pluginLoaded (0, 5, {}, "Unable to load VST-3 plug-in file");
    emit w->engine->fxLoaded (multi, 0, {}, "Unable to load VST-3 plug-in file");
    Answers a (*w, fake);
    a.open = { 5 };
    w->savePluginStates (q);
    ft::check (w->state.samples[S::index (0, 5)] == q + "/plugins/A-05.fzplugin", "instrument pas ouvert : le nouveau projet a son fichier (" + w->state.samples[S::index (0, 5)].section ('/', -3) + ")");
    ft::check (stateOf (q + "/plugins/A-05.fzplugin") == "lost-A05", "ses anciens reglages sont copies : " + stateOf (q + "/plugins/A-05.fzplugin"));
    ft::check (stateOf (q + "/plugins/FX-MULTI-01-1.fzplugin") == "lost-fx", "effet pas ouvert : pareil : " + stateOf (q + "/plugins/FX-MULTI-01-1.fzplugin"));
    ft::check (stateOf (q + "/plugins/A-06.fzplugin") == "ENGINE-5", "plugin ouvert : ses reglages du moment");
    ft::check (stateOf (p + "A-05.fzplugin") == "lost-A05", "l'ancien projet ne change pas");
    ft::check (! a.asked.contains ("A-05.fzplugin") && ! a.asked.contains ("FX-MULTI-01-1.fzplugin"), "le moteur n'est pas questionne pour eux : " + a.asked.join (", "));
}

void sameFile()
{
    ft::section ("2. Save : le fichier d'un plugin pas ouvert n'est pas ecrase par un autre");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    const QString proj = tmp.path() + "/P.fuzzy", p = proj + "/plugins/";
    // a) effet de Multi Audio d'un ancien projet : il pointe sur FX-A2-01-1, ecrit aussi par le pad A2 01
    const int multi = S::multiFxChain (0), sound = S::soundFxChain (8, 1);
    w->state.fxPath[(size_t) multi][0] = make (p + "FX-A2-01-1.fzplugin", "LostFx", "lost-multi");
    w->state.fxPath[(size_t) sound][0] = make (tmp.path() + "/new.fzplugin", "Good", "good");
    // b) plugin pas ouvert deplace de A-05 a A-07, un autre plugin mis sur A-05
    w->state.samples[S::index (0, 7)] = make (p + "A-05.fzplugin", "Lost", "lost-A05");
    w->state.samples[S::index (0, 5)] = make (tmp.path() + "/new2.fzplugin", "Good", "good");
    w->syncSamples();
    ft::wait (100);
    emit w->engine->fxLoaded (multi, 0, {}, "Unable to load VST-3 plug-in file");
    emit w->engine->pluginLoaded (0, 7, {}, "Unable to load VST-3 plug-in file");
    Answers a (*w, fake);
    a.open = { 256 + sound * 4, 4 };
    w->savePluginStates (proj);
    const QString fx = w->state.fxPath[(size_t) multi][0], snd = w->state.samples[S::index (0, 7)];
    ft::check (stateOf (fx) == "lost-multi", "effet de Multi Audio : " + QFileInfo (fx).fileName() + " contient " + stateOf (fx));
    ft::check (stateOf (snd) == "lost-A05", "instrument deplace : " + QFileInfo (snd).fileName() + " contient " + stateOf (snd));
}

void suspended()
{
    ft::section ("3. Plugins suspendus (deux plantages) : rien n'est demande au moteur");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    w->state.samples[S::index (0, 5)] = make (tmp.path() + "/OLD.fuzzy/plugins/A-05.fzplugin", "Good", "kept");
    w->pluginsSuspended = true;
    w->syncSamples();
    ft::wait (100);
    Answers a (*w, fake);
    w->savePluginStates (tmp.path() + "/NEW.fuzzy");
    ft::check (a.asked.isEmpty(), "demandes au moteur : " + QString::number (a.asked.size()));
    ft::check (stateOf (tmp.path() + "/NEW.fuzzy/plugins/A-05.fzplugin") == "kept", "reglages copies : " + stateOf (tmp.path() + "/NEW.fuzzy/plugins/A-05.fzplugin"));
}

void reasons()
{
    ft::section ("4. La raison affichee");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    CloseBoxes boxes;
    const auto tell = [&] (const QString& format, const QString& file)
    {
        boxes.texts.clear();
        const QString f = tmp.path() + "/" + QUuid::createUuid().toString (QUuid::WithoutBraces) + ".fzplugin";
        QFile out (f);
        out.open (QIODevice::WriteOnly);
        out.write (QString ("<FUZZYPLUGIN name=\"X\"><PLUGIN name=\"X\" format=\"%1\" file=\"%2\"/></FUZZYPLUGIN>").arg (format, file).toUtf8());
        out.close();
        w->state.samples[S::index (0, 5)] = f;
        emit w->engine->pluginLoaded (0, 5, {}, "No compatible plug-in format exists for this plug-in");
        ft::wait (50);
        return boxes.texts.value (0).section ('\n', 1);
    };
    QString t = tell ("VST3", "/Library/Audio/Plug-Ins/VST3/X.vst3");
    ft::check (t.contains ("not installed"), "absent : " + t);
    t = tell ("VST", "/Library/Audio/Plug-Ins/VST/X.vst");
    ft::check (t.contains ("VST2"), "VST2 : " + t);
    t = tell ("VST3", "/Volumes/Samples/VST3/X.vst3");
    ft::check (t.contains ("Samples") && t.contains ("not connected"), "disque : " + t);
}

void write (const QString& path, const QByteArray& data)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (data);
}
QByteArray element (const QString& name, const QString& format, const QString& file, const QString& version = "1.0")
{
    return QString ("<PLUGIN name=\"%1\" format=\"%2\" manufacturer=\"Maker\" version=\"%4\" file=\"%3\" isInstrument=\"1\"/>").arg (name, format, file, version).toUtf8();
}
void list (const QByteArray& inside) { write (plugins::listFile(), "<?xml version=\"1.0\"?>\n<KNOWNPLUGINS>" + inside + "</KNOWNPLUGINS>\n"); }

void cpus()
{
    ft::section ("5. Intel seulement, versions");
    QTemporaryDir tmp;
    const QByteArray intel = QByteArray::fromHex ("cffaedfe0700000103000000"), arm = QByteArray::fromHex ("cffaedfe0c00000100000000");
    QByteArray both = QByteArray::fromHex ("cafebabe00000002") + QByteArray::fromHex ("01000007") + QByteArray (16, 0) + QByteArray::fromHex ("0100000c") + QByteArray (16, 0);
    write (tmp.path() + "/I.vst3/Contents/MacOS/I", intel);
    write (tmp.path() + "/A.vst3/Contents/MacOS/A", arm);
    write (tmp.path() + "/U.vst3/Contents/MacOS/U", both);
    ft::check (plugins::cpusOf (tmp.path() + "/U.vst3") == QStringList { "x86_64", "arm64" }, "universal : " + plugins::cpusOf (tmp.path() + "/U.vst3").join (' '));
    const auto why = [&] (const QString& n, const QString& cpu)
    {
        write (tmp.path() + "/s.fzplugin", "<FUZZYPLUGIN name=\"" + n.toUtf8() + "\">" + element (n, "VST3", tmp.path() + "/" + n + ".vst3", "8.1.0") + "</FUZZYPLUGIN>");
        return plugins::whyNotOpened (tmp.path() + "/s.fzplugin", "ENGINE", cpu);
    };
    list ({});
    ft::check (why ("I", "arm64").startsWith ("Intel only"), why ("I", "arm64").simplified());
    ft::check (why ("I", "x86_64").startsWith ("ENGINE"), "Intel sur Intel : le message du moteur");
    ft::check (why ("A", "x86_64").startsWith ("Apple silicon only"), why ("A", "x86_64").simplified());
    ft::check (why ("U", "arm64").startsWith ("ENGINE"), "universal : le message du moteur");
    ft::check (why ("U", "arm64").contains ("Saved with version 8.1.0"), "version du projet");
    list (element ("U", "VST3", tmp.path() + "/U.vst3", "8.0.2"));
    ft::check (why ("U", "arm64").contains ("8.1.0, this computer has 8.0.2"), why ("U", "arm64").simplified());
    write (tmp.path() + "/au.fzplugin", "<FUZZYPLUGIN name=\"Z\">" + element ("Z", "AudioUnit", "AudioUnit:Synths/aumu,z,z") + "</FUZZYPLUGIN>");
    ft::check (plugins::whyNotOpened (tmp.path() + "/au.fzplugin", "ENGINE").startsWith ("not installed"), "AU absent");
}

// Clique un bouton de la prochaine boite (debut du texte) ; garde les textes
struct Choose
{
    explicit Choose (const QString& button)
    {
        QObject::connect (&t, &QTimer::timeout, [this, button]
        {
            auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget());
            if (! box)
                return;
            texts << box->text() + " / " + box->informativeText();
            box->grab().save ("rc4b3_box.png");
            for (auto* b : box->buttons())
                if (b->text().remove ('&').startsWith (button)) { b->click(); return; }
            box->accept();
        });
        t.start (30);
    }
    QTimer t;
    QStringList texts;
};

void elsewhere()
{
    ft::section ("6. Le meme plugin ailleurs");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    write (tmp.path() + "/here/Synth.vst3", "x");
    const QString proj = tmp.path() + "/P.fuzzy", old = proj + "/plugins/A-05.fzplugin";
    const size_t a5 = (size_t) S::index (0, 5);
    const auto sound = [&] { write (old, "<FUZZYPLUGIN name=\"Synth\">" + element ("Synth", "VST3", "/gone/Synth.vst3") + "<STATE>12.abc+/&lt;</STATE></FUZZYPLUGIN>"); };
    auto w = ft::makeWindow();
    const auto start = [&] { w->state.samples[a5] = old; w->syncSamples(); ft::wait (50); fake.clear(); };
    {   // meme format
        sound();
        list (element ("Synth", "AudioUnit", "AudioUnit:x") + element ("Synth", "VST3", tmp.path() + "/here/Synth.vst3"));
        start();
        Choose c ("OK");
        emit w->engine->pluginLoaded (0, 5, {}, "ENGINE");
        ft::wait (100);
        const QString now = w->state.samples[a5];
        ft::check (c.texts.isEmpty() && now != old && plugins::infoOf (now).file == tmp.path() + "/here/Synth.vst3", "meme format : pris sans question");
        ft::check (stateOf (now) == "12.abc+/&lt;", "avec ses reglages : " + stateOf (now));
        const auto sent = fake.only ("/fuzzy/proto/sample");
        ft::check (sent.size() == 1, "envoye au moteur une fois");
        emit w->engine->pluginLoaded (0, 5, {}, "ENGINE");    // il ne s'ouvre pas non plus
        ft::wait (150);
        ft::check (w->state.samples[a5] == old && c.texts.size() == 1 && fake.count ("/fuzzy/proto/sample") == 1, "echec aussi : retour au fichier du projet, un message, pas de boucle");
        w->syncSamples();
        ft::wait (50);
        ft::check (fake.count ("/fuzzy/proto/sample") == 1, "pas renvoye au moteur");
        w->retryClosedPlugins();
        w->syncSamples();
        ft::wait (50);
        ft::check (fake.count ("/fuzzy/proto/sample") == 2, "projet rouvert : essaye de nouveau");
    }
    list (element ("Synth", "AudioUnit", "AudioUnit:x"));
    {   // autre format : non
        start();
        Choose c ("Keep");
        emit w->engine->pluginLoaded (0, 5, {}, "ENGINE");
        ft::wait (150);
        ft::check (c.texts.size() == 1 && c.texts[0].contains ("Its AU version") && w->state.samples[a5] == old, "autre format, Keep As Is : rien ne change");
    }
    {   // autre format : oui, puis Save
        Choose c ("Use the AU");
        w->pluginErrors.clear();
        emit w->engine->pluginLoaded (0, 5, {}, "ENGINE");
        ft::wait (150);
        ft::check (plugins::infoOf (w->state.samples[a5]).format == "AudioUnit", "Use the AU Version");
        emit w->engine->pluginLoaded (0, 5, "Synth", {});
        Answers a (*w, fake);
        a.open = { 4 };
        ft::check (w->savePluginStates (proj), "Save");
        ft::check (stateOf (old) == "ENGINE-4" && stateOf (proj + "/plugins/old/A-05 VST3.fzplugin") == "12.abc+/&lt;", "l'ancien fichier est garde : " + stateOf (proj + "/plugins/old/A-05 VST3.fzplugin"));
        w->savePluginStates (tmp.path() + "/Q.fuzzy");
        ft::check (stateOf (tmp.path() + "/Q.fuzzy/plugins/old/A-05 VST3.fzplugin") == "12.abc+/&lt;", "et copie par Save As");
    }
    {   // effet : meme format, bypass garde ; la raison suit un effet deplace
        sound();
        list (element ("Synth", "VST3", tmp.path() + "/here/Synth.vst3"));
        w->state.fxPath[0][0] = old;
        w->state.fxBypass[0][0] = true;
        w->syncFx();
        emit w->engine->fxLoaded (0, 0, {}, "ENGINE");
        ft::wait (50);
        ft::check (w->state.fxPath[0][0] != old && w->state.fxBypass[0][0], "effet : pareil, bypass garde");
        w->moveFx (0, 0, 2, false);
        ft::check (w->fxErrors.contains (2) && ! w->fxErrors.contains (0), "effet deplace : la raison suit");
    }
}

void tryAgain()
{
    ft::section ("7. Try Again");
    list (element ("Synth", "VST3", "/x/Synth.vst3") + "<BLACKLISTED id=\"/x/Bad.vst3\"/><BLACKLISTED id=\"/x/Other.vst3\"/>");
    auto w = ft::makeWindow();
    std::unique_ptr<QWidget> page (w->prefPlugins());
    page->resize (760, 520);
    page->show();
    auto* tree = page->findChild<QTreeWidget*>();
    auto* button = page->findChild<QPushButton*> ("tryAgain");
    ft::check (button && ! button->isEnabled(), "rien de choisi : bouton gris");
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem (i)->text (0) == "Synth") tree->setCurrentItem (tree->topLevelItem (i));
    ft::check (! button->isEnabled(), "plugin normal : gris");
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem (i)->text (0) == "Bad") tree->setCurrentItem (tree->topLevelItem (i));
    ft::check (button->isEnabled(), "plugin ⛔ : actif");
    ft::wait (50);
    page->grab().save ("rc4b3_manager.png");
    button->click();
    ft::wait (100);
    ft::check (plugins::scanCrashed() == QStringList { "/x/Other.vst3" } && (plugins::load().size() == 1 || ! EngineLink::findEngine().isEmpty()), "seul ce plugin sort de la liste noire");
    if (! EngineLink::findEngine().isEmpty())        // FUZZY_ENGINE=.../fuzzy_pad_sound : la vraie recherche
    {
        auto* rescan = [&] { for (auto* b : page->findChildren<QPushButton*>()) if (b->text() == "Rescan") return b; return (QPushButton*) nullptr; }();
        for (int i = 0; i < 300 && ! rescan->isEnabled(); ++i)
            ft::wait (100);
        QStringList texts;
        for (auto* l : page->findChildren<QLabel*>())
            texts << l->text();
        ft::check (texts.join ('|').contains ("Bad did not crash"), "vraie recherche finie : " + texts.filter ("Bad").join (' '));
    }
    ft::check (! plugins::forgetCrash ("/x/none"), "inconnu : liste intacte");
}
}

FT_TEST_MAIN ("rc4b3_test", {
    static QTemporaryDir home;                       // ~/.config/fuzzy-turtle du test
    qputenv ("HOME", home.path().toUtf8());
    saveAs(); sameFile(); suspended(); reasons(); cpus(); elsewhere(); tryAgain();
})
