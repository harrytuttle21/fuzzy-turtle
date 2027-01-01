// Fuzzy John DAW Pulses — onglet Multi : le cablage de la vue (V6a). Licence : GPLv3.
//
// Les pistes sont ajoutees a la demande. Un fichier depose devient un bloc : l'appli lui donne un
// emplacement dans le moteur, le moteur le charge et renvoie sa duree et sa forme d'onde. En V6a
// rien n'est encore joue.
#include "main_window.h"

#include "engine_link.h"
#include "multi_view.h"
#include "audio_main.h"
#include "audio_blocks.h"
#include <QComboBox>
#include "maschine_link.h"
#include "plugins.h"
#include "transport.h"
#include "wave_loader.h"

#include <QCheckBox>
#include <QSettings>
#include "song_view.h"
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStatusBar>
#include <QPainter>
#include <QVBoxLayout>

#include <cmath>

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
    // AH1 : toutes les pistes au plus court / au plus haut (aussi sur la ligne AUDIO de Songs)
    const auto heightButton = [this] (bool tall)
    {
        auto* b = new QPushButton;
        QPixmap icon (QSize (18, 18) * 2);
        icon.setDevicePixelRatio (2);
        icon.fill (Qt::transparent);
        {
            QPainter g (&icon);
            audio::paintHeightIcon (g, QRectF (0, 0, 18, 18), tall, QColor (210, 210, 222));
        }
        const int height = tall ? audio::TrackHeader::kMaxHeight : audio::TrackHeader::kMinHeight;
        b->setIcon (QIcon (icon));
        b->setIconSize ({ 18, 18 });
        b->setCheckable (true);
        b->setFocusPolicy (Qt::NoFocus);
        b->setProperty ("trackHeight", height);
        b->setObjectName (tall ? "tracksTallest" : "tracksShortest");
        b->setToolTip (tall ? tr ("All audio tracks as tall as possible. Click again: your heights come back")
                            : tr ("All audio tracks as short as possible: name, M and S. Click again: your heights come back"));
        connect (b, &QPushButton::clicked, this, [this, height] { fitTrackHeights (height); });
        return b;
    };
    multiShortest = heightButton (false);
    multiTallest = heightButton (true);
    // S2a (1b) : Bar / Beat / 1/16 / Off, le meme choix que sur la ligne AUDIO de Songs (avant : une case « Snap to bar »)
    multiSnap = new QComboBox;
    for (const int mode : { audio::SnapBar, audio::SnapBeat, audio::SnapStep, audio::SnapOff })
        multiSnap->addItem (tr ("Snap: %1").arg (audio::snapNames()[mode]), mode);
    multiSnap->setFocusPolicy (Qt::NoFocus);
    multiSnap->setToolTip (tr ("Where the audio blocks stick when you move or shorten them (same choice in Songs)"));
    auto* hint = new QLabel (tr ("Drop an audio file, or right-click a track · Cmd + click the names: several tracks · drag a block to move it · Delete removes it "
                                 "· Cmd + wheel zooms · wheel scrolls"));
    hint->setStyleSheet ("color:#8a8a96");
    hint->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);   // peut retrecir
    // V6h : Free run : la timeline ne suit pas les retours de boucle et les sauts de la Song
    auto* freeRun = new QCheckBox (tr ("Free run"));
    multiFreeRun = freeRun;                          // F1
    freeRun->setFocusPolicy (Qt::NoFocus);
    freeRun->setToolTip (tr ("Checked: the audio timeline runs straight on, even when the Song loops or jumps.\n"
                             "Unchecked: in Song mode, it stays locked to the scenes."));
    freeRun->setChecked (QSettings().value ("multiFreeRun", false).toBool());
    transport->setMultiFollowsSong (! freeRun->isChecked());
    connect (freeRun, &QCheckBox::toggled, this, [this] (bool on)
    {
        transport->setMultiFollowsSong (! on);
        transport->updateMultiLoop();                // lot 3
        QSettings().setValue ("multiFreeRun", on);
        if (songView)
            songView->update();
        statusBar()->showMessage (on ? tr ("Free run: the audio timeline runs straight on")
                                     : tr ("The audio timeline follows the Song"), 2500);
    });
    head->addWidget (addTrack);
    head->addWidget (multiShortest);
    head->addWidget (multiTallest);
    head->addWidget (multiSnap);
    head->addWidget (freeRun);
    // lot 3 (08/12) : Loop : le meme interrupteur et la meme zone que la Song, aussi quand le Multi joue seul
    multiLoopButton = new QPushButton (tr ("Loop"));
    multiLoopButton->setCheckable (true);
    multiLoopButton->setFocusPolicy (Qt::NoFocus);
    multiLoopButton->setToolTip (tr ("Same switch as the Song Loop: the audio timeline starts again at the end of the\n"
                                     "Song loop zone (no zone: the whole Song), even when Multi Audio plays alone.\n"
                                     "To loop one sound, exactly: PLAY SONG off, right-click it, Loop This Block"));
    multiLoopButton->setChecked (sequencer.songLoop());
    connect (multiLoopButton, &QPushButton::clicked, this, [this] (bool on) { setLoopOn (on); });
    head->addWidget (multiLoopButton);
    // V6i : solo commun (garde dans le projet)
    soloAllBox = new QCheckBox (tr ("Solo affects all"));
    soloAllBox->setFocusPolicy (Qt::NoFocus);
    soloAllBox->setToolTip (tr ("Checked: a solo anywhere (group, sound or Multi Audio track) silences everything else that is not solo.\n"
                                "Unchecked: pads and Multi Audio tracks have their own solos."));
    soloAllBox->setChecked (state.soloAll);
    connect (soloAllBox, &QCheckBox::toggled, this, [this] (bool on)
    {
        state.soloAll = on;
        projectModified = true;                      // reglage du projet
        updateTitle();
        refreshMuteSolo();
        statusBar()->showMessage (on ? tr ("Solo affects all: pads and Multi Audio share their solos")
                                     : tr ("Pads and Multi Audio tracks have their own solos"), 2500);
    });
    head->addWidget (soloAllBox);
    // V6i1 : A/M et A/S des pistes du Multi (comme ceux des pads, des groupes et du Mixer)
    multiUnmute = new QPushButton (tr ("A/M"));
    multiUnsolo = new QPushButton (tr ("A/S"));
    multiUnmute->setObjectName ("unmute");
    multiUnsolo->setObjectName ("unsolo");
    multiUnmute->setToolTip (tr ("A/M: turn every muted Multi Audio track back on (blue = something is muted). Maschine: hold MUTE + SOLO"));
    multiUnsolo->setToolTip (tr ("A/S: clear the solo of every Multi Audio track (yellow = something is solo). Maschine: Shift + SOLO"));
    for (auto* b : { multiUnmute, multiUnsolo })
    {
        b->setFocusPolicy (Qt::NoFocus);
        b->setEnabled (false);
        head->addWidget (b);
    }
    connect (multiUnmute, &QPushButton::clicked, this, [this] { clearMultiMuteSolo (false); });
    connect (multiUnsolo, &QPushButton::clicked, this, [this] { clearMultiMuteSolo (true); });
    head->addSpacing (10);                           // AV1 : volume general des pistes
    audioMainBar = new audio::MainVolumeBar (state);
    head->addWidget (audioMainBar);
    head->addStretch();
    col->addLayout (head);

    multiView = new MultiView (state);
    col->addWidget (multiView, 1);

    // V6d1 : en bas, l'aide puis Zoom H / V (un curseur chacun, comme dans Songs et le Piano Roll)
    auto* foot = new QHBoxLayout;
    foot->setContentsMargins (6, 0, 6, 4);
    auto* zoomLabel = new QLabel (tr ("Zoom  H"));
    zoomLabel->setObjectName ("hint");
    auto* vLabel = new QLabel (tr ("V"));
    vLabel->setObjectName ("hint");
    auto* zoomH = new QSlider (Qt::Horizontal);
    auto* zoomV = new QSlider (Qt::Horizontal);
    // H : le curseur suit le logarithme du zoom (4 a 400 pixels par seconde), sinon tout se joue a gauche
    constexpr double kZoomMin = 4.0, kZoomMax = 400.0;
    zoomH->setRange (0, 1000);
    zoomV->setRange (MultiView::kMinHeight, MultiView::kMaxHeight);
    for (auto* z : { zoomH, zoomV })
    {
        z->setFixedWidth (110);
        z->setFocusPolicy (Qt::NoFocus);
    }
    zoomH->setToolTip (tr ("Horizontal zoom: time (Cmd + wheel)"));
    zoomV->setToolTip (tr ("Vertical zoom: height of every track (drag the bottom of a track header to change only that one)"));
    foot->addWidget (hint, 1);
    foot->addWidget (zoomLabel);
    foot->addWidget (zoomH);
    foot->addSpacing (8);
    foot->addWidget (vLabel);
    foot->addWidget (zoomV);
    col->addLayout (foot);

    auto toSlider = [=] (double z) { return (int) std::lround (1000.0 * std::log (z / kZoomMin) / std::log (kZoomMax / kZoomMin)); };
    auto fromSlider = [=] (int v) { return kZoomMin * std::pow (kZoomMax / kZoomMin, v / 1000.0); };
    auto syncZooms = [this, zoomH, zoomV, toSlider]
    {
        const QSignalBlocker b1 (zoomH), b2 (zoomV);
        zoomH->setValue (toSlider (multiView->zoom()));
        zoomV->setValue (multiView->commonTrackHeight());
    };
    syncZooms();
    connect (multiView, &MultiView::zoomChanged, this, syncZooms);
    connect (multiView, &MultiView::changed, this, syncZooms);        // hauteur d'une piste tiree a la main
    connect (zoomH, &QSlider::valueChanged, this, [this, fromSlider] (int v) { multiView->setZoom (fromSlider (v)); });
    connect (zoomV, &QSlider::valueChanged, this, [this] (int v) { multiView->setAllTrackHeights (v); });

    connect (addTrack, &QPushButton::clicked, this, [this] { addMultiTrack(); });
    connect (multiSnap, &QComboBox::activated, this, [this] { setAudioSnap (multiSnap->currentData().toInt()); });
    setAudioSnap (QSettings().value ("audio/snap", (int) audio::SnapBar).toInt());
    connect (multiView, &MultiView::changed, this, [this] { if (songView) songView->update(); });   // S2a : pistes, blocs
    connectMulti();
    connectExport();                                 // V6j
    return panel;
}

void MainWindow::connectMulti()
{
    // V6h : a l'arret, un curseur pose dans la Song vaut aussi pour le Multi (Play partira de la)
    multiView->playheadSeconds = [this]
    {
        if (! transport->playing() && transport->multiFollowsSong() && sequencer.songMode())
            if (const int seek = sequencer.peekSeekRow(); seek >= 0 && ! sequencer.song().empty())
                return seek * transport->rowSeconds();
        return transport->multiSeconds();
    };
    multiView->bpm = transport->bpm();
    multiView->bpmNow = [this] { return transport->bpm(); };
    // V6h : bande des scenes (la song choisie) et bloc qui joue
    multiView->sceneBand = [this]
    {
        MultiView::SceneBand band;
        const std::vector<seq::SongEntry> song = sequencer.song();
        for (const seq::SongEntry& e : song)
        {
            const seq::Scene sc = sequencer.scene (e.scene);
            MultiView::SceneBlock b;
            b.rows = std::max (1, sequencer.entryRows (e));
            b.used = sc.used;
            b.color = seq::sceneColor (e.scene, sc.color);
            const QString name = QString ("S%1 %2").arg (e.scene + 1).arg (QString::fromStdString (sc.name)).trimmed();
            b.name = e.bars > 0 ? name : e.repeats > 1 ? name + QString::fromUtf8 (" ×%1").arg (e.repeats) : name;
            band.blocks.push_back (b);
        }
        band.active = sequencer.songMode();
        band.loop = sequencer.songLoop();
        sequencer.songLoopRange (band.loopFrom, band.loopTo);
        band.end = songEndSeconds();                 // MA2
        band.sound = lastSound();
        band.alone = transport->audioAlone();
        audioLoop (band.audioFrom, band.audioTo);
        return band;
    };
    multiView->songBars = [this] { return sequencer.songBars(); };   // Song 3
    multiView->songEntryNow = [this]
    {
        if (! transport->playing() || ! sequencer.songMode())
            return -1;
        int entry = -1, row = 0;
        sequencer.songPosition (entry, row);
        return entry;
    };
    multiView->trackFxState = [this] (int track)     // lot 3 (08/12) : FX orange / rouge
    {
        if (track < 0 || track >= session::State::kMultiFxTracks)
            return 0;
        const size_t c = (size_t) session::State::multiFxChain (track);
        if (state.fxChainOff[c])
            return 2;
        int loaded = 0, off = 0;
        for (size_t k = 0; k < state.fxPath[c].size(); ++k)
            if (! state.fxPath[c][k].isEmpty())
            {
                ++loaded;
                off += state.fxBypass[c][k] ? 1 : 0;
            }
        return loaded > 0 && off == loaded ? 2 : off > 0 ? 1 : 0;   // tous coupes : rouge ; un : orange
    };
    multiView->trackFxName = [this] (int track, int slot)
    {
        if (track < 0 || track >= session::State::kMultiFxTracks)
            return QString();
        const QString& path = state.fxPath[(size_t) session::State::multiFxChain (track)][(size_t) slot];
        return path.isEmpty() ? QString() : plugins::nameOf (path);
    };

    // V6k : un fichier par piste. Piste libre = aucun bloc a partir de l'endroit du depot (les blocs
    // d'avant sont permis) : rien ne peut se chevaucher, quelle que soit la duree du fichier.
    connect (multiView, &MultiView::dropStarting, this, [this] { rememberMulti (tr ("drop files")); });   // V6m
    connect (multiView, &MultiView::filesDropped, this, [this] (int track, const QStringList& files, double start)
    {
        constexpr int kMaxTracks = session::State::kMultiFxTracks;   // le moteur lit 16 pistes
        const auto freeFrom = [this, start] (int t)
        {
            for (const session::Clip& c : state.multi[t].clips)
                if (c.start + c.shown() > start + 1e-6)
                    return false;
            return true;
        };
        rememberMulti (files.size() > 1 ? tr ("drop %1 files").arg (files.size()) : tr ("drop %1").arg (QFileInfo (files[0]).fileName()));   // V6m
        QSet<int> taken;
        int next = track >= 0 ? track : (int) state.multi.size();
        int placed = 0, created = 0, refused = 0;
        for (const QString& f : files)
        {
            int t = -1;
            for (int k = std::max (0, next); k < state.multi.size() && t < 0; ++k)
                if (! taken.contains (k) && freeFrom (k))
                    t = k;
            if (t < 0)
            {
                if (state.multi.size() >= kMaxTracks)
                {
                    ++refused;
                    continue;
                }
                addMultiTrack (false);                   // V6m : une seule annulation pour tout le depot
                t = state.multi.size() - 1;
                state.multi[t].name = QFileInfo (f).completeBaseName();
                ++created;
            }
            taken.insert (t);
            next = t + 1;
            addClip (t, f, start);
            ++placed;
        }
        if (refused > 0)
            QMessageBox::information (this, tr ("Multi Audio"), tr ("%n file(s) not placed: Multi Audio plays 16 tracks at most.", "", refused));
        statusBar()->showMessage (tr ("%n file(s) placed", "", placed)
                                  + (created > 0 ? tr (", %n new track(s)", "", created) : QString()), 4000);
        multiChanged();
    });
    connect (multiView, &MultiView::clipDropped, this, [this] (int track, const QString& file, double start)
    {
        addClip (track, file, start);
    });
    connect (multiView, &MultiView::clipRemoved, this, [this] (int track, int index)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        const session::Clip c = state.multi[track].clips[index];
        rememberMulti (tr ("remove %1").arg (QFileInfo (c.file).fileName()));   // S2a : Cmd+Z le remet
        if (c.slot >= 0 && engine->running())
            sendClip (c.slot, {});                       // le moteur libere le fichier
        state.multi[track].clips.remove (index);
        songView->clearAudioPick();                  // S2a : les numeros ont change
        statusBar()->showMessage (tr ("%1 removed").arg (QFileInfo (c.file).fileName()), 2500);
        syncMultiTimeline();
        multiChanged();
    });
    connect (multiView, &MultiView::clipMoved, this, [this] (int track, int index, int newTrack, double start)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        // S2a : Cmd+Z remet le bloc (avant : un deplacement ne s'annulait pas)
        const QString file = QFileInfo (state.multi[track].clips[index].file).fileName();
        if (newTrack == track)
            rememberClip (track, index, tr ("move %1").arg (file));
        else
            rememberMulti (tr ("move %1").arg (file));
        session::Clip c = state.multi[track].clips[index];
        c.start = std::max (0.0, start);
        if (newTrack == track)
            state.multi[track].clips[index] = c;
        else if (newTrack >= 0 && newTrack < state.multi.size())
        {
            state.multi[track].clips.remove (index);
            songView->clearAudioPick();                  // S2a : les numeros ont change
            state.multi[newTrack].clips.append (c);
        }
        syncMultiTimeline();
        multiChanged();
    });
    // V6e : un bord tire = bloc rogne (Cmd+Z le remet)
    connect (multiView, &MultiView::clipTrimmed, this,
             [this] (int track, int index, double start, double fileIn, double keep)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        session::Clip& c = state.multi[track].clips[index];
        rememberClip (track, index, tr ("Trim block"));
        c.start = std::max (0.0, start);
        c.fileIn = std::max (0.0, fileIn);
        c.keep = std::max (0.0, keep);
        c.clampFades();                                  // V6f : un bloc raccourci raccourcit ses fondus
        syncMultiTimeline();
        multiChanged();
        statusBar()->showMessage (tr ("%1: plays %2 s from %3 s of the file")
                                      .arg (QFileInfo (c.file).fileName()).arg (c.shown(), 0, 'f', 2)
                                      .arg (c.fileIn, 0, 'f', 2), 3000);
    });
    // V6f : poignee de fondu tiree (Cmd+Z le remet)
    connect (multiView, &MultiView::clipFadesChanged, this, [this] (int track, int index, double fadeIn, double fadeOut)
    {
        if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
            return;
        session::Clip& c = state.multi[track].clips[index];
        rememberClip (track, index, tr ("Fade"));
        c.fadeIn = fadeIn;
        c.fadeOut = fadeOut;
        c.clampFades();
        syncMultiTimeline();
        multiChanged();
        statusBar()->showMessage (tr ("%1: fade in %2 s, fade out %3 s").arg (QFileInfo (c.file).fileName())
                                      .arg (c.fadeIn, 0, 'f', 2).arg (c.fadeOut, 0, 'f', 2), 3000);
    });
    // Clic droit sur l'en-tete : renommer, ajouter, retirer (la croix a disparu, trop facile a cliquer)
    connect (multiView, &MultiView::trackMenuRequested, this, [this] (int track, const QPoint& where)
    {
        if (track < 0 || track >= state.multi.size())
            return;
        if (! state.multi[track].picked)             // MA1 : le contour orange dit toujours sur quoi le menu agit
            pickTrack (track, false, false);
        QMenu menu (this);
        menu.addAction (tr ("Open Audio File..."), this, [this, track] { openAudioFiles (track, -1); });
        menu.addSeparator();
        addTrackChoices (menu, track);
        menu.addSeparator();
        if (pickedWith (track).size() > 1)           // la suite : cette piste seulement
            menu.addAction (tr ("Only %1:").arg (state.multi[track].name))->setEnabled (false);
        menu.addAction (tr ("Rename..."), this, [this, track]
        {
            bool ok = false;
            const QString name = QInputDialog::getText (this, tr ("Track name"), tr ("Name:"),
                                                        QLineEdit::Normal, state.multi[track].name, &ok);
            if (ok && ! name.trimmed().isEmpty())
                state.multi[track].name = name.trimmed();
            multiChanged();
        });
        menu.addAction (tr ("Volume..."), this, [this, track]   // V6g : aussi quand le fader est cache
        {
            bool ok = false;
            const int v = QInputDialog::getInt (this, tr ("Track volume"), tr ("%1 volume (0-127, 100 = normal):").arg (state.multi[track].name),
                                                state.multi[track].volume, 0, 127, 1, &ok);
            if (! ok)
                return;
            mixBegin (track);                        // F2
            state.multi[track].volume = v;
            emit multiView->trackVolumeChanged (track, true);
            multiChanged();
        });
        if (track < session::State::kMultiFxTracks)  // BUS2 : aussi quand le bouton est cache
            menu.addAction (tr ("Sends to the Effect Buses..."), this, [this, track, where] { openTrackSends (track, where); });
        addOutputs (menu.addMenu (tr ("Output")), 2, track);   // E3
        menu.addSeparator();                         // V6l : aussi en glissant l'en-tete
        auto* up = menu.addAction (tr ("Move Up"), this, [this, track] { moveMultiTrack (track, track - 1); });
        up->setEnabled (track > 0);
        auto* down = menu.addAction (tr ("Move Down"), this, [this, track] { moveMultiTrack (track, track + 1); });
        down->setEnabled (track + 1 < state.multi.size());
        menu.addSeparator();
        // F1 : la meme hauteur pour toutes (dans les deux vues) ; une seule : tirer le bas de son en-tete
        auto* height = menu.addMenu (tr ("Height of All Tracks"));
        height->addAction (tr ("Shortest"), this, [this] { fitTrackHeights (audio::TrackHeader::kMinHeight); });   // AH1
        for (const auto& [name, px] : { std::pair { tr ("Small"), 40 }, { tr ("Normal"), 56 }, { tr ("Large"), 100 } })
            height->addAction (name, this, [this, px = px] { multiView->setAllTrackHeights (px); multiChanged(); });
        height->addAction (tr ("Tallest"), this, [this] { fitTrackHeights (audio::TrackHeader::kMaxHeight); });
        addStretchAll (menu);                        // ED3b
        menu.addAction (tr ("Add Track"), this, [this] { addMultiTrack(); });
        menu.addSeparator();
        menu.addAction (tr ("Remove Track"), this, [this, track] { removeMultiTrack (track); });
        menu.exec (where);
    });
    connect (multiView, &MultiView::rulerMenuRequested, this, [this] (const QPoint& where)   // MA2
    {
        QMenu menu (this);
        addRulerItems (menu);
        menu.exec (where);
    });
    connect (multiView, &MultiView::songEndMoved, this, [this] (double seconds, bool audio)
    {
        moveSongEnd ({ audio ? seq::SongEnd::Audio : seq::SongEnd::Fixed, seconds / transport->rowSeconds() });
    });
    // Clic droit sur un bloc (ou sur une piste vide) : copier, couper, coller, enlever
    connect (multiView, &MultiView::clipMenuRequested, this, [this] (int track, int index, const QPoint& where, double seconds)
    {
        if (track >= state.multi.size())
            return;
        QMenu menu (this);
        if (track < 0)                               // MA1 : sous les pistes : une piste neuve
        {
            menu.addAction (tr ("Open Audio File..."), this, [this] { openAudioFiles (-1, 0); });
            menu.addAction (tr ("Add Track"), this, [this] { addMultiTrack(); });
            menu.exec (where);
            return;
        }
        const bool onClip = index >= 0 && index < state.multi[track].clips.size();
        if (! onClip)                                // MA1
        {
            menu.addAction (tr ("Open Audio File..."), this, [this, track, seconds] { openAudioFiles (track, seconds); });
            menu.addSeparator();
        }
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
            {   // ED3 : aussi dans Songs (le meme menu)
                const session::Clip& c = state.multi[track].clips[index];
                auto* sound = menu.addAction (tr ("Edit Sound..."), this, [this, track, index] { editClip (track, index); });
                sound->setEnabled (engine->running() && c.error.isEmpty() && ! c.peaks.isEmpty());
            }
            {   // T2 : le tempo auquel ce son a ete joue : au retour dans la mesure, on lit le bon passage
                const double own = state.multi[track].clips[index].bpm > 0 ? state.multi[track].clips[index].bpm : transport->bpm();
                const auto shown = [] (double v) { return QString::number (v, 'f', 2).remove (QRegularExpression ("\\.?0+$")); };
                auto* tempo = menu.addMenu (tr ("Audio Tempo: %1 BPM").arg (shown (own)));
                tempo->setToolTipsVisible (true);
                auto* same = tempo->addAction (tr ("Same as the Project (%1)").arg (shown (transport->bpm())), this,
                                               [this, track, index] { setClipTempo (track, index, transport->bpm()); });
                same->setEnabled (own != transport->bpm());
                auto* other = tempo->addAction (tr ("Other Tempo..."), this, [this, track, index, own]
                {
                    bool ok = false;
                    const double v = QInputDialog::getDouble (this, tr ("Audio Tempo"),
                        tr ("Tempo at which this audio was played (BPM).\nThis does not stretch the audio, it only finds the right place in it.\nTo stretch it: Edit Sound."), own, 20, 400, 2, &ok);
                    if (ok)
                        setClipTempo (track, index, v);
                });
                other->setToolTip (tr ("The tempo at which this audio was played"));
            }
            menu.addSeparator();
            addBlockLoop (menu, track, index);       // MA2
            menu.addSeparator();
            menu.addAction (tr ("Remove"), this, [this, track, index] { emit multiView->clipRemoved (track, index); });
        }
        if (pickedWith (track).size() > 1)           // MA1
        {
            menu.addSeparator();
            addTrackChoices (menu, track);
        }
        menu.addSeparator();
        addStretchAll (menu);                        // ED3b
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
                // V6l : case vide : la liste des plugins, ou le menu (Add Effect / Paste) si un effet est copie
                if (state.fxPath[(size_t) chain][(size_t) k].isEmpty() && fxClipFile.isEmpty())
                    chooseFx (chain, k);
                else
                    fxMenu (chain, k, where);
            });
        }
        menu.exec (where);
    });
    connect (multiView, &MultiView::trackMoved, this, [this] (int from, int to) { moveMultiTrack (from, to); });   // V6l
    connect (multiView, &MultiView::trackMuteSoloChanged, this, [this] { refreshMuteSolo(); });   // V6i : temoin, solo commun
    // V6g : fader de volume d'une piste, et vumetres envoyes par le moteur
    connect (multiView, &MultiView::trackVolumeChanged, this, [this] (int track, bool done)
    {
        if (done)                                    // F2 : Cmd+Z
            mixEnd (tr ("Volume"));
        if (track < 0 || track >= state.multi.size())
            return;
        syncMultiTimeline();                         // le moteur recoit le volume (/clip/track)
        statusBar()->showMessage (tr ("%1 : volume %2").arg (state.multi[track].name, MultiView::volumeText (state.multi[track].volume)), 2500);
        if (maschine)
            maschine->updateScreens();
    });
    connect (multiView, &MultiView::trackPanChanged, this, [this] (int track, bool done)   // lot 3 (08/12)
    {
        if (done)
            mixEnd (tr ("Pan"));
        if (track < 0 || track >= state.multi.size())
            return;
        syncMultiTimeline();                         // le moteur recoit le pan (/clip/track)
        statusBar()->showMessage (tr ("%1 : pan %2").arg (state.multi[track].name, MultiView::panText (state.multi[track].pan)), 2500);
    });
    connect (engine, &EngineLink::multiMeters, multiView, &MultiView::setMeters);
    // V6b : clic sur la regle — la tete de lecture se pose la (et la lecture suit, si elle tourne)
    connect (multiView, &MultiView::playheadMoved, this, [this] (double seconds)
    {
        // V6h : mode Song, dans le morceau : une seule tete de lecture. Le curseur de la Song se pose
        // sur la meme ligne ; en lecture, le saut se fait a la fin de la mesure (comme dans Songs)
        // et la timeline suit a ce moment-la (sauf Free run).
        int songRows = 0;
        for (const seq::SongEntry& e : sequencer.song())
            songRows += std::max (1, sequencer.entryRows (e));
        songRows += sequencer.songTail();            // MA2
        const double rowSec = transport->rowSeconds();
        const int row = (int) std::floor (seconds / rowSec + 1e-6);
        if (sequencer.songMode() && row < songRows)
        {
            const bool playing = transport->playing();
            sequencer.songSeekRow (row, playing);
            if (! playing)
                transport->setMultiSeconds (row * rowSec);
            else if (! transport->multiFollowsSong())
                transport->setMultiSeconds (seconds);
            const auto pos = sequencer.songBars().at (row);   // Song 3
            const int bar = pos.bar + 1, beat = pos.beat + 1;
            statusBar()->showMessage (tr ("Song and audio timeline at bar %1.%2%3").arg (bar).arg (beat)
                                          .arg (playing ? tr (" (next bar)") : QString()), 2500);
            if (songView)
                songView->update();
            refreshCounter (counterRow);
            multiChanged();
            return;
        }
        transport->setMultiSeconds (seconds);
        statusBar()->showMessage (tr ("Audio timeline at %1:%2").arg ((int) seconds / 60)
                                      .arg ((int) seconds % 60, 2, 10, QChar ('0')), 2000);
        multiChanged();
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
                    if (c.peaks != peaks)            // S2b : autre contenu : l'onde detaillee est a redemander
                        c.wave.clear();
                    c.peaks = peaks;
                    c.error = error;
                    if (! error.isEmpty())
                        statusBar()->showMessage (tr ("%1: %2").arg (QFileInfo (file).fileName(), error), 6000);
                }
        waves->forget (slot, file);                  // S2b
        fillWaves();
        multiChanged();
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
    songView->clearAudioPick();                      // S2a
    rememberMulti (tr ("remove %1").arg (t.name));   // V6n : Cmd+Z remet la piste, ses blocs et ses effets
    // V6n : les effets sont ranges par place de piste : ceux des pistes du dessous remontent d'une
    // place avec elles, et la derniere place se vide. Avant, la piste suivante heritait des effets
    // de la piste retiree.
    constexpr int kFx = session::State::kMultiFxTracks;
    std::vector<int> chains;
    for (int k = track; k < kFx; ++k)
        chains.push_back (session::State::multiFxChain (k));
    refreshFxFiles (chains);                         // les reglages du moment, avant de les deplacer
    for (int k = track; k < kFx; ++k)
    {
        const int c = session::State::multiFxChain (k);
        if (k + 1 < kFx && k + 1 < state.multi.size())
        {
            const int below = session::State::multiFxChain (k + 1);
            state.fxPath[(size_t) c] = state.fxPath[(size_t) below];
            state.fxParams[(size_t) c] = state.fxParams[(size_t) below];   // B1 : les liens PARAMS suivent
            state.fxBypass[(size_t) c] = state.fxBypass[(size_t) below];
            state.fxChainOff[(size_t) c] = state.fxChainOff[(size_t) below];
        }
        else
        {
            for (auto& p : state.fxPath[(size_t) c]) p.clear();
            for (auto& p : state.fxParams[(size_t) c]) p.clear();
            state.fxBypass[(size_t) c].fill (false);
            state.fxChainOff[(size_t) c] = false;
        }
    }
    if (engine->running())
        for (const session::Clip& c : state.multi[track].clips)
            if (c.slot >= 0)
                sendClip (c.slot, {});
    state.multi.remove (track);
    if (multiKnobTrack == track)
        multiKnobTrack = -1;
    else if (multiKnobTrack > track)
        --multiKnobTrack;
    syncFx();
    refreshMuteSolo();                               // aussi syncMultiTimeline (et le temoin SOLO)
    updateMixers();
    multiChanged();
}

// V6l : une piste change de place. Ses blocs, son nom, son volume, M S R, sa hauteur et ses effets
// la suivent. Les effets des pistes sont ranges par position (chaine multiFxChain (t)) : on
// ecrit d'abord leurs reglages dans leurs fichiers, puis on deplace les cases, et le moteur les
// recharge a leur nouvelle place.
bool MainWindow::moveMultiTrack (int from, int to, bool remember)
{
    const int n = state.multi.size();
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return false;
    songView->clearAudioPick();                      // S2a
    constexpr int kFx = session::State::kMultiFxTracks;
    const auto hasFx = [this] (int t)
    {
        if (t >= kFx) return false;
        for (const QString& p : state.fxPath[(size_t) session::State::multiFxChain (t)])
            if (! p.isEmpty()) return true;
        return false;
    };
    const int lo = std::min (from, to), hi = std::max (from, to);
    for (int t = lo; t <= hi; ++t)                   // une piste avec effets ne peut pas passer apres la 16e
    {
        const int after = t == from ? to : (from < to ? t - 1 : t + 1);
        if (after >= kFx && hasFx (t))
        {
            QMessageBox::information (this, tr ("Move Track"),
                                      tr ("%1 has effects: only the first %2 tracks can have effects.").arg (state.multi[t].name).arg (kFx));
            return false;
        }
    }
    std::vector<int> chains;
    for (int t = lo; t <= std::min (hi, kFx - 1); ++t)
        chains.push_back (session::State::multiFxChain (t));
    refreshFxFiles (chains);                         // les reglages du moment, dans les fichiers
    struct Fx { std::array<QString, session::State::kFxSlots> path, params; std::array<bool, session::State::kFxSlots> bypass; bool off; };   // B1 : params
    std::vector<Fx> fx;
    for (int t = 0; t < n; ++t)
    {
        Fx f {};
        if (t < kFx)
        {
            const int c = session::State::multiFxChain (t);
            f = { state.fxPath[(size_t) c], state.fxParams[(size_t) c], state.fxBypass[(size_t) c], state.fxChainOff[(size_t) c] };
        }
        fx.push_back (f);
    }
    const Fx held = fx[(size_t) from];
    fx.erase (fx.begin() + from);
    fx.insert (fx.begin() + to, held);
    for (int t = 0; t < std::min (n, kFx); ++t)
    {
        const int c = session::State::multiFxChain (t);
        state.fxPath[(size_t) c] = fx[(size_t) t].path;
        state.fxParams[(size_t) c] = fx[(size_t) t].params;
        state.fxBypass[(size_t) c] = fx[(size_t) t].bypass;
        state.fxChainOff[(size_t) c] = fx[(size_t) t].off;
    }
    const QString name = state.multi[from].name;
    state.multi.move (from, to);
    if (multiKnobTrack == from)                      // la piste tournee sur la Maschine la suit
        multiKnobTrack = to;
    if (remember)
    {
        UndoStep step;
        step.trackFrom = from;
        step.trackTo = to;
        step.label = tr ("move %1").arg (name);
        std::lock_guard<std::mutex> lk (undoLock);
        undoStack.push_back (step);
        if (undoStack.size() > 100)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    syncFx();
    syncMultiTimeline();
    updateMixers();
    multiChanged();
    statusBar()->showMessage (tr ("%1 moved to position %2").arg (name).arg (to + 1), 2500);
    if (maschine)
        maschine->updateScreens();
    return true;
}

void MainWindow::copyClip (int track, int index, bool cut)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
        return;
    multiClipboard = state.multi[track].clips[index];
    songClipAudio = true;                            // S2a : Cmd+V dans Songs colle ce son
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
    rememberMulti (tr ("paste %1").arg (QFileInfo (multiClipboard.file).fileName()));   // S2a
    placeCopy (track, multiClipboard, transport->multiSeconds());
}

void MainWindow::placeCopy (int track, const session::Clip& like, double start)
{
    const int before = state.multi[track].clips.size();
    addClip (track, like.file, start);
    if (state.multi[track].clips.size() > before)    // V6e : le collage garde le rognage
    {
        state.multi[track].clips.back().fileIn = like.fileIn;
        state.multi[track].clips.back().keep = like.keep;
        state.multi[track].clips.back().fadeIn = like.fadeIn;     // V6f
        state.multi[track].clips.back().fadeOut = like.fadeOut;
        state.multi[track].clips.back().bpm = like.bpm;           // T2
        state.multi[track].clips.back().edit = like.edit;         // ED3
        syncMultiTimeline();
        multiChanged();
    }
}

// V6m : photo du Multi pour Cmd+Z (pistes, blocs, effets des pistes)
void MainWindow::rememberMulti (const QString& label)
{
    UndoStep like;
    like.hasMulti = true;
    like.label = label;
    UndoStep step = capture (like);
    std::lock_guard<std::mutex> lk (undoLock);
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void MainWindow::restoreMulti (const UndoStep& step)
{
    std::vector<int> chains;
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
        chains.push_back (session::State::multiFxChain (t));
    refreshFxFiles (chains);                         // les reglages du moment, avant de les deplacer
    state.multi = step.multi;
    songView->clearAudioPick();                      // S2a
    if (step.multiBpm != state.multiBpm)             // T2 : le tempo a change depuis : a leur mesure
        for (session::MultiTrack& t : state.multi)
            for (session::Clip& c : t.clips)
                c.toTempo (step.multiBpm, state.multiBpm);
    for (int t = 0; t < session::State::kMultiFxTracks && t < (int) step.multiFxPath.size(); ++t)
    {
        const int c = session::State::multiFxChain (t);
        state.fxPath[(size_t) c] = step.multiFxPath[(size_t) t];
        if (t < (int) step.multiFxParams.size())
            state.fxParams[(size_t) c] = step.multiFxParams[(size_t) t];   // B1
        state.fxBypass[(size_t) c] = step.multiFxBypass[(size_t) t];
        state.fxChainOff[(size_t) c] = step.multiFxOff[(size_t) t];
    }
    if (multiKnobTrack >= state.multi.size())
        multiKnobTrack = -1;
    syncClips (true);                                // le moteur charge / libere les fichiers des blocs
    syncFx();
    refreshMuteSolo();                               // aussi syncMultiTimeline
    updateMixers();
    multiChanged();
    if (maschine)
        maschine->updateScreens();
}

void MainWindow::addMultiTrack (bool remember)
{
    if (remember)
        rememberMulti (tr ("add track"));
    session::MultiTrack t;
    t.name = tr ("Audio %1").arg (state.multi.size() + 1);
    if (! state.multi.isEmpty())                     // V6d1 : meme hauteur que les autres (Zoom V)
        t.height = state.multi.back().height;
    state.multi.append (t);
    syncMultiTimeline();
    multiChanged();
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
    c.bpm = transport->bpm();                        // T2 : corrige au clic droit si le fichier a un autre tempo
    if (engine->running())
        c.length = 1.0;                                  // place provisoire, la vraie duree arrive
    else
    {
        c.length = 4 * 240.0 / std::max (20.0, transport->bpm());   // 4 mesures, en attendant
        c.error = tr ("engine stopped");
    }
    state.multi[track].clips.append (c);
    if (engine->running())
        sendClip (slot, file);
    syncMultiTimeline();
    multiChanged();
}

void MainWindow::sendClip (int slot, const QString& file)
{
    if (slot < 0 || slot >= kClipSlots)
        return;
    engine->loadClip (slot, file);
    sentClips[(size_t) slot] = file;
}

void MainWindow::syncClips (bool all)
{
    // Les blocs du projet sont donnes au moteur : c'est lui qui tient les fichiers. Correction du
    // 03/12 : cette fonction suit l'etat du moteur, qui arrive deux fois par seconde ; elle
    // rechargeait alors TOUS les fichiers deux fois par seconde. Maintenant : seulement ceux que
    // le moteur n'a pas encore (au demarrage, apres une relance), ou tous a l'ouverture d'un projet.
    if (! engine->running())
        return;
    std::array<bool, kClipSlots> used {};
    for (session::MultiTrack& t : state.multi)
        for (session::Clip& c : t.clips)
        {
            if (c.file.isEmpty())
                continue;
            if (c.slot < 0)
                c.slot = freeClipSlot();
            if (c.slot < 0)
                continue;
            used[(size_t) c.slot] = true;
            if (all || sentClips[(size_t) c.slot] != c.file)
                sendClip (c.slot, c.file);
        }
    for (int i = 0; i < kClipSlots; ++i)             // emplacements qui ne servent plus : liberes
        if (! used[(size_t) i] && ! sentClips[(size_t) i].isEmpty())
            sendClip (i, {});
    fillWaves();                                     // S2b
    syncMultiTimeline();
}

// lot 3 (08/12) : un seul interrupteur Loop pour la Song et le Multi
void MainWindow::setLoopOn (bool on)
{
    sequencer.setSongLoop (on);
    if (loopButton)
        loopButton->setChecked (on);
    if (multiLoopButton)
        multiLoopButton->setChecked (on);
    if (loopTransportButton)
        loopTransportButton->setChecked (on);        // Song 2
    transport->updateMultiLoop();
    if (multiView)
        multiChanged();
    toast (on ? "LOOP ON" : "LOOP OFF");
}

void MainWindow::retimeMulti()
{
    // T2 (25/12, choix 2b) : les debuts sont en secondes : au nouveau tempo, la meme mesure tombe a un autre moment. En lecture,
    // le moteur garde ces nouvelles places pour la mesure suivante (Transport::setBpm l'a prevenu)
    const double now = transport->bpm();
    if (state.multiBpm == now)
        return;
    for (session::MultiTrack& t : state.multi)
        for (session::Clip& c : t.clips)
            c.toTempo (state.multiBpm, now);
    state.multiBpm = now;
    syncMultiTimeline();
    if (multiView)
        multiChanged();
}

void MainWindow::setClipTempo (int track, int index, double bpm)
{
    if (track < 0 || track >= state.multi.size() || index < 0 || index >= state.multi[track].clips.size())
        return;
    rememberClip (track, index, tr ("Audio Tempo"));
    session::Clip& c = state.multi[track].clips[index];
    c.bpm = std::clamp (bpm, 20.0, 400.0);
    transport->realignMulti();
    syncMultiTimeline();
    multiChanged();
    statusBar()->showMessage (tr ("%1: played at %2 BPM").arg (QFileInfo (c.file).fileName()).arg (c.bpm, 0, 'g', 5), 3000);
}

void MainWindow::syncMultiTimeline()
{
    syncSongEnd();                                   // MA2
    // V6b : le moteur garde en permanence la liste des blocs et leur position, pour que le Play
    // parte juste. On n'efface que les places qui servaient avant : pendant la lecture, un bloc
    // deja en train de sonner n'est jamais coupe une fraction de seconde pour etre repose.
    // Etape O2 : on garde ce qui a ete envoye (sentClipTracks, sentClipSpots) et on n'envoie que ce
    // qui change. Avant, chaque Mute / Solo d'un pad ou d'un groupe renvoyait tout le Multi.
    // Moteur relance : les deux tableaux sont vides (signal stopped), donc tout repart.
    if (! engine->running())
        return;
    multiMasterSent = state.masterVolume.load();
    audioMainSent = state.audioVolume.load();        // AV1
    syncOutputs();                                   // E3 : piste ajoutee, retiree ou deplacee
    for (int t = 0; t < session::State::kMultiFxTracks; ++t)
    {
        int index = 0;
        auto& spots = sentClipSpots[(size_t) t];
        if (t < state.multi.size())
        {
            const session::MultiTrack& track = state.multi[t];
            const double volume = track.volume * (state.masterVolume.load() / 100.0) * (state.audioVolume.load() / 100.0);   // RC5d1 : x master ; AV1 : x AUDIO, sans arrondi
            const SentClipTrack now { true, track.mute || state.multiSilenced(), track.solo, volume, track.pan };
            if (! (now == sentClipTracks[(size_t) t]))
            {
                engine->setClipTrack (t, now.mute, now.solo, now.volume, now.pan);   // V6i ; lot 3 : pan
                sentClipTracks[(size_t) t] = now;
            }
            for (const session::Clip& c : track.clips)
                if (c.slot >= 0 && index < kClipSpots)
                {
                    const SentClipSpot spot { c.slot, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut, c.rate (transport->bpm()) };
                    if (! (spot == spots[(size_t) index]))
                    {
                        engine->setClipSpot (t, index, c.slot, c.start, c.fileIn, c.keep, c.fadeIn, c.fadeOut, spot.rate);
                        spots[(size_t) index] = spot;
                    }
                    ++index;
                }
        }
        else
            sentClipTracks[(size_t) t] = {};                 // piste retiree : a renvoyer si elle revient
        for (int k = index; k < sentSpots[(size_t) t]; ++k)
        {
            engine->setClipSpot (t, k, -1, 0);               // places liberees
            spots[(size_t) k] = {};
        }
        sentSpots[(size_t) t] = index;
    }
}

// V6i1 : A/M (solo = false) ou A/S (solo = true) de toutes les pistes du Multi
void MainWindow::clearMultiMuteSolo (bool solo)
{
    for (session::MultiTrack& t : state.multi)
        (solo ? t.solo : t.mute) = false;
    (solo ? state.audioSolo : state.audioMute) = false;   // AV1
    refreshMuteSolo();                               // moteur, vue, temoin SOLO, boutons
    statusBar()->showMessage (solo ? tr ("Multi Audio: every solo cleared") : tr ("Multi Audio: every track unmuted"), 2500);
}
