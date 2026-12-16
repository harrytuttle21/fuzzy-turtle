// Fuzzy DAW Pulses — harnais des tests (vraie fenetre, sans ecran, faux moteur).
//
// Chaque test est un petit programme : il ouvre une vraie MainWindow (QT_QPA_PLATFORM=offscreen),
// sans Maschine et sans moteur audio. Un « faux moteur » ecoute le port OSC du moteur (57390)
// et garde les messages recus : on peut compter les notes jouees (/fuzzy/proto/hit), etc.
//
// Compiler et lancer : voir tests/README.md (ou tests/run.sh). Licence : GPLv3.
#pragma once

// Bibliotheques d'abord (avant le « #define private public » qui ne doit toucher que l'appli)
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <QtCore>
#include <QtGui>
#include <QtWidgets>
#include <QtNetwork>

// Les tests lisent et appellent les fonctions internes de la fenetre
#define private public
#define protected public
#include "main_window.h"
#include "note_repeat.h"
#include "pad_grid.h"
#include "maschine_link.h"
#include "project.h"
#include "arp_view.h"
#include "session.h"
#include "osc.h"
#include "piano_roll.h"
#include "pattern_view.h"
#include "scene_grid_view.h"
#include "step_view.h"
#include "transport.h"
#include "pattern_bar.h"
#include "multi_view.h"
#include "song_view.h"
#include "tracker_view.h"
#include "settings_dialog.h"
#undef private
#undef protected

#include <QApplication>
#include <QPainter>
#include <QElapsedTimer>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUdpSocket>

#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

namespace ft {

// ---------------------------------------------------------------- resultats
inline int& checks() { static int n = 0; return n; }
inline int& failures() { static int n = 0; return n; }

inline bool check (bool ok, const QString& what)
{
    ++checks();
    if (! ok)
        ++failures();
    std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toUtf8().constData());
    return ok;
}

inline void section (const char* title) { std::printf ("\n-- %s\n", title); }

inline int finish (const char* name)
{
    std::printf ("\n%s : %d controles, %d echec(s)\n", name, checks(), failures());
    return failures() == 0 ? 0 : 1;
}

// Laisse tourner Qt (signaux, timers, invokeMethod en file) pendant ms millisecondes
inline void wait (int ms)
{
    QElapsedTimer t;
    t.start();
    do
    {
        QApplication::processEvents (QEventLoop::AllEvents, 5);
        // objets a effacer (deleteLater) : processEvents ne le fait pas hors d'une vraie boucle ; sans cela,
        // Qt 6.12 laisse ses anciennes barres d'onglets a l'ecran (seulement dans les tests)
        QCoreApplication::sendPostedEvents (nullptr, QEvent::DeferredDelete);
        QThread::msleep (2);
    } while (t.elapsed() < ms);
}

// ---------------------------------------------------------------- faux moteur
struct OscMessage
{
    QString address;
    QVariantList args;
    qint64 ms = 0;                                    // instant de reception (depuis le debut)
    int arg (int i) const { return args.value (i).toInt(); }
};

class FakeEngine : public QObject
{
public:
    FakeEngine()
    {
        clock.start();
        ok = socket.bind (QHostAddress::LocalHost, EngineLink::kEnginePort);
        socket.setSocketOption (QAbstractSocket::ReceiveBufferSizeSocketOption, 4 << 20);
        QObject::connect (&socket, &QUdpSocket::readyRead, this, [this] { read(); });
    }
    void read()
    {
        while (socket.hasPendingDatagrams())
        {
            QByteArray data (int (socket.pendingDatagramSize()), 0);
            socket.readDatagram (data.data(), data.size());
            OscMessage m;
            if (fuzzy::osc::parse (data, m.address, m.args))
            {
                m.ms = clock.elapsed();
                messages.push_back (m);
            }
        }
    }
    void clear() { read(); messages.clear(); }
    std::vector<OscMessage> only (const QString& address)
    {
        read();
        std::vector<OscMessage> out;
        for (const auto& m : messages)
            if (m.address == address)
                out.push_back (m);
        return out;
    }
    int count (const QString& address) { return (int) only (address).size(); }
    // notes jouees (/fuzzy/proto/hit : son, velocite, note, groupe, ...) ; sound 0 = tous
    std::vector<OscMessage> hits (int sound = 0)
    {
        std::vector<OscMessage> out;
        for (const auto& m : only ("/fuzzy/proto/hit"))
            if (sound == 0 || m.arg (0) == sound)
                out.push_back (m);
        return out;
    }

    QUdpSocket socket;
    QElapsedTimer clock;
    std::vector<OscMessage> messages;
    bool ok = false;
};

// ---------------------------------------------------------------- la fenetre
// Reglages du test a part (« Fuzzy Turtle Software Test »), remis a zero a chaque fenetre
inline void resetSettings()
{
    QSettings().clear();
    QSettings().sync();
}

inline std::unique_ptr<MainWindow> makeWindow (bool fresh = true, int width = 1625, int height = 980)
{
    if (fresh)
        resetSettings();
    Options o;
    o.maschine = false;                               // pas de Maschine (w->maschine existe quand meme)
    o.engine = false;                                 // pas de vrai moteur...
    auto w = std::make_unique<MainWindow> (o);
    w->engine->process.start ("sleep", { "600" });    // ... mais « running() » = vrai
    w->engine->process.waitForStarted (2000);
    w->resize (width, height);
    w->show();
    wait (300);
    return w;
}

// Les sons du groupe jouent sans vrai sample
inline void giveInstruments (MainWindow& w, int group)
{
    for (int p = 1; p <= 16; ++p)
        w.state.hasInstrument[(size_t) session::State::index (group, p)] = true;
}

// ---------------------------------------------------------------- la Maschine (sans materiel)
inline void button (MainWindow& w, const QString& name, bool down = true, int ms = 30)
{
    w.onMaschineButton (name, down);
    wait (ms);
}

inline void press (MainWindow& w, const QString& name, int ms = 30)
{
    button (w, name, true, ms);
    button (w, name, false, ms);
}

inline void shift (MainWindow& w, bool down) { button (w, "shift", down); }

inline void pad (MainWindow& w, int p, bool down, int velocity = 100, int ms = 20)
{
    w.playPad (p, velocity, down);
    wait (ms);
}

// Ecrans de la Maschine en image (deux ecrans 480 x 272 cote a cote)
inline QImage toImage (const fuzzy::control::Canvas& c)
{
    using C = fuzzy::control::Canvas;
    QImage img (C::kWidth, C::kHeight, QImage::Format_RGB32);
    for (int y = 0; y < C::kHeight; ++y)
        for (int x = 0; x < C::kWidth; ++x)
        {
            const auto p = c.at (x, y);
            img.setPixel (x, y, qRgb (p.r, p.g, p.b));
        }
    return img;
}

inline QImage screens (MainWindow& w)
{
    fuzzy::control::Canvas left, right;
    w.mainScreenPainter (left, right);
    w.paintNoteRepeat (left, right);
    const QImage l = toImage (left), r = toImage (right);
    QImage both (l.width() * 2 + 8, l.height(), QImage::Format_RGB32);
    both.fill (Qt::darkGray);
    QPainter p (&both);
    p.drawImage (0, 0, l);
    p.drawImage (l.width() + 8, 0, r);
    return both;
}

// ---------------------------------------------------------------- boites et menus
// Le prochain menu qui s'ouvre : choisir l'action dont le texte commence par « text »
inline void pickInNextMenu (const QString& text, bool* found = nullptr)
{
    if (found)
        *found = false;
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [text, found, tries, poll]
    {
        if (auto* menu = qobject_cast<QMenu*> (QApplication::activePopupWidget()))
        {
            for (QAction* a : menu->actions())
                if (! a->isSeparator() && a->text().remove ('&').startsWith (text))
                {
                    if (found)
                        *found = true;
                    menu->close();
                    a->trigger();
                    return;
                }
            menu->close();
            return;
        }
        if (++*tries < 200)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}

// Le prochain menu : garde ses textes (et s'ils sont actifs), puis choisit « pick » (ou ferme si vide)
inline void readMenuAndPick (QStringList* texts, const QString& pick)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [texts, pick, tries, poll]
    {
        if (auto* menu = qobject_cast<QMenu*> (QApplication::activePopupWidget()))
        {
            QAction* chosen = nullptr;
            for (QAction* a : menu->actions())
                if (! a->isSeparator())
                {
                    if (texts)
                        *texts << a->text() + (a->isEnabled() ? "" : " (off)");
                    if (! pick.isEmpty() && a->text() == pick)
                        chosen = a;
                }
            // comme au clavier : l'action choisie en surbrillance, puis Entree (exec() la renvoie) ; sinon Echap
            if (chosen)
                menu->setActiveAction (chosen);
            QMetaObject::invokeMethod (menu, [menu, chosen]
            {
                QKeyEvent key (QEvent::KeyPress, chosen ? Qt::Key_Return : Qt::Key_Escape, Qt::NoModifier);
                QApplication::sendEvent (menu, &key);
            }, Qt::QueuedConnection);
            return;
        }
        if (++*tries < 200)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}

// La prochaine boite Oui / Non (ou autre) : cliquer le bouton demande
inline void answerNextBox (QMessageBox::StandardButton which = QMessageBox::Yes)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [which, tries, poll]
    {
        if (auto* box = qobject_cast<QMessageBox*> (QApplication::activeModalWidget()))
        {
            if (auto* b = box->button (which))
                b->click();
            else
                box->reject();
            return;
        }
        if (++*tries < 300)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}

// La prochaine boite de saisie : taper « text » puis OK
inline void typeInNextNameBox (const QString& text)
{
    auto tries = std::make_shared<int> (0);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [text, tries, poll]
    {
        if (auto* dlg = qobject_cast<QDialog*> (QApplication::activeModalWidget()))
        {
            if (auto* edit = dlg->findChild<QLineEdit*>())
                edit->setText (text);
            dlg->accept();
            return;
        }
        if (++*tries < 300)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}

inline QPushButton* findButton (QWidget& root, const QString& exactText)
{
    for (auto* b : root.findChildren<QPushButton*>())
        if (b->text() == exactText)
            return b;
    return nullptr;
}

// La barre d'onglets du haut (celle qui contient « Piano Roll »)
inline QTabBar* topTabs (QWidget& root)
{
    for (auto* bar : root.findChildren<QTabBar*>())
        for (int i = 0; i < bar->count(); ++i)
            if (bar->tabText (i).remove ('&') == "Piano Roll")
                return bar;
    return nullptr;
}

} // namespace ft

// main() commun : reglages a part, pas de tampon sur la sortie
#define FT_TEST_MAIN(NAME, ...)                                                         \
    int main (int argc, char** argv)                                                     \
    {                                                                                    \
        setvbuf (stdout, nullptr, _IONBF, 0);                                            \
        qputenv ("QT_QPA_PLATFORM", qgetenv ("QT_QPA_PLATFORM").isEmpty() ? "offscreen"  \
                                     : qgetenv ("QT_QPA_PLATFORM"));                     \
        QApplication app (argc, argv);                                                   \
        QApplication::setOrganizationName ("Fuzzy Turtle Software Test");                \
        QApplication::setApplicationName ("DAW Pulses Test");                            \
        std::printf ("%s\n", NAME);                                                      \
        __VA_ARGS__                                                                           \
        return ft::finish (NAME);                                                        \
    }
