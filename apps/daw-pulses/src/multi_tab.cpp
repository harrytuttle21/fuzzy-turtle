// Fuzzy John DAW Pulses — onglet Multi : le cablage de la vue (V6a). Licence : GPLv3.
//
// Les pistes sont ajoutees a la demande. Un fichier depose devient un bloc : l'appli lui donne un
// emplacement dans le moteur, le moteur le charge et renvoie sa duree et sa forme d'onde. En V6a
// rien n'est encore joue.
#include "main_window.h"

#include "engine_link.h"
#include "multi_view.h"
#include "plugins.h"
#include "transport.h"

#include <QCheckBox>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>

// MainWindow a deja un type Clip a lui : on nomme donc les notres en entier.
QWidget* MainWindow::buildMulti()
{
    auto* panel = new QWidget;
    auto* col = new QVBoxLayout (panel);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (4);

    auto* head = new QHBoxLayout;
    head->setContentsMargins (6, 4, 6, 0);
    auto* addTrack = new QPushButton (tr ("+ Track"));
    addTrack->setFocusPolicy (Qt::NoFocus);
    addTrack->setToolTip (tr ("Add an audio track, then drop an audio file on it"));
    auto* snap = new QCheckBox (tr ("Snap to bar"));
    snap->setChecked (true);
    snap->setFocusPolicy (Qt::NoFocus);
    auto* zoomOut = new QPushButton ("−");
    auto* zoomIn = new QPushButton ("+");
    auto* hint = new QLabel (tr ("Drop an audio file · drag a block to move it · Delete removes it "
                                 "· Cmd + wheel zooms · wheel scrolls"));
    hint->setStyleSheet ("color:#8a8a96");
    for (auto* b : { zoomOut, zoomIn })
    {
        b->setFixedWidth (26);
        b->setFocusPolicy (Qt::NoFocus);
    }
    head->addWidget (addTrack);
    head->addWidget (snap);
    head->addSpacing (8);
    head->addWidget (zoomOut);
    head->addWidget (zoomIn);
    head->addSpacing (10);
    head->addWidget (hint, 1);
    col->addLayout (head);

    multiView = new MultiView (state);
    col->addWidget (multiView, 1);

    connect (addTrack, &QPushButton::clicked, this, [this] { addMultiTrack(); });
    connect (snap, &QCheckBox::toggled, this, [this] (bool on) { multiView->snapToBar = on; });
    connect (zoomOut, &QPushButton::clicked, this, [this] { multiView->setZoom (multiView->zoom() / 1.4); });
    connect (zoomIn, &QPushButton::clicked, this, [this] { multiView->setZoom (multiView->zoom() * 1.4); });
    connectMulti();
    return panel;
}

void MainWindow::connectMulti()
{
    multiView->playheadSeconds = [this] { return transport->multiSeconds(); };
    multiView->bpm = transport->bpm();
    multiView->trackFxName = [this] (int track, int slot)
    {
        if (track < 0 || track >= session::State::kMultiFxTracks)
            return QString();
        const QString& path = state.fxPath[(size_t) session::State::multiFxChain (track)][(size_t) slot];
        return path.isEmpty() ? QString() : plugins::nameOf (path);
    };

    connect (multiView, &MultiView::clipDropped, this, [this] (int track, const QString& file, double start)
    {
        addClip (track, file, start);
    });
    connect (multiView, &MultiView::clipRemoved, this, [this] (int track, int index)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        const session::Clip c = state.multi[track].clips[index];
        if (c.slot >= 0 && engine->running())
            engine->loadClip (c.slot, {});               // le moteur libere le fichier
        state.multi[track].clips.remove (index);
        statusBar()->showMessage (tr ("%1 removed").arg (QFileInfo (c.file).fileName()), 2500);
        syncMultiTimeline();
        multiView->update();
    });
    connect (multiView, &MultiView::clipMoved, this, [this] (int track, int index, int newTrack, double start)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        session::Clip c = state.multi[track].clips[index];
        c.start = std::max (0.0, start);
        if (newTrack == track)
            state.multi[track].clips[index] = c;
        else if (newTrack >= 0 && newTrack < state.multi.size())
        {
            state.multi[track].clips.remove (index);
            state.multi[newTrack].clips.append (c);
        }
        syncMultiTimeline();
        multiView->update();
    });
    // Clic droit sur l'en-tete : renommer, ajouter, retirer (la croix a disparu, trop facile a cliquer)
    connect (multiView, &MultiView::trackMenuRequested, this, [this] (int track, const QPoint& where)
    {
        if (track < 0 || track >= state.multi.size())
            return;
        QMenu menu (this);
        menu.addAction (tr ("Rename..."), this, [this, track]
        {
            bool ok = false;
            const QString name = QInputDialog::getText (this, tr ("Track name"), tr ("Name:"),
                                                        QLineEdit::Normal, state.multi[track].name, &ok);
            if (ok && ! name.trimmed().isEmpty())
                state.multi[track].name = name.trimmed();
            multiView->update();
        });
        menu.addAction (tr ("Add Track"), this, [this] { addMultiTrack(); });
        menu.addSeparator();
        menu.addAction (tr ("Remove Track"), this, [this, track] { removeMultiTrack (track); });
        menu.exec (where);
    });
    // Clic droit sur un bloc (ou sur une piste vide) : copier, couper, coller, enlever
    connect (multiView, &MultiView::clipMenuRequested, this, [this] (int track, int index, const QPoint& where)
    {
        if (track < 0 || track >= state.multi.size())
            return;
        QMenu menu (this);
        const bool onClip = index >= 0 && index < state.multi[track].clips.size();
        if (onClip)
        {
            menu.addAction (tr ("Copy"), this, [this, track, index] { copyClip (track, index, false); });
            menu.addAction (tr ("Cut"), this, [this, track, index] { copyClip (track, index, true); });
        }
        auto* paste = menu.addAction (tr ("Paste"), this, [this, track] { pasteClip (track); });
        paste->setEnabled (! multiClipboard.file.isEmpty());
        if (onClip)
        {
            menu.addSeparator();
            menu.addAction (tr ("Remove"), this, [this, track, index] { emit multiView->clipRemoved (track, index); });
        }
        menu.exec (where);
    });
    // Bouton FX d'une piste : les 4 cases, comme dans le Mixer
    connect (multiView, &MultiView::trackFxRequested, this, [this] (int track, const QPoint& where)
    {
        if (track < 0 || track >= session::State::kMultiFxTracks)
        {
            statusBar()->showMessage (tr ("Effects are available on the first %1 audio tracks.")
                                          .arg (session::State::kMultiFxTracks), 5000);
            return;
        }
        const int chain = session::State::multiFxChain (track);
        QMenu menu (this);
        for (int k = 0; k < session::State::kFxSlots; ++k)
        {
            const QString name = state.fxPath[(size_t) chain][(size_t) k].isEmpty()
                               ? tr ("empty") : plugins::nameOf (state.fxPath[(size_t) chain][(size_t) k]);
            menu.addAction (tr ("%1. %2").arg (k + 1).arg (name), this, [this, chain, k, where]
            {
                if (state.fxPath[(size_t) chain][(size_t) k].isEmpty())
                    chooseFx (chain, k);
                else
                    fxMenu (chain, k, where);
            });
        }
        menu.exec (where);
    });
    connect (multiView, &MultiView::trackMuteSoloChanged, this, [this] { syncMultiTimeline(); multiView->update(); });
    // V6b : clic sur la regle — la tete de lecture se pose la (et la lecture suit, si elle tourne)
    connect (multiView, &MultiView::playheadMoved, this, [this] (double seconds)
    {
        transport->setMultiSeconds (seconds);
        statusBar()->showMessage (tr ("Audio timeline at %1:%2").arg ((int) seconds / 60)
                                      .arg ((int) seconds % 60, 2, 10, QChar ('0')), 2000);
        multiView->update();
    });

    // Le moteur a charge un bloc : sa duree et sa forme d'onde arrivent
    connect (engine, &EngineLink::clipLoaded, this,
             [this] (int slot, const QString& file, double seconds, const QString& error, const QVector<float>& peaks)
    {
        for (session::MultiTrack& t : state.multi)
            for (session::Clip& c : t.clips)
                if (c.slot == slot && c.file == file)
                {
                    c.length = seconds;
                    c.peaks = peaks;
                    c.error = error;
                    if (! error.isEmpty())
                        statusBar()->showMessage (tr ("%1: %2").arg (QFileInfo (file).fileName(), error), 6000);
                }
        multiView->update();
    });
    // Moteur relance : il ne connait plus aucun bloc, on les lui renvoie
    connect (engine, &EngineLink::stateChanged, this, [this] { syncClips(); });
}

void MainWindow::removeMultiTrack (int track)
{
    if (track < 0 || track >= state.multi.size())
        return;
    const session::MultiTrack& t = state.multi[track];
    if (! t.clips.isEmpty()
        && QMessageBox::question (this, tr ("Remove Track"),
                                  tr ("Remove %1 and its %2 block(s)?").arg (t.name).arg (t.clips.size()))
           != QMessageBox::Yes)
        return;
    if (engine->running())
        for (const session::Clip& c : state.multi[track].clips)
            if (c.slot >= 0)
                engine->loadClip (c.slot, {});
    state.multi.remove (track);
    syncMultiTimeline();
    multiView->update();
}

void MainWindow::copyClip (int track, int index, bool cut)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
        return;
    multiClipboard = state.multi[track].clips[index];
    multiClipboard.slot = -1;                                 // le collage prendra son propre emplacement
    statusBar()->showMessage (cut ? tr ("%1 cut").arg (QFileInfo (multiClipboard.file).fileName())
                                  : tr ("%1 copied").arg (QFileInfo (multiClipboard.file).fileName()), 2500);
    if (cut)
        emit multiView->clipRemoved (track, index);
}

void MainWindow::pasteClip (int track)
{
    if (multiClipboard.file.isEmpty() || track < 0 || track >= state.multi.size())
        return;
    // Colle a la tete de lecture : c'est la ou on regarde, et ca evite de recouvrir le bloc copie
    addClip (track, multiClipboard.file, transport->multiSeconds());
}

void MainWindow::addMultiTrack()
{
    session::MultiTrack t;
    t.name = tr ("Audio %1").arg (state.multi.size() + 1);
    state.multi.append (t);
    syncMultiTimeline();
    multiView->update();
}

int MainWindow::freeClipSlot() const
{
    QSet<int> used;
    for (const session::MultiTrack& t : state.multi)
        for (const session::Clip& c : t.clips)
            if (c.slot >= 0)
                used.insert (c.slot);
    for (int i = 0; i < kClipSlots; ++i)
        if (! used.contains (i))
            return i;
    return -1;
}

void MainWindow::addClip (int track, const QString& file, double start)
{
    if (track < 0 || track >= state.multi.size())
        return;
    const int slot = freeClipSlot();
    if (slot < 0)
    {
        statusBar()->showMessage (tr ("No room left: %1 blocks at most for now.").arg (kClipSlots), 6000);
        return;
    }
    session::Clip c;
    c.file = file;
    c.start = std::max (0.0, start);
    c.slot = slot;
    if (engine->running())
        c.length = 1.0;                                  // place provisoire, la vraie duree arrive
    else
    {
        c.length = 4 * 240.0 / std::max (20.0, transport->bpm());   // 4 mesures, en attendant
        c.error = tr ("engine stopped");
    }
    state.multi[track].clips.append (c);
    if (engine->running())
        engine->loadClip (slot, file);
    syncMultiTimeline();
    multiView->update();
}

void MainWindow::syncClips()
{
    // Tous les blocs du projet sont (re)donnes au moteur : c'est lui qui tient les fichiers
    if (! engine->running())
        return;
    for (session::MultiTrack& t : state.multi)
        for (session::Clip& c : t.clips)
        {
            if (c.file.isEmpty())
                continue;
            if (c.slot < 0)
                c.slot = freeClipSlot();
            if (c.slot >= 0)
                engine->loadClip (c.slot, c.file);
        }
    syncMultiTimeline();
}

void MainWindow::syncMultiTimeline()
{
    // V6b : le moteur garde en permanence la liste des blocs et leur position, pour que le Play
    // parte juste. On n'efface que les places qui servaient avant : pendant la lecture, un bloc
    // deja en train de sonner n'est jamais coupe une fraction de seconde pour etre repose.
    if (! engine->running())
        return;
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
    {
        int index = 0;
        if (t < state.multi.size())
        {
            const session::MultiTrack& track = state.multi[t];
            engine->setClipTrack (t, track.mute, track.solo, track.volume);
            for (const session::Clip& c : track.clips)
                if (c.slot >= 0 && index < kClipSpots)
                    engine->setClipSpot (t, index++, c.slot, c.start);
        }
        for (int k = index; k < sentSpots[(size_t) t]; ++k)
            engine->setClipSpot (t, k, -1, 0);               // places liberees
        sentSpots[(size_t) t] = index;
    }
}
