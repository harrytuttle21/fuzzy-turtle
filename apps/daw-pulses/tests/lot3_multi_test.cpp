// Lot 3 (08/12) : vue Multi : bouton rond de Pan par piste (glisser, double-clic = centre, garde
// dans le projet, envoye au moteur), « FX » orange / rouge, bouton Loop (meme interrupteur et meme
// zone que la Song, aussi quand le Multi joue seul).
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include "harness.h"

namespace {

void mouse (QWidget* v, QEvent::Type type, const QPointF& p, Qt::MouseButton b, Qt::MouseButtons bs)
{
    QMouseEvent e (type, p, v->mapToGlobal (p), b, bs, Qt::NoModifier);
    QApplication::sendEvent (v, &e);
}

double lastPan (ft::FakeEngine& fake, int track)
{
    double pan = -1;
    for (const auto& m : fake.only ("/fuzzy/proto/clip/track"))
        if (m.arg (0) == track && m.args.size() >= 5)
            pan = m.args.value (4).toDouble();
    return pan;
}

bool lastLoop (ft::FakeEngine& fake, double& from, double& to)
{
    const auto all = fake.only ("/fuzzy/proto/clip/loop");
    if (all.empty())
        return false;
    from = all.back().args.value (0).toDouble();
    to = all.back().args.value (1).toDouble();
    return true;
}

// Y a-t-il des pixels de cette couleur (a peu pres) dans le bouton FX de la piste ?
bool fxHasColor (MultiView* v, int track, QColor want)
{
    const QImage img = v->grab (v->buttonRect (track, 3).toAlignedRect()).toImage();
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
        {
            const QColor c = img.pixelColor (x, y);
            if (std::abs (c.red() - want.red()) < 30 && std::abs (c.green() - want.green()) < 30
                && std::abs (c.blue() - want.blue()) < 30)
                return true;
        }
    return false;
}

void writePlugin (const QString& path, const QString& name)
{
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<plugin name=\"%1\"/>\n").arg (name).toUtf8());
}

} // namespace

FT_TEST_MAIN ("lot3_multi_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->multiDock->show();
    w->multiDock->raise();
    w->addMultiTrack (false);
    w->addMultiTrack (false);
    ft::wait (200);
    MultiView* v = w->multiView;

    // ------------------------------------------------------------ pan
    ft::section ("Pan : petit bouton rond sur la ligne M S R FX");
    const QRectF pr = v->panRect (0);
    ft::check (v->headerRect (0).contains (pr), "le bouton est dans l'en-tete de la piste");
    ft::check (! pr.intersects (v->buttonRect (0, 3)), "il ne touche pas FX");
    ft::check (v->faderRect (0).isEmpty() || ! pr.intersects (v->faderRect (0)), "il ne touche pas le fader");
    ft::check (w->state.multi[0].pan == 64, "au depart : centre");

    fake.clear();
    const size_t undoBefore = w->undoStack.size();
    const QPointF c = pr.center();
    mouse (v, QEvent::MouseButtonPress, c, Qt::LeftButton, Qt::LeftButton);
    mouse (v, QEvent::MouseMove, c + QPointF (0, -20), Qt::NoButton, Qt::LeftButton);
    mouse (v, QEvent::MouseButtonRelease, c + QPointF (0, -20), Qt::LeftButton, Qt::NoButton);
    ft::wait (100);
    ft::check (w->state.multi[0].pan == 84, QString ("glisser 20 px vers le haut : R20 (%1)").arg (MultiView::panText (w->state.multi[0].pan)));
    ft::check (w->state.multi[1].pan == 64, "l'autre piste ne bouge pas");
    const double sent = lastPan (fake, 0);
    ft::check (std::abs (sent - (0.5 + 20 / 126.0)) < 0.002, QString ("moteur : pan %1").arg (sent));
    ft::check (w->undoStack.size() == undoBefore + 1, "F2 : une etape d'annulation (avant : aucune)");

    mouse (v, QEvent::MouseButtonPress, c, Qt::LeftButton, Qt::LeftButton);
    mouse (v, QEvent::MouseMove, c + QPointF (0, 200), Qt::NoButton, Qt::LeftButton);
    mouse (v, QEvent::MouseButtonRelease, c + QPointF (0, 200), Qt::LeftButton, Qt::NoButton);
    ft::wait (80);
    ft::check (w->state.multi[0].pan == 0, "tout en bas : L64 (butee)");
    ft::check (std::abs (lastPan (fake, 0)) < 0.002, "moteur : 0 (tout a gauche)");
    v->grab (v->headerRect (0).toAlignedRect().adjusted (0, 0, 0, 0)).save ("lot3_pan_left.png");

    fake.clear();
    QMouseEvent dbl (QEvent::MouseButtonDblClick, c, v->mapToGlobal (c), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent (v, &dbl);
    ft::wait (80);
    ft::check (w->state.multi[0].pan == 64, "double-clic : centre");
    ft::check (std::abs (lastPan (fake, 0) - 0.5) < 1e-6, QString ("moteur : centre exact 0,5 (%1)").arg (lastPan (fake, 0)));

    ft::section ("Pan garde dans le projet (absent = centre)");
    w->state.multi[0].pan = 30;
    {
        Project p;
        p.fromApp (w->sequencer, w->state, 120);
        const QJsonArray tracks = QJsonDocument::fromJson (p.text()).object()["multi"].toArray();
        ft::check (tracks.size() == 2, QString ("2 pistes dans le JSON (%1)").arg (tracks.size()));
        ft::check (tracks[0].toObject()["pan"].toInt (-1) == 30, "piste 1 : pan 30");
        ft::check (! tracks[1].toObject().contains ("pan"), "piste 2 au centre : pas de cle");
        session::State st2;
        seq::Sequencer sq2;
        int bpm = 0;
        p.toApp (sq2, st2, bpm);
        ft::check (st2.multi.size() == 2 && st2.multi[0].pan == 30 && st2.multi[1].pan == 64, "relu : 30 et centre");
    }

    // ------------------------------------------------------------ FX
    ft::section ("FX : orange si un effet est en Bypass, rouge si tous sont coupes");
    const int ch = session::State::multiFxChain (0);
    ft::check (v->trackFxState (0) == 0, "aucun effet : normal");
    QTemporaryDir tmp;
    writePlugin (tmp.filePath ("a.fzplugin"), "Delay");
    writePlugin (tmp.filePath ("b.fzplugin"), "Verb");
    w->state.fxPath[ch][0] = tmp.filePath ("a.fzplugin");
    w->state.fxPath[ch][1] = tmp.filePath ("b.fzplugin");
    ft::check (v->trackFxState (0) == 0, "2 effets actifs : normal");
    w->state.fxBypass[ch][0] = true;
    ft::check (v->trackFxState (0) == 1, "1 en Bypass : orange");
    v->update();
    ft::wait (60);
    v->grab (v->headerRect (0).toAlignedRect()).save ("lot3_fx_orange.png");
    ft::check (fxHasColor (v, 0, QColor (252, 140, 40)), "image : « FX 2 » en orange");
    w->state.fxBypass[ch][1] = true;
    ft::check (v->trackFxState (0) == 2, "les 2 en Bypass : rouge");
    w->state.fxBypass[ch][0] = w->state.fxBypass[ch][1] = false;
    w->state.fxChainOff[ch] = true;
    ft::check (v->trackFxState (0) == 2, "chaine coupee : rouge");
    v->update();
    ft::wait (60);
    v->grab (v->headerRect (0).toAlignedRect()).save ("lot3_fx_red.png");
    ft::check (fxHasColor (v, 0, QColor (235, 70, 60)), "image : « FX 2 » en rouge");
    ft::check (! fxHasColor (v, 0, QColor (252, 140, 40)), "image : plus d'orange");
    w->state.fxChainOff[ch] = false;
    w->state.fxPath[ch][0].clear();
    w->state.fxPath[ch][1].clear();

    // ------------------------------------------------------------ Loop
    ft::section ("Loop : un seul interrupteur pour la Song et le Multi");
    ft::check (w->multiLoopButton && w->multiLoopButton->isVisible(), "bouton Loop dans le Multi");
    w->sequencer.setSong ({ seq::SongEntry { 0 }, seq::SongEntry { 1 }, seq::SongEntry { 0 } });
    const auto song = w->sequencer.song();
    const int r0 = w->sequencer.entryRows (song[0]), r1 = w->sequencer.entryRows (song[1]), r2 = w->sequencer.entryRows (song[2]);
    const double rs = w->transport->rowSeconds();
    w->setSongMode (false);                          // le Multi joue seul
    w->setLoopOn (false);                            // (Loop est allume au depart)
    ft::check (! w->multiLoopButton->isChecked() && ! w->loopButton->isChecked(), "setLoopOn (false) : 2 boutons eteints");
    fake.clear();
    w->multiLoopButton->click();
    ft::wait (80);
    ft::check (w->sequencer.songLoop(), "Loop du Multi : la Song boucle aussi");
    ft::check (w->loopButton->isChecked(), "le bouton Loop de la Song s'allume");
    double lf = 0, lt = 0;
    ft::check (lastLoop (fake, lf, lt) && std::abs (lf) < 1e-6 && std::abs (lt - (r0 + r1 + r2) * rs) < 1e-6,
               QString ("pas de zone : toute la Song (%1 a %2 s)").arg (lf).arg (lt));

    fake.clear();
    emit w->songView->loopRegion (1, 1);             // zone : le 2e bloc
    ft::wait (60);
    ft::check (lastLoop (fake, lf, lt) && std::abs (lf - r0 * rs) < 1e-6 && std::abs (lt - (r0 + r1) * rs) < 1e-6,
               QString ("zone 2e bloc : %1 a %2 s").arg (lf).arg (lt));

    ft::section ("Le Multi joue seul : la tete revient au debut de la zone");
    w->transport->setMultiSeconds (lt - 0.05);
    w->transport->play();
    ft::wait (250);
    const double at = w->transport->multiSeconds();
    ft::check (at >= lf && at < lf + 0.4, QString ("apres 0,25 s : %1 s (zone %2 - %3)").arg (at).arg (lf).arg (lt));
    w->transport->stop();
    ft::wait (60);

    ft::section ("Cale sur la Song (mode Song) : la Song s'en charge, pas de boucle a part");
    fake.clear();
    w->setSongMode (true);
    w->transport->updateMultiLoop();
    ft::check (lastLoop (fake, lf, lt) && lt <= lf, "pas de boucle du Multi a part");

    ft::section ("Loop eteint depuis la Song : le Multi s'eteint aussi");
    w->setSongMode (false);
    w->transport->updateMultiLoop();
    fake.clear();
    w->loopButton->click();
    ft::wait (60);
    ft::check (! w->sequencer.songLoop() && ! w->multiLoopButton->isChecked(), "les 2 boutons eteints");
    ft::check (lastLoop (fake, lf, lt) && lt <= lf, "moteur : plus de boucle");
    w->grab().save ("lot3_multi.png");
})
