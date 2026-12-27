// Arp par son et Note Repeat : l'essentiel des versions V6s, V6s2, V6s3 et V6s4.
//   V6s  : Arp par son (allumer, jouer, relacher, repere ARP, projet)
//   V6s2 : Piano Roll en premier ; Randomize (regles)
//   V6s3 : vitesse 1/2 ; vitesses enregistrees par nom (projet, QSettings), anciens numeros +1 ;
//          allumer un Arp n'envoie pas 256 messages mute
//   V6s4 : Shift + MUTE arrete Repeat et arpeges ; repere ARP apres coller ; Arp dans Export / Import Group
#include "harness.h"

#include <QJsonDocument>

namespace {

QJsonObject readJson (const QString& path)
{
    QFile f (path);
    f.open (QIODevice::ReadOnly);
    return QJsonDocument::fromJson (f.readAll()).object();
}

void writeJson (const QString& path, const QJsonObject& o)
{
    QFile f (path);
    f.open (QIODevice::WriteOnly | QIODevice::Truncate);
    f.write (QJsonDocument (o).toJson());
}

session::SoundArp someArp()
{
    session::SoundArp a;
    a.on = true;
    a.rate = 7;                                      // 1/32
    a.dir = 2;                                       // Up&Down
    a.octaves = -1;
    a.pattern.count = 12;
    a.pattern.swing = 30;
    a.pattern.steps[3].on = false;
    a.pattern.steps[5].transpose = 7;
    a.pattern.steps[6].ratchet = 3;
    return a;
}

} // namespace

FT_TEST_MAIN ("arp_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);                       // 1/16 = 125 ms
    w->state.group = 0;
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    const int si3 = session::State::index (0, 3);
    QTemporaryDir tmp;

    // ------------------------------------------------------------ V6s3 : les vitesses
    ft::section ("V6s3 : vitesses (1/2 en tete, par nom)");
    ft::check (NoteRepeat::kRates == 9 && NoteRepeat::kRate16 == 5, "9 vitesses, 1/16 = numero 5");
    ft::check (QString (NoteRepeat::rateName (0)) == "1/2" && QString (NoteRepeat::rateName (5)) == "1/16"
               && QString (NoteRepeat::rateName (8)) == "1/32T", "noms : 1/2 (0), 1/16 (5), 1/32T (8)");
    ft::check (std::abs (NoteRepeat::rateRows (0) - 8.0) < 1e-9 && std::abs (NoteRepeat::rateRows (5) - 1.0) < 1e-9,
               "1/2 = 8 lignes, 1/16 = 1 ligne");
    ft::check (NoteRepeat::rateFromName ("1/8T", 5) == 4 && NoteRepeat::rateFromName ("xx", 5) == 5, "rateFromName (et repli)");
    ft::check (NoteRepeat::rateFromOldIndex (0) == 1 && NoteRepeat::rateFromOldIndex (4) == 5, "ancien numero + 1");

    // ------------------------------------------------------------ V6s : allumer l'Arp d'un son
    ft::section ("V6s : Arp du son 3");
    fake.clear();
    w->setSoundArp (si3, true);
    ft::wait (60);
    ft::check (w->state.soundArp[(size_t) si3].on && w->noteRepeat->arpOn (si3), "Arp allume (etat + Note Repeat)");
    ft::check (w->pads->arps[2] && ! w->pads->arps[0], "repere ARP sur le pad 3 seulement");
    ft::check (fake.count ("/fuzzy/proto/sound/mute") == 0,
               QString ("V6s3 : aucun message mute au moteur (recu %1)").arg (fake.count ("/fuzzy/proto/sound/mute")));

    ft::section ("V6s : le pad 3 tenu joue un arpege, relache il s'arrete");
    fake.clear();
    ft::pad (*w, 3, true, 100, 620);                 // ~5 pas de 125 ms
    const int held = (int) fake.hits (3).size();
    ft::check (held >= 4 && held <= 7, QString ("notes pendant 620 ms a 1/16 : %1 (4 a 7 attendues)").arg (held));
    ft::pad (*w, 3, false, 100, 60);
    fake.clear();
    ft::wait (400);
    ft::check (fake.hits (3).empty(), QString ("relache : plus de note (recu %1)").arg (fake.hits (3).size()));

    ft::section ("V6s : un son sans Arp joue une seule note");
    fake.clear();
    ft::pad (*w, 4, true, 100, 400);
    ft::pad (*w, 4, false, 100, 50);
    ft::check (fake.hits (4).size() == 1, QString ("pad 4 : %1 note(s)").arg (fake.hits (4).size()));

    ft::section ("V6s3 : vitesse 1/2 (1 s a 120 BPM)");
    {
        session::SoundArp a = w->state.soundArp[(size_t) si3];
        a.rate = 0;
        w->state.soundArp[(size_t) si3] = a;
        w->arpChanged (si3);
        fake.clear();
        ft::pad (*w, 3, true, 100, 1450);
        const auto h = fake.hits (3);
        ft::pad (*w, 3, false, 100, 50);
        ft::check (h.size() == 2, QString ("1,45 s tenu : %1 notes (2 attendues : 0 s et 1 s)").arg (h.size()));
        if (h.size() >= 2)
            ft::check (std::abs ((h[1].ms - h[0].ms) - 1000) < 80, QString ("ecart entre les notes : %1 ms").arg (h[1].ms - h[0].ms));
        a.rate = NoteRepeat::kRate16;
        w->state.soundArp[(size_t) si3] = a;
        w->arpChanged (si3);
    }

    ft::section ("V6s : le Mute du son coupe son arpege");
    fake.clear();
    w->state.soundMute[(size_t) si3] = true;
    ft::pad (*w, 3, true, 100, 400);
    ft::pad (*w, 3, false, 100, 50);
    ft::check (fake.hits (3).empty(), QString ("son muet : %1 note(s)").arg (fake.hits (3).size()));
    w->state.soundMute[(size_t) si3] = false;

    // ------------------------------------------------------------ V6s4 : Shift + MUTE
    ft::section ("V6s4 : Shift + MUTE arrete les arpeges et le Repeat (Hold compris)");
    w->noteRepeat->setHold (true);
    ft::pad (*w, 3, true, 100, 200);
    ft::pad (*w, 3, false, 100, 300);
    fake.clear();
    ft::wait (300);
    ft::check (fake.hits (3).size() >= 1, "avec Hold, l'arpege continue apres le relachement");
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::wait (60);
    fake.clear();
    ft::wait (450);
    ft::check (fake.hits().empty(), QString ("apres Shift + MUTE : plus aucune note (recu %1)").arg (fake.hits().size()));
    ft::check (! w->noteRepeat->holding(), "Note Repeat : plus rien de tenu");
    ft::check (w->noteRepeat->hold, "Hold reste allume");
    ft::check (w->arpKeys.isEmpty(), "arpKeys vide");
    bool anyPadRepeat = false;
    for (const auto& r : w->padRepeat)
        anyPadRepeat = anyPadRepeat || r;
    ft::check (! anyPadRepeat, "padRepeat remis a faux");
    w->noteRepeat->setHold (false);

    fake.clear();
    w->noteRepeat->on = true;                        // le REPEAT (pad 5, sans Arp)
    ft::pad (*w, 5, true, 100, 300);
    ft::check (fake.hits (5).size() >= 2, "REPEAT : le pad 5 se repete");
    ft::shift (*w, true);
    ft::press (*w, "mute");
    ft::shift (*w, false);
    ft::wait (60);
    fake.clear();
    ft::wait (300);
    ft::check (fake.hits (5).empty(), QString ("Shift + MUTE (pad encore tenu) : REPEAT arrete (recu %1)").arg (fake.hits (5).size()));
    ft::pad (*w, 5, false, 100, 50);
    w->noteRepeat->on = false;

    // ------------------------------------------------------------ V6s4 : copier / coller
    ft::section ("V6s4 : copier / coller un son garde son Arp et le repere ARP");
    w->state.soundArp[(size_t) si3] = someArp();
    w->arpChanged (si3);
    w->refreshPadArps();
    w->copySounds ({ 3 }, false, false, false);
    ft::answerNextBox (QMessageBox::Yes);            // « Paste Sound ... It replaces ... ? »
    w->pasteSounds (9);
    ft::wait (100);
    const int si9 = session::State::index (0, 9);
    ft::check (w->state.soundArp[(size_t) si9] == someArp(), "le son 9 a le meme Arp que le son 3");
    ft::check (w->pads->arps[8], "repere ARP sur le pad 9");
    ft::check (w->noteRepeat->arpOn (si9), "Note Repeat : Arp du son 9 allume");

    // ------------------------------------------------------------ V6s / V6s3 : projet
    ft::section ("V6s + V6s3 : projet (Arp enregistre, vitesse par nom, ancien numero +1)");
    {
        Project p;
        p.name = "ARPTEST";
        p.fromApp (w->sequencer, w->state, 120);
        QString err;
        ft::check (p.save (tmp.path(), err), "projet enregistre " + err);
        const QString file = Project::folderFor (tmp.path(), "ARPTEST") + "/project.json";
        QJsonObject doc = readJson (file);
        QJsonObject arp = doc["groups"].toObject()["A"].toObject()["sounds"].toObject()["3"].toObject()["arp"].toObject();
        ft::check (arp["rate"].toString() == "1/32", "rate ecrit par son nom : " + arp["rate"].toVariant().toString());
        const QJsonObject s4 = doc["groups"].toObject()["A"].toObject()["sounds"].toObject()["4"].toObject();
        ft::check (! s4.contains ("arp"), "son sans Arp : pas de cle arp " + QString (QJsonDocument (s4["arp"].toObject()).toJson (QJsonDocument::Compact)).left (120));

        Project back;
        ft::check (back.load (file, err), "projet relu " + err);
        session::State st2;
        seq::Sequencer seq2;
        int bpm = 0;
        back.toApp (seq2, st2, bpm);
        ft::check (st2.soundArp[(size_t) si3] == someArp(), "Arp du son 3 identique apres relecture");

        // ancien projet : rate en numero (6 = 1/32 avant la V6s3) -> 7
        arp["rate"] = 6;
        QJsonObject groups = doc["groups"].toObject(), ga = groups["A"].toObject(), sounds = ga["sounds"].toObject();
        QJsonObject s3 = sounds["3"].toObject();
        s3["arp"] = arp;
        sounds["3"] = s3; ga["sounds"] = sounds; groups["A"] = ga; doc["groups"] = groups;
        writeJson (file, doc);
        Project old;
        old.load (file, err);
        session::State st3;
        old.toApp (seq2, st3, bpm);
        ft::check (st3.soundArp[(size_t) si3].rate == 7, QString ("ancien numero 6 lu comme 7 (1/32) : %1").arg (st3.soundArp[(size_t) si3].rate));
    }

    // ------------------------------------------------------------ V6s4 : Export / Import Group
    ft::section ("V6s4 : Export / Import Group garde l'Arp des sons");
    {
        const QString gfile = tmp.filePath ("grp.fzgroup");
        ft::check (w->exportGroupTo (gfile, false), "groupe exporte");
        QJsonObject doc = readJson (gfile);
        const QJsonObject snd = doc["sounds"].toObject();
        ft::check (snd["3"].toObject().contains ("arp") && ! snd["4"].toObject().contains ("arp"),
                   "cle arp pour le son 3, pas pour le son 4");
        w->state.group = 1;
        w->selectGroup (1);
        w->importGroupFrom (gfile, doc);
        ft::wait (80);
        ft::check (w->state.soundArp[(size_t) session::State::index (1, 3)] == someArp(), "groupe B, son 3 : meme Arp");
        ft::check (w->pads->arps[2], "repere ARP sur le pad 3 du groupe B");

        QJsonObject sounds = doc["sounds"].toObject();         // ancien fichier : sans cle arp
        for (const QString& k : sounds.keys())
        {
            QJsonObject s = sounds[k].toObject();
            s.remove ("arp");
            sounds[k] = s;
        }
        doc["sounds"] = sounds;
        w->state.group = 2;
        w->selectGroup (2);
        w->state.soundArp[(size_t) session::State::index (2, 3)] = someArp();
        w->importGroupFrom (gfile, doc);
        ft::wait (80);
        ft::check (w->state.soundArp[(size_t) session::State::index (2, 3)] == session::SoundArp {},
                   "ancien fichier sans cle arp : pas d'Arp");
        w->state.group = 0;
        w->selectGroup (0);
    }

    // ------------------------------------------------------------ V6s2 : Randomize
    ft::section ("V6s2 : Randomize (regles)");
    {
        std::mt19937 rng (1234);
        bool step1Always = true, halfPlays = true, rateInRange = true, rateMoved = false;
        for (int n = 0; n < 300; ++n)
        {
            session::SoundArp a;
            a.on = true;
            ArpView::randomize (a, 0x3f, ArpView::PRate | ArpView::PDir | ArpView::POct | ArpView::PSteps, 100,
                                { -12, -5, 0, 3, 7, 12 }, rng);
            step1Always = step1Always && a.pattern.steps[0].on;
            int on = 0;
            for (int k = 0; k < a.pattern.count; ++k)
                on += a.pattern.steps[(size_t) k].on;
            halfPlays = halfPlays && on * 2 >= a.pattern.count;
            rateInRange = rateInRange && a.rate >= 3 && a.rate <= 7;
            rateMoved = rateMoved || a.rate != NoteRepeat::kRate16;
        }
        ft::check (step1Always, "le pas 1 joue toujours");
        ft::check (halfPlays, "au moins la moitie des pas jouent");
        ft::check (rateInRange && rateMoved, "Rate tire entre 1/8 et 1/32 (numeros 3 a 7)");

        const session::SoundArp before = w->state.soundArp[(size_t) si3];
        w->randomizeArp (si3);
        ft::check (w->state.soundArp[(size_t) si3].pattern != before.pattern, "randomizeArp change le motif du son");
        ft::check (w->state.soundArp[(size_t) si3].rate == before.rate, "Rate non coche (defaut) : inchange");
    }

    // ------------------------------------------------------------ V6s2 : onglets
    ft::section ("V6s2 : Piano Roll en premier");
    {
        QTabBar* bar = ft::topTabs (*w);
        ft::check (bar != nullptr, "barre d'onglets du haut trouvee");
        if (bar)
        {
            QStringList names;
            for (int i = 0; i < bar->count(); ++i)
                names << bar->tabText (i).remove ('&');
            // Drums 1 (19/12, choix D4a) : l'onglet Drums juste apres le Piano Roll
            ft::check (names.value (0) == "Piano Roll" && names.value (1) == "Drums" && names.value (2) == "Tracker" && names.value (3) == "Mixer" && ! names.contains ("Patterns"),
                       "ordre : " + names.join (", "));
        }
    }

    // ------------------------------------------------------------ V6s3 : QSettings
    ft::section ("V6s3 : vitesse du REPEAT dans les reglages (par nom ; ancien numero +1)");
    w.reset();
    {
        ft::resetSettings();
        QSettings().setValue ("noteRepeat/rateName", "1/2");
        auto w2 = ft::makeWindow (false);
        ft::check (w2->noteRepeat->rate == 0, QString ("rateName = 1/2 -> numero %1").arg (w2->noteRepeat->rate.load()));
    }
    {
        ft::resetSettings();
        QSettings().setValue ("noteRepeat/rate", 4);
        auto w3 = ft::makeWindow (false);
        ft::check (w3->noteRepeat->rate == 5, QString ("ancien rate = 4 -> numero %1 (1/16)").arg (w3->noteRepeat->rate.load()));
    }
    ft::resetSettings();
})
