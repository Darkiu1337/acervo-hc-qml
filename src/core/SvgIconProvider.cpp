#include "SvgIconProvider.h"

#include <QColor>
#include <QFile>
#include <QPainter>
#include <QRectF>
#include <QSvgRenderer>

namespace acervo {

SvgIconProvider::SvgIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {
    m_cache.setMaxCost(1024); // ~1 MB of rendered crisp icons
}

QString SvgIconProvider::svgBodyFor(const QString& n, const QString& c) {
    if (n == QLatin1String("home")) return QStringLiteral("<path d='M3 10.5L12 3l9 7.5'/><path d='M5 9.5V20a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V9.5'/><path d='M9 21v-7h6v7'/>");
    if (n == QLatin1String("search")) return QStringLiteral("<circle cx='11' cy='11' r='7'/><path d='m20 20-3.5-3.5'/>");
    if (n == QLatin1String("flame")) return QStringLiteral("<path d='M12 3q1 4 4 6.5t3 5.5a1 1 0 0 1-14 0 5 5 0 0 1 1-3 1 1 0 0 0 5 0c0-2-1.5-3-1.5-5q0-2 2.5-4'/>");
    if (n == QLatin1String("trophy")) return QStringLiteral("<path d='M6 9H4.5a2.5 2.5 0 0 1 0-5H6'/><path d='M18 9h1.5a2.5 2.5 0 0 0 0-5H18'/><path d='M4 22h16'/><path d='M10 14.66V17c0 .55-.47.98-.97 1.21C7.85 18.75 7 20.24 7 22'/><path d='M14 14.66V17c0 .55.47.98.97 1.21C16.15 18.75 17 20.24 17 22'/><path d='M18 2H6v7a6 6 0 0 0 12 0V2Z'/>");
    if (n == QLatin1String("heart")) return QStringLiteral("<path d='M19 14c1.49-1.46 3-3.21 3-5.5A5.5 5.5 0 0 0 16.5 3c-1.76 0-3 .5-4.5 2-1.5-1.5-2.74-2-4.5-2A5.5 5.5 0 0 0 2 8.5c0 2.3 1.5 4.05 3 5.5l7 7Z'/>");
    if (n == QLatin1String("heart-filled")) return QStringLiteral("<path fill='") + c + QStringLiteral("' d='M19 14c1.49-1.46 3-3.21 3-5.5A5.5 5.5 0 0 0 16.5 3c-1.76 0-3 .5-4.5 2-1.5-1.5-2.74-2-4.5-2A5.5 5.5 0 0 0 2 8.5c0 2.3 1.5 4.05 3 5.5l7 7Z'/>");
    if (n == QLatin1String("eye")) return QStringLiteral("<path d='M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7-10-7-10-7Z'/><circle cx='12' cy='12' r='3'/>");
    if (n == QLatin1String("download")) return QStringLiteral("<path d='M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4'/><polyline points='7 10 12 15 17 10'/><line x1='12' x2='12' y1='15' y2='3'/>");
    if (n == QLatin1String("history")) return QStringLiteral("<path d='M3 12a9 9 0 1 0 9-9 9.75 9.75 0 0 0-6.74 2.74L3 8'/><path d='M3 3v5h5'/><path d='M12 7v5l4 2'/>");
    if (n == QLatin1String("check")) return QStringLiteral("<polyline points='20 6 9 17 4 12'/>");
    if (n == QLatin1String("check-circle")) return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='m9 12 2 2 4-4'/>");
    if (n == QLatin1String("settings")) return QStringLiteral("<circle cx='12' cy='12' r='3'/><path d='M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z'/>");
    if (n == QLatin1String("user")) return QStringLiteral("<circle cx='12' cy='8' r='4'/><path d='M20 21a8 8 0 0 0-16 0'/>");
    if (n == QLatin1String("filter")) return QStringLiteral("<polygon points='22 3 2 3 10 12.46 10 19 14 21 14 12.46 22 3'/>");
    if (n == QLatin1String("refresh")) return QStringLiteral("<path d='M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8'/><path d='M3 3v5h5'/><path d='M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16'/><path d='M16 16h5v5'/>");
    if (n == QLatin1String("grid")) return QStringLiteral("<rect x='3' y='3' width='7' height='7' rx='1'/><rect x='14' y='3' width='7' height='7' rx='1'/><rect x='3' y='14' width='7' height='7' rx='1'/><rect x='14' y='14' width='7' height='7' rx='1'/>");
    if (n == QLatin1String("grid-detail")) return QStringLiteral("<rect x='3' y='3' width='8' height='10' rx='1'/><rect x='13' y='3' width='8' height='10' rx='1'/><line x1='3' y1='17' x2='11' y2='17'/><line x1='13' y1='17' x2='21' y2='17'/><line x1='3' y1='21' x2='9' y2='21'/><line x1='13' y1='21' x2='19' y2='21'/>");
    if (n == QLatin1String("list")) return QStringLiteral("<line x1='8' y1='6' x2='21' y2='6'/><line x1='8' y1='12' x2='21' y2='12'/><line x1='8' y1='18' x2='21' y2='18'/><line x1='3' y1='6' x2='3.01' y2='6'/><line x1='3' y1='12' x2='3.01' y2='12'/><line x1='3' y1='18' x2='3.01' y2='18'/>");
    if (n == QLatin1String("chevron-left")) return QStringLiteral("<polyline points='15 18 9 12 15 6'/>");
    if (n == QLatin1String("chevron-right")) return QStringLiteral("<polyline points='9 18 15 12 9 6'/>");
    if (n == QLatin1String("chevron-down")) return QStringLiteral("<polyline points='6 9 12 15 18 9'/>");
    if (n == QLatin1String("close")) return QStringLiteral("<line x1='18' y1='6' x2='6' y2='18'/><line x1='6' y1='6' x2='18' y2='18'/>");
    if (n == QLatin1String("plus")) return QStringLiteral("<line x1='12' y1='5' x2='12' y2='19'/><line x1='5' y1='12' x2='19' y2='12'/>");
    if (n == QLatin1String("minus")) return QStringLiteral("<line x1='5' y1='12' x2='19' y2='12'/>");
    if (n == QLatin1String("play")) return QStringLiteral("<polygon fill='") + c + QStringLiteral("' points='6 4 20 12 6 20 6 4'/>");
    if (n == QLatin1String("pause")) return QStringLiteral("<rect x='6' y='4' width='4' height='16' rx='1'/><rect x='14' y='4' width='4' height='16' rx='1'/>");
    if (n == QLatin1String("folder")) return QStringLiteral("<path d='M4 20h16a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.93a2 2 0 0 1-1.66-.9l-.82-1.2A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13c0 1.1.9 2 2 2Z'/>");
    if (n == QLatin1String("external")) return QStringLiteral("<path d='M15 3h6v6'/><path d='M10 14 21 3'/><path d='M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6'/>");
    if (n == QLatin1String("link")) return QStringLiteral("<path d='M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71'/><path d='M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71'/>");
    if (n == QLatin1String("trash")) return QStringLiteral("<path d='M3 6h18'/><path d='M19 6v14c0 1-1 2-2 2H7c-1 0-2-1-2-2V6'/><path d='M8 6V4c0-1 1-2 2-2h4c1 0 2 1 2 2v2'/>");
    if (n == QLatin1String("sparkles")) return QStringLiteral("<path d='m12 3-1.9 5.8a2 2 0 0 1-1.3 1.3L3 12l5.8 1.9a2 2 0 0 1 1.3 1.3L12 21l1.9-5.8a2 2 0 0 1 1.3-1.3L21 12l-5.8-1.9a2 2 0 0 1-1.3-1.3L12 3Z'/>");
    if (n == QLatin1String("star-full")) return QStringLiteral("<polygon fill='") + c + QStringLiteral("' points='12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2'/>");
    if (n == QLatin1String("star-half")) return QStringLiteral("<polygon points='12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2'/><path fill='") + c + QStringLiteral("' d='M12 2 8.91 8.26 2 9.27 7 14.14 5.82 21.02 12 17.77Z'/>");
    if (n == QLatin1String("star-empty")) return QStringLiteral("<polygon points='12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2'/>");
    if (n == QLatin1String("bookmark")) return QStringLiteral("<path d='m19 21-7-4-7 4V5a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2v16z'/>");
    if (n == QLatin1String("archive")) return QStringLiteral("<rect x='2' y='4' width='20' height='5' rx='1'/><path d='M4 9v9a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V9'/><path d='M10 13h4'/>");
    if (n == QLatin1String("tag")) return QStringLiteral("<path d='M12 2H2v10l9.29 9.29c.94.94 2.48.94 3.42 0l6.58-6.58c.94-.94.94-2.48 0-3.42L12 2Z'/><circle cx='7' cy='7' r='1.5' fill='") + c + QStringLiteral("'/>");
    if (n == QLatin1String("sidebar")) return QStringLiteral("<rect x='3' y='3' width='18' height='18' rx='2'/><line x1='9' y1='3' x2='9' y2='21'/>");
    if (n == QLatin1String("arrow-up")) return QStringLiteral("<line x1='12' y1='19' x2='12' y2='5'/><polyline points='5 12 12 5 19 12'/>");
    if (n == QLatin1String("arrow-left")) return QStringLiteral("<line x1='19' y1='12' x2='5' y2='12'/><polyline points='12 19 5 12 12 5'/>");
    if (n == QLatin1String("cloud")) return QStringLiteral("<path d='M17.5 19H9a7 7 0 1 1 6.71-9h1.79a4.5 4.5 0 1 1 0 9Z'/>");
    if (n == QLatin1String("lock")) return QStringLiteral("<rect x='5' y='11' width='14' height='10' rx='2'/><path d='M8 11V7a4 4 0 0 1 8 0v4'/>");
    if (n == QLatin1String("sliders")) return QStringLiteral("<line x1='4' y1='21' x2='4' y2='14'/><line x1='4' y1='10' x2='4' y2='3'/><line x1='12' y1='21' x2='12' y2='12'/><line x1='12' y1='8' x2='12' y2='3'/><line x1='20' y1='21' x2='20' y2='16'/><line x1='20' y1='12' x2='20' y2='3'/><line x1='2' y1='14' x2='6' y2='14'/><line x1='10' y1='8' x2='14' y2='8'/><line x1='18' y1='16' x2='22' y2='16'/>");
    if (n == QLatin1String("book-open")) return QStringLiteral("<path d='M2 3h6a4 4 0 0 1 4 4v14a3 3 0 0 0-3-3H2z'/><path d='M22 3h-6a4 4 0 0 0-4 4v14a3 3 0 0 1 3-3h7z'/>");
    if (n == QLatin1String("globe")) return QStringLiteral("<circle cx='12' cy='12' r='9'/><path d='M3.6 9h16.8'/><path d='M3.6 15h16.8'/><path d='M12 3a14 14 0 0 0 0 18'/><path d='M12 3a14 14 0 0 1 0 18'/>");
    if (n == QLatin1String("comic")) return QStringLiteral("<rect x='3' y='3' width='18' height='18' rx='2'/><path d='M3 10h18'/><path d='M12 10v11'/>");
    if (n == QLatin1String("hash")) return QStringLiteral("<line x1='4' y1='9' x2='20' y2='9'/><line x1='4' y1='15' x2='20' y2='15'/><line x1='10' y1='3' x2='8' y2='21'/><line x1='16' y1='3' x2='14' y2='21'/>");
    if (n == QLatin1String("copy")) return QStringLiteral("<rect x='9' y='9' width='13' height='13' rx='2'/><path d='M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1'/>");
    if (n == QLatin1String("sort")) return QStringLiteral("<path d='m3 16 4 4 4-4'/><path d='M7 20V4'/><path d='m21 8-4-4-4 4'/><path d='M17 4v16'/>");
    if (n == QLatin1String("thumb-up")) return QStringLiteral("<path d='M7 10v12'/><path d='M15 5.88 14 10h5.83a2 2 0 0 1 1.92 2.56l-2.33 8A2 2 0 0 1 17.5 22H4a2 2 0 0 1-2-2v-8a2 2 0 0 1 2-2h2.76a2 2 0 0 0 1.79-1.11L12 2a3.13 3.13 0 0 1 3 3.88Z'/>");
    if (n == QLatin1String("thumb-down")) return QStringLiteral("<path d='M17 14V2'/><path d='M9 18.12 10 14H4.17a2 2 0 0 1-1.92-2.56l2.33-8A2 2 0 0 1 6.5 2H20a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-2.76a2 2 0 0 0-1.79 1.11L12 22a3.13 3.13 0 0 1-3-3.88Z'/>");
    if (n == QLatin1String("maximize")) return QStringLiteral("<path d='M8 3H5a2 2 0 0 0-2 2v3'/><path d='M21 8V5a2 2 0 0 0-2-2h-3'/><path d='M3 16v3a2 2 0 0 0 2 2h3'/><path d='M16 21h3a2 2 0 0 0 2-2v-3'/>");
    if (n == QLatin1String("minimize")) return QStringLiteral("<path d='M8 3v3a2 2 0 0 1-2 2H3'/><path d='M21 8h-3a2 2 0 0 1-2-2V3'/><path d='M3 16h3a2 2 0 0 1 2 2v3'/><path d='M16 21v-3a2 2 0 0 1 2-2h3'/>");
    return QStringLiteral("<circle cx='12' cy='12' r='4'/>");
}

QImage SvgIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    // Format: name/hexNoHash/px/strokeTenths
    const QStringList parts = id.split(QLatin1Char('/'));
    const QString name = parts.value(0);
    QString hex = parts.value(1, QStringLiteral("eae6de"));
    if (!hex.startsWith(QLatin1Char('#'))) hex.prepend(QLatin1Char('#'));
    const QColor parsedColor(hex);
    hex = parsedColor.isValid() ? parsedColor.name(QColor::HexRgb) : QStringLiteral("#eae6de");
    int px = parts.value(2).toInt();
    if (px <= 0) px = requestedSize.width() > 0 ? requestedSize.width() : 32;
    px = qBound(12, px, 128);
    const int strokeTenths = qBound(8, parts.value(3).toInt() > 0 ? parts.value(3).toInt() : 18, 40);

    const QString cacheKey = name + QLatin1Char('|') + hex + QLatin1Char('|') + QString::number(px) + QLatin1Char('|') + QString::number(strokeTenths);
    {
        QMutexLocker lock(&m_mutex);
        if (QImage* hit = m_cache.object(cacheKey)) {
            if (size) *size = hit->size();
            return *hit;
        }
    }

    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    if (name == QLatin1String("xlecx") || name == QLatin1String("nhentai")) {
        const QString resPath = (name == QLatin1String("xlecx"))
                                    ? QStringLiteral(":/AcervoHC/assets/icon/xlecx.svg")
                                    : QStringLiteral(":/AcervoHC/assets/icon/nhentai.svg");
        QFile f(resPath);
        if (f.open(QIODevice::ReadOnly)) {
            QString raw = QString::fromUtf8(f.readAll());
            if (name == QLatin1String("xlecx")) {
                // Tint official Xlecx silhouette cleanly with requested theme color and tighten viewBox
                raw.replace(QStringLiteral("fill=\"#000000\""), QStringLiteral("fill=\"") + hex + QLatin1Char('"'));
                raw.replace(QStringLiteral("viewBox=\"0 0 266.000000 369.000000\""), QStringLiteral("viewBox=\"34 52 198 266\""));
            } else {
                // Keep official nhentai crimson devil wings (#ed2754) and tint the 'n' glyph with requested theme color
                raw.replace(QStringLiteral("<path d=\"M175.693"), QStringLiteral("<path fill=\"") + hex + QStringLiteral("\" d=\"M175.693"));
            }
            QSvgRenderer renderer(raw.toUtf8());
            const QSizeF defSz = renderer.defaultSize();
            QRectF target(0, 0, px, px);
            if (defSz.width() > 0 && defSz.height() > 0) {
                const qreal aspect = defSz.width() / defSz.height();
                if (aspect > 1.0) {
                    const qreal h = px / aspect;
                    target = QRectF(0, (px - h) / 2.0, px, h);
                } else {
                    const qreal w = px * aspect;
                    target = QRectF((px - w) / 2.0, 0, w, px);
                }
            }
            QPainter painter(&img);
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            renderer.render(&painter, target);
            painter.end();
        }
    } else {
        const QString strokeStr = QString::number(strokeTenths / 10.0, 'f', 1);
        const QString svg = QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='none' stroke='")
                            + hex + QStringLiteral("' stroke-width='") + strokeStr
                            + QStringLiteral("' stroke-linecap='round' stroke-linejoin='round'>")
                            + svgBodyFor(name, hex) + QStringLiteral("</svg>");

        QSvgRenderer renderer(svg.toUtf8());
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, px, px));
        painter.end();
    }

    if (size) *size = img.size();
    const int costKb = qMax(1, static_cast<int>(img.sizeInBytes() / 1024));
    {
        QMutexLocker lock(&m_mutex);
        m_cache.insert(cacheKey, new QImage(img), costKb);
    }
    return img;
}

} // namespace acervo
