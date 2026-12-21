#pragma once

#include "../core/DatabaseManager.h"
#include "../models/DownloadListModel.h"
#include "../models/GalleryTypes.h"
#include <QHash>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QStringList>

namespace acervo {

class SettingsManager;
class NetworkClient;
class EHClient;
class XlecxClient;
class NHentaiClient;
class ArchiveBotClient;
class ReadProgressService;

class DownloadService : public QObject {
    Q_OBJECT
    Q_PROPERTY(DownloadListModel* galleryModel READ galleryModel CONSTANT)
    Q_PROPERTY(DownloadListModel* archiveModel READ archiveModel CONSTANT)
    Q_PROPERTY(DownloadListModel* localModel READ localModel CONSTANT)
    Q_PROPERTY(QStringList galleryGroups READ galleryGroups NOTIFY groupsChanged)
    Q_PROPERTY(QStringList archiveGroups READ archiveGroups NOTIFY groupsChanged)
    Q_PROPERTY(QString selectedGroup READ selectedGroup WRITE setSelectedGroup NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)
    Q_PROPERTY(int activeDownloads READ activeDownloads NOTIFY statsChanged)

public:
    explicit DownloadService(DatabaseManager* db, SettingsManager* settings, NetworkClient* net,
                             EHClient* eh, XlecxClient* xlecx, NHentaiClient* nh,
                             ArchiveBotClient* bot, ReadProgressService* readProgress,
                             QObject* parent = nullptr);

    void load();

    DownloadListModel* galleryModel() { return &m_galleryModel; }
    DownloadListModel* archiveModel() { return &m_archiveModel; }
    DownloadListModel* localModel() { return &m_localModel; }

    QStringList galleryGroups() const { return m_galleryGroups; }
    QStringList archiveGroups() const { return m_archiveGroups; }
    QString selectedGroup() const { return m_selectedGroup; }
    void setSelectedGroup(const QString& g);
    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString& q);
    int activeDownloads() const { return m_activeImageDownloads + m_activeArchiveDownloads; }

    // Gallery downloads
    bool isGalleryDownloaded(qint64 gid) const;
    QString galleryFolderPath(const DownloadedGalleryRow& row) const;
    QStringList downloadedImagePaths(qint64 gid) const;

    Q_INVOKABLE void downloadGallery(const QVariantMap& galleryMap, const QString& groupName = QStringLiteral("Default"),
                                     bool originalImage = false);
    void downloadGallery(const Gallery& g, const QList<GalleryThumbnail>& knownThumbs,
                         const QString& groupName, bool originalImage);
    Q_INVOKABLE void pauseGallery(qint64 gid);
    Q_INVOKABLE void resumeGallery(qint64 gid);
    Q_INVOKABLE void pauseAllGalleries();
    Q_INVOKABLE void resumeAllGalleries();
    Q_INVOKABLE void deleteGallery(qint64 gid, bool deleteFiles = true);
    Q_INVOKABLE void setGalleryGroup(qint64 gid, const QString& groupName);
    Q_INVOKABLE void setGalleryPriority(qint64 gid, int priority);
    Q_INVOKABLE void createGroup(const QString& groupName);
    Q_INVOKABLE void renameGroup(const QString& oldName, const QString& newName);
    Q_INVOKABLE void deleteGroup(const QString& groupName);

    // Archive downloads (EH Official or Bot) + libarchive unpack
    QString archiveUnpackedDir(const DownloadedArchiveRow& row) const;
    QStringList archiveImagePaths(qint64 gid) const;
    Q_INVOKABLE void downloadArchive(const QVariantMap& detailMap, bool isOriginal, bool useBot,
                                     const QString& groupName = QStringLiteral("Default"));
    Q_INVOKABLE void pauseArchive(qint64 gid);
    Q_INVOKABLE void resumeArchive(qint64 gid);
    Q_INVOKABLE void deleteArchive(qint64 gid, bool deleteFiles = true);

    // Local library scanner
    Q_INVOKABLE void scanLocalGalleries();
    Q_INVOKABLE QStringList localGalleryImages(const QString& folderPath) const;
    Q_INVOKABLE void deleteLocalGallery(const QString& folderPath);

    // Utility
    static bool extractArchiveWithLibarchive(const QString& archivePath, const QString& destDir, QString* errorOut = nullptr);
    static bool naturalLess(const QString& a, const QString& b);
    static qint64 stableLocalGid(const QString& path);

signals:
    void groupsChanged();
    void filterChanged();
    void statsChanged();
    void toastMessage(const QString& msg);
    void galleryDownloadStateChanged(qint64 gid, bool completed);

private:
    struct PendingImageTask {
        qint64 gid = 0;
        int serialNo = 0;
        int priority = 4;
        QString href;
        QString directUrl;
        GallerySource source = GallerySource::EH;
        bool downloadOriginal = false;
    };

    void rebuildModels();
    void pumpQueue();
    void startNextGalleryResolve(qint64 gid);
    void executeImageTask(const PendingImageTask& task);
    void finishImageTask(qint64 gid, int serialNo, const QString& relPath, const QString& url, const QString& hash, bool ok);
    void writeGalleryMetadata(const DownloadedGalleryRow& row);
    void startArchivePipeline(const DownloadedArchiveRow& row);
    void downloadArchiveZip(const DownloadedArchiveRow& row, const QString& zipUrl);
    void refreshCoverCachesAsync();

    DatabaseManager* m_db = nullptr;
    SettingsManager* m_settings = nullptr;
    NetworkClient* m_net = nullptr;
    EHClient* m_eh = nullptr;
    XlecxClient* m_xlecx = nullptr;
    NHentaiClient* m_nh = nullptr;
    ArchiveBotClient* m_bot = nullptr;
    ReadProgressService* m_readProgress = nullptr;

    DownloadListModel m_galleryModel;
    DownloadListModel m_archiveModel;
    DownloadListModel m_localModel;

    QStringList m_galleryGroups;
    QStringList m_archiveGroups;
    QString m_selectedGroup;
    QString m_searchQuery;

    QHash<qint64, DownloadedGalleryRow> m_galleries;
    QHash<qint64, int> m_galleryDoneCounts;
    QHash<qint64, QString> m_galleryCoverPaths;
    QHash<qint64, DownloadedArchiveRow> m_archives;
    QHash<qint64, QString> m_archiveCoverPaths;
    QHash<qint64, int> m_archiveImageCounts;
    QList<DownloadDisplayItem> m_localGalleries;
    quint64 m_localScanGen = 0;
    quint64 m_coverRefreshGen = 0;

    QList<PendingImageTask> m_imageQueue;
    QSet<qint64> m_resolvingGalleries;
    QSet<qint64> m_pausedGids;
    QSet<qint64> m_pausedArchiveGids;
    QHash<qint64, QPointer<QNetworkReply>> m_activeArchiveReplies;
    QHash<qint64, int> m_activeImagesPerGid;
    int m_activeImageDownloads = 0;
    int m_activeArchiveDownloads = 0;
};

} // namespace acervo
