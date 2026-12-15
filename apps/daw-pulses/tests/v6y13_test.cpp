// V6y13 (15/12) : couleur par pad (clic droit > Pad Color) : ecran, Maschine (lumieres et ecran), projet,
// annulation ; la couleur suit le son (copier, deplacer, echanger, groupe, export).
#include "harness.h"

namespace fc = fuzzy::control;

FT_TEST_MAIN ("v6y13_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    const QColor red = session::kGroupColors[0];
    const QColor blue = session::kGroupColors[4];
    const auto at = [&] (int g, int p) -> QColor& { return st.soundColor[(size_t) session::State::index (g, p)]; };
    w->selectGroup (2);                              // groupe C (jaune)
    ft::giveInstruments (*w, 2);
    w->selectSound (16);
    const auto light = [&] (int p)                   // teinte de la lumiere du pad (-1 : eteint)
    {
        fc::Mk3Lights l;
        w->maschine->paintLights (l);
        const int v = l.padFrame()[1 + (size_t) fc::padLightSlot (p)];
        return v == 0 ? -1 : (v - 4) / 4;
    };
    const auto fill = [&] (int p)                    // couleur du pad a l'ecran (teinte)
    {
        const QRectF r = w->pads->padRect (p);
        return w->pads->grab().toImage().pixelColor (QPoint ((int) r.left() + 12, (int) r.bottom() - 6) * w->pads->devicePixelRatio()).hsvHue();
    };

    ft::section ("1. Menu et affichage");
    ft::check (light (1) == session::groupHue (2) && light (5) == session::groupHue (2), "au depart : couleur du groupe");
    QMenu menu;
    w->fillColorMenu (&menu, { 1, 2 });
    QStringList texts;
    for (QAction* a : menu.actions())
        if (! a->isSeparator())
            texts << a->text();
    ft::check (texts.size() == 10 && texts.first() == QString::fromUtf8 ("✓ Group Color") && texts.last() == "Other Color...", texts.join (" | "));
    for (QAction* a : menu.actions())
        if (a->text() == "Red")
            a->trigger();
    ft::check (at (2, 1) == red && at (2, 2) == red && ! at (2, 3).isValid(), "rouge sur les pads 1 et 2");
    ft::check (light (1) == 1 && light (2) == 1 && light (3) == session::groupHue (2), "Maschine : pads 1 et 2 rouges");
    ft::wait (50);
    ft::check (std::abs (fill (1) - red.hsvHue()) <= 3 && std::abs (fill (3) - session::groupColor (2).hsvHue()) <= 3,
               QString ("ecran : pad 1 rouge, pad 3 jaune (%1, %2)").arg (fill (1)).arg (fill (3)));
    w->setPadColors (2, { 5, 6 }, blue);
    w->setPadColors (2, { 9 }, QColor (0, 220, 110));
    w->selectSound (1);
    ft::screens (*w).save ("v6y13_maschine.png");
    w->grab().save ("v6y13_window.png");
    ft::check (light (9) == 7, "autre couleur (vert) : lumiere verte");
    ft::check (session::soundHueOf (QColor (200, 200, 205)) == fc::kWhiteHue, "gris : lumiere blanche");
    for (int k = 0; k < 8; ++k)
        ft::check (session::soundHueOf (session::kGroupColors[(size_t) k]) == session::kGroupHues[(size_t) k], QString ("couleur %1 : lumiere du groupe").arg (k + 1));

    ft::section ("2. Modes");
    w->setPadKeyboard (true);
    ft::check (light (1) == session::groupHue (2), "KEYBOARD : couleur du groupe (les pads sont des notes)");
    w->setPadKeyboard (false);
    st.spLatched[(size_t) session::State::index (2, 1)] = true;
    ft::check (light (1) == 7, "Loop SP en marche : reste vert");
    st.spLatched[(size_t) session::State::index (2, 1)] = false;
    st.soundMute[(size_t) session::State::index (2, 2)] = true;
    ft::check (light (2) == -1, "son coupe : eteint");
    st.soundMute[(size_t) session::State::index (2, 2)] = false;

    ft::section ("3. La couleur suit le son");
    w->transferSound (2, 1, 2, 12, MainWindow::Transfer::Copy);
    ft::check (at (2, 12) == red && at (2, 1) == red, "copier");
    w->transferSound (2, 5, 2, 13, MainWindow::Transfer::Move);
    ft::check (at (2, 13) == blue && ! at (2, 5).isValid(), "deplacer : l'ancien pad reprend la couleur du groupe");
    w->undo (false);
    ft::check (at (2, 5) == blue && ! at (2, 13).isValid(), "annuler");
    w->transferSound (2, 1, 2, 6, MainWindow::Transfer::Swap);
    ft::check (at (2, 1) == blue && at (2, 6) == red, "echanger");
    w->undo (false);
    w->transferGroup (2, 3, MainWindow::Transfer::Copy);
    ft::check (at (3, 1) == red && at (3, 5) == blue, "copier le groupe");
    w->setPadColors (2, { 1 }, QColor());
    ft::check (! at (2, 1).isValid(), "Group Color : couleur du groupe");
    w->undo (false);
    ft::check (at (2, 1) == red, "annuler la couleur");

    ft::section ("4. Projet et export");
    QTemporaryDir dir;
    w->project.fromApp (w->sequencer, st, 120);
    QString error;
    w->project.name = "COUL";
    ft::check (w->project.save (dir.path(), error), "enregistre " + error);
    w->selectGroup (2);
    ft::check (w->exportGroupTo (dir.path() + "/C.fzgroup", false), "groupe exporte");
    QFile pf (dir.path() + "/COUL.fuzzy/project.json");
    pf.open (QIODevice::ReadOnly);
    const QJsonObject sounds = QJsonDocument::fromJson (pf.readAll()).object()["groups"].toObject()["C"].toObject()["sounds"].toObject();
    ft::check (sounds["1"].toObject()["color"].toString() == red.name() && ! sounds["3"].toObject().contains ("color"), "cle color seulement pour les pads colores");
    pf.close();
    st.resetSounds();
    ft::check (! at (2, 1).isValid(), "nouveau projet : sans couleur");
    ft::check (w->openProjectFile (dir.path() + "/COUL.fuzzy/project.json", true) && at (2, 1) == red && at (2, 5) == blue && ! at (2, 3).isValid(), "relu");
    ft::check (! w->project.modified (w->sequencer, st, w->bpmBox->value()), "pas modifie juste apres l'ouverture");
    w->selectGroup (6);
    QFile gf (dir.path() + "/C.fzgroup");
    gf.open (QIODevice::ReadOnly);
    w->importGroupFrom (dir.path() + "/C.fzgroup", QJsonDocument::fromJson (gf.readAll()).object());
    ft::check (at (6, 1) == red && at (6, 5) == blue, "groupe importe : couleurs relues");
    ft::check (! session::colorFrom ("rouge").isValid() && ! session::colorFrom ("").isValid(), "couleur illisible : ignoree");
})
