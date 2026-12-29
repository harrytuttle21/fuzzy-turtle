// Fuzzy Hub — voir apps.h. Licence : GPLv3.
#include "apps.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <algorithm>

#if defined(__APPLE__)
  #include <libproc.h>
  #include <sys/sysctl.h>
#else
  #include <QFile>
  #include <unistd.h>
#endif

namespace hub
{
const std::vector<App>& apps()
{
    static const std::vector<App> list {
        { "daw", "DAW Pulses", "Make music with patterns and pads", { "Fuzzy DAW Pulses" } },
        { "converter", "Audio Converter", "Convert audio files to 22 formats", { "Fuzzy Audio Converter", "fuzzy-audio-converter" } },
        { "commander", "Commander", "Your files, in two panels", { "Fuzzy Commander", "FuzzyCommander", "fuzzycommander" } },
        { "deck", "Deck Connect", "SSH, SFTP and remote screens", { "Fuzzy Deck Connect" } } };
    return list;
}
const QStringList& comingApps()
{
    static const QStringList list { "Quick Audio Editor", "VJing Player", "Quick Video Editor" };
    return list;
}

// ------------------------------------------------------------------------------------------------ ou elles sont
QStringList folders()
{
    if (qEnvironmentVariableIsSet ("FUZZY_HUB_APPS")) return qEnvironmentVariable ("FUZZY_HUB_APPS").split (':');   // tests
#if defined(__APPLE__)
    return { "/Applications", QDir::homePath() + "/Applications" };
#else
    return { QDir::homePath() + "/Applications", "/usr/local/bin", "/usr/bin" };
#endif
}
static QString key (const App& a) { return QString ("apps/%1").arg (a.id); }
QString chosenPlace (const App& a) { return QSettings().value (key (a)).toString(); }
void setPlace (const App& a, const QString& path)
{
    if (path.isEmpty()) QSettings().remove (key (a));
    else QSettings().setValue (key (a), path);
}
QString locate (const App& a)
{
    if (const QString own = chosenPlace (a); ! own.isEmpty() && QFileInfo::exists (own)) return own;
    for (const QString& folder : folders())
        for (const QString& name : a.files)
        {
            if (const QFileInfo f (folder + "/" + name + ".app"); f.isDir()) return f.absoluteFilePath();
#if ! defined(__APPLE__)
            if (const QFileInfo f (folder + "/" + name); f.isFile() && f.isExecutable()) return f.absoluteFilePath();
#endif
        }
    return {};
}

// ------------------------------------------------------------------------------------------------ ouvertes ?
QStringList runningPrograms()
{
    QStringList list;
#if defined(__APPLE__)
    std::vector<pid_t> pids ((size_t) std::max (0, proc_listallpids (nullptr, 0)) + 64);
    const int count = proc_listallpids (pids.data(), (int) (pids.size() * sizeof (pid_t)));
    char path[PROC_PIDPATHINFO_MAXSIZE];
    for (int i = 0; i < count && i < (int) pids.size(); ++i)
        if (const int n = proc_pidpath (pids[(size_t) i], path, sizeof (path)); n > 0)
            list << QString::fromUtf8 (path, n);
#else
    for (const QString& pid : QDir ("/proc").entryList (QDir::Dirs | QDir::NoDotAndDotDot))
        if (pid[0].isDigit())
            if (const QString exe = QFile::symLinkTarget ("/proc/" + pid + "/exe"); ! exe.isEmpty())
                list << exe;
#endif
    return list;
}
// Dans une appli du Mac, seul le programme principal compte : le moteur de DAW Pulses (Contents/Helpers) peut finir un peu apres elle
bool isRunning (const QString& place, const QStringList& programs)
{
    if (place.isEmpty()) return false;
    const QString real = QFileInfo (place).canonicalFilePath(), inside = real + "/Contents/MacOS/";
    return std::any_of (programs.begin(), programs.end(), [&] (const QString& p) { return p == real || p.startsWith (inside); });
}

// ------------------------------------------------------------------------------------------------ ouvrir
void open (const QString& place, std::function<void (const QString&)> done)
{
#if defined(__APPLE__)
    const QString program = "/usr/bin/open";
    const QStringList arguments { place };
#else
    const QFileInfo f (place);
    if (! f.isDir())
    {
        done (QProcess::startDetached (place, {}, f.absolutePath()) ? QString() : QCoreApplication::translate ("hub", "the file cannot be started"));
        return;
    }
    const QString program = "xdg-open";
    const QStringList arguments { place };
#endif
    auto* p = new QProcess (qApp);
    auto finish = [p, done] (const QString& error) { p->disconnect(); p->deleteLater(); done (error); };
    QObject::connect (p, &QProcess::finished, p, [p, finish] (int code, QProcess::ExitStatus)
    {
        const QString said = QString::fromUtf8 (p->readAllStandardError()).simplified();
        finish (code == 0 ? QString() : said.isEmpty() ? QString ("error %1").arg (code) : said);
    });
    QObject::connect (p, &QProcess::errorOccurred, p, [p, finish] (QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish (p->errorString()); });
    p->start (program, arguments);
}

// ------------------------------------------------------------------------------------------------ les projets
std::vector<Project> recentProjects()
{
    std::vector<Project> list;
    const QString test = qEnvironmentVariable ("FUZZY_HUB_DAW");     // tests : un fichier a part, jamais ses vrais reglages
    QSettings daw (test.isEmpty() ? QSettings::NativeFormat : QSettings::IniFormat, QSettings::UserScope, test.isEmpty() ? "Fuzzy Turtle Software" : test, "DAW Pulses");
    daw.setFallbacksEnabled (false);
    QStringList files = daw.value ("recentProjects").toStringList();
    if (files.isEmpty()) files << daw.value ("lastProject").toString();
    for (const QString& file : files)
    {
        const QFileInfo f (file);
        if (file.isEmpty() || ! f.isFile()) continue;                // deplace, efface, ou disque absent
        list.push_back ({ QFileInfo (f.absolutePath()).completeBaseName(), f.absoluteFilePath(), f.lastModified() });
    }
    return list;
}
QString whenText (const QDateTime& t, const QDateTime& now)
{
    const QLocale en (QLocale::English);
    const auto days = t.date().daysTo (now.date());
    if (days == 0) return QString ("Today, %1").arg (t.toString ("HH:mm"));
    if (days == 1) return QString ("Yesterday, %1").arg (t.toString ("HH:mm"));
    return en.toString (t.date(), t.date().year() == now.date().year() ? "d MMMM" : "d MMMM yyyy");
}
void showInFolder (const QString& file)
{
    const QString folder = QFileInfo (file).absolutePath();
#if defined(__APPLE__)
    QProcess::startDetached ("/usr/bin/open", { "-R", folder });
#else
    QDesktopServices::openUrl (QUrl::fromLocalFile (QFileInfo (folder).absolutePath()));
#endif
}

// ------------------------------------------------------------------------------------------------ la machine
Machine machine()
{
    Machine m;
    m.cores = QThread::idealThreadCount();
#if defined(__APPLE__)
    m.mac = true;
    char chip[256] = {};
    size_t n = sizeof (chip) - 1;
    if (sysctlbyname ("machdep.cpu.brand_string", chip, &n, nullptr, 0) == 0) m.chip = QString::fromUtf8 (chip).simplified();
    int arm = 0;                                     // vrai aussi si l'appli Intel tourne par Rosetta
    n = sizeof (arm);
    m.arm = sysctlbyname ("hw.optional.arm64", &arm, &n, nullptr, 0) == 0 && arm != 0;
    int64_t bytes = 0;
    n = sizeof (bytes);
    if (sysctlbyname ("hw.memsize", &bytes, &n, nullptr, 0) == 0) m.memoryGB = double (bytes) / (1 << 30);
#else
    m.arm = QSysInfo::currentCpuArchitecture().startsWith ("arm");
    QFile pi ("/proc/device-tree/model"), info ("/proc/cpuinfo");
    if (pi.open (QIODevice::ReadOnly)) m.chip = QString::fromUtf8 (pi.readAll()).remove (QChar (0)).simplified();
    if (m.chip.isEmpty() && info.open (QIODevice::ReadOnly))
        for (const QByteArray& l : info.readAll().split ('\n'))
            if (l.startsWith ("model name")) { m.chip = QString::fromUtf8 (l.mid (l.indexOf (':') + 1)).simplified(); break; }
    m.memoryGB = double (sysconf (_SC_PHYS_PAGES)) * double (sysconf (_SC_PAGESIZE)) / (1 << 30);
#endif
    m.chip.remove (QRegularExpression ("\\(R\\)|\\(TM\\)|\\bCPU\\b|\\bProcessor\\b|\\d+-Core|@.*"));   // « AMD Ryzen 7 5800X 8-Core Processor »
    m.chip = m.chip.simplified();
    if (m.chip.isEmpty()) m.chip = QSysInfo::prettyProductName();
    return m;
}
// Socle commun, « Profils » : Light = Raspberry Pi, vieille machine, moins de 8 Go ; Pro = Apple Silicon
Profile profileOf (const Machine& m) { return m.memoryGB < 7.5 || (m.arm && ! m.mac) ? Light : m.arm ? Pro : Standard; }
QString profileName (Profile p) { return p == Light ? "Light" : p == Pro ? "Pro" : "Standard"; }
Profile profile()
{
    const QString chosen = QSettings().value ("machine/profile").toString();
    for (Profile p : { Light, Standard, Pro }) if (chosen == profileName (p)) return p;
    static const Profile measured = profileOf (machine());
    return measured;
}
}
