// Fuzzy Hub — voir hub_window.h. Licence : GPLv3.
#include "hub_window.h"
#include "settings_dialog.h"
#include "version.h"

#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QStorageInfo>
#include <QToolTip>
#include <QVBoxLayout>
#include <QVersionNumber>

#include <algorithm>
#include <cmath>
#include "style.h"

namespace T = fuzzy::theme;

namespace
{
QFont sized (const QFont& base, int px, QFont::Weight w = QFont::Normal) { QFont f = base; f.setPixelSize (px); f.setWeight (w); return f; }
QLabel* title (const QString& text)
{
    auto* l = new QLabel (text);
    T::dress (l, [] { return QString ("color: %1; font-size: 13px; font-weight: 700;").arg (T::css (T::soft)); });
    return l;
}
QWidget* bar (int height, QHBoxLayout*& in)
{
    auto* w = new QWidget;
    w->setObjectName ("bar");
    w->setAttribute (Qt::WA_StyledBackground);
    T::dress (w, [] { return QString ("QWidget#bar { background: %1; }").arg (T::css (T::bar)); });
    w->setFixedHeight (height);
    in = new QHBoxLayout (w);
    in->setContentsMargins (20, 0, 20, 0);
    return w;
}
}

// ------------------------------------------------------------------------------------------------ une appli
AppCard::AppCard (const hub::App& a, QWidget* parent) : QAbstractButton (parent), app (a), icon (QString (":/icons/%1.png").arg (a.id))
{
    setObjectName (QString ("app_%1").arg (a.id));
    setFixedHeight (172);
    setMinimumWidth (250);
    setFocusPolicy (Qt::StrongFocus);
    setCursor (Qt::PointingHandCursor);
    show (Missing);
}
void AppCard::show (State s)
{
    state = s;
    if (s == Opening) opened.start();
    setAccessibleName (QString ("%1, %2, %3").arg (app.name, stateText(), actionText()));
    update();
}
QString AppCard::stateText() const { return state == Running ? tr ("Running") : state == Opening ? tr ("Opening...") : state == Installed ? tr ("Installed") : tr ("Not found"); }
QString AppCard::actionText() const { return state == Running ? tr ("Show") : state == Missing ? tr ("Locate...") : tr ("Open"); }
void AppCard::keyPressEvent (QKeyEvent* e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) click();
    else QAbstractButton::keyPressEvent (e);
}
bool AppCard::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)
    {
        QToolTip::showText (static_cast<QHelpEvent*> (e)->globalPos(), place.isEmpty() ? tr ("Not in the Applications folder. Click to show where it is") : place, this);
        return true;
    }
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
    return QAbstractButton::event (e);
}
void AppCard::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHints (QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF r = QRectF (rect()).adjusted (1, 1, -1, -1);
    g.setPen (QPen (hasFocus() ? T::orangeText : state == Running ? T::orange : T::line, hasFocus() ? 2 : 1));
    g.setBrush (underMouse() ? T::pick (T::panel.lighter (115), { 236, 236, 243 }, { 44, 44, 54 }) : T::panel);
    g.drawRoundedRect (r, 10, 10);

    const QRectF where (16, 16, 76, 76);
    const QSizeF size = QSizeF (icon.size()).scaled (where.size(), Qt::KeepAspectRatio);
    g.setOpacity (state == Missing ? 0.45 : 1.0);
    g.drawPixmap (QRectF (where.center().x() - size.width() / 2, where.center().y() - size.height() / 2, size.width(), size.height()), icon, icon.rect());
    g.setOpacity (1.0);

    const double x = 106, w = width() - x - 14;
    g.setFont (sized (font(), 16, QFont::Bold));
    g.setPen (T::text);
    g.drawText (QRectF (x, 28, w, 22), Qt::AlignLeft | Qt::AlignVCenter, g.fontMetrics().elidedText (app.name, Qt::ElideRight, (int) w));
    g.setFont (sized (font(), 13));
    g.setPen (T::soft);
    g.drawText (QRectF (x, 52, w, 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, app.what);

    const double y = height() - 46;
    g.setPen (Qt::NoPen);
    g.setBrush (state == Running || state == Opening ? T::orange : state == Installed ? T::pick ({ 138, 138, 148 }, { 130, 130, 144 }, { 200, 200, 212 }) : T::line);
    g.drawEllipse (QRectF (17, y + 10.5, 9, 9));
    g.setFont (sized (font(), 13, QFont::DemiBold));
    g.setPen (state == Running || state == Opening ? T::orangeText : T::soft);
    g.drawText (QRectF (34, y, 120, 30), Qt::AlignLeft | Qt::AlignVCenter, stateText());

    g.setFont (sized (font(), 13, QFont::Bold));
    const double wide = g.fontMetrics().horizontalAdvance (actionText()) + 28;
    const QRectF b (width() - 16 - wide, y, wide, 30);
    const bool strong = state == Installed;
    g.setPen (Qt::NoPen);
    g.setBrush (isDown() ? T::pick ({ 255, 133, 51 }, { 255, 133, 51 }, { 255, 158, 77 }) : strong ? T::orange : T::button);
    g.drawRoundedRect (b, 6, 6);
    g.setPen (strong || isDown() ? T::onOrange : state == Opening ? T::dim : T::text);
    g.drawText (b, Qt::AlignCenter, actionText());
}

// ------------------------------------------------------------------------------------------------ un projet
ProjectRow::ProjectRow (const hub::Project& p, QWidget* parent) : QAbstractButton (parent), project (p), icon (":/icons/daw.png")
{
    setObjectName ("project");
    setFixedHeight (60);
    setFocusPolicy (Qt::StrongFocus);
    setCursor (Qt::PointingHandCursor);
    setAccessibleName (tr ("%1, open in DAW Pulses").arg (p.name));
}
void ProjectRow::keyPressEvent (QKeyEvent* e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) click();
    else QAbstractButton::keyPressEvent (e);
}
void ProjectRow::fillMenu (QMenu& menu)
{
    menu.addAction (tr ("Open in DAW Pulses"), this, [this] { click(); });
#if defined(__APPLE__)
    menu.addAction (tr ("Show in the Finder"), this, [this] { if (reveal) reveal(); });
#else
    menu.addAction (tr ("Show Its Folder"), this, [this] { if (reveal) reveal(); });
#endif
}
bool ProjectRow::event (QEvent* e)
{
    if (e->type() == QEvent::ContextMenu)
    {
        QMenu menu (this);
        fillMenu (menu);
        menu.exec (static_cast<QContextMenuEvent*> (e)->globalPos());
        return true;
    }
    if (e->type() == QEvent::ToolTip)
    {
        QToolTip::showText (static_cast<QHelpEvent*> (e)->globalPos(), project.name + "\n" + project.file, this);
        return true;
    }
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
    return QAbstractButton::event (e);
}
void ProjectRow::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHints (QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    g.fillRect (rect(), underMouse() || isDown() ? T::button : T::panel);
    g.fillRect (QRect (0, height() - 1, width(), 1), T::pick (T::back, { 224, 224, 231 }, { 90, 90, 104 }));
    g.drawPixmap (QRectF (14, 14, 32, 32), icon, icon.rect());
    const int x = 58, w = width() - x - 12;
    g.setFont (sized (font(), 14, QFont::DemiBold));
    g.setPen (T::text);
    g.drawText (QRect (x, 11, w, 20), Qt::AlignLeft | Qt::AlignVCenter, g.fontMetrics().elidedText (project.name, Qt::ElideRight, w));
    g.setFont (sized (font(), 12));
    g.setPen (T::soft);
    g.drawText (QRect (x, 31, w, 18), Qt::AlignLeft | Qt::AlignVCenter, hub::whenText (project.saved, QDateTime::currentDateTime()));
    if (hasFocus())
    {
        g.setPen (QPen (T::orangeText, 2));
        g.setBrush (Qt::NoBrush);
        g.drawRoundedRect (QRectF (rect()).adjusted (1, 1, -1, -2), 6, 6);
    }
}

// ------------------------------------------------------------------------------------------------ une jauge
Gauge::Gauge (const QString& n, QWidget* parent) : QWidget (parent), name (n) { setFixedSize (176, 24); }
void Gauge::set (double p)
{
    p = std::isfinite (p) ? std::clamp (p, 0.0, 100.0) : 0.0;
    if (std::lround (p) == std::lround (now)) return;
    now = p;
    setAccessibleName (QString ("%1 %2 %").arg (name).arg (std::lround (now)));
    update();
}
void Gauge::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    g.setFont (sized (font(), 13));
    g.setPen (T::soft);
    g.drawText (QRect (0, 0, 36, height()), Qt::AlignLeft | Qt::AlignVCenter, name);
    const QRectF track (40, height() / 2.0 - 4, 90, 8);
    QPainterPath shape;
    shape.addRoundedRect (track, 4, 4);
    g.setClipPath (shape);
    g.fillRect (track, T::button);
    g.fillRect (QRectF (track.x(), track.y(), track.width() * now / 100, track.height()), now > 90 ? T::red : T::orange);
    g.setClipping (false);
    g.setPen (T::text);
    g.drawText (QRect (136, 0, 40, height()), Qt::AlignLeft | Qt::AlignVCenter, QString ("%1 %").arg (std::lround (now)));
}

// ------------------------------------------------------------------------------------------------ la fenetre
HubWindow::HubWindow()
{
    setWindowTitle ("Fuzzy Hub");
    applyTheme();
    choose = [this] (const hub::App& a)
    {
        return QFileDialog::getOpenFileName (this, tr ("Where is %1?").arg (a.name), hub::folders().first(),
#if defined(__APPLE__)
                                             tr ("Applications and scripts (*.app *.command)"));
#else
                                             tr ("All files (*)"));
#endif
    };
    auto* menu = menuBar()->addMenu ("Hub");
    auto* about = menu->addAction (tr ("About Fuzzy Hub"), this, [this] { openAbout(); });
    about->setMenuRole (QAction::AboutRole);
    auto* settings = menu->addAction (tr ("Settings..."), this, [this] { openSettings(); });
    settings->setMenuRole (QAction::PreferencesRole);
    settings->setShortcut (QKeySequence::Preferences);
    auto* quit = menu->addAction (tr ("Quit"), this, [this] { close(); });
    quit->setMenuRole (QAction::QuitRole);
    quit->setShortcut (QKeySequence::Quit);

    auto* page = new QWidget;
    page->setObjectName ("page");
    auto* all = new QVBoxLayout (page);
    all->setContentsMargins (0, 0, 0, 0);
    all->setSpacing (0);
    all->addWidget (buildTop());
    auto* middle = new QHBoxLayout;
    middle->setContentsMargins (20, 18, 20, 16);
    middle->setSpacing (24);
    middle->addWidget (buildApps(), 1);
    middle->addWidget (buildProjects());
    all->addLayout (middle, 1);
    all->addWidget (buildBottom());
    setCentralWidget (page);
    setMinimumSize (900, 560);
    resize (960, 640);
    if (const auto kept = QSettings().value ("window/place").toByteArray(); ! kept.isEmpty()) restoreGeometry (kept);

    clearMessage.setSingleShot (true);
    clearMessage.setInterval (6000);
    const auto calm = [this] { message->setText (tr ("Click an app to open it")); T::dress (message, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::dim)); }); };
    connect (&clearMessage, &QTimer::timeout, this, calm);
    calm();
    applySettings();
    refreshApps();
    refreshProjects();
    refreshMachine();
    T::follow (this, [] { return themeChoice(); }, [] { T::wear (T::lookOf (themeChoice()), hubStyle); });
    timer.setInterval (1000);
    connect (&timer, &QTimer::timeout, this, [this] { tick(); });
    timer.start();
}

QWidget* HubWindow::buildTop()
{
    QHBoxLayout* in = nullptr;
    auto* w = bar (68, in);
    in->setSpacing (14);
    auto* logo = new QLabel;
    QPixmap picture (":/icons/hub.png");
    picture.setDevicePixelRatio (picture.width() / 48.0);
    logo->setPixmap (picture);
    in->addWidget (logo);
    auto* name = new QLabel (QString ("Fuzzy <span style='color:%1'>Hub</span>").arg (T::css (T::orange)));
    name->setStyleSheet ("font-size: 20px; font-weight: 700;");
    in->addWidget (name);
    message = new QLabel;
    message->setObjectName ("message");
    message->setAlignment (Qt::AlignCenter);
    message->setMinimumWidth (100);
    message->setWordWrap (true);
    in->addWidget (message, 1);
    auto* settings = new QPushButton (tr ("Settings"));
    settings->setObjectName ("settings");
    connect (settings, &QPushButton::clicked, this, [this] { openSettings(); });
    in->addWidget (settings);
    return w;
}

QWidget* HubWindow::buildApps()
{
    auto* inside = new QWidget;
    inside->setObjectName ("page");
    auto* col = new QVBoxLayout (inside);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (12);
    col->addWidget (title (tr ("Apps")));
    auto* grid = new QGridLayout;
    grid->setSpacing (14);
    int k = 0;
    for (const auto& a : hub::apps())
    {
        auto* card = new AppCard (a, inside);
        connect (card, &QAbstractButton::clicked, this, [this, card] { press (card); });
        grid->addWidget (card, k / 2, k % 2);
        cards.push_back (card);
        ++k;
    }
    col->addLayout (grid);
    coming = new QWidget;
    auto* line = new QHBoxLayout (coming);
    line->setContentsMargins (0, 2, 0, 0);
    line->setSpacing (8);
    const auto grey = [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::dim)); };
    auto* soon = new QLabel (tr ("Not ready yet"));
    T::dress (soon, [grey] { return grey() + "font-weight: 600;"; });
    line->addWidget (soon);
    for (const QString& name : hub::comingApps())
    {
        auto* l = new QLabel (name);
        T::dress (l, [grey] { return grey() + QString ("border: 1px solid %1; border-radius: 6px; padding: 6px 10px;").arg (T::css (T::line)); });
        line->addWidget (l);
    }
    line->addStretch (1);
    col->addWidget (coming);
    col->addStretch (1);
    auto* scroll = new QScrollArea;                  // petite fenetre : la grille defile
    scroll->setWidgetResizable (true);
    scroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    scroll->setWidget (inside);
    return scroll;
}

QWidget* HubWindow::buildProjects()
{
    auto* w = new QWidget;
    w->setFixedWidth (300);
    auto* col = new QVBoxLayout (w);
    col->setContentsMargins (0, 0, 0, 0);
    col->setSpacing (12);
    col->addWidget (title (tr ("Recent projects")));
    auto* scroll = new QScrollArea;
    scroll->setObjectName ("projects");
    T::dress (scroll, [] { return QString ("QScrollArea#projects { background: %1; border-radius: 10px; } QWidget#projectList { background: transparent; }").arg (T::css (T::panel)); });
    scroll->setWidgetResizable (true);
    scroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    projectList = new QWidget;
    projectList->setObjectName ("projectList");
    auto* list = new QVBoxLayout (projectList);
    list->setContentsMargins (0, 0, 0, 0);
    list->setSpacing (0);
    scroll->setWidget (projectList);
    col->addWidget (scroll, 1);
    return w;
}

QWidget* HubWindow::buildBottom()
{
    QHBoxLayout* in = nullptr;
    auto* w = bar (52, in);
    in->setSpacing (22);
    const auto text = [&] (const char* name, int stretch)
    {
        auto* l = new QLabel;
        l->setObjectName (name);
        T::dress (l, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::soft)); });
        in->addWidget (l, stretch);
        return l;
    };
    chip = text ("chip", 1);
    chip->setMinimumWidth (120);
    profile = text ("profile", 0);
    in->addWidget (cpu = new Gauge ("CPU", w));
    in->addWidget (ram = new Gauge ("RAM", w));
    disk = text ("disk", 0);
    const auto m = hub::machine();
    chip->setText (tr ("%1, %2 cores, %3 GB").arg (m.chip).arg (m.cores).arg (std::lround (m.memoryGB)));
    chip->setToolTip (chip->text());
    return w;
}

// ------------------------------------------------------------------------------------------------ ce qui change
void HubWindow::tick()
{
    if (isMinimized() || ! isVisible()) return;      // rien a montrer : rien a mesurer
    refreshMachine();
    const bool waiting = std::any_of (cards.begin(), cards.end(), [] (AppCard* c) { return c->state == AppCard::Opening; });
    if (waiting || ++turns % 3 == 0) refreshApps();
}
void HubWindow::refreshApps()
{
    const QStringList now = programs();
    for (AppCard* c : cards)
    {
        c->place = hub::locate (c->app);
        const auto s = c->place.isEmpty() ? AppCard::Missing : hub::isRunning (c->place, now) ? AppCard::Running : AppCard::Installed;
        if (c->state == AppCard::Opening && s == AppCard::Installed)
        {
            if (c->opened.elapsed() < kPatience) continue;       // elle demarre
            say (tr ("%1 did not open").arg (c->app.name));
        }
        if (c->state == AppCard::Opening && s == AppCard::Running)
        {
            say (tr ("%1 is open").arg (c->app.name));
            if (QSettings().value ("window/minimize", false).toBool()) showMinimized();
        }
        if (s != c->state) c->show (s);
    }
}
void HubWindow::refreshProjects()
{
    rows.clear();
    auto* list = static_cast<QVBoxLayout*> (projectList->layout());
    while (auto* item = list->takeAt (0))
    {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    for (const auto& p : hub::recentProjects())
    {
        auto* row = new ProjectRow (p, projectList);
        connect (row, &QAbstractButton::clicked, this, [this, p] { openProject (p); });
        row->reveal = [this, p]
        {
            reveal (p.file);
            say (tr ("%1: shown in its folder").arg (p.name));
        };
        list->addWidget (row);
        rows.push_back (row);
    }
    list->addStretch (1);
    auto* help = new QLabel (rows.empty() ? tr ("No project yet. The projects saved with DAW Pulses come here.") : tr ("Click a project to open it. Right-click: show its folder."));
    help->setObjectName ("projectHelp");
    help->setWordWrap (true);
    T::dress (help, [] { return QString ("color: %1; font-size: 12px; padding: 12px 14px;").arg (T::css (T::dim)); });
    list->addWidget (help);
}
void HubWindow::refreshMachine()
{
    stats.update();
    cpu->set (stats.cpuPercent());
    ram->set (stats.valid() ? 100 * stats.memUsedGB() / stats.memTotalGB() : 0);
    const double free = double (QStorageInfo (QDir::homePath()).bytesAvailable()) / 1.0e9;     // comme le Finder : 1 Go = un milliard
    disk->setText (tr ("%1 GB free").arg (std::lround (std::max (0.0, free))));
}
T::Choice HubWindow::themeChoice()
{
    const T::Choice c = T::choiceFrom (QSettings().value ("theme/hub").toString());
    return c == T::Choice::hub ? T::Choice::dark : c;
}
T::Choice HubWindow::appsChoice() { return T::choiceFrom (QSettings().value ("theme/apps", "hub").toString()); }
void HubWindow::applyTheme()
{
    T::tellSystem (themeChoice());
    T::wear (T::lookOf (themeChoice()), hubStyle);
    if (! T::shareChoice (appsChoice() == T::Choice::hub ? themeChoice() : appsChoice()) && message != nullptr) say (tr ("The other apps cannot be told: this file cannot be written: %1").arg (T::commonFile()));
}
void HubWindow::applySettings()
{
    coming->setVisible (QSettings().value ("window/coming", true).toBool());
    profile->setText (tr ("Profile <b style='color:%1'>%2</b>").arg (T::css (T::text), hub::profileName (hub::profile())));
}
void HubWindow::say (const QString& text)
{
    message->setText (text);
    T::dress (message, [] { return QString ("color: %1; font-size: 13px;").arg (T::css (T::orangeText)); });
    clearMessage.start();
}

// ------------------------------------------------------------------------------------------------ les gestes
void HubWindow::press (AppCard* card)
{
    refreshApps();                                   // elle a pu etre deplacee, ouverte ou quittee depuis
    if (card->state == AppCard::Opening) return;
    if (card->state == AppCard::Missing) { locateApp (card->app); return; }
    launchCard (card, {});
}
void HubWindow::launchCard (AppCard* card, const QStringList& arguments)
{
    const bool front = card->state == AppCard::Running;
    if (! front)
    {
        card->show (AppCard::Opening);
        say (tr ("Opening %1...").arg (card->app.name));
    }
    QPointer<HubWindow> self (this);
    launch (card->place, arguments, [self, card, front] (const QString& error)
    {
        if (! self) return;
        if (! error.isEmpty())
        {
            self->say (tr ("%1 could not be opened: %2").arg (card->app.name, error));
            if (! front) card->show (AppCard::Installed);
        }
        else if (front) self->say (tr ("%1 is already open").arg (card->app.name));
        else if (! card->place.endsWith (".app")) card->show (AppCard::Installed);   // un script : pas moyen de le suivre
    });
}
// DAW Pulses ouverte : on lui demande (elle pose ses questions : ca joue, pas enregistre). Fermee : on la lance avec le projet
void HubWindow::openProject (const hub::Project& p)
{
    if (daw.waiting()) return;
    refreshApps();
    AppCard* card = cards.front();                   // DAW Pulses
    const QString open = card->state == AppCard::Running ? card->place : hub::runningPlace (card->app, programs());
    if (! open.isEmpty())
    {
        say (tr ("Opening %1...").arg (p.name));
        QPointer<HubWindow> self (this);
        daw.open (p.file, [self, p, open] (DawLink::Answer a, const QString& why)
        {
            if (! self) return;
            if (a == DawLink::Silent)
            {
                self->say (tr ("DAW Pulses does not answer. Its version must be %1 or later to open a project from here").arg (kDawNeeded));
                return;
            }
            self->say (a == DawLink::Accepted ? tr ("%1: sent to DAW Pulses").arg (p.name) : tr ("DAW Pulses cannot open %1 now: %2").arg (p.name, why));
            self->launch (open, {}, [] (const QString&) {});     // sa fenetre devant : elle a peut-etre une question
        });
        return;
    }
    if (card->state == AppCard::Opening) { say (tr ("DAW Pulses is starting. Try again in a moment")); return; }
    if (card->state == AppCard::Missing) { say (tr ("DAW Pulses was not found: click Locate... first")); return; }
    if (const auto v = QVersionNumber::fromString (hub::versionOf (card->place)); ! v.isNull() && v < QVersionNumber::fromString (kDawNeeded))
    {
        say (tr ("This DAW Pulses is version %1. Install %2 or later to open a project from here").arg (v.toString(), kDawNeeded));
        return;
    }
    launchCard (card, { p.file });
    say (tr ("Opening %1 in DAW Pulses...").arg (p.name));
}
void HubWindow::locateApp (const hub::App& a)
{
    const QString path = choose (a);
    if (path.isEmpty()) return;
    if (path == QCoreApplication::applicationFilePath() || QCoreApplication::applicationDirPath().startsWith (path + "/"))
    {
        say (tr ("This is the Hub itself"));
        return;
    }
    hub::setPlace (a, path);
    refreshApps();
    say (tr ("%1 found. The Hub remembers its place").arg (a.name));
}
void HubWindow::openSettings()
{
    SettingsDialog d (this);
    d.exec();
    applySettings();
}
void HubWindow::openAbout()
{
    QMessageBox::about (this, tr ("About Fuzzy Hub"),
                        QString ("<h3>Fuzzy Hub %1</h3><p>%2, %3</p><p>Opens the apps of Fuzzy Turtle Software.</p>"
                                 "<p>Free software, GPLv3 license<br>fuzzyturtlesoftware@gmail.com</p>").arg (hubVersion(), hubVersionName(), hubVersionDate()));
}
void HubWindow::changeEvent (QEvent* e)
{
    if (e->type() == QEvent::ActivationChange && isActiveWindow())   // de retour sur le Hub : tout est peut-etre different
    {
        refreshApps();
        refreshProjects();
    }
    QMainWindow::changeEvent (e);
}
void HubWindow::closeEvent (QCloseEvent* e)
{
    QSettings().setValue ("window/place", saveGeometry());
    QMainWindow::closeEvent (e);
}
