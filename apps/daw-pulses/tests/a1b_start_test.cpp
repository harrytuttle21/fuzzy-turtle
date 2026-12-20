// A1b (20/12) : plantage au demarrage sur le Mac M2. Sur macOS, la recherche de la Maschine (hidapi) fait tourner la
// boucle d'evenements : pendant le constructeur, la mise en place des panneaux partait avant show() et Qt plantait.
// Maintenant : la Maschine est cherchee apres l'affichage, et la mise en place attend la fenetre affichee.
// (Le plantage lui-meme ne se reproduit pas sous Linux / Qt 6.4 : on verifie l'ordre des etapes.)
#include "harness.h"

#include <QDockWidget>

FT_TEST_MAIN ("a1b_start_test", {
    ft::FakeEngine fake;
    ft::resetSettings();
    Options o;
    o.maschine = true;                               // la recherche est demandee (aucune Maschine ici : elle echoue)
    o.engine = false;

    ft::section ("1. Pendant le constructeur : la Maschine n'est pas encore cherchee");
    auto w = std::make_unique<MainWindow> (o);
    ft::check (w->maschine->status().isEmpty(), "pas de recherche dans le constructeur (avant : \"" + w->maschine->status() + "\")");
    ft::check (w->maschineText == "Looking for the controller...", "Settings > Hardware : \"Looking for the controller...\"");

    ft::section ("2. Des evenements traites avant show() (comme hid_enumerate sur macOS) : pas de mise en place");
    QCoreApplication::processEvents();
    ft::check (! w->initialLayoutDone, "fenetre pas affichee : la mise en place attend");

    ft::section ("3. Apres show() : mise en place des panneaux, puis recherche de la Maschine");
    w->engine->process.start ("sleep", { "600" });
    w->engine->process.waitForStarted (2000);
    w->resize (1625, 980);
    w->show();
    ft::wait (400);
    ft::check (w->initialLayoutDone, "mise en place faite");
    ft::check (! w->maschine->status().isEmpty() && w->maschineText == w->maschine->status(),
               "la Maschine a ete cherchee : " + w->maschine->status());
    ft::check (w->drumsDock && w->trackerDock && ! w->trackerDock->isFloating(), "onglets en place (Tracker, Drums)");
    ft::screens (*w);                                // les ecrans se dessinent

    return ft::finish ("a1b_start_test");
})
