// V6w (12/12) : petits defauts.
// 1. Piano Roll (V6w2) : barre du haut sur 2 lignes ; la 2e = la barre de Patterns / Tracker
//    (Length ... SEMI / OCT) puis Zoom ; plus rien de coupe a droite (avant, sur une ligne :
//    SEMI +, OCT -, OCT + et Zoom coupes a 1 332 px, Zoom V meme a 1 625 px).
// 2. Multi : fondus qui remplissent le bloc : 2 poignees cote a cote, chacune attrapable.
// 3. Song : un bloc raccourci ne laisse plus le curseur hors de son bloc (debut de son bloc).
// 4. Mute / Solo : seulement les sons qui changent sont envoyes au moteur (garde de la V6s3).
#include "harness.h"
#include "multi_view.h"
#include <QSlider>

namespace {

// Le widget est-il montre en entier dans le panneau du Piano Roll ?
bool inside (QWidget* panel, QWidget* c)
{
    const QPoint p = c->mapTo (panel, QPoint (0, 0));
    QWidget* win = panel->window();                  // le panneau lui-meme peut depasser de la fenetre
    const QPoint q = c->mapTo (win, QPoint (0, 0));
    return c->isVisible() && p.x() >= 0 && p.x() + c->width() <= panel->width()
           && q.x() + c->width() <= win->width() && c->width() >= c->minimumSizeHint().width();
}

QSlider* zoomSlider (QWidget* panel, const QString& tipStart)
{
    for (auto* s : panel->findChildren<QSlider*>())
        if (s->toolTip().startsWith (tipStart))
            return s;
    return nullptr;
}

} // namespace

FT_TEST_MAIN ("v6w_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto* tabs = ft::topTabs (*w);
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText (i) == "Piano Roll")
            tabs->setCurrentIndex (i);
    QWidget* panel = w->rollTitle->parentWidget();

    ft::section ("1. Piano Roll : barre du haut sur 2 lignes, entiere");
    QSlider* zoomH = zoomSlider (panel, "Horizontal zoom");
    QSlider* zoomV = zoomSlider (panel, "Vertical zoom");
    ft::check (zoomH && zoomV, "les 2 curseurs de zoom existent");
    for (const int width : { 1625, 1332 })
    {
        w->resize (width, 980);
        ft::wait (300);
        QStringList cut;
        for (const QString& text : { QString ("Roll"), QString ("Steps"), QString ("Track"), QString ("Select"),
                                     QString ("Snap"), QString ("×2"), QString ("Clear"), QString ("SEMI -"),
                                     QString ("SEMI +"), QString ("OCT -"), QString ("OCT +") })
        {
            QPushButton* b = ft::findButton (*panel, text);
            if (! b || ! inside (panel, b))
                cut << text;
        }
        if (! inside (panel, w->rollEditButton))
            cut << "Edit";
        if (zoomH && ! inside (panel, zoomH))
            cut << "Zoom H";
        if (zoomV && ! inside (panel, zoomV))
            cut << "Zoom V";
        ft::check (cut.isEmpty(), QString ("fenetre %1 px : rien de coupe (%2)").arg (width).arg (cut.join (", ")));
        const auto y = [panel] (QWidget* c) { return c->mapTo (panel, QPoint (0, 0)).y() + c->height() / 2; };
        QPushButton* oct = ft::findButton (*panel, "OCT +");
        QPushButton* roll = ft::findButton (*panel, "Roll");
        ft::check (oct && roll && y (oct) > y (roll) + 10 && y (oct) < w->pianoRoll->mapTo (panel, QPoint (0, 0)).y(),
                   QString ("fenetre %1 px : Transpose en haut, sur la 2e ligne").arg (width));
        ft::check (std::abs (y (w->rollLength) - y (oct)) < 4 && std::abs (y (zoomH) - y (oct)) < 4
                   && std::abs (y (w->rollEditButton) - y (roll)) < 4 && std::abs (y (w->rollSnapButton) - y (roll)) < 4,
                   QString ("fenetre %1 px : Length .. OCT + et Zoom sur la 2e ligne, Edit / Snap sur la 1re").arg (width));
        panel->grab().save (QString ("v6w_piano_roll_%1.png").arg (width));
    }
    QPushButton* steps = ft::findButton (*panel, "Steps");
    steps->click();
    ft::wait (100);
    ft::check (! zoomH->isVisible() && ft::findButton (*panel, "SEMI +")->isVisible(),
               "Steps : Zoom cache (Roll seulement), Transpose garde");
    ft::findButton (*panel, "Roll")->click();
    ft::wait (100);
    ft::check (zoomH->isVisible(), "Roll : Zoom revenu");
    const int z0 = w->pianoRoll->zoomX();
    zoomH->setValue (zoomH->value() + 100);
    ft::check (w->pianoRoll->zoomX() != z0, "le Zoom H agit toujours sur le Roll");

    ft::section ("2. Multi : poignees de fondus cote a cote");
    session::MultiTrack t;
    t.name = "Track 1";
    t.height = 90;
    session::Clip c;
    c.file = "/tmp/v6w.wav";
    c.start = 1;
    c.length = 4;
    c.fadeIn = 2;                                    // 2 s + 2 s = tout le bloc
    c.fadeOut = 2;
    t.clips << c;
    c.start = 7;
    c.fadeIn = 0.5;                                  // bloc ordinaire : poignees a leur place
    c.fadeOut = 1;
    t.clips << c;
    w->state.multi = { t };
    auto* v = w->multiView;
    v->resize (900, 200);
    v->setZoom (100);
    ft::wait (100);
    const QRectF in = v->fadeHandleRect (0, 0, 0), out = v->fadeHandleRect (0, 0, 1);
    ft::check (in.right() < out.left(), QString ("bloc plein : poignees separees (%1-%2 | %3-%4)")
                                            .arg (in.left()).arg (in.right()).arg (out.left()).arg (out.right()));
    const QRectF clip = v->clipRect (0, 0);
    const double meet = clip.left() + 2 * 100.0;     // point de rencontre (2 s a 100 px/s)
    ft::check (in.right() <= meet + 1 && out.left() >= meet - 1, "debut a gauche, fin a droite du point de rencontre");
    int tr = -1, ix = -1;
    ft::check (v->fadeHandleAt (in.center(), tr, ix) == 0 && tr == 0 && ix == 0, "la poignee du debut s'attrape");
    ft::check (v->fadeHandleAt (out.center(), tr, ix) == 1, "la poignee de la fin s'attrape");
    const QRectF in2 = v->fadeHandleRect (0, 1, 0), out2 = v->fadeHandleRect (0, 1, 1);
    const QRectF clip2 = v->clipRect (0, 1);
    ft::check (std::abs (in2.center().x() - (clip2.left() + 50)) < 1 && std::abs (out2.center().x() - (clip2.right() - 100)) < 1,
               "bloc ordinaire : poignees au bout de leur fondu (comme avant)");
    v->grab().save ("v6w_fades.png");
    w->state.multi.clear();

    ft::section ("3. Song : bloc raccourci, curseur au debut de son bloc");
    auto& sq = w->sequencer;
    seq::SongEntry a, b;
    a.bars = 4;
    b.bars = 4;
    sq.setSong ({ a, b });
    const int bar = seq::kRowsPerBar;
    sq.songSeekRow (3 * bar, false);                 // 4e mesure du bloc 1
    ft::check (sq.songCursorRow() == 3 * bar, "curseur a la 4e mesure du bloc 1");
    a.bars = 2;
    sq.setSong ({ a, b });
    ft::check (sq.songCursorRow() == 0, QString ("bloc 1 raccourci a 2 mesures : curseur au debut du bloc 1 (%1)")
                                           .arg (sq.songCursorRow()));
    sq.songSeekRow (bar, false);                     // 2e mesure du bloc 1 (2 mesures)
    a.bars = 3;
    sq.setSong ({ a, b });
    ft::check (sq.songCursorRow() == bar, "bloc qui tient encore le curseur : curseur garde");
    sq.songSeekRow (3 * bar + bar, false);           // bloc 2, 2e mesure
    sq.setSong ({ a });                              // le bloc 2 disparait
    ft::check (sq.songCursorRow() == 0, "bloc du curseur disparu : debut du dernier bloc");
    sq.setSong ({ a, b });
    sq.songSeekRow (3 * bar + 2 * bar, true);        // en lecture : saut prevu, bloc 2, 3e mesure
    b.bars = 1;
    sq.setSong ({ a, b });
    ft::check (sq.songJumpSeek == 0, "saut prevu dans un bloc raccourci : au debut du bloc");

    ft::section ("4. Mute / Solo : seulement ce qui change");
    w->refreshMuteSolo();                            // 1er envoi apres le demarrage du moteur : tout
    ft::wait (200);
    fake.messages.clear();
    w->state.soundMute[(size_t) (0 * 16 + 4)] = true;   // groupe A, son 5
    w->refreshMuteSolo();
    ft::wait (200);
    ft::check (fake.count ("/fuzzy/proto/sound/mute") == 1,
               QString ("1 son coupe : 1 message (%1)").arg (fake.count ("/fuzzy/proto/sound/mute")));
    fake.messages.clear();
    w->refreshMuteSolo();
    ft::wait (200);
    ft::check (fake.count ("/fuzzy/proto/sound/mute") == 0, "rien de change : aucun message");
    w->state.soundMute[(size_t) (0 * 16 + 4)] = false;
    w->refreshMuteSolo();
    return ft::finish ("v6w_test");
})
