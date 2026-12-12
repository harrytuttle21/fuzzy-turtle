// V6x (12/12) : Ctrl / Cmd + Z des effets du mixeur. Add Effect, Replace, Remove, Paste et Move
// s'annulent et se refont ; un deplacement se refait a l'envers sans recharger le plugin ;
// Bypass n'entre pas dans l'annulation (geste de jeu).
#include "harness.h"

#define private public
#include "mixer_view.h"
#include "plugins.h"
#undef private
#include <QListWidget>

namespace {

// La prochaine liste « Add Effect » : choisit `name`, puis OK
void pickEffect (const QString& name)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [=]
    {
        auto* dlg = qobject_cast<QDialog*> (QApplication::activeModalWidget());
        auto* list = dlg ? dlg->findChild<QListWidget*>() : nullptr;
        if (! list)
        {
            if (++*tries < 300)
                QTimer::singleShot (10, *poll);
            return;
        }
        for (int i = 0; i < list->count(); ++i)
            if (list->item (i)->text().startsWith (name + " "))
                list->setCurrentRow (i);
        dlg->accept();
    };
    QTimer::singleShot (10, *poll);
}

} // namespace

FT_TEST_MAIN ("v6x_test", {
    QTemporaryDir home;                              // plugins.xml et .fzplugin dans un dossier a part
    qputenv ("HOME", home.path().toUtf8());
    QDir().mkpath (home.path() + "/.config/fuzzy-turtle");
    {
        QFile f (home.path() + "/.config/fuzzy-turtle/plugins.xml");
        f.open (QIODevice::WriteOnly);
        f.write ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<KNOWNPLUGINS>\n"
                 "  <PLUGIN name=\"Delay\" format=\"VST3\" category=\"Fx\" manufacturer=\"X\" file=\"/L/delay.vst3\" isInstrument=\"0\"/>\n"
                 "  <PLUGIN name=\"Echo\" format=\"VST3\" category=\"Fx\" manufacturer=\"Y\" file=\"/L/echo.vst3\" isInstrument=\"0\"/>\n"
                 "</KNOWNPLUGINS>\n");
    }
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const int c = 0;                                 // voie du groupe A
    ft::check (w->fxChainName (c) == "A", "voie 0 = groupe A");
    auto& path = w->state.fxPath[(size_t) c];
    auto& bypass = w->state.fxBypass[(size_t) c];
    const auto name = [&] (int k) { return path[(size_t) k].isEmpty() ? QString ("-") : plugins::nameOf (path[(size_t) k]); };
    const auto names = [&] { return name (0) + " " + name (1) + " " + name (2) + " " + name (3); };
    const auto undo = [&] (bool redo) { w->undo (redo); ft::wait (60); };
    const size_t depth0 = w->undoStack.size();

    pickEffect ("Echo");
    w->chooseFx (c, 0);                              // Add (case 1)
    pickEffect ("Delay");
    w->chooseFx (c, 1);                              // Add (case 2)
    pickEffect ("Echo");
    w->chooseFx (c, 1);                              // Replace (case 2)
    ft::wait (100);
    ft::check (names() == "Echo Echo - -", "deux effets : " + names());
    ft::check (w->undoStack.size() == depth0 + 3, "Add, Add, Replace : 3 pas d'annulation");
    const QString echo1 = path[0], echo2 = path[1];

    emit w->mixer->fxBypassClicked (c, 1);           // Bypass : pas dans l'annulation
    ft::check (bypass[1] && w->undoStack.size() == depth0 + 3, "Bypass hors de l'annulation");

    fake.clear();
    w->moveFx (c, 1, 0);                             // Move : case 2 -> case 1
    ft::wait (100);
    ft::check (path[0] == echo2 && path[1] == echo1 && bypass[0], "deplacement (bypass suit l'effet)");
    ft::check (w->undoStack.size() == depth0 + 4, "Move annulable");

    QStringList seen;
    QTimer::singleShot (0, [&] { ft::readMenuAndPick (&seen, "Remove"); });
    w->fxMenu (c, 0, w->mapToGlobal (QPoint (200, 200)));   // Remove (case 1)
    ft::wait (100);
    ft::check (path[0].isEmpty() && w->undoStack.size() == depth0 + 5, "Remove annulable : " + names());

    const QString clip = home.path() + "/clip.fzplugin";   // un effet copie (comme Copy)
    QFile::copy (echo1, clip);
    w->fxClipFile = clip;
    w->fxClipName = "Echo";
    w->fxClipBypass = true;
    w->pasteFx (c, 2);                               // Paste (case 3)
    ft::wait (100);
    ft::check (! path[2].isEmpty() && bypass[2] && w->undoStack.size() == depth0 + 6, "Paste annulable");
    const QString pasted = path[2];
    const QString before = names();

    // --- Annuler pas a pas
    undo (false);                                    // Paste
    ft::check (path[2].isEmpty(), "Undo Paste : case 3 vide");
    ft::check (w->statusBar()->currentMessage() == "Undo (Paste Effect, A)", "message : " + w->statusBar()->currentMessage());
    undo (false);                                    // Remove
    ft::check (path[0] == echo2 && bypass[0], "Undo Remove : l'effet revient avec son bypass");
    fake.clear();
    const int setsBefore = fake.count ("/fuzzy/proto/fx/set");
    undo (false);                                    // Move : refait a l'envers, sans recharger
    ft::check (path[0] == echo1 && path[1] == echo2, "Undo Move : ordre d'origine");
    const auto moves = fake.only ("/fuzzy/proto/fx/move");
    ft::check (moves.size() == 1 && moves[0].arg (0) == c && moves[0].arg (1) == 0 && moves[0].arg (2) == 1,
               "Undo Move : le moteur deplace le plugin (0 -> 1)");
    ft::check (fake.count ("/fuzzy/proto/fx/set") == setsBefore, "Undo Move : aucun rechargement");
    undo (false);                                    // Replace : Delay revient
    ft::check (names() == "Echo Delay - -", "Undo Replace : " + names());
    undo (false);
    undo (false);                                    // les deux Add
    ft::check (names() == "- - - -", "Undo Add : voie vide");
    ft::check (fake.count ("/fuzzy/proto/fx/set") > setsBefore, "le moteur suit (fx/set)");

    // --- Refaire tout
    for (int k = 0; k < 6; ++k)
        undo (true);
    ft::check (names() == before && path[2] == pasted, "Redo : tout revient : " + names());
    ft::check (bypass[2] && ! bypass[1], "Redo : bypass gardes (Paste en bypass, Echo 1 actif)");
    w->grab().save ("v6x_mixer.png");
    return ft::finish ("v6x_test");
})
