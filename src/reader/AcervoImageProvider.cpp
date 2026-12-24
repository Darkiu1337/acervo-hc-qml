#include "AcervoImageProvider.h"
#include "ImageCacheManager.h"

#include <QCoreApplication>
#include <QImageReader>
#include <QMutex>
#include <QPointer>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrent>
#include <memory>

namespace acervo {

namespace {

GallerySource parseSrc(const QString& s) {
    if (s == QLatin1String("xlecx")) return GallerySource::Xlecx;
    if (s == QLatin1String("nhentai")) return GallerySource::NHentai;
    return GallerySource::EH;
}

QImage applySplitHalf(const QImage& img, const QString& splitHalf) {
    if (img.isNull() || splitHalf.isEmpty()) return img;
    const int halfW = img.width() / 2;
    if (halfW <= 0) return img;
    if (splitHalf == QLatin1String("left")) {
        return img.copy(0, 0, halfW, img.height());
    }
    if (splitHalf == QLatin1String("right")) {
        return img.copy(halfW, 0, img.width() - halfW, img.height());
    }
    return img;
}

QImage transformDecodedImage(const QImage& img, bool isSprite, int sx, int sy, int sw, int sh,
                             const QString& split, QString& errOut) {
    if (img.isNull()) {
        errOut = QStringLiteral("Erro ao carregar imagem");
        return {};
    }
    if (isSprite && sw > 0 && sh > 0) {
        if (sx >= 0 && sy >= 0 && sx < img.width() && sy < img.height()) {
            QImage cropped = img.copy(sx, sy, qMin(sw, img.width() - sx), qMin(sh, img.height() - sy));
            if (!cropped.isNull()) return cropped;
        }
        errOut = QStringLiteral("Recorte de sprite fora dos limites");
        return {};
    }
    return applySplitHalf(img, split);
}

class AsyncImageResponse : public QQuickImageResponse {
public:
    struct SharedState {
        QMutex mutex;
        AsyncImageResponse* owner = nullptr;
        bool cancelled = false;
        bool finished = false;
        QImage image;
        QString error;
    };

    AsyncImageResponse(ImageCacheManager* cache, const QString& id, const QSize& requestedSize)
        : m_state(std::make_shared<SharedState>()) {
        m_state->owner = this;

        const QUrl fakeUrl(QStringLiteral("acervo://") + id);
        const QString kind = fakeUrl.host();
        const QUrlQuery q(fakeUrl);

        if (kind == QLatin1String("file")) {
            const QString filePath = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("path"), QUrl::FullyEncoded).toUtf8());
            const QString split = q.queryItemValue(QStringLiteral("split"));
            auto state = m_state;
            (void)QtConcurrent::run([state, filePath, split, requestedSize]() {
                {
                    QMutexLocker lock(&state->mutex);
                    if (state->cancelled || !state->owner) return;
                }
                QImageReader reader(filePath);
                reader.setDecideFormatFromContent(true);
                reader.setAutoTransform(true);
                if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0 && split.isEmpty()) {
                    const QSize orig = reader.size();
                    if (orig.isValid() && orig.width() > requestedSize.width() * 2) {
                        reader.setScaledSize(orig.scaled(requestedSize, Qt::KeepAspectRatio));
                    }
                }
                QImage img = applySplitHalf(reader.read(), split);
                completeShared(state, std::move(img), img.isNull() ? QStringLiteral("Falha ao decodificar imagem local") : QString());
            });
            return;
        }

        const QString netUrl = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("url"), QUrl::FullyEncoded).toUtf8());
        const GallerySource src = parseSrc(q.queryItemValue(QStringLiteral("src")));
        const QString split = q.queryItemValue(QStringLiteral("split"));
        const bool isSprite = (kind == QLatin1String("sprite"));
        const int sx = q.queryItemValue(QStringLiteral("x")).toInt();
        const int sy = q.queryItemValue(QStringLiteral("y")).toInt();
        const int sw = q.queryItemValue(QStringLiteral("w")).toInt();
        const int sh = q.queryItemValue(QStringLiteral("h")).toInt();

        if (!cache || netUrl.isEmpty()) {
            m_state->error = QStringLiteral("URL de imagem inválida");
            m_state->finished = true;
            QMetaObject::invokeMethod(this, &AsyncImageResponse::finished, Qt::QueuedConnection);
            return;
        }

        auto state = m_state;
        QPointer<ImageCacheManager> cacheGuard(cache);
        const QSize decodeSize = (isSprite || !split.isEmpty()) ? QSize() : requestedSize;

        // Fast-path: memory cache hit handled off the GUI thread (never bouncing full sprite sheets onto GUI thread)
        const QImage cached = cache->cachedImage(netUrl, decodeSize);
        if (!cached.isNull()) {
            auto deliverCached = [state, cached, isSprite, sx, sy, sw, sh, split]() {
                {
                    QMutexLocker lock(&state->mutex);
                    if (state->cancelled || !state->owner) return;
                }
                QString err;
                QImage finalImg = transformDecodedImage(cached, isSprite, sx, sy, sw, sh, split, err);
                completeShared(state, std::move(finalImg), err);
            };
            const bool onGuiThread = QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
            if ((isSprite || !split.isEmpty()) && onGuiThread) {
                (void)QtConcurrent::run(std::move(deliverCached));
            } else {
                deliverCached();
            }
            return;
        }

        QMetaObject::invokeMethod(
            cache,
            [cacheGuard, state, netUrl, src, decodeSize, isSprite, sx, sy, sw, sh, split]() {
                {
                    QMutexLocker lock(&state->mutex);
                    if (state->cancelled || !state->owner) return;
                }
                if (!cacheGuard) {
                    completeShared(state, QImage(), QStringLiteral("Cache indisponível"));
                    return;
                }
                // Callback runs inside the decode worker thread, keeping sprite img.copy() & applySplitHalf() off main thread
                cacheGuard->fetchImageOffThread(netUrl, src, [state, isSprite, sx, sy, sw, sh, split](const QImage& img, const QString&) {
                    {
                        QMutexLocker lock(&state->mutex);
                        if (state->cancelled || !state->owner) return;
                    }
                    QString err;
                    QImage finalImg = transformDecodedImage(img, isSprite, sx, sy, sw, sh, split, err);
                    completeShared(state, std::move(finalImg), err);
                }, decodeSize);
            },
            Qt::QueuedConnection);
    }

    ~AsyncImageResponse() override {
        QMutexLocker lock(&m_state->mutex);
        m_state->cancelled = true;
        m_state->finished = true;
        m_state->owner = nullptr;
    }

    void cancel() override {
        // Qt Quick requires finished() to still be emitted after cancel(), otherwise
        // QQuickPixmapReader leaks the pending job slot and eventually stalls all image loading.
        bool shouldEmit = false;
        {
            QMutexLocker lock(&m_state->mutex);
            m_state->cancelled = true;
            if (!m_state->finished && m_state->owner == this) {
                m_state->finished = true;
                shouldEmit = true;
            }
        }
        if (shouldEmit) {
            emit finished();
        }
    }

    QQuickTextureFactory* textureFactory() const override {
        QMutexLocker lock(&m_state->mutex);
        return QQuickTextureFactory::textureFactoryForImage(m_state->image);
    }

    QString errorString() const override {
        QMutexLocker lock(&m_state->mutex);
        return m_state->error;
    }

private:
    static void completeShared(const std::shared_ptr<SharedState>& state, QImage img, const QString& err) {
        QMutexLocker lock(&state->mutex);
        if (state->cancelled || state->finished || !state->owner) return;
        state->finished = true;
        state->image = std::move(img);
        state->error = err;
        AsyncImageResponse* target = state->owner;
        // Signal queued to target's thread while lock prevents concurrent ~AsyncImageResponse from completing
        QMetaObject::invokeMethod(target, &AsyncImageResponse::finished, Qt::QueuedConnection);
    }

    std::shared_ptr<SharedState> m_state;
};

} // namespace

AcervoImageProvider::AcervoImageProvider(ImageCacheManager* cache) : m_cache(cache) {}

QQuickImageResponse* AcervoImageProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    return new AsyncImageResponse(m_cache, id, requestedSize);
}

QString AcervoImageProvider::makeNetUrl(const QString& url, const QString& source) {
    if (url.isEmpty()) return {};
    if (url.startsWith(QStringLiteral("image://"))) return url;
    if (url.startsWith(QLatin1Char('/'))) return makeFileUrl(url);
    return QStringLiteral("image://acervo/net?url=")
        + QString::fromLatin1(QUrl::toPercentEncoding(url))
        + QStringLiteral("&src=") + source;
}

QString AcervoImageProvider::makeSpriteUrl(const QString& url, const QString& source, int x, int y, int w, int h) {
    if (url.isEmpty()) return {};
    return QStringLiteral("image://acervo/sprite?url=")
        + QString::fromLatin1(QUrl::toPercentEncoding(url))
        + QStringLiteral("&src=") + source
        + QStringLiteral("&x=") + QString::number(x)
        + QStringLiteral("&y=") + QString::number(y)
        + QStringLiteral("&w=") + QString::number(w)
        + QStringLiteral("&h=") + QString::number(h);
}

QString AcervoImageProvider::makeFileUrl(const QString& filePath, const QString& splitHalf) {
    if (filePath.isEmpty()) return {};
    QString u = QStringLiteral("image://acervo/file?path=")
        + QString::fromLatin1(QUrl::toPercentEncoding(filePath));
    if (!splitHalf.isEmpty()) u += QStringLiteral("&split=") + splitHalf;
    return u;
}

} // namespace acervo
