// A2 (20/12) : tete de lecture continue dans le Piano Roll et Drums (~60 images/s en lecture seulement), pages tournees
// 30 ms en avance (Drums : la mesure ; Piano Roll zoome : la page, choix 1a), rien avec FOLLOW eteint, Piano Roll
// redessine toutes les 250 ms a l'arret (avant : 60 ms tout le temps, choix 3).
#include "harness.h"
#include "drums_view.h"
#include "piano_roll.h"

#include <QComboBox>

FT_TEST_MAIN ("a2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    w->bpmBox->setValue (120);                       // une ligne = 0,125 s ; 30 ms = 0,24 ligne
    ft::wait (30);

    ft::section ("1. Piano Roll : 250 ms a l'arret, 60 ms en lecture ; minuterie de la tete seulement en lecture");
    ft::check (w->pianoRoll->repaint.interval() == 250, QString ("arret : 250 ms (%1)").arg (w->pianoRoll->repaint.interval()));
    ft::check (! w->playFrame.isActive(), "arret : pas de minuterie de la tete");
    w->transport->play();
    ft::wait (50);
    ft::check (w->pianoRoll->repaint.interval() == 60 && w->playFrame.isActive() && w->playFrame.interval() == 33,
               QString ("lecture : 60 ms, et la ligne a 30 images/s par defaut (%1 ms)").arg (w->playFrame.interval()));

    ft::section ("2. Position continue : entre deux lignes");
    int between = 0, coherent = 0;
    for (int k = 0; k < 20; ++k)
    {
        ft::wait (17);
        const double pos = w->playPos();
        if (pos >= 0 && pos - std::floor (pos) > 0.05)
            ++between;
        if (pos >= 0 && (int) pos == w->rowLocal)
            ++coherent;
    }
    ft::check (between >= 5, QString ("des positions entre deux lignes (%1 sur 20)").arg (between));
    ft::check (coherent >= 18, QString ("toujours dans la ligne recue (%1 sur 20)").arg (coherent));
    w->transport->stop();
    ft::wait (50);
    ft::check (! w->playFrame.isActive() && w->pianoRoll->repaint.interval() == 250 && w->playPos() < 0, "Stop : tout s'arrete");

    ft::section ("3. Drums : la mesure suivante 30 ms avant ; FOLLOW eteint : rien");
    w->lengthBox->setValue (32);
    w->showLeftTab (8);
    ft::wait (100);
    w->drumsSetBar (0);
    w->setViewFollow (true);
    w->playFrameAt (15.70);                          // 15,70 + 0,24 < 16
    ft::check (w->drumsView->currentBar() == 0, "15,70 : encore la mesure 1");
    w->playFrameAt (15.80);                          // 15,80 + 0,24 >= 16
    ft::check (w->drumsView->currentBar() == 1, QString ("15,80 : la mesure 2 deja affichee (%1)").arg (w->drumsView->currentBar() + 1));
    w->playFrameAt (31.80);
    ft::check (w->drumsView->currentBar() == 0, "fin du pattern : retour a la mesure 1 en avance");
    w->setViewFollow (false);
    w->playFrameAt (15.90);
    ft::check (w->drumsView->currentBar() == 0, "FOLLOW eteint : la page ne bouge pas");
    w->setViewFollow (true);

    ft::section ("4. Drums : la barre fine glisse dans le pas");
    w->drumsView->setPlaying (true);
    w->drumsView->setPlayPos (2.5);
    const QRectF bar = w->drumsView->playBar (2.5), cell = w->drumsView->cellRect (1, 2);
    ft::check (! bar.isEmpty() && bar.center().x() > cell.left() + 2 && bar.center().x() < cell.right(),
               QString ("barre au milieu du pas 3 (%1 dans %2-%3)").arg (bar.center().x()).arg (cell.left()).arg (cell.right()));
    ft::check (w->drumsView->playBar (20.5).isEmpty(), "pas hors de la page : pas de barre");
    w->drumsView->grab().save ("a2_drums.png");
    w->drumsView->setPlaying (false);

    ft::section ("5. Piano Roll zoome : la page suivante 30 ms avant ; FOLLOW eteint : rien");
    w->lengthBox->setValue (64);
    w->showLeftTab (2);
    ft::wait (100);
    w->pianoRoll->setZoomX (400);                    // 16 lignes visibles sur 64
    w->pianoRoll->setScrollX (0);
    ft::check (w->pianoRoll->visibleRows() == 16, QString ("16 lignes visibles (%1)").arg (w->pianoRoll->visibleRows()));
    w->playFrameAt (15.70);
    ft::check (w->pianoRoll->scrollX() == 0, "15,70 : encore la 1re page");
    w->playFrameAt (15.80);
    ft::check (w->pianoRoll->scrollX() == 16, QString ("15,80 : page suivante (%1)").arg (w->pianoRoll->scrollX()));
    w->setViewFollow (false);
    w->playFrameAt (40.0);
    ft::check (w->pianoRoll->scrollX() == 16, "FOLLOW eteint : la page ne bouge pas");
    w->setViewFollow (true);
    w->pianoRoll->setZoomX (100);
    w->pianoRoll->setScrollX (0);
    w->playFrameAt (40.0);
    ft::check (w->pianoRoll->scrollX() == 0, "tout le pattern a l'ecran : pas de page");
    ft::check (std::abs (w->pianoRoll->playPosition() - 40.0) < 1e-9, "la barre fine du Piano Roll suit la position");
    w->pianoRoll->setPlaying (true);
    w->pianoRoll->grab().save ("a2_roll.png");
    w->pianoRoll->setPlaying (false);
    ft::check (w->pianoRoll->playPosition() < 0, "Stop : plus de barre");

    ft::section ("6. Case qui joue : dans la barre du haut seulement (plus de colonne eclairee) ; Drums puis Piano Roll");
    w->lengthBox->setValue (32);
    w->showLeftTab (8);
    ft::wait (100);
    w->drumsSetBar (0);
    {
        DrumsView* d = w->drumsView;
        d->setPlaying (true);
        d->setPlayRow (2);
        d->setPlayPos (-1);
        const QImage img = d->grab().toImage();
        const QRectF now = d->cellRect (5, 2), other = d->cellRect (5, 3);
        const QColor a = img.pixelColor (now.center().toPoint()), b = img.pixelColor (other.center().toPoint());
        ft::check (a == b, QString ("case du pas qui joue = case voisine (%1 / %2)").arg (a.name(), b.name()));
        const QColor head = img.pixelColor (QPoint ((int) now.center().x(), 6)), headOther = img.pixelColor (QPoint ((int) other.center().x(), 6));
        ft::check (head == headOther, QString ("barre du haut : pas de marque (16 h) (%1 / %2)").arg (head.name(), headOther.name()));
        img.save ("a2_drums_head.png");
        d->setPlaying (false);
    }
    w->showLeftTab (2);
    ft::wait (100);
    {
        PianoRollView* r = w->pianoRoll;
        r->setZoomX (100);
        r->setPlaying (true);
        r->setPlayRow (4);
        r->setPlayPos (-1);
        const QImage img = r->grab().toImage();
        const double cw = (r->width() - 44) / double (r->visibleRows());
        const int xNow = (int) (44 + 4.5 * cw), xOther = (int) (44 + 6.5 * cw), y = 18 + (r->height() - 18) / 3;
        const QColor a = img.pixelColor (xNow, y), b = img.pixelColor (xOther, y);
        ft::check (a == b, QString ("Piano Roll : colonne qui joue = colonne voisine (%1 / %2)").arg (a.name(), b.name()));
        ft::check (img.pixelColor (xNow, 9) == img.pixelColor (xOther, 9), "Piano Roll : pas de marque dans la barre du haut (16 h)");
        img.save ("a2_roll_head.png");
        r->setPlaying (false);
    }

    ft::section ("7. Settings > General > Playhead line : 60 / 30 / 15 images/s");
    {
        std::unique_ptr<QWidget> page (w->prefGeneral());
        auto* box = page->findChild<QComboBox*> ("playheadFps");
        ft::check (box && box->count() == 3 && box->currentData().toInt() == 30, "liste : 3 choix, Normal (30) par defaut");
        if (box)
        {
            box->setCurrentIndex (0);
            emit box->activated (0);
        }
        ft::check (w->playFrame.interval() == 16 && QSettings().value ("view/playheadFps").toInt() == 60, "Smooth : 60 images/s, retenu");
        w->setPlayheadFps (15);
        ft::check (w->playFrame.interval() == 66 && w->playheadFps() == 15, "Light : 15 images/s");
        w->setPlayheadFps (30);
    }

    ft::section ("8. Drums : plus de message « Point size <= 0 » (police en pixels)");
    {
        static int sizeWarnings = 0;
        sizeWarnings = 0;
        const QtMessageHandler before = qInstallMessageHandler ([] (QtMsgType, const QMessageLogContext&, const QString& m)
        {
            if (m.contains ("Point size <= 0"))
                ++sizeWarnings;
        });
        w->showLeftTab (8);
        ft::wait (50);
        w->drumsView->grab();
        qInstallMessageHandler (before);
        ft::check (sizeWarnings == 0, QString ("aucun message en dessinant Drums (%1)").arg (sizeWarnings));
    }

    return ft::finish ("a2_test");
})
