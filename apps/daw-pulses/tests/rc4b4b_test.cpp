// RC4b4b (18/12) : dans le champ Notes de l'onglet Notes, la barre d'espace (et les lettres) ecrivent ;
// avant, l'espace lancait / arretait la lecture et les lettres jouaient des notes. Champ Intro sans exemple grise.
#include "harness.h"

#include <QPlainTextEdit>

namespace
{
void key (QWidget* to, int k, const QString& text)
{
    QKeyEvent down (QEvent::KeyPress, k, Qt::NoModifier, text), up (QEvent::KeyRelease, k, Qt::NoModifier, text);
    QApplication::sendEvent (to, &down);
    QApplication::sendEvent (to, &up);
    ft::wait (30);
}
}

FT_TEST_MAIN ("rc4b4b_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->notesDock->show();
    w->notesDock->raise();
    w->activateWindow();
    ft::wait (100);
    auto* text = w->notesDock->findChild<QPlainTextEdit*> ("notesText");
    auto* intro = w->notesDock->findChild<QLineEdit*> ("notesChords0");
    ft::check (intro->placeholderText().isEmpty(), "Intro : pas d'exemple grise (« " + intro->placeholderText() + " »)");
    text->setFocus();
    ft::wait (50);
    ft::check (QApplication::focusWidget() == text, "le champ Notes a le focus");
    const bool before = w->transport->playing();
    key (text, Qt::Key_D, "d");
    key (text, Qt::Key_Space, " ");
    key (text, Qt::Key_D, "d");
    ft::check (w->transport->playing() == before, "espace : la lecture ne change pas");
    ft::check (text->toPlainText() == "d d", "le texte : « " + text->toPlainText() + " »");
    ft::check (w->state.notes.notes == "d d", "ecrit dans la fiche");
})
