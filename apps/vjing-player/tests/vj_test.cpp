// Fuzzy VJing Player — VJ1 : les videos image par image, la vraie image de sortie, la fenetre. Sans toucher aux vrais reglages. Licence : GPLv3.
#include "output_dialog.h"
#include "style.h"
#include "views.h"
#include "vj_window.h"

#include <QApplication>
#include <QButtonGroup>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QProcess>
#include <QScreen>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const QString& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toUtf8().constData()); std::fflush (stdout); }
void section (const char* t) { std::printf ("\n-- %s\n", t); }
QString clip (const char* n) { return QString (CLIPS) + "/" + n; }
bool until (const std::function<bool()>& f, int ms = 8000) { return QTest::qWaitFor (f, ms); }
void wait (int ms) { QTest::qWait (ms); }
// Les clips « ramp » : l'image N a une luminosite de 16 + 6 N
int numberOf (const video::FramePtr& f)
{
    const auto at = (qsizetype (f->height / 2) * f->width + f->width / 2);
    if (f->kind == video::Frame::Rgba) return qRound (((uchar) f->plane[0][at * 4]) * 219.0 / 255 / 6);
    return qRound ((((uchar) f->plane[0][at]) - 16) / 6.0);
}
bool near (QColor c, int r, int g, int b, int e = 14) { return std::abs (c.red() - r) <= e && std::abs (c.green() - g) <= e && std::abs (c.blue() - b) <= e; }
QColor at (const QImage& i, double x, double y) { return i.isNull() ? QColor() : i.pixelColor (int (x * (i.width() - 1)), int (y * (i.height() - 1))); }
QString text (QColor c) { return QString ("%1 %2 %3").arg (c.red()).arg (c.green()).arg (c.blue()); }
}

int main (int argc, char** argv)
{
    QStandardPaths::setTestModeEnabled (true);
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy test");
    QApplication::setApplicationName ("VJing test");
    app.setStyleSheet (vj::style());
    QTemporaryDir tmp;
    QSettings::setDefaultFormat (QSettings::IniFormat);
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, tmp.path());
    const QString shots = qEnvironmentVariable ("FUZZY_SHOTS", tmp.path());
    const QSize hd (1920, 1080);

    section ("1. Lire les videos");
    for (const char* n : { "ramp_h264.mp4", "ramp_hevc.mp4", "ramp_prores.mov", "ramp_hap.mov" })
    {
        video::Decoder d;
        QString error;
        bool ok = d.open (clip (n), hd, error);
        int count = 0;
        double last = -1;
        while (const auto f = ok ? d.next() : nullptr) { ok = ok && std::abs (numberOf (f) - count) <= 1 && f->time > last; last = f->time; ++count; }
        check (ok && count == 30 && d.atEnd() && std::abs (last - 29 / 30.0) < 0.002 && d.info().width == 320, QString ("%1 : les 30 images, dans l'ordre, a leur heure (%2) %3").arg (n, d.info().codec, error));
        const auto again = d.seek (0) ? d.next() : nullptr;
        check (again && numberOf (again) <= 1 && again->time < 0.001, "   retour au debut : la premiere image");
    }
    {
        QString error;
        video::Decoder d;
        check (! d.open (clip ("no.mp4"), hd, error) && error.contains ("not there"), "fichier absent : dit");
        QFile f (tmp.path() + "/bad.mp4");
        if (f.open (QIODevice::WriteOnly)) f.write (QByteArray (5000, 'x'));
        f.close();
        const bool refused = ! d.open (f.fileName(), hd, error);
        check (refused && error.contains ("Not a video"), "faux fichier video : refuse, sans plantage : " + error);
        const auto small = d.open (clip ("ramp_h264.mp4"), { 160, 90 }, error) ? d.next() : nullptr;
        check (small && small->width == 160 && small->height == 90 && numberOf (small) == 0 && std::abs (small->aspect() - 16 / 9.0) < 0.01, "plus grande que la sortie : reduite, sans etre deformee");
        check (d.open (clip ("corner_turned.mp4"), hd, error) && d.info().width == 180 && d.info().height == 320 && d.next()->quarter % 2 == 1, "video de telephone : debout");
    }

    section ("2. Le depart et les boucles");
    {
        QString error;
        const auto c = video::prepare (clip ("ramp_h264.mp4"), hd, error);
        check (c && c->first.size() == 8 && ! c->complete, "8 images attendent en memoire");
        video::Player p (c, true, 1);
        check (numberOf (p.advance (0)) == 0, "la premiere image est la tout de suite");
        bool ok = true;
        for (int i = 1; i <= 95 && ok; ++i)                     // plus de 3 tours, un pas par image
        {
            wait (6);
            const int n = numberOf (p.advance (1 / 30.0));
            if (std::abs (n - i % 30) > 1) { ok = false; std::printf ("       pas %d : image %d\n", i, n); }
        }
        check (ok, "95 images : 3 boucles sans trou ni saut");
        video::Player fast (c, true, 2);
        wait (50);
        for (int i = 0; i < 5; ++i) { wait (6); fast.advance (1 / 30.0); }
        check (std::abs (numberOf (fast.advance (0)) - 10) <= 1, "vitesse 200 % : 10 images en 5 pas");
        video::Player one (c, false, 1);
        for (int i = 0; i < 60; ++i) { wait (4); one.advance (1 / 30.0); }
        check (numberOf (one.advance (1)) == 29 && ! one.late(), "Once : la derniere image reste");
        one.setLoop (true);
        wait (60);
        for (int i = 0; i < 5; ++i) { wait (6); one.advance (1 / 30.0); }
        check (numberOf (one.advance (0)) <= 6, "puis Loop : repart du debut");
        const auto s = video::prepare (clip ("still.png"), hd, error);
        check (s && s->complete && s->first.size() == 1, "image fixe : tout est en memoire");
        video::Player still (s, true, 1);
        for (int i = 0; i < 50; ++i) still.advance (0.1);
        check (still.stopped() && ! still.late(), "   et aucun travail ensuite");
        // Un disque retire pendant le jeu
        const QString copy = tmp.path() + "/gone.mp4";
        QFile::copy (clip ("ramp_h264.mp4"), copy);
        const auto g = video::prepare (copy, hd, error);
        QFile::remove (copy);
        video::Player gone (g, true, 1);
        wait (50);
        for (int i = 0; i < 30; ++i) gone.advance (1 / 30.0);
        check (gone.failed() && numberOf (gone.advance (1)) == 7, "fichier disparu : la derniere image connue reste");
    }

    section ("3. La fenetre et la vraie image");
    QElapsedTimer t;
    t.start();
    auto window = std::make_unique<VjWindow>();
    VjWindow& w = *window;
    int asked = 0;
    bool answer = false;
    w.ask = [&] (const QString&, const QString&) { ++asked; return answer; };
    QStringList chosen;
    w.chooseFiles = [&] (bool) { return chosen; };
    w.show();
    const bool draws = until ([&] { return ! w.viewOut->image.isNull(); });
    check (draws, "le moteur dessine : " + w.engine.backend() + QString (", %1 ms").arg (t.elapsed()));
    w.openFiles ({ clip ("still.png"), clip ("corner.mp4"), clip ("square.mp4"), clip ("ramp_h264.mp4"), clip ("corner_turned.mp4"), tmp.path() + "/bad.mp4", "/no/where.mov", "/notes.txt" });
    check (until ([&] { for (int i = 0; i < 7; ++i) if (w.bank.at (i).state == Slot::Loading) return false; return true; }), "les fichiers se chargent");
    check (w.bank.at (0).state == Slot::Ready && w.bank.at (4).state == Slot::Ready && w.bank.at (5).state == Slot::Bad && w.bank.at (6).state == Slot::Missing && w.bank.at (7).state == Slot::Empty, "5 prets, 1 illisible, 1 absent, le .txt ignore");
    check (Pads::cellOf (0) == 12 && Pads::cellOf (15) == 3 && w.pads->rectOf (0).top() > w.pads->rectOf (15).top(), "place 1 en bas a gauche, 16 en haut a droite, comme sur la Maschine");

    const auto out = [&] (double x, double y) { return at (w.viewOut->image, x, y); };
    const auto settle = [] { wait (250); };
    settle();
    check (near (out (0.5, 0.5), 0, 0, 0), "rien n'est lance : noir");
    w.press (0);
    settle();
    check (w.pads->playing[0] == 0 && near (out (0.5, 0.5), 0, 255, 0), "Auto : le tout premier clip va sur la couche visible, et se voit : " + text (out (0.5, 0.5)));
    w.press (1);
    settle();
    check (w.pads->playing[1] == 1 && near (out (0.5, 0.5), 0, 255, 0), "le suivant se prepare sur B, sans se voir");
    const QImage& b = w.viewB->image;
    check (near (at (b, 0.2, 0.2), 0, 0, 255, 20) && near (at (b, 0.8, 0.2), 255, 0, 0, 20) && near (at (b, 0.2, 0.8), 255, 0, 0, 20), "couleurs justes, coin bleu en haut a gauche : " + text (at (b, 0.2, 0.2)) + " / " + text (at (b, 0.8, 0.8)));
    w.setFade (100);
    settle();
    check (near (out (0.8, 0.8), 255, 0, 0, 20) && near (out (0.2, 0.2), 0, 0, 255, 20), "crossfader au bout : B seule, dans le bon sens");
    w.setFade (50);
    settle();
    check (near (out (0.8, 0.8), 127, 127, 0, 20), "au milieu : moitie-moitie : " + text (out (0.8, 0.8)));
    w.grab().save (shots + "/vj_1.png");
    w.cutA->click();
    settle();
    check (w.fader->value() == 0 && near (out (0.8, 0.8), 0, 255, 0), "Cut to A");
    w.setFade (100);
    w.press (2);
    check (w.pads->playing[0] == 2, "Auto suit le crossfader : B est visible, le clip va sur A");
    w.setFade (0);
    settle();
    check (near (out (0.5, 0.5), 255, 255, 255) && near (out (0.05, 0.5), 0, 0, 0) && near (out (0.95, 0.5), 0, 0, 0), "video carree : bandes noires, pas deformee");
    w.targets->button (VjWindow::ToA)->click();
    w.press (4);
    settle();
    const QImage a = w.viewA->image;
    check (near (at (a, 0.05, 0.5), 0, 0, 0) && near (at (a, 0.42, 0.8), 0, 0, 255, 25) && near (at (a, 0.42, 0.2), 255, 0, 0, 25) && near (at (a, 0.58, 0.8), 255, 0, 0, 25), "video de telephone : debout, au centre ; le coin a tourne avec elle");
    check (w.pads->playing[0] == 4 && w.pads->playing[1] == 1, "A force la couche A");
    w.press (3);
    w.press (5);
    w.press (6);
    w.press (9);
    check (w.pads->playing[0] == 3 && w.message->text().contains ("empty") && QApplication::activeModalWidget() == nullptr, "clip illisible, absent ou place vide : dit, rien ne s'ouvre, l'image continue");

    section ("4. Panic");
    w.press (0);
    w.setFade (0);
    settle();
    w.panic->click();
    settle();
    check (near (out (0.5, 0.5), 0, 0, 0) && w.panic->text() == "Back to video" && near (at (w.viewA->image, 0.5, 0.5), 0, 255, 0), "sortie noire, les couches continuent");
    w.panic->click();
    settle();
    check (near (out (0.5, 0.5), 0, 255, 0), "un deuxieme appui : la video revient");
    QImage logo (400, 400, QImage::Format_RGB32);
    logo.fill (QColor (200, 40, 160));
    logo.save (tmp.path() + "/logo.png");
    w.outputSettings();
    w.dialog->setPicture (tmp.path() + "/logo.png");
    w.setPanic (true);
    settle();
    check (near (out (0.5, 0.5), 200, 40, 160) && near (out (0.05, 0.5), 0, 0, 0), "avec une image de secours : elle, au centre");
    w.setPanic (false);
    w.dialog->pattern->setChecked (true);
    settle();
    check (near (out (0.13, 0.5), 255, 255, 255) && near (out (0.86, 0.5), 0, 0, 255), "mire : blanc a gauche, bleu a droite");
    w.dialog->grab().save (shots + "/vj_2.png");
    w.dialog->accept();
    settle();
    check (near (out (0.5, 0.5), 0, 255, 0), "reglages fermes : la mire s'en va toute seule");

    section ("5. Le clavier");
    const auto key = [&] (int k, quint32 scan, bool repeat = false, Qt::KeyboardModifiers m = {})
    {
#if defined(__APPLE__)
        QKeyEvent e (QEvent::KeyPress, k, m, 0, scan, 0, "x", repeat);
#else
        QKeyEvent e (QEvent::KeyPress, k, m, scan, 0, 0, "x", repeat);
#endif
        QApplication::sendEvent (&w, &e);
    };
#if defined(__APPLE__)
    const quint32 first = 6, thirteenth = 18, fifth = 0;
#else
    const quint32 first = 52, thirteenth = 10, fifth = 38;
#endif
    key (Qt::Key_W, first + 1);
    check (w.pads->playing[0] == 1, "la deuxieme touche du bas joue la place 2");
    key (Qt::Key_Ampersand, thirteenth);
    check (w.pads->selected == 12, "la touche 1 (& en AZERTY, sans Maj) : la place 13");
    key (Qt::Key_Q, fifth);
    check (w.pads->selected == 4 && w.pads->playing[0] == 4, "Q (AZERTY) : la place 5");
    key (Qt::Key_X, first, true);
    key (Qt::Key_X, first, false, Qt::ControlModifier);
    check (w.pads->playing[0] == 4, "touche tenue, ou avec Cmd : ne relance rien");
    key (Qt::Key_Right, 0);
    key (Qt::Key_Right, 0, true);
    check (w.fader->value() == 10, "fleche tenue : le crossfader avance de 5 en 5");
    key (Qt::Key_Escape, 0);
    key (Qt::Key_Escape, 0, true);
    check (w.panic->isChecked(), "Echap : Panic ; tenue, ne revient pas toute seule");
    key (Qt::Key_Escape, 0);
    check (! w.panic->isChecked(), "Echap encore : retour");
    w.panic->click();
    key (Qt::Key_X, first);
    check (w.panic->isChecked() && w.pads->playing[0] == 0, "un clip lance pendant Panic ne coupe pas Panic");
    w.panic->click();

    section ("6. La sortie");
    check (w.output.choices().size() == 1 && w.output.chosen() == Output::kWindow, "un seul ecran : « In a window »");
    w.setFade (0);
    w.toggleOutput();
    check (w.output.isOpen() && w.engine.attached() && w.outButton->text() == "Output on", "la sortie s'allume");
    QWindow* screen = nullptr;
    for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) != nullptr) screen = x;
    wait (600);
    const auto seen = [&] (double x, double y)
    {
        const QImage i = QGuiApplication::primaryScreen()->grabWindow (0).toImage();
        const QRect g = screen->geometry();
        return i.pixelColor (g.left() + int (x * (g.width() - 1)), g.top() + int (y * (g.height() - 1)));
    };
    w.press (1);
    wait (400);
    screen->raise();
    wait (300);
    const bool shot = QGuiApplication::platformName() == "xcb";
    if (shot) check (near (seen (0.2, 0.2), 0, 0, 255, 25) && near (seen (0.8, 0.8), 255, 0, 0, 25), "sur l'ecran, a l'endroit : " + text (seen (0.2, 0.2)) + " / " + text (seen (0.8, 0.8)));
    screen->resize (500, 500);
    wait (500);
    if (shot) check (near (seen (0.5, 0.05), 0, 0, 0) && near (seen (0.8, 0.6), 255, 0, 0, 25), "fenetre changee de taille : bandes noires, pas deformee");
    // VJ1a : plantage du 30/12 sur le M2, quand macOS ne donne pas de surface (fenetre de sortie cachee)
    {
        const auto drawn = [&w]
        {
            const auto n = std::make_shared<int> (0);          // une image peut encore arriver apres la fin
            const auto c = QObject::connect (&w.engine, &Engine::previews, &w, [n] { ++*n; });
            wait (1000);
            QObject::disconnect (c);
            return *n;
        };
        w.engine.setVisible (false);
        const int before = w.engine.refused(), hidden = drawn();
        check (hidden >= 10 && w.engine.refused() == before, QString ("sortie cachee : on n'y dessine plus, les apercus continuent (%1 images)").arg (hidden));
        w.engine.refuseForTest = true;
        w.engine.setVisible (true);
        const int refused = drawn(), times = w.engine.refused() - before;
        check (refused >= 10 && times >= 1 && times <= 4, QString ("surface refusee : pas de plantage, %1 images, %2 nouveaux essais seulement").arg (refused).arg (times));
        w.press (0);
        w.engine.refuseForTest = false;
        wait (1200);
        if (shot) check (near (seen (0.5, 0.5), 0, 255, 0), "surface revenue : la sortie reprend, avec le clip lance entre-temps");
        w.press (1);
        settle();
        screen->hide();
        wait (200);
        check (drawn() >= 10, "fenetre retiree par le systeme : l'appli continue");
        screen->show();
        wait (600);
        if (shot) check (near (seen (0.8, 0.6), 255, 0, 0, 25), "revenue : la video aussi");
    }
    // VJ1b : sortie noire du 30/12 sur le M2, la fenetre n'a sa taille qu'apres etre affichee
    {
        const auto window = [] () -> QWindow* { for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) return x; return nullptr; };
        w.toggleOutput();
        w.engine.lateSizeForTest = true;
        const int before = w.engine.shown();
        w.toggleOutput();
        w.engine.lateSizeForTest = false;
        wait (800);
        screen = window();
        check (screen && w.engine.shown() > before + 5 && w.engine.screenSize() == screen->size() * screen->devicePixelRatio(), QString ("taille connue en retard : relue, puis %1 images a l'ecran").arg (w.engine.shown() - before));
        if (shot && screen) check (near (seen (0.2, 0.2), 0, 0, 255, 25) && near (seen (0.8, 0.8), 255, 0, 0, 25), "et la video se voit");
        w.engine.refuseForTest = true;
        check (until ([&] { return w.message->text().contains ("receives no picture"); }), "si rien n'arrive a l'ecran, l'appli le dit : " + w.message->text());
        w.engine.refuseForTest = false;
        wait (700);
    }
    // L'interface bloquee une seconde (menu, disque lent...) : la sortie avance quand meme
    {
        const auto n = std::make_shared<std::atomic<int>> (0);
        const auto c = QObject::connect (&w.engine, &Engine::previews, &w.engine, [n] { ++*n; }, Qt::DirectConnection);
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 1000) {}
        QObject::disconnect (c);
        check (*n >= 8, QString ("interface bloquee 1 s : %1 images dessinees pendant ce temps").arg (n->load()));
    }
    {
        QKeyEvent e (QEvent::KeyPress, Qt::Key_Escape, {});
        QApplication::sendEvent (screen, &e);
        check (w.panic->isChecked(), "Echap marche aussi si la fenetre de sortie a le clavier");
        w.setPanic (false);
    }
    check (! w.close() && asked == 1 && w.isVisible(), "quitter pendant que la sortie est allumee : demande d'abord");
    for (int i = 0; i < 12; ++i) { w.toggleOutput(); wait (30); }
    check (w.output.isOpen() && w.engine.attached(), "allumee et eteinte 12 fois de suite");
    QCloseEvent ce;
    QApplication::sendEvent (screen = [] { QWindow* r = nullptr; for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) r = x; return r; }(), &ce);
    wait (100);
    check (! w.output.isOpen() && w.outButton->text() == "Start output", "fermer sa fenetre l'eteint");
    settle();
    check (near (out (0.8, 0.8), 255, 0, 0, 20), "et les apercus continuent");

    // Un projecteur branche, arrache, rebranche : xrandr le simule (Linux, avec xvfb ; saute ailleurs)
    const auto monitors = [] (bool both)
    {
        const auto run = [] (const QStringList& a) { return QProcess::execute ("xrandr", a) == 0; };
        if (! both) return run ({ "--delmonitor", "PROJ" });
        static const bool mac = run ({ "--setmonitor", "MAC", "1600/400x1000/250+0+0", "screen" });
        return mac && run ({ "--setmonitor", "PROJ", "1280/300x720/200+1600+0", "none" });
    };
    if (shot && QGuiApplication::primaryScreen()->virtualSize().width() >= 2880 && ! QStandardPaths::findExecutable ("xrandr").isEmpty() && monitors (true)
        && until ([] { return QGuiApplication::screens().size() == 2; }, 2000))
    {
        w.move (50, 50);
        wait (900);
        const auto all = w.output.choices();
        check (all.size() == 2 && all[0].name == "PROJ" && all[0].info.startsWith ("1280 × 720"), "projecteur branche : propose, l'ecran de l'appli ne l'est pas");
        w.output.choose (all[0].id);
        w.toggleOutput();
        wait (900);
        const auto find = [] () -> QWindow* { for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) return x; return nullptr; };
        QWindow* o = find();
        check (o && o->geometry() == QRect (1600, 0, 1280, 720), "la sortie remplit le projecteur");
        const int played = w.pads->playing[0];
        monitors (false);
        check (until ([&] { return w.output.isWaiting(); }) && find() == nullptr && w.outButton->text() == "Unplugged" && w.isVisible(), "cable arrache : la sortie disparait, rien ne se pose sur l'appli");
        settle();
        check (w.pads->playing[0] == played && ! w.viewOut->image.isNull() && QApplication::activeModalWidget() == nullptr, "l'appli continue, sans question");
        monitors (true);
        check (until ([&] { return w.output.isOpen(); }) && (wait (500), find() != nullptr) && find()->geometry() == QRect (1600, 0, 1280, 720), "cable remis : la sortie revient toute seule, au meme endroit");
        w.toggleOutput();
        monitors (false);
        until ([] { return QGuiApplication::screens().size() == 1; }, 2000);
        wait (900);
        check (! w.output.isOpen() && w.output.chosen() == Output::kWindow, "projecteur absent : choix de repli");
    }
    else std::printf ("       (deuxieme ecran : pas simule ici)\n");

    section ("7. Les places");
    w.select (3);
    w.speed->setValue (150);
    w.once->click();
    check (w.bank.at (3).speed == 150 && ! w.bank.at (3).loop, "vitesse et Once gardes avec le clip");
    w.speed->setValue (102);
    check (w.speed->value() == 100, "pres de 100 % : s'y pose");
    w.speed->setValue (150);
    w.targets->button (VjWindow::ToA)->click();
    w.press (3);
    w.moveSlot (3, 10);
    check (w.bank.at (10).name == "ramp_h264" && w.bank.at (3).state == Slot::Empty && w.pads->playing[0] == 10, "clip deplace pendant qu'il joue : son repere suit");
    chosen = { clip ("still.png") };
    w.select (3);
    w.replace->click();
    check (until ([&] { return w.bank.at (3).state == Slot::Ready; }) && w.bank.at (3).name == "still", "Choose… remplit la place choisie");
    QStringList many;
    for (int i = 0; i < 20; ++i) many << clip ("still.png");
    w.openFiles (many);
    check (w.message->text().contains ("full") && w.bank.at (15).state != Slot::Empty, "20 fichiers pour 8 places : dit, rien d'ecrase");
    w.removeSlot (15);
    check (w.bank.at (15).state == Slot::Empty, "Remove vide la place");
    check (until ([&] { for (int i = 0; i < 16; ++i) if (w.bank.at (i).state == Slot::Loading) return false; return true; }), "tout est charge");
    emit w.dialog->powerChosen (Engine::Standard);
    check (until ([&] { return w.bank.at (0).state == Slot::Ready; }), "puissance changee en jeu : les clips sont relus");
    settle();
    check (! w.viewOut->image.isNull(), "et l'image continue");
    for (int i = 0; i < 200; ++i) { w.press (i % 5); if (i % 20 == 0) wait (5); }
    settle();
    check (w.engine.hasClip (0), "200 clips lances a toute vitesse");
    for (const QSize z : { QSize (980, 680), QSize (1440, 836), QSize (1900, 1000) })
    {
        w.resize (z);
        wait (120);
        w.grab().save (shots + QString ("/vj_size_%1.png").arg (z.width()));
        check (w.size() == z && w.pads->mapTo (&w, QPoint (w.pads->width(), 0)).x() < w.selName->mapTo (&w, QPoint()).x(), QString ("fenetre %1 x %2").arg (z.width()).arg (z.height()));
    }
    answer = true;
    w.close();
    t.restart();
    window.reset();
    check (t.elapsed() < 2000, QString ("quitter : %1 ms").arg (t.elapsed()));
    {
        VjWindow again;
        check (again.bank.at (10).name == "ramp_h264" && again.bank.at (10).speed == 150 && ! again.bank.at (10).loop && again.bank.at (6).name == "where", "relancee : les 16 places sont retrouvees, meme le fichier absent");
        wait (30);                                              // fermee pendant le chargement
    }
    std::printf ("\n%s (%d controles)\n", failures ? QString ("%1 ECHEC(S)").arg (failures).toUtf8().constData() : "Tous les tests OK", checks);
    return failures ? 1 : 0;
}
