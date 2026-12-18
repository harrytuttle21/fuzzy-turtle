// RC4b4 (18/12) : fiche du projet (onglet Notes) et memo de jeu des scenes et patterns ; bouton NOTES de la Maschine
#include "harness.h"

#include <QPlainTextEdit>
#include "music_tables.h"

namespace
{
QJsonObject json (const Project& p) { return QJsonDocument::fromJson (p.text()).object(); }
template <class T> T* find (MainWindow& w, const char* name) { return w.notesDock->findChild<T*> (name); }
void type (QLineEdit* e, const QString& t) { e->setText (t); emit e->textEdited (t); }
}

int main (int argc, char** argv)
{
    QApplication app (argc, argv);
    ft::resetSettings();
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    using seq::Memo;

    ft::section ("1. Fiche du projet : onglet Notes, enregistree dans le projet");
    w->notesDock->show();
    w->notesDock->raise();
    ft::wait (50);
    auto* chorus = find<QLineEdit> (*w, "notesChords2");
    auto* important = find<QLineEdit> (*w, "notesImportant");
    auto* text = find<QPlainTextEdit> (*w, "notesText");
    ft::check (chorus && important && text, "les champs sont la");
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    type (chorus, "F G C Am");
    type (important, "Bell at bar 17");
    text->setPlainText (QString::fromUtf8 ("Second chorus: drums only.\nFin : arrêt sur le 1"));
    ft::check (w->state.notes.chords[2] == "F G C Am" && w->state.notes.important == "Bell at bar 17", "ecrit dans le projet");
    ft::check (w->project.modified (w->sequencer, w->state, w->bpmBox->value()), "projet modifie");
    w->bpmBox->setValue (96);
    ft::wait (400);
    ft::check (find<QLabel> (*w, "notesBpm")->text() == "96 BPM", "tempo du projet : " + find<QLabel> (*w, "notesBpm")->text());
    w->state.groupKey[0] = { 9, 0, 3 };
    for (int i = 0; i < (int) music::scales().size(); ++i)
        if (QString (music::scales()[(size_t) i].name) == "Minor" || QString (music::scales()[(size_t) i].name) == "Aeolian")
            w->state.groupKey[0].scale = i;
    ft::check (w->notesKeyText().startsWith ("A "), "tonalite du groupe choisi : " + w->notesKeyText());
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    const QJsonObject n = json (w->project)["notes"].toObject();
    ft::check (n["chords"].toArray().at (2).toString() == "F G C Am" && n["important"].toString() == "Bell at bar 17"
               && n["text"].toString().contains (QString::fromUtf8 ("arrêt")), "cle « notes » du projet");
    {
        session::State st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (st.notes == w->state.notes, "relue a l'ouverture");
    }

    ft::section ("2. Memo d'un pattern : suit le pattern, comme son nom");
    w->sequencer.setPatternMemo (0, 0, Memo { "Watch the break", "notes A1" });
    w->sequencer.swapPatterns (0, 0, 3);
    ft::check (w->sequencer.patternMemo (0, 3).important == "Watch the break" && w->sequencer.patternMemo (0, 0).empty(), "deplace avec le pattern");
    w->sequencer.swapPatterns (0, 0, 3);
    const auto gp = w->sequencer.groupPatterns (0);
    w->sequencer.setGroupPatterns (1, gp);
    ft::check (w->sequencer.patternMemo (1, 0).notes == "notes A1", "copie de groupe");
    w->sequencer.setGroupPatterns (1, {});
    seq::Cell cell;
    cell.note = 36;
    w->sequencer.setCell (0, 0, 0, cell);
    w->maschineMode = MainWindow::ModePattern;
    ft::button (*w, "duplicate", true);
    w->modePatternPad (5);
    ft::button (*w, "duplicate", false);
    w->maschineMode = MainWindow::ModeNone;
    ft::check (w->sequencer.patternMemo (0, 5).important == "Watch the break", "DUPLICATE : copie avec le pattern");
    w->sequencer.selectPattern (0, 0, false);     // (DUPLICATE choisit la copie)
    w->sequencer.removePattern (0, 5);
    ft::check (w->sequencer.patternMemo (0, 5).empty(), "efface avec le pattern");
    {
        w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
        session::State st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (sq.patternMemo (0, 0) == Memo { "Watch the break", "notes A1" }, "enregistre et relu");
    }

    ft::section ("3. Memo d'une scene");
    seq::Scene sc;
    sc.used = true;
    sc.name = "INTRO";
    sc.pattern.fill (seq::kFree);
    sc.pattern[0] = 0;
    w->sequencer.setScene (2, sc);
    w->sequencer.setCurrentScene (2);
    w->findChild<QPushButton*> ("notesSheet1")->click();
    ft::wait (50);
    ft::check (find<QLabel> (*w, "notesTarget")->text() == "S03 INTRO", "onglet Scene : " + find<QLabel> (*w, "notesTarget")->text());
    type (important, "Start the loop SP");
    ft::check (w->sequencer.scene (2).memo.important == "Start the loop SP" && w->state.notes.important == "Bell at bar 17", "ecrit dans la scene, la fiche ne change pas");
    {
        w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
        session::State st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (sq.scene (2).memo.important == "Start the loop SP", "enregistre et relu");
    }
    w->findChild<QPushButton*> ("notesSheet2")->click();
    ft::wait (50);
    ft::check (important->text() == "Watch the break", "onglet Pattern : le pattern du groupe choisi");
    w->sequencer.setCurrentScene (-1);
    w->findChild<QPushButton*> ("notesSheet1")->click();
    ft::wait (50);
    ft::check (! important->isEnabled(), "pas de scene : champs gris");
    w->sequencer.setCurrentScene (2);

    ft::section ("4. Bouton NOTES (Maschine and app)");
    w->findChild<QPushButton*> ("notesSheet0")->click();
    w->showLeftTab (2);
    ft::wait (50);
    w->keysTabDock->raise();
    ft::wait (50);
    ft::press (*w, "notes");
    ft::check (w->maschineMode == MainWindow::ModeNotes && ! w->notesDock->visibleRegion().isEmpty(), "le mode NOTES, et l'onglet devant");
    ft::check (w->notesMemo().where == "SCENE S03 INTRO" && w->notesMemo().important == "Start the loop SP", "auto : la scene d'abord (b3)");
    ft::screens (*w).save ("rc4b4_scene.png");
    seq::Scene bare = w->sequencer.scene (2);
    bare.memo = {};
    w->sequencer.setScene (2, bare);
    ft::check (w->notesMemo().where == "PATTERN A 01", "sans memo de scene : le pattern : " + w->notesMemo().where);
    w->sequencer.setPatternMemo (0, 0, {});
    ft::check (w->notesMemo().where == "PROJECT", "sans memo : la fiche du projet");
    ft::screens (*w).save ("rc4b4_project.png");
    ft::press (*w, "screen_6");
    ft::check (w->notesSource == 2 && w->notesMemo().where == "SCENE S03 INTRO", "SCENE : la scene, meme vide");
    ft::press (*w, "screen_6");
    ft::check (w->notesSource == 0, "2e appui : auto");
    ft::press (*w, "nav_down");
    ft::press (*w, "nav_down");
    ft::check (w->notesPart == 2, "4D en bas : la partie (Chorus)");
    w->soundKnob (5, -30);
    ft::check (w->notesPart == 0, "encodeur 5 : retour a Intro");
    ft::check (! w->notesKnob (0, 12), "RC4b4c : encodeur 1 : son travail habituel");
    w->setPadKeyboard (true);
    ft::wait (50);
    const QImage both = ft::screens (*w);
    w->setMaschineMode (MainWindow::ModeNone, true);
    ft::wait (50);
    const QImage normal = ft::screens (*w);
    ft::check (both.copy (0, 0, 480, 272) == normal.copy (0, 0, 480, 272), "RC4b4c : ecran gauche inchange (Keyboard)");
    w->setPadKeyboard (false);
    ft::press (*w, "notes");
    const int sound = w->state.sound;
    ft::pad (*w, 3, true);
    ft::pad (*w, 3, false);
    ft::check (w->maschineMode == MainWindow::ModeNotes, "les pads jouent, le mode reste");
    (void) sound;
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModeNone, "CLOSE");
    ft::press (*w, "notes");
    ft::press (*w, "notes");
    ft::check (w->maschineMode == MainWindow::ModeNone, "NOTES deux fois : ferme");

    ft::section ("5. Settings > General : Show notes on");
    QSettings().setValue ("notes/showOn", 1);
    ft::press (*w, "notes");
    ft::check (w->maschineMode == MainWindow::ModeNone, "App : la Maschine ne change pas");
    QSettings().setValue ("notes/showOn", 0);
    w->keysTabDock->raise();
    ft::wait (50);
    ft::press (*w, "notes");
    ft::check (w->maschineMode == MainWindow::ModeNotes && w->notesDock->visibleRegion().isEmpty(), "Maschine : l'onglet ne passe pas devant");
    ft::press (*w, "notes");
    QSettings().remove ("notes/showOn");

    ft::section ("6. Nouveau projet : fiche vide");
    w->project.markSaved();
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    w->project.markSaved();
    w->newProject();
    ft::check (w->state.notes == session::State::ProjectNotes {} && w->sequencer.scene (2).memo.empty(), "vide");

    ft::section ("7. Images");
    w->state.notes.chords = { "Am F C G", "Am Dm E", "F G C Am", "Dm E", "Am" };
    w->state.notes.important = "Bell sample on pad A 12 at bar 17 of the chorus";
    w->state.notes.notes = "Second chorus: drums only. Ending: stop on the 1. Very long notes to check that the text wraps "
                           "on several lines and is cut at the bottom of the screen when it is too long for it.";
    ft::press (*w, "notes");
    ft::press (*w, "nav_down");
    ft::screens (*w).save ("rc4b4_screens.png");
    w->notesDock->raise();
    w->findChild<QPushButton*> ("notesSheet0")->click();
    ft::wait (100);
    w->notesDock->widget()->grab().save ("rc4b4_tab.png");
    return ft::finish ("rc4b4_test");
}
