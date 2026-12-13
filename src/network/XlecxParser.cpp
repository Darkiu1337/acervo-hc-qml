#include "XlecxParser.h"
#include "EHParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>

namespace acervo {

QList<XlecxCategoryDef> XlecxParser::categories() {
    return {
        {0, QStringLiteral("Todas")},
        {1, QStringLiteral("Comics")},
        {13, QStringLiteral("Manga")},
        {15, QStringLiteral("Pictures")},
        {3, QStringLiteral("3D comics")},
        {2, QStringLiteral("Anime Parody")},
        {4, QStringLiteral("Cartoon Parody")},
        {10, QStringLiteral("Games Parody")},
        {5, QStringLiteral("Furry")},
        {6, QStringLiteral("Incest")},
        {9, QStringLiteral("Dickgirl")},
        {11, QStringLiteral("Yaoi | Gay")},
        {12, QStringLiteral("Yuri | Lesbian")},
    };
}

QString XlecxParser::categoryLabel(int id) {
    for (const auto& c : categories()) {
        if (c.id == id) return c.label;
    }
    return QStringLiteral("Xlecx");
}

int XlecxParser::categoryIdFromLabel(const QString& label) {
    const QString l = label.trimmed().toLower();
    for (const auto& c : categories()) {
        if (c.id > 0 && c.label.toLower() == l) return c.id;
    }
    return 0;
}

static QString encodeQueryComp(const QString& s) {
    return QString::fromUtf8(QUrl::toPercentEncoding(s));
}

QString XlecxParser::buildFilterPath(const XlecxFilter& f, int page) {
    QMap<QString, QString> kv;
    if (!f.excludeTags.isEmpty()) {
        QStringList enc;
        for (const QString& t : f.excludeTags) enc.append(encodeQueryComp(t));
        kv.insert(QStringLiteral("!n.m.tags"), enc.join(QLatin1Char(',')));
    }
    if (!f.artist.trimmed().isEmpty()) kv.insert(QStringLiteral("artist"), encodeQueryComp(f.artist.trimmed()));
    if (f.categoryId > 0) kv.insert(QStringLiteral("cat"), QString::number(f.categoryId));
    if (!f.group.trimmed().isEmpty()) kv.insert(QStringLiteral("group"), encodeQueryComp(f.group.trimmed()));
    if (!f.includeTags.isEmpty()) {
        QStringList enc;
        for (const QString& t : f.includeTags) enc.append(encodeQueryComp(t));
        kv.insert(QStringLiteral("n.m.tags"), enc.join(QLatin1Char(',')));
    }
    if (!f.parody.trimmed().isEmpty()) kv.insert(QStringLiteral("parody"), encodeQueryComp(f.parody.trimmed()));

    QString path = QStringLiteral("/f/");
    for (auto it = kv.constBegin(); it != kv.constEnd(); ++it) {
        path += it.key() + QLatin1Char('=') + it.value() + QLatin1Char('/');
    }
    const QString sortKey = f.sort.isEmpty() ? QStringLiteral("date") : f.sort;
    const QString orderKey = f.order.isEmpty() ? (sortKey == QLatin1String("title") ? QStringLiteral("asc") : QStringLiteral("desc")) : f.order;
    path += QStringLiteral("sort=%1/order=%2/").arg(sortKey, orderKey);
    if (page > 1) {
        path += QStringLiteral("page/%1/").arg(page);
    }
    return path;
}

QString XlecxParser::detectError(int statusCode, const QString& html) {
    if (html.contains(QStringLiteral("Just a moment")) || html.contains(QStringLiteral("_cf_chl_opt"))) {
        return QStringLiteral("xlecxCloudflare: Proteção Cloudflare ativa no xlecx.one");
    }
    if (html.contains(QStringLiteral("do not have the required permissions"))) {
        return QStringLiteral("xlecxRestricted: Post restrito a membros registrados do xlecx.one");
    }
    if (statusCode >= 400) {
        return QStringLiteral("xlecxNotFound: HTTP %1").arg(statusCode);
    }
    return {};
}

static int parsePageCountFromLabel(const QString& label) {
    const QString s = label.trimmed();
    if (s.isEmpty()) return 0;
    static const QRegularExpression videoRe(QStringLiteral(R"(^\d{1,2}:\d{2}$)"));
    if (videoRe.match(s).hasMatch()) return 0; // Omit video posts
    static const QRegularExpression pagesRe(QStringLiteral(R"((\d+)\s*(?:img|pages?))"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = pagesRe.match(s); m.hasMatch()) return m.captured(1).toInt();
    return 0;
}

GalleryPageResult XlecxParser::parseListing(const QString& html, int currentPage) {
    GalleryPageResult res;
    res.currentPage = currentPage;

    static const QRegularExpression nextRe(QStringLiteral(R"(>\s*Next\s*</a>)"));
    res.hasMore = nextRe.match(html).hasMatch();

    static const QRegularExpression cardRe(QStringLiteral(R"re(<a class="[^"]*thumb--model[^"]*" href="([^"]+)">([\s\S]*?)</a>)re"));
    static const QRegularExpression idRe(QStringLiteral(R"(xlecx\.one/(\d+)(?:-[^/?#]*)?\.html)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression titleRe(QStringLiteral(R"(<h3[^>]*>([\s\S]*?)</h3>)"));
    static const QRegularExpression imgRe(QStringLiteral(R"re(<img[^>]*\b(?:data-src|src)="([^"]+)")re"));
    static const QRegularExpression labelRe(QStringLiteral(R"(thumb__label--time[^>]*>([^<]*)<)"));

    auto it = cardRe.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString href = EHParser::unescapeHtml(m.captured(1));
        const QString inner = m.captured(2);

        const auto idm = idRe.match(href);
        if (!idm.hasMatch()) continue;

        int pageCount = 0;
        if (const auto lm = labelRe.match(inner); lm.hasMatch()) {
            pageCount = parsePageCountFromLabel(lm.captured(1));
        }
        if (pageCount <= 0) continue; // Filter out videos & invalid items

        Gallery g;
        g.source = GallerySource::Xlecx;
        const qint64 extId = idm.captured(1).toLongLong();
        g.gid = kXlecxGidOffset + extId;
        g.token = QStringLiteral("xlecx");
        g.galleryUrl = href;
        g.category = QStringLiteral("Xlecx");
        g.pageCount = pageCount;

        if (const auto tm = titleRe.match(inner); tm.hasMatch()) {
            g.title = EHParser::stripTags(tm.captured(1));
        }
        if (const auto im = imgRe.match(inner); im.hasMatch()) {
            QString u = EHParser::unescapeHtml(im.captured(1));
            if (u.startsWith(QLatin1Char('/'))) u = QStringLiteral("https://xlecx.one") + u;
            g.coverUrl = u;
        }

        if (!g.title.isEmpty()) {
            res.galleries.append(std::move(g));
        }
    }

    return res;
}

static QString upgradeXlecxUrl(QString u) {
    u = EHParser::unescapeHtml(u.trimmed());
    if (u.startsWith(QLatin1Char('/'))) u = QStringLiteral("https://xlecx.one") + u;
    if (u.startsWith(QStringLiteral("http://"))) u.replace(0, 7, QStringLiteral("https://"));
    u.replace(QStringLiteral("/thumbs/"), QStringLiteral("/"));
    return u;
}

std::optional<GalleryDetail> XlecxParser::parseDetail(const QString& html, const QString& sourceUrl, qint64 externalId) {
    GalleryDetail d;
    d.gallery.source = GallerySource::Xlecx;
    d.gallery.gid = kXlecxGidOffset + externalId;
    d.gallery.token = QStringLiteral("xlecx");
    d.gallery.galleryUrl = sourceUrl;
    d.gallery.category = QStringLiteral("Xlecx");

    static const QRegularExpression h1Re(QStringLiteral(R"(<h1[^>]*>([\s\S]*?)</h1>)"));
    if (const auto m = h1Re.match(html); m.hasMatch()) {
        d.gallery.title = EHParser::stripTags(m.captured(1));
    }

    // Extract images (3-tier fallback matching Flutter's XlecxParser)
    QList<QPair<QString, QString>> images; // (fullUrl, thumbUrl)
    QSet<QString> seenPages;
    QSet<QString> seenJsonLdNames;
    static const QRegularExpression tsPrefixRe(QStringLiteral(R"(^\d+_)"));

    auto normalizeThumb = [](const QString& raw, const QString& fallback) {
        QString t = EHParser::unescapeHtml(raw.trimmed());
        if (t.isEmpty()) return fallback;
        if (t.startsWith(QLatin1Char('/'))) t = QStringLiteral("https://xlecx.one") + t;
        if (t.startsWith(QStringLiteral("http://"))) t.replace(0, 7, QStringLiteral("https://"));
        return t;
    };

    auto addImage = [&](const QString& fullRaw, const QString& thumbRaw, bool dedupByLogicalName) {
        const QString full = upgradeXlecxUrl(fullRaw);
        if (full.isEmpty() || !full.contains(QStringLiteral("/uploads/posts/"))) return;
        if (dedupByLogicalName) {
            QString fname = full.mid(full.lastIndexOf(QLatin1Char('/')) + 1).toLower();
            fname.remove(tsPrefixRe);
            if (seenJsonLdNames.contains(fname)) return;
            seenJsonLdNames.insert(fname);
        }
        if (seenPages.contains(full)) return;
        seenPages.insert(full);
        images.append({full, normalizeThumb(thumbRaw, full)});
    };

    // Support both double-quoted and single-quoted HTML attributes
    static const QRegularExpression anchorImgRe(
        QStringLiteral(R"re(<a\s+[^>]*href\s*=\s*(["'])((?:https?://(?:www\.)?xlecx\.one)?/uploads/posts/[^"']+)\1[^>]*>\s*<img([^>]*)>)re"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dataSrcRe(
        QStringLiteral(R"re(\bdata-src\s*=\s*(["'])([^"']+)\1)re"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression srcRe(
        QStringLiteral(R"re((?<![-\w])src\s*=\s*(["'])([^"']+)\1)re"),
        QRegularExpression::CaseInsensitiveOption);

    auto extractImgAttrUrl = [&](const QString& attrs) -> QString {
        if (const auto dm = dataSrcRe.match(attrs); dm.hasMatch()) return dm.captured(2);
        if (const auto sm = srcRe.match(attrs); sm.hasMatch()) return sm.captured(2);
        return {};
    };

    // Tier 1: Gallery anchors <a href="https://xlecx.one/uploads/posts/..."> <img ...>
    auto ait = anchorImgRe.globalMatch(html);
    while (ait.hasNext()) {
        const auto m = ait.next();
        const QString full = m.captured(2);
        const QString thumb = extractImgAttrUrl(m.captured(3));
        addImage(full, thumb, false);
    }

    // Tier 2: Inline images in #content-1 / #content-2 (often single-quoted src/data-src)
    if (images.isEmpty()) {
        static const QRegularExpression inlineImgRe(QStringLiteral(R"(<img([^>]*)>)"),
                                                    QRegularExpression::CaseInsensitiveOption);
        for (const QString& id : {QStringLiteral("id=\"content-1\""), QStringLiteral("id='content-1'"),
                                  QStringLiteral("id=\"content-2\""), QStringLiteral("id='content-2'")}) {
            const int start = html.indexOf(id);
            if (start < 0) continue;
            const int contentStart = html.indexOf(QLatin1Char('>'), start);
            if (contentStart < 0) continue;
            const int end = html.indexOf(QStringLiteral("</div>"), contentStart + 1);
            const QString seg = html.mid(contentStart + 1, (end > contentStart ? end : html.size()) - (contentStart + 1));
            auto iit = inlineImgRe.globalMatch(seg);
            while (iit.hasNext()) {
                const QString u = extractImgAttrUrl(iit.next().captured(1));
                if (u.contains(QStringLiteral("/uploads/posts/"))) {
                    addImage(u, u, false);
                }
            }
            if (!images.isEmpty()) break;
        }
    }

    // Tier 3: JSON-LD fallback (only here dedup timestamp-prefixed duplicate cover uploads)
    if (images.isEmpty()) {
        static const QRegularExpression ldRe(QStringLiteral(R"(<script type="application/ld\+json">([\s\S]*?)</script>)"));
        auto lit = ldRe.globalMatch(html);
        std::function<void(const QJsonValue&)> scan = [&](const QJsonValue& v) {
            if (v.isObject()) {
                const auto o = v.toObject();
                if (o.contains(QStringLiteral("image"))) {
                    const auto iv = o.value(QStringLiteral("image"));
                    if (iv.isString()) addImage(iv.toString(), iv.toString(), true);
                    else if (iv.isArray()) {
                        for (const auto& item : iv.toArray()) {
                            if (item.isString()) addImage(item.toString(), item.toString(), true);
                        }
                    }
                }
                if (o.contains(QStringLiteral("@graph"))) scan(o.value(QStringLiteral("@graph")));
            } else if (v.isArray()) {
                for (const auto& item : v.toArray()) scan(item);
            }
        };
        while (lit.hasNext()) {
            const auto doc = QJsonDocument::fromJson(lit.next().captured(1).toUtf8());
            if (!doc.isNull()) scan(doc.isObject() ? QJsonValue(doc.object()) : QJsonValue(doc.array()));
        }
    }

    if (images.isEmpty()) return std::nullopt;

    for (int i = 0; i < images.size(); ++i) {
        GalleryThumbnail th;
        th.pageIndex = i;
        th.href = images[i].first;
        th.fullUrl = images[i].first;
        th.thumbUrl = images[i].second;
        th.isLarge = true;
        d.thumbnails.append(std::move(th));
    }
    d.gallery.pageCount = static_cast<int>(images.size());
    d.gallery.coverUrl = images.first().second;

    // Metadata rows: Artist, Parody, Group, Tags
    static const QRegularExpression infoRowRe(QStringLiteral(R"(<div>(Artist|Parody|Group|Tags):</div>([\s\S]*?)</div>)"));
    static const QRegularExpression xfLinkRe(QStringLiteral(R"(href="https?://xlecx\.one/xfsearch/[^/]+/([^"]+)/"[^>]*>([\s\S]*?)</a>)"));
    static const QRegularExpression tagLinkRe(QStringLiteral(R"(href="https?://xlecx\.one/tags/([^"]+)/"[^>]*>([\s\S]*?)</a>)"));

    QStringList artists;
    auto rit = infoRowRe.globalMatch(html);
    while (rit.hasNext()) {
        const auto m = rit.next();
        const QString kind = m.captured(1).toLower();
        const QString seg = m.captured(2);
        if (kind == QLatin1String("tags")) {
            auto tit = tagLinkRe.globalMatch(seg);
            while (tit.hasNext()) {
                const auto tm = tit.next();
                GalleryTag t;
                t.ns = QStringLiteral("tag");
                t.key = EHParser::stripTags(tm.captured(2));
                if (!t.key.isEmpty()) d.fullTags.append(std::move(t));
            }
        } else {
            auto xit = xfLinkRe.globalMatch(seg);
            while (xit.hasNext()) {
                const auto xm = xit.next();
                const QString val = EHParser::stripTags(xm.captured(2));
                if (val.isEmpty()) continue;
                if (kind == QLatin1String("artist")) artists.append(val);
                GalleryTag t;
                t.ns = kind;
                t.key = val;
                d.fullTags.append(std::move(t));
            }
        }
    }
    if (!artists.isEmpty()) d.gallery.uploader = artists.join(QStringLiteral(", "));

    // Publish time & categories from data-description
    static const QRegularExpression descRe(QStringLiteral(R"(data-description=(["'])([\s\S]*?)\1)"));
    if (const auto dm = descRe.match(html); dm.hasMatch()) {
        const QString desc = EHParser::unescapeHtml(dm.captured(2));
        const QStringList parts = desc.split(QLatin1Char('|'));
        if (parts.size() >= 2) d.gallery.publishTime = parts.at(1).trimmed();
        if (parts.size() >= 3) {
            const QStringList cats = parts.last().split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString& c : cats) {
                const QString cl = c.trimmed();
                if (!cl.isEmpty()) {
                    GalleryTag t;
                    t.ns = QStringLiteral("category");
                    t.key = cl;
                    d.fullTags.append(std::move(t));
                }
            }
        }
    }

    d.gallery.tags = d.fullTags;
    return d;
}

QList<XlecxTagCatalogEntry> XlecxParser::parseTagCatalog(const QString& html) {
    QList<XlecxTagCatalogEntry> out;
    static const QRegularExpression re(
        QStringLiteral(R"re(<a href="https://xlecx\.one/tags/([^"]+)/"[^>]*title="Publication found:\s*(\d+)"[^>]*>([^<]*)</a>)re"));
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        out.append({m.captured(1), EHParser::unescapeHtml(m.captured(3).trimmed()), m.captured(2).toInt()});
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.count > b.count; });
    return out;
}

bool XlecxParser::isLoggedInHtml(const QString& html) {
    return html.contains(QStringLiteral("header__login-btn--logged"));
}

bool XlecxParser::isGuestHtml(const QString& html) {
    return html.contains(QStringLiteral("js-show-login"));
}

QString XlecxParser::parseLoggedInUsername(const QString& html) {
    static const QRegularExpression re(QStringLiteral(R"(href="(?:https?://xlecx\.one)?/user/([^/"?#]+)/")"));
    if (const auto m = re.match(html); m.hasMatch()) return QUrl::fromPercentEncoding(m.captured(1).toUtf8());
    return {};
}

QString XlecxParser::parseLoginError(const QString& html) {
    static const QRegularExpression re(QStringLiteral(R"(<div[^>]*class="[^"]*message-info__content[^"]*"[^>]*>([\s\S]*?)</div>)"));
    if (const auto m = re.match(html); m.hasMatch()) return EHParser::stripTags(m.captured(1));
    return {};
}

} // namespace acervo
