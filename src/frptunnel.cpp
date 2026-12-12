#include "frptunnel.h"

#include <QFile>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#if __has_include(<toml++/toml.hpp>)
#include <toml++/toml.hpp>
#else
#include <toml++/toml.h>
#endif
#include <yaml-cpp/yaml.h>

namespace Frp {
bool Mapping::valid() const {
    return !name.isEmpty() && !type.isEmpty() && localPort >= 1 && localPort <= 65535 && publicPort >= 0 && publicPort <= 65535;
}

bool Mapping::matches(int serverPort) const {
    return type == "tcp" && localPort == serverPort &&
           (localHost == "127.0.0.1" || localHost == "localhost" || localHost == "::1");
}

OpenNode openNode(const QJsonObject &node, const QJsonObject &account) {
    OpenNode result;
    result.usable = !node.value("id").isUndefined() && node.value("status").toInt() == 200 &&
                    !node.value("fullyLoaded").toBool() && node.value("protocolSupport").toObject().value("tcp").toBool();
    if (node.value("needRealname").toBool() && !account.value("realname").toBool()) result.usable = false;
    const auto groups = node.value("group").toString().split(';', Qt::SkipEmptyParts);
    if (!groups.isEmpty() && !groups.contains(account.value("group").toString())) result.usable = false;
    const auto range = node.value("allowPort").toString().trimmed();
    if (!range.isEmpty()) {
        static const QRegularExpression pattern(R"(^\(\s*(\d+)\s*,\s*(\d+)\s*\)$)");
        const auto match = pattern.match(range);
        result.firstPort = match.captured(1).toInt();
        result.lastPort = match.captured(2).toInt();
        result.restricted = true;
        if (result.firstPort < 1 || result.lastPort > 65535 || result.lastPort < result.firstPort) result.usable = false;
    }
    return result;
}

bool sakuraGameNode(const QJsonObject &node, const QJsonObject &account) {
    const int flags = node.value("flag").toInt();
    const int level = account.value("group").toObject().value("level").toInt();
    return !node.value("id").isUndefined() && !account.contains("ban") &&
           node.value("vip").toInt() <= level && (flags & (1 << 2)) && !(flags & (1 << 9)) &&
           ((flags & (1 << 11)) || node.value("name").toString().contains(QStringLiteral("多线")));
}

Mapping loadConfig(const QString &path, QByteArray *fingerprint) {
    if (fingerprint) fingerprint->clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) return {};
    const auto bytes = file.readAll();
    const auto format = QFileInfo(path).suffix().toLower();
    Mapping mapping;
    try {
        if (format == "toml") {
            const auto doc = toml::parse(std::string_view(bytes.constData(), bytes.size()));
            const auto *proxies = doc["proxies"].as_array();
            const auto *visitors = doc["visitors"].as_array();
            if (doc.contains("includes") || (visitors && !visitors->empty()) || !proxies || proxies->size() != 1) return {};
            const auto p = doc["proxies"][0];
            if (p["plugin"]) return {};
            mapping = {QString::fromStdString(p["name"].value_or(std::string{})), QString::fromStdString(p["type"].value_or(std::string{})),
                       QString::fromStdString(p["localIP"].value_or(std::string("127.0.0.1"))), QString::fromStdString(doc["serverAddr"].value_or(std::string{})),
                       p["localPort"].value_or(0), p["remotePort"].value_or(0)};
        } else if (format == "ini") {
            QString section;
            QSet<QString> proxyNames;
            for (const auto &line : QString::fromUtf8(bytes).remove(QChar::ByteOrderMark).split('\n')) {
                const auto text = line.trimmed();
                if (text.startsWith('[') && text.endsWith(']')) {
                    section = text.mid(1, text.size() - 2).trimmed();
                    if (section != "common") { proxyNames.insert(section); mapping.name = section; }
                    continue;
                }
                const auto eq = text.indexOf('=');
                if (eq < 0 || text.startsWith('#') || text.startsWith(';')) continue;
                const auto key = text.left(eq).trimmed();
                const auto value = text.mid(eq + 1).trimmed();
                if (section == "common") {
                    if (key == "server_addr") mapping.publicHost = value;
                    if (key == "includes") return {};
                } else if (!section.isEmpty()) {
                    if (key == "type") mapping.type = value;
                    if (key == "local_ip") mapping.localHost = value;
                    if (key == "local_port") mapping.localPort = value.toInt();
                    if (key == "remote_port") mapping.publicPort = value.toInt();
                    if (key == "plugin" || (key == "role" && value == "visitor")) return {};
                }
            }
            if (proxyNames.size() != 1) return {};
            if (mapping.type.isEmpty()) mapping.type = "tcp";
            if (mapping.localHost.isEmpty()) mapping.localHost = "127.0.0.1";
        } else if (format == "json" || format == "yaml" || format == "yml") {
            if (format == "json" && !QJsonDocument::fromJson(bytes).isObject()) return {};
            const auto doc = YAML::Load(bytes.toStdString());
            const auto proxies = doc["proxies"];
            const auto visitors = doc["visitors"];
            if (doc["includes"].IsDefined() || (visitors.IsDefined() && visitors.size()) || !proxies.IsSequence() || proxies.size() != 1) return {};
            const auto p = proxies[std::size_t(0)];
            if (p["plugin"].IsDefined()) return {};
            mapping = {QString::fromStdString(p["name"].as<std::string>("")), QString::fromStdString(p["type"].as<std::string>("")),
                       QString::fromStdString(p["localIP"].as<std::string>("127.0.0.1")), QString::fromStdString(doc["serverAddr"].as<std::string>("")),
                       p["localPort"].as<int>(0), p["remotePort"].as<int>(0)};
        } else return {};
    } catch (const std::exception &) {
        return {};
    }
    mapping.type = mapping.type.trimmed().toLower();
    mapping.localHost = mapping.localHost.trimmed().toLower();
    if (!mapping.valid()) return {};
    if (fingerprint) *fingerprint = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    return mapping;
}
}
