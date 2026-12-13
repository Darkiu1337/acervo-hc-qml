#pragma once

#include <QImage>
#include <QQuickAsyncImageProvider>
#include <QString>

namespace acervo {

class ImageCacheManager;

class AcervoImageProvider : public QQuickAsyncImageProvider {
public:
    explicit AcervoImageProvider(ImageCacheManager* cache);

    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

    static QString makeNetUrl(const QString& url, const QString& source);
    static QString makeSpriteUrl(const QString& url, const QString& source, int x, int y, int w, int h);
    static QString makeFileUrl(const QString& filePath, const QString& splitHalf = QString());

private:
    ImageCacheManager* m_cache = nullptr;
};

} // namespace acervo
