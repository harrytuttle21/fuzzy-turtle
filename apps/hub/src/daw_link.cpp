// Fuzzy Hub — voir daw_link.h. Licence : GPLv3.
#include "daw_link.h"
#include "../../daw-pulses/src/osc.h"

#include <QUdpSocket>
#include <QUuid>

namespace
{
quint16 dawPort() { const int p = qEnvironmentVariableIntValue ("FUZZY_DAW_PORT"); return (quint16) (p > 0 && p < 65536 ? p : 57306); }
}

DawLink::DawLink (QObject* parent) : QObject (parent), socket (new QUdpSocket (this))
{
    socket->bind (QHostAddress::LocalHost, 0);
    connect (socket, &QUdpSocket::readyRead, this, [this]
    {
        while (socket->hasPendingDatagrams())
        {
            QByteArray data ((int) std::max<qint64> (0, socket->pendingDatagramSize()), 0);
            socket->readDatagram (data.data(), data.size());
            QString address;
            QVariantList a;
            if (done && fuzzy::osc::parse (data, address, a) && address == "/fuzzy/opened" && a.size() >= 2 && a[0].toString() == id)
                finish (a[1].toString() == "ok" ? Accepted : Refused, a.value (2).toString());
        }
    });
    again.setInterval (400);
    connect (&again, &QTimer::timeout, this, [this] { send(); });
    limit.setInterval (kWait);
    limit.setSingleShot (true);
    connect (&limit, &QTimer::timeout, this, [this] { finish (Silent, {}); });
}
void DawLink::open (const QString& project, std::function<void (Answer, const QString&)> then)
{
    if (waiting()) return;
    file = project;
    id = QUuid::createUuid().toString (QUuid::WithoutBraces);
    done = std::move (then);
    send();
    again.start();
    limit.start();
}
void DawLink::send() { socket->writeDatagram (fuzzy::osc::message ("/fuzzy/open", { file, id, (int) socket->localPort(), "{}" }), QHostAddress::LocalHost, dawPort()); }
void DawLink::finish (Answer a, const QString& why)
{
    again.stop();
    limit.stop();
    const auto then = std::exchange (done, nullptr);
    if (then) then (a, why);
}
