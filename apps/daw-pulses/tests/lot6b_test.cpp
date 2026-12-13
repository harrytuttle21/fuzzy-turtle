// Lot 6b (09/12) : tonalite (Root, Scale, Octave) par groupe, groupes lies (LINK) par le bouton
// « Groups », garde dans le projet avec les cles du pilote (« key » de groupe, « linked »).
// Case « Pads » de l'onglet Keyboard : decalage des notes des pads du groupe.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include "harness.h"

namespace {
QStringList linkMenuTexts (MainWindow& w)
{
    QMenu* m = w.keyLinkButton->menu();
    emit m->aboutToShow();
    QStringList out;
    for (QAction* a : m->actions())
        if (! a->isSeparator())
            out << a->text() + (a->isChecked() ? " [x]" : "");
    return out;
}
QAction* linkAction (MainWindow& w, const QString& start)
{
    QMenu* m = w.keyLinkButton->menu();
    emit m->aboutToShow();
    for (QAction* a : m->actions())
        if (a->text().startsWith (start))
            return a;
    return nullptr;
}
} // namespace

FT_TEST_MAIN ("lot6b_test", {
    ft::FakeEngine fake;
    QSettings().setValue ("keys/root", 0);
    QSettings().setValue ("keys/scale", 1);          // Major
    QSettings().setValue ("octave", 3);
    QSettings().setValue ("general/reopenLast", false);
    auto w = ft::makeWindow();
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());   // rien a enregistrer : pas de boite
    w->project.markSaved();
    w->newProject();
    w->selectGroup (0);
    ft::wait (100);

    ft::section ("Nouveau projet : tous les groupes ont la tonalite actuelle, aucun lien (V6y4 ; avant : tous lies)");
    bool same = true, unlinked = true;
    for (int g = 0; g < session::kGroups; ++g)
    {
        same &= w->state.groupKey[(size_t) g].root == w->keySettings.root && w->state.groupKey[(size_t) g].scale == w->keySettings.scale;
        unlinked &= ! w->state.keyLinked[(size_t) g];
    }
    ft::check (same && unlinked, "16 groupes, meme tonalite, aucun lien");
    ft::check (w->keyLinkButton->text() == "Groups: A", "bouton : « " + w->keyLinkButton->text() + " »");
    if (QAction* allOn = linkAction (*w, "All groups"))
        allOn->trigger();                            // la suite du test : tous lies
    ft::check (w->keyLinkButton->text() == "Groups: all", "All groups : « " + w->keyLinkButton->text() + " »");

    ft::section ("Lies : changer la root du groupe A change tous les groupes");
    w->rootCombo->setCurrentIndex (2);               // D
    ft::check (w->state.groupKey[5].root == 2, "groupe F : D");

    ft::section ("Groups : decocher All : chaque groupe garde la sienne");
    QAction* all = linkAction (*w, "All groups");
    ft::check (all && all->isChecked(), "All groups coche");
    all->trigger();
    ft::check (! w->state.keyLinked[0] && ! w->state.keyLinked[1], "plus de lien");
    ft::check (w->keyLinkButton->text() == "Groups: A", "bouton : « " + w->keyLinkButton->text() + " »");
    w->rootCombo->setCurrentIndex (7);               // G pour A seulement
    w->octaveSpin->setValue (5);
    ft::check (w->state.groupKey[0].root == 7 && w->state.groupKey[0].octave == 5, "A : G, octave 5");
    ft::check (w->state.groupKey[1].root == 2 && w->state.groupKey[1].octave == 3, "B : D, octave 3 (inchange)");

    ft::section ("Changer de groupe : l'onglet Keyboard suit");
    w->selectGroup (1);
    ft::wait (30);
    ft::check (w->rootCombo->currentIndex() == 2 && w->octaveSpin->value() == 3 && w->state.octave == 3, "B : D, octave 3 affiches");
    ft::check (w->keySettings.root == 2, "le clavier joue en D");
    w->selectGroup (0);
    ft::wait (30);
    ft::check (w->rootCombo->currentIndex() == 7 && w->state.octave == 5, "A : G, octave 5 affiches");

    ft::section ("Lier A et C : C prend la tonalite de A ; changer A change C, pas B");
    QAction* c = linkAction (*w, session::groupName (2));
    ft::check (c && ! c->isChecked(), "C pas coche");
    c->trigger();
    ft::check (w->state.groupKey[2].root == 7 && w->state.groupKey[2].octave == 5, "C : G, octave 5");
    ft::check (w->keyLinkButton->text() == "Groups: " + session::groupName (0) + " " + session::groupName (2), "bouton : « " + w->keyLinkButton->text() + " »");
    QSettings().setValue ("keys/scale", 1);
    w->keySettings.scale = 5;                        // Min Pent
    w->saveKeySettings();
    ft::check (w->state.groupKey[2].scale == 5 && w->state.groupKey[1].scale != 5, "Scale : C suit, B non");
    ft::check (linkMenuTexts (*w).contains (session::groupName (2) + " [x]"), "menu : C coche");

    ft::section ("Projet : cles « key » et « linked » (celles du pilote) ; relu tel quel");
    QTemporaryDir tmp;
    Project p;
    p.fromApp (w->sequencer, w->state, 120);
    p.name = "KEYS";
    QString err;
    ft::check (p.save (tmp.path(), err), "projet ecrit " + err);
    const QJsonObject data = QJsonDocument::fromJson (p.text()).object();
    const QJsonObject ka = data["groups"].toObject()["A"].toObject()["key"].toObject();
    ft::check (ka["root"].toInt() == 7 && ka["octave"].toInt() == 5 && ka["bank_idx"].toInt() == 0 && ka["type_idx"].toInt() == 5,
               QString ("A : key %1").arg (QString (QJsonDocument (ka).toJson (QJsonDocument::Compact))));
    ft::check (data["linked"].toArray() == QJsonArray ({ "A", "C" }), "linked : [A, C]");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());   // rien a enregistrer : pas de boite
    w->project.markSaved();
    w->newProject();
    ft::check (! w->state.keyLinked[1], "nouveau projet : aucun lien (V6y4)");
    ft::check (w->openProjectFile (p.file, true), "projet rouvert");
    ft::check (w->state.groupKey[0].root == 7 && w->state.groupKey[0].scale == 5 && w->state.groupKey[0].octave == 5, "A relu");
    ft::check (w->state.groupKey[1].root == 2 && w->state.keyLinked[2] && ! w->state.keyLinked[1], "B relu, liens relus");
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "pas marque modifie a l'ouverture");

    ft::section ("Ancien projet sans tonalite : la tonalite actuelle pour tous, tous lies");
    {
        QJsonObject old = data;
        QJsonObject groups = old["groups"].toObject();
        for (const QString& k : groups.keys())
        {
            QJsonObject gd = groups[k].toObject();
            gd.remove ("key");
            groups[k] = gd;
        }
        old["groups"] = groups;
        old.remove ("linked");
        QFile f (p.file);
        f.open (QIODevice::WriteOnly | QIODevice::Truncate);
        f.write (QJsonDocument (old).toJson());
        f.close();
        w->selectGroup (1);
        const int root = w->keySettings.root;
        ft::check (w->openProjectFile (p.file, true), "ancien projet ouvert");
        bool ok = true;
        for (int g = 0; g < session::kGroups; ++g)
            ok &= w->state.keyLinked[(size_t) g] && w->state.groupKey[(size_t) g].root == root;
        ft::check (ok, "16 groupes lies, root actuelle");
        ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "pas marque modifie");
    }

    ft::section ("Case « Pads » : decalage des notes des pads du groupe");
    ft::check (w->padsSpin && w->padsSpin->isVisible() == w->padsSpin->isVisibleTo (w->padsSpin->window()), "case Pads presente");
    w->selectGroup (0);
    w->padsSpin->setValue (7);
    ft::check (w->state.padShift[0] == 7, "Pads 7 : groupe A +7");
    ft::press (*w, "nav_next");
    ft::check (w->padsSpin->value() == 8, "Maschine > : la case suit (8)");
    w->selectGroup (1);
    ft::wait (20);
    ft::check (w->padsSpin->value() == 0, "groupe B : 0");
    w->selectGroup (0);
    ft::check (w->padsSpin->value() == 8, "retour A : 8");

    ft::section ("Root : la case et sa liste assez larges pour « C# » (retour 09/12)");
    {
        const int need = w->rootCombo->fontMetrics().horizontalAdvance ("C#");
        ft::check (w->rootCombo->view()->minimumWidth() >= need + 40, QString ("liste %1 px (texte %2 px)").arg (w->rootCombo->view()->minimumWidth()).arg (need));
        ft::check (w->rootCombo->minimumWidth() >= need + 40, QString ("case %1 px").arg (w->rootCombo->minimumWidth()));
    }
    for (auto* b : w->findChildren<QTabBar*>())
        for (int i = 0; i < b->count(); ++i)
            if (b->tabText (i).remove ('&') == "Keyboard")
                b->setCurrentIndex (i);
    ft::wait (150);
    for (auto* d : w->findChildren<QDockWidget*>())
        if (d->objectName() == "keyboardTabDock")
            d->grab().save ("lot6b_keyboard_tab.png");
})
