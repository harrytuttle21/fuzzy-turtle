// FX1a (28/12) : touches tapees dans la fenetre d'un plugin (renvoyees par le moteur) : notes, accord, pads, Espace, REC, menus ; reglage.
#include "harness.h"
#include "piano_roll.h"
#include "plugins.h"
#include "transport.h"

#include <QCheckBox>

FT_TEST_MAIN ("fx1a_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    auto& st = w->state;
    ft::giveInstruments (*w, 0);
    QUdpSocket talk;
    const auto key = [&] (const QString& c, bool down) { talk.writeDatagram (fuzzy::osc::message ("/fuzzy/proto/key", { (int) c.at (0).unicode(), down ? 1 : 0 }), QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (30); };
    const auto hits = [&] { return (int) fake.only ("/fuzzy/proto/hit").size(); };
    const auto offs = [&] { return (int) fake.only ("/fuzzy/proto/off").size(); };
    const auto one = [&] (const char* a) { const auto l = fake.only (a); return l.empty() ? ft::OscMessage {} : l.front(); };
    w->layoutBox->setCurrentText ("AZERTY");
    w->keysButton->setChecked (true);
    w->selectSound (6);
    ft::wait (50);

    ft::section ("1. Les notes");
    fake.clear();
    key ("q", true);
    ft::check (hits() == 1 && w->keyNotes.size() == 1, "une touche appuyee : une note");
    key ("q", true);
    ft::check (hits() == 1, "repetee : toujours une seule");
    key ("d", true);
    ft::check (hits() == 2 && w->keyNotes.size() == 2, "une deuxieme en meme temps");
    key ("q", false);
    key ("d", false);
    ft::check (w->keyNotes.isEmpty() && w->liveNotes.isEmpty() && offs() == 2, QString ("relachees : plus rien ne tient (%1 fins de note)").arg (offs()));
    {
        const int same = w->keyNotes.size();
        QKeyEvent e (QEvent::KeyPress, Qt::Key_Q, Qt::NoModifier, "q");
        fake.clear();
        w->handleKey (&e, true);
        const int here = one ("/fuzzy/proto/hit").arg (2);
        QKeyEvent r (QEvent::KeyRelease, Qt::Key_Q, Qt::NoModifier, "q");
        w->handleKey (&r, false);
        fake.clear();
        key ("q", true);
        ft::check (same == 0 && one ("/fuzzy/proto/hit").arg (2) == here, "la meme note que dans l'appli");
        key ("q", false);
    }
    const int octave = w->keysOctave();
    const QString up = "x";
    key (up, true); key (up, false);
    ft::check (w->keysOctave() != octave, "octave : la touche marche aussi");
    w->setPcOctave (octave);
    w->keysButton->setChecked (false);
    fake.clear();
    key ("q", true); key ("q", false);
    ft::check (hits() == 0, "PC KEYS eteint : rien, comme dans l'appli");
    w->keysButton->setChecked (true);

    ft::section ("2. Espace, REC, menu ouvert");
    w->sequencer.setCell (0, 0, 5, { 60, 100, 1, 0 });
    key (" ", true); key (" ", false);
    ft::check (w->transport->playing(), "Espace : lecture");
    w->recArmed = true;
    w->sequencer.clear (0);
    key ("q", true); key ("q", false);
    int written = 0;
    for (int r = 0; r < 16; ++r) written += w->sequencer.pattern (0).rows[(size_t) r][5].chordSize();
    ft::check (written == 1, "REC : la note est enregistree");
    w->recArmed = false;
    key (" ", true); key (" ", false);
    ft::check (! w->transport->playing(), "Espace : pause");
    fake.clear();
    key ("q", true);
    QMenu menu;
    menu.addAction ("x");
    menu.popup ({ 10, 10 });
    ft::wait (30);
    key ("s", true);
    const int during = hits();
    key ("q", false);
    ft::check (during == 1 && w->keyNotes.isEmpty(), "menu ouvert dans l'appli : pas de nouvelle note, mais un relachement passe toujours");
    menu.close();
    const auto before = w->sequencer.pattern (0);
    for (const char* c : { "&", "1", "a", "p" }) { key (c, true); key (c, false); }
    ft::check (w->sequencer.pattern (0) == before, "a l'arret, ces touches n'ecrivent et n'effacent rien");

    ft::section ("3. PC KEYS sur les pads, moteur arrete");
    w->setPcPads (true);
    ft::wait (30);
    fake.clear();
    const QString first = "w";
    key (first, true);
    ft::check (w->pcPadDown[1] && hits() == 1, "la touche du pad 1 (" + first + ") joue le pad 1");
    key (first, false);
    ft::check (! w->pcPadDown[1], "relache");
    key (first, true);
    emit w->engine->stopped ("test");
    ft::check (! w->pcPadDown[1], "moteur arrete pendant ce temps : rien ne reste enfonce");
    w->setPcPads (false);

    ft::section ("4. Le reglage (autres plugins)");
    ft::check (! plugins::keysInWindows(), "eteint au depart (choix 1a)");
    fake.clear();
    w->sendWindowRules();
    ft::wait (40);
    ft::check (one ("/fuzzy/proto/plugin/keys").arg (0) == 0, "dit au moteur");
    QTimer::singleShot (400, w.get(), [&]
    {
        auto* d = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : w->findChild<QDialog*>();
        auto* box = d ? d->findChild<QCheckBox*> ("keysInPlugins") : nullptr;
        fake.clear();
        if (ft::check (box != nullptr && ! box->isChecked(), "Settings > Plugins : la case est la")) box->setChecked (true);
        ft::wait (40);
        ft::check (plugins::keysInWindows() && one ("/fuzzy/proto/plugin/keys").arg (0) == 1, "cochee : garde, et dit au moteur tout de suite");
        if (auto* q = qobject_cast<QDialog*> (d)) q->reject();
    });
    w->openSettings (5);
    ft::wait (600);
})
