#pragma once
#include <QObject>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <QImage>

struct ServerProfile {
    QString id, name, gameVersion, core, directory, createdAt, javaPath = "java", motd = "A Minecraft server";
    int memoryMb = 4096, port = 25565, maxPlayers = 20;
    bool installed = false, onlineMode = true, javaAutomatic = false;
    QString pluginApi,modLoader,coreEvidence,iconPath;
    int viewDistance=8,simulationDistance=6;
};

class ServerManager : public QObject {
    Q_OBJECT
public:
    explicit ServerManager(QObject *parent = nullptr);
    QList<ServerProfile> profiles() const;
    bool isRunning(const QString &id) const;
    bool busy() const;
    QString dataDirectory() const;
    void fetchVersions(const QString &core, bool snapshots = false);
    QString install(ServerProfile profile, bool acceptEula);
    void start(const QString &id);
    void stop(const QString &id);
    void sendCommand(const QString &id, const QString &command);
    bool requestCommands(const QString &id);
    void backup(const QString &id);
    void importServer(ServerProfile profile, const QString &jarPath, bool acceptEula);
    bool updateProfile(ServerProfile profile);
    bool removeProfile(const QString &id);
    static QImage normalizedIcon(const QString &path,QString *error=nullptr);
signals:
    void versionsReady(QString core, QStringList versions);
    void versionFetchFailed(QString core, QString message);
    void installationProgress(int percent, QString message);
    void installFinished(QString id, bool ok, QString message);
    void logLine(QString id, QString line);
    void runningChanged(QString id, bool running);
    void profilesChanged();
    void errorOccurred(QString message);
    void busyChanged(bool busy);
    void playersListed(QString id,QStringList players);
    void commandsListed(QString id,QStringList commands);
private:
    void startWithJava(const QString &id, const QString &javaPath);
    QSet<QString> m_pendingJavaStarts;
    struct CommandQuery { QTimer *quiet=nullptr; QSet<QString> names; };
    using JsonCallback = std::function<void(const QJsonDocument &, const QString &)>;
    using Done = std::function<void(const QString &)>;
    QNetworkAccessManager m_network;
    QList<ServerProfile> m_profiles;
    QHash<QString, QProcess *> m_processes;
    QHash<QString, QByteArray> m_logBuffers;
    QHash<QString,CommandQuery> m_commandQueries;
    QHash<QString, QJsonObject> m_launch;
    QJsonObject m_manifest;
    bool m_busy = false;
    int m_fetchSerial = 0;
    QString m_installId;
    void setBusy(bool value);
    void load();
    bool save();
    ServerProfile *find(const QString &id);
    void json(const QUrl &url, JsonCallback callback);
    void download(const QUrl &url, const QString &path, const QByteArray &expectedHash,
                  const QString &algorithm, Done callback);
    void ensureManifest(JsonCallback callback);
    void resolveInstall(const QString &id);
    void resolveCore(const QString &id, const QJsonObject &versionData);
    void finishInstall(const QString &id, bool ok, const QString &message);
    void runInstaller(const QString &id);
    bool writeConfiguration(const ServerProfile &profile, QString *error);
    QString prepareProfile(ServerProfile &profile, bool acceptEula);
    void consumeOutput(const QString &id, QProcess *process, bool flush = false);
    void collectCommand(const QString &id,const QString &line);
    void finishCommandQuery(const QString &id);
};
