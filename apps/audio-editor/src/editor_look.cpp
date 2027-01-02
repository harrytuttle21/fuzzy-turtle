// Fuzzy Quick Audio Editor — l'habillage de la fenetre (maquette du 29/12/2026) : menus, boutons, pages. Licence : GPLv3.
#include "editor_window.h"
#include "audio_dialog.h"
#include "tool_icons.h"
#include "export_dialog.h"
#include "version.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QDate>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenuBar>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QScrollBar>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <fuzzy/look.h>

#include <map>

namespace T = fuzzy::theme;
using edit::Frames;

static QLabel* label (const QString& t, const QColor&& c, int px = 14, bool bold = false) = delete;       // une couleur de theme.h : elle suit le theme
static QLabel* label (const QString& t, const QColor& c, int px = 14, bool bold = false)
{
    auto* l = new QLabel (t);
    T::dress (l, [&c, px, bold] { return QString ("color: %1; font-size: %2px; font-weight: %3;").arg (T::css (c)).arg (px).arg (bold ? 600 : 400); });
    return l;
}
static QHBoxLayout* rowIn (QWidget* w, int spacing = 6)
{
    auto* r = new QHBoxLayout (w);
    r->setContentsMargins (24, 0, 24, 0);
    r->setSpacing (spacing);
    return r;
}
static QWidget* band (int height, const char* name)
{
    auto* w = new QWidget;
    w->setObjectName (name);
    w->setAttribute (Qt::WA_StyledBackground);
    w->setFixedHeight (height);
    return w;
}
enum Sign { playSign, stopSign, startSign, recordSign };
static QIcon sign (Sign s, const QColor& c)
{
    QPixmap p (48, 48);
    p.fill (Qt::transparent);
    QPainter g (&p);
    g.setRenderHint (QPainter::Antialiasing);
    g.setPen (Qt::NoPen);
    g.setBrush (c);
    if (s == playSign) g.drawPolygon (QPolygonF ({ { 11, 5 }, { 43, 24 }, { 11, 43 } }));
    else if (s == recordSign) g.drawEllipse (QRectF (8, 8, 32, 32));
    else if (s == stopSign) g.drawRoundedRect (QRectF (9, 9, 30, 30), 3, 3);
    else { g.drawRect (QRectF (7, 7, 6, 34)); g.drawPolygon (QPolygonF ({ { 41, 7 }, { 17, 24 }, { 41, 41 } })); }
    QIcon icon (p);
    QPixmap pale (p);
    QPainter over (&pale);
    over.setCompositionMode (QPainter::CompositionMode_SourceIn);
    over.fillRect (pale.rect(), T::pick ({ 110, 110, 124 }, { 160, 160, 174 }, { 130, 130, 146 }));
    over.end();
    icon.addPixmap (pale, QIcon::Disabled);
    return icon;
}

QPushButton* EditorWindow::button (QAction* a, const QString& text)
{
    auto* b = new QPushButton (text.isEmpty() ? a->text() : text);
    b->setFocusPolicy (Qt::NoFocus);                  // Espace reste la lecture
    b->setFixedHeight (36);
    const auto follow = [a, b]
    {
        b->setEnabled (a->isEnabled());
        if (a->isCheckable()) b->setChecked (a->isChecked());
        const QString key = a->shortcut().toString (QKeySequence::NativeText);
        b->setToolTip (a->toolTip() + (key.isEmpty() ? QString() : "  (" + key + ")"));
    };
    b->setCheckable (a->isCheckable());
    connect (a, &QAction::changed, b, follow);
    connect (b, &QPushButton::clicked, a, [a] { a->trigger(); });
    follow();
    return b;
}

void EditorWindow::buildActions()
{
    const auto make = [this] (const QString& text, const QKeySequence& key, const QString& tip, auto run)
    {
        auto* a = new QAction (text, this);
        a->setShortcut (key);
        a->setToolTip (tip);
        connect (a, &QAction::triggered, this, run);
        return a;
    };
    // Un geste sur la selection : ferme un reglage ouvert, puis change la liste des morceaux (d'une piste, ou de toutes)
    const auto cutOut = [this] (const QString& name_)
    {
        closePanel();
        if (! wave->hasSelection()) return;
        const Frames a = wave->selectionStart(), b = wave->selectionEnd();
        edit::Song s = song();
        for (size_t i : targets()) edit::remove (s, i, everywhere(), a, b);
        commit (name_, std::move (s), 0, 0, a);
    };
    const auto keep = [this]
    {
        if (! wave->hasSelection()) return;
        clipboard.clear();
        for (size_t i : targets()) for (edit::Copied& c : edit::copy (song(), i, everywhere(), wave->selectionStart(), wave->selectionEnd())) clipboard.push_back (std::move (c));
        clipboardRate = song().rate();
        refresh();
    };
    act.open = make (tr ("Open…"), QKeySequence::Open, tr ("Open sounds or a project"), [this]
    {
        openFiles (askSounds (tr ("Open sounds (several: one track each), or the project.json of a .fuzzy folder"), true));
    });
    act.exportIt = make (tr ("Export…"), QKeySequence ("Ctrl+E"), tr ("Write a new sound file"), [this] { exportSound(); });
    act.save = make (tr ("Save"), QKeySequence::Save, tr ("Save the project: the edits, not the sound itself"), [this] { saveProject(); });
    act.saveAs = make (tr ("Save As…"), QKeySequence ("Ctrl+Shift+S"), {}, [this] { saveProjectAs(); });
    act.marker = make (tr ("Marker"), QKeySequence (Qt::Key_M), tr ("Put a named flag here. It separates nothing."), [this] { addMarker(); });
    act.undo = make (tr ("Undo"), QKeySequence::Undo, tr ("Undo"), [this] { if (shown != none) return closePanel(); freshen(); if (now > 0) go (now - 1); });
    act.redo = make (tr ("Redo"), QKeySequence ("Ctrl+Shift+Z"), tr ("Redo"), [this] { closePanel(); freshen(); if (now + 1 < history.size()) go (now + 1); });
    act.cut = make (tr ("Cut"), QKeySequence::Cut, tr ("Remove the selection and keep it for Paste"), [=] { keep(); cutOut (tr ("Cut")); });
    act.copy = make (tr ("Copy"), QKeySequence::Copy, tr ("Keep the selection for Paste"), keep);
    act.paste = make (tr ("Paste"), QKeySequence::Paste, tr ("Insert at the cursor, or replace the selection"), [this] { paste(); });
    act.del = make (tr ("Delete"), QKeySequence(), tr ("Remove the selection"), [=, this] { if (aimed) eraseTracks(); else cutOut (tr ("Delete")); });
    act.del->setShortcuts ({ QKeySequence (Qt::Key_Backspace), QKeySequence (Qt::Key_Delete) });
    act.trim = make (tr ("Trim"), QKeySequence ("Ctrl+T"), tr ("Keep only the selection"), [this]
    {
        closePanel();
        if (! wave->hasSelection()) return;
        edit::Song s = song();
        const bool stays = s.mixing && ! everywhere();
        const Frames a = wave->selectionStart();
        for (size_t i : targets()) edit::trim (s, i, everywhere(), a, wave->selectionEnd());
        commit (tr ("Trim"), std::move (s), 0, 0, stays ? a : 0);
        if (! stays) wave->showAll();
    });
    act.split = make (tr ("Split"), QKeySequence (Qt::Key_S), tr ("Separate here, without removing anything. Double-click then selects a part."), [this]
    {
        closePanel();
        const Frames at = on ? player.position() : wave->cursorAt();
        edit::Song s = song();
        bool cut = false;
        for (size_t i : targets()) cut |= edit::split (s, i, everywhere(), at);
        if (! cut) return say (tr ("Nothing to split here: place the cursor inside the sound"));
        commit (tr ("Split"), std::move (s), wave->selectionStart(), wave->selectionEnd(), at);
    });
    act.duplicate = make (tr ("Duplicate"), QKeySequence ("Ctrl+D"), tr ("Repeat the selection just after itself"), [this]
    {
        closePanel();
        if (! wave->hasSelection()) return;
        const Frames a = wave->selectionStart(), b = wave->selectionEnd();
        edit::Song s = song();
        for (size_t i : targets()) edit::duplicate (s, i, everywhere(), a, b);
        commit (tr ("Duplicate"), std::move (s), b, b + (b - a), b);
    });
    act.silence = make (tr ("Silence"), QKeySequence(), tr ("Mute the selection, same length"), [this]
    {
        closePanel();
        if (! wave->hasSelection()) return;
        const Frames a = wave->selectionStart(), b = wave->selectionEnd();
        edit::Song s = song();
        for (size_t i : targets()) edit::silence (s, i, everywhere(), a, b);
        commit (tr ("Silence"), std::move (s), a, b, a);
    });
    act.reverse = make (tr ("Reverse"), QKeySequence ("Ctrl+R"), tr ("Play the selection backwards (or the whole sound)"), [this]
    {
        closePanel();
        edit::Song s = song();
        for (size_t i : targets()) if (const auto [a, b] = rangeOf (i); b > a) edit::reverse (s, i, everywhere(), a, b);
        commit (tr ("Reverse"), std::move (s), wave->selectionStart(), wave->selectionEnd(), wave->cursorAt());
    });
    act.fadeIn = make (tr ("Fade In"), QKeySequence(), tr ("Start softly"), [this] { openPanel (fadeIn); });
    act.fadeOut = make (tr ("Fade Out"), QKeySequence(), tr ("End softly"), [this] { openPanel (fadeOut); });
    act.normalize = make (tr ("Normalize"), QKeySequence(), tr ("Bring the loudest peak to a chosen level"), [this] { openPanel (normalize); });
    act.volume = make (tr ("Volume"), QKeySequence(), tr ("Louder, softer, left or right"), [this] { openPanel (volume); });
    for (auto* a : { act.fadeIn, act.fadeOut, act.volume, act.normalize }) a->setCheckable (true);
    // Mono, stereo : toujours tout le son
    act.mono = make (tr ("Mix to Mono"), QKeySequence(), {}, [this] { changeEach (tr ("Mix to Mono"), [] (edit::Sound& s) { edit::toMono (s, edit::kMono); }); });
    act.left = make (tr ("Keep Left Only"), QKeySequence(), {}, [this] { changeEach (tr ("Keep Left Only"), [] (edit::Sound& s) { edit::toMono (s, edit::kLeft); }); });
    act.right = make (tr ("Keep Right Only"), QKeySequence(), {}, [this] { changeEach (tr ("Keep Right Only"), [] (edit::Sound& s) { edit::toMono (s, edit::kRight); }); });
    act.swap = make (tr ("Swap Left and Right"), QKeySequence(), {}, [this] { changeEach (tr ("Swap Left and Right"), [] (edit::Sound& s) { edit::mixAll (s.pieces, edit::kSwap); }); });
    act.stereo = make (tr ("Mono to Stereo"), QKeySequence(), {}, [this] { changeEach (tr ("Mono to Stereo"), [] (edit::Sound& s) { edit::toStereo (s); }); });
    auto* sides = new QMenu (tr ("Channels"), this);
    sides->addSection (tr ("Whole sound"));
    sides->addActions ({ act.mono, act.left, act.right, act.swap, act.stereo });
    act.channels = sides->menuAction();
    act.channels->setToolTip (tr ("Mono, stereo, left and right: for the whole sound"));
    act.play = make (tr ("Play / Stop"), QKeySequence (Qt::Key_Space), tr ("Play or stop"), [this] { togglePlay(); });
    act.record = make (tr ("Record"), QKeySequence (Qt::Key_R), tr ("Record from the input, at the cursor"), [this] { toggleRecord(); });
    act.monitor = make (tr ("Monitor"), QKeySequence(), tr ("Hear yourself through the output. Beware of feedback with a microphone near the speakers."), [this] { player.setMonitor (act.monitor->isChecked()); });
    act.monitor->setCheckable (true);
    act.start = make (tr ("Go to Start"), QKeySequence (Qt::Key_Home), tr ("Go to the start"), [this]
    {
        const bool playing = on;
        stopPlaying();
        wave->select (0, 0);
        wave->setCursor (0, true);
        if (shown != none) selectionChanged();
        if (playing) playFrom (0);
        refresh();
    });
    act.loop = make (tr ("Loop"), QKeySequence (Qt::Key_L), tr ("Play the selection, or the whole sound, again and again"), [this]
    {
        if (on) { const Frames at = player.position(); player.stop(); on = false; playFrom (at); }
    });
    act.loop->setCheckable (true);
    act.all = make (tr ("Select All"), QKeySequence::SelectAll, {}, [this] { aim (false); wave->select (0, heard().length()); selectionChanged(); });
    act.none = make (tr ("Select Nothing"), QKeySequence (Qt::Key_Escape), {}, [this]
    {
        if (shown != none) return closePanel();
        aim (false);
        if (! wave->hasSelection() && ! picked.empty()) { picked.clear(); showSound(); }                      // puis les pistes choisies
        wave->select (0, 0);
        selectionChanged();
    });
    // AE5a : ce que fait la souris sur le son
    act.move = make (tr ("Move Mode"), QKeySequence (Qt::Key_V), tr ("Drag a sound to move it, or the view. Shift + drag: select a part"), [this] { setMouse (WaveView::move); });
    act.range = make (tr ("Select Mode"), QKeySequence (Qt::Key_A), tr ("Drag on a sound to select a part of it"), [this] { setMouse (WaveView::range); });
    auto* mouse = new QActionGroup (this);
    for (QAction* a : { act.move, act.range }) { a->setCheckable (true); mouse->addAction (a); }
    (QSettings().value ("mouseMode").toString() == "select" ? act.range : act.move)->setChecked (true);
    act.shortTracks = make (tr ("Short Tracks"), QKeySequence(), tr ("Every track as low as possible. Again: your heights come back"), [this] { wave->fitHeights (false); });
    act.tallTracks = make (tr ("Tall Tracks"), QKeySequence(), tr ("Every track as tall as possible. Again: your heights come back"), [this] { wave->fitHeights (true); });
    for (QAction* a : { act.shortTracks, act.tallTracks }) a->setCheckable (true);
    act.mixer = make (tr ("Mixer"), QKeySequence (Qt::Key_X), tr ("Every track side by side: effects, pan, volume, level"), [this] { showMixer (! mixerShown()); });
    act.mixer->setCheckable (true);
    act.zoomIn = make (tr ("Zoom In"), QKeySequence(), tr ("Zoom in"), [this] { wave->zoom (0.5); });
    act.zoomIn->setShortcuts ({ QKeySequence ("Ctrl++"), QKeySequence ("Ctrl+=") });
    act.zoomOut = make (tr ("Zoom Out"), QKeySequence ("Ctrl+-"), tr ("Zoom out"), [this] { wave->zoom (2); });
    act.zoomSelection = make (tr ("Zoom to Selection"), QKeySequence ("Ctrl+2"), tr ("Zoom to the selection"), [this] { wave->zoomToSelection(); });
    act.showAll = make (tr ("Show All"), QKeySequence ("Ctrl+0"), tr ("Show the whole sound"), [this] { wave->showAll(); });
    act.apply = make (tr ("Apply"), QKeySequence (Qt::Key_Return), tr ("Apply"), [this] { applyPanel(); });
    addAction (act.apply);
    act.fx = make (tr ("Effects"), QKeySequence (Qt::Key_F), tr ("Effects: reverb, EQ, compressor… heard at once, written only when you export"), [this] { showFx (fxOpen == noFx ? trackFx : noFx); });
    act.fx->setCheckable (true);
    act.click = make (tr ("Click"), QKeySequence (Qt::Key_K), tr ("Metronome, and a count-in before a take"), [this] { ClickSettings c = clickOf; c.on = act.click->isChecked(); setClick (c); });
    act.click->setCheckable (true);
    act.click->setChecked (clickOf.on);
    // AE4b1 : les pistes
    act.addTrack = make (tr ("+ Track"), QKeySequence ("Ctrl+Shift+T"), tr ("Add an empty track"), [this] { addTrack(); });
    act.importTrack = make (tr ("Add a Sound as a Track…"), QKeySequence(), {}, [this]
    {
        const QStringList f = askSounds (tr ("Sounds to add, each on its own track"), false);
        f.size() == 1 ? insertFiles (f, 0, edit::kTracks) : insertTracks (f, 0);
    });
    act.copyFx = make (tr ("Copy Effects to Selected Tracks"), QKeySequence(), tr ("The effects of this track, on the other selected ones, in place of theirs. To select several: Cmd + click or Shift + click their names"), [this] { copyEffects(); });
    act.removeTrack = make (tr ("Delete Track"), QKeySequence(), {}, [this] { removeTrack(); });
    act.renameTrack = make (tr ("Rename Track…"), QKeySequence(), {}, [this] { renameTrack(); });
    act.copyTrack = make (tr ("Duplicate Track"), QKeySequence(), {}, [this] { copyTrack(); });
    act.trackUp = make (tr ("Move Track Up"), QKeySequence ("Ctrl+Shift+Up"), {}, [this] { moveTrack (-1); });
    act.trackDown = make (tr ("Move Track Down"), QKeySequence ("Ctrl+Shift+Down"), {}, [this] { moveTrack (1); });
    act.allTracks = make (tr ("All Tracks"), QKeySequence ("Ctrl+Shift+A"), tr ("Edit every track at the same place. Cut and Delete then close the gap, to shorten the whole piece."), [this]
    {
        if (measures() && everywhere()) closePanel();
        if (hasSound()) showSound();
        if (shown != none) selectionChanged();
        refresh();
    });
    act.allTracks->setCheckable (true);

    QMenu* m = menuBar()->addMenu (tr ("File"));
    m->addAction (act.open);
    recentMenu = m->addMenu (tr ("Open Recent"));
    recentMenu->setToolTipsVisible (true);
    connect (recentMenu, &QMenu::aboutToShow, this, &EditorWindow::fillRecent);
    fillRecent();
    m->addActions ({ act.save, act.saveAs });
    m->addSeparator();
    m->addAction (act.exportIt);
    m->addSeparator();
    auto* quit = make (tr ("Quit"), QKeySequence::Quit, {}, [this] { close(); });
    quit->setMenuRole (QAction::QuitRole);
    m->addAction (quit);
    m = menuBar()->addMenu (tr ("Edit"));
    m->addActions ({ act.undo, act.redo });
    m->addSeparator();
    m->addActions ({ act.cut, act.copy, act.paste, act.del });
    m->addSeparator();
    m->addActions ({ act.trim, act.split, act.marker, act.duplicate });
    m->addSeparator();
    m->addActions ({ act.all, act.none });
    m->addSeparator();
    m->addActions ({ act.move, act.range });
    m = menuBar()->addMenu (tr ("Sound"));
    m->addActions ({ act.silence, act.reverse, act.channels });
    m->addSeparator();
    m->addActions ({ act.fadeIn, act.fadeOut, act.volume, act.normalize });
    m->addSeparator();
    m->addAction (act.fx);
    m = menuBar()->addMenu (tr ("Track"));
    m->addActions ({ act.addTrack, act.importTrack });
    m->addSeparator();
    m->addActions ({ act.renameTrack, act.copyTrack, act.trackUp, act.trackDown, act.removeTrack });
    m->addSeparator();
    m->addAction (act.copyFx);
    m->addSeparator();
    m->addAction (act.allTracks);
    m = menuBar()->addMenu (tr ("Play"));
    m->addActions ({ act.play, act.record, act.start, act.loop, act.click });
    m->addSeparator();
    auto* settings = make (tr ("Audio Settings…"), QKeySequence ("Ctrl+,"), {}, [this] { audioSettings(); });
    settings->setMenuRole (QAction::PreferencesRole);
    m->addAction (settings);
    act.plugins = make (tr ("Plugin Settings…"), QKeySequence(), tr ("Where the list of plugins comes from, and how they run"), [this] { pluginSettings(); });
    act.plugins->setMenuRole (QAction::NoRole);
    m->addAction (act.plugins);
    m = menuBar()->addMenu (tr ("View"));
    m->addAction (act.mixer);
    m->addSeparator();
    m->addActions ({ act.zoomIn, act.zoomOut, act.zoomSelection, act.showAll });
    m->addSeparator();
    m->addActions ({ act.shortTracks, act.tallTracks });
    m->addSeparator();
    auto* themes = m->addMenu (tr ("Theme"));
    themeActions = new QActionGroup (this);
    for (const auto& [text, choice] : { std::pair { tr ("Dark"), T::Choice::dark }, { tr ("Light"), T::Choice::light }, { tr ("High Contrast"), T::Choice::contrast }, { tr ("System"), T::Choice::system }, { tr ("Same as Fuzzy Hub"), T::Choice::hub } })
    {
        if (choice == T::Choice::system) themes->addSeparator();
        QAction* a = themes->addAction (text);
        a->setCheckable (true);
        a->setData (T::choiceName (choice));
        a->setChecked (choice == theme);
        themeActions->addAction (a);
        connect (a, &QAction::triggered, this, [this, c = choice] { setTheme (c); });
    }
    m = menuBar()->addMenu (tr ("Help"));
    auto* about = make (tr ("About Fuzzy Quick Audio Editor"), {}, {}, [this]
    {
        ask (tr ("About"), tr ("<b>Fuzzy Quick Audio Editor %1</b> (%2, %3)<br><br>Fuzzy Turtle Software<br>fuzzyturtlesoftware@gmail.com<br><br>"
                               "Free software, GPLv3. Made with Qt, JUCE and LAME.").arg (editorVersion(), editorVersionName(), editorVersionDate()), { tr ("OK") });
    });
    about->setMenuRole (QAction::AboutRole);
    m->addAction (about);
}

QWidget* EditorWindow::buildTop()
{
    auto* w = band (60, "bar");
    auto* row = rowIn (w, 0);
    auto* left = new QWidget;
    auto* l = new QHBoxLayout (left);
    l->setContentsMargins (0, 0, 0, 0);
    l->setSpacing (12);
    auto* logo = new QLabel;
    logo->setPixmap (QIcon (":/icons/editor_small.png").pixmap (36, 36));
    l->addWidget (logo);
    l->addWidget (button (act.open));
    auto* names = new QVBoxLayout;
    names->setSpacing (1);
    names->addStretch();
    title = label (tr ("No sound open"), T::soft, 14, true);
    details = label ({}, T::soft, 12);
    details->hide();
    names->addWidget (title);
    names->addWidget (details);
    names->addStretch();
    l->addLayout (names, 1);

    auto* middle = new QHBoxLayout;
    middle->setSpacing (8);
    auto* start = button (act.start, " ");
    start->setText ({});
    const auto startIcon = [start] { start->setIcon (sign (startSign, T::text)); };
    connect (this, &EditorWindow::themeChanged, start, startIcon);
    startIcon();
    start->setFixedWidth (42);
    start->setAccessibleName (tr ("Go to start"));
    auto* play = button (act.play, " ");
    play->setText ({});
    play->setObjectName ("play");
    play->setProperty ("main", true);
    play->setFixedWidth (58);
    play->setAccessibleName (tr ("Play or stop"));
    connect (act.play, &QAction::changed, play, [this, play] { play->setIcon (sign (act.play->property ("on").toBool() ? stopSign : playSign, T::onOrange)); });
    play->setIcon (sign (playSign, T::onOrange));
    clock = label ("0:00.000", T::text, 24, true);
    clock->setMinimumWidth (140);
    middle->addWidget (start);
    auto* rec = button (act.record, " ");
    rec->setText ({});
    rec->setFixedWidth (44);
    rec->setObjectName ("record");
    rec->setAccessibleName (tr ("Record"));
    const auto recordIcon = [this, rec]
    {
        const bool live = act.record->property ("on").toBool();
        rec->setIcon (sign (recordSign, live ? QColor (Qt::white) : T::pick ({ 255, 107, 107 }, { 214, 40, 44 }, { 255, 107, 107 })));
        rec->setStyleSheet (live ? "background: #e5383b;" : "");
    };
    connect (act.record, &QAction::changed, rec, recordIcon);
    connect (this, &EditorWindow::themeChanged, rec, recordIcon);
    recordIcon();
    middle->addWidget (rec);
    middle->addWidget (play);
    middle->addWidget (button (act.loop));
    middle->addWidget (button (act.click));
    tempoButton = new QPushButton;
    tempoButton->setFocusPolicy (Qt::NoFocus);
    tempoButton->setFixedHeight (36);
    tempoButton->setToolTip (tr ("Tempo, time signature, count-in"));
    tempoPanel = new TempoPanel (this);
    connect (tempoButton, &QPushButton::clicked, this, [this]
    {
        tempoPanel->show_ (tempo(), time(), clickOf);
        tempoPanel->adjustSize();
        tempoPanel->move (tempoButton->mapToGlobal (QPoint (tempoButton->width() / 2 - tempoPanel->width() / 2, tempoButton->height() + 6)));
        tempoPanel->show();
    });
    connect (tempoPanel, &TempoPanel::tempoChanged, this, [this] (double bpm) { setTempo (bpm, time()); });
    connect (tempoPanel, &TempoPanel::timeChanged, this, [this] (int t) { setTempo (tempo(), t); });
    tempoPanel->outName = [this] (int out) { const auto o = outName (out, false); return o.other ? o.words : tr ("Master (%1)").arg (outName (0, true).words.section (' ', -1)); };
    connect (tempoPanel, &TempoPanel::outWanted, this, [this] (QPoint p)
    {
        QMenu m (this);
        outMenu (m, clickOf.out, [this] (int out) { ClickSettings c = clickOf; c.out = out; setClick (c); });
        m.exec (p);
    });
    connect (tempoPanel, &TempoPanel::clickChanged, this, [this] (int bars, bool always, double volume_) { ClickSettings c = clickOf; c.bars = bars; c.always = always; c.volume = volume_; setClick (c); });
    middle->addWidget (tempoButton);
    middle->addSpacing (8);
    middle->addWidget (clock);

    auto* right = new QWidget;
    auto* r = new QHBoxLayout (right);
    r->setContentsMargins (0, 0, 0, 0);
    r->setSpacing (8);
    r->addStretch();
    r->addWidget (button (act.undo));
    r->addWidget (button (act.redo));
    r->addSpacing (10);
    r->addWidget (button (act.save));
    auto* out = button (act.exportIt);
    out->setProperty ("main", true);
    r->addWidget (out);
    row->addWidget (left, 1);
    row->addLayout (middle);
    row->addWidget (right, 1);
    left->setMinimumWidth (0);
    title->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    details->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    return w;
}
// Pas assez large : des mots s'en vont, un par un ; l'icone et l'info-bulle restent (la police du Mac n'a pas la meme largeur que la notre)
class ToolWords : public QObject
{
public:
    ToolWords (QWidget* band_) : QObject (band_), band (band_) { band->installEventFilter (this); }
    std::vector<std::pair<QPushButton*, QString>> words;                 // le premier part le premier
    bool eventFilter (QObject* o, QEvent* e) override
    {
        if (e->type() == QEvent::Resize || e->type() == QEvent::Show) fit();
        return QObject::eventFilter (o, e);
    }

private:
    QWidget* band;
    static void say (QPushButton* b, const QString& text)
    {
        if (b->text() == text) return;
        b->setText (text);
        b->setProperty ("bare", text.isEmpty());
        b->style()->unpolish (b);
        b->style()->polish (b);
        text.isEmpty() ? b->setFixedWidth (42) : (b->setMinimumWidth (0), b->setMaximumWidth (QWIDGETSIZE_MAX));
    }
    void fit()
    {
        const auto needed = [this] { int n = band->layout()->contentsMargins().left() * 2; for (int i = 0; i < band->layout()->count(); ++i) if (auto* w = band->layout()->itemAt (i)->widget()) n += (w->minimumWidth() == w->maximumWidth() ? w->minimumWidth() : w->sizeHint().width()) + band->layout()->spacing(); return n + 10; };
        for (const auto& [b, text] : words) say (b, text);
        for (const auto& [b, text] : words) { if (needed() <= band->width()) break; say (b, {}); }
    }
};
QWidget* EditorWindow::buildTools()
{
    auto* w = band (56, "tools");
    auto* row = rowIn (w);
    const std::vector<std::vector<QAction*>> groups { { act.move, act.range }, { act.cut, act.copy, act.paste, act.del }, { act.trim, act.split, act.marker, act.duplicate },
                                                      { act.silence, act.reverse, act.channels }, { act.fadeIn, act.fadeOut, act.volume, act.normalize, act.fx } };
    // Une icone seule pour les gestes connus ; l'icone et le mot pour les autres (choix du 31/12)
    struct Look { QAction* action; Tool tool; bool word; };
    const std::vector<Look> icons { { act.move, Tool::hand, false }, { act.range, Tool::range, false }, { act.cut, Tool::cut, false }, { act.copy, Tool::copy, false }, { act.paste, Tool::paste, false }, { act.del, Tool::remove, false },
                                    { act.trim, Tool::trim, true }, { act.split, Tool::split, true }, { act.marker, Tool::marker, true }, { act.duplicate, Tool::duplicate, false },
                                    { act.silence, Tool::silence, true }, { act.reverse, Tool::reverse, true }, { act.channels, Tool::channels, true },
                                    { act.fadeIn, Tool::fadeIn, false }, { act.fadeOut, Tool::fadeOut, false }, { act.volume, Tool::volume, false }, { act.normalize, Tool::normalize, true } };
    auto* fitting = new ToolWords (w);
    std::map<QAction*, QPushButton*> worded;
    for (size_t i = 0; i < groups.size(); ++i)
    {
        if (i > 0) row->addStretch();
        for (QAction* a : groups[i])
        {
            auto* b = button (a, a == act.fx ? QString ("FX") : QString());
            if (a == act.fx) fxButton = b;
            b->setProperty ("tool", true);
            if (const auto it = std::find_if (icons.begin(), icons.end(), [a] (const Look& l) { return l.action == a; }); it != icons.end())
            {
                const auto draw = [b, tool = it->tool] { b->setIcon (toolIcon (tool)); };
                connect (this, &EditorWindow::themeChanged, b, draw);
                draw();
                b->setIconSize ({ 20, 20 });
                b->setAccessibleName (a->text());
                if (! it->word) { b->setText ({}); b->setFixedWidth (42); b->setProperty ("bare", true); }
                else worded[a] = b;
                // L'info-bulle commence par le nom : l'icone seule ne le dit pas
                const auto say_ = [a, b]
                {
                    const QString key = a->shortcut().toString (QKeySequence::NativeText), n = QString (a->text()).remove ("…");
                    b->setToolTip ("<b>" + n + "</b>" + (key.isEmpty() ? QString() : "&nbsp; " + key.toHtmlEscaped()) + (a->toolTip() == n ? QString() : "<br>" + a->toolTip().toHtmlEscaped()));
                };
                connect (a, &QAction::changed, b, say_);
                say_();
            }
            if (a->menu() != nullptr) connect (b, &QPushButton::clicked, a, [a, b] { a->menu()->popup (b->mapToGlobal (QPoint (0, b->height() + 4))); });
            row->addWidget (b);
        }
    }
    for (QAction* a : { act.reverse, act.silence, act.trim, act.split, act.marker, act.channels, act.normalize }) fitting->words.emplace_back (worded[a], worded[a]->text());
    return w;
}
QWidget* EditorWindow::buildStrip()
{
    strip = band (56, "strip");
    auto* row = rowIn (strip, 16);
    stripName = label ({}, T::orangeText, 14, true);
    row->addWidget (stripName);
    fadeBox = new QWidget;
    auto* f = new QHBoxLayout (fadeBox);
    f->setContentsMargins (0, 0, 0, 0);
    f->setSpacing (8);
    seconds = new QDoubleSpinBox;
    seconds->setDecimals (2);
    seconds->setSingleStep (0.1);
    seconds->setSuffix (" s");
    seconds->setMinimumWidth (100);
    f->addWidget (label (tr ("Length"), T::soft));
    f->addWidget (seconds);
    f->addSpacing (12);
    f->addWidget (label (tr ("Curve"), T::soft));
    f->addWidget (segments ({ tr ("Smooth"), tr ("Linear"), tr ("S-curve") }, curves, fadeBox));
    for (auto* b : curves->buttons()) b->setFocusPolicy (Qt::NoFocus);
    fadeWhere = label ({}, T::soft);
    f->addSpacing (12);
    f->addWidget (fadeWhere);
    normalBox = new QWidget;
    auto* n = new QHBoxLayout (normalBox);
    n->setContentsMargins (0, 0, 0, 0);
    n->setSpacing (8);
    decibels = new QDoubleSpinBox;
    decibels->setRange (-40, 0);
    decibels->setDecimals (1);
    decibels->setSingleStep (0.5);
    decibels->setValue (-1);                          // comme DAW Pulses
    decibels->setSuffix (" dB");
    decibels->setMinimumWidth (100);
    lufs = new QDoubleSpinBox;
    lufs->setRange (-40, -5);
    lufs->setDecimals (1);
    lufs->setSingleStep (0.5);
    lufs->setValue (-14);                             // le niveau courant du streaming
    lufs->setSuffix (" LUFS");
    lufs->setMinimumWidth (118);
    measureText = label ({}, T::soft);
    measureText->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    volumeBox = new QWidget;
    auto* v = new QHBoxLayout (volumeBox);
    v->setContentsMargins (0, 0, 0, 0);
    v->setSpacing (8);
    gain = new QDoubleSpinBox;
    gain->setRange (-60, 24);
    gain->setDecimals (1);
    gain->setSingleStep (0.5);
    gain->setSuffix (" dB");
    gain->setMinimumWidth (100);
    pan = new QSlider (Qt::Horizontal);
    pan->setRange (-100, 100);
    pan->setFixedWidth (180);
    pan->setFocusPolicy (Qt::NoFocus);
    pan->setToolTip (tr ("Double-click: center"));
    pan->installEventFilter (this);
    panText = label (tr ("Center"), T::text, 14, true);
    panText->setMinimumWidth (58);
    afterText = label ({}, T::soft);
    v->addWidget (label (tr ("Gain"), T::soft));
    v->addWidget (gain);
    v->addSpacing (12);
    v->addWidget (label (tr ("Pan   L"), T::soft));
    v->addWidget (pan);
    v->addWidget (label ("R", T::soft));
    v->addWidget (panText);
    v->addSpacing (12);
    v->addWidget (afterText);
    n->addWidget (segments ({ tr ("Peak"), tr ("Loudness") }, ways, normalBox));
    for (auto* b : ways->buttons()) b->setFocusPolicy (Qt::NoFocus);
    ways->button (0)->setToolTip (tr ("The loudest instant reaches this level"));
    ways->button (1)->setToolTip (tr ("As loud to the ear as this level (-14 LUFS: usual for streaming)"));
    ways->button (std::clamp (QSettings().value ("normalizeWay").toInt(), 0, 1))->setChecked (true);
    n->addSpacing (4);
    n->addWidget (label (tr ("Target"), T::soft));
    n->addWidget (decibels);
    n->addWidget (lufs);
    n->addSpacing (12);
    n->addWidget (measureText, 1);
    row->addWidget (fadeBox);
    row->addWidget (normalBox, 1);
    row->addWidget (volumeBox);
    row->addStretch();
    const auto push = [] (const QString& t) { auto* b = new QPushButton (t); b->setFocusPolicy (Qt::NoFocus); b->setFixedHeight (36); return b; };
    listen = push (tr ("Listen"));
    auto* cancel = push (tr ("Cancel"));
    applyButton = push (tr ("Apply"));
    applyButton->setProperty ("main", true);
    auto* end = new QHBoxLayout;
    end->setSpacing (6);
    for (auto* b : { listen, cancel, applyButton }) end->addWidget (b);
    row->addLayout (end);
    connect (listen, &QPushButton::clicked, this, &EditorWindow::hearPanel);
    connect (cancel, &QPushButton::clicked, this, &EditorWindow::closePanel);
    connect (applyButton, &QPushButton::clicked, this, &EditorWindow::applyPanel);
    connect (seconds, &QDoubleSpinBox::valueChanged, this, &EditorWindow::updatePanel);
    for (auto* b : { decibels, lufs, gain }) connect (b, &QDoubleSpinBox::valueChanged, this, &EditorWindow::updatePanel);
    connect (pan, &QSlider::valueChanged, this, &EditorWindow::updatePanel);
    connect (ways, &QButtonGroup::idToggled, this, [this] (int id, bool set) { if (set) { QSettings().setValue ("normalizeWay", id); updatePanel(); } });
    connect (curves, &QButtonGroup::idToggled, this, [this] (int, bool set) { if (set) updatePanel(); });
    strip->hide();
    return strip;
}
QWidget* EditorWindow::buildTake()
{
    takeStrip = band (56, "take");
    auto* row = rowIn (takeStrip, 16);
    takeTitle = new QLabel;
    T::dress (takeTitle, [] { return QString ("color: %1; font-size: 14px; font-weight: 600;").arg (T::css (T::pick ({ 255, 138, 138 }, T::alert, T::alert))); });
    takeTime = label ("0:00.000", T::text, 14, true);
    takeTime->setMinimumWidth (76);
    countLabel = label ({}, T::text, 18, true);
    countLabel->setTextFormat (Qt::RichText);
    countLabel->hide();
    takeFrom = label ({}, T::soft);
    takeLevel = levelBar (takeStrip);
    takeLevel->setFixedWidth (220);
    takeDb = label ({}, T::text, 14, true);
    takeDb->setMinimumWidth (74);
    for (QWidget* w : { (QWidget*) takeTitle, (QWidget*) countLabel, (QWidget*) takeTime, (QWidget*) takeFrom, (QWidget*) takeLevel, (QWidget*) takeDb }) row->addWidget (w);
    row->addStretch();
    row->addWidget (button (act.monitor));
    auto* stop = new QPushButton (tr ("Stop"));
    stop->setFocusPolicy (Qt::NoFocus);
    stop->setFixedHeight (36);
    stop->setStyleSheet ("background: #e5383b; color: white;");
    connect (stop, &QPushButton::clicked, this, [this] { finishRecording(); });
    row->addWidget (stop);
    takeStrip->hide();
    return takeStrip;
}
QWidget* EditorWindow::buildEmpty()
{
    auto* w = new QWidget;
    auto* col = new QVBoxLayout (w);
    col->setContentsMargins (24, 24, 24, 24);
    col->setSpacing (20);
    banner = new QWidget;
    banner->setObjectName ("card");
    banner->setAttribute (Qt::WA_StyledBackground);
    auto* b = new QHBoxLayout (banner);
    b->setContentsMargins (18, 14, 18, 14);
    b->setSpacing (8);
    auto* words = new QVBoxLayout;
    words->setSpacing (3);
    bannerText = label ({}, T::text, 14, true);
    bannerDetails = label ({}, T::soft, 13);
    words->addWidget (bannerText);
    words->addWidget (bannerDetails);
    b->addLayout (words, 1);
    auto* drop = new QPushButton (tr ("Discard"));
    auto* back = new QPushButton (tr ("Restore"));
    back->setProperty ("main", true);
    b->addWidget (drop);
    b->addWidget (back);
    connect (back, &QPushButton::clicked, this, [this] { restore (bannerFolder); });
    connect (drop, &QPushButton::clicked, this, [this]
    {
        if (ask (tr ("Discard?"), tr ("This rescue copy is deleted for good."), { tr ("Discard"), tr ("Cancel") }) != 0) return;
        Rescue::discard (bannerFolder);
        fillEmpty();
    });
    col->addWidget (banner);
    auto* zone = new QWidget;
    zone->setObjectName ("drop");
    zone->setAttribute (Qt::WA_StyledBackground);
    auto* z = new QVBoxLayout (zone);
    z->setSpacing (14);
    z->addStretch();
    z->addWidget (label (tr ("Drop sounds or a project here"), T::text, 26, true), 0, Qt::AlignCenter);
    z->addWidget (label (tr ("Several sounds: one track each"), T::soft), 0, Qt::AlignCenter);
    z->addWidget (label (tr ("WAV, AIFF, MP3, FLAC, OGG, .fuzzy"), T::soft), 0, Qt::AlignCenter);
    auto* open = button (act.open);
    open->setProperty ("main", true);
    open->setFixedSize (120, 44);
    z->addWidget (open, 0, Qt::AlignCenter);
    z->addWidget (label (tr ("or press R to record"), T::soft), 0, Qt::AlignCenter);
    z->addStretch();
    col->addWidget (zone, 1);
    recentBox = new QWidget;
    auto* rc = new QVBoxLayout (recentBox);
    rc->setContentsMargins (0, 0, 0, 0);
    rc->setSpacing (10);
    rc->addWidget (label (tr ("Recent sounds and projects"), T::soft, 13, true));
    recentRow = new QHBoxLayout;
    recentRow->setSpacing (12);
    rc->addLayout (recentRow);
    col->addWidget (recentBox);
    return w;
}
void EditorWindow::fillEmpty()
{
    const auto lost = rescue.found();
    banner->setVisible (! lost.empty());
    if (! lost.empty())
    {
        const auto& f = lost.front();
        const qint64 days = f.when.date().daysTo (QDate::currentDate());
        const QString day = days == 0 ? tr ("today") : days == 1 ? tr ("yesterday") : f.when.date().toString ("d MMMM");
        bannerFolder = f.folder;
        bannerText->setText (tr ("The app closed before “%1” was saved").arg (f.name));
        bannerDetails->setText (tr ("Rescue copy from %1, %2 · %3").arg (day, f.when.toString ("HH:mm"), f.edits == 1 ? tr ("1 edit") : tr ("%1 edits").arg (f.edits)));
    }
    while (QLayoutItem* i = recentRow->takeAt (0)) { delete i->widget(); delete i; }
    int count = 0;
    for (const QString& l : QSettings().value ("recent").toStringList())
    {
        const QString file = l.section ('\t', 0, 0);
        if (count >= 3 || ! QFileInfo::exists (file)) continue;
        const QDate day = QDate::fromString (l.section ('\t', 2, 2), Qt::ISODate);
        const qint64 days = day.daysTo (QDate::currentDate());
        const QString when = days == 0 ? tr ("today") : days == 1 ? tr ("yesterday") : day.toString ("d MMMM");
        auto* b = new QPushButton (QFontMetrics (font()).elidedText (QFileInfo (file).fileName(), Qt::ElideMiddle, 320).replace ('&', "&&") + "\n"
                                   + (projectfile::isProject (file) ? tr ("Project · ") : QString()) + clockText (std::llround (l.section ('\t', 1, 1).toDouble() * 1000), 1000, false) + " · " + when);
        b->setProperty ("card", true);
        b->setFixedHeight (62);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
        b->setToolTip (file);
        connect (b, &QPushButton::clicked, this, [this, file] { openFile (file); });
        recentRow->addWidget (b, 1);
        ++count;
    }
    for (int i = count; i < 3; ++i) recentRow->addStretch (1);
    recentBox->setVisible (count > 0);
}
QWidget* EditorWindow::buildSound()
{
    auto* w = new QWidget;
    auto* page = new QVBoxLayout (w);                 // les ondes (ou le Mixer), puis le panneau des effets
    page->setContentsMargins (24, 12, 24, 0);
    page->setSpacing (6);
    waves = new QWidget;
    page->addWidget (waves, 1);
    auto* col = new QVBoxLayout (waves);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (6);
    wave = new WaveView;
    wave->setMode (act.range->isChecked() ? WaveView::range : WaveView::move);
    wave->setHeights (QSettings().value ("trackHeight").toInt());
    overview = new OverviewBar (*wave);
    col->addWidget (overview);
    auto* top = new QWidget;
    auto* t = new QHBoxLayout (top);
    t->setContentsMargins (12, 2, 8, 6);
    t->setSpacing (6);
    for (QAction* a : { act.addTrack, act.allTracks, act.mixer }) { auto* b = button (a); b->setFixedHeight (32); b->setProperty ("tool", true); t->addWidget (b); if (a == act.mixer) mixerButton = b; }
    t->addStretch();
    heads = new TrackHeads (*wave, top);
    down = new QScrollBar (Qt::Vertical);
    down->setFocusPolicy (Qt::NoFocus);
    auto* lanes = new QHBoxLayout;
    lanes->setSpacing (0);
    lanes->addWidget (heads);
    lanes->addWidget (wave, 1);
    lanes->addWidget (down);
    col->addLayout (lanes, 1);
    // AE5a : le temps, sous les pistes
    acrossRow = new QWidget;
    auto* under = new QHBoxLayout (acrossRow);
    under->setContentsMargins (heads->width(), 0, 0, 0);
    across = new QScrollBar (Qt::Horizontal);
    across->setFocusPolicy (Qt::NoFocus);
    across->setAccessibleName (tr ("Time"));
    under->addWidget (across);
    col->addWidget (acrossRow);
    acrossRow->hide();
    connect (across, &QScrollBar::valueChanged, this, [this] (int x) { wave->setTimePlace (x); });
    master = new MasterStrip;
    col->addWidget (master);
    heads->hide();
    master->hide();
    down->hide();
    connect (heads, &TrackHeads::made, this, &EditorWindow::linkHead);
    connect (down, &QScrollBar::valueChanged, this, [this] (int y) { wave->setScroll (y); heads->place(); });
    connect (wave, &WaveView::laneScroll, down, [this] (int by) { down->setValue (down->value() + by); });
    connect (wave, &WaveView::viewChanged, down, [this]
    {
        const QSignalBlocker quiet (down);
        down->setPageStep (wave->height());
        down->setRange (0, wave->scrollMost());
        down->setValue (wave->scrollNow());
        down->setVisible (wave->scrollMost() > 0);
        const QSignalBlocker q2 (across), q3 (zoomH), q4 (zoomV);
        across->setPageStep (wave->width());
        across->setSingleStep (std::max (1, wave->width() / 20));
        across->setRange (0, wave->timeRoom());
        across->setValue (wave->timePlace());
        zoomH->setValue ((int) std::lround (1000 * wave->zoomed()));
        zoomV->setValue ((int) std::lround (wave->laneHeight (-1)));
    });
    connect (wave, &WaveView::heightsChanged, this, [this]
    {
        act.shortTracks->setChecked (wave->heightsFitted() == 1);
        act.tallTracks->setChecked (wave->heightsFitted() == 2);
        if (wave->heightsFitted() == 0) QSettings().setValue ("trackHeight", wave->commonHeight());
    });
    connect (wave, &WaveView::clipMoved, this, [this] (int part, int lane, Frames at)
    {
        closePanel();
        edit::Song s = song();
        const size_t from = (size_t) active;
        const edit::Part p = edit::parts (sound())[(size_t) part];
        if (lane >= (int) s.tracks.size()) lane = edit::addTrack (s, p.name.empty() ? s.tracks[from].name : p.name, {});
        edit::moveClip (s, from, (size_t) part, (size_t) lane, at);
        active = lane;
        const bool quiet = wave->mode() == WaveView::move;                  // rien n'est choisi, le curseur reste : Play joue tout
        commit (tr ("Move Sound"), std::move (s), quiet ? 0 : at, quiet ? 0 : at + (p.b - p.a), on ? player.position() : quiet ? wave->cursorAt() : at);
        history[now - 1].track = (int) from;
        refresh();
    });
    connect (wave, &WaveView::touched, this, [this] { aim (false); });
    connect (wave, &WaveView::laneChosen, this, &EditorWindow::chooseTrack);
    connect (master->fx, &QPushButton::clicked, this, [this] { showFx (fxOpen == masterFx ? noFx : masterFx); });
    connect (master, &MasterStrip::moving, this, [this] (double db) { edit::Song s = song(); s.master = db; player.setMix (s); });
    connect (master, &MasterStrip::moved, this, [this] (double db) { setMix (tr ("Master Volume"), [db] (edit::Song& s) { s.master = db; }); });
    foot = new QWidget;
    foot->setFixedHeight (52);
    auto* row = new QHBoxLayout (foot);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (6);
    selectionText = label ({}, T::soft);
    row->addWidget (selectionText, 1);
    // AE5a : largeur et hauteur, comme dans DAW Pulses (5a : a la place de - et +)
    const auto size = [&] (QSlider*& s, int a, int b, int wide, const QString& name, const QString& tip)
    {
        s = new QSlider (Qt::Horizontal);
        s->setRange (a, b);
        s->setFixedWidth (wide);
        s->setFocusPolicy (Qt::NoFocus);
        s->setAccessibleName (name);
        s->setToolTip (tip);
    };
    size (zoomH, 0, 1000, 104, tr ("Width"), tr ("Width: %1 + wheel, or pinch").arg (QKeySequence (Qt::ControlModifier).toString (QKeySequence::NativeText).remove ('+')));
#ifdef Q_OS_MACOS
    size (zoomV, WaveView::kShortest, WaveView::kTallest, 80, tr ("Height"), tr ("Height of every track: Option + wheel. Drag the bottom of a name for one track"));
#else
    size (zoomV, WaveView::kShortest, WaveView::kTallest, 80, tr ("Height"), tr ("Height of every track: Alt + wheel. Drag the bottom of a name for one track"));
#endif
    connect (zoomH, &QSlider::valueChanged, this, [this] (int v) { wave->setZoomed (v / 1000.0); });
    connect (zoomV, &QSlider::valueChanged, this, [this] (int v) { wave->setHeights (v); });
    heightBox = new QWidget;
    auto* tallRow = new QHBoxLayout (heightBox);
    tallRow->setContentsMargins (6, 0, 0, 0);
    tallRow->setSpacing (6);
    tallRow->addWidget (label (tr ("V"), T::soft, 13));
    tallRow->addWidget (zoomV);
    for (const auto& [a, tool] : { std::pair { act.shortTracks, Tool::lower }, { act.tallTracks, Tool::taller } })
    {
        auto* b = button (a);
        b->setText ({});
        b->setFixedWidth (40);
        b->setProperty ("bare", true);
        b->setIconSize ({ 20, 20 });
        b->setAccessibleName (a->text());
        b->setToolTip ("<b>" + a->text() + "</b><br>" + a->toolTip().toHtmlEscaped());
        const auto draw = [b, tool = tool] { b->setIcon (toolIcon (tool)); };
        connect (this, &EditorWindow::themeChanged, b, draw);
        draw();
        tallRow->addWidget (b);
    }
    newTrack = button (act.addTrack);
    row->addWidget (newTrack);
    row->addSpacing (10);
    row->addWidget (label (tr ("Zoom  H"), T::soft, 13));
    row->addWidget (zoomH);
    row->addWidget (heightBox);
    row->addSpacing (6);
    row->addWidget (button (act.zoomSelection));
    row->addWidget (button (act.showAll));
    col->addWidget (foot);
    fxPanel = new FxPanel;
    fxPanel->hide();
    page->addWidget (fxPanel);
    // AE7a
    mixerAway = QSettings().value ("mixer/detached").toBool();
    mixerWindow = new QWidget (this, Qt::Window);
    mixerWindow->setObjectName ("page");
    mixerWindow->setAttribute (Qt::WA_QuitOnClose, false);
    mixerWindow->installEventFilter (this);
    auto* alone = new QVBoxLayout (mixerWindow);
    alone->setContentsMargins (0, 0, 0, 0);
    for (QAction* a : findChildren<QAction*>()) if (! a->shortcut().isEmpty()) mixerWindow->addAction (a);      // Espace, Undo, R... marchent aussi dans cette fenetre
    mixer = new MixerPanel;
    mixer->hide();
    page->insertWidget (1, mixer, 1);
    connect (mixer->master, &MixerStrip::chosen, this, [this] { aim (false); });
    connect (mixer, &MixerPanel::made, this, &EditorWindow::linkStrip);
    connect (mixer, &MixerPanel::wavesWanted, this, [this] { showMixer (false); });
    connect (mixer, &MixerPanel::addWanted, this, &EditorWindow::addTrack);
    mixer->outName = [this] (int out, bool all) { return outName (out, all); };
    mixer->setBuses (QSettings().value ("mixer/buses", true).toBool());
    connect (mixer, &MixerPanel::busesWanted, this, [this] (bool yes) { QSettings().setValue ("mixer/buses", yes); mixer->setBuses (yes); showSound(); });
    for (size_t b = 0; b < mixer->buses.size(); ++b) linkBus (mixer->buses[b], (int) b);
    connect (mixer->master, &MixerStrip::outWanted, this, [this] { if (recording() || job.running()) return; QMenu m (this); mainOutMenu (m); m.exec (mixer->master->out->mapToGlobal (QPoint (0, mixer->master->out->height() + 2))); });
    connect (mixer, &MixerPanel::detachWanted, this, [this] { detachMixer (! mixerAway); });
    connect (mixer->master, &MixerStrip::slotClicked, this, [this] (int slot) { openSlot (-1, slot, mixer->master->slots_[(size_t) slot]); });
    connect (mixer->master, &MixerStrip::moving, this, [this] (double db) { edit::Song s = song(); s.master = db; player.setMix (s); });
    connect (mixer->master, &MixerStrip::moved, this, [this] (double db) { setMix (tr ("Master Volume"), [db] (edit::Song& s) { s.master = db; }); });
    connect (fxPanel, &FxPanel::slotChosen, this, &EditorWindow::tellMixer);
    connect (fxPanel, &FxPanel::closed, this, [this] { showFx (noFx); });
    picker = new PluginPicker (pluginSearch, this);
    fxPanel->pick = [this] (QWidget* near) { if (! job.running()) picker->open (near); };
    connect (picker, &PluginPicker::fuzzyChosen, this, [this] (const QString& kind) { addEffect (effectName (kind.toStdString()), [&] (int id) { return freshEffect (kind.toStdString(), id); }); });
    connect (picker, &PluginPicker::pluginChosen, this, &EditorWindow::addPlugin);
    connect (picker, &PluginPicker::settingsWanted, this, &EditorWindow::pluginSettings);
    connect (fxPanel, &FxPanel::windowWanted, this, [this] (int id) { audio::PluginDock::get().showWindow (id, windowTitle_ (id)); });
    connect (fxPanel, &FxPanel::retryWanted, this, [this] (int id) { audio::PluginDock::get().again (id); showSound(); });
    connect (fxPanel, &FxPanel::pluginTurned, this, &EditorWindow::pluginTurned);
    connect (fxPanel, &FxPanel::twinWanted, this, &EditorWindow::useTwin);
    connect (fxPanel, &FxPanel::removed, this, [this] (int n)
    {
        changeSong (tr ("Remove Effect"), [&] (edit::Song& s) { auto& list = effects (s); if (n < (int) list.size()) list.erase (list.begin() + n); });
    });
    connect (fxPanel, &FxPanel::moved, this, [this] (int from, int to)
    {
        changeSong (tr ("Move Effect"), [&] (edit::Song& s)
        {
            auto& list = effects (s);
            const edit::Effect e = list[(size_t) from];
            list.erase (list.begin() + from);
            list.insert (list.begin() + to, e);
        });
    });
    connect (fxPanel, &FxPanel::moving, this, [this] (int n, const edit::Effect& e) { edit::Song s = song(); effects (s)[(size_t) n] = e; player.setMix (s); });
    connect (fxPanel, &FxPanel::changed, this, [this] (int n, const edit::Effect& e, const QString& what) { setMix (what, [&] (edit::Song& s) { effects (s)[(size_t) n] = e; }); });
    connect (wave, &WaveView::selecting, this, &EditorWindow::refresh);
    connect (wave, &WaveView::selected, this, &EditorWindow::selectionChanged);
    connect (wave, &WaveView::splitMoved, this, [this] (Frames from, Frames to) { change (tr ("Move Split"), [=] (edit::Sound& s) { edit::moveSplit (s, from, to); }); });
    connect (wave, &WaveView::markerMoved, this, [this] (int n, Frames to)
    {
        changeSong (tr ("Move Marker"), [n, to] (edit::Song& song_)
        {
            Frames place = to;
            edit::Sound s;
            s.markers = song_.markers();
            const std::string moved = s.markers[(size_t) n].name;
            s.markers.erase (s.markers.begin() + n);
            while (! edit::mark (s, place, moved) && place > 0) --place;                    // deux reperes jamais au meme endroit
            song_.markers() = s.markers;
        });
    });
    connect (wave, &WaveView::renamePart, this, &EditorWindow::renamePart);
    connect (wave, &WaveView::renameMarker, this, &EditorWindow::renameMarker);
    connect (wave, &WaveView::partMenu, this, &EditorWindow::partMenu);
    connect (wave, &WaveView::markerMenu, this, &EditorWindow::markerMenu);
    connect (wave, &WaveView::emptyMenu, this, &EditorWindow::emptyMenu);
    return w;
}
QWidget* EditorWindow::buildStatus()
{
    auto* w = band (32, "bar");
    auto* row = rowIn (w, 12);
    outputButton = new QPushButton;
    outputButton->setObjectName ("flat");
    outputButton->setFocusPolicy (Qt::NoFocus);
    outputButton->setToolTip (tr ("Audio settings: output, input, channels"));
    connect (outputButton, &QPushButton::clicked, this, &EditorWindow::audioSettings);
    status = label ({}, T::soft, 12);
    status->setAlignment (Qt::AlignCenter);
    load = label ({}, T::soft, 12);
    load->setTextFormat (Qt::RichText);
    row->addWidget (outputButton);
    row->addWidget (status, 1);
    row->addWidget (load);
    return w;
}

void EditorWindow::build()
{
    setWindowTitle ("Fuzzy Quick Audio Editor");
    setAcceptDrops (true);
    setMinimumSize (1200, 560);
    resize (1280, 720);
    buildActions();
    auto* page = new QWidget;
    page->setObjectName ("page");
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (0);
    col->addWidget (buildTop());
    col->addWidget (tools = buildTools());
    col->addWidget (buildStrip());
    col->addWidget (buildTake());
    pages = new QStackedWidget;
    pages->addWidget (buildEmpty());
    pages->addWidget (buildSound());
    auto* busy = new QWidget;
    auto* b = new QVBoxLayout (busy);
    b->setSpacing (16);
    busyText = label ({}, T::text, 20, true);
    bar = new QProgressBar;
    bar->setRange (0, 1000);
    bar->setTextVisible (false);
    bar->setFixedSize (420, 10);
    auto* cancel = new QPushButton (tr ("Cancel"));
    connect (cancel, &QPushButton::clicked, this, [this] { job.stop(); pages->setCurrentIndex (hasSound() ? 1 : 0); refresh(); });
    b->addStretch();
    b->addWidget (busyText, 0, Qt::AlignCenter);
    b->addWidget (bar, 0, Qt::AlignCenter);
    b->addWidget (cancel, 0, Qt::AlignCenter);
    b->addStretch();
    pages->addWidget (busy);
    col->addWidget (pages, 1);
    col->addWidget (buildStatus());
    setCentralWidget (page);
}

void EditorWindow::refresh()
{
    if (pages == nullptr || pages->count() < 3) return;
    const bool live = recording(), busy = live || (job.running() && ! measures()), open = hasSound() && ! busy && pages->currentIndex() == 1;
    const bool any = open && song().length() > 0, mixing = hasSound() && song().mixing, every = everywhere(), chosen = any && wave->hasSelection();
    act.open->setEnabled (! busy);
    for (auto* a : { act.cut, act.copy, act.trim, act.duplicate, act.silence, act.zoomSelection }) a->setEnabled (chosen);
    for (auto* a : { act.save, act.saveAs, act.marker, act.exportIt, act.split, act.reverse, act.fadeIn, act.fadeOut, act.volume, act.channels, act.normalize, act.play, act.start, act.loop, act.all, act.none, act.zoomIn, act.zoomOut, act.showAll })
        a->setEnabled (any);
    for (auto* a : { act.volume, act.normalize, act.channels }) if (every) a->setEnabled (false);       // une piste a la fois
    act.addTrack->setEnabled (open && (int) song().tracks.size() < edit::kTracks);
    act.importTrack->setEnabled (act.addTrack->isEnabled());
    for (auto* a : { act.renameTrack, act.allTracks }) a->setEnabled (open && mixing);
    act.copyTrack->setEnabled (open && mixing && act.addTrack->isEnabled());
    const bool many = several();
    const auto these = hasSound() ? targets() : std::vector<size_t>();
    act.removeTrack->setEnabled (open && mixing && song().tracks.size() > these.size());
    act.removeTrack->setText (many ? tr ("Delete %1 Tracks").arg (these.size()) : tr ("Delete Track"));
    const bool onTracks = aimed && open && mixing;
    act.del->setEnabled (onTracks || (chosen && mixerPlace != inside));                   // jamais un son qu'on ne voit pas
    act.del->setText (onTracks ? act.removeTrack->text() : tr ("Delete"));
    act.del->setToolTip (! onTracks ? tr ("Remove the selection") : many ? tr ("Delete the %1 tracks with an orange outline").arg (these.size()) : tr ("Delete the track with an orange outline"));
    recentMenu->setEnabled (! busy);
    act.copyFx->setEnabled (open && many && ! song().tracks[(size_t) active].fx.empty());
    act.trackUp->setEnabled (open && mixing && active > 0);
    act.trackDown->setEnabled (open && mixing && active + 1 < (int) song().tracks.size());
    act.play->setEnabled (any);
    newTrack->setVisible (! mixing);
    if (heads != nullptr) { heads->setEnabled (! busy); master->setEnabled (! busy); }
    act.paste->setEnabled (open && ! clipboard.empty());
    act.undo->setEnabled (open && (now > 0 || shown != none || pluginsTurned));
    act.redo->setEnabled (open && shown == none && now + 1 < history.size());
    act.undo->setToolTip (open && now > 0 && shown == none ? tr ("Undo %1").arg (history[now].label) : tr ("Undo"));
    act.redo->setToolTip (act.redo->isEnabled() ? tr ("Redo %1").arg (history[now + 1].label) : tr ("Redo"));
    act.fadeIn->setChecked (shown == fadeIn);
    act.fadeOut->setChecked (shown == fadeOut);
    act.normalize->setChecked (shown == normalize);
    act.volume->setChecked (shown == volume);
    bool two = false, mono_ = false;
    if (any && ! every) for (size_t i : these) (song().tracks[i].sound.channels > 1 ? two : mono_) = true;     // ce qui ne sert a rien est grise
    for (auto* a : { act.mono, act.left, act.right, act.swap }) a->setEnabled (two);
    act.stereo->setEnabled (mono_);
    if (shown == none) act.apply->setEnabled (false);
    if (act.play->property ("on").toBool() != (on || live)) { act.play->setProperty ("on", on || live); emit act.play->changed(); }
    act.fx->setEnabled (open);
    act.fx->setChecked (fxOpen != noFx);
    act.mixer->setEnabled (open && mixing);
    act.mixer->setChecked (mixerShown());
    mixer->add->setEnabled (act.addTrack->isEnabled());
    mixer->setEnabled (! busy || live);
    act.click->setEnabled (! busy);
    tempoButton->setEnabled (! busy);
    tempoButton->setText (tr ("%1 BPM ▾").arg (tempo(), 0, 'g', 4));
    if (tempoPanel->isVisible()) tempoPanel->show_ (tempo(), time(), clickOf);
    fxPanel->setEnabled (! busy);
    if (hasSound()) { const auto& list = song().tracks[(size_t) active].fx; fxButton->setText (list.empty() ? "FX" : QString ("FX %1").arg (list.size())); }
    listen->setText (on ? tr ("Stop") : tr ("Listen"));

    if (live) act.play->setEnabled (true);            // Espace finit la prise
    act.record->setEnabled (live || ! busy);
    act.record->setToolTip (live ? tr ("Stop recording") : tr ("Record from the input, at the cursor"));
    if (act.record->property ("on").toBool() != live) { act.record->setProperty ("on", live); emit act.record->changed(); }
    outputButton->setText (AudioDialog::summary (player));
    outputButton->setEnabled (! busy);
    if (! hasSound()) return;
    const edit::Song& whole = heard();
    const edit::Sound& s = whole.tracks[(size_t) active].sound;
    T::dress (title, [] { return QString ("color: %1; font-size: 14px; font-weight: 600;").arg (T::css (T::text)); });
    title->setText (name);
    title->setToolTip (name);
    details->show();
    details->setText (tr ("%1 · %2 · %3 kHz").arg (clockText (whole.length(), s.rate), mixing ? (whole.tracks.size() == 1 ? tr ("1 track") : tr ("%1 tracks").arg (whole.tracks.size())) : s.channels > 1 ? tr ("Stereo") : tr ("Mono")).arg (s.rate / 1000, 0, 'g', 5));
    setWindowTitle (name + (unsaved() ? tr (" (not saved)") : QString()) + " — Fuzzy Quick Audio Editor");
    const auto bold = [&] (Frames at) { return QString ("<b style='color:%1'>%2</b>").arg (T::css (T::text), clockText (at, s.rate)); };
    QString chosenName = tr ("Selection");
    if (every) chosenName = tr ("All Tracks");
    else if (many) chosenName = tr ("%1 tracks").arg (these.size());
    else if (const auto all = edit::parts (s); all.size() > 1)
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].a == wave->selectionStart() && all[i].b == wave->selectionEnd()) chosenName = fontMetrics().elidedText (mixing && all[i].name.empty() ? QString::fromStdString (whole.tracks[(size_t) active].name) : partName (all[i], i), Qt::ElideRight, 220);
    if (live) return;                                 // tickTake ecrit cette ligne
    if (onTracks && shown == none && ! wave->hasSelection())
        return selectionText->setText (QString ("<b style='color:%1'>%2</b>").arg (T::css (T::orangeText), many ? chosenName : fontMetrics().elidedText (QString::fromStdString (whole.tracks[(size_t) active].name), Qt::ElideRight, 200).toHtmlEscaped())
                                       + "&nbsp;&nbsp;&nbsp; " + (many ? tr ("The tools act on each of them. Backspace deletes them.") : tr ("The tools act on this track. Backspace deletes it.")));
    if (wave->hasSelection())
        selectionText->setText (QString ("<b style='color:%1'>%2</b>").arg (T::css (T::orangeText), chosenName.toHtmlEscaped()) + tr ("&nbsp;&nbsp;&nbsp; Start %1&nbsp;&nbsp;&nbsp; End %2&nbsp;&nbsp;&nbsp; Length %3")
                                    .arg (bold (wave->selectionStart()), bold (wave->selectionEnd()), bold (wave->selectionEnd() - wave->selectionStart())));
    else
        selectionText->setText (song().length() == 0 ? (mixing ? tr ("Record (R), or drop a sound on a track") : tr ("Nothing left: Undo brings the sound back"))
                                : many ? (shown == none ? tr ("%1 tracks selected: the tools act on each of them. Esc: only one.") : shown == fadeIn ? tr ("No selection: at the start of each of the %1 tracks") : shown == fadeOut ? tr ("No selection: at the end of each of the %1 tracks") : tr ("No selection: applies to the whole of the %1 tracks")).arg (these.size())
                                : shown == none && mixing && ! every && song().tracks[(size_t) active].sound.length() == 0 ? tr ("“%1” is empty: drop a sound, or right-click to open one").arg (QString::fromStdString (song().tracks[(size_t) active].name))
                                : shown != none ? (mixing && ! every ? tr ("No selection: applies to the whole track “%1”").arg (QString::fromStdString (whole.tracks[(size_t) active].name)) : tr ("No selection: applies to the whole sound"))
                                : mixing ? (wave->mode() == WaveView::move ? tr ("The tools act on “%1”. Drag a sound to move it, Shift + drag to select a part.") : tr ("The tools act on “%1”. Drag to select a part, V to move sounds.")).arg (fontMetrics().elidedText (QString::fromStdString (whole.tracks[(size_t) active].name), Qt::ElideRight, 200)) : wave->mode() == WaveView::move ? tr ("Shift + drag, or Select Mode (A): select a part") : tr ("Drag on the sound to select a part"));
}
