#pragma once

#include "../models/GalleryTypes.h"
#include "GalleryIdentityMatcher.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

namespace acervo {

class DatabaseManager;
class ImageCacheManager;

class AlreadyReadService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
public:
    explicit AlreadyReadService(DatabaseManager* db, QObject* parent = nullptr);

    void load();
    void setImageCache(ImageCacheManager* cache) { m_imageCache = cache; }

    int count() const { return static_cast<int>(m_entries.size()); }
    const QList<Gallery>& entries() const { return m_entries; }

    bool isAlreadyRead(const Gallery& g) const;
    bool isDirectlyRead(qint64 gid) const;
    qint64 matchedSourceGid(qint64 gid) const;

    void markAsRead(const Gallery& g);
    void unmarkAsRead(qint64 gid);
    bool toggleRead(const Gallery& g);
    void clearAll();

    // Tier 2 background visual deduplication for candidate cards
    void scheduleVisualCheck(const QList<Gallery>& candidates);

    // Sync integration
    QJsonArray exportJson() const;
    void replaceFromSync(const QList<Gallery>& merged);

signals:
    void changed();
    void crossMatchedGidFound(qint64 candidateGid, qint64 sourceGid);
    void entryRemovedForSync(qint64 gid);

private:
    void rebuildIndex();
    void indexSingleEntry(const Gallery& g, int index);
    void save();
    void scheduleBackfill();

    DatabaseManager* m_db = nullptr;
    ImageCacheManager* m_imageCache = nullptr;

    QList<Gallery> m_entries;
    QHash<qint64, int> m_gidToIndex;
    QHash<qint64, GalleryIdentity> m_identities;
    QHash<QString, QList<qint64>> m_titleIndex;   // comparable -> list of stored gids
    QHash<QString, QList<qint64>> m_creatorIndex; // folded creator -> list of stored gids
    mutable QHash<qint64, qint64> m_crossMatchedToSource;
    QHash<qint64, int> m_visuallyCheckedEpoch;
    int m_hashEpoch = 0;
    int m_activeVisualJobs = 0;
    QTimer m_saveDebounce;
};

} // namespace acervo
