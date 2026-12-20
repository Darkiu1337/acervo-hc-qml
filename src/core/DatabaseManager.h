#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QVector>
#include <functional>
#include <mutex>
#include <optional>
#include <sqlite3.h>

namespace acervo {

struct LocalConfigRow {
    QString configKey;
    QString subConfigKey;
    QString value;
    QString utime;
};

struct HistoryRow {
    qint64 gid = 0;
    QString jsonBody;
    QString lastReadTime;
};

struct BlockRuleRow {
    int id = 0;
    QString groupId;
    int target = 0;    // 0 = gallery, 1 = comment
    int attribute = 0; // 0=title,10=tag,20=uploader,30=gid,100=userName,110=userId,120=score,130=content
    int pattern = 0;   // 0=equal,10=gt,20=gte,30=st,40=ste,50=like,60=notContain,70=regex
    QString expression;
};

struct TagTranslationRow {
    QString ns;
    QString key;
    QString translatedNamespace;
    QString tagName;
    QString fullTagName;
    QString intro;
    QString links;
};

struct DownloadedGalleryRow {
    qint64 gid = 0;
    QString token;
    QString title;
    QString category;
    int pageCount = 0;
    QString galleryUrl;
    QString oldVersionGalleryUrl;
    QString uploader;
    QString publishTime;
    int downloadStatusIndex = 0; // 0=paused, 1=downloading, 2=downloaded
    QString insertTime;
    bool downloadOriginalImage = false;
    int priority = 4;
    int sortOrder = 0;
    QString groupName;
    QString tags;
    QString tagRefreshTime;
    QString sanitizedTitle;
};

struct DownloadedImageRow {
    qint64 gid = 0;
    QString url;
    QString originalImageUrl;
    int serialNo = 0;
    QString path; // relative to dataDir
    QString imageHash;
    int downloadStatusIndex = 0; // 0=paused, 1=downloading, 2=downloaded
};

struct DownloadedArchiveRow {
    qint64 gid = 0;
    QString token;
    QString title;
    QString category;
    int pageCount = 0;
    QString galleryUrl;
    QString coverUrl;
    QString uploader;
    qint64 size = 0;
    QString publishTime;
    int archiveStatusIndex = 0;
    QString archivePageUrl;
    QString downloadPageUrl;
    QString downloadUrl;
    bool isOriginal = true;
    QString insertTime;
    int sortOrder = 0;
    QString groupName;
    QString tags;
    QString tagRefreshTime;
    int parseSource = 0; // 0=official, 1=bot
    QString sanitizedTitle;
};

struct HttpCacheRow {
    QString cacheKey;
    QString url;
    qint64 expireEpochMs = 0;
    QByteArray content;
    QByteArray headers;
};

class DatabaseManager : public QObject {
    Q_OBJECT
public:
    explicit DatabaseManager(QObject* parent = nullptr);
    ~DatabaseManager() override;

    bool open(const QString& dbPath);
    void close();
    bool isOpen() const {
        std::lock_guard lock(m_mutex);
        return m_db != nullptr;
    }

    // Non-destructive import from legacy Flutter acervo_hc.gs JSON store if keys are absent.
    void importLegacyGetStorageIfNeeded(const QString& gsPath);

    // local_config KV store
    std::optional<QString> getConfig(const QString& configKey, const QString& subConfigKey = QString()) const;
    std::optional<LocalConfigRow> getConfigRow(const QString& configKey, const QString& subConfigKey = QString()) const;
    QList<LocalConfigRow> getConfigsByKey(const QString& configKey) const;
    QList<LocalConfigRow> getAllConfigs() const;
    bool setConfig(const QString& configKey, const QString& value, const QString& subConfigKey = QString(), bool emitSignal = true);
    bool deleteConfig(const QString& configKey, const QString& subConfigKey = QString(), bool emitSignal = true);

    // gallery_history_v2
    bool upsertHistory(qint64 gid, const QString& jsonBody, const QString& lastReadTime);
    QList<HistoryRow> getHistoryPage(int offset, int limit) const;
    QList<HistoryRow> getLatestHistory(int limit = 10000) const;
    int countHistory() const;
    bool deleteHistory(qint64 gid);
    bool clearHistory();

    // block_rule
    QList<BlockRuleRow> getAllBlockRules() const;
    int insertBlockRule(const BlockRuleRow& rule);
    bool deleteBlockRuleGroup(const QString& groupId);
    bool deleteBlockRule(int id);
    bool clearBlockRules();

    // tag & tag_count
    bool replaceAllTags(const QList<TagTranslationRow>& rows);
    QHash<QString, TagTranslationRow> lookupTags(const QList<QPair<QString, QString>>& nsKeys) const;
    QList<TagTranslationRow> searchTags(const QString& query, int limit = 30, const QString& nsFilter = QString()) const;
    int countTags() const;

    bool replaceAllTagCounts(const QList<QPair<QString, int>>& rows);
    QHash<QString, int> lookupTagCounts(const QStringList& nsWithKeys) const;
    QList<QPair<QString, int>> searchTagCounts(const QString& query, int limit = 30, const QString& nsFilter = QString()) const;
    int countTagCounts() const;

    // dio_cache (HTTP GET cache)
    std::optional<HttpCacheRow> getHttpCache(const QString& cacheKey) const;
    bool putHttpCache(const HttpCacheRow& row);
    bool deleteHttpCacheByUrlPrefix(const QString& prefix);
    bool pruneExpiredHttpCache();
    bool clearHttpCache();

    // gallery_downloaded_v2 & image & gallery_group
    QList<DownloadedGalleryRow> getAllDownloadedGalleries() const;
    std::optional<DownloadedGalleryRow> getDownloadedGallery(qint64 gid) const;
    bool upsertDownloadedGallery(const DownloadedGalleryRow& row);
    bool updateDownloadedGalleryStatus(qint64 gid, int statusIndex);
    bool updateDownloadedGalleryGroup(qint64 gid, const QString& groupName);
    bool updateDownloadedGalleryPriority(qint64 gid, int priority);
    bool deleteDownloadedGallery(qint64 gid);

    QList<DownloadedImageRow> getGalleryImages(qint64 gid) const;
    int countDownloadedImages(qint64 gid) const;
    QHash<qint64, int> countAllDownloadedImages() const;
    bool upsertDownloadedImage(const DownloadedImageRow& row);
    bool deleteGalleryImages(qint64 gid);

    QStringList getGalleryGroups() const;
    bool ensureGalleryGroup(const QString& groupName);
    bool renameGalleryGroup(const QString& oldName, const QString& newName);
    bool deleteGalleryGroup(const QString& groupName);

    // archive_downloaded_v2 & archive_group
    QList<DownloadedArchiveRow> getAllDownloadedArchives() const;
    std::optional<DownloadedArchiveRow> getDownloadedArchive(qint64 gid) const;
    bool upsertDownloadedArchive(const DownloadedArchiveRow& row);
    bool updateDownloadedArchiveStatus(qint64 gid, int statusIndex);
    bool updateDownloadedArchiveGroup(qint64 gid, const QString& groupName);
    bool deleteDownloadedArchive(qint64 gid);
    QStringList getArchiveGroups() const;
    bool ensureArchiveGroup(const QString& groupName);

signals:
    void configMutated(const QString& configKey, const QString& subConfigKey);

private:
    bool execSql(const char* sql);
    bool ensureSchema();
    bool tableHasColumn(const char* table, const char* col) const;
    void detectColumnConventions();

    mutable std::recursive_mutex m_mutex;
    sqlite3* m_db = nullptr;

    // Auto-detected Flutter (Drift) camelCase vs QML snake_case column conventions
    bool m_historyCamel = false;
    bool m_tagCamel = false;
    bool m_tagCountCamel = false;
    bool m_cacheCamel = false;
    bool m_imageCamel = false;
    bool m_galleryGroupCamel = false;
    bool m_archiveGroupCamel = false;
};

} // namespace acervo
