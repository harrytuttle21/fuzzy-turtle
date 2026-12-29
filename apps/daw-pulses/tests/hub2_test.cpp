// HUB2 (29/12) : un projet demande par le Hub : au lancement, appli deja ouverte, en lecture, pas enregistre, occupee.
#include "harness.h"
#include "app_link.h"

FT_TEST_MAIN ("hub2_test", {
    qputenv ("FUZZY_DAW_PORT", "57396");
    QTemporaryDir tmp;
    QUdpSocket hub;
    hub.bind (QHostAddress::LocalHost, 0);
    // une demande du Hub, et la reponse (adresse et valeurs)
    const auto ask = [&] (const QString& address, const QVariantList& args)
    {
        QByteArray data = fuzzy::osc::message (address, args);
        hub.writeDatagram (data, QHostAddress::LocalHost, 57396);
    };
    const auto answer = [&]
    {
        QElapsedTimer t;
        t.start();
        while (! hub.hasPendingDatagrams() && t.elapsed() < 1500) ft::wait (10);
        QByteArray data ((int) std::max<qint64> (0, hub.pendingDatagramSize()), 0);
        hub.readDatagram (data.data(), data.size());
        QString address;
        QVariantList a;
        fuzzy::osc::parse (data, address, a);
        a.prepend (address);
        return a;
    };
    int number = 0;
    const auto open = [&] (const QString& file, QString id = QString())
    {
        if (id.isEmpty()) id = QString ("t%1").arg (++number);
        ask ("/fuzzy/open", { file, id, 0, "{}" });
        return answer();
    };
    // repond a la fenetre qui s'ouvre (un bouton par son texte) ; vide : note seulement qu'il n'y en a pas
    QStringList questions;
    const auto reply = [&] (const QString& button, int after = 150)
    {
        QTimer::singleShot (after, [&questions, button]
        {
            auto* box = QApplication::activeModalWidget();
            if (box == nullptr) return;
            auto* message = qobject_cast<QMessageBox*> (box);
            questions << (message ? message->text() : box->windowTitle());
            for (auto* b : box->findChildren<QAbstractButton*>())
            {
                auto* label = b->findChild<QLabel*>();
                if (b->text().remove ('&') == button || (label && label->text().remove (QRegularExpression ("<[^>]*>")) == button)) { b->click(); return; }
            }
            questions << "PAS DE BOUTON " + button;
            box->close();
        });
    };

    QStringList files;
    QString error;
    {
        auto w = ft::makeWindow();
        for (const char* name : { "ONE", "TWO", "THREE" })
        {
            w->project.name = name;
            w->bpmBox->setValue (100 + 10 * (int) files.size());
            w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
            ft::check (w->project.save (tmp.path(), error), QString ("projet %1 enregistre ").arg (name) + error);
            files << w->project.file;
        }
        ft::check (w->openProjectFile (files[0], true) && w->project.name == "ONE", "ONE est ouvert");

        ft::section ("1. Appli deja ouverte");
        ask ("/fuzzy/ping", { "p1" });
        auto a = answer();
        ft::check (a.value (0) == "/fuzzy/pong" && a.value (1) == "p1" && a.value (2) == "DAW Pulses" && a.value (4).toInt() == 57396, "ping : elle dit son nom, sa version, son port");
        a = open (files[1]);
        ft::check (a.value (0) == "/fuzzy/opened" && a.value (2) == "ok", "demande acceptee");
        ft::wait (400);
        ft::check (w->project.name == "TWO" && w->bpmBox->value() == 110, "TWO est ouvert");
        a = open (files[0], QString ("t%1").arg (number));
        ft::wait (300);
        ft::check (a.value (2) == "ok" && w->project.name == "TWO", "la meme demande recue deux fois : comptee une fois");
        a = open (QFileInfo (files[2]).absolutePath());
        ft::wait (400);
        ft::check (a.value (2) == "ok" && w->project.name == "THREE", "le dossier NOM.fuzzy marche aussi");
        w->bpmBox->setValue (133);
        a = open (files[2]);
        ft::wait (400);
        ft::check (a.value (2) == "ok" && w->bpmBox->value() == 133 && questions.isEmpty(), "le projet deja ouvert : seulement mis devant, rien n'est relu ni perdu");

        ft::section ("2. Les questions");
        reply ("Cancel");
        open (files[0]);
        ft::wait (500);
        ft::check (questions.size() == 1 && questions[0] == "Unsaved changes" && w->project.name == "THREE" && w->bpmBox->value() == 133, "pas enregistre : la question d'habitude ; Cancel : rien ne change");
        questions.clear();
        reply ("Don't Save");
        open (files[0]);
        ft::wait (500);
        ft::check (questions.size() == 1 && w->project.name == "ONE", "Don't Save : ONE s'ouvre");
        questions.clear();
        w->transport->play();
        ft::wait (100);
        reply ("Cancel");
        open (files[1]);
        ft::wait (500);
        ft::check (questions.size() == 1 && questions[0].contains ("ONE is playing") && questions[0].contains ("TWO") && w->transport->playing() && w->project.name == "ONE", "ca joue : question ; Cancel : la musique continue");
        questions.clear();
        reply ("Stop and Open");
        open (files[1]);
        ft::wait (600);
        ft::check (questions.size() == 1 && ! w->transport->playing() && w->project.name == "TWO", "Stop and Open : arrete, TWO s'ouvre");

        ft::section ("3. Refus");
        questions.clear();
        QVariantList busy;
        QTimer::singleShot (100, [&] { ask ("/fuzzy/open", { files[0], "busy", 0, "{}" }); });
        QTimer::singleShot (400, [&] { if (auto* box = QApplication::activeModalWidget()) box->close(); });
        QMessageBox::information (w.get(), "Test", "une fenetre ouverte");
        busy = answer();
        ft::wait (200);
        ft::check (busy.value (2) == "error" && busy.value (3).toString().contains ("waits for an answer") && w->project.name == "TWO", "une fenetre attend une reponse : refuse, et dit pourquoi");
        a = open (files[0], "busy");
        ft::wait (300);
        ft::check (a.value (2) == "ok" && w->project.name == "ONE", "la meme demande, plus tard : acceptee");
        QFile other (tmp.path() + "/notes.txt");
        ft::check (other.open (QIODevice::WriteOnly), "un fichier quelconque");
        other.close();
        ft::check (open (other.fileName()).value (2) == "error" && open (tmp.path() + "/Gone.fuzzy/project.json").value (2) == "error" && open ("project.json").value (2) == "error", "un autre fichier, un projet efface, un chemin incomplet : refuses");
        w->exportRun.phase = 2;
        ft::check (open (files[1]).value (3).toString().contains ("export"), "export en cours : refuse");
        w->exportRun.phase = 0;
        for (const QByteArray& junk : { QByteArray ("abc"), QByteArray (3000, 'x'), QByteArray(), QByteArray ("/fuzzy/open\0,s\0\0", 16) }) hub.writeDatagram (junk, QHostAddress::LocalHost, 57396);
        ft::wait (100);
        ask ("/fuzzy/ping", { "p2" });
        ft::check (answer().value (1) == "p2", "messages abimes : ignores, elle repond toujours");

        ft::section ("4. Ouvrir avec (Mac)");
        QFileOpenEvent event (files[2]);
        QApplication::sendEvent (qApp, &event);
        ft::wait (400);
        ft::check (w->project.name == "THREE", "« Ouvrir avec » sur project.json : le projet s'ouvre");
        w->showMinimized();
        ask ("/fuzzy/focus", {});
        ft::wait (200);
        ft::check (! w->isMinimized(), "focus : la fenetre rangee revient");
        w->project.markSaved();
    }

    ft::section ("5. Au lancement");
    {
        Options o;
        o.maschine = o.engine = false;
        QSettings().setValue ("lastProject", files[0]);
        {
            MainWindow w (o);
            ft::check (w.project.name == "ONE", "sans demande : le dernier projet, comme avant");
        }
        o.project = AppLink::projectFile (QFileInfo (files[1]).absolutePath());
        {
            MainWindow w (o);
            ft::check (w.project.name == "TWO" && QSettings().value ("recentProjects").toStringList().value (0) == files[1], "demande par le Hub : lui, pas le dernier");
        }
        o.project = tmp.path() + "/Gone.fuzzy/project.json";
        {
            MainWindow w (o);
            ft::check (w.project.name == "TWO", "projet demande introuvable : le dernier");
        }
        QSettings().setValue ("general/reopenLast", false);
        o.project = files[2];
        {
            MainWindow w (o);
            ft::check (w.project.name == "THREE", "« Open the last project at start » eteint : le projet demande s'ouvre quand meme");
        }
        QSettings().remove ("general/reopenLast");
    }
})
