// Fuzzy VJing Player — melanger des videos en direct. Licence : GPLv3.
//   [FICHIERS]             range ces videos dans les places vides, ou ouvre ce projet .fuzzy
//   --screenshot FICHIER   enregistre une image de la fenetre puis quitte
#include "style.h"
#include "version.h"
#include "vj_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileOpenEvent>
#include <QIcon>
#include <QTimer>

class App : public QApplication
{
public:
    using QApplication::QApplication;
    VjWindow* window = nullptr;
    QStringList early;                                // « Ouvrir avec » arrive parfois avant la fenetre
    bool event (QEvent* e) override
    {
        if (e->type() != QEvent::FileOpen) return QApplication::event (e);
        const QString file = static_cast<QFileOpenEvent*> (e)->file();
        if (window != nullptr) QTimer::singleShot (0, window, [this, file] { window->openFiles ({ file }); });
        else early << file;
        return true;
    }
};

int main (int argc, char** argv)
{
    App app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy VJing Player");
    QApplication::setApplicationVersion (vjVersion());
    QApplication::setWindowIcon (QIcon (":/icons/vjing.png"));
    app.setStyleSheet (vj::style());

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument ("files", "Videos to add, or a .fuzzy project to open.", "[files...]");
    parser.addOption ({ "screenshot", "Save a picture of the window, then quit.", "file" });
    parser.process (app);

    VjWindow window;
    app.window = &window;
    window.show();
    if (const QStringList files = parser.positionalArguments() + app.early; ! files.isEmpty())
        QTimer::singleShot (0, &window, [&window, files] { window.openFiles (files); });
    if (parser.isSet ("screenshot"))
        QTimer::singleShot (2000, &window, [&] { window.grab().save (parser.value ("screenshot")); window.close(); });
    const int code = app.exec();
    app.window = nullptr;
    return code;
}
