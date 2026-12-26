// MUTE (26/12) : Mute general : bouton a cote de PANIC et M sous MASTER (le meme reglage), message au moteur, instruments MIDI
// externes (Settings > MIDI), moteur relance, projet (jamais enregistre), A/M n'y touche pas, ecran de la Maschine.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "mixer_view.h"
#include "maschine_link.h"
#undef private
#undef protected
#include "harness.h"

namespace
{
void click (QWidget* v, QPointF p, QEvent::Type type = QEvent::MouseButtonPress)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
    QMouseEvent up (QEvent::MouseButtonRelease, p, v->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (v, &up);
}
}

FT_TEST_MAIN ("mute_test", {
    QSettings().remove ("midi/muteAll");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1500, 950);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    MixerView* m = w->mixer;
    for (QWidget* p = m; p != nullptr; p = p->parentWidget())
        if (auto* d = qobject_cast<QDockWidget*> (p)) { d->show(); d->raise(); }
    ft::wait (150);
    const auto shot = [&] (const char* name, QWidget* what) { if (qEnvironmentVariableIsSet ("SHOT_DIR")) what->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/" + name); };
    const auto sent = [&] { ft::wait (50); QStringList s; for (const auto& x : fake.only ("/fuzzy/proto/mute")) s << QString ("%1 %2").arg (x.args.value (0).toInt()).arg (x.args.value (1).toInt()); fake.clear(); return s; };

    ft::section ("1. Les deux boutons");
    w->syncSamples (true);
    ft::check (sent().isEmpty() && ! st.allMute && ! w->allMuteButton->isChecked(), "au depart : le son est la, aucun message");
    const QRect a = w->allMuteButton->geometry(), b = w->panicButton->geometry();
    ft::check (w->allMuteButton->parentWidget() == w->panicButton->parentWidget() && b.left() - a.right() > 0 && b.left() - a.right() < 14 && a.height() == b.height(), "MUTE juste a cote de PANIC");
    w->allMuteButton->click();
    ft::check (st.allMute && w->allMuteButton->isChecked() && sent() == QStringList ("1 1"), "allume : le moteur se tait, les synthes MIDI aussi (1a 2a)");
    shot ("mute-fenetre.png", w.get());
    shot ("mute-mixer.png", m);
    const QRectF mb = m->buttonRect (8, 0), fx = m->buttonRect (8, 2);
    ft::check (! mb.intersects (fx) && ! mb.intersects (m->busesRect()) && std::abs ((mb.left() + fx.right()) / 2 - m->meterRect (8).center().x()) < 0.6, "M et FX, centres sous MASTER");
    click (m, mb.center());
    ft::check (! st.allMute && ! w->allMuteButton->isChecked() && sent() == QStringList ("0 0"), "M sous MASTER : le meme reglage, le son revient");
    click (m, mb.center());
    click (m, mb.center(), QEvent::MouseButtonDblClick);
    ft::check (! st.allMute && sent().size() == 2, "deux clics rapides : allume puis eteint");
    m->setShowBuses (false);
    click (m, m->buttonRect (8, 0).center());
    ft::check (st.allMute, "bus caches : M marche aussi");
    m->setShowBuses (true);

    {                                                       // ecran de droite de la Maschine : MUTE en rouge, sur toutes les pages
        fuzzy::control::Canvas left;
        fuzzy::control::Canvas right;
        w->maschine->paintScreens (left, right);
        const QImage image = ft::toImage (right);
        if (qEnvironmentVariableIsSet ("SHOT_DIR")) image.save (qEnvironmentVariable ("SHOT_DIR") + "/mute-maschine.png");
        ft::check (image.pixelColor (418, 249).red() > 200 && image.pixelColor (418, 249).green() < 80, "Maschine : MUTE en rouge en bas a droite");
    }

    ft::section ("2. Ce qu'il ne touche pas");
    ft::check (st.masterVolume == 100 && ! st.groupMute[0] && st.audible (0, 1) && st.groupAudible (0), "volume, M et S des voies : inchanges");
    st.groupMute[2] = true;
    w->refreshMuteSolo();
    for (auto* u : w->findChildren<QPushButton*> ("unmute")) u->click();
    ft::check (! st.groupMute[2] && st.allMute, "A/M rallume les voies, pas le Mute general");
    w->panicPressed();
    ft::check (st.allMute, "PANIC : reste muet");
    const int steps = (int) w->undoStack.size();
    w->setAllMute (false);
    w->setAllMute (true);
    ft::check ((int) w->undoStack.size() == steps, "pas d'etape de Cmd+Z");

    ft::section ("3. Settings > MIDI : laisser jouer les synthes externes (2b)");
    fake.clear();
    std::unique_ptr<QWidget> page (w->prefMidi());
    auto* box = page->findChild<QCheckBox*> ("midiMuteAll");
    ft::check (box != nullptr && box->isChecked(), "case cochee au depart");
    page->resize (page->sizeHint());
    shot ("mute-midi.png", page.get());
    box->setChecked (false);
    ft::check (sent() == QStringList ("1 0"), "decochee pendant MUTE : ils rejouent tout de suite, le reste se tait");
    w->setAllMute (false);
    w->setAllMute (true);
    ft::check (sent() == QStringList ({ "0 0", "1 0" }), "et la fois d'apres aussi");
    box->setChecked (true);
    ft::check (sent() == QStringList ("1 1"), "recochee : ils se taisent");

    ft::section ("4. Moteur relance, projet");
    emit w->engine->stopped ("test");
    w->syncSamples (true);
    ft::check (sent().contains ("1 1"), "moteur relance pendant MUTE : il se tait aussi");
    Project p;
    QTemporaryDir dir;
    p.name = "MUTE";
    p.fromApp (w->sequencer, st, 120);
    QString error;
    ft::check (p.save (dir.path(), error), "enregistre");
    QFile f (p.file);
    const bool opened = f.open (QIODevice::ReadOnly);
    ft::check (opened && ! f.readAll().contains ("allMute"), "rien dans le projet");
    w->project.fromApp (w->sequencer, st, w->bpmBox->value());
    w->project.markSaved();
    ft::check (w->openProjectFile (p.file, true) && st.allMute && w->allMuteButton->isChecked(), "autre projet ouvert pendant MUTE : toujours muet, le bouton le montre");
    w->setAllMute (false);
    ft::check (! st.allMute, "le son revient");
    auto again = ft::makeWindow();
    ft::check (! again->state.allMute && ! again->allMuteButton->isChecked(), "au demarrage : avec le son");
})
