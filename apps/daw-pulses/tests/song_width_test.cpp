// 22/12 : vue Song : largeurs reglables (liste des scenes, colonne des groupes) ; Delete Drum Kit ; kit.json fautif.
#include "harness.h"
#include "song_view.h"

#include <QComboBox>
#include <QDir>
#include <QMouseEvent>
#include <QSplitter>
#include <QStatusBar>

namespace
{
QPointF origin;                                      // coin du widget au debut du geste (un bord bouge avec la souris)
void mouse (QWidget* v, QEvent::Type type, QPointF p, Qt::MouseButtons held)
{
    if (type != QEvent::MouseMove || held == Qt::NoButton)
        if (type != QEvent::MouseButtonRelease)
            origin = v->mapToGlobal (QPointF (0, 0));
    const QPointF global = origin + p;
    QMouseEvent e (type, v->mapFromGlobal (global), global, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}
void drag (QWidget* v, QPointF a, QPointF b)
{
    mouse (v, QEvent::MouseButtonPress, a, Qt::LeftButton);
    mouse (v, QEvent::MouseMove, (a + b) / 2, Qt::LeftButton);
    mouse (v, QEvent::MouseMove, b, Qt::LeftButton);
    mouse (v, QEvent::MouseButtonRelease, b, Qt::NoButton);
    ft::wait (20);
}
void put (const QString& path, const QByteArray& text = "x")
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}
}

FT_TEST_MAIN ("song_width_test", {
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    qputenv ("XDG_DATA_HOME", (home.path() + "/share").toUtf8());
    QDir().mkpath (home.path() + "/share");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->songShowColumns (false);                      // C5 : la vue Columns a son test (c5_columns_test)
    seq::Scene sc;
    sc.used = true;
    sc.name = "Un long nom";
    w->sequencer.setScene (0, sc);
    w->sequencer.setSong ({ { 0, 1, 4 }, { 0, 1, 4 } });
    w->state.groupLabel[0] = "Batterie longue";
    w->songDock->raise();
    w->refreshAll();
    w->songSceneListRefresh();
    ft::wait (100);
    SongView* v = w->songView;

    ft::section ("1. Colonne des groupes : glisser le bord, bornes, double-clic");
    ft::check (v->labelWidth() == 160, "160 au depart");
    const int before = v->entryAt (QPointF (170, 60));
    w->grab().save ("song_width_avant.png");
    drag (v, { 157, 100 }, { 257, 100 });
    ft::check (v->labelWidth() == 260, QString ("tire de 100 : %1").arg (v->labelWidth()));
    ft::check (before == 0 && v->entryAt (QPointF (170, 60)) < 0 && v->entryAt (QPointF (270, 60)) == 0, "les blocs suivent");
    ft::check (QSettings().value ("song/groupsWidth").toInt() == 260, "largeur gardee");
    drag (v, { 257, 100 }, { 900, 100 });
    ft::check (v->labelWidth() == 360, "360 au plus");
    drag (v, { 357, 100 }, { 5, 100 });
    ft::check (v->labelWidth() == 110, "110 au moins");
    mouse (v, QEvent::MouseMove, { 107, 100 }, Qt::NoButton);
    ft::check (v->cursor().shape() == Qt::SizeHorCursor, "curseur <-> sur le bord");
    mouse (v, QEvent::MouseMove, { 60, 100 }, Qt::NoButton);
    ft::check (v->cursor().shape() == Qt::ArrowCursor, "curseur normal sur le nom");
    mouse (v, QEvent::MouseButtonDblClick, { 107, 100 }, Qt::LeftButton);
    ft::check (v->labelWidth() == 160 && QSettings().value ("song/groupsWidth").toInt() == 160, "double-clic : 160");
    v->setShowEmpty (true);                          // S1 : A a H
    w->state.group = 3;
    drag (v, { 100, 90 }, { 100, 90 });              // un clic sur un nom choisit toujours le groupe
    ft::check (w->state.group != 3, "clic sur le nom : le groupe est choisi");
    drag (v, { 157, 100 }, { 237, 100 });

    ft::section ("2. Liste des scenes : glisser, cacher (1a), double-clic, gardee");
    const auto listW = [&] { return w->songSplit->sizes().value (0); };
    ft::check (listW() == 150, QString ("150 au depart (%1)").arg (listW()));
    auto* handle = w->songSplit->handle (1);
    drag (handle, { 3, 50 }, { 123, 50 });
    ft::check (listW() > 240 && listW() < 290, QString ("elargie : %1").arg (listW()));
    const int wide = listW();
    w->grab().save ("song_width_large.png");
    ft::check (! QSettings().value ("song/listSplit").toByteArray().isEmpty(), "gardee");
    drag (handle, { 3, 50 }, { -400, 50 });
    ft::check (listW() == 0 && handle->isVisible() && handle->width() >= 5, "tout a gauche : cachee, le bord reste");
    w->grab().save ("song_width_cachee.png");
    mouse (handle, QEvent::MouseButtonDblClick, { 3, 50 }, Qt::LeftButton);
    ft::wait (30);
    ft::check (listW() == 150, QString ("double-clic : 150 (%1)").arg (listW()));
    drag (handle, { 3, 50 }, { 123, 50 });
    w.reset();
    w = ft::makeWindow (false);
    w->songDock->raise();
    ft::wait (100);
    ft::check (std::abs (w->songSplit->sizes().value (0) - wide) <= 6 && w->songView->labelWidth() == 240,
               QString ("appli rouverte : %1 et %2").arg (w->songSplit->sizes().value (0)).arg (w->songView->labelWidth()));

    ft::section ("3. Delete Drum Kit");
    const QString kits = home.path() + "/Music/Fuzzy Kits/";
    ft::check (MainWindow::ownKits().isEmpty(), "les kits de l'appli ne sont pas proposes");
    put (kits + "Garde/01 a.wav");
    put (kits + "Jette/01 a.wav");
    ft::check (MainWindow::ownKits().size() == 2, "2 kits a soi");
    w->loadKit (kits + "Jette");
    QString question;
    bool yes = false;
    QTimer poll;
    QObject::connect (&poll, &QTimer::timeout, w.get(), [&]
    {
        if (auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
        {
            question = box->text() + " " + box->informativeText();
            if (auto* b = box->button (yes ? QMessageBox::Yes : QMessageBox::Cancel))
                b->click();
            else
                box->accept();
        }
        else if (auto* dlg = qobject_cast<QInputDialog*> (QApplication::activeModalWidget()))
        {
            dlg->setTextValue ("Jette");
            dlg->accept();
        }
    });
    poll.start (20);
    w->deleteKit();
    ft::check (QDir (kits + "Jette").exists() && question.contains ("group A"), "Cancel : rien ; " + question);
    yes = true;
    w->deleteKit();
    poll.stop();
    const bool gone = ! QDir (kits + "Jette").exists();
    ft::check (gone && QDir (kits + "Garde").exists(), "Yes : a la corbeille, l'autre reste ; " + question);
    ft::check (QFile::exists (home.path() + "/share/Trash/files/Jette/01 a.wav"), "il est dans la corbeille");

    ft::section ("4. kit.json ecrit a la main");
    put (kits + "Garde/kit.json", "{\n \"format\": \"fuzzy-kit\",\n \"sounds\": { \"1\": { \"volume\": 33, } }\n}\n");
    w->loadKit (kits + "Garde");
    ft::check (w->statusBar()->currentMessage().contains ("line 3") && w->state.soundVolume[0] != 33, w->statusBar()->currentMessage());
    put (kits + "Garde/kit.json", "{ \"sounds\": {} }");
    ft::check (MainWindow::kitSettingsError (kits + "Garde").contains ("format"), "format absent : dit");
    put (kits + "Garde/kit.json", "{ \"format\": \"fuzzy-kit\", \"version\": 1, \"sounds\": { \"1\": { \"volume\": 110, \"pitch\": 62 }, \"3\": { \"cuts\": [4] } } }");
    w->loadKit (kits + "Garde");
    ft::check (w->state.soundVolume[0] == 110 && w->state.soundPitch[0] == 62 && MainWindow::kitSettingsError (kits + "Garde").isEmpty(), "l'exemple de la documentation marche");
    ft::check (w->howToText().contains ("Make a drum kit by hand") && w->howToText().contains ("\"cuts\": [4]"), "Help > How To");
})
