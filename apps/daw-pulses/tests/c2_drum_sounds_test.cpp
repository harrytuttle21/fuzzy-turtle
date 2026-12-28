// C2 (23/12) : vue Drums : boutons M / S par ligne, clic droit sur le nom (charger, Reset, Empty, Clear Notes), fichiers
// glisses ; Maschine : M / S sur les ecrans, Shift + 2 LOAD, 3 RESET, 4 EMPTY.
#include "harness.h"
#include "drums_view.h"
#include "pad_grid.h"
#include "plugins.h"

#include <QDropEvent>
#include <QMimeData>

namespace
{
using S = session::State;
QString put (const QString& path, const QByteArray& text = "RIFF")
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    return path;
}
void click (QWidget* v, const QPointF& at)
{
    for (const auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
    {
        QMouseEvent e (type, at, v->mapToGlobal (at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, {});
        QCoreApplication::sendEvent (v, &e);
    }
    ft::wait (30);
}
}

FT_TEST_MAIN ("c2_drum_sounds_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    auto& st = w->state;
    auto& sq = w->sequencer;
    const auto at = [] (int g, int p) { return (size_t) S::index (g, p); };
    const QString kit = tmp.path() + "/My Kit";
    put (kit + "/01 Kick.wav");
    put (kit + "/02 Snare.wav");
    put (kit + "/kit.json", R"({"format":"fuzzy-kit","version":1,"sounds":{"2":{"mode":1,"release":300,"volume":80,"pan":30,"pitch":66,"cutoff":70,"polyphony":2,"reverse":true,"loop":{"start":0.25,"end":0.5}}}})");
    const QString plain = put (tmp.path() + "/other/Clap.wav");
    w->showLeftTab (8);
    ft::wait (100);
    auto* v = w->drumsView;
    for (int p = 1; p <= 4; ++p)
        for (int r = 0; r < 16; r += p)
            sq.setCell (0, r, p - 1, seq::Cell { 60, 100, 1, 0 });

    ft::section ("1. Boutons M et S");
    ft::check (v->isVisible() && v->muteRect (3, false).left() > v->nameRect (3).left() + 100 && v->muteRect (16, true).bottom() < v->height(), "deux boutons au bout de chaque nom");
    const int chosen = v->selectedPad;
    click (v, v->muteRect (3, false).center());
    ft::check (st.soundMute[at (0, 3)] && v->selectedPad == chosen, "M : son 3 coupe, la ligne choisie ne change pas");
    click (v, v->muteRect (2, true).center());
    ft::check (st.soundSolo[at (0, 2)] && st.soundTag (0, 1) == 'm', "S : son 2 seul, les autres muets");
    v->grab().save ("c2_grid.png");
    w->setMaschineMode (MainWindow::ModeDrums);
    ft::wait (50);
    ft::screens (*w).save ("c2_screens.png");
    click (v, v->muteRect (2, true).center());
    click (v, v->muteRect (3, false).center());
    ft::check (! st.soundSolo[at (0, 2)] && ! st.soundMute[at (0, 3)], "encore : comme avant");
    click (v, QPointF (v->nameRect (4).left() + 20, v->nameRect (4).center().y()));
    ft::check (v->selectedPad == 4, "clic sur le nom : la ligne, comme avant");

    ft::section ("2. Reset : reglages de depart (choix 1a), ceux du kit s'il en a (2a)");
    const auto spoil = [&] (size_t i)
    {
        st.soundVolume[i] = 20; st.soundPan[i] = 5; st.soundPitch[i] = 50; st.soundCutoff[i] = 11; st.releaseMs[i] = 999; st.soundPoly[i] = 9;
        st.soundReverse[i] = true; st.loopStart[i] = 0.1f; st.loopEnd[i] = 0.2f; st.playMode[i] = S::Loop;
        st.soundLabel[i] = "NAME"; st.soundColor[i] = QColor (1, 2, 3);
        S::setBit (st.cutMask[i], S::index (0, 9), true);
    };
    const auto shown = [&] (size_t i) { return QString ("%1 %2 %3 %4 r%5 p%6 m%7 %8 %9").arg (st.soundVolume[i]).arg (st.soundPan[i]).arg (st.soundPitch[i]).arg (st.soundCutoff[i]).arg (st.releaseMs[i])
                                              .arg (st.soundPoly[i]).arg (st.playMode[i]).arg (st.soundReverse[i].load()).arg (st.loopStart[i].load()) + QString (" %1").arg (st.loopEnd[i].load()); };
    st.samples[at (0, 7)] = plain;
    spoil (at (0, 7));
    const QString spoiled = shown (at (0, 7));
    w->resetSound (0, 7);
    ft::check (shown (at (0, 7)) == QString ("100 64 64 90 r150 p16 m%1 0 0 1").arg ((int) S::Gate), "son seul : ceux de l'appli : " + shown (at (0, 7)));
    ft::check (st.samples[at (0, 7)] == plain && st.soundLabel[at (0, 7)] == "NAME" && st.soundColor[at (0, 7)] == QColor (1, 2, 3) && S::hasBit (st.cutMask[at (0, 7)], S::index (0, 9)), "le son, son nom, sa couleur et ses coupures restent");
    w->undo (false);
    ft::check (shown (at (0, 7)) == spoiled, "Cmd + Z : ses reglages d'avant");
    st.samples[at (0, 8)] = kit + "/02 Snare.wav";   // le son 2 du kit, pose sur le pad 8
    spoil (at (0, 8));
    w->resetSound (0, 8);
    ft::check (shown (at (0, 8)) == "80 30 66 70 r300 p2 m1 1 0.25 0.5", "son d'un kit : les reglages du kit : " + shown (at (0, 8)));
    st.samples[at (0, 5)] = kit + "/01 Kick.wav";
    spoil (at (0, 5));
    w->resetSound (0, 5);
    ft::check (shown (at (0, 5)) == QString ("100 64 64 90 r150 p16 m%1 0 0 1").arg ((int) S::OneShot), "kit qui ne dit rien de ce son : One-shot : " + shown (at (0, 5)));

    ft::section ("3. Menu du nom : Empty, Clear Notes ; cadenas");
    QStringList texts;
    const auto menu = [&] (const char* text, int pad)
    {
        texts.clear();
        ft::readMenuAndPick (&texts, text);
        const QPoint p (30, (int) v->nameRect (pad).center().y());
        QContextMenuEvent e (QContextMenuEvent::Mouse, p, v->mapToGlobal (p));
        QCoreApplication::sendEvent (v, &e);
        ft::wait (60);
    };
    menu ("Empty Sound (keeps the notes)", 7);
    ft::check (texts.contains ("Open Plugin Window (off)") && w->soundIsEmpty (0, 7) && st.soundLabel[at (0, 7)].isEmpty() && v->selectedPad == 7, "Empty Sound : plus de son");
    w->undo (false);
    ft::check (st.samples[at (0, 7)] == plain && st.soundLabel[at (0, 7)] == "NAME", "Cmd + Z : le son revient");
    const auto notes = [&] (int pad) { int n = 0; for (int r = 0; r < 16; ++r) n += ! sq.pattern (0).rows[(size_t) r][(size_t) pad - 1].empty(); return n; };
    menu ("Clear Notes (whole pattern)", 2);
    ft::check (notes (2) == 0 && notes (1) == 16 && ! w->soundIsEmpty (0, 2), "Clear Notes : les notes du son 2, le son reste");
    w->undo (false);
    ft::check (notes (2) == 8, "Cmd + Z : les notes reviennent");
    menu ("", 1);
    ft::check (texts.contains ("Default Sound (Kick) (off)"), "Default Sound : gris si le pad l'a deja");
    st.samples[at (0, 1)] = plain;
    menu ("Default Sound (Kick)", 1);
    ft::check (st.samples[at (0, 1)].isEmpty() && st.synth[at (0, 1)] == -1 && ! w->soundIsEmpty (0, 1) && notes (1) == 16, "Default Sound : le Kick du pad, les notes restent");
    w->undo (false);
    ft::check (st.samples[at (0, 1)] == plain, "Cmd + Z : le son d'avant");
    menu ("Reset Sound Settings", 7);
    ft::check (st.soundVolume[at (0, 7)] == 100, "Reset Sound Settings");
    w->drumsEditButton->setChecked (false);
    ft::check (w->drumsLocked(), "cadenas ferme");
    click (v, v->muteRect (1, false).center());
    ft::check (st.soundMute[at (0, 1)], "M marche aussi, cadenas ferme");
    click (v, v->muteRect (1, false).center());
    w->drumsEditButton->setChecked (true);

    ft::section ("4. Glisser un fichier audio sur une ligne");
    {
        QMimeData mime;
        mime.setUrls ({ QUrl::fromLocalFile (put (tmp.path() + "/b.wav")), QUrl::fromLocalFile (put (tmp.path() + "/a.wav")) });
        const QPointF p (300, v->nameRect (11).center().y());
        QDragEnterEvent in (p.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent (v, &in);
        QDropEvent drop (p, Qt::CopyAction, &mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent (v, &drop);
        ft::wait (60);
        ft::check (in.isAccepted() && st.samples[at (0, 11)].endsWith ("/a.wav") && st.samples[at (0, 12)].endsWith ("/b.wav") && v->selectedPad == 11, "deux fichiers : ligne 11 et la suivante");
        QMimeData text;
        text.setText ("x");
        QDragEnterEvent no (p.toPoint(), Qt::CopyAction, &text, Qt::LeftButton, {});
        no.ignore();
        QCoreApplication::sendEvent (v, &no);
        ft::check (! no.isAccepted(), "autre chose qu'un son : refuse");
    }

    ft::section ("5. Maschine : MUTE + pad comme avant ; Shift + 2, 3, 4");
    ft::button (*w, "mute", true);
    ft::pad (*w, 6, true);
    ft::pad (*w, 6, false);
    ft::wait (40);
    ft::check (st.soundMute[at (0, 6)], "MUTE + pad 6 : coupe");
    {
        const auto lit = [&] (int p) { fuzzy::control::Mk3Lights l; w->paintDrumsLights (l); auto m = l; m.setPad (p, fuzzy::control::kWhiteHue, fuzzy::control::Shade::Bright); return m.padFrame() == l.padFrame(); };
        ft::check (lit (6) && ! lit (5), "MUTE tenu : le pad du son coupe est blanc, pas les autres");
        ft::screens (*w).save ("c2_mute.png");
        ft::button (*w, "mute", false);
        ft::check (! lit (6), "MUTE relache : les pads sont les pas");
    }
    v->selectedPad = 11;
    ft::press (*w, "screen_3");
    ft::press (*w, "screen_4");
    ft::check (! w->soundIsEmpty (0, 11), "sans Shift : rien");
    ft::shift (*w, true);
    ft::wait (40);
    ft::screens (*w).save ("c2_shift.png");
    st.soundVolume[at (0, 11)] = 33;
    ft::press (*w, "screen_3");
    ft::check (st.soundVolume[at (0, 11)] == 100 && w->toastText == "SOUND 11: SETTINGS RESET", "Shift + 3 RESET : " + w->toastText);
    ft::press (*w, "screen_4");
    ft::check (w->soundIsEmpty (0, 11), "Shift + 4 EMPTY");
    ft::screens (*w).save ("c2_shift_toast.png");
    const QString before = st.samples[at (0, 11)];
    ft::press (*w, "screen_4");
    ft::check (st.samples[at (0, 11)] == before, "deja vide : seulement un message");
    v->selectedPad = 12;
    ft::press (*w, "screen_2");
    ft::shift (*w, false);
    ft::wait (60);
    ft::check (w->maschineMode == MainWindow::ModeBrowser && w->brTarget.second == 12, "Shift + 2 LOAD : BROWSER, pour le son 12");
    ft::press (*w, "browser");
    ft::check (w->maschineMode == MainWindow::ModeDrums && v->selectedPad == 12, "BROWSER a nouveau : retour a DRUMS");
    v->selectedPad = 9;
    ft::press (*w, "browser");
    ft::check (w->maschineMode == MainWindow::ModeBrowser && w->brTarget.second == 9, "bouton BROWSER depuis DRUMS : le son de la ligne choisie");
    w->selectSound (10);
    ft::press (*w, "browser");
    ft::check (w->maschineMode == MainWindow::ModeDrums && v->selectedPad == 10, "BROWSER a nouveau : DRUMS, sur le son vise");
    ft::press (*w, "macro");
    ft::check (w->maschineMode == MainWindow::ModeNone, "MACRO : DRUMS ferme");
    ft::press (*w, "browser");
    ft::press (*w, "browser");
    ft::check (w->maschineMode == MainWindow::ModeNone, "BROWSER ouvert normalement : ferme, comme avant");
    return ft::finish ("c2_drum_sounds_test");
})
