// RC5a1 (18/12) : legendes des boutons dans le bandeau des ecrans de la Maschine (FILE, PATTERN, SCENE, NOTES,
// MIXER), comme le pilote et le menu REPEAT ; le titre prend les places libres, le reste va sur la ligne dessous
#include "harness.h"
#include "maschine_draw.h"

FT_TEST_MAIN ("rc5a1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const QColor acc (235, 35, 25);

    ft::section ("1. Le bandeau");
    {
        fc::Canvas c;
        const auto fit = maschinedraw::bar (c, "MASTER 100", "page 1/2 < >", { "", "", "SOUNDS", "" }, 0, acc);
        ft::check (fit.title && fit.right, "titre et texte de droite dans le bandeau");
        ft::check (c.at (250, 12) != rgb (acc) && c.at (250, 1) == rgb (acc), "legende 3 : une case dans le bandeau");
        ft::check (c.at (250, 38) == fc::kBlack, "plus rien sous le bandeau");
        const auto full = maschinedraw::bar (c, "NOTES", "A Aeolian  96 BPM", { "PROJECT", "SCENE", "PATTERN", "CLOSE" }, 4, acc);   // 3e active
        ft::check (! full.title && ! full.right, "4 legendes : titre et droite pour la ligne dessous");
        ft::check (c.at (250, 12) == fc::kWhite, "legende active : blanche");
        const auto two = maschinedraw::bar (c, "SCENE 01 INTRO", "STOPPED", { "LOCK", "", "", "NAME" }, 0, acc);
        ft::check (two.title && ! two.right, "SCENE : titre entre LOCK et NAME, l'etat dessous");
    }

    ft::section ("2. Images");
    ft::press (*w, "file");
    ft::wait (50);
    ft::screens (*w).save ("rc5a1_file.png");
    ft::press (*w, "file");
    ft::press (*w, "mixer");
    ft::wait (50);
    ft::screens (*w).save ("rc5a1_mixer.png");
    ft::press (*w, "mixer");
    ft::check (w->maschineMode == MainWindow::ModeNone, "fin");
})
