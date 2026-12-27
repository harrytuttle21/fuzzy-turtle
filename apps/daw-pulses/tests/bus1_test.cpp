// BUS1 (26/12) : les 4 bus d'effets du Mixer : voies entre H et MASTER, cases d'envoi des groupes, M / S, nom, sortie, effets ;
// ce qui part au moteur ; projet (et un ancien projet) ; Cmd+Z ; groupe copie, echange, vide ; bouton « Buses ».
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "mixer_view.h"
#undef private
#undef protected
#include "harness.h"

namespace
{
void send (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButton b = Qt::LeftButton)
{
    const bool move = type == QEvent::MouseMove;
    QMouseEvent e (type, p, v->mapToGlobal (p), move ? Qt::NoButton : b, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons (b), Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b)
{
    send (v, QEvent::MouseButtonPress, a);
    if (a != b)
    {
        send (v, QEvent::MouseMove, (a + b) / 2);
        send (v, QEvent::MouseMove, b);
    }
    send (v, QEvent::MouseButtonRelease, b);
    ft::wait (10);
}
void twice (QWidget* v, QPointF p)                          // comme le Mac : appui, lache, double-clic, lache
{
    send (v, QEvent::MouseButtonPress, p);
    send (v, QEvent::MouseButtonRelease, p);
    send (v, QEvent::MouseButtonDblClick, p);
    send (v, QEvent::MouseButtonRelease, p);
    ft::wait (10);
}
bool near (double a, double b) { return std::abs (a - b) < 0.011; }
}

FT_TEST_MAIN ("bus1_test", {
    QSettings().remove ("mixer/buses");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    MixerView* m = w->mixer;
    using S = session::State;
    for (QWidget* p = m; p != nullptr; p = p->parentWidget())
        if (auto* d = qobject_cast<QDockWidget*> (p)) { d->show(); d->raise(); }
    ft::wait (150);
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto sends = [&] { ft::wait (50); QStringList s; for (const auto& x : fake.only ("/fuzzy/proto/bus/send")) s << QString ("%1 %2 %3 %4").arg (x.args.value (0).toInt()).arg (x.args.value (1).toInt()).arg (x.args.value (2).toInt()).arg (x.args.value (3).toDouble(), 0, 'f', 2); return s; };
    const auto mixes = [&] { ft::wait (50); QStringList s; for (const auto& x : fake.only ("/fuzzy/proto/bus/mix")) s << QString ("%1 %2 %3 %4 %5").arg (x.args.value (0).toInt()).arg (x.args.value (1).toInt()).arg (x.args.value (2).toInt()).arg (x.args.value (3).toDouble(), 0, 'f', 2).arg (x.args.value (4).toDouble(), 0, 'f', 2); return s; };
    const auto steps = [&] { return (int) w->undoStack.size(); };

    const auto button = [&] (const char* name) { QPushButton* found = nullptr; for (QWidget* p = m->parentWidget(); p && ! found; p = p->parentWidget()) found = p->findChild<QPushButton*> (name); return found; };

    ft::section ("1. Au depart");
    w->syncSamples (true);
    ft::check (m->showBuses && m->total() == 14 && w->soundMixer->busesRect().isEmpty() && w->soundMixer->total() == 16, "voies des bus dans la vue des groupes seulement");
    ft::check (m->stripLeft (7) < m->stripLeft (9) && m->stripLeft (12) < m->stripLeft (8), "ordre : H, Bus 1 a Bus 4, MASTER");
    ft::check (m->busOf (9) == 0 && m->busOf (12) == 3 && m->busOf (8) == -1 && m->busOf (0) == -1 && m->chainOf (10) == S::busFxChain (1) && m->chainOf (8) == S::kMasterFx, "voies et effets");
    ft::check (st.busTitle (0) == "Bus 1" && st.busTitle (3) == "Bus 4", "noms : Bus 1 a Bus 4");
    {
        bool ok = true;
        QString why;
        for (int s = 0; s < 13; ++s)
        {
            QVector<QRectF> all;
            for (int b = 0; b < 4; ++b) if (! m->sendRect (s, b).isEmpty()) all << m->sendRect (s, b);
            if (! m->outRect (s).isEmpty()) all << m->outRect (s);
            if (s != 8) all << m->panRect (s) << m->buttonRect (s, false) << m->buttonRect (s, true);
            else all << m->busesRect();
            for (int k = 0; k < 4; ++k) if (! m->fxRect (s, k).isEmpty()) all << m->fxRect (s, k);
            for (int i = 0; i < all.size(); ++i)
            {
                if (all[i].left() < -0.5 || all[i].right() > m->width() + 0.5 || all[i].bottom() > m->height()) { ok = false; why = QString ("voie %1 : sort de la vue").arg (s); }
                for (int j = i + 1; j < all.size(); ++j)
                    if (all[i].adjusted (0.5, 0.5, -0.5, -0.5).intersects (all[j].adjusted (0.5, 0.5, -0.5, -0.5))) { ok = false; why = QString ("voie %1 : %2 et %3").arg (s).arg (i).arg (j); }
            }
        }
        ft::check (ok, "rien ne se chevauche " + why);
        ok = true;
        for (int s = 0; s < 13; ++s)
            ok &= m->stripAt (m->meterRect (s).center().x()) == s;
        ft::check (ok, "un clic trouve la bonne voie");
    }

    ft::check (m->sendRect (0, 0).height() == 32, "BUS1a : cases d'envoi deux fois plus hautes (32 points)");

    {
        bool ok = true;
        for (int b = 1; b < 4; ++b)
            ok &= session::busColor (b).lightness() + 15 < session::busColor (b - 1).lightness();
        ft::check (ok, "bus : un degrade de bleu, du clair au soutenu");
    }

    ft::section ("2. Les envois");
    fake.clear();
    int before = steps();
    QPointF c = m->sendRect (0, 0).center();
    send (m, QEvent::MouseButtonPress, c);
    send (m, QEvent::MouseMove, c - QPointF (0, 50));
    shot ("bus1-geste.png", m);
    ft::check (st.groupSend[0][0] == 50 && steps() == before, "50 points vers le haut : 50, entendu pendant le geste");
    send (m, QEvent::MouseMove, c - QPointF (0, 300));
    send (m, QEvent::MouseMove, c - QPointF (0, 80));
    send (m, QEvent::MouseButtonRelease, c - QPointF (0, 80));
    ft::check (st.groupSend[0][0] == 80 && steps() == before + 1, "80 : une seule etape de Cmd+Z");
    const QStringList out = sends();
    ft::check (out.contains ("1 0 0 0.50") && out.last() == "1 0 0 0.80" && mixes().isEmpty(), "moteur : " + out.join (" ; "));
    fake.clear();
    w->undo (false);
    ft::check (st.groupSend[0][0] == 0 && sends() == QStringList ("1 0 0 0.00"), "Cmd+Z : plus d'envoi, et le moteur le sait");
    w->undo (true);
    ft::check (st.groupSend[0][0] == 80, "Cmd+Shift+Z : 80");
    before = steps();
    drag (m, c, c);
    ft::check (steps() == before && st.groupSend[0][0] == 80, "simple clic : rien ne change");
    w->mixLast.clear();
    twice (m, c);
    ft::check (st.groupSend[0][0] == 0 && steps() == before + 1, "double-clic : zero");
    w->undo (false);
    ft::check (st.groupSend[0][0] == 80, "Cmd+Z : 80 revient");
    drag (m, m->sendRect (0, 2).center(), m->sendRect (0, 2).center() - QPointF (0, 100));
    drag (m, m->sendRect (1, 0).center(), m->sendRect (1, 0).center() - QPointF (0, 30));
    ft::check (st.groupSend[0] == (std::array<int, 4> { 80, 0, 100, 0 }) && st.groupSend[1][0] == 30, "quatre envois par groupe, chacun le sien (1a)");
    for (int i = 0; i < 3; ++i)
    {
        QWheelEvent e (c, m->mapToGlobal (c), {}, { 0, 120 }, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent (m, &e);
    }
    ft::check (st.groupSend[0][0] > 80, QString ("Cmd + molette : %1").arg (st.groupSend[0][0]));
    st.groupSend[0][0] = 80;
    w->syncBuses();

    ft::section ("3. Volume, pan, M, S d'un bus");
    fake.clear();
    before = steps();
    const QRectF r = m->meterRect (9);
    drag (m, { r.center().x(), r.top() + 4 }, { r.center().x(), r.center().y() });
    const int vol = st.busVolume[0];
    ft::check (vol > 40 && vol < 90 && steps() == before + 1, QString ("volume tire : %1, une etape").arg (vol));
    ft::check (! mixes().isEmpty() && near (mixes().last().section (' ', 3, 3).toDouble(), vol / 100.0), "moteur : " + mixes().last());
    w->undo (false);
    ft::check (st.busVolume[0] == 100 && mixes().last() == "0 0 0 1.00 0.50", "Cmd+Z : 100 et au centre : " + mixes().last());
    drag (m, m->panRect (9).center(), { m->panRect (9).left() + 1, m->panRect (9).center().y() });
    ft::check (st.busPan[0] < 20, QString ("pan a gauche : %1").arg (st.busPan[0].load()));
    w->undo (false);
    ft::check (st.busPan[0] == 64, "Cmd+Z : au centre");
    before = steps();
    drag (m, m->buttonRect (9, false).center(), m->buttonRect (9, false).center());
    ft::check (st.busMute[0] && ! st.busAudible (0) && mixes().last().startsWith ("0 1 0") && steps() == before, "M : coupe, sans etape");
    button ("unmute")->click();
    ft::check (! st.busMute[0], "A/M le remet");
    drag (m, m->buttonRect (10, true).center(), m->buttonRect (10, true).center());
    ft::check (st.busSolo[1] && ! st.busAudible (0) && st.busAudible (1) && w->soloLamp->isEnabled() && w->soloLamp->text().contains ("Bus"), "S : " + w->soloLamp->text());
    shot ("bus1-solo.png", m);
    w->soloLamp->click();
    ft::check (! st.anyBusSolo() && ! w->soloLamp->isEnabled(), "le temoin SOLO l'eteint");
    st.busSolo[2] = true;
    w->refreshMuteSolo();
    button ("unsolo")->click();
    ft::check (! st.anyBusSolo(), "A/S aussi");

    ft::section ("4. Nom, sortie, effets, vumetre");
    const auto rename = [&] (const QString& name)
    {
        QTimer::singleShot (100, w.get(), [name] { if (auto* d = qobject_cast<QInputDialog*> (QApplication::activeModalWidget())) { d->setTextValue (name); d->accept(); } });
        twice (m, { m->meterRect (9).center().x(), 9 });
    };
    rename ("  Reverb longue et belle ");
    ft::check (st.busTitle (0) == "1 Reverb longu", "12 lettres, le numero reste devant (2a) : " + st.busTitle (0));
    w->undo (false);
    ft::check (st.busTitle (0) == "Bus 1", "Cmd+Z : le nom");
    rename ("Reverb");
    ft::check (w->fxChainName (S::busFxChain (0)) == "1 Reverb" && w->fxFileName (S::busFxChain (0)) == "BUS-1", "nom des effets, fichier : " + w->fxFileName (S::busFxChain (0)));
    ft::check (w->fxFileName (S::multiFxChain (15)) == "MULTI-16", "les pistes audio gardent leurs fichiers");
    fake.clear();
    w->setOutput (4, 1, 1);
    ft::wait (50);
    ft::check (fake.only ("/fuzzy/proto/out").size() == 1 && fake.only ("/fuzzy/proto/out")[0].args.value (0).toInt() == 4 && st.busOut[1] == 1 && w->statusBar()->currentMessage().contains ("Bus 2"), "sortie du bus 2 : " + w->statusBar()->currentMessage());
    st.fxPath[(size_t) S::busFxChain (0)][0] = "/Library/Audio/Plug-Ins/VST3/Room.vst3";
    m->update();
    m->setBusLevels ({ 0.5f, 0.25f, 0.0f, 0.0f });
    ft::check (m->shown[17] > 0.2f && m->shown[18] > 0.1f && m->shown[19] == 0 && m->shown[16] == 0, "vumetres des bus");
    m->setBusLevels ({ 0.5f, 0.4f, 0.45f, 0.35f });
    shot ("bus1-mixer.png", m);
    shot ("bus1-fenetre.png", w.get());

    ft::section ("5. Le projet");
    QSettings().setValue ("project/muteSolo", "save");      // Settings : M et S gardes dans le projet
    st.busVolume[0] = 90;
    st.busPan[3] = 20;
    st.busMute[3] = true;
    Project p;
    QTemporaryDir dir;
    p.name = "BUS";
    p.fromApp (w->sequencer, st, 120);
    QString error;
    ft::check (p.save (dir.path(), error), "enregistre");
    w->project.fromApp (w->sequencer, st, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    const auto empty = [&] { bool ok = true; for (int b = 0; b < 4; ++b) ok &= st.busTitle (b) == QString ("Bus %1").arg (b + 1) && st.busVolume[(size_t) b] == 100 && st.busPan[(size_t) b] == 64 && ! st.busMute[(size_t) b] && st.busOut[(size_t) b] == 0 && ! st.hasFx (S::busFxChain (b)); for (const auto& g : st.groupSend) for (int v : g) ok &= v == 0; return ok; };
    ft::check (empty(), "nouveau projet : tout au depart");
    Project old;                                            // un projet sans bus : rien de nouveau dans le fichier
    old.name = "OLD";
    old.fromApp (w->sequencer, st, 120);
    ft::check (old.save (dir.path(), error), "autre projet");
    {
        QFile f (old.file);
        const bool opened = f.open (QIODevice::ReadOnly);
        const QByteArray text = f.readAll();
        ft::check (opened && ! text.contains ("\"buses\"") && ! text.contains ("\"sends\""), "sans bus : le fichier reste comme avant");
    }
    ft::wait (60);
    fake.clear();
    ft::check (w->openProjectFile (p.file, true), "rouvert");
    ft::check (st.busTitle (0) == "1 Reverb" && st.busVolume[0] == 90 && st.busPan[3] == 20 && st.busOut[1] == 1 && st.busMute[3] && ! st.busMute[0] && st.groupSend[0] == (std::array<int, 4> { 80, 0, 100, 0 }) && st.groupSend[1][0] == 30, "bus et envois retrouves");
    ft::check (st.fxPath[(size_t) S::busFxChain (0)][0].endsWith ("Room.vst3"), "ses effets aussi");
    ft::check (sends().contains ("1 0 0 0.80") && sends().contains ("1 1 0 0.30") && mixes().contains ("0 0 0 0.90 0.50"), "envoyes au moteur : " + sends().join (" ; "));
    w->project.markSaved();
    ft::check (w->openProjectFile (old.file, true) && empty(), "projet sans bus ouvert ensuite : rien ne reste de l'autre");
    ft::check (sends().contains ("1 0 0 0.00"), "et le moteur coupe l'envoi");
    w->project.markSaved();
    w->openProjectFile (p.file, true);

    ft::section ("6. Moteur relance, groupes copies ou echanges");
    ft::wait (60);
    fake.clear();
    w->syncBuses();
    ft::check (sends().isEmpty() && mixes().isEmpty(), "rien n'est envoye deux fois");
    emit w->engine->stopped ("test");
    w->syncBuses();
    ft::check (sends().size() == 3 && mixes().size() == 2, QString ("moteur relance : 3 envois, 2 bus (%1, %2)").arg (sends().size()).arg (mixes().size()));
    w->transferGroup (0, 2, MainWindow::Transfer::Copy);
    ft::check (st.groupSend[2] == st.groupSend[0], "groupe copie : ses envois le suivent");
    w->undo (false);
    ft::check (st.groupSend[2][0] == 0 && st.groupSend[0][0] == 80, "Cmd+Z");
    w->transferGroup (0, 1, MainWindow::Transfer::Swap);
    ft::check (st.groupSend[0][0] == 30 && st.groupSend[1][0] == 80, "groupes echanges : les envois aussi");
    w->undo (false);
    ft::check (st.groupSend[0][0] == 80 && st.groupSend[1][0] == 30, "Cmd+Z");
    ft::wait (60);
    ft::check (w->sentSends[0][0] == 80 && w->sentSends[1][0] == 30, "le moteur a les memes");

    QSettings().remove ("project/muteSolo");

    ft::section ("7. Bouton Buses");
    const int h = m->minimumSizeHint().height();
    const QPointF b = m->busesRect().center();
    drag (m, b, b);
    ft::check (! m->showBuses && m->total() == 10 && ! QSettings().value ("mixer/buses", true).toBool() && m->minimumSizeHint().height() == h - 26, "caches : les groupes, AUDIO et MASTER");
    ft::check (near (m->stripLeft (1) - m->stripLeft (0), m->width() / 10.6) && m->sendRect (0, 0).isEmpty(), "voies plus larges (AV1 : une de plus)");
    ft::check (st.groupSend[0][0] == 80 && st.busVolume[0] == 90, "ils jouent toujours");
    shot ("bus1-caches.png", m);
    drag (m, m->busesRect().center(), m->busesRect().center());
    ft::check (m->showBuses, "reaffiches");
    MixerView small (st);                                   // petite fenetre
    small.setShowBuses (true);
    small.fxName = m->fxName;
    small.outText = m->outText;
    small.resize (small.minimumSizeHint());
    small.show();
    ft::wait (30);
    ft::check (small.sendRect (0, 3).right() < small.stripLeft (1) + small.stripW() / 2 && small.fxRect (0, 0).bottom() < small.height(), QString ("le plus petit Mixer tient encore (%1 x %2)").arg (small.width()).arg (small.height()));
    shot ("bus1-petit.png", &small);
})
