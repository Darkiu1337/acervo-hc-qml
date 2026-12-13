#include "NHentaiClient.h"
#include "NetworkClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimeZone>
#include <QJsonParseError>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>

namespace acervo {

NHentaiClient::NHentaiClient(NetworkClient* net, QObject* parent) : QObject(parent), m_net(net) {}

std::optional<qint64> NHentaiClient::tryParseDirectCode(const QString& input) {
    const QString s = input.trimmed();
    static const QRegularExpression codeRe(QStringLiteral(R"(^#?(\d{1,8})$)"));
    if (const auto m = codeRe.match(s); m.hasMatch()) {
        const qint64 id = m.captured(1).toLongLong();
        if (id > 0) return id;
    }
    if (const auto parsed = ParsedGalleryUrl::tryParse(s); parsed.has_value() && parsed->source == GallerySource::NHentai) {
        return parsed->externalId;
    }
    return std::nullopt;
}

QString NHentaiClient::buildEffectiveQuery(const QString& query, const QString& language, const QString& sort) {
    QString q = query.trimmed();
    QString langClause;
    const QString l = language.trimmed().toLower();
    if (l == QLatin1String("english") || l == QLatin1String("japanese") || l == QLatin1String("chinese")) {
        langClause = QStringLiteral("language:") + l;
    }
    if (!langClause.isEmpty() && !q.contains(langClause, Qt::CaseInsensitive)) {
        if (!q.isEmpty()) q += QLatin1Char(' ');
        q += langClause;
    }
    if (q.isEmpty() && sort != QLatin1String("date") && !sort.isEmpty()) {
        return QStringLiteral("*");
    }
    return q;
}

QString NHentaiClient::resolveHost(const QString& path, const QStringList& hosts, qint64 seed) {
    if (path.isEmpty()) return {};
    if (path.startsWith(QStringLiteral("http://")) || path.startsWith(QStringLiteral("https://"))) return path;
    QString clean = path;
    while (clean.startsWith(QLatin1Char('/'))) clean.remove(0, 1);
    if (hosts.isEmpty()) return QStringLiteral("https://i1.nhentai.net/") + clean;
    const qint64 idx = qAbs(seed) % hosts.size();
    return hosts.at(static_cast<int>(idx)) + QLatin1Char('/') + clean;
}

void NHentaiClient::ensureCdnLoaded(std::function<void()> onReady) {
    if (m_cdnLoaded) {
        if (onReady) onReady();
        return;
    }
    if (onReady) m_cdnWaiters.append(std::move(onReady));
    if (m_cdnLoading) return;
    m_cdnLoading = true;

    QPointer<NHentaiClient> self(this);
    getJsonWithRetry(QUrl(QStringLiteral("https://nhentai.net/api/v2/cdn")), false,
                     [self](QByteArray body, QString err) {
                         if (!self) return;
                         self->m_cdnLoading = false;
                         if (err.isEmpty()) {
                             QJsonParseError pe;
                             const auto doc = QJsonDocument::fromJson(body, &pe);
                             if (pe.error == QJsonParseError::NoError && doc.isObject()) {
                                 const auto o = doc.object();
                                 auto readHosts = [](const QJsonArray& arr) {
                                     QStringList out;
                                     for (const auto& v : arr) {
                                         QString s = v.toString().trimmed();
                                         if (!s.isEmpty()) {
                                             if (!s.startsWith(QStringLiteral("http"))) s = QStringLiteral("https://") + s;
                                             while (s.endsWith(QLatin1Char('/'))) s.chop(1);
                                             out.append(s);
                                         }
                                     }
                                     return out;
                                 };
                                 const auto img = readHosts(o.value(QStringLiteral("image_servers")).toArray());
                                 const auto th = readHosts(o.value(QStringLiteral("thumb_servers")).toArray());
                                 if (!img.isEmpty()) self->m_imageServers = img;
                                 if (!th.isEmpty()) self->m_thumbServers = th;
                                 self->m_cdnLoaded = true;
                             }
                         }
                         auto waiters = std::move(self->m_cdnWaiters);
                         self->m_cdnWaiters.clear();
                         for (auto& fn : waiters) {
                             if (fn) fn();
                         }
                     });
}

void NHentaiClient::getJsonWithRetry(const QUrl& url, bool retried,
                                     std::function<void(QByteArray body, QString error)> cb) {
    RequestOptions opts;
    opts.headers = {
        {QStringLiteral("Accept"), QStringLiteral("application/json")},
        {QStringLiteral("Accept-Language"), QStringLiteral("en-US,en;q=0.9")},
    };
    m_net->get(url, opts, [this, url, retried, cb = std::move(cb)](HttpResponse resp) mutable {
        if (resp.statusCode == 429 && !retried) {
            QTimer::singleShot(900, this, [this, url, cb = std::move(cb)]() mutable {
                getJsonWithRetry(url, true, std::move(cb));
            });
            return;
        }
        if (!resp.ok()) {
            cb({}, resp.errorString.isEmpty() ? QStringLiteral("nhentai HTTP %1").arg(resp.statusCode) : resp.errorString);
            return;
        }
        cb(resp.body, {});
    });
}

static QString normalizeNHentaiCategory(const QString& raw) {
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("doujinshi")) return QStringLiteral("Doujinshi");
    if (s == QLatin1String("manga")) return QStringLiteral("Manga");
    if (s == QLatin1String("artistcg") || s == QLatin1String("artist cg")) return QStringLiteral("Artist CG");
    if (s == QLatin1String("gamecg") || s == QLatin1String("game cg")) return QStringLiteral("Game CG");
    if (s == QLatin1String("imageset") || s == QLatin1String("image set")) return QStringLiteral("Image Set");
    if (s == QLatin1String("western")) return QStringLiteral("Western");
    if (s == QLatin1String("cosplay")) return QStringLiteral("Cosplay");
    if (s == QLatin1String("non-h")) return QStringLiteral("Non-H");
    if (s == QLatin1String("misc")) return QStringLiteral("Misc");
    return QStringLiteral("nhentai");
}

static Gallery summaryFromJson(const QJsonObject& o, const QStringList& thumbServers) {
    Gallery g;
    g.source = GallerySource::NHentai;
    const qint64 id = o.value(QStringLiteral("id")).toVariant().toLongLong();
    g.gid = kNHentaiGidOffset + id;
    g.token = QStringLiteral("nhentai");
    g.galleryUrl = QStringLiteral("https://nhentai.net/g/%1/").arg(id);
    g.title = o.value(QStringLiteral("english_title")).toString();
    g.altTitle = o.value(QStringLiteral("japanese_title")).toString();
    if (g.title.isEmpty()) g.title = o.value(QStringLiteral("pretty_title")).toString();
    if (g.title.isEmpty()) g.title = g.altTitle;
    g.category = QStringLiteral("nhentai");
    g.pageCount = o.value(QStringLiteral("num_pages")).toInt();
    g.nhentaiFavorites = o.value(QStringLiteral("num_favorites")).toInt();
    g.coverWidth = o.value(QStringLiteral("thumbnail_width")).toInt(250);
    g.coverHeight = o.value(QStringLiteral("thumbnail_height")).toInt(350);
    const QString thumbPath = o.value(QStringLiteral("thumbnail")).toString();
    if (!thumbPath.isEmpty()) {
        QString clean = thumbPath;
        while (clean.startsWith(QLatin1Char('/'))) clean.remove(0, 1);
        if (clean.startsWith(QStringLiteral("http"))) g.coverUrl = clean;
        else if (!thumbServers.isEmpty()) g.coverUrl = thumbServers.at(static_cast<int>(qAbs(id) % thumbServers.size())) + QLatin1Char('/') + clean;
    }
    return g;
}

GalleryPageResult NHentaiClient::parseSearchJson(const QByteArray& json, int currentPage,
                                                 const QStringList& thumbServers) {
    GalleryPageResult res;
    res.currentPage = currentPage;
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return res;
    const auto root = doc.object();
    res.totalPages = root.value(QStringLiteral("num_pages")).toInt(1);
    const int total = root.value(QStringLiteral("total")).toInt();
    if (total > 0) res.totalCountText = QStringLiteral("%1 resultados").arg(total);

    for (const auto& v : root.value(QStringLiteral("result")).toArray()) {
        if (v.isObject()) {
            const auto obj = v.toObject();
            if (obj.value(QStringLiteral("id")).toVariant().toLongLong() <= 0) continue;
            res.galleries.append(summaryFromJson(obj, thumbServers));
        }
    }
    res.hasMore = (currentPage < res.totalPages && !res.galleries.isEmpty());
    return res;
}

std::optional<GalleryDetail> NHentaiClient::parseDetailJson(const QByteArray& json,
                                                            const QStringList& imageServers,
                                                            const QStringList& thumbServers) {
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return std::nullopt;
    const auto o = doc.object();
    const qint64 id = o.value(QStringLiteral("id")).toVariant().toLongLong();
    if (id <= 0) return std::nullopt;

    GalleryDetail d;
    d.gallery.source = GallerySource::NHentai;
    d.gallery.gid = kNHentaiGidOffset + id;
    d.gallery.token = QStringLiteral("nhentai");
    d.gallery.galleryUrl = QStringLiteral("https://nhentai.net/g/%1/").arg(id);
    d.gallery.category = QStringLiteral("nhentai");

    const auto titleObj = o.value(QStringLiteral("title")).toObject();
    d.gallery.title = titleObj.value(QStringLiteral("english")).toString();
    d.gallery.altTitle = titleObj.value(QStringLiteral("japanese")).toString();
    if (d.gallery.title.isEmpty()) d.gallery.title = titleObj.value(QStringLiteral("pretty")).toString(d.gallery.altTitle);

    const qint64 uploadSec = o.value(QStringLiteral("upload_date")).toVariant().toLongLong();
    if (uploadSec > 0) {
        d.gallery.publishTime = QDateTime::fromSecsSinceEpoch(uploadSec, QTimeZone::utc()).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    }

    d.gallery.pageCount = o.value(QStringLiteral("num_pages")).toInt();
    d.gallery.nhentaiFavorites = o.value(QStringLiteral("num_favorites")).toInt();
    d.favoriteCount = d.gallery.nhentaiFavorites;

    const QString coverPath = o.value(QStringLiteral("cover")).toObject().value(QStringLiteral("path")).toString();
    const QString thumbPath = o.value(QStringLiteral("thumbnail")).toObject().value(QStringLiteral("path")).toString();
    d.gallery.coverUrl = resolveHost(!coverPath.isEmpty() ? coverPath : thumbPath, thumbServers, id);

    QStringList artists;
    for (const auto& tv : o.value(QStringLiteral("tags")).toArray()) {
        const auto to = tv.toObject();
        GalleryTag t;
        const QString type = to.value(QStringLiteral("type")).toString();
        t.ns = (type == QLatin1String("tag")) ? QStringLiteral("misc") : type;
        t.key = to.value(QStringLiteral("name")).toString();
        t.count = to.value(QStringLiteral("count")).toInt();
        if (type == QLatin1String("category")) {
            d.gallery.category = normalizeNHentaiCategory(t.key);
        } else if (type == QLatin1String("language") && t.key != QLatin1String("translated")) {
            d.gallery.language = t.key;
        } else if (type == QLatin1String("artist")) {
            artists.append(t.key);
        }
        d.fullTags.append(std::move(t));
    }
    if (!artists.isEmpty()) d.gallery.uploader = artists.join(QStringLiteral(", "));
    d.gallery.tags = d.fullTags;

    const auto pages = o.value(QStringLiteral("pages")).toArray();
    for (int i = 0; i < pages.size(); ++i) {
        const auto po = pages.at(i).toObject();
        const int num = po.value(QStringLiteral("number")).toInt(i + 1);
        GalleryThumbnail th;
        th.pageIndex = i;
        th.fullUrl = resolveHost(po.value(QStringLiteral("path")).toString(), imageServers, id + num);
        th.href = th.fullUrl;
        const QString pth = po.value(QStringLiteral("thumbnail")).toString();
        th.thumbUrl = pth.isEmpty() ? th.fullUrl : resolveHost(pth, thumbServers, id + num);
        th.width = po.value(QStringLiteral("width")).toInt();
        th.height = po.value(QStringLiteral("height")).toInt();
        th.isLarge = true;
        d.thumbnails.append(std::move(th));
    }
    if (d.gallery.pageCount <= 0) d.gallery.pageCount = static_cast<int>(d.thumbnails.size());

    return d;
}

void NHentaiClient::fetchGalleries(const QString& query, const QString& sort, const QString& language, int page,
                                   std::function<void(GalleryPageResult, QString error)> cb) {
    ensureCdnLoaded([this, query, sort, language, page, cb = std::move(cb)]() mutable {
        const int p = qMax(1, page);
        const QString effectiveQuery = buildEffectiveQuery(query, language, sort);
        QUrl url;
        QUrlQuery q;
        if (effectiveQuery.isEmpty() && (sort.isEmpty() || sort == QLatin1String("date"))) {
            url = QUrl(QStringLiteral("https://nhentai.net/api/v2/galleries"));
            q.addQueryItem(QStringLiteral("page"), QString::number(p));
        } else {
            url = QUrl(QStringLiteral("https://nhentai.net/api/v2/search"));
            q.addQueryItem(QStringLiteral("query"), effectiveQuery.isEmpty() ? QStringLiteral("*") : effectiveQuery);
            q.addQueryItem(QStringLiteral("sort"), sort.isEmpty() ? QStringLiteral("date") : sort);
            q.addQueryItem(QStringLiteral("page"), QString::number(p));
        }
        url.setQuery(q);

        getJsonWithRetry(url, false, [this, p, cb = std::move(cb)](QByteArray body, QString err) {
            if (!err.isEmpty()) { cb({}, err); return; }
            cb(parseSearchJson(body, p, m_thumbServers), {});
        });
    });
}

void NHentaiClient::fetchDetail(qint64 externalId,
                                std::function<void(std::optional<GalleryDetail>, QString error)> cb) {
    ensureCdnLoaded([this, externalId, cb = std::move(cb)]() mutable {
        const QUrl url(QStringLiteral("https://nhentai.net/api/v2/galleries/%1").arg(externalId));
        getJsonWithRetry(url, false, [this, externalId, cb = std::move(cb)](QByteArray body, QString err) mutable {
            if (!err.isEmpty()) { cb(std::nullopt, err); return; }
            auto detail = parseDetailJson(body, m_imageServers, m_thumbServers);
            if (!detail.has_value()) {
                cb(std::nullopt, QStringLiteral("Galeria nhentai #%1 não encontrada").arg(externalId));
                return;
            }
            // Fetch related galleries in parallel / follow-up
            auto dVal = *detail;
            fetchRelated(externalId, [dVal = std::move(dVal), cb = std::move(cb)](QList<Gallery> related, QString) mutable {
                dVal.relatedGalleries = std::move(related);
                cb(std::move(dVal), {});
            });
        });
    });
}

void NHentaiClient::fetchRelated(qint64 externalId,
                                 std::function<void(QList<Gallery>, QString error)> cb) {
    const QUrl url(QStringLiteral("https://nhentai.net/api/v2/galleries/%1/related").arg(externalId));
    getJsonWithRetry(url, false, [this, cb = std::move(cb)](QByteArray body, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        const auto res = parseSearchJson(body, 1, m_thumbServers);
        cb(res.galleries, {});
    });
}

} // namespace acervo
