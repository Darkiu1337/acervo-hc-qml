#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>

namespace acervo {

// High-speed in-memory cached Lucide SVG icon provider (image://icon/<name>/<hex>/<px>/<strokeTenths>).
// Eliminates main-thread XML parsing & QSvgRenderer stutters during hover/click/scroll.
class SvgIconProvider : public QQuickImageProvider {
public:
    SvgIconProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    static QString svgBodyFor(const QString& name, const QString& colorHex);

    QMutex m_mutex;
    QCache<QString, QImage> m_cache;
};

} // namespace acervo
