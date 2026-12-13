#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QSaveFile>
#include <QQueue>
#include <QSet>
#include <QHash>
#include <QTimer>
#include <QUrl>
#include <QVector>
#include <functional>
#include "modscanner.h"

struct MarketplaceItem {
    QString source, id, slug, projectType, title, description, iconUrl, modified, latestVersion;
    QStringList categories, gameVersions;
    qint64 downloads = 0;
};

struct MarketplaceFile {
    QString name, version, url, modified;
    qint64 downloads = 0;
};

class Marketplace final : public QObject {
    Q_OBJECT
public:
    explicit Marketplace(QObject *parent = nullptr);
    ~Marketplace() override;
    void search(const QString &source, const QString &projectType, const QString &query,
                const QString &gameVersion, const QString &category, const QStringList &loaders,
                const QString &curseForgeKey, const QString &sort = "relevance", int offset = 0);
    void prepareDownload(const MarketplaceItem &item, const QString &gameVersion,
                         const QStringList &loaders, const QString &curseForgeKey);
    void download(const QString &url, const QString &destination);
    void resolveMcmodName(const QString &key);
    void resolveModSides(const QHash<QString,QString> &hashes, std::function<void(QHash<QString,ModSide>)> done);
    static ModSide declaredModSide(const QString &client, const QString &server);

signals:
    void searchFinished(const QVector<MarketplaceItem> &items, const QString &message);
    void filesReady(const MarketplaceItem &item, const QVector<MarketplaceFile> &files, const QString &error);
    void fileReady(const MarketplaceItem &item, const MarketplaceFile &file, const QString &error);
    void downloadProgress(qint64 received, qint64 total);
    void downloadFinished(const QString &path, const QString &error);
    void translatedName(const QString &key, const QString &name);

private:
    QNetworkAccessManager m_network;
    quint64 m_generation = 0;
    int m_pendingSearch = 0;
    QStringList m_searchErrors;
    QVector<MarketplaceItem> m_searchItems;
    QString m_searchSort;
    QSaveFile *m_output = nullptr;
    QString m_outputPath;
    QQueue<QString> m_nameQueue;
    QSet<QString> m_nameQueued;
    QSet<QString> m_nameInFlight;
    QHash<QString,QString> m_nameCache;
    QTimer m_nameTimer;

    QNetworkRequest request(const QUrl &url, const QString &curseForgeKey = {}) const;
    void searchModrinth(quint64 generation, const QString &projectType, const QString &query,
                        const QString &gameVersion, const QString &category, const QStringList &loaders,
                        const QString &sort, int offset);
    void searchCurseForge(quint64 generation, const QString &projectType, const QString &query,
                          const QString &gameVersion, const QString &category, const QStringList &loaders,
                          const QString &key, const QString &sort, int offset);
    void completeSearch(quint64 generation, const QVector<MarketplaceItem> &items, const QString &error = {});
    void fetchCurseForgeDownload(const MarketplaceItem &item, const QString &gameVersion,
                                const QStringList &loaders, const QString &key);
    void processNextName();
};
