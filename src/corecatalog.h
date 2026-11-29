#pragma once
#include <QList>
#include <QString>
#include <QStringList>

struct CoreInfo {
    QString id, name, tag, description, kind, url;
};
QList<CoreInfo> coreCatalog();
// Translate stable NeoForge Maven coordinates to the exact Minecraft release.
QString neoForgeGameVersion(const QString &version);
QString forgeArtifactCoordinate(const QString &game, const QString &promotedBuild, const QStringList &available);
