#include "servermanager.h"
#include "corecatalog.h"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

// Opt-in network diagnostics. Not registered in CTest: upstream services and
// regional network access must not decide whether an offline build is valid.
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QCoreApplication::setOrganizationName("shenshui6");
    QCoreApplication::setApplicationName("LetsPlayMC-versions-probe");
    QStandardPaths::setTestModeEnabled(true);
    ServerManager manager;
    QTextStream output(stdout);
    QStringList cores = app.arguments().mid(1);
    if (cores.isEmpty()) for (const auto &core : coreCatalog()) cores << core.id;
    QString current;
    int failures = 0;
    QTimer timeout;
    timeout.setSingleShot(true);
    auto next = [&] {
        if (cores.isEmpty()) {
            output << "PROBE COMPLETED failures=" << failures << Qt::endl;
            app.exit(failures?1:0);
            return;
        }
        current = cores.takeFirst();
        output << "FETCH " << current << Qt::endl;
        timeout.start(60000);
        manager.fetchVersions(current);
    };
    QObject::connect(&manager,&ServerManager::errorOccurred,&app,[&](const QString &error) {
        output << "ERROR " << current << " " << error << Qt::endl;
    });
    QObject::connect(&manager,&ServerManager::versionsReady,&app,[&](const QString &core,const QStringList &versions) {
        if (core != current || !timeout.isActive()) return;
        timeout.stop();
        if (versions.isEmpty()) ++failures;
        output << "RESULT " << core << " count=" << versions.size()
               << " first=" << versions.mid(0,6).join(", ") << Qt::endl;
        QTimer::singleShot(0,&app,next);
    });
    QObject::connect(&timeout,&QTimer::timeout,&app,[&] {
        ++failures;
        output << "TIMEOUT " << current << " after 60 seconds" << Qt::endl;
        QTimer::singleShot(0,&app,next);
    });
    QTimer::singleShot(0,&app,next);
    return app.exec();
}
