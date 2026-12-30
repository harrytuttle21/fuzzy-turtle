// Fuzzy Quick Audio Editor — ouvrir un son, le couper, l'exporter, en quelques gestes. Licence : GPLv3.
//   [FICHIER]              ouvre ce son
//   --screenshot FICHIER   enregistre une image de la fenetre puis quitte
#include "editor_window.h"
#include "version.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileOpenEvent>
#include <QIcon>
#include <QTimer>
#include <fuzzy/theme.h>

#include "style.h"

class App : public QApplication
{
public:
    using QApplication::QApplication;
    EditorWindow* window = nullptr;
    QString early;                                    // « Ouvrir avec » arrive parfois avant la fenetre
    bool event (QEvent* e) override
    {
        if (e->type() != QEvent::FileOpen) return QApplication::event (e);
        const QString file = static_cast<QFileOpenEvent*> (e)->file();
        if (window != nullptr) QTimer::singleShot (0, window, [this, file] { window->openFile (file); });
        else early = file;
        return true;
    }
};

int main (int argc, char** argv)
{
    App app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy Quick Audio Editor");
    QApplication::setApplicationVersion (editorVersion());
    QApplication::setWindowIcon (QIcon (":/icons/editor.png"));
    app.setStyleSheet (editorStyle());

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument ("file", "A sound to open.");
    parser.addOption ({ "screenshot", "Save a picture of the window, then quit.", "file" });
    parser.process (app);

    EditorWindow window;
    app.window = &window;
    window.show();
    const QStringList files = parser.positionalArguments();
    if (const QString first = ! files.isEmpty() ? files.front() : app.early; ! first.isEmpty())
        QTimer::singleShot (0, &window, [&window, first] { window.openFile (first); });
    if (parser.isSet ("screenshot"))
        QTimer::singleShot (files.isEmpty() ? 600 : 2500, &window, [&] { window.grab().save (parser.value ("screenshot")); window.close(); });
    return app.exec();
}
