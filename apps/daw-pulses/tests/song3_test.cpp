// Song 3 (25/12) : la vraie signature dans le Song (choix 3a : celle du 1er pattern de la scene qui n'est pas en 4/4) : regle,
// compteur, longueurs, metronome, decompte, sauts, Multi Audio, Maschine. Un morceau tout en 4/4 ne change pas.
#include "harness.h"

#include <QMenu>
#include <QTextDocumentFragment>

namespace
{
seq::Pattern pat (const char* meter, int bars, int note = -1)
{
    seq::Pattern p;
    p.meter = seq::meterNamed (meter);
    p.length = seq::kMeters[(size_t) p.meter].steps * bars;
    if (note >= 0) p.rows[0][0] = { note, 100, 1, 0 };
    return p;
}
seq::Scene scene (int a, int b)
{
    seq::Scene s;
    s.used = true;
    s.pattern.fill (seq::kOff);
    s.pattern[0] = a;
    s.pattern[1] = b;
    return s;
}
seq::SongEntry entry (int sc, double repeats = 1, double bars = 0)
{
    seq::SongEntry e;
    e.scene = sc;
    e.repeats = repeats;
    e.bars = bars;
    return e;
}
// Un morceau : S1 4/4 (2 mesures), S2 7/8 a la batterie et basse notee 4/4, S3 3/4, S4 4/4
void fill (seq::Sequencer& sq)
{
    sq.setPatternAt (0, 0, pat ("4/4", 2, 60));
    sq.setPatternAt (0, 1, pat ("7/8", 2, 61));
    sq.setPatternAt (0, 2, pat ("3/4", 1, 62));
    seq::Pattern bass = pat ("4/4", 1, 40);
    sq.setPatternAt (1, 0, bass);
    bass.length = 28;                                // la basse du 7/8 : 28 lignes, mais notee 4/4
    sq.setPatternAt (1, 1, bass);
    sq.setScene (0, scene (0, 0));
    sq.setScene (1, scene (1, 1));
    sq.setScene (2, scene (2, seq::kOff));
    sq.setScene (3, scene (0, 0));
    sq.setSong ({ entry (0), entry (1), entry (2, 4), entry (3) });
}
}

FT_TEST_MAIN ("song3_test", {
    ft::FakeEngine fake;
    ft::section ("1. Les mesures du morceau");
    {
        auto sq = std::make_unique<seq::Sequencer>();
        fill (*sq);
        const auto b = sq->songBars();
        ft::check (! b.plain && b.rows == std::vector<int> ({ 0, 32, 60, 108, 140 }), "blocs : 32, 28, 48, 32 lignes");
        ft::check (seq::kMeters[(size_t) b.meters[1]].name == std::string ("7/8") && seq::kMeters[(size_t) b.meters[2]].name == std::string ("3/4") && b.meters[3] == seq::kMeter44, "la basse notee 4/4 n'empeche pas le 7/8");
        ft::check (b.lines (150) == std::vector<int> ({ 0, 16, 32, 46, 60, 72, 84, 96, 108, 124, 140 }), "chaque bloc commence une mesure");
        ft::check (b.at (46).bar == 3 && b.at (45).bar == 2 && b.at (45).beat == 2 && b.at (108).bar == 8 && b.length (1) == 2 && b.length (2) == 4 && b.total() == 10, "10 mesures");
        sq->setSong ({ entry (2, 1, 4), entry (0) });
        ft::check (sq->songBars().rows[1] == 64 && seq::round2 (sq->songBars().length (0)) == 5.33, "bloc fixe a 4 mesures de 4/4, en 3/4 : meme duree, 5,33 mesures");
        ft::check (sq->songBars().at (64).bar == 6, "la mesure entamee compte : le bloc suivant commence la mesure 7");
    }

    ft::section ("2. Metronome et sauts (l'horloge, ligne par ligne)");
    {
        auto sq = std::make_unique<seq::Sequencer>();
        fill (*sq);
        sq->setSongMode (true);
        sq->resetPlayback();
        sq->setSongLoop (true);
        std::vector<int> accents;
        for (int r = 0; r < 280; ++r)
        {
            sq->hitsForRow (r, 100);
            if (sq->pulse (r, 1).inBar == 0) accents.push_back (r);
        }
        std::vector<int> want;
        for (int turn : { 0, 140 }) for (int l : { 0, 16, 32, 46, 60, 72, 84, 96, 108, 124 }) want.push_back (turn + l);
        ft::check (accents == want, "accent au debut de chaque vraie mesure, 2 tours, groupe B (4/4) choisi");
        sq->resetPlayback();
        int at = -1;
        for (int r = 0; r < 200 && at < 0; ++r)
        {
            if (r == 65) sq->songStartFrom (0, true);    // dans le bloc en 3/4 (60 a 108)
            sq->hitsForRow (r, 100);
            int e = 0; int in = 0;
            sq->songPosition (e, in);
            if (r > 65 && e == 0) at = r;
        }
        ft::check (at == 72, QString ("saut demande dans le 3/4 : a la mesure suivante (ligne 72 ; %1)").arg (at));
        // PLAY SONG allume pendant qu'un pattern en 7/8 tourne
        sq->setSongMode (false);
        sq->resetPlayback();
        sq->setSong ({ entry (0) });                     // un morceau en 4/4
        sq->selectPattern (0, 1, false);
        sq->setGroupOff (0, false);
        at = -1;
        bool accent = true;
        for (int r = 0; r < 100; ++r)
        {
            if (r == 30) sq->setSongMode (true);
            const auto hits = sq->hitsForRow (r, 100);
            for (const auto& h : hits) if (at < 0 && h.group == 0 && h.note == 60) at = r;
            if (at >= 0) accent = accent && ((sq->pulse (r, 0).inBar == 0) == ((r - at) % 16 == 0));
        }
        ft::check (at == 42 && accent, QString ("PLAY SONG pendant un 7/8 : part a la fin de la mesure (42 ; %1), et l'accent est juste").arg (at));
    }

    ft::section ("3. Tout en 4/4 : exactement comme avant");
    {
        std::mt19937 rng (3);
        bool same = true; bool jumps = true;
        for (int song = 0; song < 30; ++song)
        {
            auto sq = std::make_unique<seq::Sequencer>();
            sq->setPatternAt (0, 0, pat ("4/4", 1, 60));
            sq->setScene (0, scene (0, seq::kOff));
            std::vector<seq::SongEntry> list;
            for (int k = 0; k < 6; ++k) list.push_back (entry (0, 1, (1 + (int) (rng() % 6)) * 0.5));
            sq->setSong (list);
            sq->setSongMode (rng() % 2);
            sq->resetPlayback();
            same = same && sq->songBars().plain;
            int asked = -1; int target = 0; int last = 0;
            for (int r = 0; r < 300; ++r)
            {
                if (asked < 0 && sq->songMode() && rng() % 40 == 0) { target = (int) (rng() % 6); sq->songStartFrom (target, true); asked = r; }
                else if (rng() % 97 == 0) { sq->setSongMode (! sq->songMode()); asked = -1; }
                sq->hitsForRow (r, 100);
                same = same && sq->pulse (r, 0).inBar == r % 16 && sq->pulse (r, 0).meter == seq::kMeter44;
                int e = 0; int in = 0;
                sq->songPosition (e, in);
                if (asked >= 0 && r % 16 == 0) { jumps = jumps && e == target && in <= 1; asked = -1; }
                last = e;
            }
            (void) last;
        }
        ft::check (same, "metronome : toutes les 16 lignes, meme avec des demi-mesures, des sauts et PLAY SONG allume / eteint");
        ft::check (jumps, "sauts : toutes les 16 lignes");
        seq::SongBars b;
        b.rows = { 0, 24, 40 };
        b.meters = { seq::kMeter44, seq::kMeter44 };
        ft::check (b.lines (40) == std::vector<int> ({ 0, 16, 32 }) && b.at (24).bar == 1 && b.length (0) == 1.5, "regle : la meme grille");
    }

    auto w = ft::makeWindow();
    w->resize (1700, 950);
    ft::giveInstruments (*w, 0);
    ft::giveInstruments (*w, 1);
    auto& sq = w->sequencer;
    fill (sq);
    w->selectGroup (1);
    auto* v = w->songView;
    w->songDock->show();
    w->songDock->raise();
    w->songShowColumns (false);
    v->setBarWidth (64);
    w->setSongMode (true);
    ft::wait (150);

    ft::section ("4. Le vrai metronome, le compteur");
    w->transport->setBpm (300);                      // une ligne = 50 ms
    w->metroButton->setChecked (true);
    fake.messages.clear();
    w->restartPressed();
    QStringList seen;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 5600)
    {
        ft::wait (10);
        const QString now = QTextDocumentFragment::fromHtml (w->counterLabel->text()).toPlainText().left (5);
        if (seen.isEmpty() || seen.last() != now) seen << now;
    }
    w->stopPressed();
    int strong = 0; int weak = 0;
    for (const auto& m : fake.messages) if (m.address == "/fuzzy/proto/hit" && m.arg (3) == -1) (m.arg (2) == 96 ? strong : weak)++;
    ft::check (seen.contains ("003.3") && seen.contains ("005.3") && ! seen.contains ("003.4") && ! seen.contains ("005.4") && seen.contains ("002.4") && seen.contains ("009.1"), "compteur : 7/8 et 3/4 ont 3 temps : " + seen.mid (0, 40).join (' '));
    ft::check (strong == 9 && (weak == 18 || weak == 19), QString ("%1 accents, %2 temps faibles en 112 lignes (attendu : 9 et 18)").arg (strong).arg (weak));

    ft::section ("5. Decompte : le bloc du curseur");
    sq.songStartFrom (2);
    w->startCountIn();
    ft::check (w->countInTotal == 3, QString ("curseur sur le 3/4 : %1 temps").arg (w->countInTotal));
    w->cancelCountIn();
    w->recButton->setChecked (false);
    sq.songStartFrom (0);
    w->startCountIn();
    ft::check (w->countInTotal == 4, "sur le 4/4 : 4 temps");
    w->cancelCountIn();
    w->recButton->setChecked (false);

    ft::section ("6. Longueurs");
    {
        QMenu m;
        w->songLengthMenu (m, 2);
        auto* fixed = m.actions()[1]->menu();
        ft::check (fixed->title().contains ("3/4"), fixed->title());
        for (auto* a : fixed->actions()) if (a->text() == "2") a->trigger();
        ft::check (sq.songBars().length (2) == 2 && sq.entryRows (sq.song()[2]) == 24, "2 mesures de 3/4 : 24 lignes");
        w->undo (false);
        ft::check (sq.entryRows (sq.song()[2]) == 48, "Undo");
    }
    v->selectOnly (1);
    w->arrangerKnob (3, 8);
    ft::check (sq.songBars().length (1) == 3 && sq.entryRows (sq.song()[1]) == 42, "encodeur de la Maschine : + une mesure de 7/8");
    w->undo (false);
    v->selectOnly (3);
    w->arrangerKnob (3, 8);
    ft::check (sq.song()[3].bars == 3, "bloc en 4/4 : comme avant");
    w->undo (false);
    v->step = 1;
    v->drag = SongView::Drag::Resize;
    v->pressEntry = 2;
    {
        const QPointF p (v->entryRect (2).left() + 64 * 12 / 16.0 * 5 + 6, 50);
        QMouseEvent e (QEvent::MouseMove, p, v->mapToGlobal (p), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (v, &e);
        ft::check (v->resizeBars == 5 * 12 / 16.0, "bord tire : pas d'une mesure de 3/4");
    }
    v->drag = SongView::Drag::None;
    v->pressEntry = -1;

    ft::section ("7. Multi Audio");
    const double row = w->transport->rowSeconds();
    auto* mv = w->multiView;
    ft::check (std::abs (mv->snapped (row * 47) - row * 46) < 1e-9 && std::abs (mv->snapped (row * 70) - row * 72) < 1e-9 && std::abs (mv->snapped (row * 157) - row * 156) < 1e-9, "Snap to bar : les vraies mesures, aussi apres la fin");
    sq.setSong ({});
    ft::check (std::abs (mv->snapped (row * 47) - row * 48) < 1e-9 && mv->snapped (0) == 0, "sans morceau : 4/4, comme avant");
    fill (sq);

    ft::section ("8. Images");
    w->songView->window()->resize (1700, 950);
    ft::wait (100);
    v->grab().save ("song3_timeline.png");
    w->songShowColumns (true);
    ft::wait (100);
    v->grab().save ("song3_columns.png");
    ft::check (v->bars().at (60).bar == 4, "le bloc 3/4 commence la mesure 5");
})
