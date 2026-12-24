#pragma once

#include "../models/GalleryTypes.h"
#include <QCache>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <atomic>
#include <functional>

namespace acervo {

class NetworkClient;

class ImageCacheManager : public QObject {
    Q_OBJECT
public:
    explicit ImageCacheManager(NetworkClient* net, QObject* parent = nullptr);
    ~ImageCacheManager() override;

    static QString normalizeImageUrl(const QString& url);
    QString diskPathForUrl(const QString& url) const;
    bool isCachedOnDisk(const QString& url) const;

    // Thread-safe memory-cache lookup (safe to call from image provider / worker threads)
    QImage cachedImage(const QString& url, const QSize& targetSize = QSize()) const;

    // Decodes image off-thread and caches QImage in memory LRU (256 MB), delivering cb on GUI thread
    void fetchImage(const QString& url, GallerySource source,
                    std::function<void(const QImage& img, const QString& diskPath)> cb,
                    const QSize& targetSize = QSize());

    // Decodes image off-thread and delivers cb directly on the decode worker thread (avoids GUI bounce)
    void fetchImageOffThread(const QString& url, GallerySource source,
                             std::function<void(const QImage& img, const QString& diskPath)> cb,
                             const QSize& targetSize = QSize());

    // Ensures image bytes are saved on disk cache and returns local file path
    void fetchToDisk(const QString& url, GallerySource source,
                     std::function<void(bool ok, const QString& diskPath, const QString& error)> cb);

    void evictUrl(const QString& url);
    Q_INVOKABLE void clearDiskCache();
    Q_INVOKABLE qint64 diskCacheBytes() const;
    qint64 cachedDiskCacheBytes() const { return m_cachedDiskBytes.load(); }
    void refreshDiskCacheBytesAsync();
    void pruneDiskCacheAsync(qint64 maxBytes = 512LL * 1024 * 1024);

signals:
    void diskCacheChanged();

private:
    struct DecodeWaiter {
        std::function<void(const QImage&, const QString&)> cb;
        bool offThread = false;
    };

    void fetchImageInternal(const QString& url, GallerySource source,
                            std::function<void(const QImage& img, const QString& diskPath)> cb,
                            const QSize& targetSize, bool offThread);

    NetworkClient* m_net = nullptr;
    mutable QMutex m_memMutex;
    QCache<QString, QImage> m_memCache; // cost in KB, max 256*1024 KB
    QHash<QString, QSet<QString>> m_memKeysByNorm;
    QHash<QString, QList<std::function<void(bool, const QString&, const QString&)>>> m_inflight;
    QMutex m_decodeMutex;
    QHash<QString, QList<DecodeWaiter>> m_inflightDecodes;
    mutable std::atomic<qint64> m_cachedDiskBytes{0};
    std::atomic<bool> m_shuttingDown{false};
};

} // namespace acervo
