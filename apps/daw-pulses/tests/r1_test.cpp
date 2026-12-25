// R1 (25/12) : FOLLOW tourne aussi les pages quand la vue Scene Grid est a l'ecran ; bandeau de la vue Song et compteur qui ne
// bougent plus avec les chiffres ; « S03 Refrain » ; bouton Rpt plus etroit ; Fuzzy Test Kit devenu Fuzzy Base Kit.
#include "harness.h"
#include "pattern_bar.h"
#include "song_view.h"

#include <QTextDocumentFragment>

FT_TEST_MAIN ("r1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto* bar = w->patternBar;
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
    for (int i : { 0, 3, 20, 40 })
        sq.setPatternAt (0, i, p);
    seq::Scene sc;
    sc.used = true;
    sc.pattern[0] = 0;
    sq.setScene (0, sc);
    sq.setScene (18, sc);
    w->bpmBox->setValue (300);
    w->metroButton->setChecked (false);
    const auto play = [&] (int slot) { sq.selectPattern (0, slot, true); ft::wait (1100); };

    ft::section ("1. FOLLOW avec la Scene Grid a l'ecran");
    w->setViewFollow (true);
    w->resize (1600, 950);
    w->sceneDock->show();
    w->sceneDock->raise();
    ft::wait (100);
    w->refreshMaschine();
    ft::check (w->gridShown() && w->gridOnScreen, "la Scene Grid est devant");
    sq.selectPattern (0, 0, false);
    w->transport->play();
    ft::wait (200);
    play (20);
    ft::check (sq.currentPattern (0) == 20 && bar->patternBank == 1, QString ("pattern 21 : page 2 (%1)").arg (bar->patternBank + 1));
    play (40);
    ft::check (bar->patternBank == 2, "pattern 41 : page 3");
    bar->patternBank = 0;
    ft::wait (400);
    ft::check (bar->patternBank == 0, "page tournee a la souris : elle reste (1a)");
    play (20);
    ft::check (bar->patternBank == 1, "jusqu'au prochain changement");
    sq.launchScene (18, true);
    ft::wait (1100);
    ft::check (sq.currentScene() == 18 && bar->sceneBank == 1, "scene 19 : page 2 des scenes");

    ft::section ("2. La grille de la Maschine garde ses pages (sous les pads)");
    w->setMaschineMode (MainWindow::ModePattern);
    if (! w->gridOn)
        w->gridOnOff();
    ft::wait (60);
    ft::check (w->gridActive(), "SCENE GRID en mode PATTERN");
    const int before = bar->patternBank;
    play (before == 2 ? 0 : 40);
    ft::check (bar->patternBank == before, "le pattern change : les pads ne bougent pas");
    w->gridOnOff();
    w->setMaschineMode (MainWindow::ModeNone, true);
    ft::wait (300);
    ft::check (bar->patternBank == sq.currentPattern (0) / 16, "grille quittee : la page de ce qui joue");
    w->patternHeld = true;                           // PATTERN tenu devant la grille : les pads mettent des patterns dans la scene
    const int held = bar->patternBank;
    play (held == 0 ? 40 : 0);
    ft::check (bar->patternBank == held, "PATTERN tenu : rien ne bouge");
    w->patternHeld = false;
    w->transport->stop();
    ft::wait (60);

    ft::section ("3. Bandeau de la vue Song : rien ne bouge du debut a la fin");
    const char* names[4] { "Fin", "Un couplet assez long", "Refrain", "Pont" };
    std::vector<seq::SongEntry> song (12);
    for (int i = 0; i < 4; ++i)
    {
        sc.name = names[i];
        sq.setScene (i, sc);
    }
    for (int i = 0; i < 12; ++i)
    {
        song[(size_t) i].scene = i % 4;
        song[(size_t) i].bars = i % 3 == 0 ? 12 : 4;
    }
    sq.setSong (song);
    w->setSongMode (true);
    w->bpmBox->setValue (117);
    w->showLeftTab (6);
    w->songDock->show();
    w->songDock->raise();
    ft::wait (100);
    auto* b = dynamic_cast<SongBanner*> (w->songView->banner);
    ft::check (b != nullptr, "le bandeau");
    int total = 0;
    for (const auto& e : song)
        total += sq.entryRows (e);
    for (int width : { 1500, 1100, 800, 620 })
    {
        b->setFixedWidth (width);
        QList<double> at;
        for (int row = 0; row < total; row += 7)
        {
            sq.songSeekRow (row);
            b->grab();
            if (! at.contains (b->barX))
                at << b->barX;
        }
        ft::check (at.size() == 1 && (at[0] > 0 || width < 700), QString ("%1 px : la barre part toujours du meme endroit (%2 place(s), %3)").arg (width).arg (at.size()).arg (at.value (0)));
    }
    b->setFixedWidth (1200);
    QImage sheet (1200, 4 * 54, QImage::Format_RGB32);
    sheet.fill (Qt::black);
    {
        QPainter g (&sheet);
        int y = 0;
        for (int row : { 0, 200, 420, total - 20 })
        {
            sq.songSeekRow (row);
            g.drawPixmap (0, y, b->grab());
            y += 54;
        }
    }
    sheet.save ("r1_bandeau.png");
    b->setMinimumWidth (0);
    b->setMaximumWidth (QWIDGETSIZE_MAX);

    ft::section ("4. Compteur : S03 Refrain");
    const auto text = [&] { return QTextDocumentFragment::fromHtml (w->counterLabel->text()).toPlainText(); };
    const auto fits = [&] { return QFontMetrics (w->counterLabel->font()).horizontalAdvance (text()) + 22 <= w->counterLabel->width(); };
    w->resize (2300, 950);
    ft::wait (120);
    sq.songSeekRow (0);
    w->refreshCounter (0);
    ft::check (text().contains ("Block  1/12") && text().endsWith ("S01 Fin"), "PLAY SONG, grand ecran : " + text());
    if (auto* t = w->findChild<QFrame*> ("transport")) t->grab().save ("r1_barre.png");
    const int size = (int) text().size();
    sq.songSeekRow (total - 2);
    w->refreshCounter (0);
    ft::check (text().contains ("Block 12/12") && text().size() == size + 1, "bloc 12 : seul le nom de la scene change la longueur : " + text());
    w->resize (1470, 900);
    ft::wait (150);
    w->refreshCounter (0);
    ft::check (text().contains ("B12") && text().contains ("S04") && ! text().contains ("SCENE") && fits(), "ecran du M2 : " + text());
    if (auto* t = w->findChild<QFrame*> ("transport")) t->grab().save ("r1_barre_m2.png");
    for (int width : { 1430, 1470, 1512, 1600, 1728, 1900 })
    {
        w->resize (width, 900);
        ft::wait (120);
        bool all = true, scene = true;
        for (int row = 0; row < total; row += 24)
        {
            sq.songSeekRow (row);
            w->refreshCounter (0);
            ft::wait (5);
            int e = 0, in = 0;
            sq.songPosition (e, in);
            all = all && fits();
            scene = scene && text().contains (QString ("S0%1").arg (song[(size_t) e].scene + 1));
        }
        ft::check (all && scene, QString ("%1 px : la scene toujours la, rien de coupe : %2").arg (width).arg (text()));
    }
    w->setSongMode (false);
    w->resize (1800, 900);
    sq.launchScene (2, false);
    ft::wait (120);
    w->refreshCounter (0);
    ft::check (text().contains ("S03 Refrain") && ! text().contains ("SCENE"), "sans PLAY SONG : " + text());
    PatternBar::namesOnly = true;
    w->refreshCounter (0);
    ft::check (text().contains ("Refrain") && ! text().contains ("S03"), "Names Only : le nom seul : " + text());
    PatternBar::namesOnly = false;

    ft::section ("5. Bouton Rpt");
    auto* r = w->repeatButton;
    QFont bold = r->font();
    bold.setBold (true);
    ft::check (r->width() < QFontMetrics (r->font()).horizontalAdvance ("Rpt 1/32T L") + 30, QString ("plus etroit qu'avant : %1 px").arg (r->width()));
    for (bool on : { false, true })
    {
        w->setNoteRepeat (on);
        const QString keep = r->text();
        r->setText ("Rpt 1/32T");
        ft::check (r->sizeHint().width() <= r->width(), QString ("Rpt 1/32T tient, %1 (%2 / %3 px)").arg (on ? "allume" : "eteint").arg (r->sizeHint().width()).arg (r->width()));
        r->setText (keep);
    }
    w->noteRepeat->lock = true;
    w->refreshRepeatButton();
    const QImage locked = r->grab().toImage();
    ft::check (r->property ("locked").toBool() && ! r->text().contains ('L'), "LOCK : sans le L : " + r->text());
    ft::check (locked.pixelColor (r->width() / 2, 0) == QColor (0xfc, 0x8c, 0x28), "contour orange");
    locked.save ("r1_rpt_lock.png");
    w->noteRepeat->lock = false;
    w->refreshRepeatButton();
    ft::check (! r->property ("locked").toBool() && r->grab().toImage().pixelColor (r->width() / 2, 0) != QColor (0xfc, 0x8c, 0x28), "LOCK coupe : le contour part");
    w->setNoteRepeat (false);

    ft::section ("6. Fuzzy Base Kit");
    const QString kit = MainWindow::listKits().filter ("Fuzzy Base Kit").value (0);
    ft::check (! kit.isEmpty() && MainWindow::listKits().filter ("Fuzzy Test Kit").isEmpty(), "dans la liste, sous son nouveau nom");
    const QString now = kit + "/01 Kick.wav";
    QString old = now;
    old.replace ("Fuzzy Base Kit", "Fuzzy Test Kit");
    ft::check (Project::renamedKit (old) == now && Project::absolutePath (old, "/tmp") == now, "ancien chemin : le meme son");
    ft::check (Project::renamedKit ("/ailleurs/Fuzzy Test Kit/01 Kick.wav") == "/ailleurs/Fuzzy Test Kit/01 Kick.wav", "rien a cet endroit : chemin garde (fichier introuvable, comme avant)");
    QTemporaryDir dir;
    QDir (dir.path()).mkpath ("Fuzzy Test Kit");
    QDir (dir.path()).mkpath ("Fuzzy Base Kit");
    QFile::copy (now, dir.path() + "/Fuzzy Test Kit/01 Kick.wav");
    QFile::copy (now, dir.path() + "/Fuzzy Base Kit/01 Kick.wav");
    ft::check (Project::renamedKit (dir.path() + "/Fuzzy Test Kit/01 Kick.wav") == dir.path() + "/Fuzzy Test Kit/01 Kick.wav", "l'ancien fichier existe encore (copie sur le M2) : il reste choisi");
    // un vrai projet d'avant
    w->state.samples[0] = old;
    w->project.fromApp (sq, w->state, 120);
    const QString file = dir.path() + "/ancien.fuzzy";
    QFile f (file);
    ft::check (f.open (QIODevice::WriteOnly) && f.write (w->project.text()) > 0, "projet d'avant ecrit");
    f.close();
    w->openProjectFile (file);
    ft::wait (100);
    ft::check (w->state.samples[0] == now && w->missingFiles().isEmpty(), "projet d'avant ouvert : son retrouve, rien d'introuvable : " + w->state.samples[0]);
})
