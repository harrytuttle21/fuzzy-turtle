// Fuzzy VJing Player — voir vj_window.h. Licence : GPLv3.
#include "vj_window.h"
#include "output_dialog.h"
#include "style.h"
#include "version.h"
#include "views.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

namespace T = fuzzy::theme;

// Les emplacements 1 a 16 (le 1 en bas a gauche, comme sur la Maschine) sur un clavier AZERTY ou QWERTY
static const char kAzerty[] = "WXCVQSDFAZER1234", kQwerty[] = "ZXCVASDFQWER1234";

static QPushButton* button (const QString& text, bool checkable = false)
{
    auto* b = new QPushButton (text);
    b->setCheckable (checkable);
    b->setFocusPolicy (Qt::NoFocus);                  // le clavier reste aux clips
    return b;
}
static QLabel* label (const QString& style = {}, const QString& text = {})
{
    auto* l = new QLabel (text);
    l->setStyleSheet (style);
    return l;
}
static QString soft (int px = 13) { return QString ("color: %1; font-size: %2px;").arg (T::css (T::soft)).arg (px); }
static QWidget* box (const char* name)
{
    auto* w = new QWidget;
    w->setObjectName (name);
    w->setAttribute (Qt::WA_StyledBackground);
    return w;
}
static QString clock (double s)
{
    const int t = qRound (s);
    return QString ("%1:%2").arg (t / 60).arg (t % 60, 2, 10, QChar ('0'));
}

VjWindow::VjWindow() : output (engine, this)
{
    setWindowTitle ("Fuzzy VJing Player");
    setMinimumSize (980, 680);
    ask = [this] (const QString& text, const QString& yes)
    {
        QMessageBox m (QMessageBox::Question, windowTitle(), text, QMessageBox::Cancel, this);
        auto* y = m.addButton (yes, QMessageBox::AcceptRole);
        m.exec();
        return m.clickedButton() == y;
    };
    chooseFiles = [this] (bool several)
    {
        const QString last = QSettings().value ("lastFolder").toString(), filter = tr ("Videos and pictures (%1)").arg (Bank::filter());
        QStringList l;
        if (several) l = QFileDialog::getOpenFileNames (this, tr ("Add videos"), last, filter);
        else if (const QString f = QFileDialog::getOpenFileName (this, tr ("Choose a video"), last, filter); ! f.isEmpty()) l << f;
        if (! l.isEmpty()) QSettings().setValue ("lastFolder", QFileInfo (l.front()).absolutePath());
        return l;
    };

    auto* page = new QWidget;
    page->setObjectName ("page");
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (0);
    col->addWidget (buildTop());
    auto* inside = new QVBoxLayout;
    inside->setContentsMargins (16, 12, 16, 8);
    inside->setSpacing (12);
    inside->addWidget (buildViews(), 5);
    inside->addWidget (buildFader());
    auto* low = new QHBoxLayout;
    low->setSpacing (16);
    low->addWidget (buildClips(), 1);
    low->addWidget (buildClip());
    inside->addLayout (low, 6);
    message = label (soft());
    message->setMinimumHeight (20);
    inside->addWidget (message);
    col->addLayout (inside, 1);
    setCentralWidget (page);
    buildMenus();
    messageTimer = new QTimer (this);
    messageTimer->setSingleShot (true);
    connect (messageTimer, &QTimer::timeout, message, &QLabel::clear);

    connect (&engine, &Engine::previews, this, [this] (const QImage& a, const QImage& b, const QImage& o) { viewA->show (a); viewB->show (b); viewOut->show (o); });
    connect (&engine, &Engine::measured, this, [this] (double f, bool lateA, bool lateB, bool failedA, bool failedB)
    {
        fps->setText (tr ("%1 fps").arg (qRound (f)));
        fps->setStyleSheet (f < 0.85 * Engine::rateOf ((Engine::Power) QSettings().value ("output/power", 0).toInt()) ? QString ("color: %1; font-size: 13px; font-weight: 700;").arg (T::css (vj::panicLine)) : soft());
        const bool late[2] { lateA, lateB }, broken[2] { failedA, failedB };
        bool newLate = false, newBroken = false;
        for (int i = 0; i < 2; ++i)
        {
            newLate |= late[i] && ! layerLate[i];
            newBroken |= broken[i] && ! layerFailed[i];
            layerLate[i] = late[i];
            layerFailed[i] = broken[i];
        }
        // La sortie devrait se voir, mais rien n'y arrive : le dire, avec de quoi comprendre
        const int now = engine.shown();
        silent = output.isOpen() && engine.isVisible() && now == lastShown ? silent + 1 : 0;
        lastShown = now;
        if (silent >= 3) say (tr ("The output receives no picture (size %1 × %2, refused %3, %4)").arg (engine.screenSize().width()).arg (engine.screenSize().height()).arg (engine.refused()).arg (engine.backend()), true);
        else if (newBroken) say (tr ("A video can no longer be read: its last picture stays"), true);
        else if (newLate) say (tr ("A video is too heavy to play at full speed"), true);
    });
    connect (&engine, &Engine::failed, this, [this] (const QString& why) { say (why, true); messageTimer->stop(); fps->setText ("0 fps"); });
    connect (&bank, &Bank::changed, this, [this] (int i) { if (i == selected) showClip(); });
    connect (&output, &Output::changed, this, &VjWindow::showOutput);
    connect (&output, &Output::lost, this, [this] { say (tr ("The output screen was unplugged. The video goes on here."), true); });
    connect (&output, &Output::back, this, [this] { say (tr ("The output screen is back")); });
    connect (&output, &Output::key, this, [this] (QKeyEvent* e) { keyPressEvent (e); });
    connect (pads, &Pads::pressed, this, &VjWindow::press);
    connect (pads, &Pads::menuAsked, this, &VjWindow::slotMenu);
    connect (pads, &Pads::moved, this, &VjWindow::moveSlot);
    connect (pads, &Pads::dropped, this, [this] (int i, const QStringList& files)
    {
        if (files.size() == 1) { bank.put (i, files.front()); bank.save(); select (i); }   // un seul : ici, meme si la place est prise
        else openFiles (files, i);
    });

    const auto power = (Engine::Power) std::clamp (QSettings().value ("output/power", 0).toInt(), 0, 2);
    bank.setLargest (Engine::sizeOf (power));
    bank.restore();
    if (const QString f = QSettings().value ("output/panicPicture").toString(); ! f.isEmpty()) engine.setPanicPicture (QImage (f));
    engine.start (power);
    auto* second = new QTimer (this);
    connect (second, &QTimer::timeout, this, [this]
    {
        stats.update();
        cpu->setText (tr ("CPU %1%").arg (qRound (stats.cpuPercent())));
        ram->setText (tr ("RAM %1 GB").arg (stats.appMB() / 1024, 0, 'f', 1));
        ram->setToolTip (tr ("Memory of this app. The computer uses %1 of %2 GB.").arg (stats.memUsedGB(), 0, 'f', 1).arg (stats.memTotalGB(), 0, 'f', 0));
    });
    second->start (1000);
    stats.update();
    resize (1280, 840);
    restoreGeometry (QSettings().value ("window").toByteArray());
    select (0);
    showNames();
    showOutput();
}
VjWindow::~VjWindow()
{
    output.disconnect (this);
    engine.disconnect();
    output.close();
    engine.stop();
}

// ------------------------------------------------------------------------------------------------ ce qu'on voit
QWidget* VjWindow::buildTop()
{
    auto* w = box ("bar");
    w->setFixedHeight (60);
    auto* row = new QHBoxLayout (w);
    row->setContentsMargins (16, 0, 16, 0);
    row->setSpacing (12);
    auto* logo = new QLabel;
    logo->setPixmap (QIcon (":/icons/vjing_small.png").pixmap (36, 36));
    row->addWidget (logo);
    auto* add = button (tr ("Add videos…"));
    connect (add, &QPushButton::clicked, this, [this] { openFiles (chooseFiles (true)); });
    row->addWidget (add);
    row->addStretch (1);
    for (QLabel** l : { &fps, &cpu, &ram }) { *l = label (soft()); row->addWidget (*l); }
    fps->setText ("0 fps");
    fps->setToolTip (tr ("Pictures per second sent to the output"));
    auto* settings = button (tr ("Output settings…"));
    connect (settings, &QPushButton::clicked, this, &VjWindow::outputSettings);
    row->addWidget (settings);
    outButton = button ({}, true);
    outButton->setMinimumWidth (120);
    connect (outButton, &QPushButton::clicked, this, &VjWindow::toggleOutput);
    row->addWidget (outButton);
    panic = button (tr ("Panic"), true);
    panic->setObjectName ("panic");
    panic->setToolTip (tr ("Hides the video at once (Esc). Once more: the video comes back."));
    connect (panic, &QPushButton::clicked, this, &VjWindow::setPanic);
    row->addWidget (panic);
    return w;
}
QWidget* VjWindow::buildViews()
{
    auto* w = new QWidget;
    auto* row = new QHBoxLayout (w);
    row->setContentsMargins (0, 0, 0, 0);
    row->setSpacing (18);
    const auto tag = [] (const char* t, const QColor& c)
    {
        auto* l = label (QString ("background: %1; color: %2; font-weight: 700; border-radius: 4px; padding: 2px 9px;").arg (T::css (c), T::css (T::bar)), t);
        l->setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
        return l;
    };
    const auto column = [row] (std::initializer_list<QWidget*> top, int stretchAt, Preview* view, int share)
    {
        auto* c = new QVBoxLayout;
        c->setSpacing (6);
        auto* line = new QHBoxLayout;
        line->setSpacing (8);
        int k = 0;
        for (QWidget* t : top) { if (k++ == stretchAt) line->addStretch (1); line->addWidget (t); }
        if (stretchAt >= (int) top.size()) line->addStretch (1);
        c->addLayout (line);
        c->addWidget (view, 1);
        row->addLayout (c, share);
    };
    nameA = label();
    nameB = label();
    outInfo = label (soft());
    viewA = new Preview (vj::colorA);
    viewOut = new Preview (T::button);
    viewB = new Preview (vj::colorB);
    column ({ tag ("A", vj::colorA), nameA }, 2, viewA, 26);
    column ({ label ("font-weight: 700;", tr ("Output")), outInfo }, 1, viewOut, 34);
    column ({ nameB, tag ("B", vj::colorB) }, 0, viewB, 26);
    return w;
}
QWidget* VjWindow::buildFader()
{
    auto* w = box ("card");
    auto* row = new QHBoxLayout (w);
    row->setContentsMargins (12, 6, 12, 6);
    row->setSpacing (14);
    cutA = button (tr ("Cut to A"));
    cutA->setObjectName ("cutA");
    cutB = button (tr ("Cut to B"));
    cutB->setObjectName ("cutB");
    fader = new QSlider (Qt::Horizontal);
    fader->setObjectName ("fader");
    fader->setRange (0, 100);
    fader->setMinimumHeight (40);
    fader->setFocusPolicy (Qt::NoFocus);
    fader->setAccessibleName (tr ("Crossfader from A to B"));
    connect (fader, &QSlider::valueChanged, this, [this] (int v) { engine.setFade (v / 100.0); });
    connect (cutA, &QPushButton::clicked, this, [this] { setFade (0); });
    connect (cutB, &QPushButton::clicked, this, [this] { setFade (100); });
    row->addWidget (cutA);
    row->addWidget (fader, 1);
    row->addWidget (cutB);
    return w;
}
QWidget* VjWindow::buildClips()
{
    auto* w = new QWidget;
    auto* col = new QVBoxLayout (w);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (8);
    auto* row = new QHBoxLayout;
    row->setSpacing (8);
    row->addWidget (label ("font-size: 16px; font-weight: 700;", tr ("Clips")));
    row->addStretch (1);
    row->addWidget (label (soft(), tr ("A clip goes to")));
    auto* band = box ("segments");
    auto* line = new QHBoxLayout (band);
    line->setContentsMargins (0, 0, 0, 0);
    line->setSpacing (0);
    targets = new QButtonGroup (this);
    int k = 0;
    for (const QString& name : { tr ("Auto"), QString ("A"), QString ("B") })
    {
        auto* b = button (name, true);
        b->setProperty ("segment", true);
        targets->addButton (b, k++);
        line->addWidget (b);
    }
    targets->button (0)->setChecked (true);
    targets->button (0)->setToolTip (tr ("The layer that shows the least: prepare the clip, then slide to it"));
    row->addWidget (band);
    col->addLayout (row);
    pads = new Pads (bank);
    const bool qwerty = QSettings().value ("keys").toString() == "QWERTY";
    pads->setKeys (qwerty ? kQwerty : kAzerty);
    col->addWidget (pads, 1);
    return w;
}
QWidget* VjWindow::buildClip()
{
    auto* w = box ("card");
    w->setFixedWidth (310);
    auto* col = new QVBoxLayout (w);
    col->setContentsMargins (16, 12, 16, 12);
    col->setSpacing (8);
    selName = label ("font-size: 16px; font-weight: 700;");
    selInfo = label (soft());
    selInfo->setWordWrap (true);
    selInfo->setMinimumHeight (36);
    selInfo->setAlignment (Qt::AlignTop);
    col->addWidget (selName);
    col->addWidget (selInfo);
    const auto two = [col] (QPushButton* a, QPushButton* b)
    {
        auto* r = new QHBoxLayout;
        r->setSpacing (8);
        r->addWidget (a, 1);
        r->addWidget (b, 1);
        col->addLayout (r);
    };
    loop = button (tr ("Loop"), true);
    once = button (tr ("Once"), true);
    once->setToolTip (tr ("Plays once, then keeps its last picture"));
    auto* mode = new QButtonGroup (this);
    mode->addButton (loop);
    mode->addButton (once);
    two (loop, once);
    const auto apply = [this]
    {
        const Slot& s = bank.at (selected);
        for (int l = 0; l < 2; ++l) if (pads->playing[l] == selected) { engine.setClipOptions (s.path, s.loop, s.speed / 100.0); break; }
        bank.save();
    };
    connect (loop, &QPushButton::clicked, this, [this, apply] { bank.setLoop (selected, true); apply(); });
    connect (once, &QPushButton::clicked, this, [this, apply] { bank.setLoop (selected, false); apply(); });
    auto* row = new QHBoxLayout;
    row->setSpacing (10);
    row->addWidget (new QLabel (tr ("Speed")));
    speed = new QSlider (Qt::Horizontal);
    speed->setRange (25, 200);
    speed->setMinimumHeight (24);
    speed->setFocusPolicy (Qt::NoFocus);
    speed->setAccessibleName (tr ("Speed"));
    row->addWidget (speed, 1);
    speedText = new QLabel ("100%");
    speedText->setFixedWidth (48);
    speedText->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget (speedText);
    col->addLayout (row);
    connect (speed, &QSlider::valueChanged, this, [this, apply] (int v)
    {
        if (std::abs (v - 100) <= 3 && v != 100) { speed->setValue (100); return; }      // facile de revenir a 100
        bank.setSpeed (selected, v);
        apply();
    });
    replace = button (tr ("Choose…"));
    removeButton = button (tr ("Remove"));
    two (replace, removeButton);
    connect (replace, &QPushButton::clicked, this, [this]
    {
        const int i = selected;
        if (const auto l = chooseFiles (false); ! l.isEmpty()) { bank.put (i, l.front(), bank.at (i).loop, bank.at (i).speed); bank.save(); }
    });
    connect (removeButton, &QPushButton::clicked, this, [this] { removeSlot (selected); });
    col->addStretch (1);
    auto* keys = label (soft());
    keys->setText (tr ("<b>Letters</b> play a clip<br><b>← →</b> move the crossfader<br><b>Esc</b> panic, and back"));
    col->addWidget (keys);
    return w;
}
void VjWindow::buildMenus()
{
    const auto add = [this] (QMenu* m, const QString& text, const QKeySequence& key, std::function<void()> f)
    {
        auto* a = m->addAction (text);
        a->setShortcut (key);
        connect (a, &QAction::triggered, this, std::move (f));
        return a;
    };
    auto* file = menuBar()->addMenu (tr ("File"));
    add (file, tr ("Add videos…"), QKeySequence::Open, [this] { openFiles (chooseFiles (true)); });
    add (file, tr ("Look for missing videos"), {}, [this] { bank.retryMissing(); });
    file->addSeparator();
    add (file, tr ("Remove all the clips…"), {}, [this]
    {
        if (! ask (tr ("Remove all the clips from the 16 places? The files stay on the disk."), tr ("Remove"))) return;
        for (int i = 0; i < Bank::kSlots; ++i) bank.clear (i);
        pads->setPlaying (-1, -1);
        bank.save();
    });
    add (file, tr ("Quit"), QKeySequence::Quit, [this] { close(); })->setMenuRole (QAction::QuitRole);
    auto* out = menuBar()->addMenu (tr ("Output"));
    add (out, tr ("Turn the output on or off"), QKeySequence ("Ctrl+Return"), [this] { toggleOutput(); });
    add (out, tr ("Output settings…"), QKeySequence ("Ctrl+Shift+O"), [this] { outputSettings(); });
    add (out, tr ("Panic, and back"), {}, [this] { setPanic (! panic->isChecked()); });
    auto* view = menuBar()->addMenu (tr ("Keyboard"));
    auto* group = new QActionGroup (this);
    for (const char* name : { "AZERTY", "QWERTY" })
    {
        const bool qwerty = QString (name) == "QWERTY";
        auto* a = add (view, name, {}, [this, qwerty, name] { QSettings().setValue ("keys", name); pads->setKeys (qwerty ? kQwerty : kAzerty); });
        a->setCheckable (true);
        a->setActionGroup (group);
        a->setChecked (qwerty == (QSettings().value ("keys").toString() == "QWERTY"));
    }
    auto* help = menuBar()->addMenu (tr ("Help"));
    add (help, tr ("About Fuzzy VJing Player"), {}, [this]
    {
        QMessageBox m (QMessageBox::NoIcon, tr ("About"), tr ("<b>Fuzzy VJing Player %1</b> (%2, %3)<br><br>Fuzzy Turtle Software<br>fuzzyturtlesoftware@gmail.com<br><br>"
                       "Free software, GPLv3. Made with Qt and FFmpeg.<br>Drawing: %4").arg (vjVersion(), vjVersionName(), vjVersionDate(), engine.backend()), QMessageBox::Ok, this);
        m.exec();
    })->setMenuRole (QAction::AboutRole);
}

// ------------------------------------------------------------------------------------------------ jouer
int VjWindow::layerFor (Target t) const
{
    if (t != Auto) return t == ToA ? 0 : 1;
    const int seen = fader->value() < 50 ? 0 : 1;
    return engine.hasClip (seen) ? 1 - seen : seen;   // le tout premier clip doit se voir
}
void VjWindow::press (int i)
{
    if (i < 0 || i >= Bank::kSlots) return;
    select (i);
    const Slot& s = bank.at (i);
    if (s.state != Slot::Ready)
    {
        // Jamais de fenetre qui s'ouvre toute seule pendant le jeu : on le dit seulement
        say (s.state == Slot::Empty ? tr ("This place is empty: drop a video on it, or use Choose…") : s.state == Slot::Loading ? tr ("%1 is still loading").arg (s.name) : tr ("%1: %2").arg (s.name, s.error), s.state != Slot::Empty);
        return;
    }
    const int l = layerFor ((Target) targets->checkedId());
    engine.play (l, s.clip, s.loop, s.speed / 100.0);
    int now[2] { pads->playing[0], pads->playing[1] };
    now[l] = i;
    shownName[l] = s.name;
    pads->setPlaying (now[0], now[1]);
    showNames();
}
void VjWindow::setFade (int percent) { fader->setValue (std::clamp (percent, 0, 100)); }
void VjWindow::setPanic (bool on)
{
    engine.setPanic (on);
    panic->setChecked (on);
    panic->setText (on ? tr ("Back to video") : tr ("Panic"));
    showOutput();
}
void VjWindow::toggleOutput()
{
    if (output.isOpen() || output.isWaiting()) output.close();
    else if (QString error; ! output.open (error)) say (error, true);
    showOutput();
}
int VjWindow::slotOfKey (const QKeyEvent* e)
{
    // D'apres la place de la touche, pas la lettre : bon en AZERTY comme en QWERTY, avec ou sans verrouillage des majuscules
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::KeypadModifier)) return -1;
#if defined(__APPLE__)
    static const int codes[16] { 6, 7, 8, 9, 0, 1, 2, 3, 12, 13, 14, 15, 18, 19, 20, 21 };
    const int code = (int) e->nativeVirtualKey();
    if (code == 0 && e->text().isEmpty()) return -1;
#else
    static const int codes[16] { 52, 53, 54, 55, 38, 39, 40, 41, 24, 25, 26, 27, 10, 11, 12, 13 };
    const int code = (int) e->nativeScanCode();
#endif
    for (int i = 0; i < 16; ++i) if (codes[i] == code) return i;
    return -1;
}
void VjWindow::keyPressEvent (QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) { if (! e->isAutoRepeat()) setPanic (! panic->isChecked()); return; }
    const bool plain = ! (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    if (plain && e->key() == Qt::Key_Left) return setFade (fader->value() - 5);
    if (plain && e->key() == Qt::Key_Right) return setFade (fader->value() + 5);
    if (const int i = slotOfKey (e); i >= 0) { if (! e->isAutoRepeat()) press (i); return; }
    QMainWindow::keyPressEvent (e);
}

// ------------------------------------------------------------------------------------------------ ranger
void VjWindow::openFiles (const QStringList& files, int from)
{
    if (files.isEmpty()) return;
    int wanted = 0;
    for (const QString& f : files) wanted += Bank::isVideo (f) ? 1 : 0;
    const int n = bank.add (files, from);
    bank.save();
    if (wanted == 0) say (tr ("No video there"), true);
    else if (n < wanted) say (tr ("%1 added. The 16 places are full.").arg (n), true);
    else say (n == 1 ? tr ("1 video added") : tr ("%1 videos added").arg (n));
}
void VjWindow::removeSlot (int i)
{
    bank.clear (i);                                   // s'il joue, la couche continue jusqu'au prochain clip
    pads->setPlaying (pads->playing[0] == i ? -1 : pads->playing[0], pads->playing[1] == i ? -1 : pads->playing[1]);
    bank.save();
}
void VjWindow::moveSlot (int a, int b)
{
    if (a == b || a < 0 || b < 0 || a >= Bank::kSlots || b >= Bank::kSlots) return;
    bank.swap (a, b);
    const auto to = [a, b] (int i) { return i == a ? b : i == b ? a : i; };
    pads->setPlaying (to (pads->playing[0]), to (pads->playing[1]));
    bank.save();
    select (b);
}
void VjWindow::select (int i) { selected = i; pads->setSelected (i); showClip(); }
void VjWindow::slotMenu (int i, QPoint at)
{
    select (i);
    QMenu m (this);
    connect (m.addAction (bank.at (i).state == Slot::Empty ? tr ("Choose a video…") : tr ("Replace…")), &QAction::triggered, replace, &QPushButton::click);
    auto* r = m.addAction (tr ("Remove"));
    r->setEnabled (bank.at (i).state != Slot::Empty);
    connect (r, &QAction::triggered, this, [this, i] { removeSlot (i); });
    m.exec (at);
}
void VjWindow::outputSettings()
{
    if (dialog == nullptr)
    {
        dialog = new OutputDialog (output, engine, this);
        connect (dialog, &OutputDialog::powerChosen, this, [this] (int p) { engine.setPower ((Engine::Power) p); bank.setLargest (Engine::sizeOf ((Engine::Power) p)); });
    }
    dialog->show();                                   // pas modale : on peut continuer a jouer
    dialog->raise();
    dialog->activateWindow();
}

// ------------------------------------------------------------------------------------------------ dire
void VjWindow::showClip()
{
    if (selected < 0) return;
    const Slot& s = bank.at (selected);
    const bool there = s.state != Slot::Empty;
    selName->setText (there ? selName->fontMetrics().elidedText (s.name, Qt::ElideRight, 270) : tr ("Empty place"));
    QString info;
    if (s.clip)
    {
        const auto& i = s.clip->info;
        const bool still = s.clip->complete && s.clip->first.size() == 1;
        info = tr ("%1 × %2").arg (i.width).arg (i.height) + (still ? tr (", picture") : tr (", %1 fps, %2").arg (qRound (i.fps * 100) / 100.0).arg (clock (i.length)))
             + "\n" + i.codec + (i.hardware ? tr (", decoded by the chip") : QString());
    }
    else if (there) info = s.state == Slot::Loading ? tr ("Loading…") : s.error;
    else info = tr ("Drop a video here");
    selInfo->setText (info);
    for (QWidget* w : std::initializer_list<QWidget*> { loop, once, speed, removeButton }) w->setEnabled (there);
    replace->setText (there ? tr ("Replace…") : tr ("Choose…"));
    (s.loop ? loop : once)->setChecked (true);
    const QSignalBlocker quiet (speed);
    speed->setValue (s.speed);
    speedText->setText (QString ("%1%").arg (s.speed));
}
void VjWindow::showNames()
{
    int l = 0;
    for (QLabel* n : { nameA, nameB })
    {
        const QString t = shownName[l++];
        n->setText (t.isEmpty() ? tr ("No clip") : n->fontMetrics().elidedText (t, Qt::ElideRight, 200));
        n->setToolTip (t);
        n->setStyleSheet (t.isEmpty() ? soft() : QString());
    }
}
void VjWindow::showOutput()
{
    const bool on = output.isOpen() || output.isWaiting();
    outButton->setChecked (on);
    outButton->setText (output.isWaiting() ? tr ("Unplugged") : on ? tr ("Output on") : tr ("Start output"));
    outInfo->setText (panic->isChecked() ? tr ("Panic") : output.description());
    viewOut->setLine (panic->isChecked() || output.isWaiting() ? vj::panicLine : on ? T::orange : T::buttonOver);
}
void VjWindow::say (const QString& text, bool warning)
{
    message->setStyleSheet (warning ? QString ("color: %1; font-size: 13px; font-weight: 600;").arg (T::css (vj::panicLine)) : soft());
    message->setText (text);
    messageTimer->start (warning ? 8000 : 4000);
}
void VjWindow::changeEvent (QEvent* e)
{
    if (e->type() == QEvent::ActivationChange && isActiveWindow()) bank.retryMissing();
    QMainWindow::changeEvent (e);
}
void VjWindow::closeEvent (QCloseEvent* e)
{
    if (output.isOpen() && ! ask (tr ("The output is on: the screen will go dark. Quit?"), tr ("Quit"))) { e->ignore(); return; }
    QSettings().setValue ("window", saveGeometry());
    bank.save();
    output.close();
    if (dialog != nullptr) dialog->close();
    e->accept();
}
