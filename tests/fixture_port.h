#pragma once

#include <QDebug>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QUdpSocket>

// TCP and UDP have separate port reservations. Hold both sockets until the
// caller is ready to test one protocol or both on the same port.
inline bool bindFixturePort(QTcpServer &tcp, QUdpSocket &udp,
                            const QHostAddress &address = QHostAddress::Any)
{
    // Windows can reserve different parts of the dynamic range for each
    // protocol. Try explicit ports below its default dynamic range instead.
    constexpr int attempts = 64;
    QString tcpFailure, udpFailure;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        const auto port = quint16(QRandomGenerator::global()->bounded(10000, 49152));
        if (!tcp.listen(address, port)) {
            tcpFailure = QStringLiteral("TCP %1: %2").arg(port).arg(tcp.errorString());
            continue;
        }
        if (udp.bind(address, port, QUdpSocket::DontShareAddress)) return true;
        udpFailure = QStringLiteral("UDP %1: %2").arg(port).arg(udp.errorString());
        tcp.close();
    }
    qWarning().noquote() << "Could not bind a fixture port on" << address.toString()
                         << "after" << attempts << "attempts." << tcpFailure << udpFailure;
    return false;
}
