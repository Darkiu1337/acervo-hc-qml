#include "ImageCacheManager.h"
#include "../core/AppPaths.h"
#include "../network/NetworkClient.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#include <QtConcurrent>
#include <algorithm>

namespace acervo {

ImageCacheManager::ImageCacheManager(NetworkClient* net, QObject* parent)
    : QObject(parent), m_net(net) {
    m_memCache.setMaxCost(256 * 1024); // 256 MB decoded image budget
}

ImageCacheManager::~ImageCacheManager() {
    m_shuttingDown.store(true);
}

QString ImageCacheManager::normalizeImageUrl(const QString& url) {
    QString u = url.trimmed();
    // EH and EX share thumbnails/covers on ehgt.org
    u.replace(QStringLiteral("://s.exhentai.org/"), QStringLiteral("://ehgt.org/"));
    return u;
}

QString ImageCacheManager::diskPathForUrl(const QString& url) const {
    const QString norm = normalizeImageUrl(url);
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(norm.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString sub = hash.left(2);
    return QDir(AppPaths::instance().imageCacheDir()).filePath(sub + QLatin1Char('/') + hash + QStringLiteral(".img"));
}

bool ImageCacheManager::isCachedOnDisk(const QString& url) const {
    const QFileInfo fi(diskPathForUrl(url));
    return fi.exists() && fi.size() > 64;
}

void ImageCacheManager::fetchToDisk(const QString& url, GallerySource source,
                                    std::function<void(bool, const QString&, const QString&)> cb) {
    if (url.isEmpty() || m_shuttingDown.load()) {
        if (cb) cb(false, {}, QStringLiteral("URL vazia"));
        return;
    }

    const QString norm = normalizeImageUrl(url);
    const QString dest = diskPathForUrl(norm);
    const QFileInfo destInfo(dest);
    if (destInfo.exists() && destInfo.size() > 64) {
        if (cb) cb(true, dest, {});
        return;
    }

    if (m_inflight.contains(norm)) {
        m_inflight[norm].append(std::move(cb));
        return;
    }
    m_inflight.insert(norm, {std::move(cb)});

    RequestOptions opts;
    opts.timeoutMs = 45000;
    if (source == GallerySource::EH || norm.contains(QStringLiteral("hentai.org")) || norm.contains(QStringLiteral("hath.network"))) {
        opts.useEhCookies = true;
        opts.allowDomainFronting = norm.contains(QStringLiteral("e-hentai.org")) || norm.contains(QStringLiteral("exhentai.org"));
    } else if (source == GallerySource::Xlecx || norm.contains(QStringLiteral("xlecx.one"))) {
        opts.useXlecxCookies = true;
        opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://xlecx.one/"));
    } else if (source == GallerySource::NHentai || norm.contains(QStringLiteral("nhentai.net"))) {
        opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://nhentai.net/"));
        opts.headers.insert(QStringLiteral("Accept"), QStringLiteral("image/avif,image/webp,image/apng,image/*,*/*;q=0.8"));
    }

    QPointer<ImageCacheManager> self(this);
    m_net->downloadToFile(QUrl(norm), dest, opts, nullptr,
                          [self, norm, dest](bool ok, int, const QString& err) {
                              if (!self) return;
                              const auto waiters = self->m_inflight.take(norm);
                              for (const auto& fn : waiters) {
                                  if (fn) fn(ok, ok ? dest : QString(), err);
                              }
                          });
}

QImage ImageCacheManager::cachedImage(const QString& url, const QSize& targetSize) const {
    if (url.isEmpty() || m_shuttingDown.load()) return {};
    const QString norm = normalizeImageUrl(url);
    const QString memKey = targetSize.isValid()
                               ? QStringLiteral("%1@%2x%3").arg(norm).arg(targetSize.width()).arg(targetSize.height())
                               : norm;
    QMutexLocker lock(&m_memMutex);
    if (QImage* hit = m_memCache.object(memKey)) {
        return *hit;
    }
    return {};
}

void ImageCacheManager::fetchImage(const QString& url, GallerySource source,
                                   std::function<void(const QImage&, const QString&)> cb,
                                   const QSize& targetSize) {
    fetchImageInternal(url, source, std::move(cb), targetSize, false);
}

void ImageCacheManager::fetchImageOffThread(const QString& url, GallerySource source,
                                            std::function<void(const QImage&, const QString&)> cb,
                                            const QSize& targetSize) {
    fetchImageInternal(url, source, std::move(cb), targetSize, true);
}

void ImageCacheManager::fetchImageInternal(const QString& url, GallerySource source,
                                           std::function<void(const QImage&, const QString&)> cb,
                                           const QSize& targetSize, bool offThread) {
    if (url.isEmpty() || m_shuttingDown.load()) {
        if (cb) cb(QImage(), {});
        return;
    }

    const QString norm = normalizeImageUrl(url);
    const QString memKey = targetSize.isValid()
                               ? QStringLiteral("%1@%2x%3").arg(norm).arg(targetSize.width()).arg(targetSize.height())
                               : norm;

    {
        QMutexLocker lock(&m_memMutex);
        if (QImage* hit = m_memCache.object(memKey)) {
            QImage copy = *hit;
            lock.unlock();
            if (cb) {
                if (offThread && QThread::currentThread() == thread()) {
                    (void)QtConcurrent::run([cb = std::move(cb), copy = std::move(copy)]() {
                        cb(copy, QString());
                    });
                } else {
                    cb(copy, QString());
                }
            }
            return;
        }
    }

    // Coalesce concurrent decode requests for the same memKey (e.g. 20-40 sprites on one EH sheet)
    {
        QMutexLocker dlock(&m_decodeMutex);
        if (m_inflightDecodes.contains(memKey)) {
            m_inflightDecodes[memKey].append({std::move(cb), offThread});
            return;
        }
        m_inflightDecodes.insert(memKey, {{std::move(cb), offThread}});
    }

    QPointer<ImageCacheManager> self(this);
    fetchToDisk(norm, source, [self, norm, memKey, targetSize](bool ok, const QString& path, const QString&) {
        if (!self || self->m_shuttingDown.load()) return;
        if (!ok || path.isEmpty()) {
            QList<DecodeWaiter> waiters;
            {
                QMutexLocker dlock(&self->m_decodeMutex);
                waiters = self->m_inflightDecodes.take(memKey);
            }
            for (const auto& w : waiters) {
                if (w.cb) w.cb(QImage(), {});
            }
            return;
        }
        (void)QtConcurrent::run([self, norm, memKey, path, targetSize]() {
            if (!self || self->m_shuttingDown.load()) return;
            QImageReader reader(path);
            reader.setDecideFormatFromContent(true);
            reader.setAutoTransform(true);
            if (targetSize.isValid() && targetSize.width() > 0 && targetSize.height() > 0) {
                const QSize orig = reader.size();
                if (orig.isValid() && (orig.width() > targetSize.width() * 2 || orig.height() > targetSize.height() * 2)) {
                    reader.setScaledSize(orig.scaled(targetSize, Qt::KeepAspectRatio));
                }
            }
            QImage img = reader.read();
            if (img.isNull()) {
                // Evict corrupt/truncated disk file so future retries re-download cleanly
                QFile::remove(path);
            } else {
                const int kb = qMax(1, static_cast<int>(img.sizeInBytes() / 1024));
                QMutexLocker lock(&self->m_memMutex);
                self->m_memCache.insert(memKey, new QImage(img), kb);
                self->m_memKeysByNorm[norm].insert(memKey);
            }

            QList<DecodeWaiter> waiters;
            {
                QMutexLocker dlock(&self->m_decodeMutex);
                waiters = self->m_inflightDecodes.take(memKey);
            }

            QList<std::function<void(const QImage&, const QString&)>> guiWaiters;
            for (const auto& w : waiters) {
                if (!w.cb) continue;
                if (w.offThread) {
                    // Deliver directly on decode worker thread (e.g. sprite crop / split half)
                    w.cb(img, path);
                } else {
                    guiWaiters.append(w.cb);
                }
            }

            if (!guiWaiters.isEmpty() && self && !self->m_shuttingDown.load()) {
                QMetaObject::invokeMethod(self, [self, guiWaiters = std::move(guiWaiters), img, path]() {
                    if (!self || self->m_shuttingDown.load()) return;
                    for (const auto& fn : guiWaiters) {
                        if (fn) fn(img, path);
                    }
                }, Qt::QueuedConnection);
            }
        });
    });
}

void ImageCacheManager::evictUrl(const QString& url) {
    const QString norm = normalizeImageUrl(url);
    QFile::remove(diskPathForUrl(norm));
    QMutexLocker lock(&m_memMutex);
    m_memCache.remove(norm);
    const QSet<QString> keys = m_memKeysByNorm.take(norm);
    for (const QString& k : keys) {
        m_memCache.remove(k);
    }
}

void ImageCacheManager::clearDiskCache() {
    {
        QMutexLocker lock(&m_memMutex);
        m_memCache.clear();
        m_memKeysByNorm.clear();
    }
    const QString cacheDir = AppPaths::instance().imageCacheDir();
    m_cachedDiskBytes.store(0);
    emit diskCacheChanged();
    QPointer<ImageCacheManager> self(this);
    (void)QtConcurrent::run([self, cacheDir]() {
        QDir root(cacheDir);
        if (root.exists()) {
            for (const QFileInfo& sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                QDir sd(sub.absoluteFilePath());
                for (const QFileInfo& fi : sd.entryInfoList(QDir::Files)) {
                    if (!fi.fileName().endsWith(QStringLiteral(".part"))) {
                        QFile::remove(fi.absoluteFilePath());
                    }
                }
            }
        }
        if (self) {
            self->refreshDiskCacheBytesAsync();
        }
    });
}

qint64 ImageCacheManager::diskCacheBytes() const {
    qint64 total = 0;
    QDir root(AppPaths::instance().imageCacheDir());
    for (const QFileInfo& sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir sd(sub.absoluteFilePath());
        for (const QFileInfo& fi : sd.entryInfoList(QDir::Files)) total += fi.size();
    }
    m_cachedDiskBytes.store(total);
    return total;
}

void ImageCacheManager::refreshDiskCacheBytesAsync() {
    const QString cacheDir = AppPaths::instance().imageCacheDir();
    QPointer<ImageCacheManager> self(this);
    (void)QtConcurrent::run([self, cacheDir]() {
        qint64 total = 0;
        QDir root(cacheDir);
        for (const QFileInfo& sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QDir sd(sub.absoluteFilePath());
            for (const QFileInfo& fi : sd.entryInfoList(QDir::Files)) total += fi.size();
        }
        if (self) {
            self->m_cachedDiskBytes.store(total);
            QMetaObject::invokeMethod(self, &ImageCacheManager::diskCacheChanged, Qt::QueuedConnection);
        }
    });
}

void ImageCacheManager::pruneDiskCacheAsync(qint64 maxBytes) {
    const QString cacheDir = AppPaths::instance().imageCacheDir();
    QPointer<ImageCacheManager> self(this);
    (void)QtConcurrent::run([self, cacheDir, maxBytes]() {
        struct Entry {
            QString path;
            qint64 size;
            qint64 mtime;
        };
        QList<Entry> entries;
        qint64 total = 0;
        QDir root(cacheDir);
        for (const QFileInfo& sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QDir sd(sub.absoluteFilePath());
            for (const QFileInfo& fi : sd.entryInfoList(QDir::Files)) {
                if (fi.fileName().endsWith(QStringLiteral(".part"))) continue;
                entries.append({fi.absoluteFilePath(), fi.size(), fi.lastModified().toMSecsSinceEpoch()});
                total += fi.size();
            }
        }
        if (total <= maxBytes) {
            if (self) {
                self->m_cachedDiskBytes.store(total);
                QMetaObject::invokeMethod(self, &ImageCacheManager::diskCacheChanged, Qt::QueuedConnection);
            }
            return;
        }
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            return a.mtime < b.mtime;
        });
        const qint64 target = maxBytes * 8 / 10;
        for (const auto& e : entries) {
            if (total <= target) break;
            if (QFile::remove(e.path)) total -= e.size;
        }
        if (self) {
            self->m_cachedDiskBytes.store(total);
            QMetaObject::invokeMethod(self, &ImageCacheManager::diskCacheChanged, Qt::QueuedConnection);
        }
    });
}

} // namespace acervo
