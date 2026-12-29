// Fuzzy Hub — le tableau de bord de la suite : ouvre les applis Fuzzy. Licence : GPLv3.
//   --screenshot FICHIER   enregistre une image de la fenetre puis quitte
#include "hub_window.h"
#include "version.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <fuzzy/theme.h>

int main (int argc, char** argv)
{
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy Hub");
    QApplication::setApplicationVersion (hubVersion());
    QApplication::setWindowIcon (QIcon (":/icons/hub.png"));
    app.setStyleSheet (fuzzy::theme::sheet());

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption ({ "screenshot", "Save a picture of the window, then quit.", "file" });
    parser.process (app);

    HubWindow window;
    window.QWidget::show();
    if (parser.isSet ("screenshot"))
        QTimer::singleShot (600, &window, [&] { window.grab().save (parser.value ("screenshot")); window.close(); });
    return app.exec();
}
