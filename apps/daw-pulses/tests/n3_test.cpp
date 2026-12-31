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
