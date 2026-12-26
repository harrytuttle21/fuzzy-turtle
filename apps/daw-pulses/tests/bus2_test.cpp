// BUS2 (26/12) : envois des sons (Mix Sounds) et des pistes audio (bouton aux 4 barres et petite fenetre, dans Songs et Multi Audio) ;
// ce qui part au moteur ; Cmd+Z ; projet, ancien projet ; son copie, piste deplacee ou retiree ; un fichier par bus a l'export.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "mixer_view.h"
#include "multi_view.h"
#include "send_panel.h"
#include "song_view.h"
#undef private
#undef protected
#include "harness.h"
#include "transport.h"
#include "version.h"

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
void show (QWidget* v)
{
    for (QWidget* p = v; p != nullptr; p = p->parentWidget())
        if (auto* d = qobject_cast<QDockWidget*> (p)) { d->show(); d->raise(); }
    ft::wait (60);
}
}

FT_TEST_MAIN ("bus2_test", {
    QSettings().remove ("mixer/buses");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    MixerView* s = w->soundMixer;
    MultiView* m = w->multiView;
    SongView* v = w->songView;
    using Sends = session::BusSends;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto sent = [&] { ft::wait (50); QStringList l; for (const auto& x : fake.only ("/fuzzy/proto/bus/send")) l << QString ("%1 %2 %3 %4").arg (x.args.value (0).toInt()).arg (x.args.value (1).toInt()).arg (x.args.value (2).toInt()).arg (x.args.value (3).toDouble(), 0, 'f', 2); fake.clear(); return l; };
    const auto steps = [&] { return (int) w->undoStack.size(); };
    for (const char* name : { "Vocals", "Guitar" })
    {
        w->addMultiTrack();
        st.multi.back().name = name;
    }
    st.busName[0] = "Reverb";
    {
        seq::Pattern pat;                                   // de quoi jouer
        pat.length = 16;
        pat.rows[0][0].note = 60;
        w->sequencer.setPatternAt (0, 0, pat);
    }
    w->syncSamples (true);
    sent();

    ft::section ("1. Mix Sounds");
    show (s);
    ft::check (s->showBuses && ! s->sendRect (0, 0).isEmpty() && ! s->sendRect (15, 3).isEmpty() && s->minimumSizeHint().height() == 218 + 34, "quatre cases sous chaque son");
    {
        bool ok = true;
        for (int k = 0; k < 16; ++k)
            for (int b = 0; b < 4; ++b)
            {
                const QRectF c = s->sendRect (k, b).adjusted (0.5, 0.5, -0.5, -0.5);
                ok &= ! c.intersects (s->panRect (k)) && ! c.intersects (s->outRect (k)) && ! c.intersects (s->fxLineRect (k)) && ! c.intersects (s->buttonRect (k, 0)) && c.right() <= s->width() && c.bottom() < s->height();
            }
        ft::check (ok, "a leur place : ni sur le pan, ni sur OUT, ni sur les effets");
    }
    int before = steps();
    QPointF c = s->sendRect (1, 0).center();
    drag (s, c, c - QPointF (0, 70));
    ft::check (st.soundSend[1] == (Sends { 70, 0, 0, 0 }) && st.groupSend[0] == Sends {} && steps() == before + 1, "A-02 : 70 vers le bus 1, son groupe ne change pas, une etape");
    const QStringList out = sent();
    ft::check (! out.isEmpty() && out.last() == "0 1 0 0.70", "moteur : " + out.join (" ; "));
    ft::check (w->undoStack.back().label.contains ("A-02"), "Cmd+Z le nomme : " + w->undoStack.back().label);
    w->undo (false);
    ft::check (st.soundSend[1] == Sends {} && sent() == QStringList ("0 1 0 0.00"), "Cmd+Z");
    w->undo (true);
    ft::check (st.soundSend[1][0] == 70, "Cmd+Shift+Z");
    c = s->sendRect (4, 2).center();
    drag (s, c, c - QPointF (0, 100));
    shot ("bus2-sons.png", s);
    w->selectGroup (1);
    ft::wait (40);
    c = s->sendRect (4, 2).center();
    drag (s, c, c - QPointF (0, 20));
    ft::check (st.soundSend[4][2] == 100 && st.soundSend[16 + 4][2] == 20, "autre groupe : ses propres sons");
    w->selectGroup (0);
    sent();

    ft::section ("2. Son copie, deplace, vide ; groupe copie");
    w->putSound (0, 9, w->takeSound (0, 2));
    ft::check (st.soundSend[8][0] == 70, "son copie : ses envois le suivent");
    w->emptySound (0, 9);
    ft::check (st.soundSend[8] == Sends {}, "pad vide : plus d'envoi");
    w->transferGroup (0, 3, MainWindow::Transfer::Copy);
    ft::wait (60);
    ft::check (st.soundSend[3 * 16 + 1][0] == 70 && w->sentSoundSends[3 * 16 + 1][0] == 70, "groupe copie : les envois de ses sons aussi, et le moteur le sait");
    w->undo (false);
    ft::wait (60);
    ft::check (st.soundSend[3 * 16 + 1] == Sends {} && st.soundSend[1][0] == 70 && w->sentSoundSends[3 * 16 + 1] == Sends {}, "Cmd+Z");
    sent();

    ft::section ("3. Pistes audio : le bouton et la petite fenetre");
    v->setAudioOpen (true);
    show (v);
    const QRectF songButton = v->audioHeader (0).sends(), multiButton = m->header (0).sends();
    ft::check (! songButton.isEmpty() && ! multiButton.isEmpty(), "un bouton a cote du nom, dans les deux vues");
    for (const auto& h : { v->audioHeader (0), m->header (0) })
    {
        bool ok = ! h.sends().intersects (h.pan()) && ! h.sends().intersects (h.fader()) && ! h.sends().intersects (h.meter());
        for (int k = 0; k < 4; ++k) ok &= ! h.sends().intersects (h.button (k));
        ft::check (ok && h.partAt (h.sends().center()) == audio::TrackHeader::Sends, "il ne touche rien d'autre");
    }
    send (v, QEvent::MouseButtonPress, songButton.center());
    send (v, QEvent::MouseButtonRelease, songButton.center());
    ft::wait (60);
    SendPanel* p = w->sendPanel;
    if (p == nullptr)
        return ft::finish ("bus2_test");
    ft::check (p != nullptr && p->isVisible() && p->title.contains ("Vocals") && p->rows[0].name == "1 Reverb" && p->rows[3].name == "Bus 4", "Songs : un clic ouvre les 4 envois de Vocals");
    before = steps();
    const auto at = [&] (int bus, int level) { const QRectF r = p->barOf (bus); return QPointF (r.left() + r.width() * level / 127.0, r.center().y()); };
    drag (p, at (0, 0), at (0, 80));
    ft::check (st.multi[0].sends == (Sends { 80, 0, 0, 0 }) && steps() == before + 1, "curseur tire a 80 : une etape");
    ft::check (sent().last() == "2 0 0 0.80", "le moteur le sait");
    drag (p, at (1, 30), at (1, 30));
    ft::check (st.multi[0].sends[1] == 30, "un clic dans la barre : 30");
    shot ("bus2-fenetre.png", p);
    send (p, QEvent::MouseButtonDblClick, at (1, 30));
    ft::check (st.multi[0].sends[1] == 0, "double-clic : zero");
    drag (p, at (1, 0), at (1, 40));
    before = steps();
    w->mixLast.clear();
    for (int i = 0; i < 3; ++i)
    {
        QWheelEvent e (at (0, 40), p->mapToGlobal (at (0, 40)), {}, { 0, 120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent (p, &e);
    }
    ft::check (st.multi[0].sends[0] == 86 && steps() == before + 1, "molette : +6, une seule etape");
    QKeyEvent space (QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QApplication::sendEvent (p, &space);
    const bool playing = w->transport->playing();
    QApplication::sendEvent (p, &space);
    ft::check (playing && ! w->transport->playing() && p->isVisible(), "Espace : Play / Pause, la fenetre reste ouverte");
    QKeyEvent esc (QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent (p, &esc);
    ft::wait (40);
    ft::check (w->sendPanel.isNull(), "Echap la ferme");
    w->undo (false);
    ft::check (st.multi[0].sends[0] == 80 && w->sentTrackSends[0][0] == 80, "Cmd+Z : 80");
    shot ("bus2-songs.png", w->songDock);
    show (m);
    send (m, QEvent::MouseButtonPress, m->header (1).sends().center());
    send (m, QEvent::MouseButtonRelease, m->header (1).sends().center());
    ft::wait (60);
    p = w->sendPanel;
    ft::check (p != nullptr && p->title.contains ("Guitar"), "Multi Audio : pareil, pour Guitar");
    drag (p, at (3, 0), at (3, 127));
    ft::check (st.multi[1].sends == (Sends { 0, 0, 0, 127 }), "127 : le maximum");
    p->close();
    ft::wait (30);
    shot ("bus2-multi.png", w->multiDock);
    ft::check (audio::sendsTip (st, 0).contains ("1 Reverb: 80"), "info-bulle : " + audio::sendsTip (st, 0));
    st.multi[0].height = 32;
    ft::check (! v->audioHeader (0).sends().isEmpty() && ! v->audioHeader (0).sends().intersects (v->audioHeader (0).pan()) && m->header (0).sends().isEmpty(), "piste tres basse : apres le pan dans Songs, cache dans Multi Audio (clic droit)");
    st.multi[0].height = 40;
    ft::check (! m->header (0).sends().isEmpty() && ! m->header (0).sends().intersects (m->header (0).button (0)), "Small (40) : le bouton est la");
    st.multi[0].height = 56;

    ft::section ("4. Piste deplacee, retiree ; bus caches");
    w->moveMultiTrack (0, 1);
    ft::wait (60);
    ft::check (st.multi[1].name == "Vocals" && st.multi[1].sends[0] == 80 && w->sentTrackSends[1] == st.multi[1].sends && w->sentTrackSends[0] == st.multi[0].sends, "piste deplacee : ses envois la suivent");
    w->removeMultiTrack (1);
    ft::wait (60);
    ft::check (w->sentTrackSends[1] == Sends {}, "piste retiree : plus d'envoi");
    w->undo (false);
    ft::wait (60);
    ft::check (st.multi.size() == 2 && st.multi[1].sends[0] == 80 && w->sentTrackSends[1][0] == 80, "Cmd+Z : elle revient avec");
    w->addMultiTrack();
    w->mixer->setShowBuses (false);
    ft::check (! s->showBuses && s->sendRect (0, 0).isEmpty() && s->minimumSizeHint().height() == 218 && m->header (2).sends().isEmpty() && ! m->header (1).sends().isEmpty(), "bouton Buses eteint : caches partout, sauf sur une piste qui envoie");
    w->mixer->setShowBuses (true);
    ft::check (s->showBuses && ! m->header (2).sends().isEmpty(), "rallume");
    w->soundBusesButton->click();                           // BUS2a : aussi depuis Mix Sounds et le menu View
    ft::check (! w->mixer->showBuses && ! s->showBuses && w->busesAction && ! w->busesAction->isChecked() && ! QSettings().value ("mixer/buses", true).toBool(), "Buses dans Mix Sounds : eteint partout, garde");
    w->busesAction->trigger();
    ft::check (w->mixer->showBuses && s->showBuses && w->soundBusesButton->isChecked(), "View > Effect Buses and Sends : rallume partout");

    ft::section ("5. Moteur relance, projet");
    sent();
    w->syncBuses();
    ft::check (sent().isEmpty(), "rien n'est envoye deux fois");
    emit w->engine->stopped ("test");
    w->syncBuses();
    const QStringList again = sent();
    ft::check (again.contains ("0 1 0 0.70") && again.contains ("0 4 2 1.00") && again.contains ("0 20 2 0.20") && again.contains ("2 1 0 0.80") && again.contains ("2 0 3 1.27"), QString ("moteur relance : tout repart (%1 messages)").arg (again.size()));
    Project file;
    QTemporaryDir dir;
    file.name = "BUS2";
    file.fromApp (w->sequencer, st, 120);
    QString error;
    ft::check (file.save (dir.path(), error), "enregistre");
    w->project.fromApp (w->sequencer, st, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    bool none = st.multi.isEmpty();
    for (const auto& x : st.soundSend) none &= ! session::anySend (x);
    ft::check (none, "nouveau projet : aucun envoi");
    Project old;
    old.name = "OLD";
    old.fromApp (w->sequencer, st, 120);
    ft::check (old.save (dir.path(), error), "autre projet");
    QFile f (old.file);
    const bool opened = f.open (QIODevice::ReadOnly);
    ft::check (opened && ! f.readAll().contains ("\"sends\""), "sans envoi : le fichier reste comme avant");
    ft::check (w->openProjectFile (file.file, true) && st.soundSend[1][0] == 70 && st.soundSend[20][2] == 20 && st.multi.value (1).sends[0] == 80 && st.multi.value (0).sends[3] == 127, "rouvert : tous les envois");
    w->project.markSaved();
    ft::check (w->openProjectFile (old.file, true), "projet sans envoi");
    none = true;
    for (const auto& x : st.soundSend) none &= ! session::anySend (x);
    ft::wait (60);
    ft::check (none && w->sentSoundSends[1] == Sends {} && w->sentTrackSends[1] == Sends {}, "rien ne reste de l'autre, moteur compris");
    w->project.markSaved();
    w->openProjectFile (file.file, true);

    {
        auto again = ft::makeWindow (false);                // le reglage garde, eteint, au demarrage suivant
        again->mixer->setShowBuses (false);
        auto third = ft::makeWindow (false);
        ft::check (! third->mixer->showBuses && ! third->soundMixer->showBuses && ! third->soundBusesButton->isChecked() && ! third->busesAction->isChecked(), "eteint au dernier arret : eteint au demarrage, et les boutons le disent");
        third->mixer->setShowBuses (true);
        ft::check (third->soundMixer->showBuses && ! third->soundMixer->sendRect (0, 0).isEmpty(), "un clic : tout revient");
        QString text;
        QTimer::singleShot (100, third.get(), [&text] { if (auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget())) { if (auto* l = d->findChild<QLabel*> ("aboutText")) text = l->text(); d->accept(); } });
        third->showAbout();
        ft::check (text.contains (appVersion()) && text.contains (appVersionName()) && text.contains (appVersionDate()) && appVersion() != "0.2.0", "About : " + appVersion() + " " + appVersionName());
    }

    ft::section ("6. Export : un fichier par bus");
    {
        seq::Pattern pat;
        pat.length = 16;
        seq::Scene sc;
        sc.used = true;
        w->sequencer.setPatternAt (0, 0, pat);
        sc.pattern[0] = 0;
        w->sequencer.setScene (0, sc);
        w->sequencer.setSong ({ { 0, 1, 1 } });
        const auto paths = [&] (bool buses)
        {
            fake.clear();
            w->startExport (false, false, false, 0, 24, buses);
            ft::wait (60);
            QStringList l;
            for (const auto& x : fake.only ("/fuzzy/proto/export/start")) for (int k = 1; k < x.args.size(); ++k) l << QFileInfo (x.args[k].toString()).fileName();
            w->cancelExport();
            w->finishExport (false, 0, 0, 0, {});
            ft::wait (30);
            return l;
        };
        QStringList l = paths (true);
        ft::check (l.size() == 37 && l[33] == "Bus 1 - Reverb.wav" && l[36] == "Bus 4.wav" && l[1].isEmpty() && l[17].isEmpty(), "case cochee : " + l.mid (33).join (", "));
        l = paths (false);
        ft::check (l.size() == 37 && l[0].endsWith ("Mix.wav") && l.mid (33).join ("").isEmpty(), "case decochee : le mix seul, comme avant");
        bool box = false;
        QTimer::singleShot (100, w.get(), [&box, &shot]
        {
            if (auto* d = qobject_cast<QDialog*> (QApplication::activeModalWidget()))
            {
                auto* b = d->findChild<QCheckBox*> ("exportBuses");
                box = b != nullptr && ! b->isChecked();
                shot ("bus2-export.png", d);
                d->reject();
            }
        });
        w->exportAudio();
        ft::check (box, "Export Audio : une case a part, eteinte au depart (choix 2a)");
    }
})
