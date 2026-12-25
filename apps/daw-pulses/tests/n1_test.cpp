// N1 (25/12) : Live Notes : les notes de la scene en tres gros, une ligne apres l'autre sur la duree du bloc (2b) ; molette, fleches, < > :
// a la main jusqu'au bloc suivant (3a) ; N1a : un texte ecrit d'un seul trait defile, fleches des l'ouverture ; hors PLAY SONG, rien ne bouge tout seul ; ferme au depart ; ancienne disposition.
#include "harness.h"
#define private public
#define protected public
#include "live_notes.h"
#undef private
#undef protected

namespace
{
void press (MainWindow& w, int key, Qt::KeyboardModifiers m = {}, const QString& text = {})
{
    QKeyEvent e (QEvent::KeyPress, key, m, text);
    QApplication::sendEvent (&w, &e);
    QKeyEvent r (QEvent::KeyRelease, key, m, text);
    QApplication::sendEvent (&w, &r);
}
void click (QWidget* v)
{
    const QPointF p (v->width() / 2.0, v->height() / 2.0);
    QMouseEvent a (QEvent::MouseButtonPress, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent (v, &a);
    QMouseEvent b (QEvent::MouseButtonRelease, p, v->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, {});
    QApplication::sendEvent (v, &b);
}
void wheel (QWidget* v, int notches)
{
    const QPointF p (100, 100);
    QWheelEvent e (p, v->mapToGlobal (p), {}, { 0, 120 * notches }, Qt::NoButton, {}, Qt::NoScrollPhase, false);
    QApplication::sendEvent (v, &e);
}
bool until (const std::function<bool()>& ok, int ms = 9000)
{
    QElapsedTimer t;
    t.start();
    while (! ok() && t.elapsed() < ms)
        ft::wait (5);
    return ok();
}
}

FT_TEST_MAIN ("n1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    using F = LiveNotes::Follow;
    constexpr int kLayout = 12;                      // kLayoutVersion (main_window_local.h)
    seq::Pattern p;
    p.length = 16;
    p.rows[0][0] = seq::Cell { 60, 100, 1, 0 };
    for (int i = 0; i < 4; ++i)
        sq.setPatternAt (0, i, p);
    const auto scene = [&] (int i, const char* name, const QString& important, const QString& notes)
    {
        seq::Scene s;
        s.used = true;
        s.name = name;
        s.pattern[0] = i;
        s.memo = { important.toStdString(), notes.toStdString() };
        sq.setScene (i, s);
    };
    const QString eight = QString::fromUtf8 ("Entrer fort sur le 1\nGuitare : accords ouverts, laisser sonner\n\nVoix : la phrase deux fois, puis tenir\nMesure 5 : montée de caisse claire\n"
                                             "Mesure 6 : ouvrir le filtre du synthé\nMesure 7 : tout couper sauf la basse\nRegarder le batteur pour le break\nDernière mesure : préparer la pédale\n\n");
    scene (0, "Intro", "", "un\ndeux");
    scene (2, "Refrain", QString::fromUtf8 ("Doubler la basse à l'octave"), eight);
    scene (3, "Pont", "Batterie seule, 4 mesures", "trois\nquatre");
    scene (1, "Vide", "", "");
    sq.setSong ({ { 0, 1, 1 }, { 2, 1, 8 }, { 3, 1, 4 }, { 1, 1, 4 } });
    w->bpmBox->setValue (240);                       // 16 lignes = 1 s
    w->metroButton->setChecked (false);
    w->resize (1470, 900);
    ft::wait (300);
    auto* v = w->notesView;

    ft::section ("1. Fermee au depart ; menu View > Live Notes");
    ft::check (! w->liveNotesDock->isVisible(), "pas un onglet de plus tant qu'on ne la demande pas");
    QAction* menu = nullptr;
    for (auto* a : w->findChildren<QAction*>())
        if (a->text() == "Live Notes" && a->shortcut() == QKeySequence ("Ctrl+Shift+L"))
            menu = a;
    ft::check (menu != nullptr, "dans le menu View, avec son raccourci");
    const int least = w->minimumSizeHint().width();
    menu->trigger();
    ft::wait (400);
    ft::check (! v->visibleRegion().isEmpty() && w->tabifiedDockWidgets (w->notesDock).contains (w->liveNotesDock), "ouverte : un onglet a cote de Notes");
    ft::check (w->minimumSizeHint().width() <= least, QString ("la fenetre peut rester aussi etroite : %1, avant %2").arg (w->minimumSizeHint().width()).arg (least));
    w->liveNotesDock->setFloating (true);
    w->liveNotesDock->resize (1280, 748);
    ft::wait (400);

    ft::section ("2. A l'arret, PLAY SONG : le bloc du curseur");
    w->setSongMode (true);
    sq.songSeekRow (16);
    ft::check (until ([&] { return v->now.title == "S03 Refrain"; }), "la scene du bloc");
    ft::check (v->line() == 0 && v->now.lines.size() == 9 && v->texts.size() == 8, "premiere ligne ; la ligne vide se voit mais ne compte pas");
    ft::check (v->now.important.startsWith ("Doubler") && v->now.nextTitle == "S04 Pont" && v->now.nextImportant == "Batterie seule, 4 mesures", "Important, scene suivante et son Important");
    ft::check (v->now.bars == "bar 1 of 8" && v->now.time == "0:01 / 0:17", v->now.bars + "  " + v->now.time);

    ft::section ("3. En lecture : une ligne par mesure (8 lignes, 8 mesures)");
    w->transport->play();
    QStringList bad;
    std::set<int> seen;
    for (int k = 0; k < 240; ++k)
    {
        ft::wait (10);
        const auto& n = v->now;
        if (n.title != "S03 Refrain")
            continue;
        const int bar = n.bars.section (' ', 1, 1).toInt();
        if (v->line() != v->texts[(size_t) (bar - 1)])
            bad << QString ("%1:%2").arg (bar).arg (v->line());
        seen.insert (v->line());
    }
    ft::check (seen.size() >= 2 && bad.isEmpty(), QString ("%1 lignes vues, ecarts : ").arg (seen.size()) + bad.join (" "));
    ft::check (v->follow() == F::Auto && v->play->text() == "Pause", "Auto allume");
    v->grab().save ("n1_play.png");

    ft::section ("4. A la main, puis l'automatique revient au bloc suivant");
    const int was = v->line();
    wheel (v, -1);
    ft::check (v->line() > was && v->follow() == F::Held, QString ("molette vers le bas : ligne %1 -> %2").arg (was).arg (v->line()));
    const int held = v->line();
    ft::wait (1300);
    ft::check (v->line() == held, "elle reste ou je l'ai mise");
    v->grab().save ("n1_held.png");
    ft::check (until ([&] { return v->now.title == "S04 Pont"; }) && v->follow() == F::Auto && v->line() == 0, "bloc suivant : Auto, premiere ligne");
    v->autoButton->click();
    ft::check (v->follow() == F::Off, "clic sur Auto : eteint");
    ft::wait (300);
    const int off = v->line();
    ft::check (until ([&] { return v->now.title == "S02 Vide"; }) && v->follow() == F::Off, "bloc suivant : il reste eteint");
    v->autoButton->click();
    ft::check (v->follow() == F::Auto && off == 0, "reclic : allume");
    w->transport->stop();

    ft::section ("5. Fleches du clavier : des l'ouverture, jusqu'a un clic dans une autre vue");
    w->setSongMode (true);
    sq.songSeekRow (16);
    until ([&] { return v->now.title == "S03 Refrain"; });
    ft::check (w->liveKeysOn(), "ouverte par le menu : les fleches marchent, sans clic");
    click (w->pads);
    press (*w, Qt::Key_Right);
    ft::check (v->line() == 0, "clic sur un pad : les fleches ne sont plus pour elle");
    click (v);
    click (w->playButton);
    ft::wait (30);
    click (w->playButton);
    until ([&] { return ! w->transport->playing(); });
    ft::check (w->liveKeysOn(), "clic sur Play en haut : elle les garde");
    sq.songSeekRow (16);
    v->move (-20);
    ft::wait (350);
    click (v);
    press (*w, Qt::Key_Right);
    press (*w, Qt::Key_Right);
    ft::check (v->line() == 3, QString ("droite 2 fois : saute la ligne vide : %1").arg (v->line()));
    press (*w, Qt::Key_Left);
    press (*w, Qt::Key_Greater, Qt::ShiftModifier, ">");
    press (*w, Qt::Key_Less, {}, "<");
    ft::check (v->line() == 1, "gauche, >, <");
    for (int k = 0; k < 20; ++k)
        press (*w, Qt::Key_Down);
    ft::check (v->line() == 8 && ! v->next->isEnabled() && v->back->isEnabled(), "butee en bas");
    ft::check (std::abs (v->scroll - v->target()) < 1 || until ([&] { return std::abs (v->scroll - v->target()) < 1; }), "le defilement arrive");
    v->grab().save ("n1_end.png");
    click (w->pads);
    press (*w, Qt::Key_Up);
    ft::check (v->line() == 8, "clic ailleurs : les fleches ne font plus defiler");

    ft::section ("6. Play : l'automatique reprend ; notes du projet : tout le morceau");
    ft::check (v->follow() == F::Held, "a la main");
    w->transport->play();
    ft::check (until ([&] { return v->follow() == F::Auto; }, 1500), "Play : Auto");
    w->transport->stop();
    w->state.notes.notes = "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nq";
    sq.songSeekRow (16 * 13);
    ft::check (until ([&] { return v->now.whole; }) && v->now.from == "project notes" && v->line() == 13, QString ("scene sans notes : celles du projet, a leur place dans le morceau"));
    seq::Memo pm;
    pm.notes = "du pattern";
    sq.setPatternMemo (0, 1, pm);
    ft::check (until ([&] { return ! v->now.whole; }) && v->now.lines == QStringList { "du pattern" } && v->now.from.startsWith ("pattern "), "notes du pattern de cette scene d'abord");
    ft::check (v->now.nextTitle == "S01 Intro" || v->now.nextTitle == "END", "suivant : " + v->now.nextTitle);

    ft::section ("7. Sans PLAY SONG : rien ne bouge tout seul");
    w->setSongMode (false);
    sq.launchScene (2, false);
    ft::check (until ([&] { return v->now.title == "S03 Refrain" && ! v->now.song; }) && v->line() == 0 && ! v->autoButton->isEnabled(), "scene lancee ; Auto en gris");
    v->move (2);
    w->transport->play();
    ft::wait (1200);
    ft::check (v->line() == 3 && v->now.bars.isEmpty() && v->now.block < 0, "la ligne reste la");
    sq.launchScene (3, true);
    ft::check (until ([&] { return v->now.title == "S04 Pont"; }) && v->line() == 0, "autre scene : premiere ligne");
    w->transport->stop();
    seq::Scene s = sq.scene (3);
    s.memo.notes = "corrige\nen direct";
    sq.setScene (3, s);
    ft::check (until ([&] { return v->now.lines.value (0) == "corrige"; }), "texte ecrit dans l'onglet Notes : il suit");

    ft::section ("8. Tailles : petit panneau, long texte");
    s.memo = { std::string ("Important assez long pour prendre deux lignes entieres dans un petit panneau, et meme davantage si on continue encore un peu"),
               std::string ("Une phrase tres longue qui doit passer a la ligne sans etre coupee au milieu d'un mot, meme quand la vue est petite\nfin\n\nMotinterminable") + std::string (200, 'x') };
    sq.setScene (3, s);
    until ([&] { return v->now.lines.size() == 4; });
    for (const QSize size : { QSize (1280, 748), QSize (420, 300), QSize (1900, 1000), QSize (900, 260) })
    {
        w->liveNotesDock->resize (size);
        ft::wait (100);
        v->move (-10);
        v->move (1);
        bool inside = true;
        for (auto* b : { v->back, v->next, v->autoButton, v->play })
            inside = inside && v->rect().contains (b->geometry()) && b->width() >= b->fontMetrics().horizontalAdvance (b->text());
        const auto& row = v->rows[(size_t) v->line()];
        until ([&] { return std::abs (v->scroll - v->target()) < 1; }, 500);
        ft::check (inside && v->body.height() > 40 && row.y - v->scroll >= -1 && row.y - v->scroll < v->body.height() - 10,
                   QString ("%1 x %2 : boutons entiers, ligne en cours visible, texte %3 px de haut").arg (size.width()).arg (size.height()).arg (v->body.height()));
        const double room = v->width() - 64 * v->unit();
        QString all;                                 // tout le texte est la, mots entiers sauf celui qui ne tient pas
        for (const auto& l : v->rows)
            if (l.source == 0)
                all += (all.isEmpty() ? "" : " ") + l.text;
        const QFontMetricsF big (v->sized (42, true));
        const bool fits = std::all_of (v->rows.begin(), v->rows.end(), [&] (const auto& l) { return big.horizontalAdvance (l.text) <= room + 1; });
        ft::check (all == v->now.lines[0] && fits, "mots entiers, rien ne depasse a droite");
        const QFont f = v->sized (v->amberPx, true);
        ft::check (QFontMetricsF (f).boundingRect (QRectF (0, 0, room, 1e5), LiveNotes::wrapFlags (v->now.important, f, room), v->now.important).height() < v->amber.height(), "point important en entier");
        v->grab().save (QString ("n1_%1.png").arg (size.width()));
    }

    ft::section ("9. N1a : texte ecrit d'un seul trait : il defile en entier, a la main et en Auto");
    w->liveNotesDock->resize (1280, 748);
    const QString para = QString ("Un long texte ecrit d'un seul trait sans retour a la ligne, comme dans un message. ").repeated (14).trimmed();
    scene (2, "Refrain", "", para);
    w->setSongMode (true);
    sq.songSeekRow (16);
    until ([&] { return v->now.lines == QStringList { para }; });
    const int many = (int) v->texts.size();
    ft::check (many > 8 && v->next->isEnabled(), QString ("%1 lignes affichees, bouton > actif").arg (many));
    v->next->click();
    ft::check (v->line() == 1, "> : la ligne affichee suivante");
    v->move (100);
    until ([&] { return std::abs (v->scroll - v->target()) < 1; }, 500);
    ft::check (v->line() == many - 1 && v->rows.back().y + v->rows.back().h - v->scroll <= v->body.height() + 1, "la fin du texte se lit");
    v->grab().save ("n1_para.png");
    v->autoButton->click();
    w->transport->play();
    std::set<int> passed;
    until ([&] { if (v->now.title == "S03 Refrain") passed.insert (v->line()); return v->now.title == "S04 Pont"; }, 12000);
    ft::check ((int) passed.size() == many, QString ("en Auto : %1 lignes sur %2 pendant le bloc").arg (passed.size()).arg (many));
    w->transport->stop();
    scene (2, "Refrain", "", "court\n" + para + "\nfin");
    until ([&] { return v->now.lines.size() == 3; });
    ft::check (std::abs (v->rows[1].at - 1 / 3.0) < 1e-6 && std::abs (v->rows.back().at - 2 / 3.0) < 1e-6, "chaque ligne tapee garde la meme duree");
    v->move (-100);
    v->move (6);
    const double was2 = v->rows[(size_t) v->line()].at;
    w->liveNotesDock->resize (700, 500);
    ft::wait (100);
    ft::check (std::abs (v->rows[(size_t) v->line()].at - was2) < 0.05, "autre taille : elle garde sa place dans le texte");

    ft::section ("10. Disposition enregistree avant (sans cette vue), vues Live et Mix");
    w->setSongMode (false);
    w->liveNotesDock->setFloating (false);
    w->liveNotesDock->hide();
    const QByteArray old = [&]                       // une fenetre qui ne connait pas le panneau : son nom change
    {
        w->liveNotesDock->setObjectName ("inconnu");
        const QByteArray b = w->saveState (kLayout);
        w->liveNotesDock->setObjectName ("liveNotesDock");
        return b;
    }();
    w->restoreState (old, kLayout);
    ft::wait (100);
    ft::check (! w->liveNotesDock->isVisible(), "ancienne disposition : toujours fermee");
    menu->trigger();
    ft::wait (200);
    ft::check (! v->visibleRegion().isEmpty() && w->tabifiedDockWidgets (w->notesDock).contains (w->liveNotesDock), "le menu l'ouvre a cote de Notes");
    const QByteArray with = w->saveState (kLayout);
    for (const char* view : { "Live", "Mix", "Default" })
    {
        w->applyView (view);
        ft::wait (200);
        ft::check (! w->liveNotesDock->isVisible(), QString ("vue %1 : comme avant").arg (view));
    }
    w->restoreState (with, kLayout);
    ft::wait (200);
    ft::check (w->liveNotesDock->isVisible(), "disposition enregistree avec elle : elle revient");
    w->resize (1470, 900);
    ft::wait (300);
    w->grab().save ("n1_window.png");
})
