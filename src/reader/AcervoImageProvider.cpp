#include "AcervoImageProvider.h"
#include "ImageCacheManager.h"

#include <QImageReader>
#include <QPointer>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrent>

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

class AsyncImageResponse : public QQuickImageResponse {
public:
    AsyncImageResponse(ImageCacheManager* cache, const QString& id, const QSize& requestedSize) {
        const QUrl fakeUrl(QStringLiteral("acervo://") + id);
        const QString kind = fakeUrl.host();
        const QUrlQuery q(fakeUrl);

        if (kind == QLatin1String("file")) {
            const QString filePath = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("path"), QUrl::FullyEncoded).toUtf8());
            const QString split = q.queryItemValue(QStringLiteral("split"));
            QPointer<AsyncImageResponse> guard(this);
            (void)QtConcurrent::run([guard, filePath, split, requestedSize]() {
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
                QMetaObject::invokeMethod(guard, [guard, img]() {
                    if (!guard) return;
                    guard->m_image = img;
                    if (img.isNull()) guard->m_error = QStringLiteral("Falha ao decodificar imagem local");
                    emit guard->finished();
                }, Qt::QueuedConnection);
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
            m_error = QStringLiteral("URL de imagem inválida");
            QMetaObject::invokeMethod(this, &AsyncImageResponse::finished, Qt::QueuedConnection);
            return;
        }

        QPointer<AsyncImageResponse> guard(this);
        const QSize decodeSize = (isSprite || !split.isEmpty()) ? QSize() : requestedSize;
        QMetaObject::invokeMethod(
            cache,
            [cache, guard, netUrl, src, decodeSize, isSprite, sx, sy, sw, sh, split]() {
                if (!guard) return;
                cache->fetchImage(netUrl, src, [guard, isSprite, sx, sy, sw, sh, split](const QImage& img, const QString&) {
                    if (!guard) return;
                    if (img.isNull()) {
                        guard->m_error = QStringLiteral("Erro ao carregar imagem");
                        emit guard->finished();
                        return;
                    }
                    if (isSprite && sw > 0 && sh > 0) {
                        guard->m_image = img.copy(sx, sy, qMin(sw, img.width() - sx), qMin(sh, img.height() - sy));
                    } else {
                        guard->m_image = applySplitHalf(img, split);
                    }
                    emit guard->finished();
                }, decodeSize);
            },
            Qt::QueuedConnection);
    }

    QQuickTextureFactory* textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override { return m_error; }

private:
    QImage m_image;
    QString m_error;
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
