#pragma once
#include <QStringList>
#include <QList>
struct JavaRuntime {
    QString path,version,vendor,architecture,source;
    int major=0;
    bool is64Bit=false;
};
class JavaDiscovery {
public:
    static QList<JavaRuntime> discover(const QStringList &extraRoots = {});
    static JavaRuntime inspect(const QString &executable, const QString &source = {});
    static int requiredMajor(const QString &gameVersion);
    static JavaRuntime recommend(const QList<JavaRuntime> &, const QString &gameVersion, const QString &core, int minimum = 0);
};
