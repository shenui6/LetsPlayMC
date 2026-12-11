#pragma once
#include <QStringList>
struct CoreCapabilities {
    QString pluginApi,modLoader,evidence,mainClass;
    QString gameVersion;
    bool valid=false;
};
struct PluginMetadata {
    QString name,version,api,apiVersion,error;
    QStringList dependencies;
    bool usesNms=false,scanComplete=true;
};
class JarInspection {
public:
    static CoreCapabilities core(const QString &path);
    static CoreCapabilities knownCore(const QString &core);
    static PluginMetadata plugin(const QString &path);
};
