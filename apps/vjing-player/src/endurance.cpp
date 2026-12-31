// Fuzzy VJing Player — voir endurance.h. Licence : GPLv3.
#include "endurance.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QSysInfo>
#include <algorithm>
#include <numeric>
#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
int Endurance::heatNow()                              // NSProcessInfo.thermalState : un MacBook Air n'a pas de ventilateur
{
    const id info = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend) (objc_getClass ("NSProcessInfo"), sel_registerName ("processInfo"));
    return (int) reinterpret_cast<long (*) (id, SEL)> (objc_msgSend) (info, sel_registerName ("thermalState"));
}
#else
int Endurance::heatNow() { return -1; }
#endif

static QString tr (const char* t) { return QCoreApplication::translate ("Endurance", t); }
static QString clockOf (int s) { return QString ("%1:%2").arg (s / 3600).arg (s / 60 % 60, 2, 10, QChar ('0')); }
QString Endurance::heatName (int h)
{
    switch (h) { case 0: return tr ("normal"); case 1: return tr ("a little warm"); case 2: return tr ("hot, the Mac slows down"); case 3: return tr ("critical"); default: return tr ("not known"); }
}
QString Endurance::folder() { return QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + "/tests"; }
bool Endurance::start (const QString& c)
{
    finish();
    QDir().mkpath (folder());
    began = QDateTime::currentDateTime();
    conditions = c;
    part = {};
    seconds = slow = lateSeconds = dark = more = 0;
    hottest = -1;
    fpsSum = cpuSum = cpuMost = ramFirst = ramMost = 0;
    slowest = 1e9;
    ram.clear();
    problems.clear();
    fresh.clear();
    path = folder() + "/" + began.toString ("yyyy-MM-dd HH.mm.ss") + ".csv";
    file.setFileName (path);
    if (! file.open (QIODevice::WriteOnly | QIODevice::Text)) return false;
    file.write ("time,fps,slowest second,late video,CPU %,RAM MB,heat,output,problems\n");
    file.flush();
    return true;
}
void Endurance::second (double fps, double wanted, double cpu, double megabytes, int heat, bool output, bool late)
{
    if (! isRunning()) return;
    ++seconds;
    if (seconds > 5)                                  // le demarrage ne compte pas
    {
        fpsSum += fps;
        slowest = std::min (slowest, fps);
        slow += fps < 0.9 * wanted;
    }
    lateSeconds += late;
    dark += ! output;
    cpuSum += cpu;
    cpuMost = std::max (cpuMost, cpu);
    ramMost = std::max (ramMost, megabytes);
    hottest = std::max (hottest, heat);
    ++part.count;
    part.fps += fps;
    part.slowest = std::min (part.slowest, fps);
    part.cpu += cpu;
    part.ram = megabytes;
    part.heat = std::max (part.heat, heat);
    part.output = output;
    part.late |= late;
    if (part.count >= kStep) write();
}
void Endurance::write()
{
    if (part.count == 0) return;
    ram << part.ram;
    QString what = fresh.join (" | ");
    file.write (QString ("%1,%2,%3,%4,%5,%6,%7,%8,\"%9\"\n").arg (clockOf (seconds) + QString (":%1").arg (seconds % 60, 2, 10, QChar ('0'))).arg (part.fps / part.count, 0, 'f', 1).arg (part.slowest, 0, 'f', 1)
                    .arg (part.late ? "yes" : "").arg (part.cpu / part.count, 0, 'f', 0).arg (part.ram, 0, 'f', 0).arg (part.heat < 0 ? QString() : QString::number (part.heat)).arg (part.output ? "on" : "off")
                    .arg (what.replace ('"', '\'').replace ('\n', ' ')).toUtf8());
    file.flush();                                     // un plantage ne perd que les 10 dernieres secondes
    fresh.clear();
    part = {};
}
void Endurance::note (const QString& p)
{
    if (! isRunning()) return;
    fresh << p;
    if (problems.size() < 12) problems << clockOf (seconds) + "  " + p; else ++more;
}
QString Endurance::finish()
{
    if (! isRunning()) return {};
    write();
    file.close();
    if (seconds <= 5) { problems.clear(); return tr ("The test was too short to say anything."); }
    const int counted = seconds - 5;
    const double fps = fpsSum / counted, good = 100.0 * (counted - slow) / counted;
    // La memoire : la 5e minute (tout est charge) contre les 5 dernieres
    const auto mean = [&] (qsizetype from, qsizetype n) { n = std::min (n, ram.size() - from); return std::accumulate (ram.begin() + from, ram.begin() + from + n, 0.0) / double (n); };
    const bool longEnough = ram.size() >= 120;        // 20 minutes
    const double early = longEnough ? mean (30, 12) : ram.front(), end = mean (std::max<qsizetype> (0, ram.size() - (longEnough ? 30 : 1)), 30);
    QStringList wrong;
    if (good < 99) wrong << tr ("the picture slowed down");
    if (longEnough && end - early > 150) wrong << tr ("the memory keeps growing");
    if (hottest >= 2) wrong << tr ("the computer got hot");
    if (! problems.isEmpty()) wrong << tr ("problems were reported");
    if (seconds < kLength) wrong << tr ("the test was stopped before the end");
    const auto gb = [] (double mb) { return QString::number (mb / 1024, 'f', 2); };
    QString t = (wrong.isEmpty() ? tr ("Result: OK") : tr ("Result: look at this: ") + wrong.join (", ")) + "\n\n";
    t += tr ("Length: %1, from %2").arg (clockOf (seconds), began.toString ("yyyy-MM-dd HH:mm")) + "\n" + conditions + "\n";
    t += tr ("Output: %1").arg (dark == 0 ? tr ("on") : dark == seconds ? tr ("off") : tr ("off for %1").arg (clockOf (dark))) + "\n";
    t += tr ("Pictures: %1 per second on average, %2 in the slowest second, at full speed %3% of the time").arg (fps, 0, 'f', 1).arg (slowest, 0, 'f', 0).arg (std::floor (good * 10) / 10, 0, 'f', 1) + "\n";
    t += tr ("Memory: %1 GB at first, %2 GB at the end, %3 GB at most").arg (gb (early), gb (end), gb (ramMost)) + "\n";
    t += tr ("Processor: %1% on average, %2% at most").arg (cpuSum / seconds, 0, 'f', 0).arg (cpuMost, 0, 'f', 0) + "\n";
    if (hottest >= 0) t += tr ("Heat: %1").arg (heatName (hottest)) + "\n";
    if (lateSeconds > 0) t += tr ("A video was late for %1 s").arg (lateSeconds) + "\n";
    if (! problems.isEmpty()) t += "\n" + problems.join ("\n") + (more > 0 ? "\n" + tr ("and %1 more, in the table").arg (more) : QString()) + "\n";
    if (QFile f (path.chopped (4) + ".txt"); f.open (QIODevice::WriteOnly | QIODevice::Text)) f.write (t.toUtf8());
    return t;
}
