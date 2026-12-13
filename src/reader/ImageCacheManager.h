#pragma once

#include "../models/GalleryTypes.h"
#include <QCache>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QString>
#include <functional>

namespace acervo {

class NetworkClient;

class ImageCacheManager : public QObject {
    Q_OBJECT
public:
    explicit ImageCacheManager(NetworkClient* net, QObject* parent = nullptr);

    static QString normalizeImageUrl(const QString& url);
    QString diskPathForUrl(const QString& url) const;
    bool isCachedOnDisk(const QString& url) const;

    // Decodes image off-thread and caches QImage in memory LRU (256 MB)
    void fetchImage(const QString& url, GallerySource source,
                    std::function<void(const QImage& img, const QString& diskPath)> cb,
                    const QSize& targetSize = QSize());

    // Ensures image bytes are saved on disk cache and returns local file path
    void fetchToDisk(const QString& url, GallerySource source,
                     std::function<void(bool ok, const QString& diskPath, const QString& error)> cb);

    void evictUrl(const QString& url);
    Q_INVOKABLE void clearDiskCache();
    Q_INVOKABLE qint64 diskCacheBytes() const;

private:
    NetworkClient* m_net = nullptr;
    mutable QMutex m_memMutex;
    QCache<QString, QImage> m_memCache; // cost in KB, max 256*1024 KB
    QHash<QString, QList<std::function<void(bool, const QString&, const QString&)>>> m_inflight;
};

} // namespace acervo
