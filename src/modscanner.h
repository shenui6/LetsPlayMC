#pragma once

#include <QList>
#include <QString>
#include <QStringList>

enum class ModSide { Client, Server, Universal, Unknown, Invalid, Plugin };

struct ModInfo {
    QString path;
    QString fileName;
    QString name;
    QString description;
    QString id;
    QString version;
    QString loader;
    QString reason;
    ModSide side = ModSide::Unknown;
    bool selected = false;
    QStringList dependencies;
    QString pluginApi,apiVersion,gameVersionRange;
    bool usesNms=false,apiScanComplete=true;
};

// Reads metadata locally. Classification is a declaration, not proof that a mod
// can run successfully with a particular Minecraft version or dependency set.
class ModScanner {
public:
    static ModInfo scan(const QString &path);
    static QList<ModInfo> scanFiles(const QStringList &paths);
    static int minimumJava(const QList<ModInfo> &mods);
    static QString sideName(ModSide side);
    static bool canImport(const ModInfo &mod, const QString &core);
    static QString compatibilityWarning(const ModInfo &mod, const QString &core);
};
