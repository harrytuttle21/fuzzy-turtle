// Fuzzy John DAW Pulses — 3b : rapports de plantage de macOS du moteur (voir crash_report.h). Licence : GPLv3.
#include "crash_report.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace crashreport
{
namespace
{
const QStringList kBundles { ".component/", ".vst3/", ".vst/", ".clap/" };
}

bool isPluginImage (const QString& path)
{
    for (const QString& b : kBundles)
        if (path.contains (b, Qt::CaseInsensitive))
            return true;
    return false;
}

QString pluginName (const QString& imagePath)
{
    for (const QString& b : kBundles)
    {
        const int at = imagePath.indexOf (b, 0, Qt::CaseInsensitive);
        if (at < 0)
            continue;
        const QString bundle = imagePath.left (at);    // …/Plug-Ins/Components/Lofi Keys 2
        return bundle.mid (bundle.lastIndexOf ('/') + 1);
    }
    return {};
}

Result parse (const QByteArray& ipsText)
{
    Result r;
    // Format .ips (macOS 12 et plus) : une ligne d'en-tete JSON, puis le rapport JSON
    const int cut = ipsText.indexOf ('\n');
    if (cut < 0)
        return r;
    const QJsonObject head = QJsonDocument::fromJson (ipsText.left (cut)).object();
    const QJsonObject body = QJsonDocument::fromJson (ipsText.mid (cut + 1)).object();
    if (body.isEmpty())
        return r;
    r.parsed = true;
    r.process = body.value ("procName").toString (head.value ("app_name").toString());
    const QJsonArray threads = body.value ("threads").toArray();
    const QJsonArray images = body.value ("usedImages").toArray();
    const int fault = body.value ("faultingThread").toInt (-1);
    if (fault < 0 || fault >= threads.size())
        return r;
    const QJsonObject thread = threads.at (fault).toObject();
    r.thread = thread.value ("name").toString();
    const QJsonArray frames = thread.value ("frames").toArray();
    auto imagePath = [&images] (const QJsonValue& frame)
    {
        const int i = frame.toObject().value ("imageIndex").toInt (-1);
        return i >= 0 && i < images.size() ? images.at (i).toObject().value ("path").toString() : QString();
    };
    for (const auto& f : frames)                      // du haut du fil (la ou ca a plante) vers le bas
    {
        const QString path = imagePath (f);
        if (isPluginImage (path))
        {
            r.pluginFile = path;
            r.plugin = pluginName (path);
            return r;
        }
    }
    const QString top = frames.isEmpty() ? QString() : imagePath (frames.first());
    if (QFileInfo (top).fileName() == r.process && ! r.process.isEmpty())
        r.inEngine = true;
    else
        r.library = QFileInfo (top).fileName();
    return r;
}

QString folder()
{
    const QString env = qEnvironmentVariable ("FUZZY_CRASH_DIR");
    if (! env.isEmpty())
        return env;
#ifdef Q_OS_MACOS
    return QDir::homePath() + "/Library/Logs/DiagnosticReports";
#else
    return {};
#endif
}

QString findReport (const QString& dir, const QDateTime& after, const QStringList& seen)
{
    if (dir.isEmpty())
        return {};
    QString best;
    QDateTime bestTime;
    for (const QFileInfo& f : QDir (dir).entryInfoList ({ "fuzzy_pad_sound*.ips" }, QDir::Files))
    {
        const QDateTime t = f.lastModified();
        if (t < after || seen.contains (f.absoluteFilePath()))
            continue;
        if (best.isEmpty() || t > bestTime)
        {
            best = f.absoluteFilePath();
            bestTime = t;
        }
    }
    return best;
}
}
