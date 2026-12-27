// AV1 (27/12) : volume general des pistes audio : voie AUDIO du Mixer, barre de Multi Audio, ligne AUDIO de Songs. M, S, moteur, projet, Cmd+Z.
#include <functional>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "song_view.h"
#include "multi_view.h"
#include "mixer_view.h"
#include "audio_main.h"
#undef private
#undef protected
#include "harness.h"
#include "transport.h"

namespace
{
void send (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButtons held)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b)
{
    send (v, QEvent::MouseButtonPress, a, Qt::LeftButton);
    if (a != b)
    {
        send (v, QEvent::MouseMove, (a + b) / 2, Qt::LeftButton);
        send (v, QEvent::MouseMove, b, Qt::LeftButton);
    }
    send (v, QEvent::MouseButtonRelease, b, Qt::NoButton);
    ft::wait (10);
}
}

FT_TEST_MAIN ("av1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->songShowColumns (false);
    auto& st = w->state;
    SongView* v = w->songView;
    MixerView* m = w->mixer;
    auto* bar = w->audioMainBar;
    using MV = audio::MainVolume;
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    seq::Scene sc;
    sc.used = true;
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 8 } });
    for (const int vol : { 100, 60 })
    {
        session::MultiTrack t;
        t.name = QString ("T%1").arg (vol);
        t.volume = vol;
        st.multi.append (t);
    }
    v->setAudioOpen (true);
    w->showLeftTab (7);
    w->refreshMuteSolo();
    ft::wait (120);
    // Ce que le moteur a recu en dernier pour une piste : volume, muet, solo
    struct Track { double volume = -1; bool mute = false; bool solo = false; };
    const auto sent = [&] (int track) { ft::wait (80); Track r; for (const auto& x : fake.only ("/fuzzy/proto/clip/track")) if (x.arg (0) == track) r = { x.args[3].toDouble(), x.arg (1) != 0, x.arg (2) != 0 }; return r; };
    const auto near = [] (double a, double b) { return std::abs (a - b) < 0.0005; };

    ft::section ("1. La voie AUDIO du Mixer");
    w->showLeftTab (0);
    ft::wait (60);
    for (const bool buses : { true, false })
    {
        m->setShowBuses (buses);
        const int a = m->audioStrip();
        ft::check (m->stripLeft (7) < m->stripLeft (a) && m->stripLeft (a) < m->stripLeft (buses ? 9 : 8) && m->busOf (a) < 0 && m->stripAt (m->meterRect (a).center().x()) == a
                       && m->stripLeft (8) + m->stripW() <= m->width() + 1, buses ? "entre H et Bus 1, tout tient" : "bus caches : entre H et MASTER");
        ft::check (m->panRect (a).isEmpty() && m->fxRect (a, 0).isEmpty() && m->outRect (a).isEmpty() && m->sendRect (a, 0).isEmpty() && m->buttonRect (a, 2).isEmpty(), "ni pan, ni effets, ni sortie, ni envois");
        bool apart = true;
        for (int s = 0; s < m->total(); ++s)
            for (int o = 0; o < s; ++o)
                apart &= ! m->meterRect (s).intersects (m->meterRect (o)) && ! m->buttonRect (s, 0).intersects (m->buttonRect (o, 1));
        ft::check (apart, "rien ne se chevauche");
    }
    m->setShowBuses (true);
    const int a = m->audioStrip();
    const QRectF r = m->meterRect (a);
    const auto at = [&] (int volume) { return QPointF (r.center().x(), r.bottom() - r.height() * volume / 127.0); };
    ft::check (near (sent (0).volume, 1.0) && near (sent (1).volume, 0.6), "au depart : 100, rien ne change");
    const size_t undo = w->undoStack.size();
    drag (m, at (100), at (50));
    ft::check (st.audioVolume == 50 && near (sent (0).volume, 0.5) && near (sent (1).volume, 0.3), QString ("tire a 50 : toutes les pistes suivent, leurs volumes ne bougent pas (%1)").arg (st.audioVolume));
    ft::check (st.multi[0].volume == 100 && st.multi[1].volume == 60 && w->undoStack.size() == undo + 1, "une seule etape de Cmd+Z");
    st.masterVolume = 50;
    ft::check (near (sent (1).volume, 0.15), "avec le master : les deux comptent, sans arrondi");
    st.masterVolume = 100;
    w->undo (false);
    ft::check (st.audioVolume == 100 && near (sent (1).volume, 0.6), "Undo");
    w->undo (true);
    ft::check (st.audioVolume == 50 && near (sent (1).volume, 0.3), "Redo");
    send (m, QEvent::MouseButtonDblClick, at (90), Qt::LeftButton);
    send (m, QEvent::MouseButtonRelease, at (90), Qt::NoButton);
    ft::check (st.audioVolume == 100, "double-clic : 100");
    emit w->engine->multiMainMeter (0.5f);
    ft::check (m->shown[21] > 0.2f && m->shown[16] == 0 && m->shown[17] == 0, "vumetre : sa voie seulement");
    shot ("av1-mixer.png", m);

    ft::section ("2. M et S");
    const auto press = [&] (int which) { drag (m, m->buttonRect (a, which).center(), m->buttonRect (a, which).center()); };
    press (0);
    ft::check (st.audioMute && sent (0).mute && sent (1).mute && ! st.multi[0].mute && ! v->audioHeard (0) && w->mixUnmute->isEnabled() && w->multiUnmute->isEnabled(), "M : toutes les pistes se taisent, leurs M ne changent pas");
    ft::check (st.groupAudible (0), "les groupes jouent toujours");
    w->mixUnmute->click();
    ft::check (! st.audioMute && ! sent (0).mute, "A/M du Mixer le retire");
    press (1);
    ft::check (st.audioSolo && ! st.groupAudible (0) && ! st.groupAudible (9) && ! sent (0).mute, "S : les groupes se taisent, les pistes jouent");
    st.groupSolo[1] = true;
    ft::check (st.groupAudible (1) && ! st.groupAudible (0), "un groupe en solo aussi : on l'entend avec");
    st.groupSolo[1] = false;
    st.soloAll = true;
    st.soundSolo[0] = true;
    w->refreshMuteSolo();
    ft::check (! sent (0).mute && st.groupAudible (0) && ! st.groupAudible (1), "« Solo affects all » : pareil");
    st.soundSolo[0] = false;
    st.soloAll = false;
    w->refreshMuteSolo();
    ft::check (w->soloSignatureNow().contains ('1'), "le temoin SOLO le sait");
    w->clearAllSolos();
    ft::check (! st.audioSolo && st.groupAudible (0), "tous les solos retires : celui-la aussi");

    ft::section ("3. Barre de Multi Audio");
    w->multiDock->show(); w->multiDock->raise();
    ft::wait (60);
    w->mixLast.clear();                              // comme si une seconde avait passe (deux gestes tres proches : un seul Undo)
    const MV b = bar->layout();
    const auto x = [&] (const MV& vol, int value) { return QPointF (vol.fader().left() + vol.fader().width() * value / 127.0, vol.fader().center().y()); };
    drag (bar, x (b, 100), x (b, 30));
    ft::check (std::abs (st.audioVolume - 30) <= 1 && near (sent (0).volume, st.audioVolume / 100.0), QString ("tiree : %1").arg (st.audioVolume));
    w->undo (false);
    ft::check (st.audioVolume == 100, "un geste, un Undo");
    drag (bar, b.button (MV::Mute).center(), b.button (MV::Mute).center());
    ft::check (st.audioMute && sent (1).mute, "M");
    w->multiUnmute->click();
    ft::check (! st.audioMute, "A/M de Multi Audio");
    shot ("av1-multi.png", w->multiDock);

    ft::section ("4. Ligne AUDIO de Songs");
    w->showLeftTab (7);
    ft::wait (60);
    w->mixLast.clear();
    const MV s = v->audioMainVolume();
    ft::check (s.button (MV::Mute).left() > v->audioOptionRect (SongView::UnSolo).right() && s.fader().right() < v->width(), "a droite des options");
    drag (v, x (s, 100), x (s, 64));
    ft::check (std::abs (st.audioVolume - 64) <= 1 && near (sent (1).volume, 0.6 * st.audioVolume / 100.0), QString ("tiree : %1").arg (st.audioVolume));
    w->undo (false);
    ft::check (st.audioVolume == 100, "Undo");
    drag (v, s.button (MV::Solo).center(), s.button (MV::Solo).center());
    ft::check (st.audioSolo && ! st.groupAudible (3), "S");
    drag (v, s.button (MV::Solo).center(), s.button (MV::Solo).center());
    ft::check (! st.audioSolo && v->audioTip (s.fader().center()).contains ("100 (0.0 dB)"), "S encore ; info-bulle");
    shot ("av1-songs.png", v);

    ft::section ("5. Projet");
    QString error;
    w->project.name = "Plain";
    w->project.fromApp (w->sequencer, st, 120);
    ft::check (w->project.save (tmp.path(), error) && ! w->project.data.contains ("audio_volume"), "a 100 : rien d'ecrit");
    const QString plain = w->project.file;
    w->setAudioMain (42, true);
    w->project.name = "Quiet";
    w->project.fromApp (w->sequencer, st, 120);
    ft::check (w->project.save (tmp.path(), error), "enregistre");
    const QString quiet = w->project.file;
    w->openProjectFile (plain, true);
    ft::check (st.audioVolume == 100 && near (sent (0).volume, 1.0), "un projet sans la cle : 100, rien ne reste du precedent");
    w->openProjectFile (quiet, true);
    ft::check (st.audioVolume == 42 && near (sent (0).volume, 0.42), "42 revient, et le moteur l'a");
})
