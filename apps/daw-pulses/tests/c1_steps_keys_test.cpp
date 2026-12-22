// C1 (22/12) : 1. page Arp > STEPS : les pads jouent (KEYBOARD / CHORDS ; ni l'un ni l'autre : KEYBOARD le temps de la
// page, sans changer le mode du groupe) ; bouton 1 (STEPS) tenu + pad = le pas choisi, allume / eteint.
// 2. Ecran droit : un clavier de 3 octaves (touches jouees selon leur force, gamme, nom) ; la liste d'un reglage 2 s
// apres un encodeur 5-8 ; aussi sur les pages ARP et STEPS. 3. Il est envoye par bouts de 32 lignes.
#include "harness.h"
#include <QElapsedTimer>

namespace {
void maschinePad (MainWindow& w, int pad, bool down, int velocity = 100)
{
    w.maschinePad (pad, velocity, down);
    emit w.maschine->pad (pad, velocity, down);
    ft::wait (40);
}

std::array<uint8_t, 42> padLights (MainWindow& w)
{
    fuzzy::control::Mk3Lights l;
    w.maschine->paintLights (l);
    return l.padFrame();
}

// Couleur d'une touche blanche de l'ecran droit (0 a 20), dans sa partie basse ; noire : juste a sa droite, en haut
QColor whiteKey (const QImage& img, int w) { return img.pixelColor (img.width() - 480 + w * 480 / 21 + 5, 160); }
QColor blackKey (const QImage& img, int w) { return img.pixelColor (img.width() - 480 + (w + 1) * 480 / 21, 100); }
const QColor kUnlit (222, 222, 226);
int light (const QColor& c) { return c.red() + c.green() + c.blue(); }
} // namespace

FT_TEST_MAIN ("c1_steps_keys_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->bpmBox->setValue (120);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    w->selectSound (3);
    const int si3 = session::State::index (0, 3);
    w->keySettings.root = 0;
    w->keySettings.scale = 1;
    w->keySettings.chordMode = 0;
    w->saveKeySettings();
    w->state.octave = 3;
    const int c3 = 12 * (w->state.octave + 1);
    auto toSteps = [&] { w->arpMenuButton(); w->nrScreenButton ("screen_4"); ft::wait (60); };

    ft::section ("1. STEPS ouvert en Pad mode : KEYBOARD le temps de la page, puis retour");
    ft::check (! w->padKeyboard, "depart : Pad mode");
    w->arpMenuButton();
    ft::wait (60);
    ft::check (w->arpPageOpen() && ! w->padKeyboard, "page ARP : Pad mode, comme avant");
    w->nrScreenButton ("screen_4");
    ft::wait (60);
    ft::check (w->arpStepsOpen() && w->padKeyboard && ! w->padChords, "page STEPS : KEYBOARD");
    ft::check (w->state.groupPads[0].mode == 0, "le mode du groupe reste Pad mode");
    w->saveKeySettings();
    ft::check (w->state.groupPads[0].mode == 0, "meme apres un reglage de gamme");
    const auto before = w->state.soundArp[(size_t) si3].pattern;
    fake.clear();
    maschinePad (*w, 3, true);
    ft::check (fake.hits (3).size() == 1, QString ("pad 3 : le son 3 joue une note (%1)").arg (fake.hits (3).size()));
    ft::check (w->keyboardView->heldNotes().contains (w->padNote (3)), "la note du pad 3");
    maschinePad (*w, 3, false);
    ft::check (w->state.soundArp[(size_t) si3].pattern == before, "aucun pas ne change");
    ft::check (w->state.sound == 3, "le son choisi reste");
    ft::check (w->keyboardView->heldNotes().isEmpty(), "note relachee");
    maschinePad (*w, 5, true);                       // tenu en quittant la page
    w->nrScreenButton ("screen_2");                  // < ARP
    ft::wait (60);
    ft::check (w->nrPage == 1 && ! w->padKeyboard, "< ARP : Pad mode revient");
    maschinePad (*w, 5, false);
    ft::check (w->keyboardView->heldNotes().isEmpty(), "la note tenue en quittant s'arrete au relachement");
    w->nrScreenButton ("screen_4");
    ft::wait (40);
    ft::check (w->padKeyboard, "STEPS encore : KEYBOARD");
    w->arpMenuButton();
    ft::wait (40);
    ft::check (! w->noteRepeat->menu && ! w->padKeyboard, "menu ferme : Pad mode");
    toSteps();
    w->setMaschineMode (MainWindow::ModePattern);
    ft::wait (40);
    ft::check (! w->padKeyboard, "un autre mode (PATTERN) ferme la page : Pad mode");
    w->setMaschineMode (MainWindow::ModeNone);

    ft::section ("2. Deja en KEYBOARD ou CHORDS : rien ne change ; un choix fait a la main reste");
    w->setPadKeyboard (true);
    toSteps();
    w->arpMenuButton();
    ft::wait (40);
    ft::check (w->padKeyboard && w->state.groupPads[0].mode == 1, "KEYBOARD avant : KEYBOARD apres");
    w->setPadKeyboard (false);
    toSteps();
    ft::press (*w, "chords");
    ft::check (w->padChords, "CHORDS sur la page STEPS");
    fake.clear();
    maschinePad (*w, 1, true);
    ft::check (fake.hits (3).size() >= 2, QString ("un pad joue un accord (%1 notes)").arg (fake.hits (3).size()));
    maschinePad (*w, 1, false);
    w->arpMenuButton();
    ft::wait (40);
    ft::check (w->padChords && w->state.groupPads[0].mode == 2, "page fermee : CHORDS reste (choisi a la main)");
    w->setPadKeyboard (false);
    toSteps();
    w->selectGroup (1);
    ft::wait (40);
    ft::check (w->padKeyboard && w->state.groupPads[1].mode == 0, "autre groupe, page ouverte : KEYBOARD aussi, sans l'enregistrer");
    w->selectGroup (0);
    ft::wait (40);
    w->selectSound (3);

    ft::section ("3. Bouton 1 (STEPS) tenu : les pads sont les pas ; lumieres");
    w->nrStep = 0;
    const auto notes = padLights (*w);
    w->onMaschineButton ("screen_1", true);
    const auto steps = padLights (*w);
    ft::check (w->nrPickHeld && notes != steps, "lumieres : les notes, puis les pas");
    fake.clear();
    maschinePad (*w, 7, true);
    maschinePad (*w, 7, false);
    ft::check (fake.hits (3).empty(), "aucune note");
    ft::check (w->nrStep == 6 && ! w->state.soundArp[(size_t) si3].pattern.steps[6].on, "pas 7 choisi et eteint");
    maschinePad (*w, 7, true);
    w->soundKnob (1, 16);                            // pad tenu + encodeur : on regle, on n'inverse pas
    maschinePad (*w, 7, false);
    ft::check (! w->state.soundArp[(size_t) si3].pattern.steps[6].on, "pad tenu + encodeur : le pas n'est pas inverse");
    maschinePad (*w, 7, true);
    w->onMaschineButton ("screen_1", false);         // bouton relache avant le pad
    maschinePad (*w, 7, false);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[6].on && fake.hits (3).empty(), "bouton relache avant le pad : le pas, aucune note");
    ft::check (padLights (*w) == notes, "relache : les notes reviennent");
    w->soundKnob (1, -16);
    ft::check (w->state.soundArp[(size_t) si3].pattern.steps[6].velocity == before.steps[6].velocity, "encodeur sans tenir de pad : le pas choisi");
    {                                                // Shift + pads 13-16 : tonique et octave, comme en KEYBOARD
        const auto pattern = w->state.soundArp[(size_t) si3].pattern;
        const int octave = w->state.octave;
        ft::shift (*w, true);
        ft::check (w->shiftLabel (14) == "ROOT +" && w->shiftLabel (16) == "OCT +" && w->shiftLabel (9).isEmpty(), "Shift : ROOT, OCT sur 13-16, rien sur 9");
        fake.clear();
        maschinePad (*w, 14, true);
        maschinePad (*w, 14, false);
        maschinePad (*w, 16, true);
        maschinePad (*w, 16, false);
        ft::check (w->keySettings.root == 1 && w->state.octave == octave + 1, "Shift + 14 : C#, Shift + 16 : une octave de plus");
        maschinePad (*w, 13, true);
        maschinePad (*w, 13, false);
        maschinePad (*w, 15, true);
        maschinePad (*w, 15, false);
        ft::shift (*w, false);
        ft::check (w->keySettings.root == 0 && w->state.octave == octave, "Shift + 13, 15 : comme avant");
        ft::check (fake.hits (3).empty() && w->state.soundArp[(size_t) si3].pattern == pattern, "aucune note, aucun pas change");
        ft::check (w->state.groupPads[0].mode == 0, "le mode du groupe reste Pad mode");
    }
    w->nrScreenButton ("screen_2");                  // page ARP, Pad mode : pareil, Arp sur ON ou OFF
    ft::wait (40);
    for (const bool on : { false, true })
    {
        w->setSoundArp (si3, on);
        const int octave = w->state.octave;
        ft::shift (*w, true);
        fake.clear();
        ft::check (! w->padKeyboard && w->shiftLabel (13) == "ROOT -" && w->shiftLabel (5).isEmpty(), "page ARP : ROOT, OCT affiches");
        maschinePad (*w, 14, true);
        maschinePad (*w, 14, false);
        maschinePad (*w, 16, true);
        maschinePad (*w, 16, false);
        const bool moved = w->keySettings.root == 1 && w->state.octave == octave + 1;
        maschinePad (*w, 13, true);
        maschinePad (*w, 13, false);
        maschinePad (*w, 15, true);
        maschinePad (*w, 15, false);
        ft::shift (*w, false);
        ft::check (moved && w->keySettings.root == 0 && w->state.octave == octave && fake.hits (14).empty() && fake.hits (16).empty(),
                   QString ("page ARP, Arp %1 : tonique et octave + puis -, aucun son").arg (on ? "ON" : "OFF"));
    }
    w->setSoundArp (si3, false);
    w->nrScreenButton ("screen_4");
    ft::wait (40);
    w->stepMode = true;                              // STEP allume : la page STEPS passe devant
    fake.clear();
    maschinePad (*w, 2, true);
    maschinePad (*w, 2, false);
    ft::check (fake.hits (3).size() == 1, "STEP allume, page STEPS : le pad joue");
    w->stepMode = false;
    ft::screens (*w).save ("c1_steps.png");
    w->arpMenuButton();
    ft::wait (40);

    ft::section ("4. KEYBOARD : le clavier dessine");
    w->setPadKeyboard (true);
    w->keysListUntil = 0;
    QImage img = ft::screens (*w);
    ft::check (w->rightKeysOn() && whiteKey (img, 0) == kUnlit && whiteKey (img, 20) == kUnlit, "3 octaves, rien d'allume");
    w->playKey (c3, 127, true, false);
    w->playKey (c3 + 4, 30, true, false);
    w->playKey (c3 + 6, 127, true, false);
    img = ft::screens (*w);
    img.save ("c1_keyboard.png");
    ft::check (whiteKey (img, 0) == session::groupColor (0), "C fort : couleur du groupe");
    ft::check (whiteKey (img, 2) != kUnlit && light (whiteKey (img, 2)) < light (whiteKey (img, 0)), "E doux : moins vif");
    ft::check (whiteKey (img, 1) == kUnlit, "D : eteint");
    ft::check (light (blackKey (img, 3)) > light (blackKey (img, 0)) + 100, "F# (noire) allumee, C# non");
    for (int n : { c3, c3 + 4, c3 + 6 })
        w->playKey (n, 0, false, false);
    ft::check (whiteKey (ft::screens (*w), 0) == kUnlit, "relache : eteint");
    w->playKey (c3, 100, true, false);
    w->playKey (c3 + 4, 100, true, false);
    w->playKey (c3 + 7, 100, true, false);
    QList<int> named;
    w->keyLights (&named);
    std::sort (named.begin(), named.end());
    ft::check (named == QList<int> ({ c3, c3 + 4, c3 + 7 }), "au-dessus : " + music::chordName (named));
    w->playKey (c3 - 5, 100, true, false);           // sous les 3 octaves : fleche <
    ft::screens (*w).save ("c1_chord.png");
    for (int n : { c3, c3 + 4, c3 + 7, c3 - 5 })
        w->playKey (n, 0, false, false);
    w->keyboardView->flash (c3 + 12, 300);           // note du pattern
    ft::check (whiteKey (ft::screens (*w), 7) != kUnlit, "note du pattern : allumee");
    ft::wait (500);
    ft::check (whiteKey (ft::screens (*w), 7) == kUnlit, "puis eteinte");

    ft::section ("5. Encodeur 5-8 : la liste, puis le clavier apres 2 s");
    w->knobAcc.fill (0);
    w->soundKnob (5, 3);
    ft::check (w->keysTickKey() == "list" && w->keySettings.root == 0, "des que l'encodeur bouge : la liste (sans changer la tonique)");
    ft::check (whiteKey (ft::screens (*w), 4) != kUnlit, "plus de clavier");
    ft::screens (*w).save ("c1_list.png");
    ft::wait (1500);
    w->soundKnob (6, 3);
    ft::wait (1000);
    ft::check (w->keysTickKey() == "list", "un autre encodeur : 2 s de plus");
    ft::wait (1200);
    ft::check (w->keysTickKey() != "list" && whiteKey (ft::screens (*w), 4) == kUnlit, "2 s apres : le clavier");
    w->knobAcc.fill (0);

    ft::section ("6. Arp : accord tenu doux, note qui sonne vive ; redessins limites");
    w->setPadKeyboard (false);
    w->setSoundArp (si3, true);
    toSteps();
    maschinePad (*w, 1, true);
    maschinePad (*w, 5, true);
    int sounding = 0;
    bool soft = false;
    const int refreshes0 = w->keysRefreshes;
    for (int k = 0; k < 40; ++k)
    {
        w->keysTick();
        int on = 0;
        for (const auto& l : w->keyLights())
        {
            on += l.force > 0 && l.sounding;
            soft = soft || (l.force > 0 && ! l.sounding);
        }
        sounding += on > 0;
        if (k == 5)
            ft::screens (*w).save ("c1_arp.png");
        ft::wait (25);
    }
    ft::check (sounding > 15 && soft, QString ("notes de l'Arp vives (%1 fois sur 40), accord tenu doux").arg (sounding));
    const int refreshes = w->keysRefreshes - refreshes0;
    ft::check (refreshes > 4 && refreshes <= 26, QString ("1 s d'Arp : %1 redessins (25 au plus)").arg (refreshes));
    maschinePad (*w, 1, false);
    maschinePad (*w, 5, false);
    ft::wait (300);
    w->keysTick();
    const int still = w->keysRefreshes;
    for (int k = 0; k < 10; ++k)
        w->keysTick();
    ft::check (w->keysRefreshes == still, "rien ne joue : aucun redessin");
    w->nrScreenButton ("screen_2");                  // page ARP, Pad mode
    ft::wait (40);
    ft::check (! w->padKeyboard && w->rightKeysOn(), "page ARP en Pad mode : le clavier aussi");
    ft::screens (*w).save ("c1_arp_page.png");
    w->arpMenuButton();
    w->setSoundArp (si3, false);
    ft::wait (40);
    ft::check (! w->rightKeysOn(), "Pad mode, menu ferme : l'ecran droit d'avant");

    ft::section ("7. Envoi par bouts de 32 lignes : l'image complete arrive, un bout a la fois");
    {
        using namespace fuzzy::control;
        Mk3Display d;
        w->setPadKeyboard (true);
        w->paintKeysRight (d.screen (1), session::groupColor (0));
        d.screen (0).fillRect (0, 100, 480, 50, kWhite);
        int parts = 0, rows = 0, biggest = 0, right = 0;
        auto write = [&] (const uint8_t* p, int size)
        {
            ++parts;
            right += p[2];
            const int h = p[14] * 256 + p[15];
            rows += h;
            biggest = std::max (biggest, size);
            return true;
        };
        while (d.sendPart (write, 32) > 0 && parts < 100) {}
        ft::check (rows >= 260 && rows <= 272 + 50, QString ("%1 lignes en %2 bouts").arg (rows).arg (parts));
        ft::check (biggest <= 32 * 960 + 64, QString ("un bout : %1 Ko au plus").arg (biggest / 1024.0, 0, 'f', 1));
        ft::check (right > 0 && right < parts, "les deux ecrans chacun leur tour");
        ft::check (d.sendPart (write, 32) == 0, "puis plus rien a envoyer");
        parts = rows = 0;
        w->playKey (c3, 100, true, false);
        w->paintKeysRight (d.screen (1), session::groupColor (0));
        while (d.sendPart (write, 32) > 0 && parts < 100) {}
        ft::check (rows > 100 && rows < 180, QString ("une touche : %1 lignes, %2 bouts").arg (rows).arg (parts));
        w->playKey (c3, 0, false, false);
        w->paintKeysRight (d.screen (1), session::groupColor (0));
        ft::check (d.sendPart ([] (const uint8_t*, int) { return false; }, 32) == -1, "erreur USB : -1");
        parts = 0;
        ft::check (d.sendPart (write, 32) > 0, "et le bout est renvoye ensuite");
        QElapsedTimer t;
        t.start();
        for (int k = 0; k < 100; ++k)
            w->paintKeysRight (d.screen (1), session::groupColor (0));
        const double ms = t.nsecsElapsed() / 1e8;
        ft::check (ms < 5.0, QString ("dessin du clavier : %1 ms").arg (ms, 0, 'f', 2));
    }
    return ft::finish ("c1_steps_keys_test");
})
