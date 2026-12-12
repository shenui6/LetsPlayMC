#pragma once

#include <QJsonObject>
#include <QByteArray>
#include <QString>

namespace Frp {
struct Mapping {
    QString name, type, localHost, publicHost;
    int localPort = 0, publicPort = 0;
    bool valid() const;
    bool matches(int serverPort) const;
};

struct OpenNode {
    int firstPort = 1, lastPort = 65535;
    bool usable = false, restricted = false;
};

OpenNode openNode(const QJsonObject &node, const QJsonObject &account);
bool sakuraGameNode(const QJsonObject &node, const QJsonObject &account);
Mapping loadConfig(const QString &path, QByteArray *fingerprint = nullptr);
}
