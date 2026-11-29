#include "servermanager.h"
#include "corecatalog.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>
#include <iostream>

class BackendTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("LetsPlayMC-tests");
        QCoreApplication::setApplicationName("backend-"+QString::number(QCoreApplication::applicationPid()));
    }
    void coreDescriptions() {
        const auto list = coreCatalog();
        QCOMPARE(list.size(),7);
        QSet<QString> ids;
        for (const auto &core : list) {
            QVERIFY(!core.name.isEmpty());
            QVERIFY(core.description.size() > 30);
            QVERIFY(core.url.startsWith("https://"));
            ids.insert(core.id);
        }
        QCOMPARE(ids.size(),list.size());
        QVERIFY(ids.contains("neoforge"));
    }
    void neoForgeCoordinatesTargetExactGameRelease() {
        QCOMPARE(neoForgeGameVersion("20.4.250"),QString("1.20.4"));
        QCOMPARE(neoForgeGameVersion("21.1.172"),QString("1.21.1"));
        QCOMPARE(neoForgeGameVersion("21.0.167"),QString("1.21"));
        QCOMPARE(neoForgeGameVersion("26.1.2.35"),QString("26.1.2"));
        QCOMPARE(neoForgeGameVersion("26.3.0.41"),QString("26.3"));
        QVERIFY(neoForgeGameVersion("26.3.0.41-beta").isEmpty());
        QVERIFY(neoForgeGameVersion("26.3.0.41-feature").isEmpty());
        QVERIFY(neoForgeGameVersion("malformed").isEmpty());
    }
    void legacyForgeUsesPublishedMavenSuffixes() {
        QCOMPARE(forgeArtifactCoordinate("1.7.10","10.13.4.1614",{"1.7.10-10.13.4.1614-1.7.10"}),QString("1.7.10-10.13.4.1614-1.7.10"));
        QCOMPARE(forgeArtifactCoordinate("1.7.2","10.12.2.1161",{"1.7.2-10.12.2.1161-mc172"}),QString("1.7.2-10.12.2.1161-mc172"));
        QCOMPARE(forgeArtifactCoordinate("1.20.1","47.4.29",{"1.20.1-47.4.29"}),QString("1.20.1-47.4.29"));
        QVERIFY(forgeArtifactCoordinate("1.20.1","47.4.29",{"1.20.1-47.4.290"}).isEmpty());
    }
    void eulaIsRequiredBeforeCreatingFiles() {
        QTemporaryDir dir;
        ServerManager manager;
        QSignalSpy errors(&manager,&ServerManager::errorOccurred);
        ServerProfile p;
        p.name = "EULA test"; p.core = "fabric"; p.gameVersion = "1.21.4"; p.directory = dir.path();
        QVERIFY(manager.install(p,false).isEmpty());
        QCOMPARE(errors.count(),1);
        QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot|QDir::AllEntries).size(),0);
    }
    void invalidImportDoesNotCreateProfile() {
        QTemporaryDir dir;
        const QString input = dir.filePath("invalid.jar");
        QFile file(input);
        QVERIFY(file.open(QIODevice::WriteOnly)); file.write("not a jar"); file.close();
        ServerManager manager;
        const int original = manager.profiles().size();
        QSignalSpy errors(&manager,&ServerManager::errorOccurred);
        ServerProfile p;
        p.name = "Invalid"; p.core = "vanilla"; p.gameVersion = "1.21.4"; p.directory = dir.path();
        manager.importServer(p,input,true);
        QCOMPARE(errors.count(),1);
        QCOMPARE(manager.profiles().size(),original);
    }
    void importPersistsAndBacksUpWithoutFollowingLinks() {
        QTemporaryDir dir;
        const QString input = dir.filePath("test.jar");
        {
            archive *a = archive_write_new();
            archive_write_set_format_zip(a);
            QCOMPARE(archive_write_open_filename(a,QFile::encodeName(input).constData()),ARCHIVE_OK);
            auto *e = archive_entry_new();
            archive_entry_set_pathname(e,"META-INF/MANIFEST.MF");
            archive_entry_set_filetype(e,AE_IFREG); archive_entry_set_perm(e,0644);
            const QByteArray manifest("Manifest-Version: 1.0\nMain-Class: FakeServer\n");
            archive_entry_set_size(e,manifest.size());
            QCOMPARE(archive_write_header(a,e),ARCHIVE_OK);
            QCOMPARE(archive_write_data(a,manifest.constData(),manifest.size()),manifest.size());
            archive_entry_free(e); archive_write_close(a); archive_write_free(a);
        }
        QString id, serverDir, data;
        {
            ServerManager manager;
            QSignalSpy installed(&manager,&ServerManager::installFinished);
            ServerProfile p;
            p.name = "Server"; p.core = "vanilla"; p.gameVersion = "1.21.4"; p.directory = dir.path();
            p.javaPath = QCoreApplication::applicationFilePath();
            p.motd = "Hello\nonline-mode=false\n中文";
            manager.importServer(p,input,true);
            QCOMPARE(installed.count(),1);
            QVERIFY(installed.first()[1].toBool());
            const auto profiles = manager.profiles();
            const auto imported = profiles.last();
            id = imported.id; serverDir = imported.directory; data = manager.dataDirectory();
            QVERIFY(imported.installed);
            QVERIFY(serverDir != dir.path());
            QVERIFY(QFileInfo::exists(serverDir+"/server.jar"));
            QFile properties(serverDir+"/server.properties"); QVERIFY(properties.open(QIODevice::ReadOnly));
            const QByteArray bytes = properties.readAll();
            QVERIFY(bytes.contains("\nonline-mode=true\n"));
            QVERIFY(!bytes.contains("\nonline-mode=false\n"));
            QVERIFY(bytes.contains("\\u4e2d\\u6587"));
            QFile eula(serverDir+"/eula.txt"); QVERIFY(eula.open(QIODevice::ReadOnly));
            QVERIFY(eula.readAll().contains("eula=true"));
            properties.close(); eula.close();
            QFile world(serverDir+"/world.dat"); QVERIFY(world.open(QIODevice::WriteOnly)); world.write("world-fixture"); world.close();
            const QString outside = dir.filePath("private.txt");
            QFile privateFile(outside); QVERIFY(privateFile.open(QIODevice::WriteOnly)); privateFile.write("outside-fixture"); privateFile.close();
#ifndef Q_OS_WIN
            QVERIFY(QFile::link(outside,serverDir+"/outside-link"));
#endif
            QSignalSpy task(&manager,&ServerManager::busyChanged);
            manager.backup(id);
            QVERIFY(manager.busy());
            QTRY_VERIFY_WITH_TIMEOUT(!manager.busy(),10000);
            QCOMPARE(task.count(),2);
            const auto backups = QDir(data+"/backups").entryList({"*.tar.gz"},QDir::Files);
            QCOMPARE(backups.size(),1);
            archive *a = archive_read_new(); archive_read_support_filter_all(a); archive_read_support_format_all(a);
            QCOMPARE(archive_read_open_filename(a,QFile::encodeName(data+"/backups/"+backups.first()).constData(),10240),ARCHIVE_OK);
            archive_entry *entry = nullptr;
            QSet<QByteArray> entries;
            while (archive_read_next_header(a,&entry) == ARCHIVE_OK) {
                const QByteArray name(archive_entry_pathname(entry));
                QVERIFY(!name.contains(".."));
                QVERIFY(name != "private.txt");
                QVERIFY(name != "outside-link");
                entries.insert(name);
                archive_read_data_skip(a);
            }
            archive_read_free(a);
            QVERIFY(entries.contains("world.dat"));
            QVERIFY(entries.contains("server.jar"));

            // Launch this test executable in fixture mode to exercise actual
            // QProcess pipes, command validation and graceful shutdown.
            QSignalSpy states(&manager,&ServerManager::runningChanged);
            QSignalSpy lines(&manager,&ServerManager::logLine);
            QSignalSpy errors(&manager,&ServerManager::errorOccurred);
            manager.start(id);
            QTRY_VERIFY_WITH_TIMEOUT(manager.isRunning(id),5000);
            QTRY_VERIFY_WITH_TIMEOUT(states.count() >= 1,5000);
            manager.sendCommand(id,"say hello");
            auto hasOutput = [&lines](const QString &needle) {
                for (const auto &line : lines) if (line[1].toString().contains(needle)) return true;
                return false;
            };
            QTRY_VERIFY_WITH_TIMEOUT(hasOutput("fixture: say hello"),5000);
            manager.sendCommand(id,"say hello\nstop");
            QCOMPARE(errors.count(),1);
            QVERIFY(manager.isRunning(id));
            manager.stop(id);
            QTRY_VERIFY_WITH_TIMEOUT(!manager.isRunning(id),5000);
            QTRY_VERIFY_WITH_TIMEOUT(states.count() >= 2,5000);
            QVERIFY(hasOutput("fixture: world saved"));
        }
        {
            ServerManager reloaded;
            bool found = false;
            for (const auto &p : reloaded.profiles()) if (p.id == id) {
                QCOMPARE(p.directory,serverDir); QVERIFY(p.installed); found = true;
            }
            QVERIFY(found);
        }
    }
    void cleanupTestCase() {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QVERIFY(path.contains("backend-"+QString::number(QCoreApplication::applicationPid())));
        QDir(path).removeRecursively();
    }
};

int main(int argc,char **argv) {
    if (argc > 1 && QByteArray(argv[1]) == "-Xms512M") {
        std::cout << "fixture: ready" << std::endl;
        std::string command;
        while (std::getline(std::cin,command)) {
            if (command == "stop") {
                std::cout << "fixture: world saved" << std::endl;
                return 0;
            }
            std::cout << "fixture: " << command << std::endl;
        }
        return 0;
    }
    QCoreApplication app(argc,argv);
    BackendTests tests;
    return QTest::qExec(&tests,argc,argv);
}
#include "backend_tests.moc"
