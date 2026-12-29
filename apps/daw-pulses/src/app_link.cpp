// Fuzzy DAW Pulses — voir app_link.h. Licence : GPLv3.
#include "app_link.h"
#include "osc.h"
#include "version.h"

#include <QFileInfo>
#include <QUdpSocket>

int AppLink::port()
{
    const int asked = qEnvironmentVariableIntValue ("FUZZY_DAW_PORT");
    return asked > 0 && asked < 65536 ? asked : kPort;
}

AppLink::AppLink (QObject* parent) : QObject (parent), socket (new QUdpSocket (this))
{
    socket->bind (QHostAddress::LocalHost, (quint16) port());
    connect (socket, &QUdpSocket::readyRead, this, [this] { read(); });
}

QString AppLink::projectFile (const QString& path)
{
    QFileInfo f (path);
    if (f.isDir() && f.suffix() == "fuzzy") f.setFile (path + "/project.json");
    return f.isAbsolute() && f.isFile() && f.fileName() == "project.json" ? f.absoluteFilePath() : QString();
}

void AppLink::read()
{
    while (socket->hasPendingDatagrams())
    {
        QByteArray data ((int) std::max<qint64> (0, socket->pendingDatagramSize()), 0);
        QHostAddress from;
        quint16 fromPort = 0;
        socket->readDatagram (data.data(), data.size(), &from, &fromPort);
        QString address;
        QVariantList a;
        if (! from.isLoopback() || ! fuzzy::osc::parse (data, address, a)) continue;
        const auto answer = [&] (const QString& what, const QVariantList& args, int to)
        {
            socket->writeDatagram (fuzzy::osc::message (what, args), QHostAddress::LocalHost, (quint16) (to > 0 && to < 65536 ? to : fromPort));
        };
        if (address == "/fuzzy/ping") answer ("/fuzzy/pong", { a.value (0).toString(), "DAW Pulses", appVersion(), port() }, 0);
        else if (address == "/fuzzy/focus" && focus) focus();
        else if (address == "/fuzzy/open" && a.size() >= 2 && open)          // chemin, id, port de retour, options
        {
            const QString id = a[1].toString();
            QString refused;
            if (! seen.contains (id))
            {
                const QString file = projectFile (a[0].toString());
                refused = file.isEmpty() ? tr ("this is not a project of DAW Pulses") : open (file);
                if (refused.isEmpty()) seen = QStringList { id } + seen.mid (0, 15);
            }
            answer ("/fuzzy/opened", { id, refused.isEmpty() ? "ok" : "error", refused }, a.value (2).toInt());
        }
    }
}
