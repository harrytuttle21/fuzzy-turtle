// Fuzzy VJing Player — voir vj_window.h. Licence : GPLv3.
#include "vj_window.h"
#include "effect_names.h"
#include "optimize.h"
#include "output_dialog.h"
#include "project.h"
#include "shape_panel.h"
#include "title_panel.h"
#include "style.h"
#include "version.h"
#include "views.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QFontComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QAbstractItemView>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTabBar>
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
using Look = std::function<QString()>;                // un style qui se refait quand le theme change
static QLabel* label (const Look& style, const QString& text = {})
{
    auto* l = new QLabel (text);
    T::dress (l, style);
    return l;
}
static QLabel* label (const char* style = "", const QString& text = {})      // sans couleur
{
    auto* l = new QLabel (text);
    l->setStyleSheet (style);
    return l;
}
static Look soft (int px = 13) { return [px] { return QString ("color: %1; font-size: %2px;").arg (T::css (T::soft)).arg (px); }; }
static Look warning (int px, int weight) { return [=] { return QString ("color: %1; font-size: %2px; font-weight: %3;").arg (T::css (T::alert)).arg (px).arg (weight); }; }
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

// Une copie de videos en cours
struct VjWindow::Copying
{
    project::Copy work;
    std::thread thread;
    std::atomic<bool> finished { false };
    ~Copying() { work.stop = true; if (thread.joinable()) thread.join(); }
};
// Les copies HAP en cours : une a la fois
struct VjWindow::Optimizing
{
    struct One { QString path, name, to; };
    std::vector<One> list;
    size_t now = 0;
    int made = 0;
    QStringList wrong;
    std::unique_ptr<optimize::Job> job;
    std::thread thread;
    std::atomic<bool> finished { false };
    bool cancelled = false;
    ~Optimizing() { if (job) job->stop = true; if (thread.joinable()) thread.join(); }
};
static const char* const kBlendNames[Engine::kBlends] { "mix", "add", "screen", "multiply", "difference" };

VjWindow::VjWindow() : output (engine, this)
{
    setWindowTitle ("Fuzzy VJing Player");
    setMinimumSize (1080, 720);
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

    choose = [this] (const QString& text, const QStringList& names)
    {
        QMessageBox m (QMessageBox::Question, windowTitle(), text, QMessageBox::NoButton, this);
        QList<QPushButton*> l;
        for (int i = 0; i < names.size(); ++i) l << m.addButton (names[i], i == 0 ? QMessageBox::AcceptRole : i + 1 == names.size() ? QMessageBox::RejectRole : QMessageBox::DestructiveRole);
        m.setDefaultButton (l.front());
        m.setEscapeButton (l.back());
        m.exec();
        return (int) l.indexOf (static_cast<QPushButton*> (m.clickedButton()));
    };
    askName = [this] (const QString& title, const QString& was)
    {
        bool ok = false;
        const QString n = QInputDialog::getText (this, title, tr ("Name"), QLineEdit::Normal, was, &ok);
        return ok ? n.trimmed() : QString();
    };
    const auto place = []
    {
        const QString last = QSettings().value ("projectPlace").toString();
        return QFileInfo (last).isDir() ? last : QStandardPaths::writableLocation (QStandardPaths::MoviesLocation);
    };
    askOpen = [this, place] { return QFileDialog::getExistingDirectory (this, tr ("Open a project (a folder NAME.fuzzy)"), place()); };
    askSave = [this, place] (const QString& name)
    {
        return QFileDialog::getSaveFileName (this, tr ("Save the project"), place() + "/" + name, tr ("Fuzzy project (*.fuzzy)"), nullptr, QFileDialog::DontConfirmOverwrite);
    };

    theme = T::choiceFrom (QSettings().value ("theme").toString());
    T::tellSystem (theme);
    T::wear (T::lookOf (theme), vj::style);
    auto* page = new QWidget;
    page->setObjectName ("page");
    auto* col = new QVBoxLayout (page);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (0);
    col->addWidget (buildTop());
    auto* inside = parts = new QVBoxLayout;
    inside->setContentsMargins (16, 12, 16, 8);
    inside->setSpacing (12);
    inside->addWidget (buildViews(), 5);
    inside->addWidget (buildFader());
    auto* low = new QHBoxLayout;
    low->setSpacing (16);
    low->addWidget (buildClips(), 1);
    low->addWidget (buildClip());
    inside->addLayout (low, 6);
    buildMidi (inside);
    message = label (soft());
    message->setMinimumHeight (20);
    message->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer = new QWidget;
    auto* foot = new QHBoxLayout (footer);
    foot->setContentsMargins (0, 0, 0, 0);
    foot->setSpacing (10);
    foot->addWidget (message, 1);
    jobText = label (soft());
    foot->addWidget (jobText);
    jobBar = new QProgressBar;
    jobBar->setRange (0, 1000);
    jobBar->setTextVisible (false);
    jobBar->setFixedSize (160, 8);
    foot->addWidget (jobBar);
    jobCancel = button (tr ("Cancel"));
    jobCancel->setObjectName ("small");
    connect (jobCancel, &QPushButton::clicked, this, &VjWindow::cancelOptimizing);
    foot->addWidget (jobCancel);
    for (QWidget* w : std::initializer_list<QWidget*> { jobText, jobBar, jobCancel }) w->hide();
    inside->addWidget (footer);
    col->addLayout (inside, 1);
    setCentralWidget (page);
    buildMenus();
    buildLive();
    showLearning();
    messageTimer = new QTimer (this);
    messageTimer->setSingleShot (true);
    connect (messageTimer, &QTimer::timeout, message, &QLabel::clear);

    connect (&engine, &Engine::previews, this, [this] (const QImage& a, const QImage& b, const QImage& o) 
    {
        viewA->show (a);
        viewB->show (b);
        viewOut->show (o);
        if (const bool lit = engine.pulse() > 0.35; lit != litBeat || beatLight->styleSheet().isEmpty())
        {
            litBeat = lit;
            T::dress (beatLight, [lit] { return QString ("background: %1; border-radius: 7px;").arg (T::css (lit ? T::orange : T::button)); });
        }
        showClock();
    });
    connect (&engine, &Engine::measured, this, [this] (double f, bool lateA, bool lateB, bool failedA, bool failedB)
    {
        fps->setText (tr ("%1 fps").arg (qRound (f)));
        T::dress (fps, f < 0.85 * engine.wanted() ? warning (12, 700) : soft (12));
        if (! endurance.isRunning()) fps->setToolTip (output.isOpen() ? tr ("Pictures per second sent to the output") : tr ("Pictures per second. The output is off: 30 are enough for the previews"));
        const bool late[2] { lateA, lateB }, broken[2] { failedA, failedB };
        bool newLate = false, newBroken = false;
        for (int i = 0; i < 2; ++i)
        {
            newLate |= late[i] && ! layerLate[i];
            newBroken |= broken[i] && ! layerFailed[i];
            layerLate[i] = late[i];
            layerFailed[i] = broken[i];
        }
        testSecond (f, lateA || lateB);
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
    connect (&bank, &Bank::banksChanged, this, [this] { showTabs(); showPlaying(); showClip(); });
    connect (&bank, &Bank::touched, this, &VjWindow::touch);
    connect (&bank, &Bank::touched, this, [this] { for (int k = 0; k < 2; ++k) if (topId[k] != 0 && ! bank.has (topId[k])) { lower (k); showTop(); } });       // sa place n'est plus la : plus rien pour l'enlever
    connect (&bank, &Bank::loaded, this, [this] (int id)
    {
        if (id != pendingId) return;                  // touche appuyee pendant son chargement : il part des qu'il est pret
        pendingId = 0;
        const int i = bank.find (id);
        if (i < 0 || bank.at (i).state != Slot::Ready) return;
        if (bank.at (i).camera) playCamera (i, pendingLayer); else launch (i, pendingLayer);
    });
    connect (&bank, &Bank::foundAgain, this, [this] { say (tr ("%n video(s) had moved: found again").replace ("%n", QString::number (++found))); });
    jobTimer = new QTimer (this);
    jobTimer->setInterval (100);
    connect (jobTimer, &QTimer::timeout, this, &VjWindow::followVideo);
    sessionTimer = new QTimer (this);
    sessionTimer->setSingleShot (true);
    sessionTimer->setInterval (1000);
    connect (sessionTimer, &QTimer::timeout, this, &VjWindow::writeSession);
    connect (&output, &Output::changed, this, &VjWindow::showOutput);
    connect (&output, &Output::lost, this, [this] { say (tr ("The output screen was unplugged. The video goes on here."), true); });
    connect (&output, &Output::back, this, [this] { say (tr ("The output screen is back")); });
    connect (&output, &Output::key, this, [this] (QKeyEvent* e) { keyPressEvent (e); });
    connect (pads, &Pads::pressed, this, [this] (int i) { titles->line->clearFocus(); press (i); });       // un clic ailleurs : fini d'ecrire
    connect (pads, &Pads::menuAsked, this, &VjWindow::slotMenu);
    connect (pads, &Pads::moved, this, &VjWindow::moveSlot);
    connect (pads, &Pads::dropped, this, [this] (int i, const QStringList& files)
    {
        if (files.size() == 1) { bank.put (i, files.front()); select (i); }   // un seul : ici, meme si la place est prise
        else openFiles (files, i);
    });

    const auto power = (Engine::Power) std::clamp (QSettings().value ("output/power", 0).toInt(), 0, 2);
    bank.setLargest (Engine::sizeOf (power));
    cameras.setLargest (Engine::sizeOf (power));
    buildCameras();
    bank.setBudget (power == Engine::Share ? 500 : 1000);
    // La ou on en etait, enregistre ou non. La 0.2 gardait une seule banque dans les reglages : reprise la premiere fois
    {
        QJsonObject was;
        QString from;
        bool unsaved = false;
        saved = state();
        if (project::readSession (was, from, unsaved))
        {
            QJsonObject onDisk;
            const bool there = ! from.isEmpty() && project::load (from, onDisk).isEmpty();
            folder = from;
            if (there) { bank.setSearch (project::nearby (folder)); apply (onDisk); saved = state(); }
            if (! there || unsaved) apply (was);
            if (! there && ! folder.isEmpty()) { if (unsaved) saved = {}; else saved = state(); }
        }
        else
        {
            QSettings q;
            QJsonArray list;
            const int n = std::min (Bank::kSlots, q.beginReadArray ("bank"));
            for (int i = 0; i < n; ++i)
            {
                q.setArrayIndex (i);
                if (const QString path = q.value ("path").toString(); ! path.isEmpty())
                    list.append (QJsonObject { { "slot", i + 1 }, { "path", path }, { "loop", q.value ("loop", true).toBool() }, { "speed", q.value ("speed", 100).toInt() } });
            }
            q.endArray();
            if (! list.isEmpty()) bank.fromJson ({ QJsonObject { { "name", tr ("Bank 1") }, { "slots", list } } }, 0);
        }
    }
    bool panicLost = false;
    engine.setPanicPicture (OutputDialog::panicPicture (panicLost));
    engine.start (power);
    midiIn.onClock = [this] (const QString& device, int status, int position) { engine.midiClock (device, status, position, beat::now()); };
    midiIn.start();
    auto* second = new QTimer (this);
    connect (second, &QTimer::timeout, this, [this]
    {
        stats.update();
        cpu->setText (tr ("CPU %1%").arg (qRound (stats.cpuPercent())));
        ram->setText (tr ("RAM %1 GB").arg (stats.appMB() / 1024, 0, 'f', 1));
        keepCameras();
        ram->setToolTip (tr ("Memory of this app. The computer uses %1 of %2 GB.").arg (stats.memUsedGB(), 0, 'f', 1).arg (stats.memTotalGB(), 0, 'f', 0));
    });
    second->start (1000);
    stats.update();
    resize (1280, 840);
    restoreGeometry (QSettings().value ("window").toByteArray());
    select (0);
    showNames();
    showOutput();
    showTabs();
    showTitle();
    if (QSettings().value ("midi/clock", false).toBool()) { clockButton->setChecked (true); engine.setSource (onLink() ? Engine::Net : Engine::Midi); }
    sources->actions()[! isFollowing() ? 0 : onLink() ? 2 : 1]->setChecked (true);
    showClock();
    T::follow (this, [this] { return theme; }, [this] { wearTheme(); });
    if (panicLost) say (tr ("The picture of Panic cannot be found: Panic shows black"), true);
}
VjWindow::~VjWindow()
{
    midiIn.disconnect();
    maschine.disconnect();
    copying.reset();
    optimizing.reset();
    bank.disconnect (this);
    output.disconnect (this);
    engine.disconnect();
    output.close();
    engine.stop();
}

void VjWindow::setTheme (T::Choice c)
{
    theme = c;
    QSettings().setValue ("theme", T::choiceName (c));
    for (QAction* a : themeActions->actions()) a->setChecked (a->data().toString() == T::choiceName (c));
    T::tellSystem (c);
    wearTheme();
}
void VjWindow::wearTheme()                            // la fenetre seulement : l'image a son propre fil et ne connait pas les themes
{
    T::wear (T::lookOf (theme), vj::style);
    viewA->setLine (vj::lineA());
    viewB->setLine (vj::lineB());
    showOutput();
}

// ------------------------------------------------------------------------------------------------ ce qu'on voit
QWidget* VjWindow::buildTop()
{
    auto* w = topBar = box ("bar");
    w->setFixedHeight (60);
    auto* row = new QHBoxLayout (w);
    row->setContentsMargins (16, 0, 16, 0);
    row->setSpacing (12);
    auto* logo = new QLabel;
    logo->setPixmap (QIcon (":/icons/vjing_small.png").pixmap (36, 36));
    row->addWidget (logo);
    // Le tempo : le point s'allume sur le temps
    beatLight = new QLabel;
    beatLight->setFixedSize (14, 14);
    row->addWidget (beatLight);
    tempo = new QDoubleSpinBox;
    tempo->setRange (beat::kSlowest, beat::kFastest);
    tempo->setDecimals (1);
    tempo->setLocale (QLocale::c());
    tempo->setButtonSymbols (QAbstractSpinBox::NoButtons);
    tempo->setFixedSize (84, 40);
    tempo->setFocusPolicy (Qt::ClickFocus);
    tempo->setAccessibleName (tr ("Tempo"));
    tempo->setValue (std::clamp (QSettings().value ("tempo", 120.0).toDouble(), beat::kSlowest, beat::kFastest));
    tempo->installEventFilter (this);
    engine.setTempo (tempo->value());
    ownTempo = tempo->value();
    connect (tempo, &QDoubleSpinBox::valueChanged, this, [this] (double v) { ownTempo = v; engine.setTempo (v); QSettings().setValue ("tempo", v); showStrobe(); touch(); });
    row->addWidget (tempo);
    row->addWidget (label (soft(), "BPM"));
    tap = button (tr ("Tap"));
    tap->setToolTip (tr ("Tap on the beat, three times or more (key T). One tap puts the beat back in place."));
    connect (tap, &QPushButton::pressed, this, &VjWindow::tapTempo);
    row->addWidget (tap);
    clockButton = button (tr ("Clock"), true);
    clockButton->setToolTip (tr ("Follows the tempo of DAW Pulses, or of any MIDI device checked in the MIDI settings (MIDI Clock), or of the apps that use Ableton Link.\nRight-click to choose."));
    clockButton->setContextMenuPolicy (Qt::CustomContextMenu);
    connect (clockButton, &QWidget::customContextMenuRequested, this, [this] (QPoint p) { sourceMenu->popup (clockButton->mapToGlobal (p)); });
    connect (clockButton, &QPushButton::clicked, this, &VjWindow::setFollow);
    row->addWidget (clockButton);
    row->addStretch (1);
    // Deux lignes par colonne : la petite fenetre n'a pas la place de tout mettre a la suite
    const auto pair = [&] (QLabel*& above, QLabel*& below)
    {
        auto* col = new QVBoxLayout;
        col->setSpacing (2);
        col->addStretch (1);
        for (QLabel** l : { &above, &below }) { *l = label (soft (12)); col->addWidget (*l); }
        col->addStretch (1);
        row->addLayout (col);
    };
    pair (maschineText, fps);
    pair (cpu, ram);
    maschineText->hide();
    fps->setText ("0 fps");
    fps->setToolTip (tr ("Pictures per second sent to the output"));
    auto* more = button (tr ("Output settings…"));
    connect (more, &QPushButton::clicked, this, &VjWindow::outputSettings);
    row->addWidget (more);
    settings << more;
    live = button (tr ("Live"), true);
    live->setToolTip (tr ("For the stage: hides the settings, makes the controls bigger, locks what could break the show"));
    connect (live, &QPushButton::clicked, this, &VjWindow::setLive);
    row->addWidget (live);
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
        auto* l = label ([c] { return QString ("background: %1; color: %2; font-weight: 700; border-radius: 4px; padding: 2px 9px;").arg (T::css (c), T::css (T::onOrange)); }, t);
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
    viewA = new Preview (vj::lineA());
    viewOut = new Preview (T::button);
    viewB = new Preview (vj::lineB());
    for (int l = 0; l < 2; ++l)
    {
        Preview* v = l == 0 ? viewA : viewB;
        v->setToolTip (tr ("Right-click: take the video off this layer"));
        v->setContextMenuPolicy (Qt::CustomContextMenu);
        connect (v, &QWidget::customContextMenuRequested, this, [this, v, l] (QPoint p)
        {
            QMenu m (this);
            auto* a = m.addAction (tr ("Take the video off %1").arg (l == 0 ? "A" : "B"));
            a->setEnabled (playingId[l] != 0);
            connect (a, &QAction::triggered, this, [this, l] { emptyLayer (l); });
            m.exec (v->mapToGlobal (p));
        });
    }
    topButton = button (QString::fromUtf8 ("×"));                        // pose sur l'apercu : rien ne bouge quand il apparait
    topButton->setObjectName ("topOff");
    topButton->setToolTip (tr ("Removes the shape and the text from the output (Backspace)"));
    connect (topButton, &QPushButton::clicked, this, &VjWindow::topOff);
    viewOut->setCorner (topButton);
    topButton->hide();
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

    const auto list = [this] (std::initializer_list<QString> items, const QString& name)
    {
        auto* c = new QComboBox;
        for (const QString& i : items) c->addItem (i);
        c->setFocusPolicy (Qt::NoFocus);
        c->setMinimumHeight (40);
        c->setSizeAdjustPolicy (QComboBox::AdjustToContents);
        c->setAccessibleName (name);
        c->view()->installEventFilter (this);         // Echap = Panic, meme liste ouverte
        return c;
    };
    row->addWidget (label (soft(), tr ("Blend")));
    blend = list ({ tr ("Mix"), tr ("Add"), tr ("Screen"), tr ("Multiply"), tr ("Difference") }, tr ("Blend"));
    blend->setToolTip (tr ("How A and B combine: strongest with the crossfader in the middle"));
    connect (blend, &QComboBox::currentIndexChanged, this, [this] (int i) { engine.setBlend ((Engine::Blend) i); touch(); });
    row->addWidget (blend);
    strobe = button (tr ("Strobe"), true);
    strobe->setToolTip (tr ("White flashes over the whole output, on the beat, never more than 3 per second.\nWarn the audience: flashes can trigger seizures in photosensitive people."));
    connect (strobe, &QPushButton::clicked, this, &VjWindow::setStrobe);
    row->addWidget (strobe);
    strobeEvery = list ({ tr ("Every beat"), tr ("Every 2 beats"), tr ("Every bar") }, tr ("Strobe rate"));
    connect (strobeEvery, &QComboBox::currentIndexChanged, this, [this] { showStrobe(); touch(); });
    row->addWidget (strobeEvery);
    strobeInfo = label (soft (12));
    strobeInfo->setFixedWidth (92);
    row->addWidget (strobeInfo);
    showStrobe();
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
    struct Banks : QTabBar                       // Qt garde 107 points au moins, meme pour un seul onglet : un trou avant le « + »
    {
        QSize minimumSizeHint() const override { const QSize s = QTabBar::minimumSizeHint(); return { std::min (s.width(), sizeHint().width()), s.height() }; }
    };
    tabs = new Banks;
    tabs->setObjectName ("banks");
    tabs->setFocusPolicy (Qt::NoFocus);
    tabs->setDrawBase (false);
    tabs->setExpanding (false);
    tabs->setUsesScrollButtons (true);
    tabs->setElideMode (Qt::ElideNone);          // jamais « Ba... » : des fleches s'il y en a trop
    tabs->setSizePolicy (QSizePolicy::Maximum, QSizePolicy::Fixed);
    tabs->setToolTip (tr ("Up and down arrows: previous and next bank. Double-click: rename. Right-click: more."));
    tabs->setContextMenuPolicy (Qt::CustomContextMenu);
    connect (tabs, &QTabBar::currentChanged, this, &VjWindow::showBank);
    connect (tabs, &QTabBar::tabBarDoubleClicked, this, [this] (int b) { if (b >= 0) renameBank (b); });
    connect (tabs, &QTabBar::customContextMenuRequested, this, [this] (QPoint at)
    {
        const int b = tabs->tabAt (at);
        if (b < 0 || locked()) return;
        QMenu m (this);
        connect (m.addAction (tr ("Rename…")), &QAction::triggered, this, [this, b] { renameBank (b); });
        auto* fast = m.addAction (tr ("Optimize for live…"));
        fast->setEnabled (b == bank.current() && ! bank.isEmpty (b));
        connect (fast, &QAction::triggered, this, &VjWindow::optimizeBank);
        auto* gone = m.addAction (tr ("Remove this bank"));
        gone->setEnabled (bank.count() > 1);
        connect (gone, &QAction::triggered, this, [this, b] { removeBank (b); });
        m.exec (tabs->mapToGlobal (at));
    });
    row->addWidget (tabs, 100);
    auto* more = button ("+");
    more->setObjectName ("more");
    more->setToolTip (tr ("Add a bank"));
    more->setAccessibleName (tr ("Add a bank"));
    connect (more, &QPushButton::clicked, this, [this] { if (const int b = bank.addBank(); b >= 0) showBank (b); else say (tr ("16 banks at most"), true); });
    row->addWidget (more);
    settings << more;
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
    w->setFixedWidth (400);
    auto* whole = new QVBoxLayout (w);
    whole->setContentsMargins (16, 10, 16, 10);
    whole->setSpacing (6);
    clipCard = new QWidget;                           // le clip choisi, en haut : cache en mode Live
    whole->addWidget (buildShape());
    auto* col = new QVBoxLayout (clipCard);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (6);
    whole->addWidget (clipCard);
    selName = label ("font-size: 16px; font-weight: 700;");
    selInfo = label (soft());
    selInfo->setWordWrap (true);
    selInfo->setMinimumHeight (34);
    selInfo->setAlignment (Qt::AlignTop);
    auto* head = new QHBoxLayout;
    head->setSpacing (8);
    auto* words = new QVBoxLayout;
    words->setSpacing (2);
    words->addWidget (selName);
    words->addWidget (selInfo);
    head->addLayout (words, 1);
    col->addLayout (head);
    loop = button (tr ("Loop"), true);
    once = button (tr ("Once"), true);
    once->setToolTip (tr ("Plays once, then keeps its last picture"));
    auto* mode = new QButtonGroup (this);
    mode->addButton (loop);
    mode->addButton (once);
    head->addWidget (loop);
    head->addWidget (once);
    connect (loop, &QPushButton::clicked, this, [this] { bank.setLoop (selected, true); sendOptions(); });
    connect (once, &QPushButton::clicked, this, [this] { bank.setLoop (selected, false); sendOptions(); });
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
    reverse = button (tr ("Reverse"), true);
    reverse->setObjectName ("small");
    reverse->setToolTip (tr ("Plays backwards, from the picture you see. Needs a copy optimized for live."));
    connect (reverse, &QPushButton::clicked, this, &VjWindow::setReverse);
    row->addWidget (reverse);
    col->addLayout (row);
    connect (speed, &QSlider::valueChanged, this, [this] (int v)
    {
        if (std::abs (v - 100) <= 3 && v != 100) { speed->setValue (100); return; }      // facile de revenir a 100
        bank.setSpeed (selected, v);
        sendOptions();
    });
    auto* rule = new QWidget;
    rule->setFixedHeight (1);
    T::dress (rule, [] { return QString ("background: %1;").arg (T::css (T::buttonOver)); });
    col->addWidget (rule);
    fxBox = new QWidget;
    col = new QVBoxLayout (fxBox);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (6);
    whole->addWidget (fxBox);
    whole->addWidget (shapes);
    whole->addWidget (titles);
    titles->font->view()->installEventFilter (this);
    auto* line = new QHBoxLayout;
    line->setSpacing (8);
    line->addWidget (label ("font-size: 15px; font-weight: 700;", tr ("Effects")), 1);
    fxLayer = new QButtonGroup (this);
    for (const char* n : { "A", "B" })
    {
        auto* b = button (n, true);
        b->setObjectName (QString ("fx") + n);
        fxLayer->addButton (b, n[0] - 'A');
        line->addWidget (b);
    }
    auto* band = box ("segments");                    // les deux pages d'effets
    auto* two = new QHBoxLayout (band);
    two->setContentsMargins (0, 0, 0, 0);
    two->setSpacing (0);
    fxPage = new QButtonGroup (this);
    for (int p = 0; p < 2; ++p)
    {
        auto* b = button (p == 0 ? "1-6" : "7-12", true);
        b->setObjectName ("page");
        b->setToolTip (tr ("Effects %1. An orange dot: one of them is on.").arg (b->text()));
        fxPage->addButton (b, p);
        two->addWidget (b);
        pageDot[p] = new QLabel (b);
        pageDot[p]->setFixedSize (8, 8);
        pageDot[p]->setAttribute (Qt::WA_TransparentForMouseEvents);
        T::dress (pageDot[p], [] { return QString ("background: %1; border-radius: 4px;").arg (T::css (T::orange)); });
        pageDot[p]->hide();
        auto* corner = new QHBoxLayout (b);           // en haut a droite, quelle que soit la taille du bouton
        corner->setContentsMargins (0, 4, 4, 0);
        corner->addWidget (pageDot[p], 0, Qt::AlignTop | Qt::AlignRight);
    }
    line->addWidget (band);
    connect (fxPage, &QButtonGroup::idClicked, this, &VjWindow::showPage);
    allOff = button (tr ("All off"));
    allOff->setObjectName ("small");
    line->addWidget (allOff);
    col->addLayout (line);
    connect (fxLayer, &QButtonGroup::idClicked, this, &VjWindow::showEffectsOf);
    connect (allOff, &QPushButton::clicked, this, [this] { effectsOff (fxLayer->checkedId()); });
    for (int e = 0; e < Engine::kEffects; ++e) for (auto& l : effects) l[e].amount = kEffectList[e].amount;
    for (int e = 0; e < kRows; ++e)
    {
        EffectRow& one = rows[e];
        auto* across = new QHBoxLayout;
        across->setSpacing (10);
        one.on = button ({}, true);
        one.on->setObjectName ("effect");
        one.amount = new QSlider (Qt::Horizontal);
        one.amount->setRange (0, 100);
        one.amount->setMinimumHeight (24);
        one.amount->setFocusPolicy (Qt::NoFocus);
        one.beat = button (tr ("Beat"), true);
        one.beat->setObjectName ("beat");
        one.beat->setToolTip (tr ("The effect jumps on the beat, then fades"));
        across->addWidget (one.on);
        across->addWidget (one.amount, 1);
        across->addWidget (one.beat);
        col->addLayout (across);
        connect (one.on, &QPushButton::clicked, this, [this, e] { sendEffect (e); });
        connect (one.amount, &QSlider::valueChanged, this, [this, e] { sendEffect (e); });
        connect (one.beat, &QPushButton::clicked, this, [this, e] { sendEffect (e); });
    }
    whole->addStretch (1);
    fxLayer->button (0)->setChecked (true);
    showPage (0);
    showPanel();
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
    add (file, tr ("New project"), QKeySequence::New, [this] { newProject(); });
    add (file, tr ("Open project…"), QKeySequence::Open, [this] { openProject ({}); });
    auto* recent = file->addMenu (tr ("Open recent"));
    connect (recent, &QMenu::aboutToShow, this, [this, recent] { fillRecent (recent); });
    fillRecent (recent);
    file->addSeparator();
    auto* save = add (file, tr ("Save"), QKeySequence::Save, [this] { saveProject(); });
    add (file, tr ("Save as…"), QKeySequence ("Ctrl+Shift+S"), [this] { saveProjectAs(); });
    add (file, tr ("Save with videos…"), {}, [this] { saveWithVideos(); });
    file->addSeparator();
    add (file, tr ("Add videos…"), QKeySequence ("Ctrl+Shift+A"), [this] { openFiles (chooseFiles (true)); });
    add (file, tr ("New shape"), {}, [this] { newShape(); });
    add (file, tr ("New text"), {}, [this] { newTitle(); });
    auto* cams = file->addMenu (tr ("New camera"));
    connect (cams, &QMenu::aboutToShow, this, [this, cams] { cams->clear(); fillCameras (cams, -1); });
    add (file, tr ("Look for missing videos"), {}, [this] { bank.retryMissing(); });
    file->addSeparator();
    add (file, tr ("Optimize this bank for live…"), {}, [this] { optimizeBank(); });
    add (file, tr ("Clean up optimized copies…"), {}, [this] { cleanCopies(); });
    file->addSeparator();
    add (file, tr ("Empty this bank…"), {}, [this]
    {
        if (! ask (tr ("Remove all the clips of “%1”? The files stay on the disk.").arg (bank.nameOf (bank.current())), tr ("Remove"))) return;
        for (int i = 0; i < Bank::kSlots; ++i) if (bank.at (i).state != Slot::Empty) bank.clear (i);
        showPlaying();
    });
    auto* quit = add (file, tr ("Quit"), QKeySequence::Quit, [this] { close(); });
    quit->setMenuRole (QAction::QuitRole);
    auto* out = menuBar()->addMenu (tr ("Output"));
    add (out, tr ("Turn the output on or off"), QKeySequence ("Ctrl+Return"), [this] { toggleOutput(); });
    auto* outMore = add (out, tr ("Output settings…"), QKeySequence ("Ctrl+Shift+O"), [this] { outputSettings(); });
    add (out, tr ("Panic, and back"), {}, [this] { setPanic (! panic->isChecked()); });
    out->addSeparator();
    liveAction = add (out, tr ("Live mode"), QKeySequence ("Ctrl+Shift+L"), [this] { setLive (! isLive()); });
    liveAction->setCheckable (true);
    out->addSeparator();
    buildTest (out);
    auto* m = menuBar()->addMenu (tr ("MIDI"));
    learnAction = add (m, tr ("MIDI learn"), QKeySequence ("Ctrl+L"), [this] { setLearning (! learning); });
    learnAction->setCheckable (true);
    for (const char* id : { "bankBefore", "bankAfter", "topOff" }) add (m, tr ("Learn “%1”").arg (nameOf (id)), {}, [this, id] { setLearning (true); if (learning) pick (id); });
    m->addSeparator();
    add (m, tr ("MIDI settings…"), {}, [this] { midiSettings(); });
    m->addSeparator();
    sourceMenu = m->addMenu (tr ("The tempo follows"));
    sources = new QActionGroup (this);
    for (const auto& [text, source] : { std::pair { tr ("Nothing: my own tempo"), Engine::Own }, { tr ("MIDI Clock (DAW Pulses, MIDI devices)"), Engine::Midi }, { tr ("Ableton Link (apps on the network)"), Engine::Net } })
    {
        QAction* a = sourceMenu->addAction (text);
        a->setCheckable (true);
        sources->addAction (a);
        connect (a, &QAction::triggered, this, [this, s = source] { setSource (s); });
    }
    for (QAction* a : file->actions()) if (a != save && a != quit && ! a->isSeparator()) risky << a;
    for (QAction* a : m->actions()) if (! a->isSeparator() && a != m->actions().back()) risky << a;
    risky << outMore;
    buildMaschine (menuBar()->addMenu (tr ("Maschine")));
    auto* themes = menuBar()->addMenu (tr ("View"))->addMenu (tr ("Theme"));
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
    add (help, tr ("Keys"), {}, [this]
    {
        auto* m = new QMessageBox (QMessageBox::NoIcon, tr ("Keys"), tr ("<b>Four rows of four keys</b>: play a clip<br><b>← →</b>: crossfader<br><b>↑ ↓</b>: previous and next bank<br><b>T</b>: tap the tempo<br><b>Backspace</b>: remove the shape and the text over the video<br><b>Esc</b>: panic, and back<br><b>Cmd + Return</b>: output on or off<br><b>Shift + Cmd + L</b>: Live mode"), QMessageBox::Ok, this);
        m->setAttribute (Qt::WA_DeleteOnClose);
        m->setModal (false);
        m->show();
    });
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
    tempo->clearFocus();
    if (! titles->isTyping()) select (i);             // un pad MIDI joue pendant qu'on ecrit : la case reste la
    const Slot& s = bank.at (i);
    const int l = layerFor ((Target) targets->checkedId());
    if (! s.own()) pendingId = 0;
    if (s.state == Slot::Loading || s.state == Slot::Resting) { pendingId = s.id; pendingLayer = l; return; }     // il partira des qu'il est pret
    if (s.own()) return toggleTop (i);
    if (s.state != Slot::Ready)
    {
        // Jamais de fenetre qui s'ouvre toute seule pendant le jeu : on le dit seulement
        say (s.state == Slot::Empty ? tr ("This place is empty: drop a video on it, or right-click it") : tr ("%1: %2").arg (s.name, s.error), s.state != Slot::Empty);
        return;
    }
    if (s.camera) return playCamera (i, l);
    launch (i, l);
}
void VjWindow::launch (int i, int l)
{
    const Slot& s = bank.at (i);
    if (s.camera)
    {
        const auto feed = cameras.feed (s.camera->id);
        const auto now = feed ? feed->now() : nullptr;
        if (now == nullptr) return;
        auto live = std::make_shared<video::Clip>();
        live->feed = feed;
        live->first = { now };
        engine.play (l, live, true, 1);
    }
    else engine.play (l, s.clip, s.loop, s.speed / 100.0, s.reverse);
    playingId[l] = s.id;
    playingCamera[l] = s.camera.value_or (camera::Device());
    shownName[l] = s.name;
    playingPicture[l] = s.picture;
    showPlaying();
    showNames();
}
void VjWindow::showPlaying() { pads->setPlaying (bank.find (playingId[0]), bank.find (playingId[1]), topSlot(), topSlot (1)); }
void VjWindow::showBank (int b)
{
    if (applying || b < 0 || b >= bank.count() || b == bank.current()) return;
    tempo->clearFocus();
    bank.show (b);
    touch();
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
    if (isLive() && (holdDone || output.isOpen() || output.isWaiting()))      // l'ecran ne s'eteint pas d'un geste malheureux : voir buildLive
    {
        if (! holdDone) say (tr ("Live mode: hold the output button for one second to turn the output off"), true);
        holdDone = false;
        return showOutput();
    }
    holdDone = false;
    if (output.isOpen() || output.isWaiting()) output.close();
    else if (QString error; ! output.open (error)) say (error, true);
    showOutput();
}
void VjWindow::tapTempo()
{
    if (const auto bpm = engine.tap())
    {
        const QSignalBlocker quiet (tempo);           // le moteur a deja ce tempo, et son temps bien place
        tempo->setValue (*bpm);
        ownTempo = *bpm;
        QSettings().setValue ("tempo", *bpm);
        showStrobe();
        touch();
    }
}
bool VjWindow::isFollowing() const { return clockButton->isChecked(); }
bool VjWindow::onLink() const { return QSettings().value ("clock/source").toString() == "link"; }
void VjWindow::setSource (Engine::Source s)
{
    if (s == Engine::Net && ! onLink() && isLive())   // macOS peut poser une question la premiere fois (reseau local)
    {
        say (tr ("Leave Live mode to choose Ableton Link the first time"), true);
        sources->actions()[isFollowing() ? 1 : 0]->setChecked (true);
        return;
    }
    if (s != Engine::Own) QSettings().setValue ("clock/source", s == Engine::Net ? "link" : "midi");
    setFollow (s != Engine::Own);
}
void VjWindow::setFollow (bool on)
{
    clockButton->setChecked (on);
    engine.setSource (! on ? Engine::Own : onLink() ? Engine::Net : Engine::Midi);
    sources->actions()[! on ? 0 : onLink() ? 2 : 1]->setChecked (true);
    clockShown = clockShown == 2 ? 1 : clockShown;    // une autre source : tout redire
    clockFrom.clear();
    QSettings().setValue ("midi/clock", on);
    showClock();
    if (! on)
    {
        // Le tempo recu reste, et devient celui du projet : rien ne saute
        tempo->setRange (beat::kSlowest, beat::kFastest);
        if (tempo->value() != ownTempo) { ownTempo = tempo->value(); QSettings().setValue ("tempo", ownTempo); touch(); }
        engine.setTempo (ownTempo);
        return;
    }
    if (clockShown == 2) return;
    if (onLink()) return say (tr ("Looking for other Link apps on the network…"));
    if (! midiIn.listened().isEmpty()) return say (tr ("Waiting for a MIDI Clock. In DAW Pulses: Settings, MIDI, Clock “Send”."));
    midiSettings();
    say (tr ("Check the MIDI device that sends the clock"), true);
}
void VjWindow::showClock()                            // 30 fois par seconde : ne touche a rien si rien n'a change
{
    const auto f = engine.followed();
    const int now = ! f.on ? 0 : f.locked ? 2 : 1;
    if (now == 2)
    {
        double b = f.bpm;
        b = std::abs (b - std::round (b)) < 0.12 ? std::round (b) : std::round (b * 10) / 10;
        clockSteady = b == clockSeen ? clockSteady + 1 : 0;             // un ecart minuscule compte aussi, s'il dure
        clockSeen = b;
        if (std::abs (f.bpm - tempo->value()) > 0.15 || clockShown != 2 || (clockSteady == 20 && b != tempo->value()))
        {
            const QSignalBlocker quiet (tempo);
            tempo->setRange (beat::kFollowSlowest, beat::kFollowFastest);
            tempo->setValue (b);
            showStrobe();
        }
    }
    if (now == clockShown && f.from == clockFrom) return;
    const int before = clockShown;
    clockShown = now;
    clockFrom = f.from;
    clockButton->setText (onLink() ? (now == 1 ? tr ("No Link") : tr ("Link")) : now == 1 ? tr ("No clock") : tr ("Clock"));
    tempo->setReadOnly (now == 2);
    tempo->setFocusPolicy (now == 2 ? Qt::NoFocus : Qt::ClickFocus);
    if (now == 2) tempo->clearFocus();
    const QString who = midi::Map::isPulses (f.from) ? "DAW Pulses" : f.from;
    if (now == 2) say (f.placed ? tr ("The tempo follows %1").arg (who) : tr ("The tempo follows %1. Tap once on the beat to put it in place.").arg (who));
    else if (now == 1 && before == 2) say (onLink() ? tr ("No other Link app any more: the tempo stays the same") : tr ("%1 no longer sends its clock: the tempo stays the same").arg (who), true);
}
void VjWindow::setStrobe (bool on)
{
    strobe->setChecked (on);
    showStrobe();
    if (on && ! warnedStrobe) say (tr ("Strobe: warn the audience, flashes can trigger seizures in photosensitive people"), true);
    warnedStrobe |= on;
}
void VjWindow::showStrobe()
{
    if (strobeEvery == nullptr) return;
    const int every = 1 << std::max (0, strobeEvery->currentIndex()), held = beat::heldBeats (tempo->value(), every);
    engine.setStrobe (strobe->isChecked(), every);
    const QString rate = QString::number (tempo->value() / 60 / held, 'f', 1);
    strobeInfo->setText (held != every ? tr ("Too fast: every %1 beats, %2 / s").arg (held).arg (rate) : tr ("%1 per second").arg (rate));
    strobeInfo->setWordWrap (true);
}
void VjWindow::showEffectsOf (int l)
{
    fxLayer->button (l)->setChecked (true);
    for (int e = 0; e < kRows; ++e)
    {
        const auto& f = effects[l][fxShown * kRows + e];
        const QSignalBlocker quiet (rows[e].amount);
        rows[e].on->setChecked (f.on);
        rows[e].amount->setValue (qRound (f.amount * 100));
        rows[e].beat->setChecked (f.beat);
    }
    for (int p = 0; p < 2; ++p)                       // l'autre page a un effet allume : un point
    {
        bool lit = false;
        for (int e = 0; e < kRows; ++e) lit |= effects[l][p * kRows + e].on;
        pageDot[p]->setVisible (lit && p != fxShown);
    }
}
void VjWindow::showPage (int p)
{
    fxShown = p;
    fxPage->button (p)->setChecked (true);
    for (int e = 0; e < kRows; ++e)
    {
        const EffectName& n = kEffectList[p * kRows + e];
        rows[e].on->setText (n.shown());
        rows[e].amount->setAccessibleName (n.shown());
        rows[e].amount->setToolTip (n.tip());
        rows[e].beat->setAccessibleName (tr ("%1 on the beat").arg (n.shown()));
    }
    showEffectsOf (fxLayer->checkedId());
}
void VjWindow::sendEffect (int row)
{
    const int l = fxLayer->checkedId(), e = fxShown * kRows + row;
    effects[l][e] = { rows[row].on->isChecked(), rows[row].amount->value() / 100.0, rows[row].beat->isChecked() };
    engine.setEffect (l, (Engine::Effect) e, effects[l][e]);
    touch();
}
void VjWindow::effectsOff (int l)
{
    for (int e = 0; e < Engine::kEffects; ++e) { effects[l][e].on = false; engine.setEffect (l, (Engine::Effect) e, effects[l][e]); }
    showEffectsOf (fxLayer->checkedId());
}
bool VjWindow::eventFilter (QObject* o, QEvent* e)
{
    if (learning && o == centralWidget() && (e->type() == QEvent::Resize || e->type() == QEvent::LayoutRequest)) QTimer::singleShot (0, this, [this] { if (learning) placeOverlay(); });
    if (e->type() == QEvent::KeyPress)
    {
        auto* k = static_cast<QKeyEvent*> (e);
        if (o == tempo)
        {
            // Seuls les chiffres restent dans la case : une lettre lance son clip, Echap reste Panic
            const QString t = k->text();
            const bool digit = ! t.isEmpty() && (t[0].isDigit() || t[0] == '.' || t[0] == ',');
            const bool edit = QList<int> { Qt::Key_Backspace, Qt::Key_Delete, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down, Qt::Key_Home, Qt::Key_End, Qt::Key_Shift }.contains (k->key());
            const bool command = k->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
            if (digit || edit || command) return false;
            tempo->interpretText();
            tempo->clearFocus();
            if (k->key() != Qt::Key_Return && k->key() != Qt::Key_Enter && k->key() != Qt::Key_Tab) keyPressEvent (k);
            return true;
        }
        for (QComboBox* c : { blend, strobeEvery, titles != nullptr ? (QComboBox*) titles->font : nullptr })
            if (c != nullptr && o == c->view() && k->key() == Qt::Key_Escape) { c->hidePopup(); keyPressEvent (k); return true; }
    }
    return QMainWindow::eventFilter (o, e);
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
    if (e->key() == Qt::Key_Backspace) return topOff();
    const bool plain = ! (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    if (plain && e->key() == Qt::Key_Left) return setFade (fader->value() - 5);
    if (plain && e->key() == Qt::Key_Right) return setFade (fader->value() + 5);
    if (plain && e->key() == Qt::Key_T) { if (! e->isAutoRepeat()) tapTempo(); return; }
    if (plain && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) return showBank (bank.current() + (e->key() == Qt::Key_Up ? -1 : 1));
    if (const int i = slotOfKey (e); i >= 0) { if (! e->isAutoRepeat()) press (i); return; }
    QMainWindow::keyPressEvent (e);
}

// ------------------------------------------------------------------------------------------------ ranger
void VjWindow::openFiles (const QStringList& files, int from)
{
    if (files.isEmpty()) return;
    if (locked()) return;
    for (const QString& f : files) if (project::isProject (f) || f.endsWith (".fuzzy", Qt::CaseInsensitive)) return openProject (project::folderOf (f));
    int wanted = 0;
    for (const QString& f : files) wanted += Bank::isVideo (f) ? 1 : 0;
    const int n = bank.add (files, from);
    if (wanted == 0) say (tr ("No video there"), true);
    else if (n < wanted) say (tr ("%1 added. The 16 places are full.").arg (n), true);
    else say (n == 1 ? tr ("1 video added") : tr ("%1 videos added").arg (n));
}
void VjWindow::chooseVideo (int i)
{
    if (locked()) return;
    const auto l = chooseFiles (false);
    if (l.isEmpty()) return;
    const bool lost = bank.at (i).state == Slot::Missing && ! bank.at (i).camera;
    bank.put (i, l.front(), bank.at (i).loop, bank.at (i).speed);
    if (! lost) return;
    if (const int n = bank.lookIn (QFileInfo (l.front()).absolutePath()); n > 0) say (n == 1 ? tr ("1 more missing video was there too") : tr ("%1 more missing videos were there too").arg (n));
}
void VjWindow::removeSlot (int i)
{
    if (locked()) return;
    bank.clear (i);                                   // s'il joue, la couche continue jusqu'au prochain clip
    showPlaying();
}
void VjWindow::moveSlot (int a, int b)
{
    if (a == b || isLive() || a < 0 || b < 0 || a >= Bank::kSlots || b >= Bank::kSlots) return;
    bank.swap (a, b);
    showPlaying();
    select (b);
}
void VjWindow::select (int i) { selected = i; pads->setSelected (i); showClip(); }
void VjWindow::slotMenu (int i, QPoint at)
{
    if (locked()) return;
    select (i);
    QMenu m (this);
    connect (m.addAction (bank.at (i).state == Slot::Empty ? tr ("Choose a video…") : bank.at (i).camera ? tr ("Choose a video…") : bank.at (i).state == Slot::Missing ? tr ("Find…") : tr ("Replace…")), &QAction::triggered, this, [this, i] { chooseVideo (i); });
    if (bank.at (i).state == Slot::Empty) connect (m.addAction (tr ("New shape")), &QAction::triggered, this, [this, i] { newShape (i); });
    if (bank.at (i).state == Slot::Empty) connect (m.addAction (tr ("New text")), &QAction::triggered, this, [this, i] { newTitle (i); });
    if (bank.at (i).state == Slot::Empty || bank.at (i).camera) fillCameras (m.addMenu (bank.at (i).camera ? tr ("Change the camera") : tr ("New camera")), i);
    if (bank.count() > 1 && bank.at (i).state != Slot::Empty)
    {
        auto* copy = m.addMenu (tr ("Copy to"));
        for (int b = 0; b < bank.count(); ++b)
            if (b != bank.current())
                connect (copy->addAction (bank.nameOf (b)), &QAction::triggered, this, [this, i, b]
                {
                    if (bank.copyTo (i, b)) say (tr ("Copied to “%1”").arg (bank.nameOf (b)));
                    else say (tr ("“%1” is full").arg (bank.nameOf (b)), true);
                });
    }
    if (const Slot& s = bank.at (i); s.fast)
        connect (m.addAction (tr ("Use the original video")), &QAction::triggered, this, [this, i] { useOriginal (i); });
    else if (s.state == Slot::Ready && ! Bank::isStill (s) && ! s.clip->reversible())
        connect (m.addAction (tr ("Optimize for live…")), &QAction::triggered, this, [this, i] { optimize ({ i }); });
    auto* r = m.addAction (tr ("Remove"));
    r->setEnabled (bank.at (i).state != Slot::Empty);
    connect (r, &QAction::triggered, this, [this, i] { removeSlot (i); });
    m.exec (at);
}
void VjWindow::outputSettings()
{
    if (locked()) return;
    if (dialog == nullptr)
    {
        dialog = new OutputDialog (output, engine, this);
        dialog->warn = [this] (const QString& text) { say (text, true); };
        connect (dialog, &OutputDialog::powerChosen, this, [this] (int p) { engine.setPower ((Engine::Power) p); bank.setLargest (Engine::sizeOf ((Engine::Power) p)); cameras.setLargest (Engine::sizeOf ((Engine::Power) p)); bank.setBudget (p == Engine::Share ? 500 : 1000); });
    }
    dialog->show();                                   // pas modale : on peut continuer a jouer
    dialog->raise();
    dialog->activateWindow();
}

// ------------------------------------------------------------------------------------------------ banques
void VjWindow::showTabs()
{
    if (tabs == nullptr) return;
    const QSignalBlocker quiet (tabs);
    while (tabs->count() > bank.count()) tabs->removeTab (tabs->count() - 1);
    while (tabs->count() < bank.count()) tabs->addTab ({});
    for (int b = 0; b < bank.count(); ++b)
    {
        QString n = bank.nameOf (b);
        tabs->setTabToolTip (b, n + "\n" + tabs->toolTip());
        if (n.size() > 16) n = n.left (15) + "…";
        tabs->setTabText (b, n.replace ("&", "&&"));
    }
    tabs->setCurrentIndex (bank.current());
}
void VjWindow::renameBank (int b) { if (locked()) return; if (const QString n = askName (tr ("Rename the bank"), bank.nameOf (b)); ! n.isEmpty()) bank.rename (b, n); }
void VjWindow::removeBank (int b)
{
    if (locked()) return;
    if (bank.count() < 2) return;
    if (! bank.isEmpty (b) && ! ask (tr ("Remove “%1” and its clips? The files stay on the disk.").arg (bank.nameOf (b)), tr ("Remove"))) return;
    bank.removeBank (b);
}

// ------------------------------------------------------------------------------------------------ le projet
QJsonObject VjWindow::state() const
{
    QJsonObject fx;
    for (int l = 0; l < 2; ++l)
    {
        QJsonObject one;
        for (int e = 0; e < Engine::kEffects; ++e) one[kEffectList[e].json] = QJsonObject { { "amount", qRound (effects[l][e].amount * 100) }, { "beat", effects[l][e].beat } };
        fx[l == 0 ? "A" : "B"] = one;
    }
    return { { "banks", bank.toJson() }, { "current", bank.current() }, { "tempo", ownTempo }, { "blend", kBlendNames[std::max (0, blend->currentIndex())] },
             { "strobeEvery", 1 << std::max (0, strobeEvery->currentIndex()) }, { "effects", fx } };
}
void VjWindow::apply (const QJsonObject& s)           // effets et strobe toujours eteints ; les couches en cours continuent
{
    applying = true;
    pendingId = found = 0;
    topOff();
    setStrobe (false);
    for (int l = 0; l < 2; ++l)
        for (int e = 0; e < Engine::kEffects; ++e)
        {
            const QJsonObject o = s["effects"].toObject()[l == 0 ? "A" : "B"].toObject()[kEffectList[e].json].toObject();
            effects[l][e] = { false, std::clamp (o["amount"].toInt (qRound (100 * kEffectList[e].amount)), 0, 100) / 100.0, o["beat"].toBool() };
            engine.setEffect (l, (Engine::Effect) e, effects[l][e]);
        }
    showEffectsOf (fxLayer->checkedId());
    int mode = 0;
    for (int b = 0; b < Engine::kBlends; ++b) if (s["blend"].toString() == kBlendNames[b]) mode = b;
    blend->setCurrentIndex (mode);
    const int every = s["strobeEvery"].toInt (1);
    strobeEvery->setCurrentIndex (every >= 4 ? 2 : every >= 2 ? 1 : 0);
    if (s.contains ("tempo"))
    {
        const double t = std::clamp (s["tempo"].toDouble (120), beat::kSlowest, beat::kFastest);
        if (clockShown == 2) ownTempo = t;            // l'horloge recue garde la main
        else tempo->setValue (t);
    }
    bank.fromJson (s["banks"].toArray(), s["current"].toInt());
    applying = false;
    showPlaying();
    touch();
}
bool VjWindow::isUnsaved() const
{
    const auto plain = [] (QJsonObject o)             // changer de banque n'est pas une modification
    {
        o.remove ("current");
        QJsonArray banks;
        for (const QJsonValue b : o["banks"].toArray())
        {
            QJsonObject one = b.toObject();
            QJsonArray list;
            for (const QJsonValue v : one["slots"].toArray()) { QJsonObject c = v.toObject(); c.remove ("size"); list.append (c); }      // connue plus tard
            one["slots"] = list;
            banks.append (one);
        }
        o["banks"] = banks;
        return o;
    };
    return plain (state()) != plain (saved);
}
void VjWindow::touch()
{
    if (applying || sessionTimer == nullptr || tabs == nullptr) return;
    showTitle();
    sessionTimer->start();
}
void VjWindow::writeSession()
{
    sessionTimer->stop();
    if (! project::writeSession (state(), folder, isUnsaved())) say (tr ("The session cannot be kept: is the disk full?"), true);
}
void VjWindow::showTitle()
{
    setWindowTitle ((folder.isEmpty() ? tr ("Untitled") : QFileInfo (folder).completeBaseName()) + "[*] - Fuzzy VJing Player");
    setWindowModified (isUnsaved());
}
bool VjWindow::leave()
{
    if (copying != nullptr) { say (tr ("Videos are being copied: wait, or cancel the copy"), true); return false; }
    if (optimizing != nullptr) { say (tr ("Videos are being optimized: wait, or cancel"), true); return false; }
    if (! isUnsaved() || (folder.isEmpty() && bank.isEmpty())) return true;
    const int n = choose (tr ("Save “%1” first?").arg (folder.isEmpty() ? tr ("Untitled") : QFileInfo (folder).completeBaseName()), { tr ("Save"), tr ("Don't save"), tr ("Cancel") });
    return n == 0 ? saveProject() : n == 1;
}
void VjWindow::newProject()
{
    if (locked()) return;
    if (! leave()) return;
    folder.clear();
    bank.setSearch ({});
    apply ({ { "tempo", ownTempo } });
    saved = state();
    showTitle();
    say (tr ("New project"));
}
void VjWindow::openProject (const QString& which)
{
    if (locked()) return;
    QString f = which.isEmpty() ? askOpen() : which;
    if (f.isEmpty()) return;
    f = project::folderOf (f);
    QJsonObject s;
    if (const QString error = project::load (f, s); ! error.isEmpty()) return say (tr ("“%1” cannot be opened: %2").arg (QFileInfo (f).fileName(), error), true);
    if (! leave()) return;
    folder = f;
    bank.setSearch (project::nearby (f));
    apply (s);
    saved = state();
    remember (f);
    showTitle();
    say (tr ("“%1” is open").arg (QFileInfo (f).completeBaseName()));
}
QString VjWindow::placeToSave (const QString& proposed)
{
    QString f = askSave (proposed);
    if (f.isEmpty()) return {};
    if (! f.endsWith (".fuzzy", Qt::CaseInsensitive)) f += ".fuzzy";
    f = QDir::cleanPath (f);
    const QString n = QFileInfo (f).fileName();
    if (f != folder && QFileInfo::exists (f))
    {
        const QString kind = project::kindOf (f);
        if (kind == "fuzzy-proto") { say (tr ("Not saved: “%1” is a DAW Pulses project. Choose another name.").arg (n), true); return {}; }
        if (kind != "fuzzy-project" && (QFileInfo (f).isFile() || ! QDir (f).isEmpty())) { say (tr ("Not saved: “%1” already exists and is not a project. Choose another name.").arg (n), true); return {}; }
        if (kind == "fuzzy-project" && ! ask (tr ("The project “%1” already exists. Replace its videos and banks?").arg (n), tr ("Replace"))) return {};
    }
    QSettings().setValue ("projectPlace", QFileInfo (f).absolutePath());
    return f;
}
bool VjWindow::write (const QString& to)
{
    const QJsonObject s = state();
    if (const QString error = project::save (to, s, to != folder); ! error.isEmpty()) { say (tr ("Not saved: %1").arg (error), true); return false; }
    folder = to;
    saved = s;
    bank.setSearch (project::nearby (to));
    remember (to);
    showTitle();
    writeSession();
    say (tr ("“%1” is saved").arg (QFileInfo (to).completeBaseName()));
    return true;
}
bool VjWindow::saveProject() { return folder.isEmpty() ? saveProjectAs() : copying == nullptr && write (folder); }
bool VjWindow::saveProjectAs()
{
    if (copying != nullptr) return false;
    if (optimizing != nullptr) { say (tr ("Videos are being optimized: wait, or cancel"), true); return false; }
    const QString f = placeToSave ((folder.isEmpty() ? tr ("My show") : QFileInfo (folder).completeBaseName()) + ".fuzzy");
    return ! f.isEmpty() && write (f);
}
void VjWindow::saveWithVideos()
{
    if (locked()) return;
    if (copying != nullptr) return;
    if (optimizing != nullptr) return say (tr ("Videos are being optimized: wait, or cancel"), true);
    if (output.isOpen()) return say (tr ("Turn the output off first: copying videos slows the computer down"), true);
    if (bank.isEmpty()) return say (tr ("There is no video to save"), true);
    const QString f = placeToSave ((folder.isEmpty() ? tr ("My show") : QFileInfo (folder).completeBaseName()) + ".fuzzy");
    if (f.isEmpty()) return;
    auto c = std::make_shared<Copying>();
    copying = c;
    c->work.from = project::filesOf (state());
    c->work.optimized = project::copiesOf (state());
    c->work.folder = f;
    auto* wait = new QProgressDialog (tr ("Copying the videos into “%1”…").arg (QFileInfo (f).fileName()), tr ("Cancel"), 0, 1000, this);
    wait->setWindowModality (Qt::WindowModal);
    wait->setMinimumDuration (400);
    wait->setAutoReset (false);
    wait->setAutoClose (false);
    auto* tick = new QTimer (wait);
    connect (tick, &QTimer::timeout, this, [this, c, wait, tick, f]
    {
        if (wait->wasCanceled()) c->work.stop = true;
        if (const qint64 all = c->work.total; all > 0 && ! c->finished && ! wait->wasCanceled()) wait->setValue ((int) std::min<qint64> (999, 1000 * c->work.done / all));
        if (! c->finished) return;
        tick->stop();
        wait->hide();
        wait->deleteLater();
        const auto moved = c->work.moved;
        const QString error = c->work.error;
        copying.reset();
        if (error == "stopped") return say (tr ("Stopped. The project was not saved, nothing was left behind."));
        if (! error.isEmpty()) return say (tr ("Not saved: %1").arg (error), true);
        bank.changePaths (moved);
        if (! write (f)) return;
        const int lost = bank.missing();
        if (lost > 0) say (tr ("Saved, but %1 missing video(s) could not be copied").arg (lost), true);
        else say (tr ("“%1” is saved with its videos").arg (QFileInfo (f).completeBaseName()));
    });
    c->thread = std::thread ([raw = c.get()] { raw->work.run(); raw->finished = true; });
    tick->start (50);
}

// ------------------------------------------------------------------------------------------------ « Optimize for live »
static QString gigabytes (qint64 bytes) { return bytes < 95'000'000 ? QObject::tr ("%1 MB").arg (std::max<qint64> (1, bytes / 1'000'000)) : QObject::tr ("%1 GB").arg (double (bytes) / 1e9, 0, 'f', 1); }
void VjWindow::optimizeBank()
{
    QList<int> l;
    for (int i = 0; i < Bank::kSlots; ++i) l << i;
    optimize (l);
}
void VjWindow::optimize (const QList<int>& which, bool backwards)
{
    if (locked()) return;
    if (output.isOpen() || output.isWaiting()) return say (tr ("Turn the output off first: optimizing videos slows the computer down"), true);
    if (copying != nullptr) return say (tr ("Videos are being copied: wait, or cancel the copy"), true);
    struct Wanted { QString path, name; int id; };
    QList<Wanted> l;
    qint64 need = 0;
    int waiting = 0;
    for (const int i : which)
    {
        const Slot& s = bank.at (i);
        waiting += s.state == Slot::Loading || s.state == Slot::Resting;
        if (s.state != Slot::Ready || Bank::isStill (s) || s.clip->reversible()) continue;
        bool known = std::any_of (l.begin(), l.end(), [&] (const Wanted& o) { return o.path == s.path; });
        if (optimizing) for (size_t k = optimizing->now; k < optimizing->list.size(); ++k) known |= optimizing->list[k].path == s.path;
        if (known) continue;
        l << Wanted { s.path, s.name, s.id };
        need += optimize::bytesFor (s.clip->info);
    }
    if (l.isEmpty()) return say (waiting > 0 ? tr ("The videos are still loading: try again in a moment") : tr ("Nothing to optimize here: it is done already, or there is no video"), waiting > 0);
    const QString why = backwards ? tr ("Reverse only plays on a copy optimized for live.") + " " : QString();
    if (folder.isEmpty())                             // les copies vont dans le projet : il lui faut un dossier
    {
        if (! ask (why + tr ("The optimized copies go in the project's folder: save the project first?"), tr ("Save…")) || ! saveProjectAs()) return;
    }
    const qint64 room = QStorageInfo (folder).bytesAvailable();
    if (room < need + 1'000'000'000) return say (tr ("Not enough room on the project's disk: about %1 needed, %2 left").arg (gigabytes (need + 1'000'000'000), gigabytes (room)), true);
    const QString what = l.size() == 1 ? tr ("Make a copy of “%1” optimized for live?").arg (l.front().name) : tr ("Make copies of %1 videos optimized for live?").arg (l.size());
    if (! ask (why + what + "\n\n" + tr ("About %1 in “%2” (%3 free). The original videos are not touched. You can go on working; it waits while the output is on.")
                  .arg (gigabytes (need), QFileInfo (folder).fileName(), gigabytes (room)), tr ("Optimize"))) return;
    if (output.isOpen() || output.isWaiting()) return;
    if (backwards) for (const Wanted& o : l) if (const int i = bank.find (o.id); i >= 0) bank.setReverse (i, true);
    const bool first = optimizing == nullptr;
    if (first) optimizing = std::make_unique<Optimizing>();
    QStringList taken;
    for (const auto& o : optimizing->list) taken << o.to;
    for (const Wanted& o : l)
    {
        optimizing->list.push_back ({ o.path, o.name, project::copyFor (folder, o.path, taken) });
        taken << optimizing->list.back().to;
    }
    if (first) nextVideo();
}
void VjWindow::nextVideo()
{
    Optimizing& o = *optimizing;
    if (o.now >= o.list.size() || o.cancelled)
    {
        const int made = o.made;
        const bool cancelled = o.cancelled;
        const QStringList wrong = o.wrong;
        jobTimer->stop();
        optimizing.reset();
        for (int i = 0; i < Bank::kSlots; ++i)         // Reverse demande, mais la copie n'a pas ete faite
            if (const Slot& s = bank.at (i); s.reverse && s.optimized.isEmpty() && s.clip && ! s.clip->reversible()) bank.setReverse (i, false);
        for (QWidget* w : std::initializer_list<QWidget*> { jobText, jobBar, jobCancel }) w->hide();
        if (! wrong.isEmpty()) say (tr ("Not optimized: %1").arg (wrong.join (", ")), true);
        else if (cancelled) say (made == 0 ? tr ("Stopped, nothing was left behind") : tr ("Stopped. %1 optimized already.").arg (made));
        else say (made == 1 ? tr ("Optimized for live: it plays from the next launch of the clip") : tr ("%1 videos optimized for live: they play from the next launch of the clip").arg (made));
        return;
    }
    o.finished = false;
    o.job = std::make_unique<optimize::Job>();
    o.job->from = o.list[o.now].path;
    o.job->to = o.list[o.now].to;
    o.thread = std::thread ([&o] { o.job->run(); o.finished = true; });
    for (QWidget* w : std::initializer_list<QWidget*> { jobText, jobBar, jobCancel }) w->show();
    followVideo();
    jobTimer->start();
}
void VjWindow::followVideo()
{
    if (optimizing == nullptr) return;
    Optimizing& o = *optimizing;
    const Optimizing::One one = o.list[o.now];
    const bool wait = output.isOpen() || output.isWaiting();        // le concert d'abord
    o.job->paused = wait;
    const QString text = wait ? tr ("Optimizing waits: the output is on") : tr ("Optimizing “%1” (%2 of %3)").arg (jobText->fontMetrics().elidedText (one.name, Qt::ElideRight, 180)).arg (o.now + 1).arg (o.list.size());
    if (jobText->text() != text) jobText->setText (text);
    jobBar->setValue ((int) (1000 * o.job->done));
    if (! o.finished) return;
    o.thread.join();
    if (const QString error = o.job->error; error.isEmpty())
    {
        const bool clean = ! isUnsaved();
        if (bank.setOptimized (one.path, one.to) == 0) QFile::remove (one.to);       // le clip a ete enleve entre-temps
        else
        {
            ++o.made;
            if (clean && project::save (folder, state(), false).isEmpty()) saved = state();         // rien d'autre n'attendait
            showTitle();
        }
    }
    else
    {
        if (error != "stopped") o.wrong << tr ("%1 (%2)").arg (one.name, error);
    }
    ++o.now;
    nextVideo();
}
void VjWindow::cancelOptimizing()
{
    if (optimizing == nullptr) return;
    optimizing->cancelled = true;
    optimizing->job->stop = true;
}
void VjWindow::useOriginal (int i)
{
    if (bank.at (i).optimized.isEmpty()) return;
    bank.setReverse (i, false);
    bank.setOptimized (bank.at (i).path, {});
    say (tr ("The original plays from the next launch. The copy stays in the project: File, Clean up optimized copies."));
}
void VjWindow::cleanCopies()
{
    if (locked()) return;
    if (folder.isEmpty()) return say (tr ("This project is not saved yet: it has no optimized copy"));
    if (optimizing != nullptr || copying != nullptr) return say (tr ("Videos are being optimized or copied: wait, or cancel"), true);
    const QStringList l = project::unusedCopies (folder, state());
    if (l.isEmpty()) return say (tr ("No optimized copy to clean up in this project"));
    qint64 all = 0;
    for (const QString& f : l) all += QFileInfo (f).size();
    if (! ask (tr ("Put %1 optimized copies (%2) in the Trash? No clip of this project uses them. A project saved from this one under another name may: its original videos would play instead.")
                  .arg (l.size()).arg (gigabytes (all)), tr ("Put in the Trash"))) return;
    int gone = 0;
    for (const QString& f : l) gone += QFile::moveToTrash (f);
    if (gone < l.size()) say (tr ("%1 of %2 could not be put in the Trash").arg (l.size() - gone).arg (l.size()), true);
    else say (tr ("%1 freed once the Trash is emptied").arg (gigabytes (all)));
}
void VjWindow::sendOptions()
{
    const Slot& s = bank.at (selected);
    if (pads->playing[0] != selected && pads->playing[1] != selected) return;
    for (const QString& f : { s.path, s.optimized }) if (! f.isEmpty()) engine.setClipOptions (f, s.loop, s.speed / 100.0, s.reverse);     // la couche joue peut-etre encore l'original
}
void VjWindow::setReverse (bool on)
{
    const Slot& s = bank.at (selected);
    if (! s.clip || Bank::isStill (s)) return showClip();
    if (s.clip->reversible() || ! on) { bank.setReverse (selected, on); return sendOptions(); }
    reverse->setChecked (false);
    if (output.isOpen() || output.isWaiting() || isLive()) return say (isLive() ? tr ("Reverse needs a copy optimized for live: leave Live mode to make it") : tr ("Reverse needs a copy optimized for live: turn the output off to make it"), true);
    optimize ({ selected }, true);
    showClip();
}
void VjWindow::remember (const QString& f)
{
    QStringList l = QSettings().value ("recent").toStringList();
    l.removeAll (f);
    l.prepend (f);
    QSettings().setValue ("recent", QStringList (l.mid (0, 10)));
}
void VjWindow::fillRecent (QMenu* m)
{
    m->clear();
    for (const QString& f : QSettings().value ("recent").toStringList())
    {
        auto* a = m->addAction (QFileInfo (f).completeBaseName());
        a->setToolTip (f);
        a->setEnabled (QFile::exists (f + "/project.json"));
        connect (a, &QAction::triggered, this, [this, f] { openProject (f); });
    }
    if (m->isEmpty()) m->addAction (tr ("None yet"))->setEnabled (false);
}

// ------------------------------------------------------------------------------------------------ dire
void VjWindow::showClip()
{
    if (selected < 0) return;
    const Slot& s = bank.at (selected);
    const bool there = s.state != Slot::Empty;
    showPanel();
    selName->setText (there ? selName->fontMetrics().elidedText (s.name, Qt::ElideRight, 215) : tr ("Empty place"));
    QString info;
    if (s.clip)
    {
        const auto& i = s.clip->info;
        const bool still = s.clip->complete && s.clip->first.size() == 1;
        info = tr ("%1 × %2").arg (i.width).arg (i.height) + (still ? tr (", picture") : tr (", %1 fps, %2").arg (qRound (i.fps * 100) / 100.0).arg (clock (i.length)))
             + "\n" + i.codec + (s.fast ? tr (", optimized for live") : ! s.optimized.isEmpty() ? tr (", the optimized copy is missing") : i.hardware ? tr (", by the chip") : QString());
    }
    else if (s.camera) info = s.state == Slot::Loading ? tr ("Looking for this camera…") : s.state != Slot::Ready ? tr ("Camera, %1").arg (s.error) : cameras.isLive (s.camera->id) ? tr ("Camera, on. Its picture is live.") : tr ("Camera, off. It starts when you press its key, in about a second.");
    else if (there) info = s.state == Slot::Loading || s.state == Slot::Resting ? tr ("Loading…") : s.error;
    else info = tr ("Drop a video on it, or right-click it");
    selInfo->setText (info);
    for (QWidget* w : std::initializer_list<QWidget*> { loop, once, speed }) w->setEnabled (there && ! s.camera);
    (s.loop ? loop : once)->setChecked (true);
    reverse->setEnabled (s.clip && ! Bank::isStill (s));
    reverse->setChecked (s.reverse && s.clip && s.clip->reversible());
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
        T::dress (n, t.isEmpty() ? soft() : Look ([] { return QString(); }));
    }
}
void VjWindow::showOutput()
{
    const bool on = output.isOpen() || output.isWaiting();
    outButton->setChecked (on);
    outButton->setText (output.isWaiting() ? tr ("Unplugged") : on ? tr ("Output on") : tr ("Start output"));
    QStringList over;                                 // « Over the video: Star + DJ SET », ou « Over the video: Star, On A: DJ SET »
    const QString where[3] { tr ("Over the video: "), tr ("On A: "), tr ("On B: ") };
    for (int o = 0; o < 3; ++o)
    {
        QStringList l;
        for (int k = 0; k < 2; ++k) if (topId[k] != 0 && (int) topOn[k] == o) l << (topName[k].size() > 16 ? topName[k].left (15) + QString::fromUtf8 ("…") : topName[k]);
        if (! l.isEmpty()) over << where[o] + l.join (" + ");
    }
    outInfo->setText (panic->isChecked() ? tr ("Panic") : ! over.isEmpty() ? over.join (", ") : output.description());
    viewOut->setLine (panic->isChecked() || output.isWaiting() ? T::alert : on ? T::orange : T::buttonOver);
}
void VjWindow::say (const QString& text, bool bad)
{
    T::dress (message, bad ? warning (13, 600) : soft());
    message->setText (text);
    if (bad) endurance.note (text);
    if (learning) learnText->setText (text);          // sa barre a pris la place des messages
    messageTimer->start (bad ? 8000 : 4000);
}
void VjWindow::changeEvent (QEvent* e)
{
    if (e->type() == QEvent::ActivationChange && isActiveWindow()) bank.retryMissing();
    QMainWindow::changeEvent (e);
}
void VjWindow::closeEvent (QCloseEvent* e)
{
    if ((output.isOpen() || isLive()) && ! ask (output.isOpen() ? tr ("The output is on: the screen will go dark. Quit?") : tr ("Live mode is on. Quit?"), tr ("Quit"))) { e->ignore(); return; }
    if (optimizing != nullptr && ! ask (tr ("Videos are being optimized. Stop and quit? The finished ones are kept."), tr ("Quit"))) { e->ignore(); return; }
    optimizing.reset();
    QSettings().setValue ("window", saveGeometry());
    if (copying != nullptr) { copying->work.stop = true; copying.reset(); }
    writeSession();                                   // rien n'est perdu : pas de question
    output.close();
    if (dialog != nullptr) dialog->close();
    e->accept();
}
