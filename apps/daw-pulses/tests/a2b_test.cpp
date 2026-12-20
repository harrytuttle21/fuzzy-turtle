// A2b (20/12) : Mute / Solo au changement de projet (Settings > General : Reset par defaut, Keep, Save with the
// project) ; octave des touches de l'ordinateur separee de celle de la Maschine, gardee par groupe (Separate) ;
// bouton « Drums Roles ».
#include "harness.h"
#include "drums_view.h"

#include <QComboBox>
#include <QJsonDocument>
#include <QPushButton>
#include <QTemporaryDir>

namespace
{
void noDialog (MainWindow& w)                        // rien a enregistrer : pas de boite
{
    w.project.fromApp (w.sequencer, w.state, w.bpmBox->value());
    w.project.markSaved();
}

QString saveAs (MainWindow& w, const QString& dir, const QString& name)
{
    Project p;
    p.fromApp (w.sequencer, w.state, 120);
    p.name = name;
    QString err;
    ft::check (p.save (dir, err), "projet " + name + " ecrit " + err);
    return p.file;
}

void setSome (MainWindow& w)
{
    w.state.groupSolo[2] = true;
    w.state.soundMute[(size_t) session::State::index (0, 5)] = true;
}

bool some (MainWindow& w)
{
    return w.state.groupSolo[2] && w.state.soundMute[(size_t) session::State::index (0, 5)];
}

bool none (MainWindow& w)
{
    return ! w.state.anyPadSolo() && ! w.state.groupMute[0] && ! w.state.soundMute[(size_t) session::State::index (0, 5)];
}

int keyNote (MainWindow& w, Qt::Key key, const QString& text)
{
    QKeyEvent down (QEvent::KeyPress, key, Qt::NoModifier, text);
    w.handleKey (&down, true);
    const int note = w.keyNotes.value (key, -1);
    QKeyEvent up (QEvent::KeyRelease, key, Qt::NoModifier, text);
    w.handleKey (&up, false);
    return note;
}
}

FT_TEST_MAIN ("a2b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    QTemporaryDir tmp;
    w->keysButton->setChecked (true);
    w->layoutBox->setCurrentText ("QWERTY");

    ft::section ("1. Mute / Solo : Reset par defaut (nouveau projet, projet ouvert)");
    ft::check (MainWindow::muteSoloRule() == "reset", "Reset par defaut");
    const QString plain = saveAs (*w, tmp.path(), "PLAIN");
    setSome (*w);
    noDialog (*w);
    w->newProject();
    ft::check (none (*w), "nouveau projet : plus de Solo ni de Mute (avant : gardes)");
    setSome (*w);
    noDialog (*w);
    ft::check (w->openProjectFile (plain, true) && none (*w), "projet ouvert : plus de Solo ni de Mute");

    ft::section ("2. Keep : comme avant l'A2b");
    QSettings().setValue ("project/muteSolo", "keep");
    setSome (*w);
    noDialog (*w);
    w->newProject();
    ft::check (some (*w), "nouveau projet : gardes");
    noDialog (*w);
    ft::check (w->openProjectFile (plain, true) && some (*w), "projet ouvert : gardes");

    ft::section ("3. Save with the project : chaque projet les siens ; projet sans eux : tout a zero");
    QSettings().setValue ("project/muteSolo", "save");
    const QString withMs = saveAs (*w, tmp.path(), "WITHMS");
    {
        QFile f (withMs);
        f.open (QIODevice::ReadOnly);
        const QJsonObject ms = QJsonDocument::fromJson (f.readAll()).object()["mute_solo"].toObject();
        ft::check (ms["group_solo"].toArray() == QJsonArray ({ 2 }) && ms["sound_mute"].toArray() == QJsonArray ({ session::State::index (0, 5) }),
                   "cle « mute_solo » : " + QString (QJsonDocument (ms).toJson (QJsonDocument::Compact)));
    }
    noDialog (*w);
    ft::check (w->openProjectFile (plain, true) && none (*w), "projet enregistre sans : tout a zero");
    noDialog (*w);
    ft::check (w->openProjectFile (withMs, true) && some (*w), "projet enregistre avec : ses Mute / Solo");
    ft::check (! w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "pas marque modifie a l'ouverture");
    QSettings().setValue ("project/muteSolo", "reset");
    noDialog (*w);
    ft::check (w->openProjectFile (withMs, true) && none (*w), "Reset : meme un projet qui les a les remet a zero");

    ft::section ("4. Settings > General : les deux nouvelles listes");
    {
        std::unique_ptr<QWidget> page (w->prefGeneral());
        auto* ms = page->findChild<QComboBox*> ("muteSoloRule");
        auto* oct = page->findChild<QComboBox*> ("pcOctaveSeparate");
        ft::check (ms && ms->count() == 3 && ms->currentData().toString() == "reset", "Mute / Solo : 3 choix, Reset");
        if (ms)
        {
            ms->setCurrentIndex (2);
            emit ms->activated (2);
        }
        ft::check (MainWindow::muteSoloRule() == "save", "Save with the project retenu");
        QSettings().setValue ("project/muteSolo", "reset");
        ft::check (oct && oct->count() == 2 && oct->currentIndex() == 0, "Computer keys octave : Linked par defaut");
    }

    ft::section ("5. Octave Linked : les touches de l'ordinateur suivent l'octave de la Maschine (comme avant)");
    w->setOctave (3);
    ft::check (keyNote (*w, Qt::Key_A, "a") == 48, QString ("A = C3 = 48 (%1)").arg (w->keyNotes.value (Qt::Key_A, -1)));
    keyNote (*w, Qt::Key_X, "x");                    // QWERTY : X = octave +1
    ft::check (w->state.octave == 4, "X : l'octave de la Maschine monte aussi");
    w->setOctave (3);

    ft::section ("6. Separate : chacune son octave, gardee par groupe et dans le projet");
    w->setPcOctaveSeparate (true);
    ft::check (w->state.pcOctave == 3, "au depart : la meme octave");
    keyNote (*w, Qt::Key_Z, "z");                    // QWERTY : Z = octave -1 des touches seulement
    keyNote (*w, Qt::Key_Z, "z");
    ft::check (w->state.pcOctave == 1 && w->state.octave == 3, QString ("touches : octave 1, Maschine : 3 (%1 / %2)").arg (w->state.pcOctave.load()).arg (w->state.octave.load()));
    ft::check (w->padNote (1) == 12 * 4 + w->keySettings.root, "les pads jouent toujours a l'octave 3");
    const int low = keyNote (*w, Qt::Key_A, "a");
    ft::check (low == 24, QString ("A = C1 = 24 (%1)").arg (low));
    w->onMaschineButton ("nav_up", true);            // la Maschine change la sienne seulement
    w->onMaschineButton ("nav_up", false);
    ft::check (w->state.octave == 4 && w->state.pcOctave == 1, "Maschine : octave 4, touches toujours 1");
    w->selectGroup (1);
    ft::check (w->state.pcOctave == 3, QString ("groupe B : son octave des touches (3) (%1)").arg (w->state.pcOctave.load()));
    w->selectGroup (0);
    ft::check (w->state.pcOctave == 1, "retour au groupe A : touches a l'octave 1");
    ft::check (w->octaveLabel->text().startsWith ("Keys octave 1"), "texte du clavier : " + w->octaveLabel->text());
    const QString keys = saveAs (*w, tmp.path(), "KEYS");
    {
        QFile f (keys);
        f.open (QIODevice::ReadOnly);
        const QJsonObject ka = QJsonDocument::fromJson (f.readAll()).object()["groups"].toObject()["A"].toObject()["key"].toObject();
        ft::check (ka["pc_octave"].toInt (-1) == 1 && ka["octave"].toInt() == 4, "projet : key.pc_octave = 1, key.octave = 4");
    }
    w->state.pcOctave = 5;
    noDialog (*w);
    ft::check (w->openProjectFile (keys, true) && w->state.pcOctave == 1 && w->state.octave == 4, "projet rouvert : touches 1, Maschine 4");
    w->setPcOctaveSeparate (false);
    ft::check (keyNote (*w, Qt::Key_A, "a") == 12 * 5, "Linked de nouveau : les touches suivent la Maschine (octave 4)");

    ft::section ("7. Drums : bouton « Drums Roles »");
    ft::check (w->drumsRolesButton->text() == "Drums Roles", "texte : " + w->drumsRolesButton->text());
    w->showLeftTab (8);
    ft::wait (100);
    ft::check (w->drumsRolesButton->sizeHint().width() <= w->drumsRolesButton->width(), "le texte tient dans le bouton");
    w->drumsView->grab().save ("a2b_drums.png");

    return ft::finish ("a2b_test");
})
