// Fuzzy VJing Player — VJ1 : les videos image par image, la vraie image de sortie, la fenetre. Sans toucher aux vrais reglages. Licence : GPLv3.
#include "camera_linux.h"
#include "endurance.h"
#include "midi_dialog.h"
#include "optimize.h"
#include "output_dialog.h"
#include "pace.h"
#include "project.h"
#include "shape_panel.h"
#include "title_panel.h"
#include "style.h"
#include "views.h"
#include "vj_window.h"

#include <QAbstractItemView>
#include <QActionGroup>
#include <ableton/Link.hpp>
#include <QApplication>
#include <QMessageBox>
#include <QMenu>
#include <QLineEdit>
#include <QBuffer>
#include <QButtonGroup>
#include <linux/videodev2.h>
#include <cstring>
#include <thread>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QComboBox>
#include <QFontComboBox>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "fuzzy_control/decoder.h"
#include "fuzzy_control/lights.h"
#include <hidapi.h>
#include <libusb.h>
#include <deque>
#include <mutex>
#include <set>
#include <QCheckBox>
#include <QLabel>
#include <QListWidget>
#include <QSpinBox>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QProxyStyle>
#include <QScreen>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <random>

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const QString& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toUtf8().constData()); std::fflush (stdout); }
void section (const char* t) { std::printf ("\n-- %s\n", t); }
QString clip (const char* n) { return QString (CLIPS) + "/" + n; }
bool until (const std::function<bool()>& f, int ms = 8000) { return QTest::qWaitFor (f, ms); }
void wait (int ms) { QTest::qWait (ms); }
// Les clips « ramp » : l'image N a une luminosite de 16 + 6 N
int numberOf (const video::FramePtr& f)
{
    const auto at = (qsizetype (f->height / 2) * f->width + f->width / 2);
    if (f->kind == video::Frame::Bc1) { uchar p[3]; video::pixelOf (*f, f->width / 2, f->height / 2, p); return qRound (p[1] * 219.0 / 255 / 6); }
    if (f->kind == video::Frame::Rgba) return qRound (((uchar) f->plane[0][at * 4]) * 219.0 / 255 / 6);
    return qRound ((((uchar) f->plane[0][at]) - 16) / 6.0);
}
bool near (QColor c, int r, int g, int b, int e = 14) { return std::abs (c.red() - r) <= e && std::abs (c.green() - g) <= e && std::abs (c.blue() - b) <= e; }
QColor at (const QImage& i, double x, double y) { return i.isNull() ? QColor() : i.pixelColor (int (x * (i.width() - 1)), int (y * (i.height() - 1))); }
QJsonValue json (const QJsonObject& o, const QString& path)      // « a/b/0/c »
{
    QJsonValue v = o;
    for (const QString& k : path.split ('/')) { bool n = false; const int i = k.toInt (&n); v = n && v.isArray() ? v.toArray().at (i) : v.toObject().value (k); }
    return v;
}
// Une fausse Maschine : ces fonctions passent avant hidapi et libusb. Elle parle comme la vraie (rapports 1 et 2), et garde ce qu'elle recoit
struct hid_device_ { int pid; };
namespace fake
{
std::mutex lock;
std::set<int> plugged, taken;                         // modeles branches ; ecrans deja pris par une autre appli
std::deque<std::vector<unsigned char>> toRead;
std::vector<unsigned char> pads, buttons;             // derniers rapports de lumieres
std::atomic<int> images { 0 }, bytes { 0 }, writes { 0 }, opened { 0 };
hid_device_ device { 0 };
unsigned char report[42] {};
void send (std::vector<unsigned char> r) { const std::lock_guard g (lock); toRead.push_back (std::move (r)); }
void sendState() { report[0] = 1; send ({ report, report + 42 }); }
void bit (int b, bool on) { auto& r = report[1 + b / 8]; r = (unsigned char) (on ? r | 1 << b % 8 : r & ~(1 << b % 8)); sendState(); }
void knob (int n, int by) { int v = (report[10 + 2 * n] | report[11 + 2 * n] << 8) + by; v = (v % 1000 + 1000) % 1000; report[10 + 2 * n] = (unsigned char) (v & 255); report[11 + 2 * n] = (unsigned char) (v >> 8); sendState(); }
void wheel (int by) { report[11] = (unsigned char) ((report[11] + by) & 15); sendState(); }
void pad (int n, bool down)
{
    int id = 0;
    while (id < 15 && fuzzy::control::padNumberForId (id) != n) ++id;
    send ({ 2, (unsigned char) id, (unsigned char) (down ? 0x08 : 0x20), (unsigned char) (down ? 10 : 0) });
}
int padLight (int n) { const std::lock_guard g (lock); const int s = 1 + fuzzy::control::padLightSlot (n); return (int) pads.size() > s ? pads[(size_t) s] : -1; }
int light (const char* name) { const std::lock_guard g (lock); const auto s = fuzzy::control::lightSlot (name); return s && (int) buttons.size() > *s + 1 ? buttons[(size_t) *s + 1] : -1; }
}
extern "C" {
int hid_init() { return 0; }
int hid_exit() { return 0; }
hid_device_* hid_open (unsigned short, unsigned short pid, const wchar_t*) { const std::lock_guard g (fake::lock); if (fake::plugged.count (pid) == 0) return nullptr; fake::device.pid = pid; ++fake::opened; return &fake::device; }
void hid_close (hid_device_*) { --fake::opened; }
int hid_write (hid_device_* d, const unsigned char* b, size_t n)
{
    const std::lock_guard g (fake::lock);
    if (fake::plugged.count (d->pid) == 0) return -1;
    ++fake::writes;
    (b[0] == 0x81 ? fake::pads : fake::buttons).assign (b, b + n);
    return (int) n;
}
int hid_read_timeout (hid_device_* d, unsigned char* b, size_t, int)
{
    {
        const std::lock_guard g (fake::lock);
        if (fake::plugged.count (d->pid) == 0) return -1;
        if (! fake::toRead.empty()) { const auto r = fake::toRead.front(); fake::toRead.pop_front(); std::copy (r.begin(), r.end(), b); return (int) r.size(); }
    }
    std::this_thread::sleep_for (std::chrono::milliseconds (3));
    return 0;
}
int LIBUSB_CALL libusb_init (libusb_context** c) { *c = reinterpret_cast<libusb_context*> (&fake::device); return 0; }
void LIBUSB_CALL libusb_exit (libusb_context*) {}
libusb_device_handle* LIBUSB_CALL libusb_open_device_with_vid_pid (libusb_context*, uint16_t, uint16_t pid) { const std::lock_guard g (fake::lock); return fake::plugged.count (pid) ? reinterpret_cast<libusb_device_handle*> (&fake::device) : nullptr; }
void LIBUSB_CALL libusb_close (libusb_device_handle*) {}
libusb_device* LIBUSB_CALL libusb_get_device (libusb_device_handle*) { return nullptr; }
int LIBUSB_CALL libusb_get_active_config_descriptor (libusb_device*, libusb_config_descriptor**) { return -1; }
int LIBUSB_CALL libusb_claim_interface (libusb_device_handle*, int) { const std::lock_guard g (fake::lock); return fake::taken.count (fake::device.pid) ? -6 : 0; }
int LIBUSB_CALL libusb_release_interface (libusb_device_handle*, int) { return 0; }
int LIBUSB_CALL libusb_bulk_transfer (libusb_device_handle*, unsigned char, unsigned char*, int len, int* done, unsigned) { ++fake::images; fake::bytes += len; *done = len; return 0; }
}
// Comme sur un Mac : les onglets au milieu de leur barre, sauf si on dit le contraire
struct Centered : QProxyStyle
{
    int styleHint (StyleHint h, const QStyleOption* o, const QWidget* w, QStyleHintReturn* r) const override { return h == SH_TabBar_Alignment ? int (Qt::AlignCenter) : QProxyStyle::styleHint (h, o, w, r); }
};
QString text (QColor c) { return QString ("%1 %2 %3").arg (c.red()).arg (c.green()).arg (c.blue()); }
}

int main (int argc, char** argv)
{
    QStandardPaths::setTestModeEnabled (true);
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy test");
    QApplication::setApplicationName ("VJing test");
    app.setStyle (new Centered);
    app.setStyleSheet (vj::style());
    QTemporaryDir tmp;
    QSettings::setDefaultFormat (QSettings::IniFormat);
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, tmp.path());
    const QString shots = qEnvironmentVariable ("FUZZY_SHOTS", tmp.path());
    qputenv ("FUZZY_THEME_FILE", (tmp.path() + "/shared/theme.json").toUtf8());                 // jamais le vrai fichier du Hub
    const QSize hd (1920, 1080);

    // FUZZY_LONG=20 : a la place des tests, l'appli joue toute seule 20 minutes, cinq fois plus vite que l'essai de 2 heures, et montre son resume
    if (const int minutes = qEnvironmentVariableIntValue ("FUZZY_LONG"); minutes > 0)
    {
        VjWindow w;
        w.show();
        for (const char* n : { "ramp_h264.mp4", "ramp_hevc.mp4", "ramp_prores.mov", "ramp_hap.mov", "corner.mp4", "corner_turned.mp4", "still.png" }) w.openFiles ({ clip (n) });
        w.newShape();
        w.bank.addBank();
        w.bank.copyTo (0, 1);
        w.bank.copyTo (2, 1);
        w.newTitle();
        wait (3000);
        w.startTest (true);
        for (int s = 0; s < minutes * 40; ++s) { w.playAlone(); wait (1500); }
        std::printf ("%s\n", qPrintable (w.endurance.finish()));
        QFile table (w.endurance.path);
        if (table.open (QIODevice::ReadOnly)) std::printf ("%s\n", table.readAll().constData());
        return 0;
    }

    section ("1. Lire les videos");
    for (const char* n : { "ramp_h264.mp4", "ramp_hevc.mp4", "ramp_prores.mov", "ramp_hap.mov" })
    {
        video::Decoder d;
        QString error;
        bool ok = d.open (clip (n), hd, error);
        int count = 0;
        double last = -1;
        while (const auto f = ok ? d.next() : nullptr) { ok = ok && std::abs (numberOf (f) - count) <= 1 && f->time > last; last = f->time; ++count; }
        check (ok && count == 30 && d.atEnd() && std::abs (last - 29 / 30.0) < 0.002 && d.info().width == 320, QString ("%1 : les 30 images, dans l'ordre, a leur heure (%2) %3").arg (n, d.info().codec, error));
        const auto again = d.seek (0) ? d.next() : nullptr;
        check (again && numberOf (again) <= 1 && again->time < 0.001, "   retour au debut : la premiere image");
    }
    {
        QString error;
        video::Decoder d;
        check (! d.open (clip ("no.mp4"), hd, error) && error.contains ("not there"), "fichier absent : dit");
        QFile f (tmp.path() + "/bad.mp4");
        if (f.open (QIODevice::WriteOnly)) f.write (QByteArray (5000, 'x'));
        f.close();
        const bool refused = ! d.open (f.fileName(), hd, error);
        check (refused && error.contains ("Not a video"), "faux fichier video : refuse, sans plantage : " + error);
        const auto small = d.open (clip ("ramp_h264.mp4"), { 160, 90 }, error) ? d.next() : nullptr;
        check (small && small->width == 160 && small->height == 90 && numberOf (small) == 0 && std::abs (small->aspect() - 16 / 9.0) < 0.01, "plus grande que la sortie : reduite, sans etre deformee");
        check (d.open (clip ("corner_turned.mp4"), hd, error) && d.info().width == 180 && d.info().height == 320 && d.next()->quarter % 2 == 1, "video de telephone : debout");
    }

    section ("2. Le depart et les boucles");
    {
        QString error;
        const auto c = video::prepare (clip ("ramp_h264.mp4"), hd, error);
        check (c && c->first.size() == 8 && ! c->complete, "8 images attendent en memoire");
        video::Player p (c, true, 1);
        check (numberOf (p.advance (0)) == 0, "la premiere image est la tout de suite");
        bool ok = true;
        for (int i = 1; i <= 95 && ok; ++i)                     // plus de 3 tours, un pas par image
        {
            wait (6);
            const int n = numberOf (p.advance (1 / 30.0));
            if (std::abs (n - i % 30) > 1) { ok = false; std::printf ("       pas %d : image %d\n", i, n); }
        }
        check (ok, "95 images : 3 boucles sans trou ni saut");
        video::Player fast (c, true, 2);
        wait (50);
        for (int i = 0; i < 5; ++i) { wait (6); fast.advance (1 / 30.0); }
        check (std::abs (numberOf (fast.advance (0)) - 10) <= 1, "vitesse 200 % : 10 images en 5 pas");
        video::Player one (c, false, 1);
        for (int i = 0; i < 60; ++i) { wait (4); one.advance (1 / 30.0); }
        check (numberOf (one.advance (1)) == 29 && ! one.late(), "Once : la derniere image reste");
        one.setLoop (true);
        wait (60);
        for (int i = 0; i < 5; ++i) { wait (6); one.advance (1 / 30.0); }
        check (numberOf (one.advance (0)) <= 6, "puis Loop : repart du debut");
        const auto s = video::prepare (clip ("still.png"), hd, error);
        check (s && s->complete && s->first.size() == 1, "image fixe : tout est en memoire");
        video::Player still (s, true, 1);
        for (int i = 0; i < 50; ++i) still.advance (0.1);
        check (still.stopped() && ! still.late(), "   et aucun travail ensuite");
        // Un disque retire pendant le jeu
        const QString copy = tmp.path() + "/gone.mp4";
        QFile::copy (clip ("ramp_h264.mp4"), copy);
        const auto g = video::prepare (copy, hd, error);
        QFile::remove (copy);
        video::Player gone (g, true, 1);
        wait (50);
        for (int i = 0; i < 30; ++i) gone.advance (1 / 30.0);
        check (gone.failed() && numberOf (gone.advance (1)) == 7, "fichier disparu : la derniere image connue reste");
    }

    section ("2 a. Optimize for live : la copie HAP");
    const QString live = tmp.path() + "/live";
    const auto make = [] (const QString& from, const QString& to) { optimize::Job j; j.from = from; j.to = to; j.run(); return j.error; };
    {
        const QString copy = live + "/ramp.mov";
        QString error = make (clip ("ramp_h264.mp4"), copy);
        video::Decoder d;
        const bool open = error.isEmpty() && d.open (copy, { 160, 90 }, error);
        check (open && d.info().direct && d.info().frames == 30 && d.info().width == 320 && std::abs (d.info().fps - 30) < 0.01 && std::abs (d.info().length - 1) < 0.01 && d.info().codec == "HAP", "30 images, 320 x 180, 30 par seconde, en HAP " + error);
        bool ok = open;
        int count = 0;
        while (const auto f = ok ? d.next() : nullptr) { ok = f->kind == video::Frame::Bc1 && numberOf (f) == count && std::abs (f->time - count / 30.0) < 1e-3; ++count; }
        check (ok && count == 30 && d.atEnd(), "   dans l'ordre, chacune a son heure, sans etre reduite");
        for (const int n : { 29, 28, 3, 4, 17, 0, 29 }) { const auto f = d.at (n); ok = ok && f && numberOf (f) == n; }
        check (ok && ! d.at (30) && ! d.at (-1), "   n'importe quelle image, dans n'importe quel ordre");
        const qint64 expected = optimize::bytesFor (d.info());
        check (std::abs (QFileInfo (copy).size() - expected) < expected / 50, QString ("   taille annoncee : %1 octets, vraie : %2").arg (expected).arg (QFileInfo (copy).size()));
        // Le meme fichier, lu cette fois par le lecteur HAP de FFmpeg, comme le ferait un autre logiciel
        video::Decoder other;
        ok = other.open (copy, hd, error, nullptr, true, true) && ! other.info().direct;
        count = 0;
        while (const auto f = ok ? other.next() : nullptr) { ok = f->kind == video::Frame::Rgba && std::abs (numberOf (f) - count) <= 1; ++count; }
        check (ok && count == 30, "   un autre lecteur HAP le lit aussi");
        const auto whole = video::unpacked (*d.at (12));
        check (whole->kind == video::Frame::Rgba && numberOf (whole) == 12 && whole->bytes() == 320 * 180 * 4, "   depliee pour une carte graphique qui ne connait pas le HAP");
    }
    {
        // Couleurs, video de telephone, taille qui n'est pas un multiple de 4, image avec transparence
        const auto colour = [] (const video::FramePtr& f, double x, double y) { uchar p[3] {}; if (f) video::pixelOf (*f, int (x * f->width), int (y * f->height), p); return QColor (p[0], p[1], p[2]); };
        QString error = make (clip ("corner_turned.mp4"), live + "/turned.mov");
        video::Decoder d;
        const bool open = d.open (live + "/turned.mov", hd, error) && d.info().direct;
        const auto f = open ? d.next() : nullptr;
        check (f && f->width == 180 && f->height == 320 && f->quarter == 0 && near (colour (f, 0.25, 0.75), 0, 0, 255) && near (colour (f, 0.75, 0.25), 255, 0, 0), "video de telephone : debout, bonnes couleurs (" + text (colour (f, 0.25, 0.75)) + " / " + text (colour (f, 0.75, 0.25)) + ")");
        QImage odd (101, 51, QImage::Format_ARGB32);
        odd.fill (QColor (0, 200, 0, 128));
        odd.save (tmp.path() + "/odd.png");
        error = make (tmp.path() + "/odd.png", live + "/odd.mov");
        video::Decoder o;
        const auto g = o.open (live + "/odd.mov", hd, error) ? o.next() : nullptr;
        check (g && g->width % 4 == 0 && g->height % 4 == 0 && std::abs (g->aspect() - 101 / 51.0) < 0.01 && near (colour (g, 0.5, 0.5), 0, 100, 0), "taille impaire : proportions gardees ; transparence : sur du noir " + error);
        QImage big (2560, 1440, QImage::Format_RGB32);
        big.fill (Qt::red);
        big.save (tmp.path() + "/big.png");
        error = make (tmp.path() + "/big.png", live + "/big.mov");
        video::Decoder b;
        const auto h = b.open (live + "/big.mov", hd, error) ? b.next() : nullptr;
        check (h && h->width == 1920 && h->height == 1080 && near (colour (h, 0.99, 0.99), 255, 0, 0), "plus grande que 1080p : reduite " + error);
    }
    {
        optimize::Job j;
        j.from = clip ("ramp_h264.mp4");
        j.to = live + "/stopped.mov";
        j.paused = true;
        std::thread t ([&j] { j.run(); });
        wait (300);
        const double before = j.done;
        j.stop = true;
        t.join();
        check (before == 0 && j.error == "stopped" && ! QFile::exists (j.to) && ! QFile::exists (j.to + ".part"), "en pause : n'avance pas ; arretee : rien ne reste");
        check (! make (clip ("no.mp4"), live + "/no.mov").isEmpty() && ! make (tmp.path() + "/bad.mp4", live + "/bad.mov").isEmpty() && QDir (live).entryList ({ "no*", "bad*" }).isEmpty(), "fichier absent ou illisible : dit, rien ne reste");
        QFile full ("/dev/full");
        if (full.exists() && QFile::link ("/dev/full", live + "/full.mov.part")) check (! make (clip ("ramp_h264.mp4"), live + "/full.mov").isEmpty() && ! QFile::exists (live + "/full.mov"), "disque plein : dit, pas de fichier a moitie");
        // Un fichier coupe (cle USB retiree pendant une copie)
        QFile::copy (live + "/ramp.mov", live + "/cut.mov");
        QFile::resize (live + "/cut.mov", QFileInfo (live + "/ramp.mov").size() / 2);
        QString error;
        check (video::prepare (live + "/cut.mov", hd, error) == nullptr, "copie coupee en deux : refusee sans plantage, l'original jouera");
    }

    section ("2 b. A l'envers");
    {
        QString error;
        const auto c = video::prepare (live + "/ramp.mov", hd, error);
        check (c && c->reversible() && c->last.size() == 8 && numberOf (c->last[0]) == 29 && numberOf (c->last[7]) == 22, "les 8 dernieres images attendent aussi en memoire");
        const auto run = [] (video::Player& p, int from, int step, int images, int count)
        {
            for (int i = 1; i <= images; ++i)
            {
                until ([&] { return ! p.late(); }, 50);
                wait (4);
                if (numberOf (p.advance (1 / 30.0)) != ((from + step * i) % count + count) % count) return i;
            }
            return 0;
        };
        video::Player p (c, true, 1, true);
        check (numberOf (p.advance (0)) == 29, "part de la derniere image, tout de suite");
        int wrong = run (p, 29, -1, 95, 30);
        check (wrong == 0, QString ("95 images en arriere, plus de 3 tours, sans en sauter (%1)").arg (wrong));
        const int here = numberOf (p.advance (0));
        p.setReverse (false);
        check (numberOf (p.advance (0)) == here, "demi-tour : repart de l'image qu'on voit");
        wrong = run (p, here, 1, 40, 30);
        p.setReverse (true);
        const int there = numberOf (p.advance (0));
        const int again = run (p, there, -1, 40, 30);
        check (wrong == 0 && again == 0, QString ("   vers l'avant, puis encore en arriere (%1, %2)").arg (wrong).arg (again));
        video::Player once (c, false, 2, true);
        for (int i = 0; i < 60; ++i) { wait (4); once.advance (1 / 30.0); }
        check (numberOf (once.advance (0)) == 0 && ! once.late(), "« Once » a l'envers : s'arrete sur la premiere image");
        once.setReverse (false);
        for (int i = 0; i < 6; ++i) { wait (8); once.advance (1 / 30.0); }
        check (numberOf (once.advance (0)) >= 5, "   demi-tour a la fin : elle repart vers l'avant");
        const auto h264 = video::prepare (clip ("ramp_h264.mp4"), hd, error);
        video::Player no (h264, true, 1, true);
        no.setReverse (true);
        check (! h264->reversible() && numberOf (no.advance (0)) == 0, "video pas optimisee : joue a l'endroit");
        std::mt19937 dice (3);
        video::Player wild (c, true, 1, true);
        for (int i = 0; i < 400; ++i) { if (dice() % 3 == 0) wild.setReverse (dice() % 2); if (dice() % 9 == 0) wild.setLoop (dice() % 2); wild.advance (0.01 * (dice() % 9)); if (dice() % 20 == 0) wait (1); }
        check (! wild.failed(), "400 gestes au hasard : toujours en vie");
    }

    section ("2 bis. Le tempo et la limite des flashs");
    {
        beat::Clock c;
        c.setBpm (120, 0);
        int starts = 0;
        double before = -10;
        for (int f = 0; f < 600; ++f) { const double t = f / 60.0; c.step (t, 1); if (c.started() != before) { before = c.started(); ++starts; } }
        check (starts == 20, QString ("120 BPM : 20 temps en 10 s (%1)").arg (starts));
        check (beat::heldBeats (120, 1) == 1 && beat::heldBeats (180, 1) == 2 && beat::heldBeats (240, 1) == 2 && beat::heldBeats (240, 4) == 4, "au-dela de 3 par seconde : un temps sur deux");
        // Le pire public possible : 400 parties, tempo et Tap au hasard, 30 ou 60 images par seconde
        std::mt19937 dice (7);
        const auto pick = [&dice] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (dice); };
        int worst = 0, flashes = 0;
        for (int game = 0; game < 400; ++game)
        {
            beat::Clock k;
            k.setBpm (pick (40, 240), 0);
            const double step = game % 2 ? 1 / 30.0 : 1 / 60.0;
            const int every = 1 << (game % 3);
            std::vector<double> at;
            bool lit = false;
            double pulse = -10;
            for (double t = 0; t < 20; t += step)
            {
                if (pick (0, 1) < 0.05) k.align (t);
                if (pick (0, 1) < 0.02) k.setBpm (pick (40, 240), t);
                k.step (t, every);
                const bool now = k.flash (t) > 0.5, beatNow = k.started() != pulse;
                flashes += now && ! lit;
                if ((now && ! lit) || beatNow) { if (at.empty() || at.back() != t) at.push_back (t); }     // strobe et effets « Beat » ensemble
                lit = now;
                pulse = k.started();
            }
            for (size_t i = 0; i < at.size(); ++i)
            {
                int n = 0;
                for (size_t j = i; j < at.size() && at[j] < at[i] + 1; ++j) ++n;
                worst = std::max (worst, n);
            }
        }
        check (worst <= 3 && flashes > 1000, QString ("400 parties au hasard, Tap compris : jamais plus de %1 flashs dans une seconde").arg (worst));
        beat::Tap tap;
        std::optional<double> b;
        for (int i = 0; i < 6; ++i) b = tap.hit (10 + i * 0.5 + (i % 2 ? 0.01 : 0));
        check (b && std::abs (*b - 120) < 1, "Tap : 120 BPM, meme un peu a cote");
        check (! tap.hit (30) && ! tap.hit (30.4) && std::abs (*tap.hit (30.8) - 150) < 0.2, "apres une pause : un nouveau tempo");
        beat::Clock d;
        d.setBpm (100, 0);
        const double p = d.beats (7.3);
        d.setBpm (140, 7.3);
        check (std::abs (d.beats (7.3) - p) < 1e-9, "changer de tempo ne saute pas dans la mesure");
    }

    QFile::remove (project::sessionFile());
    {
        // La 0.2 gardait sa banque dans les reglages
        QSettings q;
        q.beginWriteArray ("bank", 16);
        q.setArrayIndex (4);
        q.setValue ("path", clip ("still.png"));
        q.setValue ("loop", false);
        q.setValue ("speed", 80);
        q.endArray();
        q.sync();
        VjWindow old;
        check (old.bank.at (4).name == "still" && ! old.bank.at (4).loop && old.bank.at (4).speed == 80 && old.isUnsaved(), "3 bis : la banque de la 0.2 est reprise");
        q.clear();
    }
    QFile::remove (project::sessionFile());

    section ("2 bis b. L'horloge MIDI recue");
    {
        // L'horloge de DAW Pulses (prototypes/pad-sound/midi_bridge.h, run) : un fil qui se reveille toutes les 0,5 ms, rattrape
        // un petit retard par un paquet, et abandonne ce qui depasse 4 coups. Ici en temps simule, avec des reveils en retard
        struct Sender
        {
            double t = 0, nextTick = 0, bpm = 120;
            std::mt19937 dice { 5 };
            double jitter = 0.0015;
            void until (double end, const std::function<void (double)>& tick)
            {
                while (t < end)
                {
                    t += 0.0005 + std::uniform_real_distribution<double> (0, jitter) (dice);
                    const double interval = 60 / (bpm * 24);
                    if (t < nextTick) continue;
                    tick (t);
                    nextTick += interval;
                    if (t - nextTick > interval * 4) nextTick = t + interval;
                }
            }
        };
        double worstTempo = 0, worstBeat = 0;
        bool locked = true;
        for (const double bpm : { 60.0, 87.0, 120.0, 128.0, 140.5, 174.0, 240.0 })
        {
            Sender d;
            d.bpm = bpm;
            beat::Follow f;
            f.start();
            for (double end = 0.1; end < 20; end += 0.1)
            {
                d.until (end, [&] (double t) { f.tick (t); });
                if (end < 2.5) continue;
                locked = locked && f.locked (end);
                worstTempo = std::max (worstTempo, std::abs (f.bpm() - bpm));
                worstBeat = std::max (worstBeat, std::abs (f.beats (end) - end * bpm / 60) * 60 / bpm);
            }
        }
        check (locked && worstTempo < 0.15 && worstBeat < 0.004, QString ("de 60 a 240 BPM : tempo a %1 pres, temps a %2 ms pres").arg (worstTempo, 0, 'f', 2).arg (worstBeat * 1000, 0, 'f', 1));

        const auto change = [] (double from, double to)          // ce qu'il faut pour retrouver le temps apres un changement
        {
            Sender d;
            beat::Follow f;
            d.bpm = from;
            f.start();
            long long sent = 0;
            const auto tick = [&] (double t) { f.tick (t); ++sent; };
            d.until (5, tick);
            d.bpm = to;
            double good = 0;
            for (double end = 5.05; end < 12; end += 0.05)
            {
                d.until (end, tick);
                const double truth = (double (sent) - 1 + (end - (d.nextTick - 60 / (to * 24))) * to * 24 / 60) / 24;
                if (! f.locked (end)) return 99.0;
                if (std::abs (f.bpm() - to) > 0.5 || std::abs (f.beats (end) - truth) > 0.02) good = end;
            }
            return good - 5;
        };
        const double a = change (120, 122), b = change (120, 90), c = change (100, 174), d2 = change (174, 87);
        check (std::max ({ a, b, c, d2 }) < 1.6, QString ("changement de tempo : suivi en %1, %2, %3, %4 s, sans jamais lacher").arg (a, 0, 'f', 2).arg (b, 0, 'f', 2).arg (c, 0, 'f', 2).arg (d2, 0, 'f', 2));
        {
            Sender d;
            beat::Follow f;
            f.start();
            d.until (6, [&] (double t) { f.tick (t); });
            const auto off = [&] (double at) { return std::abs (f.beats (at) - at * 2); };
            d.t = 6.08;                                          // l'ordinateur s'arrete 80 ms : un paquet, rien de perdu
            d.until (7, [&] (double t) { f.tick (t); });
            const double burst = off (7);
            d.t = 7.3;                                           // 300 ms : DAW Pulses abandonne une dizaine de coups
            d.until (9, [&] (double t) { f.tick (t); });
            check (burst < 0.01 && off (9) < 0.06 && std::abs (f.bpm() - 120) < 0.3, QString ("l'ordinateur s'arrete 80 puis 300 ms : le temps est encore bon (%1 et %2 temps d'ecart)").arg (burst, 0, 'f', 3).arg (off (9), 0, 'f', 3));
            check (f.locked (9.3) && ! f.locked (9.7) && f.isSure(), "plus rien depuis une demi-seconde : l'horloge est perdue");
            f.tick (12);
            check (! f.locked (12) && ! f.isSure(), "   et si elle revient sans Start, on ne pretend pas savoir ou est le temps");
            d.t = d.nextTick = 12;
            f.place (10.4, 12.0, false);
            d.until (14, [&] (double t) { f.tick (t); });
            check (f.locked (14), "   mais le tempo est suivi de nouveau");
            f.start (96);
            check (std::abs (f.beats (14) - 4) < 0.05, "reprendre au milieu du morceau : la bonne mesure");
        }
        // Le public d'abord : horloge folle, Start et Tap au hasard, jamais plus de 3 departs dans une seconde
        std::mt19937 dice (23);
        const auto pick = [&dice] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (dice); };
        int worst = 0, all = 0;
        for (int game = 0; game < 200; ++game)
        {
            beat::Clock k;
            beat::Follow f;
            double interval = 60 / (pick (30, 500) * 24), next = 0, last = -10;
            std::vector<double> at;
            for (double t = 0; t < 20; t += 1 / 60.0)
            {
                while (next < t) { if (pick (0, 1) > 0.02) f.tick (next); next += interval * pick (0.6, 1.4); }
                if (pick (0, 1) < 0.01) interval = 60 / (pick (30, 500) * 24);
                if (pick (0, 1) < 0.02) f.start (int (pick (0, 400)));
                if (f.locked (t))
                {
                    if (pick (0, 1) < 0.02) f.place (std::round (f.beats (t)), t, true);
                    k.sync (f.bpm(), f.beats (t), t);
                }
                k.step (t, 1);
                if (k.started() != last) { last = k.started(); at.push_back (t); ++all; }
            }
            for (size_t i = 0; i < at.size(); ++i) { int n = 0; for (size_t j = i; j < at.size() && at[j] < at[i] + 1; ++j) ++n; worst = std::max (worst, n); }
        }
        check (worst <= 3 && all > 2000, QString ("horloge folle, Start et Tap au hasard : jamais plus de %1 flashs dans une seconde").arg (worst));
    }

    section ("2 ter. La cadence");
    for (const int rate : { 30, 60 })
        for (const double late : { 0.0, 3.0, 8.0 })                  // ms de retard au reveil, plus ou moins la moitie ; 5 ms de dessin
        {
            std::mt19937 dice (7);
            std::uniform_real_distribution<double> r (late * 0.0005, late * 0.0015);
            Pace pace;
            double t = 0;
            int n = 0;
            while (t < 60) { t = std::max (t, pace.due) + r (dice); pace.next (t, 1.0 / rate); t += 0.005; ++n; }
            check (std::abs (n / 60.0 - rate) < 0.1, QString ("%1 images par seconde, reveils en retard de %2 ms : %3").arg (rate).arg (late).arg (n / 60.0, 0, 'f', 1));
        }
    {
        Pace pace;
        pace.next (0, 0.02);
        pace.next (3, 0.02);                                        // l'ordinateur a dormi 3 secondes
        check (pace.due == 3, "apres un long arret : une image tout de suite, puis la cadence, pas 150 images d'un coup");
    }

    section ("2 quater. Le vrai moteur, avec des reveils en retard");
    {
        Engine e;                                                   // vide : ici le dessin est fait par le processeur, il ne doit pas compter
        double fps = 0;
        QObject::connect (&e, &Engine::measured, &app, [&fps] (double f) { fps = f; });
        const auto measure = [&]
        {
            double best = 0;                                        // une machine de test occupee peut rater une seconde
            for (int i = 0; i < 4; ++i) { fps = 0; until ([&] { return fps > 0; }); if (i > 0) best = std::max (best, fps); }
            return best;
        };
        e.start (Engine::Share);
        const double calmRate = measure();
        e.wakeLateForTest = 8;
        const double lateRate = measure();
        e.stop();
        check (std::abs (calmRate - 30) < 1.2 && std::abs (lateRate - 30) < 1.2, QString ("30 images par seconde : %1, et avec 8 ms de retard a chaque reveil : %2").arg (calmRate, 0, 'f', 1).arg (lateRate, 0, 'f', 1));
    }

    section ("2 quinquies. Ne pas travailler pour rien (VJ7c)");
    {
        const QByteArray was = qgetenv ("FUZZY_VJ_RENDER");
        qputenv ("FUZZY_VJ_RENDER", "null");                        // sans dessin : la cadence seule, meme sur une machine lente
        QWindow to;
        to.resize (320, 180);
        to.show();
        Engine e;
        double fps = 0;
        QObject::connect (&e, &Engine::measured, &app, [&fps] (double f) { fps = f; });
        struct Seen { double fps = 0, wanted = 0, a = 0, b = 0; };
        const auto measure = [&]                                    // la meilleure de trois secondes, apres une seconde de changement
        {
            Seen r;
            for (int i = 0; i < 4; ++i)
            {
                const int a = e.drawnOf (0), b = e.drawnOf (1);
                fps = 0;
                until ([&] { return fps > 0; });
                if (i > 0 && fps > r.fps) r = { fps, e.wanted(), double (e.drawnOf (0) - a), double (e.drawnOf (1) - b) };
            }
            return r;
        };
        const auto say = [] (const Seen& r) { return QString ("%1 images par seconde (attendues %2), A dessinee %3 fois, B %4").arg (r.fps, 0, 'f', 1).arg (r.wanted, 0, 'f', 1).arg (r.a).arg (r.b); };
        const auto is = [] (double v, double want) { return std::abs (v - want) < 0.07 * want; };
        e.start (Engine::Full);
        e.setFade (0.5);
        const Seen off = measure();
        check (is (off.fps, 30) && is (off.wanted, 30), "Full, sortie eteinte : " + say (off));
        const bool open = e.attach (&to);
        e.setVisible (true);
        const Seen on = measure();
        check (open && is (on.fps, 60) && is (on.wanted, 60) && is (on.a, 60) && is (on.b, 60), "sortie allumee : " + say (on));
        e.setFade (0);
        const Seen left = measure();
        check (is (left.fps, 60) && is (left.a, 60) && is (left.b, 30), "crossfader sur A : " + say (left));
        e.setFade (1);
        const Seen right = measure();
        check (is (right.fps, 60) && is (right.a, 30) && is (right.b, 60), "crossfader sur B : " + say (right));
        e.setFade (0.001);
        const Seen almost = measure();
        check (is (almost.a, 60) && is (almost.b, 60), "crossfader a peine bouge, les deux : " + say (almost));
        e.setVisible (false);
        const Seen hidden = measure();
        check (is (hidden.fps, 30) && is (hidden.wanted, 30), "fenetre de sortie cachee : " + say (hidden));
        e.setVisible (true);
        for (const auto p : { Engine::Share, Engine::Standard })
        {
            e.setPower (p);
            e.setFade (0);
            const Seen r = measure();
            check (is (r.fps, 30) && is (r.wanted, 30) && is (r.a, 30) && is (r.b, 30), QString (p == Engine::Share ? "Share" : "Standard") + " ne change pas : " + say (r));
        }
        e.detach();
        e.stop();
        if (was.isEmpty()) qunsetenv ("FUZZY_VJ_RENDER"); else qputenv ("FUZZY_VJ_RENDER", was);

        // L'apercu, dessine plus vite : le meme, coins ronds compris, qu'avec la decoupe ronde sur toute l'image
        int worst = 0;
        QImage noise (640, 360, QImage::Format_RGBA8888);
        for (int y = 0; y < 360; ++y) for (int x = 0; x < 640; ++x) noise.setPixelColor (x, y, QColor::fromHsv ((x * 3 + y) % 360, 120 + y % 130, 120 + x % 130));
        for (const double scale : { 1.0, 2.0 })
            for (const QSize size : { QSize (320, 180), QSize (333, 200), QSize (611, 340) })
                for (const bool empty : { false, true })
                {
                    Preview v (QColor (255, 140, 0));
                    v.resize (size);
                    if (! empty) v.image = noise;
                    const auto blank = [&] { QImage i (size * scale, QImage::Format_ARGB32_Premultiplied); i.setDevicePixelRatio (scale); i.fill (QColor (40, 44, 52)); return i; };
                    QImage got = blank(), want = blank();
                    v.render (&got, {}, {}, QWidget::DrawChildren);
                    {
                        QPainter p (&want);
                        p.setRenderHints (QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
                        const QSize s = QSize (16, 9).scaled (size, Qt::KeepAspectRatio);
                        const QRect r ({ (size.width() - s.width()) / 2, size.height() - s.height() }, s);
                        QPainterPath round;
                        round.addRoundedRect (QRectF (r).adjusted (1, 1, -1, -1), 6, 6);
                        p.setClipPath (round);
                        p.fillRect (r, Qt::black);
                        if (! empty) p.drawImage (r, noise);
                        p.setClipping (false);
                        p.setPen (QPen (QColor (255, 140, 0), 2));
                        p.drawPath (round);
                    }
                    for (int y = 0; y < got.height(); ++y) for (int x = 0; x < got.width(); ++x) { const QColor a = got.pixelColor (x, y), b = want.pixelColor (x, y); worst = std::max ({ worst, std::abs (a.red() - b.red()), std::abs (a.green() - b.green()), std::abs (a.blue() - b.blue()) }); }
                }
        check (worst <= 6, QString ("apercus : les memes images qu'avant, coins ronds compris (ecart le plus grand %1 sur 255)").arg (worst));
    }

    section ("2 c. MIDI : les messages et les touches");
    const auto msg = [] (int a, int b, int c, const char* device = "Test") { const unsigned char bytes[3] { (unsigned char) a, (unsigned char) b, (unsigned char) c }; return *midi::parse (device, bytes, 3); };
    {
        const auto ok = [] (std::initializer_list<unsigned char> l) { const std::vector<unsigned char> v (l); return midi::parse ("x", v.data(), v.size()); };
        const auto on = ok ({ 0x93, 48, 100 }), off = ok ({ 0x93, 48, 0 }), off2 = ok ({ 0x83, 48, 64 }), cc = ok ({ 0xB0, 7, 127 }), bend = ok ({ 0xE0, 127, 127 }), pc = ok ({ 0xC1, 4 });
        check (on && on->down && on->channel == 4 && on->number == 48 && off && ! off->down && off2 && ! off2->down && on->key() == off->key() && on->key() == off2->key(), "note, et ses deux facons d'etre relachee");
        check (cc && cc->isKnob() && cc->value == 1 && bend && bend->value == 1 && pc && pc->kind == midi::Message::Program, "potentiometre, molette, programme");
        check (! ok ({ 0xF8 }) && ! ok ({ 0x90, 48 }) && ! ok ({ 0x90, 200, 10 }) && ! ok ({ 0xB0, 123, 0 }) && ! ok ({}) && ! ok ({ 12, 34, 56 }), "horloge, message coupe ou abime : ignores");
        check (midi::nameOfNote (36) == "C1" && midi::nameOfNote (60) == "C3" && midi::nameOfKey (msg (0x91, 48, 1, "nano|x").key()).endsWith ("key C2 (48), channel 2"), "noms des notes, comme sur la Maschine");
        midi::Map map;
        check (map.commandOf (msg (0x90, 36, 90)) == "clip1" && map.commandOf (msg (0x99, 51, 90)) == "clip16" && map.commandOf (msg (0x90, 52, 90)).isEmpty() && map.commandOf (msg (0xB0, 36, 90)).isEmpty(), "16 clips sur 16 notes, prets d'avance");
        map.learn (msg (0x90, 40, 90), "panic");
        check (map.commandOf (msg (0x90, 40, 90)) == "panic" && map.commandOf (msg (0x90, 40, 90, "Other")) == "clip5" && map.commandOf (msg (0x91, 40, 90)) == "clip5", "ce qui est appris passe avant, pour cet appareil et ce canal");
        map.learn (msg (0x90, 41, 90), "panic");
        map.learn (msg (0x90, 41, 90, "Other"), "panic");
        check (map.all().size() == 2 && map.commandOf (msg (0x90, 40, 90)) == "clip5", "une seule touche par commande et par appareil");
        map.notes = false;
        check (map.commandOf (msg (0x90, 36, 90)).isEmpty() && map.commandOf (msg (0x90, 41, 90)) == "panic", "sans les 16 notes : seulement ce qui est appris");
        check (map.edge (msg (0x90, 41, 90)) == 1 && map.edge (msg (0x90, 41, 0)) == -1 && map.edge (msg (0x90, 41, 0)) == 0 && map.edge (msg (0x90, 41, 9)) == 1 && map.edge (msg (0x90, 41, 9)) == 1, "appui, relachement ; relachement perdu : l'appui suivant compte");
        check (map.edge (msg (0xB0, 9, 100)) == 1 && map.edge (msg (0xB0, 9, 120)) == 0 && map.edge (msg (0xB0, 9, 10)) == -1, "potentiometre en guise de bouton");
        // Un groupe de DAW Pulses : port « Fuzzy », une note de batterie par pad
        midi::Map pulses;
        bool all = true;
        QSet<QString> seen;
        for (int pad = 1; pad <= 16; ++pad) { const QString c = pulses.commandOf (msg (0x9F, midi::Map::noteOfPad (pad), 100, "Fuzzy")); all &= c == QString ("clip%1").arg (pad); seen << c; }
        check (all && seen.size() == 16 && pulses.commandOf (msg (0x9F, 42, 100, "engine:Fuzzy")) == "clip3" && pulses.commandOf (msg (0x9F, 40, 100, "Fuzzy")).isEmpty() && pulses.commandOf (msg (0x9F, 42, 100)) == "clip7", "un groupe de DAW Pulses : ses 16 pads lancent les 16 clips ; les autres appareils ne changent pas");
        pulses.groupChannel = 16;
        check (pulses.commandOf (msg (0x9F, 36, 100, "Fuzzy")) == "clip1" && pulses.commandOf (msg (0x90, 36, 100, "Fuzzy")).isEmpty(), "   un seul canal : les autres groupes en MIDI ne lancent rien");
        pulses.learn (msg (0x9F, 36, 100, "Fuzzy"), "strobe");
        pulses.group = false;
        check (pulses.commandOf (msg (0x9F, 36, 100, "Fuzzy")) == "strobe" && pulses.commandOf (msg (0x9F, 38, 100, "Fuzzy")) == "clip3", "   ce qui est appris passe avant ; coupe : comme un autre appareil");
        QFile code (QString (CLIPS) + "/../../../daw-pulses/src/drum_file.cpp");
        QString notes;
        for (int pad = 1; pad <= 16; ++pad) notes += (pad > 1 ? ", " : "") + QString::number (midi::Map::noteOfPad (pad));
        check (code.open (QIODevice::ReadOnly) && QString::fromUtf8 (code.readAll()).contains ("kNotes { " + notes + " }"), "   les memes notes que dans le code de DAW Pulses");
        // Rejoindre la valeur : 40 affiche, le potentiometre est a 100
        double shown = 0.4;
        bool jumped = false;
        int taken = 0;
        for (int v = 127; v >= 20; v -= 4) if (const auto m = msg (0xB0, 1, v); map.take (m, shown)) { jumped |= std::abs (m.value - shown) > 0.06; shown = m.value; ++taken; }
        check (! jumped && taken > 5 && shown < 0.2, "potentiometre : attend de rejoindre la valeur, puis la tient");
        shown = 0.9;                                                // la souris l'a deplacee
        check (! map.take (msg (0xB0, 1, 24), shown) && ! map.take (msg (0xB0, 1, 30), shown) && map.take (msg (0xB0, 1, 127), shown), "   la souris passe par la : il attend de nouveau, et la depasser suffit");
    }

    section ("3. La fenetre et la vraie image");
    QElapsedTimer t;
    t.start();
    auto window = std::make_unique<VjWindow>();
    VjWindow& w = *window;
    int asked = 0;
    bool answer = false;
    w.ask = [&] (const QString&, const QString&) { ++asked; return answer; };
    QStringList chosen;
    w.chooseFiles = [&] (bool) { return chosen; };
    w.show();
    const bool draws = until ([&] { return ! w.viewOut->image.isNull(); });
    check (draws, "le moteur dessine : " + w.engine.backend() + QString (", %1 ms").arg (t.elapsed()));
    w.openFiles ({ clip ("still.png"), clip ("corner.mp4"), clip ("square.mp4"), clip ("ramp_h264.mp4"), clip ("corner_turned.mp4"), tmp.path() + "/bad.mp4", "/no/where.mov", "/notes.txt" });
    check (until ([&] { for (int i = 0; i < 7; ++i) if (w.bank.at (i).state == Slot::Loading) return false; return true; }), "les fichiers se chargent");
    check (w.bank.at (0).state == Slot::Ready && w.bank.at (4).state == Slot::Ready && w.bank.at (5).state == Slot::Bad && w.bank.at (6).state == Slot::Missing && w.bank.at (7).state == Slot::Empty, "5 prets, 1 illisible, 1 absent, le .txt ignore");
    check (Pads::cellOf (0) == 12 && Pads::cellOf (15) == 3 && w.pads->rectOf (0).top() > w.pads->rectOf (15).top(), "place 1 en bas a gauche, 16 en haut a droite, comme sur la Maschine");

    const auto out = [&] (double x, double y) { return at (w.viewOut->image, x, y); };
    const auto settle = [] { wait (250); };
    settle();
    check (near (out (0.5, 0.5), 0, 0, 0), "rien n'est lance : noir");
    w.press (0);
    settle();
    check (w.pads->playing[0] == 0 && near (out (0.5, 0.5), 0, 255, 0), "Auto : le tout premier clip va sur la couche visible, et se voit : " + text (out (0.5, 0.5)));
    w.press (1);
    settle();
    check (w.pads->playing[1] == 1 && near (out (0.5, 0.5), 0, 255, 0), "le suivant se prepare sur B, sans se voir");
    const QImage& b = w.viewB->image;
    check (near (at (b, 0.2, 0.2), 0, 0, 255, 20) && near (at (b, 0.8, 0.2), 255, 0, 0, 20) && near (at (b, 0.2, 0.8), 255, 0, 0, 20), "couleurs justes, coin bleu en haut a gauche : " + text (at (b, 0.2, 0.2)) + " / " + text (at (b, 0.8, 0.8)));
    w.setFade (100);
    settle();
    check (near (out (0.8, 0.8), 255, 0, 0, 20) && near (out (0.2, 0.2), 0, 0, 255, 20), "crossfader au bout : B seule, dans le bon sens");
    w.setFade (50);
    settle();
    check (near (out (0.8, 0.8), 127, 127, 0, 20), "au milieu : moitie-moitie : " + text (out (0.8, 0.8)));
    w.grab().save (shots + "/vj_1.png");
    w.cutA->click();
    settle();
    check (w.fader->value() == 0 && near (out (0.8, 0.8), 0, 255, 0), "Cut to A");
    w.setFade (100);
    w.press (2);
    check (w.pads->playing[0] == 2, "Auto suit le crossfader : B est visible, le clip va sur A");
    w.setFade (0);
    settle();
    check (near (out (0.5, 0.5), 255, 255, 255) && near (out (0.05, 0.5), 0, 0, 0) && near (out (0.95, 0.5), 0, 0, 0), "video carree : bandes noires, pas deformee");
    w.targets->button (VjWindow::ToA)->click();
    w.press (4);
    settle();
    const QImage a = w.viewA->image;
    check (near (at (a, 0.05, 0.5), 0, 0, 0) && near (at (a, 0.42, 0.8), 0, 0, 255, 25) && near (at (a, 0.42, 0.2), 255, 0, 0, 25) && near (at (a, 0.58, 0.8), 255, 0, 0, 25), "video de telephone : debout, au centre ; le coin a tourne avec elle");
    check (w.pads->playing[0] == 4 && w.pads->playing[1] == 1, "A force la couche A");
    w.press (3);
    w.press (5);
    w.press (6);
    w.press (9);
    check (w.pads->playing[0] == 3 && w.message->text().contains ("empty") && QApplication::activeModalWidget() == nullptr, "clip illisible, absent ou place vide : dit, rien ne s'ouvre, l'image continue");

    section ("3 bis. Effets et fusion");
    {
        const auto color = [&] (const char* name, QColor c) { QImage i (320, 180, QImage::Format_RGB32); i.fill (c); const QString f = tmp.path() + "/" + name; i.save (f); return f; };
        w.bank.put (13, color ("one.png", QColor (200, 100, 40)));
        w.bank.put (14, color ("two.png", QColor (60, 120, 180)));
        until ([&] { return w.bank.at (13).state == Slot::Ready && w.bank.at (14).state == Slot::Ready; });
        w.targets->button (VjWindow::ToA)->click();
        w.press (13);
        w.targets->button (VjWindow::ToB)->click();
        w.press (14);
        w.setFade (50);
        const QColor want[] { QColor (130, 110, 110), QColor (255, 220, 220), QColor (213, 173, 192), QColor (47, 47, 28), QColor (140, 20, 140) };
        for (int m = 0; m < Engine::kBlends; ++m)
        {
            w.blend->setCurrentIndex (m);
            settle();
            const QColor c = out (0.5, 0.5);
            bool ends = true;
            for (int side : { 0, 100 }) { w.setFade (side); settle(); const QColor z = out (0.5, 0.5); ends = ends && (side ? near (z, 60, 120, 180, 6) : near (z, 200, 100, 40, 6)); }
            w.setFade (50);
            check (near (c, want[m].red(), want[m].green(), want[m].blue(), 6) && ends, QString ("fusion %1 : %2 au milieu, chaque couche seule aux deux bouts").arg (w.blend->currentText(), text (c)));
        }
        w.blend->setCurrentIndex (0);
        w.setFade (0);
        const auto on = [&] (int e, bool yes) { if (w.rows[e].on->isChecked() != yes) w.rows[e].on->click(); };
        on (Engine::Negative, true);
        settle();
        check (near (out (0.5, 0.5), 55, 155, 215, 6) && near (at (w.viewB->image, 0.5, 0.5), 60, 120, 180, 6), "Negative sur A : " + text (out (0.5, 0.5)) + ", B intacte");
        on (Engine::Negative, false);
        on (Engine::Mono, true);
        settle();
        const QColor grey = out (0.5, 0.5);
        check (std::abs (grey.red() - 117) < 6 && std::abs (grey.red() - grey.blue()) < 3, "Black and white : " + text (grey));
        on (Engine::Mono, false);
        on (Engine::Color, true);
        settle();
        const QColor turned = out (0.5, 0.5);
        check (! near (turned, 200, 100, 40, 30) && std::abs (turned.red() + turned.green() + turned.blue() - 340) < 40, "Color : les teintes tournent, la lumiere reste : " + text (turned));
        w.rows[Engine::Color].amount->setValue (0);
        settle();
        check (near (out (0.5, 0.5), 200, 100, 40, 4), "a 0 : rien ne change");
        on (Engine::Color, false);
        on (Engine::Grain, true);
        settle();
        const auto spread = [] (const QImage& i) { double a = 0, b = 0; int n = 0; for (int y = 40; y < 140; y += 3) for (int x = 40; x < 400; x += 3) { const double v = i.pixelColor (x, y).green(); a += v; b += v * v; ++n; } a /= n; return std::sqrt (std::max (0.0, b / n - a * a)); };
        const QImage g1 = w.viewOut->image;
        settle();
        check (spread (g1) > 5 && g1 != w.viewOut->image, QString ("Grain : bouge (ecart %1)").arg (spread (g1), 0, 'f', 1));
        on (Engine::Grain, false);
        w.targets->button (VjWindow::ToA)->click();
        w.press (1);
        settle();
        const QImage plain = w.viewA->image;
        w.grab().save (shots + "/vj2_plain.png");
        on (Engine::Vhs, true);
        settle();
        check (w.viewA->image != plain && ! near (at (w.viewA->image, 0.3, 0.2), 0, 0, 0, 20), "VHS : l'image change");
        w.viewA->image.save (shots + "/vj2_vhs.png");
        on (Engine::Vhs, false);
        QImage rich (640, 360, QImage::Format_RGB32);               // une image variee, sinon la symetrie ne prouve rien
        rich.fill (QColor (20, 20, 60));
        {
            QPainter q (&rich);
            std::mt19937 dice (3);
            for (int i = 0; i < 70; ++i) { q.setBrush (QColor::fromHsv (int (dice() % 360), 220, 240)); q.setPen (Qt::NoPen); q.drawEllipse (QPoint (int (dice() % 640), int (dice() % 360)), 35, 35); }
        }
        rich.save (tmp.path() + "/rich.png");
        w.bank.put (15, tmp.path() + "/rich.png");
        until ([&] { return w.bank.at (15).state == Slot::Ready; });
        w.press (15);
        settle();
        check (spread (w.viewA->image) > 30, "image d'essai variee");
        on (Engine::Kaleidoscope, true);
        settle();
        w.viewA->image.save (shots + "/vj2_kaleido.png");
        int same = 0, all = 0;                                     // six secteurs : l'image tournee de 120 degres est la meme
        const QImage k = w.viewA->image;
        for (int i = 0; i < 360; i += 7)
            for (int rad = 30; rad < 160; rad += 20)
            {
                const auto px = [&] (double deg) { const double a = deg * M_PI / 180; return k.pixelColor (320 + int (std::lround (rad * std::cos (a))), 180 + int (std::lround (rad * std::sin (a)))); };
                const QColor c1 = px (i), c2 = px (i + 120);
                same += near (c1, c2.red(), c2.green(), c2.blue(), 40);
                ++all;
            }
        check (same > all * 0.8 && spread (k) > 20, QString ("Kaleidoscope : symetrique (%1 points sur %2)").arg (same).arg (all));
        w.press (13);
        settle();
        check (w.rows[Engine::Kaleidoscope].on->isChecked() && w.viewA->image != plain, "un autre clip : l'effet reste sur la couche");
        w.fxLayer->button (1)->click();
        check (! w.rows[Engine::Kaleidoscope].on->isChecked(), "les reglages de B sont a part");
        on (Engine::Negative, true);
        w.allOff->click();
        check (! w.rows[Engine::Negative].on->isChecked(), "All off eteint B");
        w.fxLayer->button (0)->click();
        check (w.rows[Engine::Kaleidoscope].on->isChecked(), "   pas A");
        w.grab().save (shots + "/vj2.png");
        w.allOff->click();

        // La deuxieme page (VJ6a). Chaque effet est compare, point par point, a l'image d'origine
        {
            w.press (15);
            settle();
            const QImage base = w.viewA->image;
            const auto row = [] (int e) { return e - 6; };
            const auto put = [&] (int e, int amount) { w.showPage (1); w.allOff->click(); w.rows[row (e)].amount->setValue (amount); on (row (e), true); settle(); return w.viewA->image; };
            // Part des points ou « i » vaut l'image d'origine prise a la place que rend « from » ; les bords des ronds ne comptent pas
            const auto match = [&] (const QImage& i, const std::function<QPointF (double, double)>& from, const QRect& where = QRect (0, 0, 640, 360))
            {
                int good = 0, all = 0;
                for (int y = where.top() + 6; y < where.bottom() - 6; y += 11)
                    for (int x = where.left() + 6; x < where.right() - 6; x += 11)
                    {
                        const QPointF f = from (x + 0.5, y + 0.5);
                        if (f.x() < 3 || f.y() < 3 || f.x() > 636 || f.y() > 356) continue;
                        const QColor c = base.pixelColor (int (f.x()), int (f.y())), d = i.pixelColor (x, y);
                        const QColor l = base.pixelColor (int (f.x()) - 3, int (f.y())), t = base.pixelColor (int (f.x()), int (f.y()) - 3), r = base.pixelColor (int (f.x()) + 3, int (f.y())), b = base.pixelColor (int (f.x()), int (f.y()) + 3);
                        bool edge = false;
                        for (const QColor& o : { l, t, r, b }) edge |= ! near (c, o.red(), o.green(), o.blue(), 8);
                        if (edge) continue;
                        ++all;
                        good += near (d, c.red(), c.green(), c.blue(), 20);
                    }
                return all < 50 ? 0.0 : double (good) / all;
            };
            check (w.fxShown == 0 && w.rows[5].on->text() == "Kaleidoscope", "page 1 : les six d'avant");
            w.fxPage->button (1)->click();
            check (w.fxShown == 1 && w.rows[0].on->text() == "Mirror" && w.rows[5].on->text() == "Posterize" && ! w.rows[0].amount->toolTip().isEmpty(), "page 2 : Mirror, Split, Zoom, Echo, Pixels, Posterize");
            const auto fold = [] (double v, double all) { return std::min (v, all - v); };
            const double m1 = match (put (Engine::Mirror, 0), [&] (double x, double y) { return QPointF (fold (x, 640), y); });
            const double m2 = match (put (Engine::Mirror, 50), [&] (double x, double y) { return QPointF (x, fold (y, 360)); });
            const double m3 = match (put (Engine::Mirror, 100), [&] (double x, double y) { return QPointF (fold (x, 640), fold (y, 360)); });
            check (std::min ({ m1, m2, m3 }) > 0.97, QString ("Mirror : gauche et droite, haut et bas, les deux (%1, %2, %3)").arg (m1, 0, 'f', 2).arg (m2, 0, 'f', 2).arg (m3, 0, 'f', 2));
            double worst = 1;
            for (const auto& [amount, n] : { std::pair { 0, 2 }, { 16, 3 }, { 30, 4 } }) worst = std::min (worst, match (put (Engine::Split, amount), [n = n] (double x, double y) { return QPointF (320 + std::fmod (x, 640.0 / n) - 320.0 / n, y); }));
            for (const auto& [amount, n] : { std::pair { 35, 2 }, { 50, 3 }, { 63, 4 } }) worst = std::min (worst, match (put (Engine::Split, amount), [n = n] (double x, double y) { return QPointF (x, 180 + std::fmod (y, 360.0 / n) - 180.0 / n); }));
            for (const auto& [amount, n] : { std::pair { 70, 2 }, { 82, 3 }, { 100, 4 } }) worst = std::min (worst, match (put (Engine::Split, amount), [n = n] (double x, double y) { return QPointF (std::fmod (x * n, 640), std::fmod (y * n, 360)); }));
            check (worst > 0.9, QString ("Split : 2, 3, 4 colonnes, rangees, carreaux (%1)").arg (worst, 0, 'f', 2));
            w.grab().save (shots + "/vj6a_split.png");
            const double z = match (put (Engine::Zoom, 100), [] (double x, double y) { return QPointF (320 + (x - 320) / 3, 180 + (y - 180) / 3); });
            check (z > 0.95, QString ("Zoom : trois fois plus pres, au centre (%1)").arg (z, 0, 'f', 2));
            const QImage px = put (Engine::Pixels, 100);
            int flat = 0, squares = 0;
            for (int gy = 0; gy < 9; ++gy) for (int gx = 0; gx < 16; ++gx, ++squares) { const QColor c = px.pixelColor (gx * 40 + 20, gy * 40 + 20); bool same = true; for (const QPoint p : { QPoint (4, 4), QPoint (35, 4), QPoint (4, 35), QPoint (35, 35) }) { const QColor d = px.pixelColor (gx * 40 + p.x(), gy * 40 + p.y()); same &= near (d, c.red(), c.green(), c.blue(), 3); } flat += same; }
            check (flat == squares && spread (px) > 20, QString ("Pixels : 16 carres sur 9, unis (%1 sur %2)").arg (flat).arg (squares));
            const QImage post = put (Engine::Posterize, 100);
            int few = 0, seen = 0;
            for (int y = 5; y < 360; y += 9) for (int x = 5; x < 640; x += 9, ++seen) { const QColor c = post.pixelColor (x, y); bool ends = true; for (const int v : { c.red(), c.green(), c.blue() }) ends &= v < 12 || v > 243; few += ends; }
            check (few > seen * 0.9 && spread (post) > 20, QString ("Posterize : deux valeurs par couleur (%1 sur %2)").arg (few).arg (seen));
            // Echo
            const QImage calm = put (Engine::Echo, 100);
            check (match (calm, [] (double x, double y) { return QPointF (x, y); }) > 0.98, "Echo : une image qui ne bouge pas ne change pas");
            QImage plainOne (64, 36, QImage::Format_RGB32);
            plainOne.fill (Qt::white);
            plainOne.save (tmp.path() + "/white.png");
            plainOne.fill (Qt::black);
            plainOne.save (tmp.path() + "/black.png");
            const int free1 = 12, free2 = 11;
            w.bank.put (free1, tmp.path() + "/white.png");
            w.bank.put (free2, tmp.path() + "/black.png");
            until ([&] { return w.bank.at (free1).state == Slot::Ready && w.bank.at (free2).state == Slot::Ready; });
            const auto middle = [&] { return at (w.viewA->image, 0.5, 0.5).red(); };
            w.press (free1);
            settle();
            QElapsedTimer fade;
            w.press (free2);
            fade.start();
            until ([&] { return middle() < 250; });
            wait (400);
            const int soon = middle();
            const double expected = 255 * std::exp (-fade.elapsed() / 1000.0 / 1.25);
            const bool gone = until ([&] { return middle() == 0; }, 12000);
            check (std::abs (soon - expected) < 55 && gone, QString ("   du blanc au noir : une trainee (%1 apres %2 ms, attendu %3), qui finit par disparaitre tout a fait").arg (soon).arg (fade.elapsed()).arg (expected, 0, 'f', 0));
            w.press (free1);
            settle();
            check (middle() == 255, "   du noir au blanc : tout de suite");
            on (row (Engine::Echo), false);
            w.press (free2);
            settle();
            on (row (Engine::Echo), true);
            settle();
            check (middle() == 0, "   rallume plus tard : l'ancienne trainee ne revient pas");
            w.allOff->click();
            // Miroir au tempo : il va et vient, sans milieu
            w.press (15);
            w.tempo->setValue (60);
            w.rows[row (Engine::Mirror)].amount->setValue (0);
            w.rows[row (Engine::Mirror)].beat->click();
            on (row (Engine::Mirror), true);
            int folded = 0, straight = 0, between = 0;
            for (int i = 0; i < 50; ++i)
            {
                wait (50);
                const QImage now = w.viewA->image;
                const double a = match (now, [] (double x, double y) { return QPointF (x, y); }, QRect (330, 0, 310, 360)), b = match (now, [&] (double x, double y) { return QPointF (fold (x, 640), y); }, QRect (330, 0, 310, 360));
                ++(b > 0.95 ? folded : a > 0.95 ? straight : between);
            }
            check (folded > 5 && straight > 5 && between <= 1, QString ("Mirror au tempo : %1 fois plie, %2 fois droit, %3 entre les deux").arg (folded).arg (straight).arg (between));
            // Tous ensemble, puis les points et les pages
            w.rows[row (Engine::Mirror)].beat->click();
            for (int p : { 0, 1 }) { w.showPage (p); for (int e = 0; e < 6; ++e) on (e, true); }
            settle();
            until ([&] { return spread (w.viewA->image) > 5; }, 3000);
            check (spread (w.viewA->image) > 5, "les douze a la fois : une image");
            w.showPage (0);
            check (w.pageDot[1]->isVisible() && ! w.pageDot[0]->isVisible(), "un point signale les effets allumes de l'autre page");
            w.grab().save (shots + "/vj6a_page1.png");
            w.showPage (1);
            check (w.pageDot[0]->isVisible() && ! w.pageDot[1]->isVisible(), "   dans les deux sens");
            w.grab().save (shots + "/vj6a.png");
            w.setLive (true);
            wait (400);
            bool room = true;                                    // deux pages entieres, meme en grand
            for (int p : { 0, 1 }) { const auto* b = w.fxPage->button (p); room &= b->width() >= b->sizeHint().width() && b->parentWidget()->rect().contains (b->geometry()); }
            check (room, QString ("en mode Live, les pages gardent leur place (%1 et %2)").arg (w.fxPage->button (0)->width()).arg (w.fxPage->button (1)->width()));
            w.grab().save (shots + "/vj6a_live.png");
            w.setLive (false);
            w.fxLayer->button (1)->click();
            check (! w.pageDot[0]->isVisible() && ! w.rows[0].on->isChecked(), "   B a les siens");
            w.fxLayer->button (0)->click();
            w.allOff->click();
            check (! w.pageDot[0]->isVisible() && ! w.pageDot[1]->isVisible() && match (([&] { settle(); return w.viewA->image; }) (), [] (double x, double y) { return QPointF (x, y); }) > 0.99, "All off eteint les deux pages");
            w.removeSlot (free1);
            w.removeSlot (free2);
            w.showPage (0);
            w.press (13);
            settle();
        }

        // Beat : l'effet va et vient au tempo
        w.tempo->setValue (60);
        on (Engine::Negative, true);
        w.rows[Engine::Negative].beat->click();
        int low = 255, high = 0;
        for (int i = 0; i < 60; ++i) { wait (40); const int r = out (0.5, 0.5).red(); low = std::min (low, r); high = std::max (high, r); }
        check (low < 110 && high > 185, QString ("Beat : le negatif bat (rouge de %1 a %2)").arg (low).arg (high));
        w.allOff->click();

        // Strobe : de vrais eclairs, comptes sur l'image de sortie
        w.press (0);
        settle();                                                  // l'image d'avant, claire, compterait pour un eclair
        const auto count = [&] (int ms)
        {
            const auto n = std::make_shared<int> (0);
            const auto lit = std::make_shared<bool> (false);
            const auto c = QObject::connect (&w.engine, &Engine::previews, &w, [n, lit] (const QImage&, const QImage&, const QImage& o) { const bool now = at (o, 0.5, 0.5).red() > 120; *n += now && ! *lit; *lit = now; });
            wait (ms);
            QObject::disconnect (c);
            return *n;
        };
        check (count (1500) == 0, "strobe eteint : aucun eclair");
        w.tempo->setValue (120);
        w.strobe->click();
        check (w.message->text().contains ("photosensitive") && w.strobeInfo->text() == "2.0 per second", "allume : l'avertissement et la vitesse s'affichent");
        const int slow = count (4000);
        check (slow >= 6 && slow <= 9, QString ("120 BPM : %1 eclairs en 4 s").arg (slow));
        w.tempo->setValue (240);
        const int fast = count (4000);
        check (fast >= 6 && fast <= 9 && w.strobeInfo->text().contains ("every 2"), QString ("240 BPM : retenu a %1 en 4 s, et dit").arg (fast));
        w.setPanic (true);
        settle();
        check (count (1500) == 0, "Panic cache aussi le strobe");
        w.setPanic (false);
        w.strobe->click();
        check (count (1500) == 0, "eteint : fini");
        w.targets->button (VjWindow::Auto)->click();
        w.removeSlot (13);
        w.removeSlot (14);
        w.removeSlot (15);
        w.targets->button (VjWindow::ToB)->click();
        w.press (1);
        w.targets->button (VjWindow::ToA)->click();
    }

    section ("4. Panic");
    w.press (0);
    w.setFade (0);
    settle();
    w.panic->click();
    settle();
    check (near (out (0.5, 0.5), 0, 0, 0) && w.panic->text() == "Back to video" && near (at (w.viewA->image, 0.5, 0.5), 0, 255, 0), "sortie noire, les couches continuent");
    w.panic->click();
    settle();
    check (near (out (0.5, 0.5), 0, 255, 0), "un deuxieme appui : la video revient");
    QImage logo (400, 400, QImage::Format_RGB32);
    logo.fill (QColor (200, 40, 160));
    logo.save (tmp.path() + "/logo.png");
    w.outputSettings();
    w.dialog->setPicture (tmp.path() + "/logo.png");
    w.setPanic (true);
    settle();
    check (near (out (0.5, 0.5), 200, 40, 160) && near (out (0.05, 0.5), 0, 0, 0), "avec une image de secours : elle, au centre");
    w.setPanic (false);
    w.dialog->pattern->setChecked (true);
    settle();
    check (near (out (0.13, 0.5), 255, 255, 255) && near (out (0.86, 0.5), 0, 0, 255), "mire : blanc a gauche, bleu a droite");
    w.dialog->grab().save (shots + "/vj_2.png");
    w.dialog->accept();
    settle();
    check (near (out (0.5, 0.5), 0, 255, 0), "reglages fermes : la mire s'en va toute seule");

    section ("5. Le clavier");
    const auto key = [&] (int k, quint32 scan, bool repeat = false, Qt::KeyboardModifiers m = {})
    {
#if defined(__APPLE__)
        QKeyEvent e (QEvent::KeyPress, k, m, 0, scan, 0, "x", repeat);
#else
        QKeyEvent e (QEvent::KeyPress, k, m, scan, 0, 0, "x", repeat);
#endif
        QApplication::sendEvent (&w, &e);
    };
#if defined(__APPLE__)
    const quint32 first = 6, thirteenth = 18, fifth = 0;
#else
    const quint32 first = 52, thirteenth = 10, fifth = 38;
#endif
    key (Qt::Key_W, first + 1);
    check (w.pads->playing[0] == 1, "la deuxieme touche du bas joue la place 2");
    key (Qt::Key_Ampersand, thirteenth);
    check (w.pads->selected == 12, "la touche 1 (& en AZERTY, sans Maj) : la place 13");
    key (Qt::Key_Q, fifth);
    check (w.pads->selected == 4 && w.pads->playing[0] == 4, "Q (AZERTY) : la place 5");
    key (Qt::Key_X, first, true);
    key (Qt::Key_X, first, false, Qt::ControlModifier);
    check (w.pads->playing[0] == 4, "touche tenue, ou avec Cmd : ne relance rien");
    key (Qt::Key_Right, 0);
    key (Qt::Key_Right, 0, true);
    check (w.fader->value() == 10, "fleche tenue : le crossfader avance de 5 en 5");
    key (Qt::Key_Escape, 0);
    key (Qt::Key_Escape, 0, true);
    check (w.panic->isChecked(), "Echap : Panic ; tenue, ne revient pas toute seule");
    key (Qt::Key_Escape, 0);
    check (! w.panic->isChecked(), "Echap encore : retour");
    w.panic->click();
    key (Qt::Key_X, first);
    check (w.panic->isChecked() && w.pads->playing[0] == 0, "un clip lance pendant Panic ne coupe pas Panic");
    w.panic->click();

    {
        // La case du tempo ne prend jamais les touches du jeu
        w.activateWindow();
        w.tempo->setFocus();
        const auto type = [&] (int k, const QString& t, quint32 scan)
        {
#if defined(__APPLE__)
            QKeyEvent e (QEvent::KeyPress, k, {}, 0, scan, 0, t);
#else
            QKeyEvent e (QEvent::KeyPress, k, {}, scan, 0, 0, t);
#endif
            QApplication::sendEvent (w.tempo, &e);
        };
        w.tempo->selectAll();
        for (const QChar c : QString ("98")) type (Qt::Key_0 + c.digitValue(), c, 200);
        type (Qt::Key_X, "x", first + 1);
        check (w.tempo->value() == 98 && w.pads->selected == 1 && ! w.tempo->hasFocus(), "tempo tape au clavier ; une lettre lance son clip et rend la main");
        w.tempo->setFocus();
        type (Qt::Key_Escape, {}, 0);
        check (w.panic->isChecked(), "Echap dans la case : Panic tout de suite");
        w.setPanic (false);
        for (int i = 0; i < 5; ++i) { key (Qt::Key_T, 28); wait (400); }
        check (std::abs (w.tempo->value() - 150) < 12, QString ("touche T : %1 BPM").arg (w.tempo->value()));
        w.blend->showPopup();
        wait (200);
        QKeyEvent e (QEvent::KeyPress, Qt::Key_Escape, {});
        QApplication::sendEvent (w.blend->view(), &e);
        check (w.panic->isChecked() && ! w.blend->view()->isVisible(), "Echap avec une liste ouverte : Panic, et la liste se ferme");
        w.setPanic (false);
        w.press (0);
    }

    section ("6. La sortie");
    check (w.output.choices().size() == 1 && w.output.chosen() == Output::kWindow, "un seul ecran : « In a window »");
    w.setFade (0);
    w.toggleOutput();
    check (w.output.isOpen() && w.engine.attached() && w.outButton->text() == "Output on", "la sortie s'allume");
    QWindow* screen = nullptr;
    for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) != nullptr) screen = x;
    wait (600);
    const auto seen = [&] (double x, double y)
    {
        const QImage i = QGuiApplication::primaryScreen()->grabWindow (0).toImage();
        const QRect g = screen->geometry();
        return i.pixelColor (g.left() + int (x * (g.width() - 1)), g.top() + int (y * (g.height() - 1)));
    };
    w.press (1);
    wait (400);
    screen->raise();
    wait (300);
    const bool shot = QGuiApplication::platformName() == "xcb";
    if (shot) check (near (seen (0.2, 0.2), 0, 0, 255, 25) && near (seen (0.8, 0.8), 255, 0, 0, 25), "sur l'ecran, a l'endroit : " + text (seen (0.2, 0.2)) + " / " + text (seen (0.8, 0.8)));
    screen->resize (500, 500);
    wait (500);
    if (shot) check (near (seen (0.5, 0.05), 0, 0, 0) && near (seen (0.8, 0.6), 255, 0, 0, 25), "fenetre changee de taille : bandes noires, pas deformee");
    // VJ1a : plantage du 30/12 sur le M2, quand macOS ne donne pas de surface (fenetre de sortie cachee)
    {
        const auto drawn = [&w]
        {
            const auto n = std::make_shared<int> (0);          // une image peut encore arriver apres la fin
            const auto c = QObject::connect (&w.engine, &Engine::previews, &w, [n] { ++*n; });
            wait (1000);
            QObject::disconnect (c);
            return *n;
        };
        w.engine.setVisible (false);
        const int before = w.engine.refused(), hidden = drawn();
        check (hidden >= 10 && w.engine.refused() == before, QString ("sortie cachee : on n'y dessine plus, les apercus continuent (%1 images)").arg (hidden));
        w.engine.refuseForTest = true;
        w.engine.setVisible (true);
        const int refused = drawn(), times = w.engine.refused() - before;
        check (refused >= 10 && times >= 1 && times <= 4, QString ("surface refusee : pas de plantage, %1 images, %2 nouveaux essais seulement").arg (refused).arg (times));
        w.press (0);
        w.engine.refuseForTest = false;
        wait (1200);
        if (shot) check (near (seen (0.5, 0.5), 0, 255, 0), "surface revenue : la sortie reprend, avec le clip lance entre-temps");
        w.press (1);
        settle();
        screen->hide();
        wait (200);
        check (drawn() >= 10, "fenetre retiree par le systeme : l'appli continue");
        screen->show();
        wait (600);
        if (shot) check (near (seen (0.8, 0.6), 255, 0, 0, 25), "revenue : la video aussi");
    }
    // VJ1b : sortie noire du 30/12 sur le M2, la fenetre n'a sa taille qu'apres etre affichee
    {
        const auto window = [] () -> QWindow* { for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) return x; return nullptr; };
        w.toggleOutput();
        w.engine.lateSizeForTest = true;
        const int before = w.engine.shown();
        w.toggleOutput();
        w.engine.lateSizeForTest = false;
        wait (800);
        screen = window();
        check (screen && w.engine.shown() > before + 5 && w.engine.screenSize() == screen->size() * screen->devicePixelRatio(), QString ("taille connue en retard : relue, puis %1 images a l'ecran").arg (w.engine.shown() - before));
        if (shot && screen) check (near (seen (0.2, 0.2), 0, 0, 255, 25) && near (seen (0.8, 0.8), 255, 0, 0, 25), "et la video se voit");
        if (shot && screen)                                        // VJ7c : la couche cachee est dessinee moins souvent, mais elle arrive a jour
        {
            const double fade = w.fader->value() / 100.0;
            const auto start = [&] (int slot, int layer) { w.engine.play (layer, w.bank.at (slot).clip, true, 1); };
            const int was[2] { w.pads->playing[0], w.pads->playing[1] };
            w.engine.setPower (Engine::Full);
            w.engine.setFade (0);
            start (1, 0);
            wait (600);
            start (0, 1);                                        // sur la couche cachee
            wait (600);
            const QColor a = seen (0.2, 0.2);
            w.engine.setFade (1);
            wait (400);
            const QColor b = seen (0.2, 0.2);
            start (1, 0);
            start (0, 0);
            start (1, 1);
            wait (600);
            const QColor c = seen (0.2, 0.2);
            w.engine.setFade (0);
            wait (400);
            const QColor d = seen (0.2, 0.2);
            for (int k = 0; k < 2; ++k) if (was[k] >= 0) start (was[k], k);
            w.engine.setFade (fade);
            w.engine.setPower (Engine::Share);
            wait (600);
            check (near (a, 0, 0, 255, 25) && near (b, 0, 255, 0, 25) && near (c, 0, 0, 255, 25) && near (d, 0, 255, 0, 25) && near (seen (0.2, 0.2), 0, 0, 255, 25), QString ("en Full, un clip lance sur la couche cachee : il est la des que le crossfader y va (%1 %2 %3 %4)").arg (a.name(), b.name(), c.name(), d.name()));
        }
        w.engine.refuseForTest = true;
        check (until ([&] { return w.message->text().contains ("receives no picture"); }), "si rien n'arrive a l'ecran, l'appli le dit : " + w.message->text());
        w.engine.refuseForTest = false;
        wait (700);
    }
    // L'interface bloquee une seconde (menu, disque lent...) : la sortie avance quand meme
    {
        const auto n = std::make_shared<std::atomic<int>> (0);
        const auto c = QObject::connect (&w.engine, &Engine::previews, &w.engine, [n] { ++*n; }, Qt::DirectConnection);
        QElapsedTimer z;
        z.start();
        while (z.elapsed() < 1000) {}
        QObject::disconnect (c);
        check (*n >= 8, QString ("interface bloquee 1 s : %1 images dessinees pendant ce temps").arg (n->load()));
    }
    {
        QKeyEvent e (QEvent::KeyPress, Qt::Key_Escape, {});
        QApplication::sendEvent (screen, &e);
        check (w.panic->isChecked(), "Echap marche aussi si la fenetre de sortie a le clavier");
        w.setPanic (false);
    }
    check (! w.close() && asked == 1 && w.isVisible(), "quitter pendant que la sortie est allumee : demande d'abord");
    for (int i = 0; i < 12; ++i) { w.toggleOutput(); wait (30); }
    check (w.output.isOpen() && w.engine.attached(), "allumee et eteinte 12 fois de suite");
    QCloseEvent ce;
    QApplication::sendEvent (screen = [] { QWindow* r = nullptr; for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) r = x; return r; }(), &ce);
    wait (100);
    check (! w.output.isOpen() && w.outButton->text() == "Start output", "fermer sa fenetre l'eteint");
    settle();
    check (near (out (0.8, 0.8), 255, 0, 0, 20), "et les apercus continuent");

    // Un projecteur branche, arrache, rebranche : xrandr le simule (Linux, avec xvfb ; saute ailleurs)
    const auto monitors = [] (bool both)
    {
        const auto run = [] (const QStringList& a) { return QProcess::execute ("xrandr", a) == 0; };
        if (! both) return run ({ "--delmonitor", "PROJ" });
        static const bool mac = run ({ "--setmonitor", "MAC", "1600/400x1000/250+0+0", "screen" });
        return mac && run ({ "--setmonitor", "PROJ", "1280/300x720/200+1600+0", "none" });
    };
    if (shot && QGuiApplication::primaryScreen()->virtualSize().width() >= 2880 && ! QStandardPaths::findExecutable ("xrandr").isEmpty() && monitors (true)
        && until ([] { return QGuiApplication::screens().size() == 2; }, 2000))
    {
        w.move (50, 50);
        wait (900);
        const auto all = w.output.choices();
        check (all.size() == 2 && all[0].name == "PROJ" && all[0].info.startsWith ("1280 × 720"), "projecteur branche : propose, l'ecran de l'appli ne l'est pas");
        w.output.choose (all[0].id);
        w.toggleOutput();
        wait (900);
        const auto find = [] () -> QWindow* { for (QWindow* x : QGuiApplication::topLevelWindows()) if (qobject_cast<OutputWindow*> (x) && x->isVisible()) return x; return nullptr; };
        QWindow* o = find();
        check (o && o->geometry() == QRect (1600, 0, 1280, 720), "la sortie remplit le projecteur");
        const int played = w.pads->playing[0];
        monitors (false);
        check (until ([&] { return w.output.isWaiting(); }) && find() == nullptr && w.outButton->text() == "Unplugged" && w.isVisible(), "cable arrache : la sortie disparait, rien ne se pose sur l'appli");
        settle();
        check (w.pads->playing[0] == played && ! w.viewOut->image.isNull() && QApplication::activeModalWidget() == nullptr, "l'appli continue, sans question");
        monitors (true);
        check (until ([&] { return w.output.isOpen(); }) && (wait (500), find() != nullptr) && find()->geometry() == QRect (1600, 0, 1280, 720), "cable remis : la sortie revient toute seule, au meme endroit");
        w.toggleOutput();
        monitors (false);
        until ([] { return QGuiApplication::screens().size() == 1; }, 2000);
        wait (900);
        check (! w.output.isOpen() && w.output.chosen() == Output::kWindow, "projecteur absent : choix de repli");
    }
    else std::printf ("       (deuxieme ecran : pas simule ici)\n");

    section ("7. Les places");
    w.select (3);
    w.speed->setValue (150);
    w.once->click();
    check (w.bank.at (3).speed == 150 && ! w.bank.at (3).loop, "vitesse et Once gardes avec le clip");
    w.speed->setValue (102);
    check (w.speed->value() == 100, "pres de 100 % : s'y pose");
    w.speed->setValue (150);
    w.targets->button (VjWindow::ToA)->click();
    w.press (3);
    w.moveSlot (3, 10);
    check (w.bank.at (10).name == "ramp_h264" && w.bank.at (3).state == Slot::Empty && w.pads->playing[0] == 10, "clip deplace pendant qu'il joue : son repere suit");
    chosen = { clip ("still.png") };
    w.select (3);
    w.chooseVideo (3);
    check (until ([&] { return w.bank.at (3).state == Slot::Ready; }) && w.bank.at (3).name == "still", "choisir un fichier remplit la place voulue");
    QStringList many;
    for (int i = 0; i < 20; ++i) many << clip ("still.png");
    w.openFiles (many);
    check (w.message->text().contains ("full") && w.bank.at (15).state != Slot::Empty, "20 fichiers pour 8 places : dit, rien d'ecrase");
    w.removeSlot (15);
    check (w.bank.at (15).state == Slot::Empty, "Remove vide la place");
    check (until ([&] { for (int i = 0; i < 16; ++i) if (w.bank.at (i).state == Slot::Loading) return false; return true; }), "tout est charge");
    emit w.dialog->powerChosen (Engine::Standard);
    check (until ([&] { return w.bank.at (0).state == Slot::Ready; }), "puissance changee en jeu : les clips sont relus");
    settle();
    check (! w.viewOut->image.isNull(), "et l'image continue");
    for (int i = 0; i < 200; ++i) { w.press (i % 5); if (i % 20 == 0) wait (5); }
    settle();
    check (w.engine.hasClip (0), "200 clips lances a toute vitesse");
    for (const QSize z : { QSize (1080, 720), QSize (1440, 836), QSize (1900, 1000) })
    {
        w.resize (z);
        wait (120);
        w.grab().save (shots + QString ("/vj_size_%1.png").arg (z.width()));
        check (w.size() == z && w.pads->mapTo (&w, QPoint (w.pads->width(), 0)).x() < w.selName->mapTo (&w, QPoint()).x(), QString ("fenetre %1 x %2").arg (z.width()).arg (z.height()));
    }

    section ("8. Les banques");
    const auto calm = [&] { return until ([&] { for (int b = 0; b < w.bank.count(); ++b) for (int i = 0; i < 16; ++i) if (w.bank.at (b, i).state == Slot::Loading) return false; return true; }, 20000); };
    w.setFade (0);
    w.targets->button (VjWindow::ToA)->click();
    w.press (0);
    const QString firstName = w.bank.at (0).name;
    {
        const int left = w.tabs->mapTo (&w, w.tabs->tabRect (0).topLeft()).x(), pads = w.pads->mapTo (&w, QPoint()).x();
        const int end = w.tabs->mapTo (&w, w.tabs->tabRect (0).topRight()).x(), more = w.findChild<QPushButton*> ("more")->mapTo (&w, QPoint()).x();
        check (std::abs (left - pads) <= 3 && more - end <= 12, QString ("sur Mac aussi, la banque part du bord des pads (%1, %2) et le « + » la touche (%3, %4)").arg (left).arg (pads).arg (end).arg (more));
    }
    w.showBank (w.bank.addBank());
    check (w.bank.count() == 2 && w.bank.current() == 1 && w.tabs->count() == 2 && w.tabs->currentIndex() == 1 && w.bank.at (0).state == Slot::Empty && w.pads->playing[0] == -1, "une banque de plus, vide ; le clip en cours n'y a pas de repere");
    settle();
    check (near (out (0.5, 0.5), 0, 255, 0), "   et il joue toujours");
    w.openFiles ({ clip ("corner.mp4"), clip ("ramp_h264.mp4") });
    w.press (0);
    check (w.pads->playing[0] == -1, "clip pas encore pret : rien d'ouvert, rien de casse");
    check (until ([&] { return w.pads->playing[0] == 0; }), "   il part tout seul des qu'il est pret");
    key (Qt::Key_Up, 0);
    check (w.bank.current() == 0 && w.bank.at (0).name == firstName && w.pads->playing[0] == -1, "fleche haut : la banque d'avant");
    key (Qt::Key_Down, 0);
    key (Qt::Key_Down, 0);
    check (w.bank.current() == 1 && w.pads->playing[0] == 0, "fleche bas : la suivante, le repere revient ; a la fin, ne tourne pas en rond");
    w.askName = [] (const QString&, const QString&) { return QString ("Drop & bass"); };
    w.renameBank (1);
    check (w.bank.nameOf (1) == "Drop & bass" && w.tabs->tabText (1) == "Drop && bass", "banque renommee");
    for (int i = 0; i < 16; ++i) if (w.bank.at (0, i).state == Slot::Empty) w.bank.put (0, i, clip ("still.png"), true, 100);
    check (w.bank.copyTo (1, 0) == false, "copier vers une banque pleine : refuse");
    const int third = w.bank.addBank();
    check (third == 2 && w.bank.nameOf (2) == "Bank 3" && w.bank.copyTo (1, 2) && w.bank.at (2, 0).name == "ramp_h264", "copier un clip vers une autre banque");
    calm();
    w.bank.setBudget (0.1);
    check (w.bank.at (2, 0).state == Slot::Resting && ! w.bank.at (2, 0).picture.isNull() && w.bank.at (0).state == Slot::Ready, QString ("memoire pleine : les autres banques rendent la leur, pas celle qu'on voit (%1 Mo)").arg (w.bank.megabytes(), 0, 'f', 1));
    w.showBank (2);
    w.press (0);
    check (until ([&] { return w.pads->playing[0] == 0; }, 3000), "   un clip au repos part quand meme, une fois relu");
    w.bank.setBudget (500);
    answer = false;
    w.removeBank (2);
    check (w.bank.count() == 3, "enlever une banque pleine : demande d'abord");
    answer = true;
    w.removeBank (2);
    check (w.bank.count() == 2 && w.bank.current() == 1 && w.tabs->count() == 2, "   puis l'enleve");
    settle();
    check (! at (w.viewA->image, 0.5, 0.5).isValid() || w.engine.hasClip (0), "   le clip en cours continue");

    {
        const QSize was = w.size();
        while (w.bank.addBank() >= 0) {}
        w.showBank (15);
        w.resize (1080, 720);
        wait (150);
        w.grab().save (shots + "/vj3a_16.png");
        const QRect t (w.tabs->mapTo (&w, QPoint()), w.tabs->size());
        check (w.bank.count() == 16 && t.right() < w.targets->button (0)->mapTo (&w, QPoint()).x() - 60 && w.width() == 1080, "16 banques au plus, meme sur la petite fenetre");
        while (w.bank.count() > 2) w.bank.removeBank (w.bank.count() - 1);
        w.showBank (1);
        w.resize (was);
        calm();
    }

    section ("9. Le projet");
    const QString shows = tmp.path() + "/shows", one = shows + "/One.fuzzy";
    QDir().mkpath (shows);
    QString proposed;
    w.askSave = [&] (const QString& n) { proposed = n; return shows + "/One"; };
    calm();
    w.tempo->setValue (133.5);
    w.blend->setCurrentIndex (2);
    w.fxLayer->button (1)->click();
    w.rows[Engine::Vhs].amount->setValue (77);
    w.rows[Engine::Vhs].beat->click();
    w.rows[Engine::Vhs].on->click();
    w.showPage (1);
    w.rows[Engine::Echo - 6].amount->setValue (33);
    w.showPage (0);
    check (w.isUnsaved() && w.windowTitle().startsWith ("Untitled") && w.isWindowModified(), "pas enregistre : le titre le dit");
    check (w.saveProject() && proposed == "My show.fuzzy" && w.projectFolder() == one && QFile::exists (one + "/project.json") && ! w.isUnsaved() && w.windowTitle().startsWith ("One"), "Save : demande ou, la premiere fois : " + w.message->text());
    const auto read = [] (const QString& f) { QFile x (f + "/project.json"); return x.open (QIODevice::ReadOnly) ? QJsonDocument::fromJson (x.readAll()).object() : QJsonObject(); };
    const auto put = [] (const QString& f, const QJsonObject& o) { QDir().mkpath (f); QFile x (f + "/project.json"); if (x.open (QIODevice::WriteOnly)) x.write (QJsonDocument (o).toJson()); };
    QJsonObject data = read (one);
    check (data["format"] == "fuzzy-project" && json (data, "timing/tempo").toDouble() == 133.5 && json (data, "apps/vjing/banks").toArray().size() == 2 && json (data, "meta/createdBy").toString().startsWith ("fuzzy-vjing-player/")
           && ! data["media"].toArray().isEmpty() && ! json (data, "media/0/embedded").toBool() && ! QFile::exists (one + "/media"), "format commun de la suite ; les videos restent a leur place");
    w.showBank (0);
    check (! w.isUnsaved(), "changer de banque n'est pas une modification");
    // Un bloc d'une autre appli, ajoute entre-temps, reste
    { QJsonObject apps = data["apps"].toObject(); apps["audioEditor"] = QJsonObject { { "keep", 7 } }; data["apps"] = apps; QJsonArray m = data["media"].toArray(); m.append (QJsonObject { { "id", "ae1" }, { "path", "x.wav" } }); data["media"] = m; put (one, data); }
    const QString number = json (data, "meta/id").toString();
    w.bank.rename (0, "Intro");
    check (w.isUnsaved() && w.saveProject(), "Save encore : sans rien demander");
    data = read (one);
    bool kept = false;
    for (const QJsonValue m : data["media"].toArray()) kept |= m["id"] == "ae1";
    check (kept && json (data, "apps/audioEditor/keep").toInt() == 7 && json (data, "meta/id") == number && QFile::exists (one + "/project.bak.json"), "les donnees des autres applis restent ; l'ancienne version est gardee a cote");

    int chosenButton = 2, questions = 0;
    w.choose = [&] (const QString&, const QStringList&) { ++questions; return chosenButton; };
    w.newProject();
    check (questions == 0 && w.projectFolder().isEmpty() && w.bank.count() == 1 && w.bank.isEmpty() && w.engine.hasClip (0), "New : rien a enregistrer, pas de question ; l'image continue");
    w.openProject (one);
    calm();
    check (w.bank.count() == 2 && w.bank.nameOf (0) == "Intro" && w.bank.nameOf (1) == "Drop & bass" && w.bank.at (1, 1).name == "ramp_h264" && w.bank.at (10).speed == 150 && ! w.bank.at (10).loop, "Open : banques, noms, clips et vitesses");
    w.fxLayer->button (1)->click();
    check (w.tempo->value() == 133.5 && w.blend->currentIndex() == 2 && w.rows[Engine::Vhs].amount->value() == 77 && w.rows[Engine::Vhs].beat->isChecked() && ! w.rows[Engine::Vhs].on->isChecked() && ! w.isUnsaved(), "   tempo, fusion, force des effets ; aucun n'est allume");
    check (json (read (one), "apps/vjing/effects/B/echo/amount").toInt() == 33 && json (read (one), "apps/vjing/effects/B/blackAndWhite/amount").toInt() == 100, "   ceux de la page 2 aussi");
    {
        QJsonObject before = read (one);                         // un projet d'avant la 0.9 : six effets seulement
        QJsonObject apps = before["apps"].toObject(), mine = apps["vjing"].toObject(), all = mine["effects"].toObject();
        for (const char* l : { "A", "B" }) { QJsonObject o = all[l].toObject(); for (const char* e : { "mirror", "split", "zoom", "echo", "pixels", "posterize" }) o.remove (e); all[l] = o; }
        mine["effects"] = all;
        apps["vjing"] = mine;
        before["apps"] = apps;
        put (shows + "/Six.fuzzy", before);
        w.openProject (shows + "/Six.fuzzy");
        calm();
        w.fxLayer->button (1)->click();
        w.showPage (1);
        check (w.rows[Engine::Echo - 6].amount->value() == 50 && w.rows[Engine::Mirror - 6].amount->value() == 16 && ! w.isUnsaved(), "un projet d'avant s'ouvre, les nouveaux effets a leur reglage de depart");
        w.showPage (0);
        w.openProject (one);
        calm();
        w.fxLayer->button (1)->click();
    }
    w.grab().save (shots + "/vj3a.png");
    w.bank.rename (1, "Changed");
    w.newProject();
    check (questions == 1 && w.projectFolder() == one, "modifie : New demande ; Cancel garde tout");
    chosenButton = 1;
    w.newProject();
    w.openProject (one);
    check (w.bank.nameOf (1) == "Drop & bass", "Don't save : le projet du disque n'a pas change");

    // Refus
    put (shows + "/Song.fuzzy", { { "format", "fuzzy-proto" } });
    w.openProject (shows + "/Song.fuzzy");
    check (w.message->text().contains ("DAW Pulses") && w.projectFolder() == one, "projet DAW Pulses : refuse a l'ouverture");
    w.askSave = [&] (const QString&) { return shows + "/Song.fuzzy"; };
    check (! w.saveProjectAs() && read (shows + "/Song.fuzzy")["format"] == "fuzzy-proto", "   et jamais ecrase");
    put (shows + "/Later.fuzzy", { { "format", "fuzzy-project" }, { "version", 1 }, { "apps", QJsonObject { { "vjing", QJsonObject { { "version", 9 } } } } } });
    w.openProject (shows + "/Later.fuzzy");
    check (w.message->text().contains ("newer"), "projet d'une version future : refuse");
    { QDir().mkpath (shows + "/Broken.fuzzy"); QFile x (shows + "/Broken.fuzzy/project.json"); if (x.open (QIODevice::WriteOnly)) x.write ("{ oops"); }
    w.openProject (shows + "/Broken.fuzzy");
    check (w.message->text().contains ("damaged") && w.projectFolder() == one, "projet abime : refuse, l'ancien reste ouvert");

    section ("10. Avec les videos, et les videos perdues");
    w.newProject();
    const QString disk = tmp.path() + "/disk", other = tmp.path() + "/other";
    QDir().mkpath (disk);
    QDir().mkpath (other);
    QFile::copy (clip ("ramp_h264.mp4"), disk + "/a.mp4");
    QFile::copy (clip ("corner.mp4"), other + "/a.mp4");
    QFile::copy (clip ("still.png"), disk + "/s.png");
    w.openFiles ({ disk + "/a.mp4", other + "/a.mp4", disk + "/s.png" });
    w.bank.put (5, disk + "/a.mp4");
    calm();
    w.askSave = [&] (const QString&) { return shows + "/Tour.fuzzy"; };
    w.toggleOutput();
    w.saveWithVideos();
    check (! w.isCopying() && w.message->text().contains ("output off"), "sortie allumee : la copie attend");
    w.toggleOutput();
    w.saveWithVideos();
    check (until ([&] { return ! w.isCopying(); }) && w.projectFolder() == shows + "/Tour.fuzzy", "copie finie : " + w.message->text());
    const QStringList copied = QDir (shows + "/Tour.fuzzy/media/video").entryList (QDir::Files);
    check (copied == QStringList { "a 2.mp4", "a.mp4" } && QFile::exists (shows + "/Tour.fuzzy/media/images/s.png"), "deux videos du meme nom : toutes les deux, une seule fois chacune : " + copied.join (", "));
    data = read (shows + "/Tour.fuzzy");
    check (data["media"].toArray().size() == 3 && json (data, "media/0/embedded").toBool() && json (data, "media/0/path").toString().startsWith ("media/"), "chemins relatifs au projet");
    calm();
    check (w.bank.at (0).path.startsWith (shows) && w.bank.at (0).state == Slot::Ready && w.bank.at (1).clip->info.length < 0.6, "l'appli joue maintenant les copies, les bonnes");
    w.saveWithVideos();
    until ([&] { return ! w.isCopying(); });
    check (QDir (shows + "/Tour.fuzzy/media/video").entryList (QDir::Files).size() == 2, "recommencer ne copie pas en double");
    // Le dossier part sur un autre Mac
    w.newProject();
    QDir (disk).removeRecursively();
    QDir (other).removeRecursively();
    QDir().mkpath (tmp.path() + "/usb");
    QDir().rename (shows + "/Tour.fuzzy", tmp.path() + "/usb/Tour.fuzzy");
    w.openProject (tmp.path() + "/usb/Tour.fuzzy");
    calm();
    check (w.bank.missing() == 0 && w.bank.at (0).state == Slot::Ready && ! w.isUnsaved(), "projet deplace, originaux effaces : tout est la");
    // Des videos simplement rangees ailleurs
    w.newProject();
    QDir().mkpath (disk);
    QFile::copy (clip ("ramp_h264.mp4"), disk + "/b.mp4");
    QFile::copy (clip ("corner.mp4"), disk + "/c.mp4");
    w.openFiles ({ disk + "/b.mp4", disk + "/c.mp4" });
    calm();
    w.askSave = [&] (const QString&) { return shows + "/Moved.fuzzy"; };
    w.saveProject();
    w.newProject();
    QDir().rename (disk, shows + "/clips");
    w.openProject (shows + "/Moved.fuzzy");
    calm();
    check (w.bank.missing() == 0 && w.bank.at (0).path == shows + "/clips/b.mp4" && w.isUnsaved(), "rangees a cote du projet : retrouvees seules, et a enregistrer");
    w.saveProject();
    w.newProject();
    QDir().mkpath (tmp.path() + "/far/away");
    QDir().rename (shows + "/clips", tmp.path() + "/far/away/clips");
    w.openProject (shows + "/Moved.fuzzy");
    calm();
    check (w.bank.missing() == 2, "rangees tres loin : dites absentes");
    chosen = { tmp.path() + "/far/away/clips/b.mp4" };
    w.chooseVideo (0);
    calm();
    check (w.bank.missing() == 0 && w.bank.at (1).path == tmp.path() + "/far/away/clips/c.mp4", "Find… sur l'une : l'autre suit");
    w.saveProject();

    section ("10 bis. Optimize for live, dans l'appli");
    {
        const QString src = tmp.path() + "/src", show = shows + "/Live.fuzzy", place = show + "/optimized";
        QDir().mkpath (src);
        for (int i = 0; i < 12; ++i) QFile::copy (clip ("ramp_hevc.mp4"), src + QString ("/r%1.mp4").arg (i, 2, 10, QChar ('0')));
        QFile::copy (clip ("corner.mp4"), src + "/corner.mp4");
        QFile::copy (clip ("ramp_h264.mp4"), src + "/ramp.mp4");
        const auto copies = [&] { return QDir (place).entryList (QDir::Files); };
        const auto over = [&] { return until ([&] { return ! w.isOptimizing(); }, 30000); };
        QString question;
        const auto formerAsk = w.ask;
        w.ask = [&] (const QString& q, const QString&) { question = q; return answer; };
        w.setPanic (false);
        w.newProject();
        w.openFiles ({ src + "/corner.mp4", src + "/ramp.mp4", clip ("still.png") });
        w.bank.addBank();
        w.bank.put (1, 4, src + "/ramp.mp4", false, 50);
        calm();
        answer = false;
        w.optimizeBank();
        check (! w.isOptimizing() && w.projectFolder().isEmpty() && question.contains ("save the project first"), "projet sans nom : propose de l'enregistrer d'abord, « non » ne fait rien");
        answer = true;
        w.askSave = [&] (const QString&) { return show; };
        w.optimizeBank();
        check (w.isOptimizing() && question.contains ("2 videos") && question.contains ("Live.fuzzy") && ! w.jobText->isHidden(), "annonce le nombre, la place et le dossier : " + QString (question).replace ("\n", " "));
        over();
        check (copies() == QStringList { "corner.mov", "ramp.mov" }, "deux copies dans le projet, pas l'image fixe : " + w.message->text());
        calm();
        check (w.bank.at (0).fast && w.bank.at (1).fast && ! w.bank.at (2).fast && w.bank.at (1, 4).fast && w.jobText->isHidden(), "   utilisees partout, meme dans l'autre banque");
        data = read (show);
        check (json (data, "media/0/optimized").toString() == "optimized/corner.mov" && json (data, "media/0/path").toString() == src + "/corner.mp4" && ! w.isUnsaved(), "   retenues dans le projet, l'original aussi");
        w.optimizeBank();
        check (! w.isOptimizing() && w.message->text().contains ("Nothing"), "   recommencer : rien a faire");

        w.setFade (0);
        w.targets->button (VjWindow::ToA)->click();
        const int direct = w.engine.compressedUploads();
        w.press (0);
        settle();
        check (w.engine.compressedUploads() > direct && near (out (0.2, 0.2), 0, 0, 255) && near (out (0.8, 0.8), 255, 0, 0), "la vraie image : donnee telle quelle a la carte graphique, bonnes couleurs, a l'endroit : " + text (out (0.2, 0.2)) + " / " + text (out (0.8, 0.8)));
        w.engine.noCompressedForTest = true;
        settle();
        const int still = w.engine.compressedUploads();
        w.press (0);
        settle();
        check (w.engine.compressedUploads() == still && near (out (0.2, 0.2), 0, 0, 255) && near (out (0.8, 0.8), 255, 0, 0), "   sur une carte graphique sans HAP : meme image");
        w.engine.noCompressedForTest = false;

        // Reverse
        w.select (1);
        check (w.reverse->isEnabled() && ! w.reverse->isChecked(), "Reverse : possible sur un clip optimise");
        w.reverse->click();
        check (w.bank.at (1).reverse && w.reverse->isChecked() && w.isUnsaved(), "   allume");
        w.press (1);
        const auto light = [&] { return at (w.viewOut->image, 0.5, 0.5).green(); };
        const auto trend = [&] { int up = 0, down = 0, last = light(); for (int i = 0; i < 40; ++i) { wait (30); const int now = light(); (now > last + 1 ? up : now < last - 1 ? down : last) += now == last || std::abs (now - last) <= 1 ? 0 : 1; last = now; } return up - down; };
        const int backwards = trend();
        w.reverse->click();
        const int forwards = trend();
        check (backwards < -5 && forwards > 5, QString ("   l'image va vraiment en arriere, puis en avant sans relancer (%1, %2)").arg (backwards).arg (forwards));
        w.reverse->click();
        w.select (2);
        check (! w.reverse->isEnabled(), "   pas sur une image fixe");
        w.showBank (0);
        w.grab().save (shots + "/vj3b.png");
        w.saveProject();
        w.newProject();
        w.openProject (show);
        calm();
        check (w.bank.at (1).reverse && w.bank.at (1).fast && ! w.isUnsaved(), "projet rouvert : copie et sens retrouves");

        // Reverse sur un clip pas optimise
        w.bank.put (5, src + "/r00.mp4");
        calm();
        w.select (5);
        answer = false;
        w.reverse->click();
        check (! w.isOptimizing() && ! w.bank.at (5).reverse && ! w.reverse->isChecked() && question.contains ("Reverse only plays"), "Reverse sans copie : explique et propose, « non » ne change rien");
        w.toggleOutput();
        question.clear();
        w.reverse->click();
        check (question.isEmpty() && ! w.isOptimizing() && w.message->text().contains ("output off"), "   sortie allumee : aucune question, seulement un message");
        w.optimizeBank();
        check (question.isEmpty() && ! w.isOptimizing(), "   Optimize non plus");
        w.toggleOutput();
        answer = true;
        w.reverse->click();
        check (over(), "   « oui » : la copie se fait");
        calm();
        check (w.bank.at (5).fast && w.bank.at (5).reverse && w.reverse->isChecked(), "   et le clip est a l'envers");

        // Une longue file : pause pendant la sortie, clip enleve, arret
        w.showBank (w.bank.addBank());
        QStringList many;
        for (int i = 1; i < 12; ++i) many << src + QString ("/r%1.mp4").arg (i, 2, 10, QChar ('0'));
        w.openFiles (many);
        calm();
        w.saveProject();
        const int before = (int) copies().size();
        w.optimizeBank();
        w.toggleOutput();
        wait (400);
        const auto now = copies();
        const QString said = w.jobText->text();
        wait (500);
        check (w.isOptimizing() && copies() == now && said.contains ("waits"), "la sortie s'allume : le travail attend (" + said + ")");
        w.grab().save (shots + "/vj3b_wait.png");
        w.toggleOutput();
        w.removeSlot (10);
        w.newProject();
        check (w.isOptimizing() && w.projectFolder() == show, "   pas de changement de projet pendant ce temps");
        answer = false;
        w.close();
        check (w.isVisible() && w.isOptimizing() && question.contains ("Stop and quit"), "   quitter : demande d'abord");
        answer = true;
        check (until ([&] { return copies().filter (".mov").size() > before + 3; }, 20000), "   il reprend quand la sortie s'eteint");
        w.jobCancel->click();
        over();
        check (! w.isOptimizing() && copies().filter (".part").isEmpty() && w.message->text().contains ("Stopped"), "Cancel : " + w.message->text());
        w.optimizeBank();
        over();
        calm();
        int fast = 0;
        for (int i = 0; i < 16; ++i) fast += w.bank.at (i).fast;
        check (fast == 10 && copies().size() == before + 10, QString ("   relance : finit le reste, sans double (%1, %2)").arg (fast).arg (copies().size()));

        // Menage
        w.cleanCopies();
        check (w.message->text().contains ("No optimized copy"), "menage : tout sert, rien a jeter");
        w.useOriginal (0);
        calm();
        check (! w.bank.at (0).fast && w.bank.at (0).state == Slot::Ready, "revenir a l'original");
        w.cleanCopies();
        check (w.message->text().contains ("No optimized copy"), "   le projet enregistre s'en sert encore : pas jetee");
        w.saveProject();
        w.cleanCopies();
        check (copies().size() == before + 9 && question.contains ("Put 1 optimized"), "   enregistre : elle part a la corbeille, elle seule");

        // Copie perdue, original perdu
        w.newProject();
        QFile::remove (place + "/ramp.mov");
        QFile::remove (src + "/corner.mp4");
        w.openProject (show);
        w.showBank (0);
        calm();
        w.select (1);
        check (w.bank.at (1).state == Slot::Ready && ! w.bank.at (1).fast && w.selInfo->text().contains ("missing") && ! w.reverse->isChecked(), "copie effacee : l'original joue, c'est dit");
        check (w.bank.at (0).state == Slot::Ready && w.bank.at (0).fast && w.bank.missing() == 0, "original efface : la copie joue");
        w.askSave = [&] (const QString&) { return shows + "/LiveUsb.fuzzy"; };
        w.saveWithVideos();
        until ([&] { return ! w.isCopying(); }, 20000);
        data = read (shows + "/LiveUsb.fuzzy");
        check (QFile::exists (shows + "/LiveUsb.fuzzy/optimized/corner.mov") && json (data, "media/0/optimized").toString() == "optimized/corner.mov", "Save with videos : les copies partent avec");
        // L'original refait depuis : sa copie n'est plus la bonne
        w.newProject();
        w.openProject (show);
        w.showBank (0);
        calm();
        w.saveProject();
        w.newProject();
        QFile::remove (src + "/r00.mp4");
        QFile::copy (clip ("corner.mp4"), src + "/r00.mp4");
        w.openProject (show);
        calm();
        check (w.bank.at (5).state == Slot::Ready && ! w.bank.at (5).fast && w.bank.at (5).optimized.isEmpty(), "original remplace par une autre video : l'ancienne copie est oubliee");
        w.newProject();
        w.ask = formerAsk;
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 ter. MIDI, dans l'appli");
    {
        const auto send = [&] (int a, int b, int c, const char* device = "Test") { w.onMidi (msg (a, b, c, device)); };
        const auto tapKey = [&] (int n) { send (0x90, n, 100); send (0x80, n, 0); };
        const auto click = [&] (const QString& id)
        {
            for (const auto& [r, name] : w.learnTargets (w.overlay)) if (name == id) { QTest::mouseClick (w.overlay, Qt::LeftButton, {}, r.center()); return true; }
            return false;
        };
        w.newProject();
        w.openFiles ({ clip ("corner.mp4"), clip ("ramp_h264.mp4") });
        w.bank.addBank();
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.setPanic (false);
        tapKey (37);
        check (w.pads->playing[0] == -1, "appareil pas coche : rien ne part");
        w.setLearning (true);
        check (! w.isLearning() && w.midiDialog != nullptr && w.midiDialog->isVisible() && w.message->text().contains ("Check a MIDI device"), "apprendre sans appareil coche : ouvre les reglages et le dit");
        w.midiIn.setListened ({ "Test" });
        check (w.midiDialog->devices.size() == 1 && w.midiDialog->devices[0]->isChecked() && w.midiDialog->devices[0]->text().contains ("not plugged"), "appareil absent mais coche : garde dans la liste");
        tapKey (37);
        check (w.pads->playing[0] == 1 && w.midiDialog->last->text().contains ("C#1 (37)") && w.midiDialog->last->text().contains ("released"), "coche : la note 37 lance le clip 2, et les reglages montrent ce qui arrive");
        w.midiMap.learn (msg (0xB0, 1, 1), "fader");
        w.midiDialog->listLearned();
        wait (50);
        w.midiDialog->grab().save (shots + "/vj3c_settings.png");
        w.midiMap.clear();
        w.midiDialog->accept();

        w.setLearning (true);
        QTest::qWait (50);
        check (w.isLearning() && w.overlay->isVisible() && ! w.learnBar->isHidden(), "le mode MIDI learn s'ouvre");
        check (click ("clip1") && w.picked() == "clip1", "   un clic choisit la commande");
        send (0x80, 60, 0);
        send (0x90, 48, 100);
        check (w.midiMap.commandOf (msg (0x90, 48, 1)) == "clip1" && w.picked().isEmpty() && ! w.learnNext->isHidden(), "   la touche suivante la prend (pas un relachement) : " + w.learnText->text());
        w.learnNext->click();
        send (0x80, 48, 0);
        check (w.midiMap.first == 48 && w.midiMap.all().isEmpty() && w.midiMap.commandOf (msg (0x90, 63, 1)) == "clip16" && w.learnText->text().contains ("C2 to D#3"), "   et les 15 autres sur les touches suivantes : " + w.learnText->text());
        click ("fader");
        send (0x90, 70, 100);
        check (w.picked() == "fader" && w.learnText->text().contains ("needs a knob"), "   crossfader sur une touche : refuse, et attend un potentiometre");
        send (0xB0, 1, 64);
        w.showEffectsOf (0);
        click ("A.vhs.on");
        send (0x90, 72, 100);
        send (0x80, 72, 0);
        check (! w.rows[Engine::Vhs].on->isChecked(), "   apprendre n'execute pas");
        w.overlay->elsewhere (w.fxLayer->button (1)->mapTo (w.centralWidget(), QPoint (5, 5)));
        click ("B.vhs.amount");
        send (0xB0, 2, 10);
        click ("panic");
        send (0x90, 73, 100);
        click ("bank2");
        send (0x90, 74, 100);
        click ("strobe");
        w.grab().save (shots + "/vj3c.png");
        const QSize was = w.size();
        w.resize (1080, 720);
        wait (150);
        w.grab().save (shots + "/vj3c_small.png");
        check (w.overlay->width() == 1080 && w.learnBar->geometry().bottom() < 720 && w.overlay->geometry().bottom() < w.learnBar->mapTo (w.centralWidget(), QPoint()).y(), "   le voile suit la taille de la fenetre, sa barre reste libre");
        w.resize (was);
        click ("strobe");
        check (w.picked().isEmpty(), "   un second clic annule");
        w.setLearning (false);
        check (! w.overlay->isVisible() && w.learnBar->isHidden() && w.midiMap.all().size() == 5, "   Done ferme tout, 5 commandes apprises");

        w.setFade (100);
        send (0xB0, 1, 40);
        send (0xB0, 1, 60);
        check (w.fader->value() == 100 && w.message->text().contains ("take over"), "crossfader : le potentiometre attend (" + w.message->text() + ")");
        for (int v = 60; v <= 127; v += 5) send (0xB0, 1, v);
        send (0xB0, 1, 127);
        send (0xB0, 1, 90);
        check (std::abs (w.fader->value() - 71) <= 1, QString ("   puis le tient (%1)").arg (w.fader->value()));
        w.showEffectsOf (0);
        send (0x90, 72, 100);
        send (0x80, 72, 0);
        check (w.rows[Engine::Vhs].on->isChecked(), "appui court sur VHS : reste allume");
        send (0x90, 72, 100);
        const bool offWhileHeld = ! w.rows[Engine::Vhs].on->isChecked();
        wait (450);
        send (0x80, 72, 0);
        check (offWhileHeld && w.rows[Engine::Vhs].on->isChecked(), "appui long : seulement tant qu'on tient, puis comme avant");
        send (0x90, 73, 100);
        check (w.panic->isChecked(), "Panic au controleur");
        wait (450);
        emit w.midiIn.lost ("Test");
        check (! w.panic->isChecked() && w.message->text().contains ("unplugged"), "   debranche pendant qu'on tient : relache tout seul, et le dit");
        send (0x90, 74, 100);
        check (w.bank.current() == 1, "la banque 2");
        w.showBank (0);
        tapKey (49);
        settle();
        check (w.pads->playing[0] == 1 && w.engine.hasClip (0), "les clips suivent la premiere note choisie");
        asked = 0;
        w.select (1);
        w.midiMap.learn (msg (0x90, 75, 1), "reverse");
        tapKey (75);
        check (asked == 0 && ! w.isOptimizing() && w.message->text().contains ("optimized"), "Reverse sans copie, au controleur : un message, jamais une fenetre");
        tapKey (60);
        check (w.message->text().contains ("empty"), "place vide : un message");
        w.midiMap.learn (msg (0x90, 76, 1), "blend");
        const int blended = w.blend->currentIndex();
        tapKey (76);
        check (w.blend->currentIndex() == (blended + 1) % 5, "Blend sur une touche : le suivant");
        w.midiIn.setListened ({ "Test", "Fuzzy" });
        w.midiSettings();
        w.midiDialog->channel->setCurrentIndex (16);
        send (0x9F, 38, 100, "Fuzzy");
        send (0x8F, 38, 0, "Fuzzy");
        check (w.pads->playing[0] == 1 && w.midiMap.groupChannel == 16 && w.midiDialog->devices.size() == 2 && w.midiDialog->devices[1]->text().contains ("DAW Pulses is not sending"), "un groupe de DAW Pulses, dans l'appli : le pad 2 lance le clip 2");
        wait (50);
        w.midiDialog->grab().save (shots + "/vj4c_settings.png");
        w.midiDialog->channel->setCurrentIndex (0);
        w.midiDialog->accept();
        w.midiIn.setListened ({ "Test" });
        // L'horloge : un fil a part l'envoie, comme DAW Pulses
        {
            std::atomic<bool> stop { false };
            std::atomic<double> bpm { 140 };
            const auto sender = [&] (const char* name) { return std::thread ([&, name] { double next = beat::now(); while (! stop) { std::this_thread::sleep_for (std::chrono::microseconds (500)); if (beat::now() < next) continue; w.midiIn.onClock (name, 0xF8, 0); next += 60 / (bpm * 24); } }); };
            const double own = w.tempo->value();
            const QByteArray projectBefore = QJsonDocument (w.state()).toJson();
            w.midiIn.setListened ({});
            w.clockButton->click();
            check (w.isFollowing() && w.midiDialog->isVisible() && w.message->text().contains ("sends the clock") && w.clockButton->text() == "No clock", "Clock sans appareil coche : ouvre les reglages et le dit");
            w.midiDialog->accept();
            w.midiIn.setListened ({ "Test", "Fuzzy" });
            auto thread = sender ("Fuzzy");
            check (until ([&] { return w.tempo->value() == 140 && w.message->text().contains ("follows"); }) && w.tempo->isReadOnly() && w.clockButton->text() == "Clock" && w.message->text().contains ("follows DAW Pulses") && w.message->text().contains ("Tap once"), "l'horloge arrive : le tempo la suit (" + w.message->text() + ")");
            check (QJsonDocument (w.state()).toJson() == projectBefore, "   sans modifier le projet");
            {
                const QSignalBlocker quiet (w.tempo);            // un affichage un rien a cote ne doit pas rester
                w.tempo->setValue (140.1);
            }
            check (until ([&] { return w.tempo->value() == 140; }, 15000), "   140.1 affiche : redevient 140");
            w.midiIn.onClock ("Fuzzy", 0xFA, 0);
            const double began = beat::now();
            wait (30);
            check (w.engine.followed().placed, "   Start place le temps");
            double apart = 0;
            for (int i = 0; i < 15; ++i) { wait (100); apart = std::max (apart, std::abs (w.engine.beats() - (beat::now() - began) * 140 / 60)); }
            check (apart < 0.12, QString ("   les temps tombent avec les siens (%1 ms d'ecart au plus)").arg (apart * 60000 / 140, 0, 'f', 0));
            w.midiSettings();
            w.midiDialog->showClock();
            check (w.midiDialog->clock->isChecked() && w.midiDialog->clockInfo->text().contains ("from DAW Pulses: 1"), "   les reglages le montrent : " + w.midiDialog->clockInfo->text());
            wait (50);
            w.midiDialog->grab().save (shots + "/vj5a_settings.png");
            w.midiDialog->accept();
            bool frozen = true;                                  // l'interface est bloquee (un menu ouvert) : les temps suivent quand meme
            bpm = 100;
            std::this_thread::sleep_for (std::chrono::milliseconds (1500));
            frozen = std::abs (w.engine.followed().bpm - 100) < 0.5;
            check (frozen && until ([&] { return w.tempo->value() == 100; }), "   le tempo change pendant que la fenetre est bloquee : l'image suit deja");
            for (int i = 0; i < 4; ++i) { w.tapTempo(); wait (200); }
            check (w.tempo->value() == 100, "   Tap ne change plus le tempo, il place le temps");
            w.tempo->setFocus();
            QTest::keyClick (w.tempo, Qt::Key_9);
            check (w.tempo->value() == 100, "   on ne peut pas taper un autre tempo par-dessus");
            w.midiIn.onClock ("Other", 0xF8, 0);
            check (w.engine.followed().from == "Fuzzy", "   un second appareil ne s'en mele pas");
            w.grab().save (shots + "/vj5a.png");
            stop = true;
            thread.join();
            check (until ([&] { return w.clockButton->text() == "No clock" && w.message->text().contains ("no longer"); }, 2000) && w.tempo->value() == 100 && ! w.tempo->isReadOnly() && w.message->text().contains ("no longer"), "horloge perdue : le tempo reste, et c'est dit");
            stop = false;
            thread = sender ("Test");
            check (until ([&] { return w.message->text().contains ("follows Test"); }), "   un autre appareil peut prendre la suite");
            w.setFollow (false);
            check (w.tempo->value() == 100 && ! w.tempo->isReadOnly() && w.state()["tempo"].toDouble() == 100, "Clock eteint : le tempo reste, et devient celui du projet");
            wait (300);
            w.tempo->setValue (own);
            wait (300);
            check (w.tempo->value() == own && ! w.engine.followed().on, "   et l'horloge qui continue ne change plus rien");
            stop = true;
            thread.join();
            w.midiIn.setListened ({ "Test" });
        }
        // Toutes les commandes existent vraiment, et rien ne casse
        std::mt19937 dice (11);
        QElapsedTimer t;
        t.start();
        int n = 0;
        for (const auto& c : VjWindow::commands())
        {
            w.midiMap.learn (msg (0xB1, 5, 1, "Test"), c.id);
            for (const int v : { 0, 127, 0, 64, 127, 3 }) { send (0xB1, 5, v); ++n; }
            w.midiMap.learn (msg (0x91, 5, 1, "Test"), c.id);
            send (0x91, 5, 100);
            send (0x81, 5, 0);
            n += 2;
        }
        check (true, QString ("les %1 commandes, par touche et par potentiometre : %2 ms par message").arg (VjWindow::commands().size()).arg (double (t.elapsed()) / n, 0, 'f', 2));
        w.setPanic (false);
        w.setStrobe (false);
        w.setLearning (true);
        QSet<QString> seen;
        for (int p : { 1, 0 }) for (int l : { 0, 1 }) { w.showPage (p); w.showEffectsOf (l); for (const auto& [r, id] : w.learnTargets (w.overlay)) seen << id; }
        bool known = true;
        for (const QString& id : seen) known &= VjWindow::nameOf (id) != id;
        w.setLearning (false);
        check (known && seen.size() == VjWindow::commands().size() - 3 - (Bank::kMost - w.bank.count()), QString ("tout ce qui s'apprend a un nom, et rien n'est oublie a l'ecran (%1)").arg (seen.size()));

        midi::Map again;
        again.load();
        check (again.first == 48 && again.commandOf (msg (0x90, 72, 1)) == "A.vhs.on" && again.commandOf (msg (0xB0, 1, 1)) == "fader", "les reglages sont gardes dans l'appli");
        w.midiSettings();
        const int all = w.midiDialog->learned->count();
        w.midiDialog->learned->item (0)->setSelected (true);
        w.midiDialog->forget->click();
        check (w.midiDialog->learned->count() == all - 1, "Forget en oublie une");
        answer = true;
        w.midiDialog->forgetAll->click();
        w.midiDialog->notes->setChecked (false);
        tapKey (48);
        check (w.midiMap.all().isEmpty() && w.midiDialog->learned->count() == 0 && w.midiDialog->last->text().contains ("nothing"), "Forget all, et les 16 notes coupees : le controleur ne fait plus rien");
        w.midiDialog->accept();
        w.chooseFiles = [&] (bool) { return chosen; };
        chosenButton = 1;
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quater. La Maschine");
    {
        using fuzzy::control::Shade;
        using fuzzy::control::paletteColor;
        const int mk3 = 0x1600, plus = 0x1820;
        const auto bitOf = [] (const QString& name) { for (const auto& b : fuzzy::control::mk3Buttons()) if (name == b.name) return b.bit; return -1; };
        const auto down = [&] (const char* n) { fake::bit (bitOf (n), true); wait (60); };
        const auto up = [&] (const char* n) { fake::bit (bitOf (n), false); wait (60); };
        const auto hit = [&] (const char* n) { down (n); up (n); };
        const auto padHit = [&] (int n) { fake::pad (n, true); wait (40); fake::pad (n, false); wait (100); };
        const auto on = [&] { return w.maschine.state() == Maschine::On; };
        const auto shot = [&] (const char* name)
        {
            fuzzy::control::Canvas c[2];
            w.drawMaschine (c[0], c[1]);
            QImage i (980, 272, QImage::Format_RGB32);
            i.fill (QColor (60, 60, 66));
            for (int s = 0; s < 2; ++s) for (int y = 0; y < 272; ++y) for (int x = 0; x < 480; ++x) { const auto p = c[s].at (x, y); i.setPixel (x + 500 * s, y, qRgb (p.r, p.g, p.b)); }
            i.save (shots + "/" + name);
        };
        w.newProject();
        w.openFiles ({ clip ("corner.mp4"), clip ("ramp_h264.mp4"), clip ("still.png") });
        w.bank.addBank();
        calm();
        w.setPanic (false);
        w.setStrobe (false);
        w.effectsOff (0);
        w.effectsOff (1);
        w.showEffectsOf (0);
        w.targets->button (VjWindow::ToA)->click();
        check (w.maschine.state() == Maschine::Off && fake::opened == 0, "au lancement, elle n'est jamais prise");
        w.connectMaschine (Maschine::Mk3);
        until ([&] { return w.maschine.state() == Maschine::Off; });
        check (w.message->text().contains ("No Maschine MK3 found"), "pas branchee : " + w.message->text());
        { const std::lock_guard g (fake::lock); fake::plugged = { mk3, plus }; fake::taken = { mk3 }; }
        w.connectMaschine (Maschine::Mk3);
        until ([&] { return w.maschine.state() == Maschine::Off; });
        const bool refused = w.message->text().contains ("Another app");         // tout de suite : une video trop lourde pour ce test peut ecrire par-dessus
        fake::pad (1, true);
        wait (150);
        check (refused && fake::opened == 0 && fake::writes == 0 && fake::images == 0 && w.pads->playing[0] == -1, "deja prise par DAW Pulses : refuse, sans toucher a ses lumieres ni jouer ses pads");
        fake::toRead.clear();
        w.connectMaschine (Maschine::Plus);
        check (until (on) && fake::device.pid == plus && w.message->text().contains ("Maschine+ connected"), "l'autre modele, en meme temps : oui");
        { const std::lock_guard g (fake::lock); fake::taken.clear(); }
        w.connectMaschine (Maschine::Mk3);
        check (until (on) && fake::device.pid == mk3 && fake::opened == 1 && w.maschineText->text() == "Maschine MK3" && ! w.maschineText->isHidden(), "changer de modele : l'ancienne est rendue");
        until ([] { return fake::images >= 2; });
        wait (200);
        fake::sendState();
        check (fake::padLight (1) == paletteColor (16, Shade::Dim) && fake::padLight (16) == 0 && fake::light ("screen_7") > fake::light ("screen_1"), "lumieres : clips prets en blanc doux, places vides eteintes");

        padHit (1);
        padHit (2);
        check (w.pads->playing[0] == 1 && fake::padLight (2) == paletteColor (9, Shade::Bright) && fake::padLight (1) == paletteColor (16, Shade::Dim), "pad 2 : le clip 2 joue sur A, en bleu");
        hit ("nav_right");
        padHit (1);
        check (w.pads->playing[1] == 0 && fake::padLight (1) == paletteColor (14, Shade::Bright), "molette a droite, pad 1 : le clip 1 sur B, en rose");
        down ("select");
        shot ("vj4_select.png");
        padHit (3);
        up ("select");
        check (w.pads->playing[1] == 0 && w.pads->playing[0] == 1 && w.selName->text() == "still", "SELECT + pad : choisi sans etre lance");
        fake::wheel (-1);
        wait (60);
        const QString chosenByWheel = w.selName->text();
        fake::wheel (-3);
        fake::wheel (2);
        wait (60);
        check (chosenByWheel == "ramp_h264" && w.selName->text() != "", "molette : clip d'avant, clip d'apres");
        padHit (9);
        check (w.message->text().contains ("empty") && w.pads->playing[1] == 0, "pad vide : un message, rien d'autre");
        padHit (2);
        w.targets->button (VjWindow::ToA)->click();

        hit ("screen_5");
        check (w.rows[Engine::Vhs].on->isChecked() && fake::light ("screen_5") > fake::light ("screen_4"), "bouton 5 : VHS sur A, et sa lumiere");
        down ("screen_5");
        const bool off = ! w.rows[Engine::Vhs].on->isChecked();
        wait (450);
        up ("screen_5");
        check (off && w.rows[Engine::Vhs].on->isChecked(), "   appui long : tant qu'on tient");
        down ("shift");
        down ("screen_5");
        shot ("vj4_shift.png");
        up ("shift");
        up ("screen_5");
        check (w.rows[Engine::Vhs].beat->isChecked() && w.rows[Engine::Vhs].on->isChecked(), "   Shift : au tempo, meme si Shift est lache avant");
        w.rows[Engine::Grain].amount->setValue (50);
        for (int i = 0; i < 100; ++i) fake::knob (4, 3);
        until ([] { const std::lock_guard g (fake::lock); return fake::toRead.empty(); });
        wait (60);
        check (std::abs (w.rows[Engine::Grain].amount->value() - 80) <= 1, QString ("encodeur 4, 100 petits pas de 0,3 % : le grain passe de 50 a %1").arg (w.rows[Engine::Grain].amount->value()));
        fake::knob (4, 150);
        fake::knob (4, 150);
        fake::knob (4, -100);
        wait (80);
        check (std::abs (w.rows[Engine::Grain].amount->value() - 90) <= 1, "   s'arrete a 100, et redescend tout de suite");
        w.setFade (20);
        fake::knob (8, 100);
        wait (80);
        check (w.fader->value() == 30, "encodeur 8 : le crossfader, a partir de la ou la souris l'a mis");
        hit ("screen_8");
        const int cut = w.fader->value();
        hit ("screen_8");
        check (cut == 100 && w.fader->value() == 0, "bouton 8 : coupe vers B, puis vers A");
        hit ("plug_in");
        check (w.fxShown == 1 && fake::light ("plug_in") > fake::light ("mute"), "PLUG-IN : les effets 7 a 12, et sa lumiere");
        hit ("screen_3");
        check (w.rows[2].on->isChecked() && w.rows[2].on->text() == "Zoom" && w.isOn ("A.zoom.on") && ! w.isOn ("A.mono.on"), "   bouton 3 : Zoom");
        const int zoomed = w.rows[2].amount->value();
        for (int i = 0; i < 20; ++i) { fake::knob (3, 10); wait (3); }
        until ([&] { return w.rows[2].amount->value() >= zoomed + 19; }, 1000);
        check (std::abs (w.rows[2].amount->value() - zoomed - 20) <= 1, QString ("   encodeur 3 : sa force (%1 -> %2)").arg (zoomed).arg (w.rows[2].amount->value()));
        shot ("vj6a_maschine.png");
        hit ("screen_3");
        hit ("plug_in");
        check (w.fxShown == 0 && ! w.isOn ("A.zoom.on") && w.rows[Engine::Vhs].on->text() == "VHS", "   PLUG-IN encore : retour aux six premiers");
        hit ("screen_7");
        check (w.fxLayer->checkedId() == 1 && ! w.rows[Engine::Vhs].on->isChecked(), "bouton 7 : les effets de B");
        hit ("screen_7");
        hit ("mute");
        check (! w.rows[Engine::Vhs].on->isChecked(), "MUTE : effets eteints");
        hit ("note_repeat");
        hit ("stop");
        check (w.strobe->isChecked() && w.panic->isChecked() && fake::light ("stop") > fake::light ("mute"), "NOTE REPEAT : strobe ; STOP : Panic");
        shot ("vj4_panic.png");
        hit ("stop");
        hit ("note_repeat");
        w.select (1);
        hit ("restart");
        check (! w.bank.at (1).loop, "RESTART : Once");
        hit ("restart");
        asked = 0;
        down ("shift");
        hit ("play");
        up ("shift");
        check (asked == 0 && w.message->text().contains ("optimized"), "Shift + PLAY sans copie HAP : un message, jamais une fenetre");
        w.tempo->setValue (120);
        down ("tempo");
        fake::wheel (3);
        fake::wheel (2);
        wait (60);
        up ("tempo");
        check (w.tempo->value() == 125 && w.selName->text() == "ramp_h264", "TEMPO + molette : 125, sans changer de clip");
        hit ("group_b");
        check (w.bank.current() == 1, "groupe B : banque 2");
        hit ("group_c");
        check (w.bank.current() == 1 && w.message->text().contains ("no bank number 3"), "   groupe C : pas encore de banque 3, c'est dit");
        hit ("nav_prev");
        check (w.bank.current() == 0, "   fleche : banque d'avant");
        const bool wasOpen = w.output.isOpen();
        for (const auto& b : fuzzy::control::mk3Buttons()) { fake::bit (b.bit, true); fake::bit (b.bit, false); }
        until ([] { const std::lock_guard g (fake::lock); return fake::toRead.empty(); });
        wait (100);
        check (w.output.isOpen() == wasOpen && ! w.isOptimizing() && asked == 0, "tous les boutons un par un : la sortie n'a pas bouge, aucune fenetre");
        w.setPanic (false);
        w.setStrobe (false);
        w.effectsOff (0);
        w.effectsOff (1);

        // Le trafic
        w.showBank (0);
        w.targets->button (VjWindow::Auto)->click();
        w.engine.setTempo (90);
        wait (400);
        shot ("vj4.png");
        const int still = fake::images;
        wait (600);
        check (fake::images == still, "rien ne change : rien n'est envoye aux ecrans, meme si les videos jouent");
        QElapsedTimer t;
        t.start();
        const int before = fake::images, weight = fake::bytes;
        while (t.elapsed() < 1000) { w.setFade ((int) (t.elapsed() / 10)); wait (5); }
        check (fake::images - before <= 2 * 17 && fake::images - before >= 5, QString ("crossfader pendant 1 s : %1 envois, %2 Ko").arg (fake::images - before).arg ((fake::bytes - weight) / 1024));
        t.restart();
        fuzzy::control::Canvas c1, c2;
        for (int i = 0; i < 50; ++i) w.drawMaschine (c1, c2);
        check (t.elapsed() < 1000, QString ("dessiner les deux ecrans : %1 ms").arg (double (t.elapsed()) / 50, 0, 'f', 1));

        // Debranchee en jouant
        w.showEffectsOf (0);
        down ("screen_3");
        wait (450);
        { const std::lock_guard g (fake::lock); fake::plugged.erase (mk3); }
        check (until ([&] { return w.maschine.state() == Maschine::Waiting; }) && ! w.rows[Engine::Mono].on->isChecked() && w.maschineText->text().contains ("unplugged") && w.engine.hasClip (0), "debranchee : ce qui etait tenu est relache, la video continue");
        std::fill (std::begin (fake::report), std::end (fake::report), 0);
        { const std::lock_guard g (fake::lock); fake::plugged.insert (mk3); fake::pads.clear(); }
        check (until (on, 6000) && until ([] { return fake::padLight (1) > 0; }), "rebranchee : elle revient seule, avec ses lumieres");
        fake::sendState();
        w.maschine.giveBack();
        check (w.maschine.state() == Maschine::Off && fake::opened == 0 && fake::padLight (1) == 0 && fake::light ("screen_7") == 0 && w.maschineText->isHidden(), "rendue : lumieres eteintes, place libre pour DAW Pulses");
        std::mt19937 dice (21);
        w.connectMaschine (Maschine::Mk3);
        until (on);
        for (int i = 0; i < 1500; ++i)
        {
            const int k = (int) (dice() % 6);
            if (k == 0) fake::pad (1 + (int) (dice() % 16), dice() % 2);
            else if (k < 3) fake::bit ((int) (dice() % 72), dice() % 2);
            else if (k < 5) fake::knob (1 + (int) (dice() % 8), (int) (dice() % 300) - 150);
            else fake::wheel ((int) (dice() % 7) - 3);
            if (i % 50 == 0) wait (10);
        }
        until ([] { const std::lock_guard g (fake::lock); return fake::toRead.empty(); });
        check (on(), "1500 gestes au hasard : toujours en vie");
        for (int i = 0; i < 6; ++i) { w.connectMaschine (i % 2 ? Maschine::Mk3 : Maschine::Plus); wait ((int) (dice() % 40)); if (i == 3) w.maschine.giveBack(); }
        until (on);
        check (on() && fake::opened == 1, "connecter et rendre tres vite : une seule prise a la fin");
        w.maschine.giveBack();
        std::fill (std::begin (fake::report), std::end (fake::report), 0);
        w.setPanic (false);
        w.setStrobe (false);
        w.effectsOff (0);
        w.effectsOff (1);
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies. Le mode Live");
    {
        w.newProject();
        w.openFiles ({ clip ("corner.mp4"), clip ("ramp_h264.mp4"), clip ("still.png") });
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.rows[Engine::Vhs].on->click();
        w.resize (1080, 720);
        settle();
        const QSize before = w.size(), pad = w.pads->rectOf (0).size(), button = w.rows[0].on->size();
        const QImage plain = w.grab().toImage();
        const QJsonObject was = w.state();
        QString error;
        w.output.choose (Output::kWindow);
        w.outputSettings();
        w.live->click();
        wait (100);
        check (w.isLive() && w.size() == before && ! w.dialog->isVisible(), QString ("le mode Live : la fenetre garde sa taille (%1 x %2), les reglages se ferment").arg (w.width()).arg (w.height()));
        check (! w.selName->isVisible() && w.fps->isVisible() && w.rows[0].on->height() >= 42 && w.rows[0].on->height() > button.height() && w.panic->height() >= 48 && w.tap->height() >= 48 && w.pads->rectOf (0).height() >= pad.height() - 12, QString ("   ce qui se joue est plus grand (effets %1 -> %2, cases %3 -> %4)").arg (button.height()).arg (w.rows[0].on->height()).arg (pad.height()).arg (w.pads->rectOf (0).height()));
        bool inside = true;                                      // rien ne deborde, meme dans la plus petite fenetre
        for (const QWidget* b : w.centralWidget()->findChildren<QPushButton*>()) if (b->isVisible()) inside &= w.rect().contains (QRect (b->mapTo (&w, QPoint()), b->size()));
        check (inside, "   rien ne deborde a 1080 x 720");
        w.grab().save (shots + "/vj5a_live_small.png");
        check (w.state() == was && w.engine.hasClip (0) && w.rows[Engine::Vhs].on->isChecked(), "   les clips et les effets continuent");
        asked = 0;
        answer = true;
        w.newProject();
        w.openProject (one);
        w.openFiles ({ clip ("square.png") });
        w.chooseVideo (0);
        w.removeSlot (0);
        w.moveSlot (0, 1);
        w.renameBank (0);
        w.removeBank (0);
        w.outputSettings();
        w.midiSettings();
        w.setLearning (true);
        w.saveWithVideos();
        w.optimizeBank();
        w.cleanCopies();
        w.select (1);
        w.setReverse (true);
        check (w.state() == was && asked == 0 && ! w.dialog->isVisible() && ! w.midiDialog->isVisible() && ! w.isLearning() && ! w.isOptimizing() && w.message->text().contains ("Live mode"), "   ni projet, ni place, ni banque, ni reglage ne bouge ; aucune fenetre ne s'ouvre");
        check (! w.pads->acceptDrops(), "   une video deposee est refusee");
        w.press (1);
        w.setFade (0);
        w.setPanic (true);
        w.setPanic (false);
        check (w.pads->playing[0] == 1, "   jouer, Panic, tout le reste marche");
        // La sortie : un clic l'allume, il faut tenir une seconde pour l'eteindre
        w.outButton->click();
        settle();
        check (w.output.isOpen(), "   un clic allume la sortie");
        w.outButton->click();
        w.toggleOutput();
        check (w.output.isOpen() && w.outButton->isChecked() && w.message->text().contains ("hold"), "   un clic, ou le raccourci, ne l'eteint pas : " + w.message->text());
        QTest::mousePress (w.outButton, Qt::LeftButton);
        wait (500);
        QTest::mouseRelease (w.outButton, Qt::LeftButton);
        wait (800);
        check (w.output.isOpen(), "   une demi-seconde non plus");
        QTest::mousePress (w.outButton, Qt::LeftButton);
        wait (1200);
        const bool off = ! w.output.isOpen();
        QTest::mouseRelease (w.outButton, Qt::LeftButton);
        check (off && ! w.output.isOpen() && ! w.outButton->isChecked(), "   tenu une seconde : eteinte, et relacher ne la rallume pas");
        w.outButton->click();
        check (w.output.isOpen(), "   un clic la rallume aussitot");
        answer = false;
        w.close();
        check (w.isVisible() && asked == 1, "   quitter demande toujours");
        answer = true;
        w.resize (1440, 860);
        wait (100);
        const int inLive = w.pads->rectOf (0).height();
        w.setLive (false);
        wait (100);
        check (inLive > w.pads->rectOf (0).height() + 10, QString ("   sur un ecran de portable, les clips sont plus grands (%1 -> %2)").arg (w.pads->rectOf (0).height()).arg (inLive));
        w.setLive (true);
        wait (100);
        w.grab().save (shots + "/vj5a_live.png");
        w.resize (before);
        w.live->click();
        w.toggleOutput();
        w.engine.setPanic (false);
        wait (200);
        check (! w.isLive() && ! w.output.isOpen() && w.size() == before && w.selName->isVisible() && w.rows[0].on->size() == button && w.pads->rectOf (0).size() == pad && w.pads->acceptDrops(), "sortir du mode Live : tout reprend sa taille");
        for (int i = 0; i < 40; ++i) w.live->click();
        wait (100);
        check (! w.isLive() && w.rows[0].on->height() == button.height(), "   quarante fois de suite : pareil");
        w.dialog->close();
        // L'image de secours
        QImage photo (300, 100, QImage::Format_RGB32);
        photo.fill (QColor (20, 160, 60));
        photo.save (tmp.path() + "/card.png");
        w.outputSettings();
        w.dialog->setPicture (tmp.path() + "/card.png");
        QFile::remove (tmp.path() + "/card.png");                // la cle USB est partie
        bool lost = true;
        check (near (at (OutputDialog::panicPicture (lost), 0.5, 0.5), 20, 160, 60) && ! lost, "image de Panic : une copie reste, meme sans l'original");
        w.dialog->setPicture (tmp.path() + "/bad.mp4");
        const bool told = w.message->text().contains ("did not change");
        w.setPanic (true);
        settle();
        check (near (out (0.5, 0.5), 20, 160, 60) && told, "   une image illisible ne remplace pas la bonne, et c'est dit (" + text (out (0.5, 0.5)) + " " + w.message->text() + ")");
        w.setPanic (false);
        w.dialog->setPicture ({});
        check (OutputDialog::panicPicture (lost).isNull() && ! lost, "   Black : plus d'image");
        QSettings().setValue ("output/panicPicture", tmp.path() + "/card.png");
        check (OutputDialog::panicPicture (lost).isNull() && lost, "   choisie autrefois, introuvable : on le sait");
        QSettings().remove ("output/panicPicture");
        w.dialog->close();
        w.effectsOff (0);
        w.resize (1280, 840);
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies b. Les formes");
    {
        w.newProject();
        w.resize (1280, 840);
        QImage dark (64, 36, QImage::Format_RGB32);
        dark.fill (Qt::black);
        dark.save (tmp.path() + "/dark.png");
        w.openFiles ({ tmp.path() + "/dark.png", clip ("corner.mp4") });
        w.bank.addBank();
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.setFade (0);
        w.effectsOff (0);
        settle();
        QMetaObject::invokeMethod (&w, [&] { w.newShape (2); });
        check (w.bank.at (2).shape && w.selected_() == 2 && w.shapes->isVisible() && ! w.rows[0].on->isVisible() && ! w.selName->isVisible() && w.topSlot() == -1, "New shape : dans la place choisie, ses reglages a droite, rien sur la sortie");
        const auto edit = [&] (const Shape& s) { w.bank.setShape (2, s); w.select (2); emit w.shapes->changed (s); w.changeShape (s); };
        w.press (2);
        settle();
        check (w.topSlot() == 2 && w.pads->top == 2 && w.pads->playing[0] == 0 && w.outInfo->text() == "Over the video: Circle" && w.topButton->isVisible(), "un appui : par-dessus la video, qui continue (" + w.outInfo->text() + ")");
        // Ce que dessine la carte graphique, contre la vignette dessinee par Qt
        const auto against = [&] (const Shape& s)
        {
            w.engine.setShape (s);
            settle();
            const QImage want = s.picture ({ 640, 360 });
            int good = 0, all = 0, lit = 0;
            const auto count = [&] { const QImage got = w.viewOut->image; good = all = lit = 0;
            for (int y = 1; y < 360; y += 3) for (int x = 1; x < 640; x += 3)
            {
                const QColor a = want.pixelColor (x, y), b = got.pixelColor (x, y);
                ++all;
                lit += a.lightness() > 60;
                good += near (a, b.red(), b.green(), b.blue(), 45);
            }
            return good > all * 0.98; };
            until (count, 3000);                                 // ici, le processeur dessine : la bonne image peut tarder
            return lit < 20 ? 0.0 : double (good) / all;
        };
        double worst = 1;
        QString which;
        for (int k = 0; k < Shape::kKinds; ++k)
            for (const bool full : { true, false })
                for (const auto& [size, count] : { std::pair { 60, 1 }, { 45, 5 }, { 80, 12 } })
                {
                    Shape s;
                    s.kind = (Shape::Kind) k;
                    s.full = full;
                    s.size = size;
                    s.count = count;
                    const double m = against (s);
                    if (m <= worst) { worst = m; which = s.name() + QString (", %1, taille %2, %3 fois").arg (full ? "pleine" : "vide").arg (size).arg (count); w.viewOut->image.save (shots + "/vj6b_worst.png"); s.picture ({ 640, 360 }).save (shots + "/vj6b_want.png"); }
                }
        check (worst > 0.98, QString ("36 formes comparees a leur vignette, point par point : %1 au pire (%2)").arg (worst, 0, 'f', 3).arg (which));
        Shape star;
        star.kind = Shape::Star;
        star.color = QColor (255, 210, 63);
        star.full = false;
        star.count = 6;
        star.size = 45;
        w.shapes->show (*w.bank.at (2).shape);
        w.shapes->kinds[Shape::Star]->click();
        w.shapes->outline->click();
        w.shapes->row->colors[2]->click();
        w.shapes->count->setValue (6);
        w.shapes->size->setValue (45);
        settle();
        check (*w.bank.at (2).shape == star && w.bank.at (2).name == "Star" && w.outInfo->text().endsWith ("Star") && w.isUnsaved(), "les boutons du panneau reglent la forme, en direct");
        w.shapes->kinds[Shape::Star]->click();
        check (w.shapes->kinds[Shape::Star]->isChecked() && w.shapes->outline->isChecked(), "   un deuxieme clic sur le meme choix ne l'eteint pas");
        w.shapes->row->askColor = [] (const QColor&) { return QColor (1, 2, 200); };
        w.shapes->row->other->click();
        check (w.bank.at (2).shape->color == QColor (1, 2, 200) && w.shapes->row->other->isChecked(), "   une autre couleur");
        w.shapes->row->askColor = [] (const QColor&) { return QColor(); };
        w.shapes->row->other->click();
        check (w.bank.at (2).shape->color == QColor (1, 2, 200), "   annulee : la meme reste");
        w.shapes->row->colors[2]->click();
        w.grab().save (shots + "/vj6b.png");

        // Elle tourne, sans sauter, et bat
        Shape bar;                                               // une seule bande : son angle se lit
        bar.kind = Shape::Bands;
        bar.size = 10;
        bar.color = Qt::white;
        const auto leaning = [&] { double sx = 0, sy = 0; const QImage i = w.viewOut->image; for (int y = 0; y < 360; y += 2) for (int x = 0; x < 640; x += 2) if (i.pixelColor (x, y).lightness() > 128) { const double dx = x - 319.5, dy = y - 179.5; const double d = std::hypot (dx, dy); if (d < 60 || d > 170) continue; const double a = 2 * std::atan2 (dy, dx); sx += std::cos (a); sy += std::sin (a); } return std::atan2 (sy, sx) / 2 * 180 / M_PI; };
        w.engine.setShape (bar);
        settle();
        const double flat = leaning();
        bar.spin = 100;
        w.engine.setShape (bar);
        QElapsedTimer turning;
        turning.start();
        wait (600);
        const double after = leaning(), expected = turning.elapsed() / 1000.0 * 75;
        check (std::abs (flat) < 1 && std::abs (after - expected) < 20, QString ("Rotation : a plat, puis %1 degres apres %2 ms (attendu %3)").arg (after, 0, 'f', 0).arg (turning.elapsed()).arg (expected, 0, 'f', 0));
        Shape dot;
        dot.color = Qt::white;
        dot.size = 50;
        dot.beat = true;
        w.tempo->setValue (60);
        w.engine.setShape (dot);
        settle();
        int least = 100000, most = 0;
        for (int i = 0; i < 40; ++i) { wait (50); int n = 0; for (int x = 0; x < 640; ++x) n += w.viewOut->image.pixelColor (x, 180).lightness() > 128; least = std::min (least, n); most = std::max (most, n); }
        check (std::abs (least - 160) <= 4 && most > 180 && most <= 202, QString ("Beat : le rond grossit d'un quart sur le temps (%1 a %2 points)").arg (least).arg (most));

        // Par-dessus les effets ; Panic cache tout ; les apercus A et B ne la montrent pas
        dot.beat = false;
        w.press (1);
        w.engine.setShape (dot);
        w.setOn ("A.negative.on", true);
        settle();
        check (near (out (0.5, 0.5), 255, 255, 255, 3) && at (w.viewA->image, 0.5, 0.5).lightness() < 200, "les effets restent sur la video, pas sur la forme");
        w.setOn ("A.negative.on", false);
        w.setPanic (true);
        settle();
        check (near (out (0.5, 0.5), 0, 0, 0), "Panic la cache aussi");
        w.setPanic (false);
        settle();
        check (near (out (0.5, 0.5), 255, 255, 255, 3) && w.outInfo->text().contains ("Star"), "   et elle revient avec la video");

        // L'enlever : sa touche, Retour arriere, le bouton sur l'apercu, une autre forme, sa place effacee, un autre projet
        w.press (2);
        settle();
        check (w.topSlot() == -1 && ! w.topButton->isVisible() && ! near (out (0.5, 0.5), 255, 255, 255, 30), "un deuxieme appui l'enleve");
        w.press (2);
        QTest::keyClick (&w, Qt::Key_Backspace);
        const bool byKey = w.topSlot() == -1;
        w.press (2);
        w.showBank (1);
        const bool away = w.pads->top == -1 && w.topButton->isVisible();
        w.topButton->click();
        w.showBank (0);
        check (byKey && away && w.topSlot() == -1, "   Retour arriere aussi ; et le bouton sur l'apercu, meme depuis une autre banque");
        w.newShape();
        check (w.bank.at (3).shape && w.bank.at (3).shape->kind == Shape::Circle, "New shape du menu : la premiere place vide");
        w.press (2);
        w.press (3);
        check (w.topSlot() == 3, "une autre forme la remplace");
        w.removeSlot (3);
        settle();
        check (w.topSlot() == -1 && w.bank.at (3).state == Slot::Empty && ! w.topButton->isVisible(), "sa place effacee : elle s'en va aussi");
        w.press (2);
        w.bank.copyTo (2, 1);
        w.moveSlot (2, 5);
        check (w.topSlot() == 5 && w.bank.at (1, 0).shape && *w.bank.at (1, 0).shape == star, "deplacee : elle reste montree ; copiee dans une autre banque");
        w.moveSlot (5, 2);

        // Une forme n'est pas un clip : ni vitesse, ni boucle, ni Reverse, ni copie HAP
        w.select (2);
        const QJsonObject before = w.state();
        w.setOn ("loop", false);
        w.setOn ("reverse", true);
        w.setValueOf ("speed", 1);
        w.setReverse (true);
        asked = 0;
        w.optimize ({ 2 });
        w.bank.setLargest ({ 1920, 1080 });
        w.bank.setLargest ({ 1280, 720 });
        w.bank.retryMissing();
        check (w.state() == before && asked == 0 && w.bank.at (2).state == Slot::Ready, "les gestes d'un clip ne lui font rien");
        w.tabEffects->click();
        check (! w.shapes->isVisible() && w.rows[0].on->isVisible() && w.ownHead_()->isVisible(), "Effects : les effets des videos reviennent, la forme reste choisie");
        w.select (0);
        w.select (2);
        check (! w.shapes->isVisible(), "   et ce choix est garde d'une forme a l'autre");
        w.tabOwn->click();
        w.setLive (true);
        wait (200);
        w.grab().save (shots + "/vj6b_live.png");
        w.resize (1080, 720);
        wait (200);
        bool inside = true;
        for (const QWidget* b : w.centralWidget()->findChildren<QWidget*>()) if (b->isVisible() && (qobject_cast<const QAbstractButton*> (b) || qobject_cast<const QSlider*> (b))) inside &= w.rect().contains (QRect (b->mapTo (&w, QPoint()), b->size()));
        w.grab().save (shots + "/vj6b_live_small.png");
        const int places = w.bank.firstEmpty();
        w.newShape();
        check (inside && w.shapes->isVisible() && ! w.shapes->row->other->isVisible() && w.bank.firstEmpty() == places, "mode Live : ses reglages restent, tout tient ; en ajouter une est bloque");
        w.setLive (false);
        w.resize (1280, 840);

        // Le projet
        const QString shaped = shows + "/Shapes.fuzzy";
        w.askSave = [&] (const QString&) { return shaped; };
        check (w.saveProjectAs() && json (read (shaped), "media").toArray().size() == 2, "Save : une forme n'est pas un fichier");
        w.newProject();
        check (w.topSlot() == -1 && ! w.topButton->isVisible(), "New : plus rien par-dessus");
        w.openProject (shaped);
        calm();
        check (w.bank.at (2).shape && *w.bank.at (2).shape == star && w.bank.at (1, 0).shape && w.bank.at (1).name == "corner" && ! w.isUnsaved() && w.topSlot() == -1, "Open : elle revient, reglee pareil, pas montree");
        QJsonObject broken = read (shaped);
        QJsonObject apps = broken["apps"].toObject(), mine = apps["vjing"].toObject();
        QJsonArray banks = mine["banks"].toArray();
        QJsonObject one0 = banks[0].toObject();
        QJsonArray slots0 = one0["slots"].toArray();
        slots0.append (QJsonObject { { "slot", 9 }, { "shape", QJsonObject { { "kind", "hexagon" }, { "size", 9000 }, { "count", -4 }, { "spin", "x" }, { "color", "no" } } } });
        one0["slots"] = slots0;
        banks[0] = one0;
        mine["banks"] = banks;
        apps["vjing"] = mine;
        broken["apps"] = apps;
        put (shows + "/Broken.fuzzy", broken);
        w.openProject (shows + "/Broken.fuzzy");
        calm();
        check (w.bank.at (8).shape && w.bank.at (8).shape->kind == Shape::Circle && w.bank.at (8).shape->size == 100 && w.bank.at (8).shape->count == 1, "reglages abimes : ramenes a des valeurs possibles");

        // Le MIDI et la Maschine
        w.showBank (0);
        w.midiIn.setListened ({ "Test" });
        w.midiMap.notes = true;
        const int note = w.midiMap.first + 2;
        w.onMidi (msg (0x90, note, 100));
        w.onMidi (msg (0x80, note, 0));
        const bool shownByNote = w.topSlot() == 2;
        w.setLearning (true);
        wait (50);
        bool learnable = false;
        for (const auto& [r, id] : w.learnTargets (w.overlay)) learnable |= id == "topOff";
        w.setLearning (false);
        w.midiMap.learn (msg (0x90, 99, 1), "topOff");
        w.onMidi (msg (0x90, 99, 100));
        check (shownByNote && learnable && w.topSlot() == -1, "MIDI : sa touche la montre ; « l'enlever » s'apprend");
        w.midiMap.clear();
        { const std::lock_guard g (fake::lock); fake::plugged = { 0x1600 }; fake::taken = {}; }
        w.onPad (3, true);
        const auto lights = w.maschineLights();
        fuzzy::control::Canvas left, right;
        w.drawMaschine (left, right);
        const bool shownByPad = w.topSlot() == 2;
        w.onPad (3, false);
        w.onButton ("shift", true);
        w.onButton ("mute", true);
        w.onButton ("mute", false);
        w.onButton ("shift", false);
        check (shownByPad && lights.pads[2] != lights.pads[0] && w.topSlot() == -1, "Maschine : son pad la montre, en jaune ; Shift + MUTE l'enleve");
        { const std::lock_guard g (fake::lock); fake::plugged = {}; }
        QSettings().remove ("midi/notes");
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies c. Les textes");
    {
        w.newProject();
        w.resize (1280, 840);
        w.openFiles ({ tmp.path() + "/dark.png", clip ("corner.mp4") });
        w.bank.addBank();
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.setFade (0);
        w.effectsOff (0);
        settle();
        w.newTitle (4);
        w.activateWindow();
        wait (100);
        auto* line = w.titles->line;
        check (w.bank.at (4).title && w.selected_() == 4 && w.titles->isVisible() && ! w.shapes->isVisible() && ! w.rows[0].on->isVisible() && w.tabOwn->text() == "Text" && w.topSlot (1) == -1, "New text : dans la place choisie, ses reglages a droite, rien sur la sortie");
        check (w.titles->isTyping() && line->selectedText() == line->text(), "   le curseur est deja dans la case, le texte choisi");
        const QString font = w.bank.at (4).title->font;
        // Le clavier ecrit ; il ne joue plus, sauf Panic
        const int playing = w.pads->playing[0], bankNow = w.bank.current(), fadeNow = w.fader->value();
        const auto key = [&] (int k, const QString& t, quint32 scan) { QKeyEvent down (QEvent::KeyPress, k, Qt::NoModifier, scan, 0, 0, t), up (QEvent::KeyRelease, k, Qt::NoModifier, scan, 0, 0, t); QApplication::sendEvent (QApplication::focusWidget() ? QApplication::focusWidget() : &w, &down); QApplication::sendEvent (QApplication::focusWidget() ? QApplication::focusWidget() : &w, &up); };
        key (Qt::Key_X, "X", 53);                                // la touche du clip 2
        key (Qt::Key_T, "T", 28);
        for (const int k : { Qt::Key_Left, Qt::Key_Right, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down }) key (k, {}, 0);
        key (Qt::Key_Z, "Z", 25);
        key (Qt::Key_Backspace, "\b", 22);
        key (Qt::Key_Backspace, "\b", 22);
        check (line->text() == "X" && w.pads->playing[0] == playing && w.bank.current() == bankNow && w.fader->value() == fadeNow && w.titles->isTyping(), "pendant qu'on ecrit, les touches ecrivent : ni clip, ni banque, ni crossfader (" + line->text() + ")");
        key (Qt::Key_Escape, {}, 9);
        const bool black = w.panic->isChecked() && w.titles->isTyping();
        key (Qt::Key_Escape, {}, 9);
        check (black && ! w.panic->isChecked() && line->text() == "X", "   Echap reste Panic, et le texte n'est pas perdu");
        check (w.bank.at (4).title->text == "TITLE" && w.titles->send->isEnabled() && w.titles->info->text().contains ("Enter"), "   tant qu'il n'y a pas Entree, rien ne change");
        line->setText ("  HELLO   WORLD ");
        key (Qt::Key_Return, "\r", 36);
        check (w.bank.at (4).title->text == "HELLO WORLD" && w.bank.at (4).name == "HELLO WORLD" && ! w.titles->isTyping() && ! w.titles->send->isEnabled(), "Entree : le texte est garde, et le clavier revient aux clips");
        key (Qt::Key_X, "x", 53);
        until ([&] { return w.pads->playing[0] == 1; }, 3000);
        check (w.pads->playing[0] == 1 && w.bank.at (4).title->text == "HELLO WORLD", "   la meme touche joue de nouveau son clip");
        w.press (0);
        settle();

        // Ce que montre la sortie, contre la vignette dessinee par Qt
        const auto lit = [&] (const QImage& i) { QRect r; int n = 0; for (int y = 0; y < 360; ++y) for (int x = 0; x < 640; ++x) if (i.pixelColor (x, y).lightness() > 128) { r |= QRect (x, y, 1, 1); ++n; } return std::pair { r, n }; };
        double worst = 1;
        QString which;
        for (const auto place : { Title::Top, Title::Middle, Title::Bottom })
            for (const int size : { 10, 50, 100 })
                for (const char* words : { "DJ SET", "Écoute la fête, ça gronde à minuit" })
                {
                    Title t;
                    t.font = font;
                    t.text = QString::fromUtf8 (words);
                    t.place = place;
                    t.size = size;
                    w.engine.setTitle (t);
                    const QImage want = t.picture ({ 640, 360 });
                    double m = 0;
                    until ([&] { int good = 0, all = 0; const QImage got = w.viewOut->image; for (int y = 0; y < 360; y += 2) for (int x = 0; x < 640; x += 2) { const int a = want.pixelColor (x, y).lightness(), b = got.pixelColor (x, y).lightness(); if (a < 60 && b < 60) continue; ++all; good += std::abs (a - b) < 110; } m = all < 20 ? 0 : double (good) / all; return m > 0.93; }, 3000);
                    if (m <= worst) { worst = m; which = t.text + QString (" %1 %2").arg (size).arg (int (place)); w.viewOut->image.save (shots + "/vj6c_worst.png"); want.save (shots + "/vj6c_want.png"); }
                }
        check (worst > 0.9, QString ("18 textes compares a leur vignette, sur les lettres seulement : %1 au pire (%2)").arg (worst, 0, 'f', 3).arg (which));
        Title t;
        t.font = font;
        t.text = QString ("Supercalifragilisticexpialidocious").repeated (3);
        t.size = 100;
        const auto wide = t.draw (1.2), small = [&] { Title a = t; a.text = "WWWW WWWW " + QString ("palabra ").repeated (24); return a; }().draw (1.2);
        check (wide.width < 1600 && small.width < 1600 && small.height < 900, QString ("un mot trop large, une phrase trop longue : reduits, tout tient (%1 ; %2 x %3)").arg (wide.width).arg (small.width).arg (small.height));
        t.move = Title::Sideways;
        const auto band = t.draw (1.2);
        check (band.width > 1600 && band.image.width() <= 4096 && band.image.height() > 1, QString ("   de cote : une seule ligne, sans depasser la carte graphique (%1 points, %2 pixels)").arg (band.width).arg (band.image.width()));
        w.engine.setTitle ({});
        settle();

        // La sortie ne change qu'a Entree
        w.press (4);
        settle();
        const int before = lit (w.viewOut->image).second;
        check (w.topSlot (1) == 4 && w.pads->topText == 4 && w.topButton->isVisible() && w.outInfo->text() == "Over the video: HELLO WORLD" && before > 200 && w.titles->info->text() == "The audience sees this text", "un appui : par-dessus la video (" + w.outInfo->text() + ")");
        w.titles->type();
        key (Qt::Key_I, "I", 31);
        settle();
        const int during = lit (w.viewOut->image).second;
        check (during == before && w.titles->info->text().startsWith ("Still on the output"), "on ecrit : le public voit encore l'ancien (" + w.titles->info->text() + ")");
        w.grab().save (shots + "/vj6c_typing.png");
        // Un pad MIDI joue un clip pendant ce temps : la case ne bouge pas
        w.midiIn.setListened ({ "Test" });
        w.midiMap.notes = true;
        w.onMidi (msg (0x90, w.midiMap.first + 1, 100));
        w.onMidi (msg (0x80, w.midiMap.first + 1, 0));
        until ([&] { return w.pads->playing[0] == 1; }, 3000);
        check (w.pads->playing[0] == 1 && w.titles->isTyping() && line->text() == "I" && w.selected_() == 4, "   un pad MIDI joue son clip sans deranger ce qu'on ecrit");
        w.onMidi (msg (0x90, w.midiMap.first, 100));
        w.onMidi (msg (0x80, w.midiMap.first, 0));
        w.select (0);
        const bool gone = ! w.titles->isTyping() && ! w.titles->isVisible();
        w.select (4);
        check (gone && line->text() == "I" && w.bank.at (4).title->text == "HELLO WORLD", "   un autre clip choisi, puis retour : le brouillon est la, toujours pas envoye");
        w.titles->send->click();
        settle();
        const int sent = lit (w.viewOut->image).second;
        check (sent > 20 && sent < before / 3 && w.outInfo->text().endsWith (": I") && w.message->text().contains ("now sees"), "Update : le public voit le nouveau");
        w.titles->type();
        line->clear();
        key (Qt::Key_Return, "\r", 36);
        settle();
        check (lit (w.viewOut->image).second == 0 && w.topSlot (1) == 4 && w.bank.at (4).name == "Text", "   un texte vide : rien a l'ecran, sans erreur");
        w.titles->type();
        line->setText ("MUNDI RUPTOR");
        key (Qt::Key_Return, "\r", 36);

        // Les reglages, en direct
        w.titles->row->colors[2]->click();
        w.titles->size->setValue (30);
        w.titles->places[Title::Bottom]->click();
        settle();
        const QRect low = lit (w.viewOut->image).first;
        check (low.top() > 200 && low.bottom() < 350 && w.bank.at (4).title->size == 30 && w.bank.at (4).title->color == QColor (255, 210, 63) && ! w.titles->speed->isVisible(), "couleur, taille, place : en direct");
        w.titles->moves[Title::Sideways]->click();
        w.titles->speed->setValue (30);
        w.press (4);
        until ([&] { return lit (w.viewOut->image).second == 0; }, 3000);
        w.press (4);                                             // il repart du bord droit
        QElapsedTimer going;
        going.start();
        const double span = w.bank.at (4).title->draw (1).width;
        until ([&] { return lit (w.viewOut->image).first.width() > 60; }, 4000);
        const double left1 = lit (w.viewOut->image).first.left(), t1 = going.elapsed() / 1000.0;
        wait (1000);
        const double left2 = lit (w.viewOut->image).first.left(), t2 = going.elapsed() / 1000.0, want = (t2 - t1) * 240 * 0.4;
        check (w.titles->speed->isVisible() && std::abs ((left1 - left2) - want) < 25, QString ("Sideways : entre a droite et avance vers la gauche (%1 points, attendu %2 ; large de %3)").arg (left1 - left2).arg (want, 0, 'f', 0).arg (span, 0, 'f', 0));
        w.titles->moves[Title::Up]->click();
        check (! w.titles->places[0]->isEnabled(), "Up : Top, Middle, Bottom ne servent plus");
        w.titles->moves[Title::Still]->click();
        w.titles->places[Title::Middle]->click();
        w.titles->beat->click();
        w.tempo->setValue (60);
        settle();
        int least = 10000, most = 0;
        for (int i = 0; i < 40; ++i) { wait (50); const int n = lit (w.viewOut->image).first.width(); least = std::min (least, n); most = std::max (most, n); }
        check (most > least * 1.06 && most < least * 1.16, QString ("Beat : il grossit sur le temps (%1 a %2 points)").arg (least).arg (most));
        w.titles->beat->click();

        // Avec une forme : les deux ensemble, le texte devant
        w.newShape (5);
        Shape disc;
        disc.size = 80;
        disc.color = QColor (24, 160, 255);
        w.changeShape (disc);
        w.press (5);
        settle();
        const auto both = [&] { int blue = 0, yellow = 0; for (int x = 0; x < 640; ++x) for (int y = 150; y < 210; ++y) { const QColor c = w.viewOut->image.pixelColor (x, y); blue += near (c, 24, 160, 255, 20); yellow += near (c, 255, 210, 63, 20); } return blue > 500 && yellow > 500; };
        check (both() && w.topSlot() == 5 && w.topSlot (1) == 4 && w.outInfo->text() == "Over the video: Circle + MUNDI RUPTOR", "une forme et un texte ensemble, le texte devant (" + w.outInfo->text() + ")");
        w.select (4);
        settle();
        w.grab().save (shots + "/vj6c.png");
        w.press (5);
        const bool textStays = w.topSlot() == -1 && w.topSlot (1) == 4 && w.topButton->isVisible();
        w.press (5);
        w.newTitle (6);
        w.press (6);
        check (textStays && w.topSlot (1) == 6 && w.topSlot() == 5, "enlever l'un laisse l'autre ; un autre texte remplace le premier");
        w.setPanic (true);
        settle();
        check (near (out (0.5, 0.5), 0, 0, 0), "Panic cache les deux");
        w.setPanic (false);
        w.titles->line->clearFocus();
        QTest::keyClick (&w, Qt::Key_Backspace);
        settle();
        check (w.topSlot() == -1 && w.topSlot (1) == -1 && ! w.topButton->isVisible() && near (out (0.5, 0.5), 0, 0, 0), "Retour arriere enleve les deux");
        w.press (6);
        w.removeSlot (6);
        check (w.topSlot (1) == -1, "sa place effacee : il s'en va aussi");

        // Pas un clip ; mode Live ; projet
        w.select (4);
        const QJsonObject state = w.state();
        w.setOn ("loop", false);
        w.setOn ("reverse", true);
        w.setValueOf ("speed", 1);
        w.setReverse (true);
        w.optimize ({ 4 });
        w.bank.setLargest ({ 1920, 1080 });
        w.bank.setLargest ({ 1280, 720 });
        check (w.state() == state && w.bank.at (4).state == Slot::Ready, "les gestes d'un clip ne lui font rien");
        w.titles->moves[Title::Sideways]->click();
        w.press (4);
        w.setLive (true);
        w.resize (1080, 720);
        wait (200);
        bool inside = true;
        for (const QWidget* b : w.centralWidget()->findChildren<QWidget*>()) if (b->isVisible() && (qobject_cast<const QAbstractButton*> (b) || qobject_cast<const QSlider*> (b) || qobject_cast<const QLineEdit*> (b) || qobject_cast<const QComboBox*> (b))) inside &= w.rect().contains (QRect (b->mapTo (&w, QPoint()), b->size()));
        QString cut;                                             // un mot coupe ou une case trop basse
        for (const auto& [list, n] : { std::pair<QPushButton**, int> { w.titles->moves, 3 }, { w.titles->places, 3 }, { w.titles->sides, 3 }, { w.titles->writings, 2 }, { w.titles->over->on, 3 } })
            for (int i = 0; i < n; ++i) if (const QPushButton* b = list[i]; b->fontMetrics().horizontalAdvance (b->text()) > b->width() - 2 || b->height() < 36 || b->mapTo (&w, QPoint (0, b->height())).y() > w.titles->angle->mapTo (&w, QPoint()).y()) cut += b->text() + " ";
        check (cut.isEmpty(), "   aucun mot coupe " + cut);
        w.titles->type();
        key (Qt::Key_O, "O", 32);
        w.grab().save (shots + "/vj6c_live_small.png");
        key (Qt::Key_Return, "\r", 36);
        const int places = w.bank.firstEmpty();
        w.newTitle();
        check (inside && w.bank.at (4).title->text == "O" && ! w.titles->row->other->isVisible() && w.bank.firstEmpty() == places, "mode Live : on peut changer le texte, tout tient ; en ajouter un est bloque");
        w.setLive (false);
        w.resize (1280, 840);
        w.bank.copyTo (4, 1);
        const Title kept = *w.bank.at (4).title;
        const QString titled = shows + "/Titles.fuzzy";
        w.askSave = [&] (const QString&) { return titled; };
        check (w.saveProjectAs(), "Save");
        w.newProject();
        check (w.topSlot (1) == -1, "New : plus rien par-dessus");
        w.openProject (titled);
        calm();
        check (w.bank.at (4).title && *w.bank.at (4).title == kept && w.bank.at (1, 0).title && w.bank.at (5).shape && w.bank.at (1).name == "corner" && ! w.isUnsaved() && w.topSlot (1) == -1, "Open : il revient, regle pareil, pas montre");
        Title odd = Title::fromJson ({ { "text", QString (5000, 'x') }, { "size", -4 }, { "speed", 1e9 }, { "move", 12 }, { "color", "no" }, { "font", "Nowhere Sans" } });
        check (odd.text.size() == Title::kLongest && odd.size == 5 && odd.speed == 100 && odd.move == Title::Still && odd.color == QColor (255, 255, 255), "reglages abimes : ramenes a des valeurs possibles");
        odd.text = "FAR";
        w.bank.putTitle (7, odd);
        w.select (7);
        w.press (7);
        settle();
        check (w.titles->info->text() == "“Nowhere Sans” is not on this computer" && lit (w.viewOut->image).second > 20, "police absente : c'est dit, et le texte s'affiche quand meme");
        w.titles->moves[Title::Up]->click();
        check (w.bank.at (7).title->font == "Nowhere Sans", "   et son nom reste dans le projet");
        w.topOff();

        // La Maschine
        { const std::lock_guard g (fake::lock); fake::plugged = { 0x1600 }; fake::taken = {}; }
        w.onPad (5, true);
        const auto lights = w.maschineLights();
        fuzzy::control::Canvas left, right;
        w.drawMaschine (left, right);
        const bool byPad = w.topSlot (1) == 4;
        w.onPad (5, false);
        w.onButton ("shift", true);
        w.onButton ("mute", true);
        w.onButton ("mute", false);
        w.onButton ("shift", false);
        check (byPad && lights.pads[4] != lights.pads[0] && w.topSlot (1) == -1, "Maschine : son pad le montre, en jaune ; Shift + MUTE l'enleve");
        { const std::lock_guard g (fake::lock); fake::plugged = {}; }
        QSettings().remove ("midi/notes");
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies d. Les webcams");
    {
        // De fausses cameras : chacune envoie une couleur unie, 30 fois par seconde
        struct FakeCam : camera::Source
        {
            std::atomic<bool> stop { false };
            std::thread t;
            std::atomic<int>* count;
            FakeCam (camera::Sink sink, uchar luma, QSize size, std::atomic<int>* c, std::atomic<bool>* mute) : count (c)
            {
                ++*count;
                t = std::thread ([this, sink, luma, size, mute]
                {
                    while (! stop)
                    {
                        std::this_thread::sleep_for (std::chrono::milliseconds (33));
                        if (*mute) continue;
                        auto f = std::make_shared<video::Frame>();
                        f->kind = video::Frame::Nv12;
                        f->width = size.width();
                        f->height = size.height();
                        f->plane[0] = QByteArray (qsizetype (f->width) * f->height, (char) luma);
                        f->plane[1] = QByteArray (qsizetype (f->width) * f->height / 2, (char) 128);
                        sink (f);
                    }
                });
            }
            ~FakeCam() override { stop = true; t.join(); --*count; }
        };
        std::mutex guard;
        QList<camera::Device> plugged;
        std::atomic<int> opened { 0 }, asks { 0 }, tries { 0 };
        std::atomic<bool> mute { false }, refuse { false };
        std::atomic<uchar> luma { 235 };
        std::atomic<int> width { 0 };
        camera::Access access = camera::Access::Granted;
        std::function<void (bool)> answer;
        const auto real = camera::system();
        camera::system() = { [&] { const std::lock_guard g (guard); return plugged; }, [&] { return access; }, [&] (std::function<void (bool)> f) { ++asks; answer = f; },
            [&] (const QString& id, QSize size, camera::Sink sink, QString& error) -> std::unique_ptr<camera::Source>
            {
                ++tries;
                std::this_thread::sleep_for (std::chrono::milliseconds (400));             // une vraie met du temps a demarrer
                bool here = false;
                { const std::lock_guard g (guard); for (const auto& d : plugged) here |= d.id == id; }
                if (refuse || ! here) { error = "another app is using it"; return {}; }
                width = size.width();
                return std::make_unique<FakeCam> (sink, luma, size, &opened, &mute);
            } };
        const auto plug = [&] (QList<camera::Device> l) { const std::lock_guard g (guard); plugged = std::move (l); };
        const camera::Device inside { "in-1", "FaceTime HD Camera" }, usb { "usb-0x1420", "USB Camera" };
        plug ({ inside, usb });
        w.newProject();
        w.resize (1280, 840);
        w.openFiles ({ tmp.path() + "/dark.png", clip ("corner.mp4") });
        w.bank.addBank();
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.setFade (0);
        settle();
        w.cameras.setLargest ({ 1280, 720 });
        w.newCamera (inside);
        until ([&] { return w.bank.at (2).state == Slot::Ready; }, 3000);
        check (w.bank.at (2).camera && w.bank.at (2).state == Slot::Ready && w.bank.at (2).name == inside.name && opened == 0 && w.selected_() == 2 && ! w.loop->isEnabled() && ! w.speed->isEnabled() && ! w.reverse->isEnabled(), "New camera : dans une place vide, eteinte tant qu'on ne s'en sert pas");
        QElapsedTimer since;
        since.start();
        w.press (2);
        const qint64 blocked = since.elapsed();
        wait (150);
        const bool still = w.pads->playing[0] == 0 && near (out (0.5, 0.5), 0, 0, 0);
        until ([&] { return w.pads->playing[0] == 2 && out (0.5, 0.5).lightness() > 240; }, 4000);
        check (blocked < 100 && still && w.pads->playing[0] == 2 && out (0.5, 0.5).lightness() > 240, QString ("un appui : l'image en cours reste pendant qu'elle demarre, puis la camera (fenetre bloquee %1 ms)").arg (blocked));
        check (opened == 1 && width == 1280 && w.selInfo->text().contains ("live"), "   allumee une fois, a la taille de la puissance choisie (" + w.selInfo->text() + QString (" %1 %2)").arg (opened.load()).arg (width.load()));
        w.setOn ("A.negative.on", true);
        w.rows[1].amount->setValue (100);
        until ([&] { return out (0.5, 0.5).lightness() < 20; }, 3000);
        check (out (0.5, 0.5).lightness() < 20, "   les effets s'y appliquent, comme a un clip");
        w.setOn ("A.negative.on", false);
        w.grab().save (shots + "/vj5b.png");
        // Sur les deux couches
        w.targets->button (VjWindow::ToB)->click();
        since.restart();
        w.press (2);
        check (w.pads->playing[1] == 2 && opened == 1 && since.elapsed() < 100, "deja allumee : l'autre couche part tout de suite, sans l'allumer deux fois");
        w.press (1);
        w.targets->button (VjWindow::ToA)->click();

        until ([&] { return out (0.5, 0.5).lightness() > 240; }, 3000);
        w.cameras.setLargest ({ 1920, 1080 });
        const bool kept = out (0.5, 0.5).lightness() > 240;
        until ([&] { return width == 1920 && w.cameras.isLive (inside.id); }, 4000);
        settle();
        check (kept && width == 1920 && opened == 1 && out (0.5, 0.5).lightness() > 240, "autre puissance en plein jeu : rallumee a la bonne taille, sans noir");

        // Debranchee en plein jeu
        plug ({ usb });
        until ([&] { return w.bank.at (2).state == Slot::Missing && opened == 0; }, 4000);
        settle();
        check (w.bank.at (2).state == Slot::Missing && opened == 0 && w.message->text().contains ("last picture stays") && out (0.5, 0.5).lightness() > 240, "debranchee : sa derniere image reste, c'est dit (" + w.message->text() + ")");
        w.press (2);
        check (w.pads->playing[0] == 2 && w.message->text().contains ("not connected"), "   un appui sur sa place le redit, sans rien couper");
        luma = 16;
        plug ({ { "in-7", inside.name }, usb });                  // revenue, avec un autre numero : une autre prise
        until ([&] { return w.message->text().contains ("is back"); }, 4000);
        until ([&] { return out (0.5, 0.5).lightness() < 15; }, 4000);
        check (opened == 1 && w.bank.at (2).state == Slot::Ready && out (0.5, 0.5).lightness() < 15, "rebranchee sur une autre prise : elle repart seule");

        // Muette, ou prise par une autre appli
        mute = true;
        until ([&] { return w.message->text().contains ("gives no picture"); }, 9000);
        check (w.message->text().contains ("gives no picture") && w.pads->playing[0] == 2, "plus d'image : c'est dit, la derniere reste");
        mute = false;
        luma = 235;
        until ([&] { return out (0.5, 0.5).lightness() > 240; }, 9000);
        until ([&] { return out (0.5, 0.5).lightness() > 240; }, 9000);
        check (out (0.5, 0.5).lightness() > 240, "   elle est rallumee toute seule");
        w.newCamera (usb, 5);
        until ([&] { return w.bank.at (5).state == Slot::Ready; }, 3000);
        refuse = true;
        w.press (5);
        until ([&] { return w.message->text().contains ("another app"); }, 4000);
        check (w.message->text().contains ("another app") && w.pads->playing[0] == 2, "prise par une autre appli : c'est dit (" + w.message->text() + ")");
        refuse = false;
        w.press (5);
        w.press (0);
        wait (900);
        check (w.pads->playing[0] == 0, "un autre clip pendant qu'elle demarre : elle ne prend pas sa place ensuite");

        // Elle s'eteint quand elle ne sert plus ; en mode Live, celles de la banque restent pretes
        w.cameras.idle = 3;
        until ([&] { return opened == 0; }, 6000);
        check (opened == 0, "plus utilisees : eteintes");
        w.setLive (true);
        until ([&] { return opened == 2 && w.cameras.isLive (inside.id); }, 6000);
        wait (2500);
        since.restart();
        w.press (2);
        check (opened == 2 && w.pads->playing[0] == 2 && since.elapsed() < 100, "mode Live : deja allumees, depart immediat");
        const int before = w.bank.firstEmpty();
        w.newCamera (usb);
        check (w.bank.firstEmpty() == before, "   en ajouter une est bloque");
        refuse = true;
        plug ({ { "in-7", inside.name } });
        until ([&] { return opened == 1; }, 4000);
        plug ({ { "in-7", inside.name }, usb });
        wait (1500);
        w.message->clear();
        const int soFar = tries;
        wait (3500);
        check (tries - soFar <= 1 && ! w.message->text().contains ("another app"), QString ("   preparee d'avance mais refusee : pas de message en boucle (%1 essais)").arg (tries - soFar));
        refuse = false;
        w.setLive (false);
        w.press (0);

        // Pas un clip ; projet
        w.select (2);
        const QJsonObject state = w.state();
        w.setOn ("loop", false);
        w.setOn ("reverse", true);
        w.setValueOf ("speed", 1);
        w.setReverse (true);
        asked = 0;
        w.askSave = [] (const QString&) { return QString(); };
        w.optimize ({ 2 });
        w.optimizeBank();
        w.cancelOptimizing();
        w.bank.setLargest ({ 1920, 1080 });
        w.bank.setLargest ({ 1280, 720 });
        w.bank.retryMissing();
        w.bank.lookIn (tmp.path());
        check (w.state() == state && w.bank.at (2).state == Slot::Ready, "les gestes d'un clip ne lui font rien");
        w.bank.copyTo (2, 1);
        w.moveSlot (2, 7);
        const QString filmed = shows + "/Filmed.fuzzy";
        w.askSave = [&] (const QString&) { return filmed; };
        check (w.saveProjectAs() && json (read (filmed), "media").toArray().size() == 2, "Save : une camera n'est pas un fichier");
        w.newProject();
        plug ({ { "other", "Other Mac Camera" } });
        wait (1300);
        w.openProject (filmed);
        until ([&] { return w.bank.at (7).state == Slot::Missing; }, 4000);
        check (w.bank.at (7).camera && *w.bank.at (7).camera == inside && w.bank.at (7).state == Slot::Missing && w.bank.at (1, 0).camera && ! w.isUnsaved() && w.bank.missing() == 0, "Open sur un autre ordinateur : sa place reste, « not connected »");
        w.newCamera ({ "other", "Other Mac Camera" }, 7);
        until ([&] { return w.bank.at (7).state == Slot::Ready; }, 4000);
        check (w.bank.at (7).name == "Other Mac Camera" && w.bank.at (7).state == Slot::Ready, "   Change the camera : une autre, a la meme place");

        // La permission de macOS
        access = camera::Access::NotAsked;
        w.setLive (true);
        w.press (7);
        check (asks == 0 && w.message->text().contains ("leave Live mode"), "permission jamais demandee : pas de question en mode Live, c'est dit");
        w.setLive (false);
        w.press (7);
        const bool once = asks == 1 && tries > 0;
        access = camera::Access::Granted;
        std::thread ([&] { answer (true); }).join();
        until ([&] { return w.pads->playing[0] == 7; }, 4000);
        check (once && w.pads->playing[0] == 7, "   sinon macOS demande ; oui : elle part");
        w.press (0);
        until ([&] { return opened == 0; }, 6000);
        access = camera::Access::Denied;
        w.press (7);
        check (w.message->text().contains ("System Settings") && w.pads->playing[0] == 0, "   refusee : ou aller est ecrit");
        access = camera::Access::Granted;

        // La Maschine
        w.select (7);
        fuzzy::control::Canvas left, right;
        w.drawMaschine (left, right);
        const auto lights = w.maschineLights();
        check (lights.pads[7] != lights.pads[8], "Maschine : son pad est allume");
        plug ({});
        w.newProject();
        w.cameras.idle = 60;

        // Linux : la vraie lecture V4L2, avec un faux appareil derriere les appels au systeme
        {
            using namespace camera::v4l;
            const Calls was = calls();
            static uchar memory[4][64 * 48 * 2];
            QByteArray jpeg;
            { QImage i (64, 48, QImage::Format_RGB32); i.fill (QColor (200, 40, 40)); QBuffer b (&jpeg); b.open (QIODevice::WriteOnly); i.save (&b, "JPG", 95); }
            bool withJpeg = false;
            std::atomic<int> turn { 0 }, closed { 0 }, freed { 0 };
            std::atomic<bool> gone { false }, on { false };
            calls() = { [] (const char* p) { return QByteArray (p) == "/dev/video2" ? 42 : -1; }, [&] (int) { ++closed; },
                [&] (int, unsigned long what, void* arg)
                {
                    if (what == VIDIOC_QUERYCAP) { auto& c = *(v4l2_capability*) arg; std::strcpy ((char*) c.card, "Fake Cam"); std::strcpy ((char*) c.bus_info, "usb-1.2"); c.capabilities = V4L2_CAP_DEVICE_CAPS; c.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING; return 0; }
                    if (what == VIDIOC_S_FMT) { auto& f = ((v4l2_format*) arg)->fmt.pix; f.width = 64; f.height = 48; if (! withJpeg) f.pixelformat = V4L2_PIX_FMT_YUYV; f.bytesperline = withJpeg ? 0 : 128; return 0; }
                    if (what == VIDIOC_QUERYBUF) { auto& b = *(v4l2_buffer*) arg; b.length = sizeof memory[0]; b.m.offset = b.index; return 0; }
                    if (what == VIDIOC_STREAMON) on = true;
                    if (what == VIDIOC_STREAMOFF) on = false;
                    if (what == VIDIOC_DQBUF)
                    {
                        auto& b = *(v4l2_buffer*) arg;
                        b.index = (quint32) (turn++ % 4);
                        b.flags = 0;
                        if (withJpeg) { std::memcpy (memory[b.index], jpeg.constData(), (size_t) jpeg.size()); b.bytesused = (quint32) jpeg.size(); }
                        else { for (size_t k = 0; k < sizeof memory[0]; k += 4) { memory[b.index][k] = 100; memory[b.index][k + 1] = 90; memory[b.index][k + 2] = 101; memory[b.index][k + 3] = 200; } b.bytesused = sizeof memory[0]; }
                    }
                    return 0;
                },
                [] (int, size_t, long at) -> void* { return memory[at]; }, [&] (void*, size_t) { ++freed; },
                [&] (int, int) { std::this_thread::sleep_for (std::chrono::milliseconds (10)); return gone ? -1 : 1; } };
            const auto sys = camera::native();
            const auto l = sys.devices();
            bool good[2] {};
            for (const bool j : { false, true })
            {
                withJpeg = j;
                freed = 0;
                camera::Feed feed;
                QString error;
                {
                    const auto s = sys.open ("usb-1.2", { 1280, 720 }, [&] (const video::FramePtr& f) { feed.push (f); }, error);
                    wait (100);
                    const auto f = feed.now();
                    if (s == nullptr || f == nullptr) continue;
                    good[j] = f->width == 64 && f->height == 48 && on;
                    if (j) { const auto* p = (const uchar*) f->plane[0].constData(); good[1] &= std::abs (p[0] - 200) < 8 && std::abs (p[1] - 40) < 8; }
                    else good[0] &= (uchar) f->plane[0][0] == 100 && (uchar) f->plane[0][1] == 101 && (uchar) f->plane[1][5] == 90 && (uchar) f->plane[2][5] == 200 && f->plane[1].size() == 32 * 24;
                }
                good[j] &= freed == 4 && ! on;
            }
            QString error;
            const bool none = sys.open ("usb-9", { 1280, 720 }, [] (const video::FramePtr&) {}, error) == nullptr && error.contains ("not connected");
            check (l.size() == 1 && l[0] == camera::Device { "usb-1.2", "Fake Cam" } && good[0] && good[1] && none, "Linux : trouvee, lue en YUYV et en JPEG, refermee proprement");
            check (camera::v4l::fromJpeg ((const uchar*) "abc", 3) == nullptr, "   une image abimee est ignoree");
            calls() = was;
        }
        until ([&] { return opened == 0; }, 4000);
        w.cameras.lookNow();
        camera::system() = real;
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies e. Ableton Link, et l'essai de 2 heures");
    {
        w.newProject();
        w.openFiles ({ clip ("ramp_h264.mp4"), clip ("corner.mp4"), tmp.path() + "/dark.png" });
        calm();
        w.tempo->setValue (90);
        QSettings().remove ("clock/source");
        w.setLive (true);
        w.setSource (Engine::Net);
        check (! w.isFollowing() && w.message->text().contains ("Leave Live"), "Link jamais choisi : bloque en mode Live (macOS peut poser une question)");
        w.setLive (false);
        w.setSource (Engine::Net);
        until ([&] { return w.clockButton->text() == "No Link"; }, 2000);
        check (w.isFollowing() && w.onLink() && w.clockButton->text() == "No Link" && w.tempo->value() == 90 && ! w.tempo->isReadOnly(), "Link choisi, personne d'autre : le tempo reste a lui");
        wait (1500);                                             // nous sommes la d'abord : le tempo des autres ne doit pas changer
        const auto set = [] (ableton::Link& l, double b) { auto s = l.captureAppSessionState(); s.setTempo (b, l.clock().micros()); l.commitAppSessionState (s); };
        const auto tempoOf = [] (ableton::Link& l) { return l.captureAppSessionState().tempo(); };
        auto live = std::make_unique<ableton::Link> (133);
        live->enable (true);
        until ([&] { return w.tempo->value() == 133; }, 8000);
        check (w.tempo->value() == 133 && std::abs (tempoOf (*live) - 133) < 0.01 && w.clockButton->text() == "Link" && w.tempo->isReadOnly(), QString ("une autre appli arrive apres nous : on prend son tempo, elle garde le sien (%1, %2)").arg (w.tempo->value()).arg (tempoOf (*live)));
        double far = 0;
        for (int i = 0; i < 20; ++i)
        {
            wait (60);
            const double d = w.engine.beats() - live->captureAppSessionState().beatAtTime (live->clock().micros(), 4);
            far = std::max (far, std::abs (d - std::round (d)));
        }
        check (far < 0.02, QString ("   les temps tombent ensemble (%1 temps d'ecart au plus)").arg (far, 0, 'f', 4));
        set (*live, 87.5);
        until ([&] { return w.tempo->value() == 87.5; }, 3000);
        w.tapTempo();
        w.tapTempo();
        w.tapTempo();
        w.tapTempo();
        wait (300);
        check (w.tempo->value() == 87.5 && std::abs (tempoOf (*live) - 87.5) < 0.01, "   il change : on suit ; Tap ne change rien, ni ici ni chez les autres");
        set (*live, 400);
        wait (1500);
        check (w.tempo->value() == 300, "   400 BPM : on s'arrete a 300");
        set (*live, 100);
        until ([&] { return w.tempo->value() == 100; }, 3000);
        const QJsonObject kept = w.state();
        check (kept["tempo"].toDouble() == 90, "   le tempo du projet n'est pas touche");
        live = nullptr;
        until ([&] { return w.clockButton->text() == "No Link"; }, 12000);
        check (w.tempo->value() == 100 && ! w.tempo->isReadOnly() && w.message->text().contains ("stays the same"), "elle s'en va : le tempo reste (" + w.message->text() + ")");
        wait (1500);
        live = std::make_unique<ableton::Link> (141);
        live->enable (true);
        until ([&] { return w.tempo->value() == 141; }, 8000);
        check (w.tempo->value() == 141 && std::abs (tempoOf (*live) - 141) < 0.01, "elle revient avec un autre tempo : c'est encore le sien qui compte");
        w.setSource (Engine::Midi);
        until ([&] { return w.clockButton->text() == "No clock"; }, 2000);
        until ([&] { return live->numPeers() == 0; }, 4000);
        check (w.clockButton->text() == "No clock" && ! w.onLink() && live->numPeers() == 0, "MIDI Clock choisi : Link est quitte");
        if (w.midiDialog) w.midiDialog->close();
        w.setSource (Engine::Net);
        until ([&] { return w.clockButton->text() == "Link"; }, 8000);
        w.setFollow (false);
        until ([&] { return live->numPeers() == 0; }, 4000);
        check (w.clockButton->text() == "Clock" || w.clockButton->text() == "Link", "   eteint : plus rien sur le reseau");
        check (live->numPeers() == 0 && w.tempo->value() == 141 && w.state()["tempo"].toDouble() == 141, "   et le tempo reste, celui du projet maintenant");
        live = nullptr;
        QSettings().remove ("clock/source");
        w.setFollow (false);

        // Le journal : 2 heures inventees
        const auto run = [&] (std::function<void (Endurance&, int)> each, int length = Endurance::kLength)
        {
            Endurance e;
            e.start ("conditions");
            for (int s = 0; s < length; ++s) each (e, s);
            const QString path = e.path, t = e.finish();
            wait (1100);                                         // un nom de fichier par seconde
            return std::pair { t, path };
        };
        const auto good = run ([] (Endurance& e, int s) { e.second (60, 60, 20, 420 + (s < 200 ? s / 10 : 20), 0, true, false); });
        QFile table (good.second);
        check (table.open (QIODevice::ReadOnly), "   le tableau se lit");
        const auto lines = table.readAll().trimmed().split ('\n');
        check (good.first.startsWith ("Result: OK") && lines.size() == 1 + Endurance::kLength / Endurance::kStep && lines.back().startsWith ("2:00:00,60.0,60.0,,20,440,0,on"), "2 heures parfaites : « OK », une ligne toutes les 10 secondes (" + QString::fromUtf8 (lines.back()) + ")");
        check (QFile::exists (good.second.chopped (4) + ".txt"), "   le resume est a cote");
        const auto leak = run ([] (Endurance& e, int s) { e.second (60, 60, 20, 420 + s * 0.05, 1, true, false); }).first;
        const auto slow = run ([] (Endurance& e, int s) { e.second (s % 20 == 7 ? 31 : 60, 60, 20, 420, 2, s > 3600, s == 9); if (s % 500 == 3) e.note ("A \"bad\" thing, twice"); }).first;
        const auto cut = run ([] (Endurance& e, int) { e.second (60, 60, 20, 420, -1, true, false); }, 60).first;
        const auto tiny = run ([] (Endurance& e, int) { e.second (60, 60, 20, 420, -1, true, false); }, 2).first;
        check (leak.contains ("memory keeps growing") && ! leak.contains ("slowed"), "   une fuite de memoire est vue");
        check (slow.contains ("slowed down") && slow.contains ("got hot") && slow.contains ("problems were reported") && slow.contains ("off for 1:00") && slow.contains ("31 in the slowest") && slow.contains ("94.9%") && slow.contains ("and 3 more"), "   images en retard, chaleur, problemes : tout est dit");
        check (cut.contains ("stopped before the end") && tiny.contains ("too short"), "   arrete avant la fin : c'est dit aussi");
        std::printf ("%s\n", qPrintable (slow));

        // Dans la fenetre
        w.newShape();
        w.press (0);
        QString question;
        int answerIs = 2;
        const auto choose = w.choose;
        w.choose = [&] (const QString& t, const QStringList&) { question = t; return answerIs; };
        w.testOrStop();
        check (! w.endurance.isRunning() && question.contains ("2 hours"), "Cancel : rien ne demarre");
        answerIs = 0;
        w.testOrStop();
        std::set<QString> seen;
        for (int i = 0; i < 14; ++i) { w.playAlone(); wait (250); seen.insert (w.nameA->text() + w.nameB->text()); }
        const bool never = ! w.strobe->isChecked();
        until ([&] { return w.fps->text().contains ("test 0:0"); }, 4000);
        check (w.endurance.isRunning() && seen.size() > 2 && never && w.fps->text().contains ("test 0:0"), QString ("Play by itself : les clips changent (%1 images differentes), sans strobe ; la duree se voit (%2)").arg (seen.size()).arg (w.fps->text().simplified()));
        w.grab().save (shots + "/vj5c.png");
        w.say ("Something bad", true);
        wait (6500);
        w.testOrStop();
        auto* box = w.findChild<QMessageBox*> ("testResult");
        check (! w.endurance.isRunning() && box && box->text().contains ("Something bad") && ! w.isOn ("A.vhs.on") && w.topSlot() == -1, "arrete a la main : le resume s'affiche, tout est remis en place");
        if (box) { box->show(); wait (100); box->grab().save (shots + "/vj5c_result.png"); box->close(); }
        wait (100);
        w.choose = choose;
        w.newProject();
        w.testOrStop();
        check (! w.endurance.isRunning() && w.message->text().contains ("Add clips"), "sans clip : c'est dit");
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies f. Le texte : vertical, tourne, sur A ou sur B");
    {
        w.newProject();
        w.resize (1280, 840);
        w.openFiles ({ tmp.path() + "/dark.png", tmp.path() + "/dark.png" });
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.setFade (0);
        for (int l = 0; l < 2; ++l) w.effectsOff (l);
        w.targets->button (VjWindow::ToB)->click();
        w.press (1);
        settle();
        const bool was = w.pads->playing[1] == 1;
        w.emptyLayer (1);
        settle();
        check (was && w.pads->playing[1] == -1 && ! w.engine.hasClip (1) && near (w.viewB->image.pixelColor (320, 180), 0, 0, 0) && w.nameB->text() != "corner", "enlever la video de B : couche vide, A joue toujours");
        w.emptyLayer (1);
        w.targets->button (VjWindow::ToA)->click();
        w.newTitle (4);
        w.titles->type();
        QTest::keyClicks (w.titles->line, "LIVE");
        QTest::keyClick (w.titles->line, Qt::Key_Return);
        const QString font = w.bank.at (4).title->font;
        const auto isLit = [] (const QColor& c) { return c.lightness() > 128; };
        const auto box = [&] (const QImage& i) { QRect r; for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) if (isLit (i.pixelColor (x, y))) r |= QRect (x, y, 1, 1); return r; };

        // La carte graphique contre Qt, et rien ne sort de l'ecran
        double worst = 1;
        QString which;
        int outside = 0, seen = 0;
        for (const bool stacked : { false, true })
            for (const int angle : { 0, 30, 90, -90, 180, -135 })
                for (const auto side : { Title::Left, Title::Right })
                {
                    Title t;
                    t.font = font;
                    t.text = QString::fromUtf8 ("Été à DJ");
                    t.size = 40;
                    t.stacked = stacked;
                    t.angle = angle;
                    t.side = side;
                    t.place = angle == 30 ? Title::Bottom : Title::Top;
                    w.engine.setTitle (t);
                    const QImage want = t.picture ({ 640, 360 });
                    const QRect r = box (want);
                    outside += r.left() < 15 || r.right() > 625 || r.top() < 15 || r.bottom() > 345 || (angle % 90 == 0 && (side == Title::Left ? r.left() > 60 : r.right() < 580));
                    double m = 0;
                    until ([&] { int good = 0, all = 0; const QImage got = w.viewOut->image; for (int y = 0; y < 360; y += 2) for (int x = 0; x < 640; x += 2) { const int a = want.pixelColor (x, y).lightness(), b = got.pixelColor (x, y).lightness(); if (a < 60 && b < 60) continue; ++all; good += std::abs (a - b) < 110; } m = all < 20 ? 0 : double (good) / all; return m > 0.9; }, 3000);
                    ++seen;
                    if (m <= worst) { worst = m; which = QString ("%1 %2 %3").arg (stacked).arg (angle).arg (int (side)); w.viewOut->image.save (shots + "/vj7a_worst.png"); want.save (shots + "/vj7a_want.png"); }
                }
        check (worst > 0.88, QString ("%1 textes tournes ou empiles, compares a leur vignette : %2 au pire (%3)").arg (seen).arg (worst, 0, 'f', 3).arg (which));
        check (outside == 0, "   chacun tient dans l'ecran, contre le bord demande");
        int tooBig = 0;
        for (const char* words : { "A", "FUZZY TURTLE", "Supercalifragilisticexpialidocious et encore plus long que ca", "un deux trois quatre cinq six sept huit neuf dix onze douze treize quatorze quinze seize dix-sept dix-huit" })
            for (int angle = -180; angle <= 180; angle += 15)
                for (const bool stacked : { false, true })
                {
                    Title t;
                    t.font = font;
                    t.text = words;
                    t.size = 100;
                    t.angle = angle;
                    t.stacked = stacked;
                    const auto d = t.draw (0.2);
                    tooBig += d.wide > 1600 || d.high > 900 || d.image.isNull();
                }
        check (tooBig == 0, "   200 autres, a la plus grande taille, sous tous les angles : aucun ne depasse");
        Title t;
        t.font = font;
        t.text = "FUZZY";
        t.stacked = true;
        t.size = 20;
        const auto one = t.draw (1);
        t.text = "FUZZY TURTLE LIVE TONIGHT";
        const auto many = t.draw (1);
        t.move = Title::Up;
        const auto scroll = t.draw (1);
        check (one.high > 3 * one.wide && many.wide > 1.5 * one.wide && many.high <= 900 && scroll.high > 1200 && scroll.wide < 1.6 * one.wide, QString ("vertical : une colonne ; trop long, plusieurs colonnes ; en defilant vers le haut, une seule (%1 x %2, %3 x %4, %5 x %6)").arg (one.wide, 0, 'f', 0).arg (one.high, 0, 'f', 0).arg (many.wide, 0, 'f', 0).arg (many.high, 0, 'f', 0).arg (scroll.wide, 0, 'f', 0).arg (scroll.high, 0, 'f', 0));
        w.engine.setTitle ({});

        // Sur une couche
        w.press (4);
        settle();
        const auto shownIn = [&] (Preview* v) { return box (v->image).isValid(); };
        check (shownIn (w.viewOut) && ! shownIn (w.viewA) && w.outInfo->text() == "Over the video: LIVE", "devant : sur la sortie, pas sur A");
        w.setOn ("A.negative.on", true);
        w.rows[1].amount->setValue (100);
        until ([&] { return w.viewOut->image.pixelColor (5, 5).lightness() > 240; }, 3000);
        const QPoint ink = [&] { Title p = *w.bank.at (4).title; const QImage i = p.picture ({ 640, 360 }); for (int y = 0; y < 360; ++y) for (int x = 2; x < 638; ++x) if (i.pixelColor (x - 2, y).lightness() > 250 && i.pixelColor (x + 2, y).lightness() > 250 && i.pixelColor (x, y).lightness() > 250) return QPoint (x, y); return QPoint(); }();
        const auto at = [&] { return w.viewOut->image.pixelColor (ink).lightness(); };
        check (at() > 240, "   les effets de A n'y touchent pas");
        w.titles->over->on[1]->click();
        until ([&] { return at() < 15; }, 3000);
        check (at() < 15 && w.viewA->image.pixelColor (5, 5).lightness() > 240 && w.outInfo->text() == "On A: LIVE" && w.titles->info->text().contains ("video of A") && QByteArray (w.bank.at (4).overMark()) == "ON A", "On A : il prend l'effet de A (" + w.outInfo->text() + ")");
        w.grab().save (shots + "/vj7a.png");
        w.setFade (100);
        until ([&] { return w.viewOut->image.pixelColor (ink).lightness() < 15 && w.viewOut->image.pixelColor (5, 5).lightness() < 15; }, 3000);
        check (w.viewOut->image.pixelColor (5, 5).lightness() < 15 && ! shownIn (w.viewOut), "   crossfader sur B : il part avec A");
        w.titles->over->on[2]->click();
        until ([&] { return at() > 240; }, 3000);
        check (at() > 240 && shownIn (w.viewB) && ! box (w.viewB->image).isNull(), "On B, une couche sans video : le texte seul");
        check (w.pads->playing[0] == 0 && w.pads->playing[1] == -1, "   rien d'autre n'a bouge");
        w.setOn ("B.mirror.on", true);
        w.titles->sides[Title::Left]->click();
        w.titles->angle->setValue (88);
        settle();
        settle();
        const QRect folded = box (w.viewOut->image);
        check (w.bank.at (4).title->angle == 90 && folded.left() < 60 && folded.right() > 580, QString ("   les effets de B marchent aussi sans video : Mirror le montre des deux cotes (%1 a %2)").arg (folded.left()).arg (folded.right()));
        w.setOn ("B.echo.on", true);
        settle();
        w.setOn ("B.echo.on", false);
        w.setOn ("B.mirror.on", false);
        w.setPanic (true);
        until ([&] { return ! shownIn (w.viewOut); }, 3000);
        check (! shownIn (w.viewOut), "   Panic le cache aussi");
        w.setPanic (false);

        // La forme, sur l'autre couche
        w.newShape (5);
        Shape disc;
        disc.color = QColor (255, 255, 255);
        w.changeShape (disc);
        w.shapes->over->on[1]->click();
        w.press (5);
        w.setOn ("A.negative.on", false);
        w.setFade (50);
        settle();
        settle();
        check (w.topSlot() == 5 && w.topSlot (1) == 4 && w.outInfo->text() == "On A: Circle, On B: LIVE" && near (w.viewA->image.pixelColor (320, 180), 255, 255, 255) && near (w.viewOut->image.pixelColor (320, 180), 128, 128, 128, 30), "une forme sur A, le texte sur B : le crossfader les melange (" + w.outInfo->text() + ")");
        w.topOff();
        settle();
        check (! shownIn (w.viewOut) && ! shownIn (w.viewA) && ! shownIn (w.viewB), "Retour arriere : plus rien, sur aucune couche");

        // Le panneau
        w.select (4);
        check (w.tabLook->isVisible() && w.titles->angle->isVisible() && ! w.titles->font->isVisible(), "trois onglets : Text d'abord");
        w.titles->type();
        w.tabLook->click();
        check (w.titles->font->isVisible() && w.titles->font->currentText() == font && w.titles->size->isVisible() && ! w.titles->line->isVisible() && ! w.titles->isTyping() && ! w.rows[0].on->isVisible(), "   Look : police, couleur, taille ; le clavier revient aux clips");
        w.grab().save (shots + "/vj7a_look.png");
        w.tabEffects->click();
        const bool effectsSeen = w.rows[0].on->isVisible() && ! w.titles->isVisible();
        w.select (5);
        w.tabOwn->click();
        check (effectsSeen && ! w.tabLook->isVisible() && w.shapes->over->isVisible(), "   Effects ; une forme n'a pas de Look");
        w.select (4);
        w.tabOwn->click();
        w.titles->moves[Title::Sideways]->click();
        const bool sides = ! w.titles->sides[0]->isEnabled() && w.titles->places[0]->isEnabled();
        w.titles->moves[Title::Up]->click();
        check (sides && w.titles->sides[0]->isEnabled() && ! w.titles->places[0]->isEnabled(), "   une place qui ne sert pas est grisee");
        w.titles->writings[1]->click();
        w.titles->moves[Title::Still]->click();
        w.setLive (true);
        w.resize (1080, 720);
        w.select (5);
        w.tabOwn->click();
        wait (200);
        const auto fits = [&] { bool ok = true; for (const QWidget* b : w.centralWidget()->findChildren<QWidget*>()) if (b->isVisible() && (qobject_cast<const QAbstractButton*> (b) || qobject_cast<const QSlider*> (b))) ok &= w.rect().contains (QRect (b->mapTo (&w, QPoint()), b->size())); return ok && w.height() <= 720; };
        const bool shapeFits = fits() && w.shapes->outline->width() > w.shapes->outline->fontMetrics().horizontalAdvance ("Outline") + 10;
        w.grab().save (shots + "/vj7a_live_shape.png");
        w.select (4);
        w.titles->moves[Title::Up]->click();
        wait (100);
        w.grab().save (shots + "/vj7a_live.png");
        check (shapeFits && fits(), QString ("   en mode Live, 1080 x 720 : tout tient (hauteur %1)").arg (w.height()));
        w.setLive (false);
        w.resize (1280, 840);

        // Les projets
        const Title kept = *w.bank.at (4).title;
        const QString turned = shows + "/Turned.fuzzy";
        w.askSave = [&] (const QString&) { return turned; };
        check (w.saveProjectAs(), "Save");
        w.newProject();
        w.openProject (turned);
        calm();
        check (w.bank.at (4).title && *w.bank.at (4).title == kept && kept.stacked && kept.on == Over::B && kept.side == Title::Left && w.bank.at (5).shape->on == Over::A, "Open : vertical, angle, place et couche reviennent");
        const Title old = Title::fromJson ({ { "text", "OLD" }, { "place", "top" } });
        const Title odd = Title::fromJson ({ { "text", "X" }, { "angle", 9999 }, { "on", "z" }, { "side", 3 }, { "writing", "?" } });
        check (old.on == Over::Front && old.angle == 0 && ! old.stacked && old.side == Title::Center && Shape::fromJson ({}).on == Over::Front, "un projet de la 0.13 : devant, droit, au centre, comme avant");
        check (odd.angle == 180 && odd.on == Over::Front && odd.side == Title::Center && ! odd.stacked, "   reglages abimes : valeurs possibles");
        w.askSave = [] (const QString&) { return QString(); };
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 quinquies g. Les effets du texte");
    {
        w.newProject();
        w.resize (1280, 840);
        for (int l = 0; l < 2; ++l) { w.emptyLayer (l); w.effectsOff (l); }
        w.setFade (0);
        w.tempo->setValue (120);
        calm();
        w.newTitle (4);
        w.titles->type();
        QTest::keyClicks (w.titles->line, "FUZZY");
        QTest::keyClick (w.titles->line, Qt::Key_Return);
        w.press (4);
        w.tabLook->click();
        settle();
        check (w.titles->styles[0]->isChecked() && ! w.titles->amount->isVisible(), "au depart : aucun effet, pas de force a regler");
        const auto light = [&] (const QImage& i) { double n = 0; for (int y = 0; y < 360; y += 2) for (int x = 0; x < 640; x += 2) n += i.pixelColor (x, y).lightness(); return n; };
        const auto count = [&] (const QImage& i, auto f) { int n = 0; for (int y = 0; y < 360; ++y) for (int x = 0; x < 640; ++x) n += f (i.pixelColor (x, y)); return n; };
        const auto pick = [&] (Title::Style e, int amount) { w.titles->styles[e]->click(); w.titles->amount->setValue (amount); settle(); settle(); return w.viewOut->image; };
        w.titles->row->colors[6]->click();                       // rose
        w.titles->size->setValue (90);
        const QImage plain = pick (Title::Plain, 50);
        const auto pink = [] (const QColor& c) { return near (c, 255, 61, 154, 40); };
        const int full = count (plain, pink);
        QImage sheet (640 * 3, 360 * 3, QImage::Format_RGB32);
        sheet.fill (Qt::black);
        const auto keep = [&] (int at, const QImage& i) { QPainter p (&sheet); p.drawImage ((at % 3) * 640, (at / 3) * 360, i); };
        keep (0, plain);

        const QImage thin = pick (Title::Outline, 10), thick = pick (Title::Outline, 100);
        keep (1, thick);
        check (w.titles->amount->accessibleName() == "Width" && count (thin, pink) < full / 2 && count (thin, pink) > 100 && count (thick, pink) > 2 * count (thin, pink), QString ("Outline : le bord seulement, plus ou moins large (%1, %2 ; plein %3)").arg (count (thin, pink)).arg (count (thick, pink)).arg (full));
        const QImage neon = pick (Title::Neon, 80);
        keep (2, neon);
        const auto glow = [] (const QColor& c) { return c.red() > 30 && c.red() < 240 && c.red() > c.green() + 15; };
        const QImage faint = pick (Title::Neon, 0);
        check (count (neon, [] (const QColor& c) { return c.lightness() > 215; }) > full / 3 && count (neon, glow) > full && count (neon, glow) > 1.5 * count (faint, glow), QString ("Neon : le tube presque blanc, un halo de sa couleur (%1 ; au plus faible %2)").arg (count (neon, glow)).arg (count (faint, glow)));
        // Une ombre se voit sur du clair
        w.openFiles ({ clip ("square.mp4") });
        w.titles->over->on[0]->click();
        calm();
        Title shade = *w.bank.at (4).title;
        shade.style = Title::Shadow;
        shade.amount = 80;
        const auto drawn = shade.draw (1);
        int dark = 0;
        for (int y = 0; y < drawn.image.height(); y += 2) for (int x = 0; x < drawn.image.width(); x += 2) { const QColor c = drawn.image.pixelColor (x, y); dark += c.alpha() > 150 && c.lightness() < 20; }
        Title none = shade;
        none.style = Title::Plain;
        check (dark > 500 && std::abs (shade.draw (1).wide - none.draw (1).wide) < 1, QString ("Shadow : une ombre (%1 points), sans deplacer ni rapetisser le texte").arg (dark));
        pick (Title::Shadow, 80);
        w.setOn ("B.negative.on", false);
        keep (3, w.viewOut->image);

        // Ceux qui bougent
        const auto difference = [] (const QImage& a, const QImage& b) { double n = 0; for (int y = 0; y < 360; y += 3) for (int x = 0; x < 640; x += 3) n += std::abs (a.pixelColor (x, y).lightness() - b.pixelColor (x, y).lightness()); return n / (120 * 213); };
        const auto moves = [&] (int ms) { double most = 0; const QImage first = w.viewOut->image; QElapsedTimer t; t.start(); while (t.elapsed() < ms) { wait (60); most = std::max (most, difference (first, w.viewOut->image)); } return most; };
        pick (Title::Plain, 50);
        const double rest = moves (600);
        pick (Title::Wave, 0);
        const double calmWave = moves (600);
        pick (Title::Wave, 100);
        keep (4, w.viewOut->image);
        const double wave = moves (1200);
        check (rest < 0.3 && calmWave < 0.3 && wave > 1, QString ("Wave : les lettres ondulent ; a zero, elles ne bougent pas (%1, %2, %3)").arg (rest).arg (calmWave).arg (wave));
        QRect wide;
        for (int i = 0; i < 25; ++i) { wait (50); const QImage im = w.viewOut->image; for (int y = 0; y < 360; ++y) for (int x = 0; x < 640; ++x) if (im.pixelColor (x, y).lightness() > 60) wide |= QRect (x, y, 1, 1); }
        check (wide.top() > 0 && wide.bottom() < 359, QString ("   sans etre coupee en haut ni en bas (%1 a %2)").arg (wide.top()).arg (wide.bottom()));

        pick (Title::Glitch, 100);
        // Jamais un eclair : la lumiere de toute l'image ne saute pas
        double least = 1e12, most = 0;
        for (int i = 0; i < 50; ++i) { wait (40); if (i == 20) keep (5, w.viewOut->image); const double l = light (w.viewOut->image); least = std::min (least, l); most = std::max (most, l); }
        const QImage shifted = w.viewOut->image;
        check (count (shifted, [] (const QColor& c) { return c.green() > 120 && c.blue() > 150 && c.red() < 100; }) > 50 && moves (1500) > 1, "Glitch : les couleurs se decalent, et il saute");
        check (most < 1.25 * least, QString ("   la lumiere ne saute jamais : pas d'eclair (%1 a %2)").arg (least, 0, 'f', 0).arg (most, 0, 'f', 0));

        // La machine a ecrire : lettre par lettre, de gauche a droite, ligne par ligne
        Title typed = none;
        typed.text = "AB CD";
        typed.style = Title::Typewriter;
        typed.amount = 0;                                        // 3 lettres par seconde
        typed.size = 20;
        const auto page = typed.draw (1);
        QStringList ends;
        bool grows = page.letters.size() == 4 && typed.written (page, 0).end < 0;
        float last = -1;
        for (int n = 1; n < 4; ++n) { const auto c = typed.written (page, n / 3.0 + 0.05); grows &= c.end > last; last = c.end; }
        grows &= typed.written (page, 4 / 3.0 + 0.05).from > 1 && typed.written (page, 4 / 3.0 + 5.8).from > 1 && typed.written (page, 4 / 3.0 + 6.1).from < 0;
        typed.stacked = true;
        const auto tower = typed.draw (1);
        grows &= tower.letters.size() == 4 && tower.letters[1].end > tower.letters[0].end;
        check (grows, "Typewriter : une lettre de plus a chaque fois ; finie, elle reste 6 secondes, puis recommence");
        pick (Title::Plain, 50);
        w.titles->styles[Title::Typewriter]->click();
        w.titles->amount->setValue (0);
        std::vector<int> widths;
        for (int i = 0; i < 40; ++i)
        {
            wait (60);
            const QImage im = w.viewOut->image;
            QRect r;
            for (int y = 0; y < 360; y += 2) for (int x = 0; x < 640; ++x) if (im.pixelColor (x, y).lightness() > 100) r |= QRect (x, y, 1, 1);
            if (i == 14) keep (6, im);
            if (widths.empty() || r.width() != widths.back()) widths.push_back (r.width());
        }
        widths.erase (widths.begin(), std::min_element (widths.begin(), widths.end()));          // l'ancienne image, encore la un instant
        check (widths.size() >= 4 && std::is_sorted (widths.begin(), widths.end()), QString ("   a l'ecran aussi : %1 etapes, toujours plus large").arg (widths.size()));
        w.titles->writings[1]->click();
        w.titles->size->setValue (30);
        w.titles->angle->setValue (20);
        pick (Title::Neon, 60);
        keep (7, w.viewOut->image);
        pick (Title::Wave, 60);
        keep (8, w.viewOut->image);
        sheet.save (shots + "/vj7b_all.png");
        w.grab().save (shots + "/vj7b.png");

        // Rien ne depasse, rien ne traine
        int bad = 0;
        double slowest = 0, perStyle[Title::kStyles] {};
        QString slowOne;
        for (int e = 0; e < Title::kStyles; ++e)
            for (const char* words : { "A", "", "Supercalifragilisticexpialidocious", "un deux trois quatre cinq six sept huit neuf dix onze douze treize quatorze quinze seize dix-sept dix-huit dix-neuf vingt vingt et un" })
                for (const bool up : { false, true })
                    for (const auto move : { Title::Still, Title::Sideways, Title::Up })
                    {
                        Title t = none;
                        t.text = words;
                        t.style = (Title::Style) e;
                        t.amount = 100;
                        t.size = 100;
                        t.stacked = up;
                        t.move = move;
                        QElapsedTimer clock;
                        clock.start();
                        const auto d = t.draw (1.2);
                        const double ms = clock.nsecsElapsed() / 1e6;
                        if (ms > slowest) { slowest = ms; slowOne = QString ("%1 %2 %3 %4, %5 x %6").arg (e).arg (QString (words).size()).arg (up).arg (int (move)).arg (d.image.width()).arg (d.image.height()); }
                        perStyle[e] = std::max (perStyle[e], ms);
                        bad += t.text.isEmpty() ? ! d.image.isNull() : d.image.isNull() || d.image.width() > 4096 || d.image.height() > 4096 || (move == Title::Still && (d.wide > 1600 || d.high > 900));
                    }
        check (bad == 0 && slowest < 400, QString ("168 textes, a la plus grande force : aucun trop grand ; le plus lent a dessiner : %1 ms (%2)").arg (slowest, 0, 'f', 0).arg (slowOne));
        for (double ms : perStyle) std::printf ("%.0f ms  ", ms);
        std::printf ("\n");

        // Le mode Live, le projet
        w.setLive (true);
        w.resize (1080, 720);
        w.select (4);
        w.tabLook->click();
        wait (200);
        QString cut;
        for (const QPushButton* b : w.titles->styles) if (b->fontMetrics().horizontalAdvance (b->text()) > b->width() - 2 || ! w.rect().contains (QRect (b->mapTo (&w, QPoint()), b->size()))) cut += b->text() + " ";
        const bool low = w.titles->size->mapTo (&w, QPoint (0, w.titles->size->height())).y() < 700;
        w.grab().save (shots + "/vj7b_live.png");
        check (cut.isEmpty() && low && w.height() <= 720, "mode Live, 1080 x 720 : tout tient, aucun mot coupe " + cut);
        w.setLive (false);
        w.resize (1280, 840);
        const Title kept = *w.bank.at (4).title;
        const Title again = Title::fromJson (kept.toJson());
        const Title old = Title::fromJson ({ { "text", "OLD" } }), odd = Title::fromJson ({ { "text", "X" }, { "style", "boom" }, { "amount", 700 } });
        check (again == kept && kept.style == Title::Wave && old.style == Title::Plain && odd.style == Title::Plain && odd.amount == 100, "dans le projet : l'effet et sa force reviennent ; un projet d'avant n'en a pas");
        w.topOff();
        w.tabOwn->click();
        w.askSave = [] (const QString&) { return QString(); };
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("10 sexies. Les themes");
    {
        namespace T = fuzzy::theme;
        const auto light = [] (const QColor& c) { const auto k = [] (double v) { return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); }; return 0.2126 * k (c.redF()) + 0.7152 * k (c.greenF()) + 0.0722 * k (c.blueF()); };
        const auto apart = [&] (const QColor& a, const QColor& b) { const double x = light (a), y = light (b); return (std::max (x, y) + 0.05) / (std::min (x, y) + 0.05); };       // 4,5 : un texte se lit bien ; 3 : un contour se voit
        for (const T::Look l : { T::Look::light, T::Look::contrast, T::Look::dark })
        {
            T::apply (l);
            const double lines = std::min (apart (vj::lineA(), T::back), apart (vj::lineB(), T::back)), ink = std::min ({ apart (T::onOrange, vj::colorA), apart (T::onOrange, vj::colorB), apart (T::onOrange, T::orange), apart (Qt::white, vj::panicOn), apart (Qt::white, vj::panicOff) });
            const double words = std::min ({ apart (T::text, T::bar), apart (T::dim, vj::emptyPlace()), apart (T::alert, T::back) });
            check (lines >= 3 && ink >= 4.5 && words >= 4.2, QString (l == T::Look::dark ? "sombre" : l == T::Look::light ? "clair" : "tres contraste") + QString (" : contours A et B %1, textes sur couleur %2, autres textes %3").arg (lines, 0, 'f', 1).arg (ink, 0, 'f', 1).arg (words, 0, 'f', 1));
        }
        const auto entry = [&] (const char* n) { QAction* f = nullptr; for (auto* a : w.themeActions->actions()) if (a->text() == n) f = a; return f; };
        const auto only = [&] (const char* n) { int k = 0; for (auto* a : w.themeActions->actions()) k += a->isChecked(); return k == 1 && entry (n)->isChecked(); };
        check (only ("Dark") && T::look == T::Look::dark, "rien de choisi : Dark, comme avant");
        w.newProject();
        w.openFiles ({ clip ("still.png"), clip ("corner.mp4") });
        w.bank.addBank();
        calm();
        w.targets->button (VjWindow::ToA)->click();
        w.press (0);
        w.targets->button (VjWindow::ToB)->click();
        w.press (1);
        w.setFade (0);
        w.rows[Engine::Mono].beat->setChecked (true);
        w.resize (1280, 840);
        w.outputSettings();
        w.midiSettings();
        w.midiMap.learn (msg (0xB0, 1, 1), "fader");
        w.midiDialog->listLearned();
        w.output.choose (Output::kWindow);
        const auto still = [&]                                   // sans ce qui bouge tout seul
        {
            wait (60);
            for (QLabel* l : { w.fps, w.cpu, w.ram, w.message }) l->clear();
            for (Preview* p : { w.viewA, w.viewB, w.viewOut }) p->show (QImage());
            w.beatLight->hide();
            const QImage i = w.grab().toImage();
            w.beatLight->show();
            return i;
        };
        const QImage dark = still();
        w.toggleOutput();
        settle();
        const auto left = [&] (const QStringList& old)           // aucune couleur du theme quitte ne reste dans un style
        {
            int bad = 0;
            for (const QWidget* x : QApplication::allWidgets()) for (const QString& c : old) if (x->styleSheet().contains (c)) { ++bad; std::printf ("  reste : %s %s\n", qPrintable (c), qPrintable (x->styleSheet())); }
            return bad == 0;
        };
        const auto mine = [] { return QStringList { T::css (T::soft), T::css (T::text), T::css (T::orangeText), T::css (T::back), T::css (T::panel), T::css (T::edge) }; };
        const QJsonObject was = w.state();
        const QColor shown = out (0.5, 0.5);
        const int before = w.engine.shown();
        QElapsedTimer t2;
        for (const char* n : { "Light", "High Contrast", "Dark", "Light" })
        {
            const QStringList old = mine();
            t2.restart();
            entry (n)->trigger();
            const int ms = (int) t2.elapsed();
            wait (150);
            check (only (n) && left (old), QString (n) + QString (" : tout suit, aucune couleur de l'ancien theme (%1 ms)").arg (ms));
        }
        settle();
        const QColor now = out (0.5, 0.5);
        check (w.output.isOpen() && w.engine.shown() > before && near (now, shown.red(), shown.green(), shown.blue(), 2) && w.state() == was, "la sortie continue, avec la meme image ; le projet n'est pas modifie");
        w.toggleOutput();
        const auto photo = [&] (const char* n)
        {
            wait (100);
            w.grab().save (shots + QString ("/vjth_%1.png").arg (n));
            w.dialog->grab().save (shots + QString ("/vjth_%1_output.png").arg (n));
            w.midiDialog->grab().save (shots + QString ("/vjth_%1_midi.png").arg (n));
            w.setLearning (true);
            wait (50);
            w.grab().save (shots + QString ("/vjth_%1_learn.png").arg (n));
            w.setLearning (false);
            w.setLive (true);
            w.setPanic (true);
            wait (50);
            w.grab().save (shots + QString ("/vjth_%1_live.png").arg (n));
            w.setPanic (false);
            w.setLive (false);
            w.outputSettings();
            w.midiSettings();
            wait (50);
        };
        w.rows[Engine::Vhs].on->click();
        photo ("light");
        entry ("High Contrast")->trigger();
        photo ("contrast");
        w.setLive (true);
        entry ("Light")->trigger();
        const int high = w.panic->height();
        entry ("High Contrast")->trigger();
        check (w.isLive() && w.panic->height() == high && high >= 48, "en mode Live aussi, sans changer les tailles");
        w.setLive (false);
        w.outputSettings();
        w.midiSettings();
        w.rows[Engine::Vhs].on->click();
        entry ("Dark")->trigger();
        const QImage again = still();
        int other = 0;
        for (int y = 0; y < dark.height() && dark.size() == again.size(); ++y) for (int x = 0; x < dark.width(); ++x) other += dark.pixel (x, y) != again.pixel (x, y);
        dark.save (shots + "/vjth_D0.png");
        again.save (shots + "/vjth_D.png");
        check (dark.size() == again.size() && other == 0, QString ("retour a Dark : la meme image qu'au depart (%1 points)").arg (other));
        entry ("System")->trigger();
        check (only ("System") && T::look != T::Look::contrast && QSettings().value ("theme").toString() == "system", "System : clair ou sombre, selon l'ordinateur");
        entry ("Same as Fuzzy Hub")->trigger();
        check (only ("Same as Fuzzy Hub") && T::look == T::Look::dark && QSettings().value ("theme").toString() == "hub", "Same as Fuzzy Hub, le Hub n'a encore rien dit : sombre");
        for (const auto& [c, l, n] : { std::tuple { T::Choice::light, T::Look::light, "Light" }, { T::Choice::contrast, T::Look::contrast, "High Contrast" }, { T::Choice::light, T::Look::light, "encore Light" } })
        {
            T::shareChoice (c);
            check (until ([l = l] { return T::look == l; }), QString ("le Hub choisit %1 : l'appli suit toute seule").arg (n));
        }
        {
            VjWindow v;
            check (v.themeActions->actions().last()->isChecked() && T::look == T::Look::light, "le choix est retenu a l'ouverture suivante");
        }
        entry ("Dark")->trigger();
        T::shareChoice (T::Choice::contrast);
        wait (300);
        check (T::look == T::Look::dark, "un theme choisi ici : le Hub ne le change plus");
        w.dialog->close();
        w.midiDialog->close();
        w.midiMap.clear();
        w.midiMap.save();
        w.newProject();
        w.openProject (shows + "/Moved.fuzzy");
        calm();
    }

    section ("11. Quitter, planter, revenir");
    w.bank.rename (0, "Not saved");
    check (until ([&] { QJsonObject s; QString f; bool u = false; return project::readSession (s, f, u) && u && s["banks"][0]["name"] == "Not saved" && f == shows + "/Moved.fuzzy"; }, 3000), "chaque geste est garde en une seconde, meme si l'appli plante juste apres");
    w.openProject (one);                                        // et on revient sur le premier, abandonne la modification
    w.showBank (0);
    calm();
    w.targets->button (VjWindow::ToA)->click();
    w.bank.rename (0, "Tonight");
    answer = true;
    w.rows[0].on->click();
    w.setStrobe (true);
    const double lastTempo = w.tempo->value();
    w.close();
    t.restart();
    window.reset();
    check (t.elapsed() < 2000, QString ("quitter : %1 ms").arg (t.elapsed()));
    {
        VjWindow again;
        check (again.bank.at (10).name == "ramp_h264" && again.bank.at (10).speed == 150 && ! again.bank.at (10).loop && again.bank.at (6).name == "where", "relancee : les 16 places sont retrouvees, meme le fichier absent");
        bool quiet = ! again.strobe->isChecked() && again.blend->currentIndex() == 2;
        for (const auto& e : again.rows) quiet = quiet && ! e.on->isChecked();
        check (quiet && again.tempo->value() == lastTempo, "   effets et strobe eteints, tempo garde");
        check (again.projectFolder() == one && again.isUnsaved() && again.bank.nameOf (0) == "Tonight" && json (read (one), "apps/vjing/banks/0/name") == "Intro", "   le projet se rouvre, avec ce qui n'etait pas enregistre ; le fichier n'a pas bouge");
        wait (30);                                              // fermee pendant le chargement
    }
    std::printf ("\n%s (%d controles)\n", failures ? QString ("%1 ECHEC(S)").arg (failures).toUtf8().constData() : "Tous les tests OK", checks);
    return failures ? 1 : 0;
}
