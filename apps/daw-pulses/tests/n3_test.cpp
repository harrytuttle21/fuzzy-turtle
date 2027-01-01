// N3 (31/12, 0.9.38) : Live Notes et Setlist : Intro, Verse, Chorus, Bridge, Outro de la fiche du projet, dans un bloc fixe au-dessus du
// texte (1a), aussi quand la scene a ses notes (2a) ; la partie en cours en blanc d'apres le nom de la scene (3a).
#include "harness.h"

FT_TEST_MAIN ("n3_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& sq = w->sequencer;
    auto* v = w->notesView;

    ft::section ("Le nom de la scene");
    struct Case { const char* name; int want; };
    for (const Case& c : std::vector<Case> { { "Intro", 0 }, { "VERSE 2", 1 }, { "Couplet2", 1 }, { "Chorus", 2 }, { "refrain-B", 2 }, { "Pont", 3 }, { "Bridge", 3 }, { "Outro", 4 }, { "Fin", 4 },
                                             { "Fin refrain", 2 }, { "Pre-chorus", -1 }, { "Pr\u00e9 refrain", -1 }, { "Final", 4 }, { "Break", -1 }, { "Fine", -1 }, { "", -1 }, { "Universe", -1 } })
        ft::check (LiveNotes::sectionOf (QString::fromUtf8 (c.name)) == c.want, QString ("%1 : %2").arg (QString::fromUtf8 (c.name)).arg (LiveNotes::sectionOf (QString::fromUtf8 (c.name))));

    ft::section ("Rien de rempli : comme avant");
    w->project.name = "06-GAZA";
    w->bpmBox->setValue (95);
    w->state.notes.important = "intro Guitare";
    w->state.notes.notes = QString::fromUtf8 ("démarrage Stéf");
    w->showLiveNotes();
    w->liveNotesDock->setFloating (true);
    w->liveNotesDock->resize (1280, 720);
    ft::wait (300);
    const double before = v->body.top();
    ft::check (v->parts.empty() && std::abs (before - v->amber.bottom()) < 0.01, "pas de bloc, le texte touche la phrase orange");

    ft::section ("Les champs de sa capture");
    w->state.notes.chords = { "guitare sule", "Dm - F -  Bb - Dm - Dm  - F  - Bb - Piano", "A A# C# D oud", "D G E F G  oud2", "Atmos" };
    ft::wait (400);
    ft::check (v->parts.size() == 5 && v->now.section == -1 && v->body.top() > before + 100, "cinq lignes, au-dessus du texte ; aucun repere sans scene");
    ft::check (! v->partsWrap && v->parts[0].text.left() == v->parts[4].text.left(), "une colonne, alignee");
    v->grab().save ("n3_projet.png");
    w->state.notes.chords[3].clear();
    ft::wait (400);
    ft::check (v->parts.size() == 4, "Bridge vide : il ne prend pas de place");
    w->state.notes.chords[3] = "D G E F G  oud2";

    ft::section ("Une scene avec ses notes : les champs restent ; repere");
    const auto scene = [&] (int i, const char* name, const char* text)
    {
        seq::Scene s;
        s.used = true;
        s.name = name;
        s.pattern[0] = 0;
        s.memo = { "", text };
        sq.setScene (i, s);
    };
    scene (0, "Couplet 2", "Ligne A\nLigne B\nLigne C\nLigne D\nLigne E\nLigne F\nLigne G\nLigne H");
    scene (1, "Break", "Tout couper");
    sq.launchScene (0, false);
    ft::wait (400);
    ft::check (v->now.lines.size() == 8 && v->parts.size() == 5 && v->now.section == 1, "Couplet 2 : ses notes, les champs, Verse en blanc");
    v->grab().save ("n3_couplet.png");
    ft::check (v->line() == v->texts.front() && v->scroll == 0, "premiere ligne : en haut du texte, pas dans le fondu");
    const double fixed = v->parts[0].text.top();
    v->move (6);
    ft::wait (300);
    ft::check (v->scroll > 1 && v->parts[0].text.top() == fixed, "le texte defile, le bloc ne bouge pas");
    sq.launchScene (1, false);
    ft::wait (400);
    ft::check (v->now.section == -1, "Break : aucun repere");
    sq.launchScene (0, false);
    w->state.notes.chords[1].clear();
    ft::wait (400);
    ft::check (v->now.section == -1 && v->parts.size() == 4, "Couplet 2, Verse vide : aucun repere");
    w->state.notes.chords[1] = "Dm - F -  Bb - Dm - Dm  - F  - Bb - Piano";

    ft::section ("Toutes les tailles : rien ne deborde, le texte garde de la place");
    for (const QSize s : { QSize (1920, 1080), QSize (1280, 720), QSize (1068, 300), QSize (640, 360), QSize (420, 700), QSize (300, 240) })
    {
        w->liveNotesDock->resize (s);
        ft::wait (350);
        bool in = true;
        for (const auto& p : v->parts)
            in = in && p.text.right() <= v->width() + 1 && p.text.bottom() <= v->chords.bottom() + 1;
        for (size_t i = 1; i < v->parts.size(); ++i)
            in = in && ! v->parts[i].text.intersects (v->parts[i - 1].text);
        ft::check (in && v->body.height() >= v->height() * 0.12, QString ("%1 x %2 : lettres de %3 points, texte %4 points de haut").arg (v->width()).arg (v->height()).arg (v->sized (v->partsPx, true).pixelSize()).arg (v->body.height()));
        v->grab().save (QString ("n3_%1.png").arg (s.width()));
    }
    w->state.notes.chords[2] = QString ("Dm Bb F C ").repeated (14);
    w->liveNotesDock->resize (1280, 720);
    ft::wait (400);
    ft::check (v->partsWrap && v->parts.size() == 5, "un champ tres long : sur plusieurs lignes, pas coupe");
    v->grab().save ("n3_long.png");
    w->state.notes.chords[2] = "A A# C# D oud";

    ft::section ("A- / A+, comme dans l'onglet Notes");
    ft::wait (400);                                  // le champ long est parti de la vue
    {
        const auto px = [v] (double p) { return v->sized (p, true).pixelSize(); };
        const int text = px (v->bodyPx), part = px (v->partsPx), amber = v->amber.height();
        v->bigger->click();
        v->bigger->click();
        ft::wait (60);
        ft::check (px (v->bodyPx) > text * 1.3 && px (v->partsPx) > part * 1.2, QString ("A+ deux fois : texte %1 -> %2, parties %3 -> %4").arg (text).arg (px (v->bodyPx)).arg (part).arg (px (v->partsPx)));
        v->grab().save ("n3_grand.png");
        const auto wheel = [v] (int notches)
        {
            const QPointF p (100, 300);
            QWheelEvent e (p, v->mapToGlobal (p), {}, { 0, 120 * notches }, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent (v, &e);
        };
        const int at = v->placeOf (v->line());
        wheel (-1);
        wheel (-1);
        ft::check (px (v->bodyPx) == text && px (v->partsPx) == part && v->placeOf (v->line()) == at, "Cmd + molette : retour a la taille normale, le texte n'a pas defile");
        ft::check (std::abs (v->amber.height() - amber) < 1, "la phrase orange aussi");
        for (int k = 0; k < 12; ++k)
            v->bigger->click();
        ft::check (! v->bigger->isEnabled() && v->smaller->isEnabled(), "au plus grand : A+ s'eteint");
        for (const QSize s : { QSize (1280, 720), QSize (1068, 300), QSize (420, 700), QSize (300, 240) })
        {
            w->liveNotesDock->resize (s);
            ft::wait (200);
            bool in = v->smaller->geometry().left() >= 0;
            for (const auto& p : v->parts)
                in = in && p.text.right() <= v->width() + 1 && p.text.bottom() <= v->chords.bottom() + 1;
            ft::check (in && v->body.height() > 20, QString ("au plus grand, %1 x %2 : parties %3, texte %4 points, %5 de haut").arg (v->width()).arg (v->height()).arg (px (v->partsPx)).arg (px (v->bodyPx)).arg (v->body.height()));
            v->grab().save (QString ("n3_max_%1.png").arg (s.width()));
        }
        w->liveNotesDock->resize (1280, 720);
        for (int k = 0; k < 12; ++k)
            v->smaller->click();
        ft::check (! v->smaller->isEnabled() && px (v->bodyPx) < text && px (v->partsPx) < part, "au plus petit : A- s'eteint");
        v->grab().save ("n3_min.png");
        LiveNotes again;
        ft::check (again.zoomAt == 0, "la taille est gardee");
        for (int k = 0; k < 3; ++k)
            v->bigger->click();
    }

    ft::section ("La vue Setlist : le meme bloc");
    {
        QTemporaryDir tmp;
        QSettings().setValue ("projectsDir", tmp.path());
        w->setlistCreate ("Concert");
        w->setlistView->setEditing (false);
        w->showSetlist();
        w->setlistDock->setFloating (true);
        w->setlistDock->resize (1280, 800);
        ft::wait (400);
        auto* n = w->setlistView->notes;
        ft::check (n->isVisible() && n->parts.size() == 5 && n->now.section == 1, "vue detachee : cinq lignes, Verse en blanc");
        w->setlistView->grab().save ("n3_setlist.png");
        const double small = n->bodyPx;
        w->setlistView->biggerButton->click();
        w->setlistView->biggerButton->click();
        ft::wait (60);
        ft::check (n->bodyPx > small && v->zoomAt == 3 && n->zoomAt == 5, "A+ de la Setlist : sa taille a elle, Live Notes ne bouge pas");
        w->setlistView->grab().save ("n3_setlist_grand.png");
        w->setlistView->listButton->click();
        w->setlistView->notesButton->click();
        ft::check (! w->setlistView->biggerButton->isVisible(), "sans les notes : pas de A- / A+");
        w->setlistView->listButton->click();
        w->setlistView->notesButton->click();
        w->setlistDock->setFloating (false);
        w->showSetlist();
        w->setlistView->notesButton->click();
        ft::wait (400);
        ft::check (w->setlistView->compact() && n->isVisible() && n->parts.size() == 5 && n->body.height() > 40, QString ("dans la fenetre : texte %1 points de haut").arg (n->body.height()));
        w->setlistView->grab().save ("n3_setlist_petit.png");
    }
    w->project.fromApp (sq, w->state, w->bpmBox->value());
    w->project.markSaved();
})
