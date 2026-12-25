// T2 (25/12) : tempo change avec de l'audio dans Multi Audio : le bloc reste a sa mesure (2b), le moteur se recale au debut de la
// mesure suivante (1a) sur le passage de cette mesure ; tempo de chaque bloc ; projet, annulation, horloge MIDI.
#include "harness.h"
#include "multi_view.h"
#include "transport.h"

namespace
{
session::Clip block (const QString& file, double start, double bpm, int slot)
{
    session::Clip c;
    c.file = file;
    c.start = start;
    c.length = 60;
    c.bpm = bpm;
    c.slot = slot;
    return c;
}
bool near (double a, double b, double by = 1e-6) { return std::abs (a - b) <= by; }
double f (const ft::OscMessage& m, int i) { return i < m.args.size() ? m.args[i].toDouble() : -99; }
}

FT_TEST_MAIN ("t2_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto& st = w->state;
    auto* t = w->transport;
    w->metroButton->setChecked (false);
    const auto clip = [&] (int k) -> session::Clip& { return st.multi[0].clips[k]; };
    const auto plays = [&] { return fake.only ("/fuzzy/proto/clip/play"); };

    ft::section ("1. A l'arret : un bloc reste a sa mesure");
    w->bpmBox->setValue (120);
    w->addMultiTrack (false);
    st.multi[0].clips << block ("/x/a.wav", 0, 120, 0) << block ("/x/b.wav", 16, 120, 1) << block ("/x/c.wav", 5.123, 120, 2);
    w->bpmBox->setValue (130);
    ft::check (near (clip (1).start, 16 * 120.0 / 130) && clip (0).start == 0, QString ("mesure 9 : %1 s a 130 (16 s a 120)").arg (clip (1).start, 0, 'f', 3));
    ft::check (near (clip (1).rate (130), 130.0 / 120), "il a ete joue a 120");
    for (int v : { 97, 143, 61, 211, 120 })
        w->bpmBox->setValue (v);
    ft::check (clip (1).start == 16.0 && clip (2).start == 5.123, "retour a 120 : exactement a la meme place");
    w->bpmBox->setValue (100);
    clip (1).start = 24;                              // deplace a 100 BPM
    w->bpmBox->setValue (120);
    ft::check (near (clip (1).start, 20), "bloc deplace entre deux : sa nouvelle mesure");
    clip (1).start = 16;

    ft::section ("2. Projet");
    w->bpmBox->setValue (121);
    w->project.fromApp (sq, st, 121);
    {
        const QJsonObject o = QJsonDocument::fromJson (w->project.text()).object();
        const QJsonObject c = o["multi"].toArray()[0].toObject()["clips"].toArray()[1].toObject();
        ft::check (c["bpm"].toDouble() == 120 && near (c["start"].toDouble(), 16 * 120.0 / 121), "tempo du bloc ecrit, debut au tempo du projet");
    }
    const QString file = tmp.path() + "/t2.fuzzy";
    const auto write = [&] (const QByteArray& text)
    {
        QFile out (file);
        return out.open (QIODevice::WriteOnly) && out.write (text) > 0;
    };
    ft::check (write (w->project.text()), "projet ecrit");
    w->bpmBox->setValue (90);
    w->openProjectFile (file);
    ft::check (w->bpmBox->value() == 121 && near (clip (1).start, 16 * 120.0 / 121) && clip (1).bpm == 120, "rouvert depuis 90 BPM : rien n'a bouge");
    ft::check (! w->project.modified (sq, st, 121), "pas « modifie »");
    w->bpmBox->setValue (140);
    w->bpmBox->setValue (121);
    ft::check (! w->project.modified (sq, st, 121), "tempo change puis remis : toujours pas « modifie »");
    w->bpmBox->setValue (120);
    ft::check (near (clip (1).start, 16), "a 120 : 16 s");
    w->project.fromApp (sq, st, 120);
    ft::check (! w->project.text().contains ("\"bpm\": 120.") && [&]
    {
        const QJsonObject o = QJsonDocument::fromJson (w->project.text()).object();
        return ! o["multi"].toArray()[0].toObject()["clips"].toArray()[1].toObject().contains ("bpm");
    }(), "meme tempo que le projet : pas de cle");
    {   // un projet d'avant : pas de tempo sur les blocs, projet a 130
        QJsonObject o = QJsonDocument::fromJson (w->project.text()).object();
        o["bpm"] = 130;
        ft::check (write (QJsonDocument (o).toJson()), "projet d'avant ecrit");
        w->openProjectFile (file);
        ft::check (near (clip (1).start, 16) && clip (1).bpm == 130 && clip (1).rate (130) == 1.0, "projet d'avant : meme place en secondes, tempo du projet");
    }

    ft::section ("3. Annulation");
    w->bpmBox->setValue (120);
    st.multi.clear();
    w->addMultiTrack (false);
    st.multi[0].clips << block ("/x/a.wav", 0, 120, 0) << block ("/x/b.wav", 16, 120, 1);
    w->clearHistory();
    w->rememberClip (0, 1, "Trim block");
    clip (1).start = 18;
    w->bpmBox->setValue (150);
    w->undo (false);
    ft::check (near (clip (1).start, 16 * 120.0 / 150), "Undo d'un rognage apres un changement de tempo : la bonne mesure");
    w->bpmBox->setValue (120);
    w->undo (true);
    ft::check (near (clip (1).start, 18), "Redo : pareil");
    w->undo (false);
    w->rememberMulti ("add track");
    st.multi[0].clips.remove (1);
    w->bpmBox->setValue (150);
    w->undo (false);
    ft::check (st.multi[0].clips.size() == 2 && near (clip (1).start, 16 * 120.0 / 150), "Undo de toutes les pistes : pareil");
    w->bpmBox->setValue (120);
    ft::check (clip (1).start == 16.0, "et retour exact a 120");
    w->setClipTempo (0, 1, 97.5);
    ft::check (clip (1).bpm == 97.5 && clip (1).start == 16.0, "Audio Tempo : le bloc ne bouge pas");
    w->undo (false);
    ft::check (clip (1).bpm == 120, "Undo : son tempo revient");
    w->copyClip (0, 1, false);
    clip (1).bpm = 120;
    w->bpmBox->setValue (125);
    w->pasteClip (0);
    ft::check (st.multi[0].clips.size() == 3 && clip (2).bpm == 120, "bloc colle : garde son tempo");
    st.multi[0].clips.remove (2);
    w->addClip (0, "/x/d.wav", 3.0);
    ft::check (clip (2).bpm == 125, "fichier depose : le tempo du projet");
    st.multi[0].clips.remove (2);

    ft::section ("4. En lecture : le moteur attend la mesure");
    seq::Scene sc;
    sc.used = true;
    sc.pattern.fill (seq::kFree);
    sq.setScene (0, sc);
    seq::SongEntry e;
    e.scene = 0;
    e.bars = 40;
    sq.setSong ({ e });
    w->bpmBox->setValue (240);                        // une mesure : 1 s
    clip (0).bpm = 240;
    w->setSongMode (true);
    sq.songSeekRow (0);
    fake.clear();
    t->play();
    ft::wait (300);
    ft::check (plays().size() == 1 && plays()[0].args.size() == 2, "Play : un depart, comme avant");
    fake.clear();
    w->bpmBox->setValue (200);                        // vers la ligne 5
    ft::wait (100);
    {
        fake.read();
        int hold = -1;
        int spot = -1;
        for (int i = 0; i < (int) fake.messages.size(); ++i)
        {
            if (hold < 0 && fake.messages[(size_t) i].address == "/fuzzy/proto/clip/hold") hold = i;
            if (spot < 0 && fake.messages[(size_t) i].address == "/fuzzy/proto/clip/spot") spot = i;
        }
        ft::check (hold >= 0 && (spot < 0 || spot > hold), QString ("« attendre » part avant les nouvelles places (%1, %2)").arg (hold).arg (spot));
    }
    ft::check (plays().empty(), "pas de recalage au milieu de la mesure");
    ft::wait (1300);
    auto p = plays();
    ft::check (p.size() == 1 && p[0].args.size() == 3, QString ("un seul recalage (%1)").arg (p.size()));
    if (! p.empty())
        ft::check (near (f (p[0], 0), 16 * 60.0 / 200 / 4, 0.002), QString ("a la mesure 2, au nouveau tempo : %1 s").arg (f (p[0], 0)));
    ft::check (near (t->multiSeconds(), t->position() * t->rowSeconds(), 0.02), "la tete du Multi est a la meme mesure que le morceau");
    ft::wait (1500);
    ft::check (plays().size() == 1, "puis plus rien");
    fake.clear();
    for (int v = 201; v < 215; ++v)                   // molette tournee longtemps
    {
        w->bpmBox->setValue (v);
        ft::wait (60);
    }
    ft::wait (2600);
    ft::check (plays().size() <= 2 && ! plays().empty(), QString ("tempo tourne longtemps : %1 recalage(s)").arg (plays().size()));
    ft::check (near (t->multiSeconds(), t->position() * t->rowSeconds(), 0.02), "toujours la meme mesure");
    if (! plays().empty())
    {
        const double rows = f (plays().back(), 0) / (60.0 / 214 / 4);
        ft::check (near (std::fmod (rows + 0.01, 16.0), 0.01, 0.01), QString ("sur un debut de mesure (ligne %1)").arg (rows));
    }

    ft::section ("5. Tempo d'un bloc corrige en lecture ; horloge MIDI");
    fake.clear();
    w->setClipTempo (0, 0, 200);
    ft::wait (1400);
    ft::check (fake.count ("/fuzzy/proto/clip/hold") == 1 && plays().size() == 1, "recale a la mesure suivante");
    QSettings().setValue ("midi/clock", 2);
    fake.clear();
    emit w->engine->midiClock (213.0);
    ft::wait (1500);
    ft::check (plays().size() == 1 && near (f (plays()[0], 2), 0.020, 1e-6), "horloge recue : 20 ms acceptees");
    QSettings().setValue ("midi/clock", 0);

    ft::section ("6. Pause, reprise, STOP");
    w->bpmBox->setValue (120);
    t->pause();
    fake.clear();
    const double rows = t->multiSeconds() / t->rowSeconds();
    w->bpmBox->setValue (180);
    ft::check (near (t->multiSeconds() / t->rowSeconds(), rows, 1e-6), "a l'arret : la tete reste a sa mesure");
    ft::check (fake.count ("/fuzzy/proto/clip/hold") == 0, "rien a attendre");
    t->stop();

    ft::section ("7. Multi seul, avec Loop : la boucle suit le tempo");
    w->setSongMode (false);
    e.bars = 2;
    sq.setSong ({ e, e, e });
    sq.setSongLoop (true);
    sq.setSongLoopRange (1, 1);
    w->bpmBox->setValue (240);
    t->setMultiSeconds (2.0);
    t->play();
    ft::wait (700);
    double lf = 0;
    double lt = 0;
    t->multiLoop (lf, lt);
    ft::check (near (lf, 2) && near (lt, 4), "mesures 3 et 4 a 240 : 2 a 4 s");
    fake.clear();
    w->bpmBox->setValue (160);
    ft::wait (300);
    t->multiLoop (lf, lt);
    ft::check (near (lf, 3) && near (lt, 6), QString ("a 160 : %1 a %2 s").arg (lf).arg (lt));
    ft::check (fake.count ("/fuzzy/proto/clip/loop") == 1, "envoyee une fois");
    const double before = t->multiSeconds();
    ft::wait (300);
    ft::check (near (t->multiSeconds() - before, 0.3, 0.05) && before > 3 && before < 6, "la tete avance dans la boucle");
    ft::wait (1500);
    ft::check (plays().size() == 1 && f (plays()[0], 0) >= 3 && f (plays()[0], 0) < 6, "recalage dans la boucle");
    t->stop();
    w->multiView->resize (1200, 300);
    clip (0).bpm = 97.5;
    w->multiDock->show();
    w->multiDock->raise();
    ft::wait (80);
    w->multiView->grab().save ("t2_multi.png");
})
