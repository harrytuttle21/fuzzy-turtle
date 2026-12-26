// Song 2 (25/12) : 1. Arp allume : le clavier de l'ecran montre les notes tenues, celle qui sonne, leur nom et « ARP » ;
// 2. LOOP dans la barre du haut (1a) : le meme interrupteur que Songs et Multi, et son clic droit ;
// 3. decompte (2a) : une mesure de la signature, deux si elle n'a que 2 temps ; 4/4 comme avant.
#include "harness.h"

namespace
{
// La couleur au milieu d'une touche blanche (sous les lettres et les points)
QColor keyColor (KeyboardView* k, const QImage& img, int note)
{
    const QRectF r = k->keyRect (note);
    return img.pixelColor ((int) r.center().x(), (int) (r.top() + r.height() * 0.8));
}
}

FT_TEST_MAIN ("song2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    ft::giveInstruments (*w, 0);
    w->selectGroup (0);
    w->selectSound (3);
    w->metroButton->setChecked (false);
    auto* k = w->keyboardView;
    auto& sq = w->sequencer;
    k->window()->show();
    k->resize (900, 260);
    const QColor lit = session::groupColor (0);
    const auto shot = [&] { return k->grab().toImage().convertToFormat (QImage::Format_RGB32); };
    const auto badge = [&] (const QImage& i) { for (int x = 15; x < 46; ++x) if (i.pixelColor (x, 13) != lit) return false; return true; };   // le haut du cadre

    ft::section ("1. Clavier de l'ecran, Arp eteint : comme avant");
    const int low = 60;
    w->playKey (low, 100, true);
    w->playKey (low + 4, 100, true);
    QImage img = shot();
    ft::check (! badge (img), "pas de repere ARP");
    ft::check (keyColor (k, img, low) == lit && keyColor (k, img, low + 4) == lit, "les 2 touches sont allumees en plein");
    w->playKey (low, 0, false);
    w->playKey (low + 4, 0, false);
    const QColor off = keyColor (k, shot(), low);
    ft::check (off != lit, "relachees : eteintes");

    ft::section ("2. Arp allume");
    w->setSoundArp (2, true);
    ft::check (badge (shot()), "ARP affiche, meme sans jouer");
    for (int n : { low, low + 4, low + 7 })
        w->playKey (n, 100, true);
    int full = 0; int softSeen = 0; int dark = 0;
    std::set<int> sang;
    for (int i = 0; i < 40; ++i)
    {
        ft::wait (20);
        img = shot();
        if (i == 20)
            img.save ("song2_arp.png");
        for (int n : { low, low + 4, low + 7 })
        {
            const QColor c = keyColor (k, img, n);
            if (c == lit) { ++full; sang.insert (n); }
            else if (c == off) ++dark;
            else ++softSeen;
        }
    }
    ft::check (sang.size() == 3, QString ("chaque note s'allume en plein quand elle sonne (%1 sur 3)").arg (sang.size()));
    ft::check (softSeen > 40 && dark == 0, QString ("les autres notes tenues restent a moitie allumees (%1, eteintes : %2)").arg (softSeen).arg (dark));
    ft::check (k->arpLights().held.size() == 3, "3 notes a nommer (l'accord), pas une seule");
    for (int n : { low, low + 4, low + 7 })
        w->playKey (n, 0, false);
    ft::wait (300);
    ft::check (keyColor (k, shot(), low) == off, "relachees : tout s'eteint");
    w->midiPadsMode = false;                         // clavier MIDI : la touche est aussi « tenue »
    w->midiChannel = 0;
    w->onMidiNote (1, low, 100, "nano");
    int midiSoft = 0;
    for (int i = 0; i < 30; ++i)
    {
        ft::wait (15);
        midiSoft += keyColor (k, shot(), low) != lit;
    }
    ft::check (midiSoft > 0, "clavier MIDI : la touche tenue ne reste pas allumee en plein");
    w->onMidiNote (1, low, 0, "nano");
    ft::wait (300);
    ft::check (keyColor (k, shot(), low) == off, "relachee : eteinte");
    w->setSoundArp (2, false);
    ft::check (! badge (shot()), "Arp eteint : plus de repere");

    ft::section ("3. LOOP dans la barre du haut");
    for (int i = 0; i < 4; ++i)
        sq.setScene (i, [] { seq::Scene s; s.used = true; s.pattern.fill (seq::kFree); return s; }());
    std::vector<seq::SongEntry> song (4);
    for (int i = 0; i < 4; ++i)
        song[(size_t) i].scene = i;
    sq.setSong (song);
    w->setLoopOn (true);
    const auto same = [&] (bool on) { return sq.songLoop() == on && w->loopTransportButton->isChecked() == on && w->loopButton->isChecked() == on && w->multiLoopButton->isChecked() == on; };
    ft::check (same (true), "allume partout");
    w->loopTransportButton->click();
    ft::check (same (false), "un clic en haut : eteint partout");
    w->loopButton->click();
    ft::check (same (true), "un clic dans Songs : allume partout");
    w->loopTransportButton->click();
    w->songView->selected = 2;
    w->songView->chosen = { 1, 2 };
    int la = -1; int lb = -1;
    {
        QMenu m;
        w->loopMenu (m);
        ft::check (m.actions().size() == 2 && m.actions()[0]->text().contains ("2 - 3"), "clic droit : " + m.actions()[0]->text());
        m.actions()[0]->trigger();
    }
    sq.songLoopRange (la, lb);
    ft::check (la == 1 && lb == 2 && same (true), "les blocs choisis tournent, et Loop s'allume");
    w->songView->selectOnly (0);
    {
        QMenu m;
        w->loopMenu (m);
        ft::check (m.actions().last()->text().contains ("2 - 3") && ! m.actions().last()->isEnabled(), "une autre zone est reglee : le menu la dit");
        m.actions()[1]->trigger();
    }
    sq.songLoopRange (la, lb);
    ft::check (la == -1 && same (true), "Loop the whole song : plus de zone");
    sq.setSong ({});
    {
        QMenu m;
        w->loopMenu (m);
        ft::check (! m.actions()[0]->isEnabled() && ! m.actions()[1]->isEnabled(), "Song vide : le menu est gris");
    }
    ft::check (w->loopTransportButton->x() > w->songTransportButton->x() && w->loopTransportButton->x() < w->followButton->x(), "entre PLAY SONG et FOLLOW");
    if (auto* bar = w->findChild<QFrame*> ("transport"))
        bar->grab().save ("song2_transport.png");

    ft::section ("4. Decompte : la signature du metronome");
    w->transport->setBpm (240);                      // un temps de 4 pas : 250 ms
    const auto meter = [&] (const char* name) { auto p = std::make_unique<seq::Pattern> (sq.pattern (0)); p->meter = seq::meterNamed (name); p->length = seq::kMeters[(size_t) p->meter].steps; sq.setPattern (0, *p); };
    struct Want { const char* name; int beats; int ms; };
    for (const Want& c : { Want { "4/4", 4, 1000 }, Want { "3/4", 3, 750 }, Want { "2/4", 4, 1000 }, Want { "6/8", 4, 1500 }, Want { "7/8", 3, 875 }, Want { "5/4", 5, 1250 }, Want { "12/8", 4, 1500 } })
    {
        meter (c.name);
        QElapsedTimer t;
        t.start();
        w->startCountIn();
        const int total = w->countInTotal;
        while (! w->transport->playing() && t.elapsed() < 4000)
            ft::wait (1);
        const int took = (int) t.elapsed();
        ft::check (total == c.beats && std::abs (took - c.ms) < 60, QString ("%1 : %2 temps, %3 ms (attendu %4, %5)").arg (c.name).arg (total).arg (took).arg (c.beats).arg (c.ms));
        w->stopPressed();
        w->recButton->setChecked (false);
        ft::wait (30);
    }
    meter ("3/4");
    w->startCountIn();
    ft::check (w->cancelCountIn() && ! w->transport->playing(), "STOP pendant le decompte : annule, comme avant");
})
