#pragma once

#include "../models/GalleryTypes.h"
#include <QList>
#include <QPair>
#include <QString>
#include <optional>

namespace acervo {

struct XlecxTagCatalogEntry {
    QString slug;
    QString label;
    int count = 0;
};

struct XlecxCategoryDef {
    int id = 0;
    QString label;
};

class XlecxParser {
public:
    static QList<XlecxCategoryDef> categories();
    static QString categoryLabel(int id);
    static int categoryIdFromLabel(const QString& label);

    static QString buildFilterPath(const XlecxFilter& filter, int page);
    static QString detectError(int statusCode, const QString& html);

    static GalleryPageResult parseListing(const QString& html, int currentPage);
    static std::optional<GalleryDetail> parseDetail(const QString& html, const QString& sourceUrl, qint64 externalId);
    static QList<XlecxTagCatalogEntry> parseTagCatalog(const QString& html);

    static bool isLoggedInHtml(const QString& html);
    static bool isGuestHtml(const QString& html);
    static QString parseLoggedInUsername(const QString& html);
    static QString parseLoginError(const QString& html);
};

} // namespace acervo
