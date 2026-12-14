// V6y8 (15/12) : barre de la vue Scenes : « Alternative View » devient « Advanced View », List passe a
// la fin et n'apparait qu'en Advanced View (les autres boutons se decalent a gauche) ;
// correction : LOOP (boucle Loop SP qui tourne) restait affiche sur les memes pads d'un autre groupe.
#include "harness.h"

static QPushButton* button (QWidget* in, const QString& text)
{
    for (auto* b : in->findChildren<QPushButton*>())
        if (b->text() == text || b->text().endsWith (" " + text))
            return b;
    return nullptr;
}

FT_TEST_MAIN ("v6y8_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    w->resize (1400, 900);
    w->show();
    w->showLeftTab (6);                              // Scenes
    ft::wait (200);

    ft::section ("Barre des Scenes");
    QWidget* panel = w->sceneLockBtn->parentWidget();
    auto* lock = w->sceneLockBtn;
    auto* store = button (panel, "Store playing as new scene");
    auto* alt = w->sceneAltBtn;
    auto* rotate = button (panel, "Rotate");
    auto* palette = button (panel, "Palette");
    auto* list = button (panel, "List");
    ft::check (store && rotate && palette && list, "boutons trouves");
    if (! (store && rotate && palette && list))
        return ft::finish ("v6y8_test");
    ft::check (alt->text() == "Advanced View", "nom : " + alt->text() + " (avant : Alternative View)");
    auto shot = [&] (const char* file)
    {
        ft::wait (100);
        panel->grab (QRect (0, 0, panel->width(), lock->geometry().bottom() + 8)).save (file);
    };
    alt->setChecked (false);                         // Grid
    ft::wait (100);
    ft::check (! list->isVisible(), "Grid : List cache (avant : visible mais sans effet)");
    ft::check (store->x() - lock->geometry().right() < 30, QString ("Grid : Store juste apres Lock (%1 px)")
               .arg (store->x() - lock->geometry().right()));
    ft::check (alt->x() > store->x(), "Grid : Advanced View apres Store");
    shot ("v6y8_scenes_bar_grid.png");
    alt->setChecked (true);                          // Advanced View
    ft::wait (100);
    ft::check (list->isVisible() && list->isEnabled(), "Advanced : List visible et actif");
    ft::check (lock->x() < store->x() && store->x() < alt->x() && alt->x() < rotate->x()
               && rotate->x() < palette->x() && palette->x() < list->x(),
               "ordre : Lock, Store, Advanced View, Rotate, Palette, List");
    shot ("v6y8_scenes_bar_advanced.png");
    alt->setChecked (false);

    ft::section ("LOOP (Loop SP) : seulement sur le groupe ou la boucle tourne");
    w->selectGroup (1);                              // B : pad 5 en boucle Loop SP
    st.playMode[(size_t) st.index (1, 5)] = session::State::LoopSP;
    st.spLatched[(size_t) st.index (1, 5)] = true;
    w->refreshSpLoops();
    ft::check (w->pads->latched[4], "B : pad 5 affiche LOOP");
    w->selectGroup (0);
    ft::check (! w->pads->latched[4], "A : pad 5 sans LOOP (avant : LOOP reste affiche)");
    w->selectGroup (1);
    ft::check (w->pads->latched[4], "retour sur B : LOOP");
    ft::check (st.spLatched[(size_t) st.index (1, 5)], "la boucle de B tourne toujours");

    return ft::finish ("v6y8_test");
})
