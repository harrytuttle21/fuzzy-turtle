// RC5f (19/12) : vumetres sur les ecrans MIXER de la Maschine (choix 1a, 2a, 3a, 4a) : 12 cases sous le nom de
// chaque voie, a la meme hauteur ; master dans le bandeau de l'ecran droit ; aussi en PAN, rien en FX.
#include "harness.h"

namespace
{
bool green (QRgb c) { return qGreen (c) > 150 && qRed (c) < 120; }
bool yellow (QRgb c) { return qRed (c) > 200 && qGreen (c) > 160 && qBlue (c) < 100; }
bool red (QRgb c) { return qRed (c) > 200 && qGreen (c) < 100; }
bool dark (QRgb c) { return qRed (c) < 50 && qGreen (c) < 50 && qBlue (c) < 60; }
// case k de la voie ch (0-7) ; la voie 4-7 est sur l'ecran droit (a 488 px dans l'image des 2 ecrans)
QRgb block (const QImage& img, int ch, int k) { return img.pixel ((ch / 4) * 488 + (ch % 4) * 120 + 12 + k * 8 + 3, 52); }
QRgb masterBlock (const QImage& img, int k) { return img.pixel (488 + 6 + k * 9 + 4, 24); }
QString hex (QRgb c) { return QColor (c).name(); }
}

FT_TEST_MAIN ("rc5f_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const qint64 t0 = QDateTime::currentMSecsSinceEpoch();

    ft::section ("1. MIXER des groupes : 12 cases par voie, couleurs");
    ft::press (*w, "mixer");
    w->mixShowGroups = 1;
    ft::check (w->maschineMode == MainWindow::ModeMixer && w->mixerGroups(), "mode MIXER, les groupes");
    std::array<float, 17> p {};
    p[0] = 0.52f;                                    // A : -5,7 dB
    p[16] = 0.26f;                                   // master : -11,7 dB
    emit w->engine->meters (p);
    ft::check (w->meterBlocksOf (0) == 10 && w->meterBlocksOf (1) == 0 && w->meterBlocksOf (16) == 8,
               QString ("cases : A %1, B %2, master %3").arg (w->meterBlocksOf (0)).arg (w->meterBlocksOf (1)).arg (w->meterBlocksOf (16)));
    QImage img = ft::screens (*w);
    img.save ("rc5f_mixer.png");
    ft::check (green (block (img, 0, 0)) && green (block (img, 0, 7)), "A : cases 1-8 vertes : " + hex (block (img, 0, 7)));
    ft::check (yellow (block (img, 0, 8)) && yellow (block (img, 0, 9)), "A : cases 9-10 jaunes : " + hex (block (img, 0, 9)));
    ft::check (dark (block (img, 0, 10)) && dark (block (img, 0, 11)), "A : cases 11-12 eteintes : " + hex (block (img, 0, 10)));
    ft::check (dark (block (img, 1, 0)), "B (silence) : eteint : " + hex (block (img, 1, 0)));
    ft::check (green (masterBlock (img, 7)) && dark (masterBlock (img, 8)), "master dans le bandeau : 8 cases : " + hex (masterBlock (img, 7)));
    ft::check (QColor (img.pixel (60, 210 - 150 * 100 / 127)).lightness() > 200, "repere 100 du fader (fader decale de 6 px)");

    ft::section ("2. Descente douce, et rien n'est renvoye si aucune case ne change");
    w->meterTick (t0);
    const int r = w->meterRefreshes;
    w->meterTick (t0);
    ft::check (w->meterRefreshes == r, "rien de change : l'ecran n'est pas renvoye");
    w->meterTick (t0 + 1000);                        // 1 s plus tard : -24 dB
    ft::check (w->meterBlocksOf (0) == 3, "A apres 1 s de silence (-30 dB) : 3 cases : " + QString::number (w->meterBlocksOf (0)));
    ft::check (w->meterRefreshes == r + 1, "une case a change : renvoye une fois");
    w->meterTick (t0 + 4000);
    ft::check (w->meterBlocksOf (0) == 0 && w->meterBlocksOf (16) == 0, "puis tout s'eteint");

    ft::section ("3. Saturation : la derniere case rouge reste 1 s");
    p = {};
    p[2] = 1.3f;                                     // C sature
    emit w->engine->meters (p);
    bool clip = false;
    ft::check (w->meterBlocksOf (2, &clip) == 12 && clip, "C : 12 cases, saturation");
    w->meterTick (t0 + 4500);
    w->meterTick (t0 + 6000);                        // 1,5 s : -36 dB, plus que 6 cases
    img = ft::screens (*w);
    ft::check (red (block (img, 2, 11)), "la case rouge reste (saturation de moins d'1 s) : " + hex (block (img, 2, 11)));
    w->meterClipUntil[2] = 0;
    img = ft::screens (*w);
    ft::check (dark (block (img, 2, 11)) && dark (block (img, 2, 10)), "apres 1 s : eteinte : " + hex (block (img, 2, 11)));

    ft::section ("4. MIXER des sons, page 2, voie 5 = MASTER");
    w->mixShowGroups = 0;
    std::vector<float> s (256, 0.0f);
    s[(size_t) (w->state.group * 16 + 2)] = 0.5f;    // son 3 du groupe choisi
    s[(size_t) (w->state.group * 16 + 9)] = 0.5f;    // son 10
    emit w->engine->soundMeters (s);
    img = ft::screens (*w);
    ft::check (green (block (img, 2, 0)) && dark (block (img, 0, 0)), "son 3 sur la voie 3 (son 1 eteint)");
    ft::press (*w, "nav_next");
    img = ft::screens (*w);
    ft::check (w->mixPage == 1 && green (block (img, 1, 0)), "page 2 : son 10 sur la voie 2");
    ft::press (*w, "nav_prev");
    p = {};
    p[16] = 0.52f;
    emit w->engine->meters (p);
    w->mixMaster = true;
    ft::check (w->meterSource (4) == 16 && w->meterBlocksOf (w->meterSource (4)) == 10, "voie 5 = MASTER : le niveau du master");
    w->mixMaster = false;

    ft::section ("5. PAN : vumetres aussi ; FX : aucun");
    ft::press (*w, "screen_4");
    img = ft::screens (*w);
    ft::check (w->mixPan && green (block (img, 2, 0)), "PAN : vumetre de la voie 3");
    img.save ("rc5f_pan.png");
    ft::press (*w, "screen_4");
    ft::press (*w, "screen_2");
    ft::check (w->mixFx && w->meterKey().isEmpty(), "FX : pas de vumetre a suivre");
    img = ft::screens (*w);
    ft::check (! green (block (img, 2, 0)), "FX : rien dessine a cet endroit");
    ft::press (*w, "screen_2");
    ft::press (*w, "mixer");
    ft::check (w->maschineMode != MainWindow::ModeMixer && w->meterKey().isEmpty(), "MIXER ferme : pas de vumetre a suivre");

    ft::section ("6. Seules les lignes du vumetre changent (moins de donnees vers la Maschine)");
    ft::press (*w, "mixer");
    w->mixShowGroups = 1;
    for (float& l : w->meterLevel) l = 0;
    std::fill (w->meterClipUntil.begin(), w->meterClipUntil.end(), 0);
    fuzzy::control::Canvas a1, b1, a2, b2;
    w->mainScreenPainter (a1, b1);
    p = {};
    for (int g = 0; g < 8; ++g) p[(size_t) g] = 0.7f;
    p[16] = 0.7f;
    emit w->engine->meters (p);
    w->mainScreenPainter (a2, b2);
    const auto l = fuzzy::control::changedArea (a1, a2), rr = fuzzy::control::changedArea (b1, b2);
    ft::check (l.y == 50 && l.h == 6, QString ("ecran gauche : lignes %1 a %2").arg (l.y).arg (l.y + l.h - 1));
    ft::check (rr.y == 23 && rr.y + rr.h - 1 == 55, QString ("ecran droit : lignes %1 a %2 (master + voies)").arg (rr.y).arg (rr.y + rr.h - 1));
})
