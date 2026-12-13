#pragma once
#include <QStringList>
#include <QUrl>

namespace DownloadSources {
inline const QString fastest = QStringLiteral("优先选择最快的下载源");
inline const QString official = QStringLiteral("优先选择官方源");
inline const QString mirrorPrefix = QStringLiteral("镜像：");
inline const QStringList defaults = {"https://ghproxy.net", "https://gh-proxy.com", "https://ghfast.top"};

inline QString mirrorBase(QString text) {
    text = text.trimmed();
    if (text.endsWith("/{url}")) text.chop(6); // Migrate the former core-mirror format.
    while (text.endsWith('/')) text.chop(1);
    const QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() ||
        !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) return {};
    return url.toString(QUrl::FullyEncoded);
}

inline QStringList mirrorBases(const QStringList &lines) {
    QStringList bases;
    for (const auto &line : lines) {
        const auto base = mirrorBase(line);
        if (!base.isEmpty() && !bases.contains(base)) bases << base;
    }
    return bases;
}

inline QString preference(QString saved, const QStringList &bases) {
    if (saved == official || saved == "官方源" || saved == "1") return official;
    if (saved == "2" && !bases.isEmpty()) return mirrorPrefix + bases.first();
    if (saved.startsWith(mirrorPrefix)) {
        const auto base = mirrorBase(saved.mid(mirrorPrefix.size()));
        if (bases.contains(base)) return mirrorPrefix + base;
    }
    return fastest;
}

inline QStringList urls(const QUrl &origin, const QString &saved, const QStringList &mirrors,
                        bool independentlyVerifiable = true) {
    const QString original = origin.toString(QUrl::FullyEncoded);
    if (!independentlyVerifiable || origin.scheme() != "https" || origin.host() != "github.com" ||
        !origin.userInfo().isEmpty()) return {original};
    auto bases = mirrorBases(mirrors);
    const auto selected = preference(saved, bases);
    QStringList urls;
    if (selected == official) urls << original;
    if (selected.startsWith(mirrorPrefix)) {
        const auto base = selected.mid(mirrorPrefix.size());
        bases.removeAll(base);
        bases.prepend(base);
    }
    for (const auto &base : bases) urls << base + '/' + original;
    if (selected != official) urls << original;
    return urls;
}
}
