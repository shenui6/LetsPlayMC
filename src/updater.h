#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QStringList>
#include <functional>

class Updater final : public QObject {
    Q_OBJECT
public:
    explicit Updater(QObject *parent = nullptr);
    void checkForUpdates(bool userInitiated = false, bool includeDev = false);
    void downloadAndInstall(const QString &preference, const QStringList &mirrors);
    bool launchVerifiedUpdate(const QString &archivePath, qint64 processId, QString *error = nullptr);
    bool canApplyUpdate() const;
    bool inProgress() const { return m_checking || m_downloading; }
    static int compareVersions(QString a, QString b);
    QString latestVersion() const { return m_version; }
    bool hasUpdate() const { return m_hasUpdate; }
signals:
    void statusChanged(const QString &text);
    void updateAvailable(const QString &version, const QString &notes);
    void noUpdate();
    void downloadProgress(qint64 received, qint64 total);
    void failed(const QString &error);
    void updateReady(const QString &path, const QString &version);
private:
    QString assetName() const;
    QStringList sourceUrls(const QString &url, const QString &preference, const QStringList &mirrors) const;
    void fetch(const QStringList &urls, int index, const std::function<void(QByteArray)> &done, const QString &what);
    void fetchRelease();
    void fetchWebRelease();
    void finishReleaseCheck();
    void rankSources(const QStringList &urls, const std::function<void(QStringList)> &done);
    void fetchChecksums();
    void downloadAsset();
    void beginDownload(const QStringList &urls, int index);
    void applyUpdate(const QString &archivePath);
    QNetworkAccessManager m_net;
    QJsonObject m_release;
    QString m_version, m_assetUrl, m_sha256, m_preference;
    QStringList m_mirrors, m_assetSources;
    bool m_hasUpdate=false, m_userInitiated=false, m_includeDev=false, m_checking=false, m_downloading=false;
};
