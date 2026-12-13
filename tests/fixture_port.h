#pragma once

#include <QTcpServer>
#include <QUdpSocket>

// TCP and UDP have separate port reservations. Hold both sockets until the
// caller is ready to test one protocol or both on the same port.
inline bool bindFixturePort(QTcpServer &tcp, QUdpSocket &udp,
                            const QHostAddress &address = QHostAddress::Any)
{
    for (int attempt = 0; attempt < 32; ++attempt) {
        if (!tcp.listen(address, 0)) return false;
        if (udp.bind(address, tcp.serverPort(), QUdpSocket::DontShareAddress)) return true;
        tcp.close();
    }
    return false;
}
