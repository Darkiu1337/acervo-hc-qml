#include "GalleryTypes.h"

#include <QRegularExpression>

namespace acervo {

std::optional<ParsedGalleryUrl> ParsedGalleryUrl::tryParse(const QString& input) {
    const QString s = input.trimmed();
    if (s.isEmpty()) return std::nullopt;

    static const QRegularExpression ehRe(QStringLiteral(R"(https?://e([-x])hentai\.org/g/(\d+)/([a-z0-9]{10}))"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (const auto m = ehRe.match(s); m.hasMatch()) {
        ParsedGalleryUrl p;
        p.source = GallerySource::EH;
        p.isEx = (m.captured(1).compare(QStringLiteral("x"), Qt::CaseInsensitive) == 0);
        p.gid = m.captured(2).toLongLong();
        p.externalId = p.gid;
        p.token = m.captured(3).toLower();
        p.url = QStringLiteral("https://e%1hentai.org/g/%2/%3/")
                    .arg(p.isEx ? QStringLiteral("x") : QStringLiteral("-"))
                    .arg(p.gid)
                    .arg(p.token);
        return p;
    }

    static const QRegularExpression xlecxRe(QStringLiteral(R"(https?://(?:www\.)?xlecx\.one/(\d+)(?:-[^/?#]*)?\.html)"),
                                            QRegularExpression::CaseInsensitiveOption);
    if (const auto m = xlecxRe.match(s); m.hasMatch()) {
        ParsedGalleryUrl p;
        p.source = GallerySource::Xlecx;
        p.externalId = m.captured(1).toLongLong();
        p.gid = kXlecxGidOffset + p.externalId;
        p.token = QStringLiteral("xlecx");
        p.url = QStringLiteral("https://xlecx.one/%1-x.html").arg(p.externalId);
        return p;
    }

    static const QRegularExpression nhRe(QStringLiteral(R"(https?://(?:www\.)?nhentai\.net/g/(\d+)/?)"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (const auto m = nhRe.match(s); m.hasMatch()) {
        ParsedGalleryUrl p;
        p.source = GallerySource::NHentai;
        p.externalId = m.captured(1).toLongLong();
        p.gid = kNHentaiGidOffset + p.externalId;
        p.token = QStringLiteral("nhentai");
        p.url = QStringLiteral("https://nhentai.net/g/%1/").arg(p.externalId);
        return p;
    }

    return std::nullopt;
}

QString GalleryTag::searchToken() const {
    const QString k = key.trimmed();
    if (ns.isEmpty()) {
        return k.contains(QLatin1Char(' ')) ? (QLatin1Char('"') + k + QStringLiteral("$\"")) : k;
    }
    return QStringLiteral("%1:\"%2$\"").arg(ns, k);
}

QVariantMap GalleryTag::toVariantMap() const {
    return {
        {QStringLiteral("ns"), ns},
        {QStringLiteral("key"), key},
        {QStringLiteral("translatedNs"), translatedNs},
        {QStringLiteral("translatedKey"), translatedKey},
        {QStringLiteral("intro"), intro},
        {QStringLiteral("color"), color},
        {QStringLiteral("backgroundColor"), backgroundColor},
        {QStringLiteral("confidence"), confidence},
        {QStringLiteral("voteStatus"), voteStatus},
        {QStringLiteral("count"), count},
        {QStringLiteral("raw"), raw()},
        {QStringLiteral("searchToken"), searchToken()},
    };
}

QJsonObject GalleryTag::toJson() const {
    QJsonObject o;
    o[QStringLiteral("ns")] = ns;
    o[QStringLiteral("key")] = key;
    if (!translatedNs.isEmpty()) o[QStringLiteral("translatedNs")] = translatedNs;
    if (!translatedKey.isEmpty()) o[QStringLiteral("translatedKey")] = translatedKey;
    return o;
}

GalleryTag GalleryTag::fromJson(const QJsonObject& obj) {
    GalleryTag t;
    t.ns = obj.value(QStringLiteral("ns")).toString();
    t.key = obj.value(QStringLiteral("key")).toString();
    t.translatedNs = obj.value(QStringLiteral("translatedNs")).toString();
    t.translatedKey = obj.value(QStringLiteral("translatedKey")).toString();
    return t;
}

QVariantMap GalleryThumbnail::toVariantMap() const {
    return {
        {QStringLiteral("href"), href},
        {QStringLiteral("thumbUrl"), thumbUrl},
        {QStringLiteral("fullUrl"), fullUrl},
        {QStringLiteral("originImageHash"), originImageHash},
        {QStringLiteral("isLarge"), isLarge},
        {QStringLiteral("offsetX"), offsetX},
        {QStringLiteral("offsetY"), offsetY},
        {QStringLiteral("width"), width},
        {QStringLiteral("height"), height},
        {QStringLiteral("pageIndex"), pageIndex},
    };
}

QVariantMap GalleryComment::toVariantMap() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("username"), username},
        {QStringLiteral("userId"), userId},
        {QStringLiteral("score"), score},
        {QStringLiteral("scoreDetails"), scoreDetails},
        {QStringLiteral("time"), time},
        {QStringLiteral("lastEditTime"), lastEditTime},
        {QStringLiteral("contentHtml"), contentHtml},
        {QStringLiteral("contentText"), contentText},
        {QStringLiteral("fromMe"), fromMe},
        {QStringLiteral("votedUp"), votedUp},
        {QStringLiteral("votedDown"), votedDown},
    };
}

QVariantMap GalleryTorrent::toVariantMap() const {
    return {
        {QStringLiteral("title"), title},
        {QStringLiteral("href"), href},
        {QStringLiteral("magnetHash"), magnetHash},
        {QStringLiteral("magnetUrl"), QStringLiteral("magnet:?xt=urn:btih:%1").arg(magnetHash)},
        {QStringLiteral("postTime"), postTime},
        {QStringLiteral("size"), size},
        {QStringLiteral("uploader"), uploader},
        {QStringLiteral("seeds"), seeds},
        {QStringLiteral("peers"), peers},
        {QStringLiteral("downloads"), downloads},
        {QStringLiteral("outdated"), outdated},
    };
}

QVariantMap GalleryArchiveInfo::toVariantMap() const {
    QVariantList hath;
    for (const auto& h : hathOptions) {
        hath.append(QVariantMap{
            {QStringLiteral("resolution"), h.resolution},
            {QStringLiteral("description"), h.description},
            {QStringLiteral("size"), h.size},
            {QStringLiteral("cost"), h.cost},
        });
    }
    return {
        {QStringLiteral("gp"), gp},
        {QStringLiteral("credits"), credits},
        {QStringLiteral("originalCost"), originalCost},
        {QStringLiteral("originalSize"), originalSize},
        {QStringLiteral("resampleCost"), resampleCost},
        {QStringLiteral("resampleSize"), resampleSize},
        {QStringLiteral("archivePageUrl"), archivePageUrl},
        {QStringLiteral("hathOptions"), hath},
    };
}

QString Gallery::canonicalUrl() const {
    if (!galleryUrl.trimmed().isEmpty()) return galleryUrl.trimmed();
    if (gid <= 0) return {};
    const GallerySource effectiveSource = (source != GallerySource::EH) ? source : sourceFromGid(gid);
    if (effectiveSource == GallerySource::NHentai) {
        return QStringLiteral("https://nhentai.net/g/%1/").arg(externalIdFromGid(gid));
    }
    if (effectiveSource == GallerySource::Xlecx) {
        return QStringLiteral("https://xlecx.one/%1-x.html").arg(externalIdFromGid(gid));
    }
    if (!token.isEmpty()) {
        return QStringLiteral("https://e-hentai.org/g/%1/%2/").arg(gid).arg(token);
    }
    return {};
}

QJsonObject Gallery::toJson() const {
    QJsonObject o;
    o[QStringLiteral("gid")] = gid;
    o[QStringLiteral("token")] = token;
    o[QStringLiteral("source")] = static_cast<int>(source);
    o[QStringLiteral("title")] = title;
    if (!altTitle.isEmpty()) o[QStringLiteral("altTitle")] = altTitle;
    o[QStringLiteral("category")] = category;
    o[QStringLiteral("coverUrl")] = coverUrl;
    o[QStringLiteral("coverWidth")] = coverWidth;
    o[QStringLiteral("coverHeight")] = coverHeight;
    o[QStringLiteral("pageCount")] = pageCount;
    o[QStringLiteral("rating")] = rating;
    o[QStringLiteral("hasRated")] = hasRated;
    o[QStringLiteral("isFavorite")] = isFavorite;
    o[QStringLiteral("favoriteTagIndex")] = favoriteTagIndex;
    if (!favoriteTagName.isEmpty()) o[QStringLiteral("favoriteTagName")] = favoriteTagName;
    if (!language.isEmpty()) o[QStringLiteral("language")] = language;
    if (!uploader.isEmpty()) o[QStringLiteral("uploader")] = uploader;
    if (!publishTime.isEmpty()) o[QStringLiteral("publishTime")] = publishTime;
    o[QStringLiteral("isExpunged")] = isExpunged;
    o[QStringLiteral("galleryUrl")] = canonicalUrl();
    o[QStringLiteral("nhentaiFavorites")] = nhentaiFavorites;
    if (!coverHash.isEmpty()) o[QStringLiteral("coverHash")] = coverHash;
    QJsonArray tagArr;
    for (const auto& t : tags) tagArr.append(t.toJson());
    o[QStringLiteral("tags")] = tagArr;
    return o;
}

QJsonObject Gallery::toFlutterHistoryJson() const {
    QJsonObject o;
    o[QStringLiteral("gid")] = gid;
    o[QStringLiteral("token")] = token;
    o[QStringLiteral("source")] = static_cast<int>(source);
    o[QStringLiteral("galleryUrl")] = canonicalUrl();
    o[QStringLiteral("title")] = title;
    o[QStringLiteral("category")] = category;
    o[QStringLiteral("coverUrl")] = coverUrl;
    o[QStringLiteral("pageCount")] = pageCount;
    o[QStringLiteral("rating")] = rating;
    o[QStringLiteral("language")] = language;
    o[QStringLiteral("uploader")] = uploader;
    o[QStringLiteral("publishTime")] = publishTime;
    o[QStringLiteral("isExpunged")] = isExpunged;
    if (!altTitle.isEmpty()) o[QStringLiteral("altTitle")] = altTitle;
    if (!coverHash.isEmpty()) o[QStringLiteral("coverHash")] = coverHash;
    QJsonArray tagArr;
    for (const auto& t : tags) {
        const QString r = t.raw().trimmed();
        if (!r.isEmpty()) tagArr.append(r);
    }
    o[QStringLiteral("tags")] = tagArr;
    return o;
}

QJsonObject Gallery::toFlutterGalleryJson() const {
    QJsonObject o;
    o[QStringLiteral("gid")] = gid;
    o[QStringLiteral("token")] = token;
    o[QStringLiteral("source")] = static_cast<int>(source);
    o[QStringLiteral("title")] = title;
    if (!altTitle.isEmpty()) o[QStringLiteral("altTitle")] = altTitle;
    o[QStringLiteral("category")] = category;
    o[QStringLiteral("coverUrl")] = coverUrl;
    o[QStringLiteral("cover")] = QJsonObject{
        {QStringLiteral("url"), coverUrl},
        {QStringLiteral("width"), static_cast<double>(coverWidth)},
        {QStringLiteral("height"), static_cast<double>(coverHeight)},
        {QStringLiteral("downloadStatus"), 0},
    };
    o[QStringLiteral("coverWidth")] = coverWidth;
    o[QStringLiteral("coverHeight")] = coverHeight;
    o[QStringLiteral("pageCount")] = pageCount;
    o[QStringLiteral("rating")] = rating;
    o[QStringLiteral("hasRated")] = hasRated;
    o[QStringLiteral("isFavorite")] = isFavorite;
    if (favoriteTagIndex >= 0) o[QStringLiteral("favoriteTagIndex")] = favoriteTagIndex;
    if (!favoriteTagName.isEmpty()) o[QStringLiteral("favoriteTagName")] = favoriteTagName;
    o[QStringLiteral("language")] = language;
    o[QStringLiteral("uploader")] = uploader;
    o[QStringLiteral("publishTime")] = publishTime;
    o[QStringLiteral("isExpunged")] = isExpunged;
    o[QStringLiteral("galleryUrl")] = canonicalUrl();
    o[QStringLiteral("nhentaiFavorites")] = nhentaiFavorites;
    if (!coverHash.isEmpty()) o[QStringLiteral("coverHash")] = coverHash;

    QJsonObject tagMap;
    QJsonArray extTags;
    for (const auto& t : tags) {
        if (t.ns.isEmpty()) {
            if (!t.key.isEmpty()) extTags.append(t.key);
            continue;
        }
        QJsonArray nsArr = tagMap.value(t.ns).toArray();
        nsArr.append(QJsonObject{
            {QStringLiteral("tagData"), QJsonObject{
                {QStringLiteral("namespace"), t.ns},
                {QStringLiteral("key"), t.key},
            }},
        });
        tagMap[t.ns] = nsArr;
    }
    o[QStringLiteral("tags")] = tagMap;
    o[QStringLiteral("externalTags")] = extTags;
    return o;
}

Gallery Gallery::fromJson(const QJsonObject& obj) {
    Gallery g;
    g.galleryUrl = obj.value(QStringLiteral("galleryUrl")).toString();
    g.gid = obj.value(QStringLiteral("gid")).toVariant().toLongLong();
    g.token = obj.value(QStringLiteral("token")).toString();

    // Flutter's GalleryHistoryModel omits "gid" and "token", deriving them from "galleryUrl"
    std::optional<ParsedGalleryUrl> parsedUrl;
    if ((g.gid <= 0 || g.token.isEmpty()) && !g.galleryUrl.isEmpty()) {
        parsedUrl = ParsedGalleryUrl::tryParse(g.galleryUrl);
        if (parsedUrl.has_value()) {
            if (g.gid <= 0) g.gid = parsedUrl->gid;
            if (g.token.isEmpty()) g.token = parsedUrl->token;
        }
    }

    if (obj.contains(QStringLiteral("source"))) {
        const QJsonValue sv = obj.value(QStringLiteral("source"));
        if (sv.isString()) {
            const QString s = sv.toString().toLower();
            if (s == QLatin1String("xlecx")) g.source = GallerySource::Xlecx;
            else if (s == QLatin1String("nhentai")) g.source = GallerySource::NHentai;
            else if (s == QLatin1String("eh")) g.source = GallerySource::EH;
            else g.source = parsedUrl.has_value() ? parsedUrl->source : sourceFromGid(g.gid);
        } else {
            g.source = static_cast<GallerySource>(
                sv.toInt(static_cast<int>(parsedUrl.has_value() ? parsedUrl->source : sourceFromGid(g.gid))));
        }
    } else if (parsedUrl.has_value()) {
        g.source = parsedUrl->source;
    } else {
        g.source = sourceFromGid(g.gid);
    }
    g.title = obj.value(QStringLiteral("title")).toString();
    g.altTitle = obj.value(QStringLiteral("altTitle")).toString();
    g.category = obj.value(QStringLiteral("category")).toString();
    if (obj.contains(QStringLiteral("coverUrl"))) {
        g.coverUrl = obj.value(QStringLiteral("coverUrl")).toString();
    } else if (obj.contains(QStringLiteral("cover"))) {
        const QJsonObject coverObj = obj.value(QStringLiteral("cover")).toObject();
        g.coverUrl = coverObj.value(QStringLiteral("url")).toString();
        if (!obj.contains(QStringLiteral("coverWidth"))) {
            g.coverWidth = coverObj.value(QStringLiteral("width")).toInt(250);
        }
        if (!obj.contains(QStringLiteral("coverHeight"))) {
            g.coverHeight = coverObj.value(QStringLiteral("height")).toInt(350);
        }
    }
    if (obj.contains(QStringLiteral("coverWidth"))) {
        g.coverWidth = obj.value(QStringLiteral("coverWidth")).toInt(250);
    }
    if (obj.contains(QStringLiteral("coverHeight"))) {
        g.coverHeight = obj.value(QStringLiteral("coverHeight")).toInt(350);
    }
    g.pageCount = obj.value(QStringLiteral("pageCount")).toInt(0);
    g.rating = obj.value(QStringLiteral("rating")).toDouble(0.0);
    g.hasRated = obj.value(QStringLiteral("hasRated")).toBool(false);
    g.isFavorite = obj.value(QStringLiteral("isFavorite")).toBool(false);
    g.favoriteTagIndex = obj.value(QStringLiteral("favoriteTagIndex")).toInt(-1);
    g.favoriteTagName = obj.value(QStringLiteral("favoriteTagName")).toString();
    g.language = obj.value(QStringLiteral("language")).toString();
    g.uploader = obj.value(QStringLiteral("uploader")).toString();
    g.publishTime = obj.value(QStringLiteral("publishTime")).toString();
    g.isExpunged = obj.value(QStringLiteral("isExpunged")).toBool(false);
    g.nhentaiFavorites = obj.value(QStringLiteral("nhentaiFavorites")).toInt(0);
    g.coverHash = obj.value(QStringLiteral("coverHash")).toString();

    const QJsonValue tagsVal = obj.value(QStringLiteral("tags"));
    if (tagsVal.isArray()) {
        for (const auto& v : tagsVal.toArray()) {
            if (v.isObject()) {
                g.tags.append(GalleryTag::fromJson(v.toObject()));
            } else if (v.isString()) {
                // Flutter GalleryHistoryModel stores tags as ["namespace:key", ...]
                const QString rawTag = v.toString().trimmed();
                if (rawTag.isEmpty()) continue;
                GalleryTag t;
                const int colon = rawTag.indexOf(QLatin1Char(':'));
                if (colon > 0) {
                    t.ns = rawTag.left(colon).trimmed();
                    t.key = rawTag.mid(colon + 1).trimmed();
                } else {
                    t.key = rawTag;
                }
                if (!t.key.isEmpty()) g.tags.append(std::move(t));
            }
        }
    } else if (tagsVal.isObject()) {
        // Legacy Flutter Gallery format: { "namespace": [ { "tagData": { "namespace", "key" } } ] }
        const QJsonObject mapObj = tagsVal.toObject();
        for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
            for (const auto& item : it.value().toArray()) {
                const QJsonObject td = item.toObject().value(QStringLiteral("tagData")).toObject();
                if (!td.isEmpty()) {
                    GalleryTag t;
                    t.ns = td.value(QStringLiteral("namespace")).toString(it.key());
                    t.key = td.value(QStringLiteral("key")).toString();
                    g.tags.append(t);
                }
            }
        }
    }
    if (g.tags.isEmpty() && obj.value(QStringLiteral("externalTags")).isArray()) {
        for (const auto& v : obj.value(QStringLiteral("externalTags")).toArray()) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty()) {
                GalleryTag t;
                t.key = s;
                g.tags.append(std::move(t));
            }
        }
    }
    return g;
}

QVariantMap Gallery::toVariantMap() const {
    QVariantList tagList;
    for (const auto& t : tags) tagList.append(t.toVariantMap());
    return {
        {QStringLiteral("gid"), gid},
        {QStringLiteral("externalId"), externalIdFromGid(gid)},
        {QStringLiteral("token"), token},
        {QStringLiteral("source"), sourceName(source)},
        {QStringLiteral("title"), title},
        {QStringLiteral("altTitle"), altTitle},
        {QStringLiteral("category"), category},
        {QStringLiteral("coverUrl"), coverUrl},
        {QStringLiteral("coverWidth"), coverWidth},
        {QStringLiteral("coverHeight"), coverHeight},
        {QStringLiteral("pageCount"), pageCount},
        {QStringLiteral("rating"), rating},
        {QStringLiteral("hasRated"), hasRated},
        {QStringLiteral("isFavorite"), isFavorite},
        {QStringLiteral("favoriteTagIndex"), favoriteTagIndex},
        {QStringLiteral("favoriteTagName"), favoriteTagName},
        {QStringLiteral("language"), language},
        {QStringLiteral("uploader"), uploader},
        {QStringLiteral("publishTime"), publishTime},
        {QStringLiteral("isExpunged"), isExpunged},
        {QStringLiteral("galleryUrl"), galleryUrl},
        {QStringLiteral("nhentaiFavorites"), nhentaiFavorites},
        {QStringLiteral("tags"), tagList},
        {QStringLiteral("readProgress"), readProgress},
        {QStringLiteral("isDownloaded"), isDownloaded},
        {QStringLiteral("isAlreadyRead"), isAlreadyRead},
        {QStringLiteral("isWatchedSeen"), isWatchedSeen},
        {QStringLiteral("isFiltered"), isFiltered},
    };
}

QVariantMap GalleryDetail::toVariantMap() const {
    QVariantList tagsV;
    for (const auto& t : fullTags) tagsV.append(t.toVariantMap());
    QVariantList commentsV;
    for (const auto& c : comments) commentsV.append(c.toVariantMap());
    QVariantList thumbsV;
    for (const auto& th : thumbnails) thumbsV.append(th.toVariantMap());
    QVariantList relatedV;
    for (const auto& r : relatedGalleries) relatedV.append(r.toVariantMap());
    QVariantList newerV;
    for (const auto& nv : newerVersions) {
        newerV.append(QVariantMap{{QStringLiteral("label"), nv.first}, {QStringLiteral("url"), nv.second}});
    }

    QVariantMap m = gallery.toVariantMap();
    m[QStringLiteral("parentGalleryUrl")] = parentGalleryUrl;
    m[QStringLiteral("newerVersions")] = newerV;
    m[QStringLiteral("size")] = size;
    m[QStringLiteral("favoriteCount")] = favoriteCount;
    m[QStringLiteral("ratingCount")] = ratingCount;
    m[QStringLiteral("archiveUrl")] = archiveUrl;
    m[QStringLiteral("torrentUrl")] = torrentUrl;
    m[QStringLiteral("torrentCount")] = torrentCount;
    m[QStringLiteral("apiKey")] = apiKey;
    m[QStringLiteral("fullTags")] = tagsV;
    m[QStringLiteral("comments")] = commentsV;
    m[QStringLiteral("thumbnails")] = thumbsV;
    m[QStringLiteral("thumbnailsPageCount")] = thumbnailsPageCount;
    m[QStringLiteral("thumbnailsCurrentPage")] = thumbnailsCurrentPage;
    m[QStringLiteral("relatedGalleries")] = relatedV;
    return m;
}

int SearchConfig::excludedCatsBitmask() const {
    int mask = 0;
    if (!includeMisc) mask |= 1;
    if (!includeDoujinshi) mask |= 2;
    if (!includeManga) mask |= 4;
    if (!includeArtistCG) mask |= 8;
    if (!includeGameCG) mask |= 16;
    if (!includeImageSet) mask |= 32;
    if (!includeCosplay) mask |= 64;
    if (!includeAsianPorn) mask |= 128;
    if (!includeNonH) mask |= 256;
    if (!includeWestern) mask |= 512;
    return mask;
}

QVariantMap SearchConfig::toVariantMap() const {
    return {
        {QStringLiteral("searchType"), searchType},
        {QStringLiteral("keyword"), keyword},
        {QStringLiteral("language"), language},
        {QStringLiteral("includeDoujinshi"), includeDoujinshi},
        {QStringLiteral("includeManga"), includeManga},
        {QStringLiteral("includeArtistCG"), includeArtistCG},
        {QStringLiteral("includeGameCG"), includeGameCG},
        {QStringLiteral("includeWestern"), includeWestern},
        {QStringLiteral("includeNonH"), includeNonH},
        {QStringLiteral("includeImageSet"), includeImageSet},
        {QStringLiteral("includeCosplay"), includeCosplay},
        {QStringLiteral("includeAsianPorn"), includeAsianPorn},
        {QStringLiteral("includeMisc"), includeMisc},
        {QStringLiteral("onlySearchExpunged"), onlySearchExpunged},
        {QStringLiteral("onlyWithTorrents"), onlyWithTorrents},
        {QStringLiteral("pageAtLeast"), pageAtLeast},
        {QStringLiteral("pageAtMost"), pageAtMost},
        {QStringLiteral("minimumRating"), minimumRating},
        {QStringLiteral("disableLanguageFilter"), disableLanguageFilter},
        {QStringLiteral("disableUploaderFilter"), disableUploaderFilter},
        {QStringLiteral("disableTagFilter"), disableTagFilter},
        {QStringLiteral("favCat"), favCat},
    };
}

QJsonObject SearchConfig::toJson() const {
    return QJsonObject::fromVariantMap(toVariantMap());
}

SearchConfig SearchConfig::fromJson(const QJsonObject& obj) {
    return fromVariantMap(obj.toVariantMap());
}

SearchConfig SearchConfig::fromVariantMap(const QVariantMap& m) {
    SearchConfig c;
    c.searchType = m.value(QStringLiteral("searchType"), QStringLiteral("gallery")).toString();
    c.keyword = m.value(QStringLiteral("keyword")).toString();
    c.language = m.value(QStringLiteral("language")).toString();
    c.includeDoujinshi = m.value(QStringLiteral("includeDoujinshi"), true).toBool();
    c.includeManga = m.value(QStringLiteral("includeManga"), true).toBool();
    c.includeArtistCG = m.value(QStringLiteral("includeArtistCG"), true).toBool();
    c.includeGameCG = m.value(QStringLiteral("includeGameCG"), true).toBool();
    c.includeWestern = m.value(QStringLiteral("includeWestern"), true).toBool();
    c.includeNonH = m.value(QStringLiteral("includeNonH"), true).toBool();
    c.includeImageSet = m.value(QStringLiteral("includeImageSet"), true).toBool();
    c.includeCosplay = m.value(QStringLiteral("includeCosplay"), true).toBool();
    c.includeAsianPorn = m.value(QStringLiteral("includeAsianPorn"), true).toBool();
    c.includeMisc = m.value(QStringLiteral("includeMisc"), true).toBool();
    c.onlySearchExpunged = m.value(QStringLiteral("onlySearchExpunged"), false).toBool();
    c.onlyWithTorrents = m.value(QStringLiteral("onlyWithTorrents"), false).toBool();
    c.pageAtLeast = m.value(QStringLiteral("pageAtLeast"), 0).toInt();
    c.pageAtMost = m.value(QStringLiteral("pageAtMost"), 0).toInt();
    c.minimumRating = m.value(QStringLiteral("minimumRating"), 1).toInt();
    c.disableLanguageFilter = m.value(QStringLiteral("disableLanguageFilter"), false).toBool();
    c.disableUploaderFilter = m.value(QStringLiteral("disableUploaderFilter"), false).toBool();
    c.disableTagFilter = m.value(QStringLiteral("disableTagFilter"), false).toBool();
    c.favCat = m.value(QStringLiteral("favCat"), -1).toInt();
    return c;
}

bool ClientFilter::matches(const Gallery& g) const {
    if (!categories.isEmpty()) {
        bool catOk = false;
        for (const QString& cat : categories) {
            if (g.category.compare(cat, Qt::CaseInsensitive) == 0) {
                catOk = true;
                break;
            }
        }
        if (!catOk) return false;
    }

    if (!language.trimmed().isEmpty()) {
        const QString lang = language.trimmed().toLower();
        bool langOk = g.language.toLower().contains(lang);
        if (!langOk) {
            for (const auto& t : g.tags) {
                if (t.ns == QLatin1String("language") && t.key.toLower().contains(lang)) {
                    langOk = true;
                    break;
                }
            }
        }
        if (!langOk) return false;
    }

    if (!keyword.trimmed().isEmpty()) {
        // Supports space-separated include terms and -exclude terms
        const QStringList terms = keyword.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        QString haystack = (g.title + QLatin1Char(' ') + g.altTitle + QLatin1Char(' ') + g.uploader).toLower();
        for (const auto& t : g.tags) {
            haystack += QLatin1Char(' ') + t.raw().toLower();
            if (!t.translatedKey.isEmpty()) haystack += QLatin1Char(' ') + t.translatedKey.toLower();
        }
        for (const QString& rawTerm : terms) {
            const bool negate = rawTerm.startsWith(QLatin1Char('-')) && rawTerm.size() > 1;
            const QString term = (negate ? rawTerm.mid(1) : rawTerm).toLower();
            const bool found = haystack.contains(term);
            if (negate && found) return false;
            if (!negate && !found) return false;
        }
    }
    return true;
}

QVariantMap ClientFilter::toVariantMap() const {
    return {
        {QStringLiteral("keyword"), keyword},
        {QStringLiteral("language"), language},
        {QStringLiteral("categories"), categories},
    };
}

ClientFilter ClientFilter::fromVariantMap(const QVariantMap& m) {
    ClientFilter f;
    f.keyword = m.value(QStringLiteral("keyword")).toString();
    f.language = m.value(QStringLiteral("language")).toString();
    f.categories = m.value(QStringLiteral("categories")).toStringList();
    return f;
}

QVariantMap XlecxFilter::toVariantMap() const {
    return {
        {QStringLiteral("sort"), sort},
        {QStringLiteral("order"), order},
        {QStringLiteral("categoryId"), categoryId},
        {QStringLiteral("artist"), artist},
        {QStringLiteral("parody"), parody},
        {QStringLiteral("group"), group},
        {QStringLiteral("includeTags"), includeTags},
        {QStringLiteral("excludeTags"), excludeTags},
        {QStringLiteral("keyword"), keyword},
    };
}

XlecxFilter XlecxFilter::fromVariantMap(const QVariantMap& m) {
    XlecxFilter f;
    f.sort = m.value(QStringLiteral("sort"), QStringLiteral("date")).toString();
    f.order = m.value(QStringLiteral("order"), QStringLiteral("desc")).toString();
    f.categoryId = m.value(QStringLiteral("categoryId"), 0).toInt();
    f.artist = m.value(QStringLiteral("artist")).toString();
    f.parody = m.value(QStringLiteral("parody")).toString();
    f.group = m.value(QStringLiteral("group")).toString();
    f.includeTags = m.value(QStringLiteral("includeTags")).toStringList();
    f.excludeTags = m.value(QStringLiteral("excludeTags")).toStringList();
    f.keyword = m.value(QStringLiteral("keyword")).toString();
    return f;
}

} // namespace acervo
