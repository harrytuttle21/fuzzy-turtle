// V6y9 (15/12) : Loop et Loop SP se distinguent : LOOP bleu (boucle simple), SP vert doux (Loop SP a
// l'arret), SP vert vif + cadre qui clignote (Loop SP en marche) ; M / S loin du numero du pad ;
// Maschine : un pad Loop SP en marche clignote en vert (avant : couleur du groupe) ; ecran gauche :
// LOOP / SP dans la case du pad.
#include "harness.h"

namespace fz = fuzzy::control;

FT_TEST_MAIN ("v6y9_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    w->resize (1400, 900);
    w->show();
    ft::wait (200);
    w->selectGroup (0);
    for (int p : { 2, 3, 4 })
    {
        st.samples[(size_t) st.index (0, p)] = "/tmp/a.wav";
        st.synth[(size_t) st.index (0, p)] = -1;
    }
    w->refreshInstruments();
    st.playMode[(size_t) st.index (0, 2)] = session::State::Loop;
    st.playMode[(size_t) st.index (0, 3)] = session::State::LoopSP;
    st.playMode[(size_t) st.index (0, 4)] = session::State::LoopSP;
    st.spLatched[(size_t) st.index (0, 4)] = true;
    w->refreshSpLoops();
    auto* pads = w->pads;

    ft::section ("Pads de l'appli : LOOP / SP");
    ft::check (pads->loops[1] == 'L' && pads->loops[2] == 'P' && pads->loops[3] == 'P' && pads->loops[0] == 0,
               "modes des pads 1-4 : -, L, P, P");
    ft::check (pads->loopText (2) == "LOOP", "pad 2 (Loop) : LOOP (avant : rien)");
    ft::check (pads->loopText (3) == "SP", "pad 3 (Loop SP a l'arret) : SP (avant : rien)");
    ft::check (pads->loopText (4) == "SP", "pad 4 (Loop SP en marche) : SP (avant : LOOP)");
    ft::check (pads->loopText (1).isEmpty(), "pad 1 (son normal) : rien");
    pads->grab().save ("v6y9_pads.png");
    st.playMode[(size_t) st.index (0, 2)] = session::State::OneShot;   // changement de mode (fenetre Loop)
    w->refreshSpLoops();
    ft::check (pads->loopText (2).isEmpty(), "pad 2 repasse en One-shot : plus de LOOP");
    st.playMode[(size_t) st.index (0, 2)] = session::State::Loop;
    w->refreshSpLoops();
    w->selectGroup (1);
    ft::check (pads->loopText (2).isEmpty() && pads->loopText (4).isEmpty(), "groupe B : pas de LOOP / SP de A");
    w->selectGroup (0);
    ft::check (pads->loopText (2) == "LOOP", "retour sur A : LOOP");

    ft::section ("M / S loin du numero");
    for (const QSize size : { QSize (260, 190), QSize (330, 240), QSize (520, 380) })
    {
        pads->resize (size);
        std::array<char, 16> tags {};
        tags[1] = 'M';
        tags[2] = 'S';
        tags[3] = 'M';
        pads->setTags (tags);
        std::array<bool, 16> arps {};
        arps[2] = true;                              // pad 3 : ARP aussi
        pads->setArps (arps);
        const QFontMetricsF fm (pads->mainFont()), lm (pads->loopFont());
        for (int p : { 2, 3, 4 })
        {
            const QRectF r = pads->padRect (p);
            const QRectF num (r.left() + 8, r.top() + 6, fm.horizontalAdvance ("00"), fm.height());
            const double lw = lm.horizontalAdvance (pads->loopText (p));
            const QRectF loop (r.right() - 8 - lw, r.top() + 6, lw, lm.height());
            const QRectF ms = pads->soloMuteRect (p);
            const bool apart = ms.left() >= num.right() + 6 || ms.top() >= num.bottom();
            ft::check (apart && ! ms.intersects (loop) && r.contains (ms),
                       QString ("pads %1x%2, pad %3 : M/S a %4 px du numero, sans toucher %5")
                       .arg (size.width()).arg (size.height()).arg (p).arg (ms.left() - num.right(), 0, 'f', 0)
                       .arg (pads->loopText (p)));
        }
        bool same = true;                            // V6y9b : meme place sur tous les pads
        for (int p : { 3, 4 })
            same &= pads->soloMuteRect (p).topLeft() - pads->padRect (p).topLeft()
                    == pads->soloMuteRect (2).topLeft() - pads->padRect (2).topLeft();
        ft::check (same, QString ("pads %1x%2 : M / S a la meme place sur LOOP, SP et SP en marche")
                   .arg (size.width()).arg (size.height()));
        pads->grab().save (QString ("v6y9_pads_%1.png").arg (size.width()));
    }

    ft::section ("Maschine : Loop SP en marche clignote en vert");
    fz::Mk3Lights l;
    w->maschine->paintLights (l);
    const uint8_t c4 = l.padFrame()[1 + (size_t) fz::padLightSlot (4)];
    ft::check (c4 == fz::paletteColor (7, fz::Shade::Bright) || c4 == fz::paletteColor (7, fz::Shade::Dim),
               QString ("pad 4 : vert (%1)").arg (c4));
    const uint8_t c3 = l.padFrame()[1 + (size_t) fz::padLightSlot (3)];
    ft::check (c3 != fz::paletteColor (7, fz::Shade::Bright) && c3 != fz::paletteColor (7, fz::Shade::Dim),
               "pad 3 (Loop SP a l'arret) : couleur du groupe");
    const QImage scr = ft::screens (*w);
    scr.save ("v6y9_maschine_screens.png");

    return ft::finish ("v6y9_test");
})
