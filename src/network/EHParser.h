#pragma once

#include "../models/GalleryTypes.h"
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

namespace acervo {

struct EHImagePageInfo {
    QString imageUrl;
    QString originalImageUrl;
    QString imageHash;
    QString reloadKey;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    bool exceedLimit = false;
    QString error;
};

struct EHProfileInfo {
    QString userName;
    QString avatarUrl;
    bool loggedIn = false;
};

struct EHImageLimitInfo {
    int current = 0;
    int limit = 0;
    int resetCost = 0;
    int gp = 0;
    int credits = 0;
};

struct EHFavoritePopupInfo {
    QStringList slotNames;
    QList<int> slotCounts;
    int currentSlot = -1;
    QString currentNote;
};

class EHParser {
public:
    static QString unescapeHtml(const QString& input);
    static QString stripTags(const QString& html);
    static QString detectSiteError(int statusCode, const QString& html);

    static GalleryPageResult parseGalleryList(const QString& html, bool isEx, bool isRanklist = false);
    static std::optional<GalleryDetail> parseDetailPage(const QString& html, bool isEx);
    static QList<GalleryThumbnail> parseThumbnails(const QString& html, qint64 gid, bool isEx, int startPageIndex);
    static EHImagePageInfo parseImagePage(const QString& html);
    static QList<GalleryTorrent> parseTorrents(const QString& html);
    static GalleryArchiveInfo parseArchivePage(const QString& html, const QString& archivePageUrl);
    static QString parseArchiveUnlockContinueUrl(const QString& html);
    static QString parseArchiveDownloadUrl(const QString& html);
    static EHFavoritePopupInfo parseFavoritePopup(const QString& html);
    static EHProfileInfo parseProfile(const QString& html);
    static EHImageLimitInfo parseHomeImageLimit(const QString& html);
    static QList<Gallery> parseGdataJson(const QByteArray& json, bool isEx);

    static double parseRatingFromStyle(const QString& style);
    static int favoriteIndexFromBorderColor(const QString& hex3);
};

} // namespace acervo
