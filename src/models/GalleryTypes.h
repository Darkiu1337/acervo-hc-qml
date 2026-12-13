#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

namespace acervo {

inline constexpr qint64 kNHentaiGidOffset = 2000000000LL;
inline constexpr qint64 kXlecxGidOffset = 2100000000LL;

enum class GallerySource {
    EH = 0,
    Xlecx = 1,
    NHentai = 2,
};

inline GallerySource sourceFromGid(qint64 gid) {
    if (gid >= kXlecxGidOffset) return GallerySource::Xlecx;
    if (gid >= kNHentaiGidOffset) return GallerySource::NHentai;
    return GallerySource::EH;
}

inline qint64 externalIdFromGid(qint64 gid) {
    if (gid >= kXlecxGidOffset) return gid - kXlecxGidOffset;
    if (gid >= kNHentaiGidOffset) return gid - kNHentaiGidOffset;
    return gid;
}

inline QString sourceName(GallerySource src) {
    switch (src) {
    case GallerySource::EH: return QStringLiteral("eh");
    case GallerySource::Xlecx: return QStringLiteral("xlecx");
    case GallerySource::NHentai: return QStringLiteral("nhentai");
    }
    return QStringLiteral("eh");
}

struct ParsedGalleryUrl {
    GallerySource source = GallerySource::EH;
    bool isEx = false;
    qint64 gid = 0;
    qint64 externalId = 0;
    QString token;
    QString url;

    static std::optional<ParsedGalleryUrl> tryParse(const QString& input);
};

struct GalleryTag {
    QString ns;
    QString key;
    QString translatedNs;
    QString translatedKey;
    QString intro;
    QString color;
    QString backgroundColor;
    int confidence = 0; // 0=confidence, 1=skepticism, 2=incorrect
    int voteStatus = 0; // 0=none, 1=up, -1=down
    int count = 0;

    QString raw() const {
        return ns.isEmpty() ? key : (ns + QLatin1Char(':') + key);
    }
    QString searchToken() const;
    QVariantMap toVariantMap() const;
    QJsonObject toJson() const;
    static GalleryTag fromJson(const QJsonObject& obj);
};

struct GalleryThumbnail {
    QString href;     // EH image page URL, or full image URL for Xlecx/nhentai
    QString thumbUrl; // Sprite sheet or thumb URL
    QString fullUrl;  // Direct full image URL (Xlecx/nhentai or resolved EH)
    QString originImageHash;
    bool isLarge = true;
    int offsetX = 0;
    int offsetY = 0;
    int width = 0;
    int height = 0;
    int pageIndex = 0;

    QVariantMap toVariantMap() const;
};

struct GalleryComment {
    qint64 id = 0;
    QString username;
    QString userId;
    QString score;
    QStringList scoreDetails;
    QString time;
    QString lastEditTime;
    QString contentHtml;
    QString contentText;
    bool fromMe = false;
    bool votedUp = false;
    bool votedDown = false;

    QVariantMap toVariantMap() const;
};

struct GalleryTorrent {
    QString title;
    QString href;
    QString magnetHash;
    QString postTime;
    QString size;
    QString uploader;
    int seeds = 0;
    int peers = 0;
    int downloads = 0;
    bool outdated = false;

    QVariantMap toVariantMap() const;
};

struct GalleryArchiveInfo {
    int gp = 0;
    int credits = 0;
    QString originalCost;
    QString originalSize;
    QString resampleCost;
    QString resampleSize;
    QString archivePageUrl;

    struct HathOption {
        QString resolution;
        QString description;
        QString size;
        QString cost;
    };
    QList<HathOption> hathOptions;
    QVariantMap toVariantMap() const;
};

struct Gallery {
    qint64 gid = 0;
    QString token;
    GallerySource source = GallerySource::EH;
    QString title;
    QString altTitle; // Japanese or secondary title
    QString category;
    QString coverUrl;
    int coverWidth = 250;
    int coverHeight = 350;
    int pageCount = 0;
    double rating = 0.0;
    bool hasRated = false;
    bool isFavorite = false;
    int favoriteTagIndex = -1;
    QString favoriteTagName;
    QString language;
    QString uploader;
    QString publishTime;
    bool isExpunged = false;
    QString galleryUrl;
    int nhentaiFavorites = 0;
    QList<GalleryTag> tags;

    // UI transient state
    int readProgress = 0;
    bool isDownloaded = false;
    bool isAlreadyRead = false;
    bool isWatchedSeen = false;
    bool isFiltered = false;
    QString coverHash;

    QString canonicalUrl() const;
    QJsonObject toJson() const;
    QJsonObject toFlutterHistoryJson() const;
    QJsonObject toFlutterGalleryJson() const;
    static Gallery fromJson(const QJsonObject& obj);
    QVariantMap toVariantMap() const;
};

struct GalleryDetail {
    Gallery gallery;
    QString parentGalleryUrl;
    QList<QPair<QString, QString>> newerVersions; // (title/date, url)
    QString size;
    int favoriteCount = 0;
    int ratingCount = 0;
    QString archiveUrl;
    QString torrentUrl;
    int torrentCount = 0;
    QString apiKey;
    QList<GalleryTag> fullTags;
    QList<GalleryComment> comments;
    QList<GalleryThumbnail> thumbnails;
    int thumbnailsPageCount = 1;
    int thumbnailsCurrentPage = 0;
    QList<Gallery> relatedGalleries;

    QVariantMap toVariantMap() const;
};

struct GalleryPageResult {
    QList<Gallery> galleries;
    QString prevGid;
    QString nextGid;
    QString totalCountText;
    int currentPage = 0;
    int totalPages = 0;
    bool hasMore = false;
    QString favoriteSortOrder;
};

struct SearchConfig {
    QString searchType = QStringLiteral("gallery"); // gallery, favorite, watched
    QString keyword;
    QString language;
    // Excluded category flags (true = include category)
    bool includeDoujinshi = true;
    bool includeManga = true;
    bool includeArtistCG = true;
    bool includeGameCG = true;
    bool includeWestern = true;
    bool includeNonH = true;
    bool includeImageSet = true;
    bool includeCosplay = true;
    bool includeAsianPorn = true;
    bool includeMisc = true;
    bool onlySearchExpunged = false;
    bool onlyWithTorrents = false;
    int pageAtLeast = 0;
    int pageAtMost = 0;
    int minimumRating = 1; // 1 = any, 2..5
    bool disableLanguageFilter = false;
    bool disableUploaderFilter = false;
    bool disableTagFilter = false;
    int favCat = -1; // -1 = all, 0..9

    int excludedCatsBitmask() const;
    QVariantMap toVariantMap() const;
    QJsonObject toJson() const;
    static SearchConfig fromJson(const QJsonObject& obj);
    static SearchConfig fromVariantMap(const QVariantMap& map);
};

struct ClientFilter {
    QString keyword;
    QString language;
    QStringList categories;

    bool isActive() const {
        return !keyword.trimmed().isEmpty() || !language.trimmed().isEmpty() || !categories.isEmpty();
    }
    bool matches(const Gallery& g) const;
    QVariantMap toVariantMap() const;
    static ClientFilter fromVariantMap(const QVariantMap& map);
};

struct XlecxFilter {
    QString sort = QStringLiteral("date"); // date, editdate, rating, news_read, comm_num, title
    QString order = QStringLiteral("desc");
    int categoryId = 0; // 0 = all
    QString artist;
    QString parody;
    QString group;
    QStringList includeTags;
    QStringList excludeTags;
    QString keyword;

    QVariantMap toVariantMap() const;
    static XlecxFilter fromVariantMap(const QVariantMap& map);
};

} // namespace acervo
