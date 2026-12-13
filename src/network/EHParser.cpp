#include "EHParser.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimeZone>

namespace acervo {

QString EHParser::unescapeHtml(const QString& input) {
    if (!input.contains(QLatin1Char('&'))) return input;

    static const QRegularExpression entityRe(
        QStringLiteral(R"(&(amp|lt|gt|quot|apos|nbsp|#(\d+)|#x([0-9a-fA-F]+));)"));
    QString res;
    res.reserve(input.size());
    int last = 0;
    auto it = entityRe.globalMatch(input);
    while (it.hasNext()) {
        const auto m = it.next();
        res += input.mid(last, m.capturedStart() - last);
        const QString name = m.captured(1);
        if (name == QLatin1String("amp")) res += QLatin1Char('&');
        else if (name == QLatin1String("lt")) res += QLatin1Char('<');
        else if (name == QLatin1String("gt")) res += QLatin1Char('>');
        else if (name == QLatin1String("quot")) res += QLatin1Char('"');
        else if (name == QLatin1String("apos")) res += QLatin1Char('\'');
        else if (name == QLatin1String("nbsp")) res += QLatin1Char(' ');
        else {
            bool ok = false;
            char32_t cp = 0;
            if (!m.captured(2).isEmpty()) cp = m.captured(2).toUInt(&ok, 10);
            else if (!m.captured(3).isEmpty()) cp = m.captured(3).toUInt(&ok, 16);
            if (ok && cp > 0 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                res += QString::fromUcs4(&cp, 1);
            } else {
                res += m.captured(0);
            }
        }
        last = m.capturedEnd();
    }
    res += input.mid(last);
    return res;
}

QString EHParser::stripTags(const QString& html) {
    static const QRegularExpression brRe(QStringLiteral(R"(<br\s*/?>)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tagRe(QStringLiteral(R"(<[^>]+>)"));
    QString s = html;
    s.replace(brRe, QStringLiteral("\n"));
    s.remove(tagRe);
    return unescapeHtml(s).trimmed();
}

QString EHParser::detectSiteError(int statusCode, const QString& html) {
    if (statusCode == 403) return QStringLiteral("Cloudflare / HTTP 403 bloqueou a requisição");
    if (html.trimmed().isEmpty() || html.startsWith(QStringLiteral("GIF87a")) || html.startsWith(QStringLiteral("GIF89a"))) {
        return QStringLiteral("Resposta vazia (Sad Panda / ExHentai requer login e cookie igneous válido)");
    }
    if (html.startsWith(QStringLiteral("Your IP address")) || html.startsWith(QStringLiteral("This IP address"))) {
        return html.left(240).trimmed();
    }
    if (html.startsWith(QStringLiteral("You have exceeded your image"))) {
        return QStringLiteral("Limite de imagens do E-Hentai excedido");
    }
    if (html.contains(QStringLiteral("Page load has been aborted due to a fatal error"))) {
        return QStringLiteral("Erro interno do servidor E-Hentai");
    }
    if (statusCode == 404) {
        if (html.contains(QStringLiteral("This gallery has been removed"))) {
            return QStringLiteral("Esta galeria foi removida");
        }
        static const QRegularExpression copyRe(QStringLiteral(R"(This gallery is unavailable due to a copyright claim by ([^.<]+))"));
        if (const auto m = copyRe.match(html); m.hasMatch()) {
            return QStringLiteral("Indisponível por direitos autorais (%1)").arg(m.captured(1).trimmed());
        }
        return QStringLiteral("Galeria não encontrada (404)");
    }
    return {};
}

double EHParser::parseRatingFromStyle(const QString& style) {
    static const QRegularExpression pxRe(QStringLiteral(R"((-?\d+)px\s+(-?\d+)px)"));
    const auto m = pxRe.match(style);
    if (!m.hasMatch()) return 0.0;
    const int x = m.captured(1).toInt();
    const int y = m.captured(2).toInt();
    double r = 5.0 - (static_cast<double>(-x) / 16.0);
    if (y == -21) r -= 0.5;
    return qBound(0.0, r, 5.0);
}

int EHParser::favoriteIndexFromBorderColor(const QString& hex3) {
    const QString h = hex3.toLower();
    if (h == QLatin1String("000")) return 0;
    if (h == QLatin1String("f00")) return 1;
    if (h == QLatin1String("fa0")) return 2;
    if (h == QLatin1String("dd0")) return 3;
    if (h == QLatin1String("080")) return 4;
    if (h == QLatin1String("9f4")) return 5;
    if (h == QLatin1String("4bf")) return 6;
    if (h == QLatin1String("00f")) return 7;
    if (h == QLatin1String("508")) return 8;
    if (h == QLatin1String("e8e")) return 9;
    return -1;
}

static QString detectLanguageFromTags(const QList<GalleryTag>& tags) {
    for (const auto& t : tags) {
        if (t.ns == QLatin1String("language") && t.key != QLatin1String("translated") && t.key != QLatin1String("rewrite")) {
            return t.key;
        }
    }
    return {};
}

GalleryPageResult EHParser::parseGalleryList(const QString& html, bool isEx, bool isRanklist) {
    GalleryPageResult res;

    // Pagination links
    static const QRegularExpression nextRe(QStringLiteral(R"(id="unext"[^>]*href="[^"]*next=([\d-]+))"));
    static const QRegularExpression prevRe(QStringLiteral(R"(id="uprev"[^>]*href="[^"]*prev=([\d-]+))"));
    if (const auto m = nextRe.match(html); m.hasMatch()) {
        res.nextGid = m.captured(1);
        res.hasMore = !res.nextGid.isEmpty();
    }
    if (const auto m = prevRe.match(html); m.hasMatch()) {
        res.prevGid = m.captured(1);
    }

    static const QRegularExpression countRe(QStringLiteral(R"(<div class="searchtext">\s*<p>([^<]+)</p>)"));
    if (const auto m = countRe.match(html); m.hasMatch()) {
        res.totalCountText = unescapeHtml(m.captured(1).trimmed());
    }

    if (isRanklist) {
        static const QRegularExpression pttPageRe(QStringLiteral(R"(toplist\.php\?tl=\d+&amp;p=(\d+))"));
        int maxPage = 0;
        auto pit = pttPageRe.globalMatch(html);
        while (pit.hasNext()) {
            maxPage = qMax(maxPage, pit.next().captured(1).toInt());
        }
        res.totalPages = maxPage + 1;
    }

    // Favorite sort order
    static const QRegularExpression favSortRe(QStringLiteral(R"(<option[^>]*selected="selected"[^>]*>([^<]+)</option>)"));
    if (const auto m = favSortRe.match(html); m.hasMatch()) {
        res.favoriteSortOrder = m.captured(1).trimmed();
    }

    const bool isThumbnailGrid = html.contains(QStringLiteral("class=\"itg gld\""));

    if (isThumbnailGrid) {
        static const QRegularExpression cardRe(QStringLiteral(R"(<div class="gl1t">([\s\S]*?)</div>\s*</div>\s*</div>)"));
        static const QRegularExpression hrefRe(QStringLiteral(R"re(href="(https://e[-x]hentai\.org/g/(\d+)/([a-z0-9]{10})/?)")re"));
        static const QRegularExpression titleRe(QStringLiteral(R"(class="gl4t[^"]*"[^>]*>([\s\S]*?)</div>)"));
        static const QRegularExpression imgRe(QStringLiteral(R"re(<img[^>]*\b(?:data-src|src)="([^"]+)"[^>]*>)re"));
        static const QRegularExpression catRe(QStringLiteral(R"(class="cs [^"]*"[^>]*>([^<]+)<)"));
        static const QRegularExpression pagesRe(QStringLiteral(R"((\d+)\s+pages?)"));
        static const QRegularExpression irRe(QStringLiteral(R"re(class="(ir[^"]*)"\s*style="([^"]+)")re"));
        static const QRegularExpression timeRe(QStringLiteral(R"(id="posted_\d+"[^>]*>([^<]+)<)"));

        // Split by <div class="gl1t">
        const QStringList blocks = html.split(QStringLiteral("<div class=\"gl1t\">"));
        for (int i = 1; i < blocks.size(); ++i) {
            const QString& b = blocks[i];
            const auto hm = hrefRe.match(b);
            if (!hm.hasMatch()) continue;

            Gallery g;
            g.source = GallerySource::EH;
            g.galleryUrl = hm.captured(1);
            g.gid = hm.captured(2).toLongLong();
            g.token = hm.captured(3);
            if (const auto tm = titleRe.match(b); tm.hasMatch()) g.title = stripTags(tm.captured(1));
            if (const auto im = imgRe.match(b); im.hasMatch()) g.coverUrl = unescapeHtml(im.captured(1));
            if (const auto cm = catRe.match(b); cm.hasMatch()) g.category = cm.captured(1).trimmed();
            if (const auto pm = pagesRe.match(b); pm.hasMatch()) g.pageCount = pm.captured(1).toInt();
            if (const auto rm = irRe.match(b); rm.hasMatch()) {
                g.rating = parseRatingFromStyle(rm.captured(2));
                g.hasRated = rm.captured(1).trimmed().contains(QLatin1Char(' '));
            }
            if (const auto tim = timeRe.match(b); tim.hasMatch()) g.publishTime = tim.captured(1).trimmed();
            res.galleries.append(std::move(g));
        }
        return res;
    }

    // Table modes: Compact (gltc), Extended (glte), Minimal (gltm)
    static const QRegularExpression rowRe(QStringLiteral(R"(<tr[^>]*>([\s\S]*?)</tr>)"));
    static const QRegularExpression urlRe(QStringLiteral(R"re(href="(https://e[-x]hentai\.org/g/(\d+)/([a-z0-9]{10})/?)")re"));
    static const QRegularExpression titleRe(QStringLiteral(R"(class="glink"[^>]*>([\s\S]*?)</div>)"));
    static const QRegularExpression catRe(QStringLiteral(R"re(class="cn[^"]*"[^>]*>([^<]+)<)re"));
    static const QRegularExpression catMinRe(QStringLiteral(R"re(class="gl1m glcat"[^>]*>\s*<div[^>]*>([^<]+)<)re"));
    static const QRegularExpression imgDataSrcRe(QStringLiteral(R"re(<img[^>]*\bdata-src="([^"]+)")re"));
    static const QRegularExpression imgSrcRe(QStringLiteral(R"re(<img[^>]*\bsrc="([^"]+)")re"));
    static const QRegularExpression imgStyleRe(QStringLiteral(R"(style="height:(\d+)px;width:(\d+)px")"));
    static const QRegularExpression pagesRe(QStringLiteral(R"(<div>(\d+)\s+pages?</div>)"));
    static const QRegularExpression irRe(QStringLiteral(R"re(class="(ir[^"]*)"\s*style="([^"]+)")re"));
    static const QRegularExpression uploaderRe(QStringLiteral(R"(href="https://e[-x]hentai\.org/uploader/[^"]+"[^>]*>([^<]+)</a>)"));
    static const QRegularExpression postedRe(QStringLiteral(R"(id="posted_\d+"([^>]*)>([\s\S]*?)</div>)"));
    static const QRegularExpression favColorRe(QStringLiteral(R"(border-color:#([0-9a-fA-F]{3}))"));
    static const QRegularExpression favTitleRe(QStringLiteral(R"re(title="([^"]+)")re"));
    static const QRegularExpression tagRe(QStringLiteral(R"re(class="gt[lw]?"[^>]*title="([^"]+)"([^>]*)>)re"));
    static const QRegularExpression tagColorRe(QStringLiteral(R"(color:#([0-9a-fA-F]{3,6}))"));

    auto rit = rowRe.globalMatch(html);
    while (rit.hasNext()) {
        const QString row = rit.next().captured(1);
        if (row.contains(QStringLiteral("<th"))) continue;

        const auto um = urlRe.match(row);
        if (!um.hasMatch()) continue;

        Gallery g;
        g.source = GallerySource::EH;
        g.galleryUrl = um.captured(1);
        if (!g.galleryUrl.endsWith(QLatin1Char('/'))) g.galleryUrl += QLatin1Char('/');
        g.gid = um.captured(2).toLongLong();
        g.token = um.captured(3);

        if (const auto tm = titleRe.match(row); tm.hasMatch()) {
            g.title = stripTags(tm.captured(1));
        }

        if (const auto cm = catRe.match(row); cm.hasMatch()) {
            g.category = cm.captured(1).trimmed();
        } else if (const auto cm2 = catMinRe.match(row); cm2.hasMatch()) {
            g.category = cm2.captured(1).trimmed();
        }

        if (const auto im = imgDataSrcRe.match(row); im.hasMatch()) {
            g.coverUrl = unescapeHtml(im.captured(1));
        } else if (const auto im2 = imgSrcRe.match(row); im2.hasMatch()) {
            g.coverUrl = unescapeHtml(im2.captured(1));
        }
        if (g.coverUrl.startsWith(QLatin1Char('/'))) {
            g.coverUrl = (isEx ? QStringLiteral("https://exhentai.org") : QStringLiteral("https://e-hentai.org")) + g.coverUrl;
        }

        if (const auto sm = imgStyleRe.match(row); sm.hasMatch()) {
            g.coverHeight = sm.captured(1).toInt();
            g.coverWidth = sm.captured(2).toInt();
        }

        if (const auto pm = pagesRe.match(row); pm.hasMatch()) {
            g.pageCount = pm.captured(1).toInt();
        }

        if (const auto rm = irRe.match(row); rm.hasMatch()) {
            g.rating = parseRatingFromStyle(rm.captured(2));
            g.hasRated = rm.captured(1).trimmed().contains(QLatin1Char(' '));
        }

        if (const auto upm = uploaderRe.match(row); upm.hasMatch()) {
            g.uploader = unescapeHtml(upm.captured(1).trimmed());
        }

        if (const auto pom = postedRe.match(row); pom.hasMatch()) {
            const QString attrs = pom.captured(1);
            const QString inner = pom.captured(2);
            g.isExpunged = inner.contains(QStringLiteral("<s>"));
            g.publishTime = stripTags(inner);
            if (const auto fcm = favColorRe.match(attrs); fcm.hasMatch()) {
                g.favoriteTagIndex = favoriteIndexFromBorderColor(fcm.captured(1));
                g.isFavorite = (g.favoriteTagIndex >= 0);
                if (const auto ftm = favTitleRe.match(attrs); ftm.hasMatch()) {
                    g.favoriteTagName = unescapeHtml(ftm.captured(1));
                }
            }
        }

        auto tit = tagRe.globalMatch(row);
        while (tit.hasNext()) {
            const auto tm = tit.next();
            const QString rawTag = unescapeHtml(tm.captured(1));
            GalleryTag tag;
            const int colon = rawTag.indexOf(QLatin1Char(':'));
            if (colon > 0) {
                tag.ns = rawTag.left(colon);
                tag.key = rawTag.mid(colon + 1);
            } else {
                tag.ns = QStringLiteral("temp");
                tag.key = rawTag;
            }
            if (const auto tcm = tagColorRe.match(tm.captured(2)); tcm.hasMatch()) {
                tag.color = QLatin1Char('#') + tcm.captured(1);
            }
            g.tags.append(std::move(tag));
        }
        g.language = detectLanguageFromTags(g.tags);

        if (!g.title.isEmpty()) {
            res.galleries.append(std::move(g));
        }
    }

    return res;
}

QList<GalleryThumbnail> EHParser::parseThumbnails(const QString& html, qint64 gid, bool isEx, int startPageIndex) {
    QList<GalleryThumbnail> out;
    const QString baseHost = isEx ? QStringLiteral("https://exhentai.org") : QStringLiteral("https://e-hentai.org");

    const int gdtStart = html.indexOf(QStringLiteral("id=\"gdt\""));
    if (gdtStart < 0) return out;
    int gdtEnd = html.indexOf(QStringLiteral("<div class=\"gtb\""), gdtStart);
    if (gdtEnd < 0) gdtEnd = html.indexOf(QStringLiteral("id=\"cdiv\""), gdtStart);
    if (gdtEnd < 0) gdtEnd = html.size();
    const QString gdt = html.mid(gdtStart, gdtEnd - gdtStart);

    // Supports both post-2024-10-15 layout and legacy .gdtm/.gdtl layouts
    static const QRegularExpression anchorRe(QStringLiteral(R"re(<a\s+href="([^"]+)"[^>]*>([\s\S]*?)</a>)re"));
    static const QRegularExpression orghashRe(QStringLiteral(R"re(data-orghash="([^"]+)")re"));
    static const QRegularExpression urlRe(QStringLiteral(R"(url\(([^)]+)\))"));
    static const QRegularExpression offsetRe(QStringLiteral(R"(\)\s*(?:-(\d+)px|0(?:px)?)\s+(?:-(\d+)px|0(?:px)?))"));
    static const QRegularExpression widthRe(QStringLiteral(R"(width:(\d+)px)"));
    static const QRegularExpression heightRe(QStringLiteral(R"(height:(\d+)px)"));
    static const QRegularExpression imgSrcRe(QStringLiteral(R"re(<img[^>]*src="([^"]+)")re"));
    static const QRegularExpression mpvRe(QStringLiteral(R"((.+?)/mpv/(\d+)/[^#]*#page(\d+))"));

    int idx = startPageIndex;
    auto it = anchorRe.globalMatch(gdt);
    while (it.hasNext()) {
        const auto m = it.next();
        QString href = unescapeHtml(m.captured(1));
        const QString inner = m.captured(2);
        if (!href.contains(QStringLiteral("/s/")) && !href.contains(QStringLiteral("/mpv/"))) {
            continue;
        }

        GalleryThumbnail th;
        th.pageIndex = idx;
        if (const auto om = orghashRe.match(inner); om.hasMatch()) {
            th.originImageHash = om.captured(1);
        }

        // Convert MPV href into regular /s/ page URL when data-orghash is present
        if (href.contains(QStringLiteral("/mpv/")) && th.originImageHash.size() >= 10) {
            if (const auto mpvm = mpvRe.match(href); mpvm.hasMatch()) {
                href = QStringLiteral("%1/s/%2/%3-%4")
                           .arg(mpvm.captured(1), th.originImageHash.left(10))
                           .arg(gid)
                           .arg(mpvm.captured(3));
            }
        }
        th.href = href;

        if (const auto um = urlRe.match(inner); um.hasMatch()) {
            QString u = um.captured(1).trimmed();
            u.remove(QLatin1Char('\''));
            u.remove(QLatin1Char('"'));
            if (u.startsWith(QLatin1Char('/'))) u = baseHost + u;
            th.thumbUrl = u;
            if (const auto offm = offsetRe.match(inner); offm.hasMatch()) {
                th.offsetX = offm.captured(1).toInt();
                th.offsetY = offm.captured(2).toInt();
                th.isLarge = false;
            } else {
                th.isLarge = true;
            }
            if (const auto wm = widthRe.match(inner); wm.hasMatch()) th.width = wm.captured(1).toInt();
            if (const auto hm = heightRe.match(inner); hm.hasMatch()) th.height = hm.captured(1).toInt();
        } else if (const auto im = imgSrcRe.match(inner); im.hasMatch()) {
            th.thumbUrl = unescapeHtml(im.captured(1));
            th.isLarge = true;
        }

        out.append(std::move(th));
        ++idx;
    }

    return out;
}

std::optional<GalleryDetail> EHParser::parseDetailPage(const QString& html, bool isEx) {
    static const QRegularExpression gnRe(QStringLiteral(R"(<h1 id="gn">([\s\S]*?)</h1>)"));
    const auto gnm = gnRe.match(html);
    if (!gnm.hasMatch()) return std::nullopt;

    GalleryDetail d;
    d.gallery.source = GallerySource::EH;
    d.gallery.title = stripTags(gnm.captured(1));

    static const QRegularExpression gjRe(QStringLiteral(R"(<h1 id="gj">([\s\S]*?)</h1>)"));
    if (const auto m = gjRe.match(html); m.hasMatch()) d.gallery.altTitle = stripTags(m.captured(1));

    static const QRegularExpression gidRe(QStringLiteral(R"(var gid = (\d+);)"));
    static const QRegularExpression tokenRe(QStringLiteral(R"re(var token = "([a-z0-9]+)";)re"));
    static const QRegularExpression apiKeyRe(QStringLiteral(R"re(var apikey = "([a-z0-9]+)";)re"));
    if (const auto m = gidRe.match(html); m.hasMatch()) d.gallery.gid = m.captured(1).toLongLong();
    if (const auto m = tokenRe.match(html); m.hasMatch()) d.gallery.token = m.captured(1);
    if (const auto m = apiKeyRe.match(html); m.hasMatch()) d.apiKey = m.captured(1);
    if (d.gallery.gid <= 0 || d.gallery.token.isEmpty()) {
        return std::nullopt;
    }

    const QString host = isEx ? QStringLiteral("https://exhentai.org") : QStringLiteral("https://e-hentai.org");
    d.gallery.galleryUrl = QStringLiteral("%1/g/%2/%3/").arg(host).arg(d.gallery.gid).arg(d.gallery.token);

    // Cover
    static const QRegularExpression gd1Re(QStringLiteral(R"(id="gd1"[\s\S]*?width:(\d+)px;\s*height:(\d+)px;\s*background:transparent url\(([^)]+)\))"));
    if (const auto m = gd1Re.match(html); m.hasMatch()) {
        d.gallery.coverWidth = m.captured(1).toInt();
        d.gallery.coverHeight = m.captured(2).toInt();
        QString u = m.captured(3).trimmed();
        u.remove(QLatin1Char('"'));
        u.remove(QLatin1Char('\''));
        d.gallery.coverUrl = u;
    }

    // Category
    static const QRegularExpression catRe(QStringLiteral(R"(id="gdc"[\s\S]*?<div[^>]*>([^<]+)</div>)"));
    if (const auto m = catRe.match(html); m.hasMatch()) d.gallery.category = m.captured(1).trimmed();

    // Uploader (scoped to #gdn container so Disowned galleries don't capture later links)
    static const QRegularExpression gdnBlockRe(QStringLiteral(R"(id="gdn"[^>]*>([\s\S]*?)</div>)"));
    if (const auto bm = gdnBlockRe.match(html); bm.hasMatch()) {
        static const QRegularExpression gdnLinkRe(QStringLiteral(R"(<a[^>]*>([^<]+)</a>)"));
        if (const auto lm = gdnLinkRe.match(bm.captured(1)); lm.hasMatch()) {
            d.gallery.uploader = unescapeHtml(lm.captured(1).trimmed());
        } else {
            const QString plain = stripTags(bm.captured(1));
            if (!plain.isEmpty()) d.gallery.uploader = plain;
        }
    }

    // Info rows in #gdd
    static const QRegularExpression postedRe(QStringLiteral(R"(Posted:</td><td class="gdt2">([^<]+)<)"));
    if (const auto m = postedRe.match(html); m.hasMatch()) d.gallery.publishTime = m.captured(1).trimmed();

    static const QRegularExpression parentRe(QStringLiteral(R"re(Parent:</td><td class="gdt2"><a href="([^"]+)")re"));
    if (const auto m = parentRe.match(html); m.hasMatch()) d.parentGalleryUrl = unescapeHtml(m.captured(1));

    static const QRegularExpression visibleRe(QStringLiteral(R"(Visible:</td><td class="gdt2">([^<]+)<)"));
    if (const auto m = visibleRe.match(html); m.hasMatch()) {
        d.gallery.isExpunged = m.captured(1).contains(QStringLiteral("Expunged"), Qt::CaseInsensitive);
    }

    static const QRegularExpression langRe(QStringLiteral(R"(Language:</td><td class="gdt2">([^<&]+))"));
    if (const auto m = langRe.match(html); m.hasMatch()) d.gallery.language = m.captured(1).trimmed();

    static const QRegularExpression sizeRe(QStringLiteral(R"(File Size:</td><td class="gdt2">([^<]+)<)"));
    if (const auto m = sizeRe.match(html); m.hasMatch()) d.size = m.captured(1).trimmed();

    static const QRegularExpression lenRe(QStringLiteral(R"(Length:</td><td class="gdt2">(\d+)\s+pages?)"));
    if (const auto m = lenRe.match(html); m.hasMatch()) d.gallery.pageCount = m.captured(1).toInt();

    static const QRegularExpression favCntRe(QStringLiteral(R"(id="favcount">([^<]+)<)"));
    if (const auto m = favCntRe.match(html); m.hasMatch()) {
        const QString s = m.captured(1).trimmed();
        if (s.startsWith(QStringLiteral("Never"))) d.favoriteCount = 0;
        else if (s.startsWith(QStringLiteral("Once"))) d.favoriteCount = 1;
        else d.favoriteCount = s.split(QLatin1Char(' ')).first().toInt();
    }

    // Favorite status (scoped strictly to #fav block)
    static const QRegularExpression favBlockRe(QStringLiteral(R"(id="fav"[^>]*>([\s\S]{0,600}?)</a>)"));
    if (const auto fbm = favBlockRe.match(html); fbm.hasMatch()) {
        static const QRegularExpression favPosRe(QStringLiteral(R"(background-position:0px -(\d+)px)"));
        if (const auto pm = favPosRe.match(fbm.captured(1)); pm.hasMatch()) {
            d.gallery.favoriteTagIndex = (pm.captured(1).toInt() - 2) / 19;
            d.gallery.isFavorite = (d.gallery.favoriteTagIndex >= 0 && d.gallery.favoriteTagIndex < 10);
        }
    }
    static const QRegularExpression favLinkRe(QStringLiteral(R"(id="favoritelink"[^>]*>([^<]+)<)"));
    if (const auto m = favLinkRe.match(html); m.hasMatch() && d.gallery.isFavorite) {
        d.gallery.favoriteTagName = unescapeHtml(m.captured(1).trimmed());
    }

    // Rating
    static const QRegularExpression avgRe(QStringLiteral(R"(id="rating_label"[^>]*>Average:\s*([\d.]+))"));
    if (const auto m = avgRe.match(html); m.hasMatch()) d.gallery.rating = m.captured(1).toDouble();
    static const QRegularExpression rCntRe(QStringLiteral(R"(id="rating_count">(\d+)<)"));
    if (const auto m = rCntRe.match(html); m.hasMatch()) d.ratingCount = m.captured(1).toInt();
    static const QRegularExpression rImgRe(QStringLiteral(R"re(id="rating_image"\s+class="([^"]+)")re"));
    if (const auto m = rImgRe.match(html); m.hasMatch()) d.gallery.hasRated = m.captured(1).trimmed().contains(QLatin1Char(' '));

    // Archive & Torrent links
    static const QRegularExpression archRe(QStringLiteral(R"(popUp\('(https://e[-x]hentai\.org/archiver\.php[^']+)')"));
    if (const auto m = archRe.match(html); m.hasMatch()) d.archiveUrl = unescapeHtml(m.captured(1));
    static const QRegularExpression torrRe(QStringLiteral(R"(popUp\('(https://e[-x]hentai\.org/gallerytorrents\.php[^']+)'[\s\S]*?Torrent Download\s*\((\d+)\))"));
    if (const auto m = torrRe.match(html); m.hasMatch()) {
        d.torrentUrl = unescapeHtml(m.captured(1));
        d.torrentCount = m.captured(2).toInt();
    }

    // Newer versions (#gnd)
    static const QRegularExpression gndBlockRe(QStringLiteral(R"(id="gnd">([\s\S]*?)</div>)"));
    if (const auto gm = gndBlockRe.match(html); gm.hasMatch()) {
        static const QRegularExpression nvRe(QStringLiteral(R"re(<a href="([^"]+)">([^<]+)</a>,\s*added\s*([\d-]+ [\d:]+))re"));
        auto nvit = nvRe.globalMatch(gm.captured(1));
        while (nvit.hasNext()) {
            const auto nm = nvit.next();
            d.newerVersions.append({unescapeHtml(nm.captured(2)) + QStringLiteral(" (") + nm.captured(3) + QLatin1Char(')'),
                                    unescapeHtml(nm.captured(1))});
        }
    }

    // Tags (#taglist)
    const int tagStart = html.indexOf(QStringLiteral("id=\"taglist\""));
    if (tagStart >= 0) {
        const int tableEnd = html.indexOf(QStringLiteral("</table>"), tagStart);
        const int tagEnd = (tableEnd >= 0) ? html.indexOf(QStringLiteral("</div>"), tableEnd)
                                           : html.indexOf(QStringLiteral("</div>"), tagStart);
        const QString tagHtml = html.mid(tagStart, (tagEnd > tagStart ? tagEnd : html.size()) - tagStart);
        static const QRegularExpression tagDivRe(QStringLiteral(R"re(<div id="td_([^"]+)" class="(gt[lw]?)"[^>]*><a[^>]*class="([^"]*)"[^>]*>([^<]+)</a>)re"));
        auto tit = tagDivRe.globalMatch(tagHtml);
        while (tit.hasNext()) {
            const auto tm = tit.next();
            QString rawId = unescapeHtml(tm.captured(1)).replace(QLatin1Char('_'), QLatin1Char(' '));
            GalleryTag tag;
            const int colon = rawId.indexOf(QLatin1Char(':'));
            if (colon > 0) {
                tag.ns = rawId.left(colon);
                tag.key = rawId.mid(colon + 1);
            } else {
                tag.ns = QStringLiteral("temp");
                tag.key = rawId;
            }
            const QString cls = tm.captured(2);
            tag.confidence = (cls == QLatin1String("gt")) ? 0 : (cls == QLatin1String("gtl") ? 1 : 2);
            const QString acls = tm.captured(3);
            if (acls.contains(QStringLiteral("tup"))) tag.voteStatus = 1;
            else if (acls.contains(QStringLiteral("tdn"))) tag.voteStatus = -1;
            d.fullTags.append(tag);
        }
        d.gallery.tags = d.fullTags;
    }

    // Thumbnail pagination range
    static const QRegularExpression gpcRe(QStringLiteral(R"(Showing (\d+) - (\d+) of (\d+) images)"));
    int startIdx = 0;
    if (const auto m = gpcRe.match(html); m.hasMatch()) {
        startIdx = qMax(0, m.captured(1).toInt() - 1);
    }
    static const QRegularExpression ptdsRe(QStringLiteral(R"(class="ptds"><a[^>]*>(\d+)</a>)"));
    if (const auto m = ptdsRe.match(html); m.hasMatch()) d.thumbnailsCurrentPage = qMax(0, m.captured(1).toInt() - 1);
    static const QRegularExpression pttPageRe(QStringLiteral(R"(onclick="return false">(\d+)</a>)"));
    int maxP = 1;
    auto pit = pttPageRe.globalMatch(html);
    while (pit.hasNext()) maxP = qMax(maxP, pit.next().captured(1).toInt());
    d.thumbnailsPageCount = maxP;

    d.thumbnails = parseThumbnails(html, d.gallery.gid, isEx, startIdx);

    // Comments (#cdiv)
    const int cdivIdx = html.indexOf(QStringLiteral("id=\"cdiv\""));
    if (cdivIdx >= 0) {
        const QStringList blocks = html.mid(cdivIdx).split(QStringLiteral("<div class=\"c1\">"));
        static const QRegularExpression cidRe(QStringLiteral(R"re(id="comment_(\d+)"[^>]*>([\s\S]*?)</div>\s*<div class="c7")re"));
        static const QRegularExpression cidFallbackRe(QStringLiteral(R"re(id="comment_(\d+)"[^>]*>([\s\S]*?)</div>)re"));
        static const QRegularExpression postedTimeRe(QStringLiteral(R"(Posted on ([^<]+?)(?: by:|\s*<))"));
        static const QRegularExpression userRe(QStringLiteral(R"(showuser=(\d+)[^>]*>([^<]+)</a>)"));
        static const QRegularExpression scoreRe(QStringLiteral(R"(id="comment_score_\d+">([^<]+)<)"));
        static const QRegularExpression scoreDetRe(QStringLiteral(R"(class="c7"[^>]*>([\s\S]*?)</div>)"));
        static const QRegularExpression editRe(QStringLiteral(R"(class="c8"[^>]*>[\s\S]*?<strong>([^<]+)</strong>)"));

        for (int i = 1; i < blocks.size(); ++i) {
            const QString& b = blocks[i];
            GalleryComment c;
            auto cm = cidRe.match(b);
            if (!cm.hasMatch()) cm = cidFallbackRe.match(b);
            if (!cm.hasMatch()) continue;

            c.id = cm.captured(1).toLongLong();
            c.contentHtml = cm.captured(2);
            c.contentText = stripTags(c.contentHtml);
            if (const auto m = postedTimeRe.match(b); m.hasMatch()) c.time = m.captured(1).trimmed();
            if (const auto m = userRe.match(b); m.hasMatch()) {
                c.userId = m.captured(1);
                c.username = unescapeHtml(m.captured(2).trimmed());
            }
            if (const auto m = scoreRe.match(b); m.hasMatch()) c.score = m.captured(1).trimmed();
            if (const auto m = scoreDetRe.match(b); m.hasMatch()) {
                const QString sd = stripTags(m.captured(1));
                if (!sd.isEmpty()) c.scoreDetails = sd.split(QLatin1Char(','), Qt::SkipEmptyParts);
            }
            if (const auto m = editRe.match(b); m.hasMatch()) c.lastEditTime = m.captured(1).trimmed();
            c.fromMe = b.contains(QStringLiteral(">Edit</a>"));
            c.votedUp = b.contains(QStringLiteral("vote_comment_up")) && b.contains(QStringLiteral("style=\"color:blue\">Vote+"));
            c.votedDown = b.contains(QStringLiteral("vote_comment_down")) && b.contains(QStringLiteral("style=\"color:blue\">Vote-"));
            d.comments.append(std::move(c));
        }
    }

    return d;
}

EHImagePageInfo EHParser::parseImagePage(const QString& html) {
    EHImagePageInfo info;
    if (html.contains(QStringLiteral("id=\"pane_images\"")) && !html.contains(QStringLiteral("id=\"img\""))) {
        info.error = QStringLiteral("Multi-Page Viewer não suportado diretamente; desative MPV nas configurações do E-Hentai");
        return info;
    }

    static const QRegularExpression imgRe(QStringLiteral(R"re(<img id="img"[^>]*src="([^"]+)"([^>]*)>)re"));
    const auto m = imgRe.match(html);
    if (!m.hasMatch()) {
        info.error = QStringLiteral("Imagem não encontrada na página");
        return info;
    }

    info.imageUrl = unescapeHtml(m.captured(1));
    if (info.imageUrl.contains(QStringLiteral("/509.gif"))) {
        info.exceedLimit = true;
        info.error = QStringLiteral("Limite de imagens (509) atingido");
        return info;
    }

    const QString attrs = m.captured(2);
    static const QRegularExpression wRe(QStringLiteral(R"(width:(\d+)px)"));
    static const QRegularExpression hRe(QStringLiteral(R"(height:(\d+)px)"));
    if (const auto wm = wRe.match(attrs); wm.hasMatch()) info.width = wm.captured(1).toInt();
    if (const auto hm = hRe.match(attrs); hm.hasMatch()) info.height = hm.captured(1).toInt();

    static const QRegularExpression shashRe(QStringLiteral(R"(f_shash=([0-9a-fA-F]+))"));
    if (const auto sm = shashRe.match(html); sm.hasMatch()) info.imageHash = sm.captured(1);

    static const QRegularExpression nlRe(QStringLiteral(R"(return nl\('([^']+)'\))"));
    if (const auto nm = nlRe.match(html); nm.hasMatch()) info.reloadKey = nm.captured(1);

    static const QRegularExpression origRe(QStringLiteral(R"re(<a href="(https://e[-x]hentai\.org/fullimg[^"]+)"[^>]*>Download original (\d+) x (\d+))re"));
    if (const auto om = origRe.match(html); om.hasMatch()) {
        info.originalImageUrl = unescapeHtml(om.captured(1));
        info.originalWidth = om.captured(2).toInt();
        info.originalHeight = om.captured(3).toInt();
    }

    return info;
}

QList<GalleryTorrent> EHParser::parseTorrents(const QString& html) {
    QList<GalleryTorrent> out;
    static const QRegularExpression formRe(QStringLiteral(R"(<form method="post"[\s\S]*?</form>)"));
    static const QRegularExpression postedRe(QStringLiteral(R"(Posted:</span>\s*([^<]+)<)"));
    static const QRegularExpression sizeRe(QStringLiteral(R"(Size:</span>\s*([^<]+)<)"));
    static const QRegularExpression seedsRe(QStringLiteral(R"(Seeds:</span>\s*(\d+))"));
    static const QRegularExpression peersRe(QStringLiteral(R"(Peers:</span>\s*(\d+))"));
    static const QRegularExpression dlsRe(QStringLiteral(R"(Downloads:</span>\s*(\d+))"));
    static const QRegularExpression upRe(QStringLiteral(R"(Uploader:</span>\s*([^<]+)<)"));
    static const QRegularExpression linkRe(QStringLiteral(R"re(<a href="(https://ehtracker\.org/get/\d+/([0-9a-fA-F]+)\.torrent)"[^>]*>([^<]+)</a>)re"));

    auto it = formRe.globalMatch(html);
    while (it.hasNext()) {
        const QString f = it.next().captured(0);
        const auto lm = linkRe.match(f);
        if (!lm.hasMatch()) continue;
        GalleryTorrent t;
        t.href = unescapeHtml(lm.captured(1));
        t.magnetHash = lm.captured(2).toLower();
        t.title = unescapeHtml(lm.captured(3).trimmed());
        t.outdated = f.contains(QStringLiteral("color:red"));
        if (const auto m = postedRe.match(f); m.hasMatch()) t.postTime = m.captured(1).trimmed();
        if (const auto m = sizeRe.match(f); m.hasMatch()) t.size = m.captured(1).trimmed();
        if (const auto m = seedsRe.match(f); m.hasMatch()) t.seeds = m.captured(1).toInt();
        if (const auto m = peersRe.match(f); m.hasMatch()) t.peers = m.captured(1).toInt();
        if (const auto m = dlsRe.match(f); m.hasMatch()) t.downloads = m.captured(1).toInt();
        if (const auto m = upRe.match(f); m.hasMatch()) t.uploader = unescapeHtml(m.captured(1).trimmed());
        out.append(std::move(t));
    }
    return out;
}

GalleryArchiveInfo EHParser::parseArchivePage(const QString& html, const QString& archivePageUrl) {
    GalleryArchiveInfo info;
    info.archivePageUrl = archivePageUrl;

    static const QRegularExpression gpRe(QStringLiteral(R"(([\d,]+)\s*GP)"));
    static const QRegularExpression credRe(QStringLiteral(R"(([\d,]+)\s*Credits)"));
    if (const auto m = gpRe.match(html); m.hasMatch()) info.gp = m.captured(1).remove(QLatin1Char(',')).toInt();
    if (const auto m = credRe.match(html); m.hasMatch()) info.credits = m.captured(1).remove(QLatin1Char(',')).toInt();

    static const QRegularExpression costSizeRe(QStringLiteral(R"(<strong>([^<]+)</strong>[\s\S]*?<strong>([^<]+)</strong>)"));
    const int origIdx = html.indexOf(QStringLiteral("Original Archive"));
    if (origIdx >= 0) {
        if (const auto m = costSizeRe.match(html, origIdx); m.hasMatch()) {
            info.originalCost = m.captured(1).trimmed();
            info.originalSize = m.captured(2).trimmed();
        }
    }
    const int resIdx = html.indexOf(QStringLiteral("Resample Archive"));
    if (resIdx >= 0) {
        if (const auto m = costSizeRe.match(html, resIdx); m.hasMatch()) {
            info.resampleCost = m.captured(1).trimmed();
            info.resampleSize = m.captured(2).trimmed();
        }
    }

    static const QRegularExpression hathRe(QStringLiteral(R"(do_hathdl\('(\w+)'\)[^>]*>([^<]+)</a></p><p>([^<]+)</p><p>([^<]+)</p>)"));
    auto hit = hathRe.globalMatch(html);
    while (hit.hasNext()) {
        const auto m = hit.next();
        info.hathOptions.append({m.captured(1), unescapeHtml(m.captured(2)), m.captured(3).trimmed(), m.captured(4).trimmed()});
    }
    return info;
}

QString EHParser::parseArchiveUnlockContinueUrl(const QString& html) {
    static const QRegularExpression re(QStringLiteral(R"re(id="continue"[\s\S]*?<a href="([^"]+)")re"));
    if (const auto m = re.match(html); m.hasMatch()) return unescapeHtml(m.captured(1));
    return {};
}

QString EHParser::parseArchiveDownloadUrl(const QString& html) {
    static const QRegularExpression re(QStringLiteral(R"re(id="db"[\s\S]*?<a href="([^"]+)")re"));
    if (const auto m = re.match(html); m.hasMatch()) return unescapeHtml(m.captured(1));
    return {};
}

EHFavoritePopupInfo EHParser::parseFavoritePopup(const QString& html) {
    EHFavoritePopupInfo info;
    static const QRegularExpression rowRe(QStringLiteral(R"re(name="favcat"\s+value="(\d)"([^>]*)>[\s\S]*?<div[^>]*>([^<]+)</div>)re"));
    info.slotNames.resize(10);
    info.slotCounts.resize(10, 0);
    auto it = rowRe.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const int idx = m.captured(1).toInt();
        if (idx >= 0 && idx < 10) {
            info.slotNames[idx] = unescapeHtml(m.captured(3).trimmed());
            if (m.captured(2).contains(QStringLiteral("checked"))) info.currentSlot = idx;
        }
    }
    static const QRegularExpression noteRe(QStringLiteral(R"(<textarea[^>]*name="favnote"[^>]*>([\s\S]*?)</textarea>)"));
    if (const auto m = noteRe.match(html); m.hasMatch()) info.currentNote = unescapeHtml(m.captured(1));
    return info;
}

EHProfileInfo EHParser::parseProfile(const QString& html) {
    EHProfileInfo p;
    if (html.contains(QStringLiteral("class=\"pcen\""))) return p;
    static const QRegularExpression nameRe(QStringLiteral(R"(id="profilename"[^>]*>([^<]+)<)"));
    static const QRegularExpression altRe(QStringLiteral(R"(class="home"[\s\S]*?<b><a[^>]*>([^<]+)</a></b>)"));
    static const QRegularExpression avatarRe(QStringLiteral(R"re(id="profilename"[\s\S]*?<img[^>]*src="([^"]+)")re"));
    if (const auto m = nameRe.match(html); m.hasMatch()) {
        p.userName = unescapeHtml(m.captured(1).trimmed());
        p.loggedIn = true;
    } else if (const auto m2 = altRe.match(html); m2.hasMatch()) {
        p.userName = unescapeHtml(m2.captured(1).trimmed());
        p.loggedIn = true;
    }
    if (const auto m = avatarRe.match(html); m.hasMatch()) p.avatarUrl = unescapeHtml(m.captured(1));
    return p;
}

EHImageLimitInfo EHParser::parseHomeImageLimit(const QString& html) {
    EHImageLimitInfo info;
    static const QRegularExpression limRe(QStringLiteral(R"(You are currently at <strong>([\d,]+)</strong> towards a limit of <strong>([\d,]+)</strong>)"));
    if (const auto m = limRe.match(html); m.hasMatch()) {
        info.current = m.captured(1).remove(QLatin1Char(',')).toInt();
        info.limit = m.captured(2).remove(QLatin1Char(',')).toInt();
    }
    static const QRegularExpression resetRe(QStringLiteral(R"(Reset Cost:\s*<strong>([\d,]+)</strong>\s*GP)"));
    if (const auto m = resetRe.match(html); m.hasMatch()) {
        info.resetCost = m.captured(1).remove(QLatin1Char(',')).toInt();
    }
    return info;
}

QList<Gallery> EHParser::parseGdataJson(const QByteArray& json, bool isEx) {
    QList<Gallery> out;
    const auto root = QJsonDocument::fromJson(json).object();
    const auto arr = root.value(QStringLiteral("gmetadata")).toArray();
    const QString host = isEx ? QStringLiteral("https://exhentai.org") : QStringLiteral("https://e-hentai.org");
    for (const auto& v : arr) {
        const auto o = v.toObject();
        if (o.contains(QStringLiteral("error"))) continue;
        Gallery g;
        g.source = GallerySource::EH;
        g.gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
        g.token = o.value(QStringLiteral("token")).toString();
        g.title = unescapeHtml(o.value(QStringLiteral("title")).toString());
        g.altTitle = unescapeHtml(o.value(QStringLiteral("title_jpn")).toString());
        g.category = o.value(QStringLiteral("category")).toString();
        g.coverUrl = o.value(QStringLiteral("thumb")).toString();
        g.pageCount = o.value(QStringLiteral("filecount")).toString().toInt();
        g.rating = o.value(QStringLiteral("rating")).toString().toDouble();
        g.uploader = o.value(QStringLiteral("uploader")).toString();
        g.isExpunged = o.value(QStringLiteral("expunged")).toBool();
        g.galleryUrl = QStringLiteral("%1/g/%2/%3/").arg(host).arg(g.gid).arg(g.token);
        const qint64 posted = o.value(QStringLiteral("posted")).toString().toLongLong();
        if (posted > 0) {
            g.publishTime = QDateTime::fromSecsSinceEpoch(posted, QTimeZone::utc()).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        }
        for (const auto& tv : o.value(QStringLiteral("tags")).toArray()) {
            const QString s = tv.toString();
            const int c = s.indexOf(QLatin1Char(':'));
            GalleryTag t;
            if (c > 0) {
                t.ns = s.left(c);
                t.key = s.mid(c + 1);
            } else {
                t.ns = QStringLiteral("temp");
                t.key = s;
            }
            g.tags.append(std::move(t));
        }
        g.language = detectLanguageFromTags(g.tags);
        out.append(std::move(g));
    }
    return out;
}

} // namespace acervo
