// RC4b2 (16/12) : vues Live / Mix (raccourcis, relance), effets de Multi Audio (nom, fichier), molette avec
// Cmd, PC KEYS > Pads, Help > How To
#include "harness.h"
#define private public
#define protected public
#include "mixer_view.h"
#include "keyboard_view.h"
#undef private
#undef protected
#include <QTextBrowser>

extern Q_GUI_EXPORT bool qt_sendShortcutOverrideEvent (QObject*, ulong, int, Qt::KeyboardModifiers, const QString&, bool, ushort);

namespace
{
using S = session::State;
constexpr int kLayout = 12;
bool front (QDockWidget* d) { return d->isVisible() && ! d->widget()->visibleRegion().isEmpty(); }
QString bottomTabs (MainWindow& w)
{
    for (auto* b : w.findChildren<QTabBar*> (QString(), Qt::FindDirectChildrenOnly))
    {
        QStringList l;
        for (int k = 0; k < b->count(); ++k)
            l << b->tabText (k);
        if (b->isVisible() && l.contains ("Repeat"))
            return l.join (' ');
    }
    return {};
}
bool viewOk (MainWindow& w, const QString& v)
{
    auto* top = v == "Mix" ? w.soundMixDock : w.songDock;
    return front (top) && front (w.mixerDock) && bottomTabs (w) == "Mixer Keyboard Sound Repeat Notes" && w.patternsToolBar->isVisible()
        && w.tabifiedDockWidgets (w.rollDock).contains (w.soundMixDock) && ! w.tabifiedDockWidgets (w.rollDock).contains (w.mixerDock)
        && w.tabifiedDockWidgets (w.mixerDock).contains (w.soundDock);
}
void shortcut (MainWindow& w, int key, Qt::KeyboardModifiers m)
{
    w.activateWindow();
    ft::wait (60);
    qt_sendShortcutOverrideEvent (w.windowHandle(), 0, key, m, {}, false, 1);
    ft::wait (300);
}
void key (MainWindow& w, int k, bool down, Qt::KeyboardModifiers m = Qt::NoModifier, const QString& text = {})
{
    QKeyEvent e (down ? QEvent::KeyPress : QEvent::KeyRelease, k, m, text);
    QApplication::sendEvent (&w, &e);
    ft::wait (15);
}
void wheel (QWidget* on, QPointF p, QPoint px, QPoint angle, Qt::KeyboardModifiers m = Qt::NoModifier, Qt::ScrollPhase ph = Qt::NoScrollPhase)
{
    QWheelEvent e (p, on->mapToGlobal (p), px, angle, Qt::NoButton, m, ph, false);
    QApplication::sendEvent (on, &e);
}

void views()
{
    ft::section ("1. Vues : raccourcis et relance");
    for (const QString v : { "Mix", "Live" })
    {
        {
            auto w = ft::makeWindow (true, 1470, 870);
            ft::wait (600);
            const int n = v == "Live" ? 2 : 3;
            shortcut (*w, Qt::Key_0 + n, Qt::MetaModifier | Qt::AltModifier);
            ft::check (viewOk (*w, v), v + " : raccourci des vues");
            shortcut (*w, Qt::Key_1, Qt::MetaModifier | Qt::AltModifier);
            ft::check (front (w->keysTabDock), "Default : raccourci");
            shortcut (*w, n == 2 ? Qt::Key_Eacute : Qt::Key_QuoteDbl, Qt::MetaModifier | Qt::AltModifier);
            ft::check (viewOk (*w, v), v + " : raccourci en AZERTY (rangee du haut sans Maj)");
            shortcut (*w, Qt::Key_0 + n, Qt::ControlModifier | Qt::AltModifier);
            ft::check (front (n == 2 ? w->rollDock : w->trackerDock), "Cmd + Option : Go to Tab marche de nouveau");
            w->applyView (v);
            ft::wait (300);
            QSettings().setValue ("windowState", w->saveState (kLayout));
        }
        auto w = ft::makeWindow (false, 1470, 870);
        ft::wait (900);
        ft::check (viewOk (*w, v), v + " : pareil apres relance de l'appli");
        w->grab().save ("rc4b2_relance_" + v + ".png");
    }
}

// RC4b2b : un onglet glisse a la main vers l'autre barre (moveTab)
void dragTab()
{
    ft::section ("1b. Onglet glisse vers l'autre barre");
    auto w = ft::makeWindow (true, 1470, 870);
    ft::wait (600);
    QTabBar* from = nullptr;
    for (auto* b : w->findChildren<QTabBar*> (QString(), Qt::FindDirectChildrenOnly))
        for (int k = 0; k < b->count(); ++k)
            if (b->isVisible() && b->tabText (k) == "Songs")
                from = b;
    if (! ft::check (from != nullptr, "barre du haut"))
        return;
    w->moveTab (w->keysTabDock, w->songDock);
    ft::wait (200);
    ft::check (bottomTabs (*w) == "Keyboard Sound Repeat Notes Songs", bottomTabs (*w));
    w->applyView ("Default");
    ft::wait (300);
    ft::check (bottomTabs (*w) == "Keyboard Sound Repeat Notes", "Default : tout revient a sa place");
}

void effects()
{
    ft::section ("2. Effets de Multi Audio : nom et fichier");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    const int multi = S::multiFxChain (0), sound = S::soundFxChain (8, 1);
    ft::check (w->fxChainName (multi) == "Multi Audio 1" && w->fxChainName (S::multiFxChain (15)) == "Multi Audio 16", w->fxChainName (multi));
    ft::check (w->fxChainName (sound) == "A2-01" && w->fxChainName (8) == "A2" && w->fxChainName (S::kMasterFx) == "MASTER", "les autres noms ne changent pas");
    QSet<QString> files;
    for (int c = 0; c < S::kFxChains; ++c)
        files.insert (w->fxFileName (c));
    ft::check (files.size() == S::kFxChains, QString ("un nom de fichier par voie (%1 sur %2)").arg (files.size()).arg (S::kFxChains));
    for (int c : { multi, sound })
    {
        const QString p = tmp.path() + QString ("/%1.fzplugin").arg (c);
        QFile f (p);
        f.open (QIODevice::WriteOnly);
        f.write ("<FUZZYPLUGIN name=\"X\"/>");
        w->state.fxPath[(size_t) c][0] = p;
    }
    w->syncFx (true);
    ft::wait (100);
    fake.clear();
    const QString proj = tmp.path() + "/P.fuzzy";
    QTimer::singleShot (200, w.get(), [&]
    {
        emit w->engine->fxSaved (sound, 0, proj + "/plugins/FX-A2-01-1.fzplugin", true);
        emit w->engine->fxSaved (multi, 0, proj + "/plugins/FX-MULTI-01-1.fzplugin", true);
    });
    ft::check (w->saveFxStates (proj), "enregistrement complet");
    ft::check (w->state.fxPath[(size_t) multi][0].endsWith ("FX-MULTI-01-1.fzplugin") && w->state.fxPath[(size_t) sound][0].endsWith ("FX-A2-01-1.fzplugin"),
               "chacun son fichier");
}

void wheels()
{
    ft::section ("3. Molette et touchpad");
    auto w = ft::makeWindow();
    w->applyView ("Mix");
    ft::wait (400);
    for (auto* m : { static_cast<MixerView*> (w->mixer), static_cast<MixerView*> (w->soundMixer) })
    {
        const QPointF p = m->meterRect (0).center();
        auto& v = m->volumeOf (0);
        v = 100;
        for (int i = 0; i < 20; ++i)
        {
            wheel (m, p, { 8, 0 }, { 16, 0 }, Qt::NoModifier, Qt::ScrollUpdate);
            wheel (m, p, { 0, -3 }, { 0, -6 }, Qt::NoModifier, Qt::ScrollUpdate);
        }
        wheel (m, p, {}, { 0, -120 });
        ft::check (v == 100, QString ("sans Cmd : le volume ne bouge pas (%1)").arg (v.load()));
        wheel (m, p, {}, { 0, -120 }, Qt::ControlModifier);
        ft::check (v == 98, QString ("Cmd + 1 cran : 2 (%1)").arg (v.load()));
        wheel (m, p, {}, {}, Qt::ControlModifier, Qt::ScrollBegin);
        for (int i = 0; i < 15; ++i)
            wheel (m, p, { 0, -2 }, { 0, -4 }, Qt::ControlModifier, Qt::ScrollUpdate);
        ft::check (v == 91, QString ("Cmd + 30 pixels au touchpad : 7 (%1)").arg (v.load()));
        for (int i = 0; i < 10; ++i)
        {
            wheel (m, p, { 0, -20 }, { 0, -40 }, Qt::ControlModifier, Qt::ScrollMomentum);
            wheel (m, p, { 9, 0 }, { 18, 0 }, Qt::ControlModifier, Qt::ScrollUpdate);
        }
        ft::check (v == 91, QString ("elan et glissement horizontal : rien (%1)").arg (v.load()));
    }
    for (auto* box : { w->bpmBox, w->swingBox })
    {
        const int v = box->value();
        const QPointF p (10, box->height() / 2.0);
        wheel (box, p, {}, { 0, 120 });
        ft::check (box->value() == v, "tempo / Swing sans Cmd : rien");
        wheel (box, p, {}, { 0, 120 }, Qt::ControlModifier);
        ft::check (box->value() == v + 1, "Cmd + 1 cran : 1");
        box->setValue (v);
    }
}

void pcPads()
{
    ft::section ("4. PC KEYS : Notes / Pads");
    ft::FakeEngine fake;
    auto w = ft::makeWindow (true, 1470, 870);
    ft::giveInstruments (*w, 0);
    auto* box = w->keysTabDock->findChild<QComboBox*> ("pcMode");
    ft::check (box && box->isVisible() && box->currentIndex() == 0 && ! w->pcPads, "au depart : Notes");
    fake.clear();
    key (*w, Qt::Key_Q, true);
    key (*w, Qt::Key_Q, false);
    ft::check (fake.hits().size() == 1 && fake.hits()[0].arg (0) == w->state.sound, "Notes : Q joue le son choisi, comme avant");
    box->setCurrentIndex (1);
    emit box->activated (1);
    ft::check (w->pcPads && QSettings().value ("pcKeysPads").toBool(), "Pads : choisi et garde");
    ft::wait (100);
    w->grab().save ("rc4b2_pads.png");
    {   // avec LOOP / SP, M / S et l'Arp : rien ne se chevauche (image)
        std::array<char, 16> tags {}, loops {};
        tags[0] = tags[4] = 'M';
        tags[1] = tags[8] = 'S';
        loops[0] = loops[1] = 'L';
        loops[2] = loops[4] = 'P';
        w->pads->setTags (tags);
        w->pads->setLoops (loops);
        w->pads->grab().scaled (w->pads->size() * 3, Qt::KeepAspectRatio, Qt::SmoothTransformation).save ("rc4b2_pads_zoom.png");
        w->pads->setTags ({});
        w->pads->setLoops ({});
    }
    const auto all = [&] (const QList<int>& keys, const QString& what)
    {
        bool ok = true;
        const int oct = w->state.octave, vel = w->state.velocity;
        for (int p = 1; p <= 16; ++p)
        {
            fake.clear();
            key (*w, keys[p - 1], true);
            const auto h = fake.hits();
            ok = ok && h.size() == 1 && h[0].arg (0) == p && w->state.sound == p && w->padHeld[(size_t) p];
            key (*w, keys[p - 1], false);
            ok = ok && ! w->padHeld[(size_t) p];
        }
        ft::check (ok && w->state.octave == oct && w->state.velocity == vel, what);
    };
    using namespace Qt;
    all ({ Key_W, Key_X, Key_C, Key_V, Key_Q, Key_S, Key_D, Key_F, Key_A, Key_Z, Key_E, Key_R, Key_Ampersand, Key_Eacute, Key_QuoteDbl, Key_Apostrophe },
         "AZERTY : les 16 pads, octave et velocite inchangees");
    all ({ Key_W, Key_X, Key_C, Key_V, Key_Q, Key_S, Key_D, Key_F, Key_A, Key_Z, Key_E, Key_R, Key_1, Key_2, Key_3, Key_4 }, "AZERTY : chiffres avec Maj aussi");
    w->layoutBox->setCurrentText ("QWERTY");
    all ({ Key_Z, Key_X, Key_C, Key_V, Key_A, Key_S, Key_D, Key_F, Key_Q, Key_W, Key_E, Key_R, Key_1, Key_2, Key_3, Key_4 }, "QWERTY : les 16 pads");
    w->layoutBox->setCurrentText ("AZERTY");
    fake.clear();
    key (*w, Key_T, true);
    key (*w, Key_T, false);
    ft::check (fake.hits().empty(), "une autre lettre ne joue rien");
    key (*w, Key_W, true);
    key (*w, Key_X, true);
    ft::check (w->padHeld[1] && w->padHeld[2], "deux pads tenus ensemble");
    w->setPcPads (false);
    ft::check (! w->padHeld[1] && ! w->padHeld[2], "retour a Notes : les pads tenus sont relaches");
    w->setPcPads (true);
    ft::check (box->currentIndex() == 1, "la liste suit");
    // Maj relachee avant la touche : le pad ne reste pas tenu
    key (*w, Key_1, true, ShiftModifier);
    key (*w, Key_Ampersand, false);
    ft::check (! w->padHeld[13], "Maj relachee avant le chiffre : pad relache");
    // Tracker en edition : les pads jouent, rien n'est ecrit
    w->showLeftTab (5);
    ft::wait (200);
    const auto before = w->sequencer.pattern (0).rows;
    fake.clear();
    key (*w, Key_Q, true);
    key (*w, Key_Q, false);
    key (*w, Key_T, true);
    key (*w, Key_T, false);
    bool same = true;
    for (size_t r = 0; r < before.size(); ++r)
        for (size_t t = 0; t < before[r].size(); ++t)
            same = same && before[r][t].empty() == w->sequencer.pattern (0).rows[r][t].empty();
    ft::check (fake.hits (5).size() == 1 && same, "Tracker devant : Q joue le pad 5, rien n'est ecrit");
    w->showLeftTab (2);                              // (Tracker devant : ses touches ecrivent toujours)
    ft::wait (200);
    w->keysButton->setChecked (false);
    fake.clear();
    key (*w, Key_Q, true);
    key (*w, Key_Q, false);
    ft::check (fake.hits().empty(), "PC KEYS arrete : rien");
}

void unsaved()
{
    ft::section ("6. Enregistrer : la liste des plugins en cause");
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    QStringList boxes, rows;
    QTimer t;
    QObject::connect (&t, &QTimer::timeout, [&]
    {
        auto* top = QApplication::activeModalWidget();
        if (auto* b = qobject_cast<QMessageBox*> (top)) { boxes << b->text(); b->accept(); }
        else if (top && top->objectName() == "unsavedPlugins")
        {
            auto* tree = top->findChild<QTreeWidget*>();
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                rows << tree->topLevelItem (i)->text (0) + " | " + tree->topLevelItem (i)->text (1) + " | " + tree->topLevelItem (i)->text (2);
            top->grab().save ("rc4b2_unsaved.png");
            static_cast<QDialog*> (top)->accept();
        }
    });
    t.start (50);
    const auto make = [&] (const QString& name, const QString& format)
    {
        const QString p = tmp.path() + "/" + name + ".fzplugin";
        QFile f (p);
        f.open (QIODevice::WriteOnly);
        f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"%2\" file=\"x\"/></FUZZYPLUGIN>").arg (name, format).toUtf8());
        return p;
    };
    w->addMultiTrack (false);
    w->state.multi[0].name = "Voices";
    const int multi = S::multiFxChain (0);
    w->state.samples[S::index (0, 5)] = make ("Dexed", "VST3");
    w->state.samples[S::index (1, 2)] = make ("Vital", "AudioUnit");
    w->state.fxPath[(size_t) multi][0] = make ("Valhalla", "VST3");
    w->syncSamples();
    ft::wait (100);
    emit w->engine->fxLoaded (multi, 0, {}, "Unable to load VST-3 plug-in file");
    emit w->engine->pluginLoaded (0, 5, {}, "Unable to load VST-3 plug-in file");
    ft::check (boxes.size() == 2 && boxes[0].startsWith ("Valhalla (Multi Audio 1") && boxes[1].startsWith ("Dexed (A 05"), "a l'ouverture : " + boxes.value (0).simplified());
    const QString proj = tmp.path() + "/P.fuzzy";
    QTimer::singleShot (100, w.get(), [&] { emit w->engine->fxSaved (multi, 0, proj + "/plugins/FX-MULTI-01-1.fzplugin", false); });
    QTimer::singleShot (400, w.get(), [&]
    {
        emit w->engine->pluginSaved (0, 5, proj + "/plugins/A-05.fzplugin", false);
        emit w->engine->pluginSaved (1, 2, proj + "/plugins/B-02.fzplugin", true);
    });
    boxes.clear();
    ft::check (! w->savePluginStates (proj) && boxes.isEmpty() && rows.size() == 2, QString ("une seule fenetre, 2 plugins (%1)").arg (rows.size()));
    ft::check (rows.value (0) == "Valhalla (VST3) | Multi Audio 1 (Voices), effect 1 | Not opened: Unable to load VST-3 plug-in file", rows.value (0));
    ft::check (rows.value (1).startsWith ("Dexed (VST3) | Group A, pad 05 | Not opened"), rows.value (1));
    rows.clear();
    emit w->engine->fxLoaded (multi, 0, "Valhalla", {});     // RC4b3 : seuls les plugins ouverts sont demandes au moteur
    emit w->engine->pluginLoaded (0, 5, "Dexed", {});
    QTimer::singleShot (100, w.get(), [&] { emit w->engine->fxSaved (multi, 0, proj + "/plugins/FX-MULTI-01-1.fzplugin", true); });
    QTimer::singleShot (400, w.get(), [&]
    {
        emit w->engine->pluginSaved (0, 5, proj + "/plugins/A-05.fzplugin", true);
        emit w->engine->pluginSaved (1, 2, proj + "/plugins/B-02.fzplugin", true);
    });
    ft::check (w->savePluginStates (proj) && rows.isEmpty(), "tout va bien : aucune fenetre");
}

void help()
{
    ft::section ("5. Help > How To");
    auto w = ft::makeWindow();
    QAction* how = nullptr;
    for (QAction* a : w->findChildren<QAction*>())
        if (a->text() == "How To...")
            how = a;
    if (! ft::check (how != nullptr, "dans le menu Help"))
        return;
    how->trigger();
    ft::wait (200);
    auto* d = w->findChild<QDialog*> ("howTo");
    auto* t = d ? d->findChild<QTextBrowser*>() : nullptr;
    if (! ft::check (t != nullptr, "la fenetre s'ouvre"))
        return;
    const QString s = t->toPlainText();
    ft::check (s.contains ("Try Again") && ! s.contains ("plugins.xml") && s.contains ("First pad") && s.contains ("W X C V") && ! s.contains ("%1") && ! s.contains ("%2"), "les reponses y sont");
    d->resize (680, 1150);
    ft::wait (100);
    d->grab().save ("rc4b2_howto.png");
    d->close();
}
}

FT_TEST_MAIN ("rc4b2_test", { std::printf ("Qt %s\n", qVersion()); views(); dragTab(); effects(); wheels(); pcPads(); help(); unsaved(); })
