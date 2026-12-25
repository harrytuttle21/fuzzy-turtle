// Song 2a (25/12) : barre du haut sur un petit ecran (M2) : Rpt plus etroit, compteur du morceau raccourci au lieu d'etre coupe ;
// Drums Roles eteint pour un groupe neuf, sans changer un projet deja fait ; onglet Keyboard : largeurs des cases.
#include "harness.h"

#include <QStyleOptionComboBox>
#include <QTextDocumentFragment>

FT_TEST_MAIN ("song2a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    auto& sq = w->sequencer;
    auto* c = w->counterLabel;
    const auto text = [&] { return QTextDocumentFragment::fromHtml (c->text()).toPlainText(); };
    const auto fits = [&] { return QFontMetrics (c->font()).horizontalAdvance (text()) + 22 <= c->width(); };

    ft::section ("1. Compteur du morceau");
    const char* names[4] { "Intro", "Couplet long un", "Refrain", "Fin" };
    std::vector<seq::SongEntry> song (4);
    for (int i = 0; i < 4; ++i)
    {
        seq::Scene s;
        s.used = true;
        s.pattern.fill (seq::kFree);
        s.name = names[i];
        sq.setScene (i, s);
        song[(size_t) i].scene = i;
        song[(size_t) i].bars = 8;
    }
    sq.setSong (song);
    w->setSongMode (true);
    w->resize (2200, 950);
    ft::wait (150);
    ft::check (text().contains ("SONG") && text().contains ("Block 1/4") && fits(), "grand ecran : le texte complet, comme avant : " + text());
    if (auto* bar = w->findChild<QFrame*> ("transport")) bar->grab().save ("song2a_large.png");
    for (int width : { 1396, 1430, 1470, 1512, 1600, 1728 })
    {
        w->resize (width, 900);
        ft::wait (150);
        ft::check (fits(), QString ("%1 px : rien n'est coupe (%2 px pour %3) : %4").arg (w->width()).arg (QFontMetrics (c->font()).horizontalAdvance (text()) + 22).arg (c->width()).arg (text()));
        if (width == 1470)
        {
            ft::check (text().contains ("B1/4") && c->toolTip().contains ("Block 1/4"), "1470 px : le bloc est la, le texte complet dans l'infobulle");
            const QString once = text();
            for (int i = 0; i < 5; ++i) { w->refreshCounter (0); ft::wait (20); }
            ft::check (text() == once, "le texte est stable");
            if (auto* bar = w->findChild<QFrame*> ("transport")) bar->grab().save ("song2a_m2.png");
        }
    }
    w->setSongMode (false);
    ft::wait (50);
    w->refreshCounter (0);
    ft::check (! text().contains ("B1/4") && ! c->toolTip().contains ("Block"), "sans PLAY SONG : comme avant : " + text());
    ft::check (w->repeatButton->text().startsWith ("Rpt ") && w->repeatButton->width() < 120, QString ("bouton Repeat : %1, %2 px").arg (w->repeatButton->text()).arg (w->repeatButton->width()));

    ft::section ("2. Drums Roles");
    bool allOff = true;
    for (const auto& p : w->state.groupPads) allOff = allOff && ! p.roles;
    ft::check (allOff, "nouveau projet : eteint partout");
    {   // un projet d'avant : pas de cle = roles montres. A a des sons, C est vide
        w->state.groupPads[0].roles = true;
        w->state.samples[0] = "01 Kick.wav";
        QTemporaryDir dir;
        w->project.fromApp (sq, w->state, 120);
        QJsonObject doc = QJsonDocument::fromJson (w->project.text()).object();
        QJsonObject groups = doc["groups"].toObject();
        ft::check (! groups["A"].toObject().contains ("drum_roles") && groups["C"].toObject()["drum_roles"] == QJsonValue (false), "projet : cle ecrite seulement si eteint");
        QJsonObject gc = groups["C"].toObject();
        gc.remove ("drum_roles");
        groups["C"] = gc;
        doc["groups"] = groups;
        const QString file = dir.path() + "/ancien.fuzzy";
        QFile f (file);
        ft::check (f.open (QIODevice::WriteOnly) && f.write (QJsonDocument (doc).toJson()) > 0, "ancien projet ecrit");
        f.close();
        w->project.markSaved();
        ft::check (w->openProjectFile (file, true), "ancien projet ouvert");
        ft::check (w->state.groupPads[0].roles && ! w->state.groupPads[2].roles, "A (avec un son) garde ses roles ; C (vide) : eteint");
        ft::check (! w->project.modified (sq, w->state, w->bpmBox->value()), "ouvrir ne marque pas le projet modifie");
    }

    ft::section ("3. Onglet Keyboard");
    w->resize (1470, 900);
    ft::wait (100);
    for (auto* b : { w->octaveSpin, w->velocitySpin })
    {
        const QString longest = b == w->octaveSpin ? "Octave 7" : "Velocity 127";
        const int need = b->fontMetrics().horizontalAdvance (longest);
        const int inner = b->findChild<QLineEdit*>()->width();
        ft::check (inner >= need && inner <= need + 14, QString ("%1 : texte %2 px, case %3 px").arg (longest).arg (need).arg (inner));
    }
    int seen = 0;
    for (auto* b : w->findChildren<QComboBox*>())
        if (b->findText ("AZERTY") >= 0 || (b->objectName() == "pcMode"))
        {
            ++seen;
            QStyleOptionComboBox o;
            o.initFrom (b);
            o.rect = QRect (0, 0, b->minimumWidth(), 28);
            const int in = b->style()->subControlRect (QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxEditField, b).width();
            ft::check (in >= b->fontMetrics().horizontalAdvance (b->itemText (0)), QString ("%1 : %2 px pour le texte").arg (b->itemText (0)).arg (in));
        }
    ft::check (seen >= 3, "AZERTY et Notes trouves");
    w->keyboardView->parentWidget()->grab().save ("song2a_keyboard.png");
})
