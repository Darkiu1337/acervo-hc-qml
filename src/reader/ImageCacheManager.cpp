#include "ImageCacheManager.h"
#include "../core/AppPaths.h"
#include "../network/NetworkClient.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QtConcurrent>

namespace acervo {

ImageCacheManager::ImageCacheManager(NetworkClient* net, QObject* parent)
    : QObject(parent), m_net(net) {
    m_memCache.setMaxCost(256 * 1024); // 256 MB decoded image budget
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
    const QString p = diskPathForUrl(url);
    return QFile::exists(p) && QFileInfo(p).size() > 64;
}

void ImageCacheManager::fetchToDisk(const QString& url, GallerySource source,
                                    std::function<void(bool, const QString&, const QString&)> cb) {
    if (url.isEmpty()) {
        if (cb) cb(false, {}, QStringLiteral("URL vazia"));
        return;
    }

    const QString norm = normalizeImageUrl(url);
    const QString dest = diskPathForUrl(norm);
    if (QFile::exists(dest) && QFileInfo(dest).size() > 64) {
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

    m_net->downloadToFile(QUrl(norm), dest, opts, nullptr,
                          [this, norm, dest](bool ok, int, const QString& err) {
                              const auto waiters = m_inflight.take(norm);
                              for (const auto& fn : waiters) {
                                  if (fn) fn(ok, ok ? dest : QString(), err);
                              }
                          });
}

void ImageCacheManager::fetchImage(const QString& url, GallerySource source,
                                   std::function<void(const QImage&, const QString&)> cb,
                                   const QSize& targetSize) {
    if (url.isEmpty()) {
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
            if (cb) cb(copy, diskPathForUrl(norm));
            return;
        }
    }

    fetchToDisk(norm, source, [this, memKey, targetSize, cb = std::move(cb)](bool ok, const QString& path, const QString&) mutable {
        if (!ok || path.isEmpty()) {
            if (cb) cb(QImage(), {});
            return;
        }
        (void)QtConcurrent::run([this, memKey, path, targetSize, cb = std::move(cb)]() mutable {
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
            if (!img.isNull()) {
                const int kb = qMax(1, static_cast<int>(img.sizeInBytes() / 1024));
                QMutexLocker lock(&m_memMutex);
                m_memCache.insert(memKey, new QImage(img), kb);
            }
            QMetaObject::invokeMethod(this, [cb = std::move(cb), img, path]() {
                if (cb) cb(img, path);
            }, Qt::QueuedConnection);
        });
    });
}

void ImageCacheManager::evictUrl(const QString& url) {
    const QString norm = normalizeImageUrl(url);
    QFile::remove(diskPathForUrl(norm));
    QMutexLocker lock(&m_memMutex);
    m_memCache.remove(norm);
}

void ImageCacheManager::clearDiskCache() {
    {
        QMutexLocker lock(&m_memMutex);
        m_memCache.clear();
    }
    QDir dir(AppPaths::instance().imageCacheDir());
    if (dir.exists()) {
        dir.removeRecursively();
        QDir().mkpath(AppPaths::instance().imageCacheDir());
    }
}

qint64 ImageCacheManager::diskCacheBytes() const {
    qint64 total = 0;
    QDir root(AppPaths::instance().imageCacheDir());
    for (const QFileInfo& sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir sd(sub.absoluteFilePath());
        for (const QFileInfo& fi : sd.entryInfoList(QDir::Files)) total += fi.size();
    }
    return total;
}

} // namespace acervo
