#include "EHClient.h"
#include "../core/SettingsManager.h"
#include "CookieJar.h"
#include "NetworkClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QUrlQuery>

namespace acervo {

EHClient::EHClient(NetworkClient* net, SettingsManager* settings, CookieJar* cookies, QObject* parent)
    : QObject(parent), m_net(net), m_settings(settings), m_cookies(cookies) {}

bool EHClient::isEx() const {
    return m_settings && m_settings->ehSite() == QLatin1String("EX");
}

QString EHClient::baseUrl() const {
    return isEx() ? QStringLiteral("https://exhentai.org") : QStringLiteral("https://e-hentai.org");
}

QString EHClient::apiUrl() const {
    return isEx() ? QStringLiteral("https://exhentai.org/api.php") : QStringLiteral("https://api.e-hentai.org/api.php");
}

QUrl EHClient::buildSearchUrl(const QString& basePath, const SearchConfig& cfg,
                              const QString& nextGid, const QString& prevGid, const QString& seekDate) const {
    QUrl url(basePath);
    QUrlQuery q;

    QString fSearch = cfg.keyword.trimmed();
    if (!cfg.language.trimmed().isEmpty()) {
        const QString langClause = QStringLiteral("language:\"%1$\"").arg(cfg.language.trimmed().toLower());
        if (!fSearch.contains(langClause, Qt::CaseInsensitive)) {
            if (!fSearch.isEmpty()) fSearch += QLatin1Char(' ');
            fSearch += langClause;
        }
    }
    if (!fSearch.isEmpty()) q.addQueryItem(QStringLiteral("f_search"), fSearch);

    if (cfg.searchType == QLatin1String("favorite")) {
        if (cfg.favCat >= 0 && cfg.favCat <= 9) q.addQueryItem(QStringLiteral("favcat"), QString::number(cfg.favCat));
    } else {
        const int fCats = cfg.excludedCatsBitmask();
        if (fCats > 0) q.addQueryItem(QStringLiteral("f_cats"), QString::number(fCats));
        if (cfg.onlySearchExpunged) q.addQueryItem(QStringLiteral("f_sh"), QStringLiteral("on"));
        if (cfg.onlyWithTorrents) q.addQueryItem(QStringLiteral("f_sto"), QStringLiteral("on"));
        if (cfg.pageAtLeast > 0) q.addQueryItem(QStringLiteral("f_spf"), QString::number(cfg.pageAtLeast));
        if (cfg.pageAtMost > 0) q.addQueryItem(QStringLiteral("f_spt"), QString::number(cfg.pageAtMost));
        if (cfg.minimumRating > 1) q.addQueryItem(QStringLiteral("f_srdd"), QString::number(cfg.minimumRating));
        if (cfg.disableLanguageFilter) q.addQueryItem(QStringLiteral("f_sfl"), QStringLiteral("on"));
        if (cfg.disableUploaderFilter) q.addQueryItem(QStringLiteral("f_sfu"), QStringLiteral("on"));
        if (cfg.disableTagFilter) q.addQueryItem(QStringLiteral("f_sft"), QStringLiteral("on"));
    }

    if (!nextGid.isEmpty()) q.addQueryItem(QStringLiteral("next"), nextGid);
    if (!prevGid.isEmpty()) q.addQueryItem(QStringLiteral("prev"), prevGid);
    if (!seekDate.isEmpty()) q.addQueryItem(QStringLiteral("seek"), seekDate);

    url.setQuery(q);
    return url;
}

void EHClient::fetchGalleryList(const SearchConfig& config, const QString& nextGid, const QString& prevGid,
                                const QString& seekDate,
                                std::function<void(GalleryPageResult, QString error)> cb) {
    QString path = baseUrl() + QLatin1Char('/');
    if (config.searchType == QLatin1String("watched")) path = baseUrl() + QStringLiteral("/watched");
    else if (config.searchType == QLatin1String("favorite")) path = baseUrl() + QStringLiteral("/favorites.php");

    const QUrl url = buildSearchUrl(path, config, nextGid, prevGid, seekDate);
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    const bool ex = isEx();
    m_net->get(url, opts, [ex, cb = std::move(cb)](HttpResponse resp) {
        if (!resp.errorString.isEmpty()) {
            cb({}, resp.errorString);
            return;
        }
        const QString html = QString::fromUtf8(resp.body);
        const QString siteErr = EHParser::detectSiteError(resp.statusCode, html);
        if (!siteErr.isEmpty()) {
            cb({}, siteErr);
            return;
        }
        cb(EHParser::parseGalleryList(html, ex), {});
    });
}

void EHClient::fetchPopular(std::function<void(GalleryPageResult, QString error)> cb) {
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    const bool ex = isEx();
    m_net->get(QUrl(baseUrl() + QStringLiteral("/popular")), opts, [ex, cb = std::move(cb)](HttpResponse resp) {
        if (!resp.errorString.isEmpty()) {
            cb({}, resp.errorString);
            return;
        }
        const QString html = QString::fromUtf8(resp.body);
        const QString siteErr = EHParser::detectSiteError(resp.statusCode, html);
        if (!siteErr.isEmpty()) {
            cb({}, siteErr);
            return;
        }
        auto page = EHParser::parseGalleryList(html, ex);
        page.hasMore = false;
        cb(std::move(page), {});
    });
}

void EHClient::fetchRanklist(int tl, int page, std::function<void(GalleryPageResult, QString error)> cb) {
    QUrl url(QStringLiteral("https://e-hentai.org/toplist.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("tl"), QString::number(tl));
    if (page > 0) q.addQueryItem(QStringLiteral("p"), QString::number(page));
    url.setQuery(q);

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(url, opts, [page, cb = std::move(cb)](HttpResponse resp) {
        if (!resp.errorString.isEmpty()) {
            cb({}, resp.errorString);
            return;
        }
        const QString html = QString::fromUtf8(resp.body);
        const QString siteErr = EHParser::detectSiteError(resp.statusCode, html);
        if (!siteErr.isEmpty()) {
            cb({}, siteErr);
            return;
        }
        auto res = EHParser::parseGalleryList(html, false, true);
        res.currentPage = page;
        res.hasMore = (page + 1 < res.totalPages);
        cb(std::move(res), {});
    });
}

void EHClient::fetchFavorites(int favCat, const QString& keyword, const QString& nextGid, const QString& seekDate,
                              std::function<void(GalleryPageResult, QString error)> cb) {
    SearchConfig cfg;
    cfg.searchType = QStringLiteral("favorite");
    cfg.favCat = favCat;
    cfg.keyword = keyword;
    fetchGalleryList(cfg, nextGid, QString(), seekDate, std::move(cb));
}

void EHClient::setFavoriteSortOrder(const QString& orderCode, std::function<void(bool ok, QString error)> cb) {
    QUrl url(baseUrl() + QStringLiteral("/favorites.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("inline_set"), orderCode); // fs_p or fs_f
    url.setQuery(q);
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(url, opts, [cb = std::move(cb)](HttpResponse resp) {
        cb(resp.ok(), resp.errorString);
    });
}

void EHClient::fetchWatched(const SearchConfig& config, const QString& nextGid, const QString& seekDate,
                            std::function<void(GalleryPageResult, QString error)> cb) {
    SearchConfig c = config;
    c.searchType = QStringLiteral("watched");
    fetchGalleryList(c, nextGid, QString(), seekDate, std::move(cb));
}

void EHClient::fetchDetail(const QString& galleryUrl, int thumbPage, bool showAllComments, bool bypassCache,
                           std::function<void(std::optional<GalleryDetail>, QString error)> cb) {
    fetchDetailInternal(galleryUrl, thumbPage, showAllComments, bypassCache, true, std::move(cb));
}

void EHClient::fetchDetailInternal(const QString& galleryUrl, int thumbPage, bool showAllComments,
                                   bool bypassCache, bool allowExFallback,
                                   std::function<void(std::optional<GalleryDetail>, QString error)> cb) {
    QString effectiveUrl = galleryUrl;
    if (allowExFallback && m_settings && m_settings->redirect2Eh() &&
        effectiveUrl.contains(QStringLiteral("exhentai.org")) && !isEx()) {
        effectiveUrl.replace(QStringLiteral("exhentai.org"), QStringLiteral("e-hentai.org"));
    }

    QUrl url(effectiveUrl);
    QUrlQuery q;
    if (thumbPage > 0) q.addQueryItem(QStringLiteral("p"), QString::number(thumbPage));
    if (showAllComments) q.addQueryItem(QStringLiteral("hc"), QStringLiteral("1"));
    url.setQuery(q);

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    opts.useCache = !bypassCache;
    opts.cacheTtlSeconds = 1800;
    opts.cacheValidator = [](const HttpResponse& r) {
        if (r.body.startsWith("GIF87a") || r.body.startsWith("GIF89a")) return false;
        return EHParser::detectSiteError(r.statusCode, QString::fromUtf8(r.body)).isEmpty();
    };

    const bool ex = url.host().contains(QStringLiteral("exhentai"));
    QPointer<EHClient> self(this);
    m_net->get(url, opts, [self, effectiveUrl, thumbPage, showAllComments, allowExFallback, ex, cb = std::move(cb)](HttpResponse resp) mutable {
        if (!self) return;
        if (!resp.errorString.isEmpty()) {
            cb(std::nullopt, resp.errorString);
            return;
        }
        if (resp.body.startsWith("GIF87a") || resp.body.startsWith("GIF89a")) {
            cb(std::nullopt, QStringLiteral("Sad Panda — acesso negado ao ExHentai (verifique o cookie igneous)"));
            return;
        }
        const QString html = QString::fromUtf8(resp.body);
        const QString siteErr = EHParser::detectSiteError(resp.statusCode, html);
        if (!siteErr.isEmpty()) {
            // Auto fallback EH -> EX at most once when logged in with igneous and EH returned 404/removed
            if (allowExFallback && !ex && resp.statusCode == 404 && self->m_cookies &&
                self->m_cookies->isEhLoggedIn() && self->m_cookies->hasIgneous()) {
                QString exUrl = effectiveUrl;
                exUrl.replace(QStringLiteral("e-hentai.org"), QStringLiteral("exhentai.org"));
                self->fetchDetailInternal(exUrl, thumbPage, showAllComments, true, false, std::move(cb));
                return;
            }
            cb(std::nullopt, siteErr);
            return;
        }
        auto detail = EHParser::parseDetailPage(html, ex);
        if (!detail.has_value()) {
            cb(std::nullopt, QStringLiteral("Falha ao interpretar página de detalhes do E-Hentai"));
            return;
        }
        cb(std::move(detail), {});
    });
}

void EHClient::fetchImagePage(const QString& imagePageUrl, const QString& reloadKey, bool bypassCache,
                              std::function<void(EHImagePageInfo, QString error)> cb) {
    QUrl url(imagePageUrl);
    if (!reloadKey.isEmpty()) {
        QUrlQuery q(url);
        q.addQueryItem(QStringLiteral("nl"), reloadKey);
        url.setQuery(q);
    }

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    opts.useCache = !bypassCache && reloadKey.isEmpty();
    opts.ignoreCacheQueryParams = true;
    opts.cacheTtlSeconds = 300;
    opts.cacheValidator = [](const HttpResponse& r) {
        if (r.body.startsWith("GIF87a") || r.body.startsWith("GIF89a")) return false;
        const QString h = QString::fromUtf8(r.body);
        return EHParser::detectSiteError(r.statusCode, h).isEmpty() && !h.contains(QStringLiteral("/509"));
    };

    m_net->get(url, opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.errorString.isEmpty()) {
            cb({}, resp.errorString);
            return;
        }
        const QString html = QString::fromUtf8(resp.body);
        const QString siteErr = EHParser::detectSiteError(resp.statusCode, html);
        if (!siteErr.isEmpty()) {
            cb({}, siteErr);
            return;
        }
        auto info = EHParser::parseImagePage(html);
        cb(info, info.error);
    });
}

void EHClient::fetchGalleryMetadata(const QList<QPair<qint64, QString>>& gidTokens,
                                    std::function<void(QList<Gallery>, QString error)> cb) {
    QJsonArray list;
    for (const auto& p : gidTokens) {
        list.append(QJsonArray{p.first, p.second});
    }
    QJsonObject body;
    body[QStringLiteral("method")] = QStringLiteral("gdata");
    body[QStringLiteral("gidlist")] = list;
    body[QStringLiteral("namespace")] = 1;

    RequestOptions opts;
    opts.allowDomainFronting = true;
    const bool ex = isEx();
    m_net->postJson(QUrl(QStringLiteral("https://api.e-hentai.org/api.php")),
                    QJsonDocument(body).toJson(QJsonDocument::Compact), opts,
                    [ex, cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb({}, resp.errorString.isEmpty() ? QStringLiteral("HTTP %1").arg(resp.statusCode) : resp.errorString);
                            return;
                        }
                        cb(EHParser::parseGdataJson(resp.body, ex), {});
                    });
}

void EHClient::rateGallery(qint64 gid, const QString& token, const QString& apiKey, int ratingHalfStars,
                           std::function<void(bool ok, double newAvg, int newCount, QString error)> cb) {
    if (!m_cookies || !m_cookies->isEhLoggedIn()) {
        cb(false, 0, 0, QStringLiteral("Faça login no E-Hentai para avaliar"));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("method")] = QStringLiteral("rategallery");
    body[QStringLiteral("apiuid")] = m_cookies->ehMemberId().toLongLong();
    body[QStringLiteral("apikey")] = apiKey;
    body[QStringLiteral("gid")] = gid;
    body[QStringLiteral("token")] = token;
    body[QStringLiteral("rating")] = qBound(1, ratingHalfStars, 10);

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postJson(QUrl(apiUrl()), QJsonDocument(body).toJson(QJsonDocument::Compact), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb(false, 0, 0, resp.errorString);
                            return;
                        }
                        const auto o = QJsonDocument::fromJson(resp.body).object();
                        if (o.contains(QStringLiteral("error"))) {
                            cb(false, 0, 0, o.value(QStringLiteral("error")).toString());
                            return;
                        }
                        cb(true, o.value(QStringLiteral("rating_avg")).toDouble(),
                           o.value(QStringLiteral("rating_cnt")).toInt(), {});
                    });
}

void EHClient::addFavorite(qint64 gid, const QString& token, int favCat, const QString& note,
                           std::function<void(bool ok, QString error)> cb) {
    QUrl url(baseUrl() + QStringLiteral("/gallerypopups.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("gid"), QString::number(gid));
    q.addQueryItem(QStringLiteral("t"), token);
    q.addQueryItem(QStringLiteral("act"), QStringLiteral("addfav"));
    url.setQuery(q);

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("favcat"), QString::number(qBound(0, favCat, 9)));
    form.addQueryItem(QStringLiteral("favnote"), note);
    form.addQueryItem(QStringLiteral("apply"), QStringLiteral("Add to Favorites"));
    form.addQueryItem(QStringLiteral("update"), QStringLiteral("1"));

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(url, form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [this, gid, token, cb = std::move(cb)](HttpResponse resp) {
                        m_net->invalidateCacheForUrlPrefix(QStringLiteral("%1/g/%2/%3").arg(baseUrl()).arg(gid).arg(token));
                        cb(resp.ok(), resp.errorString);
                    });
}

void EHClient::removeFavorite(qint64 gid, const QString& token,
                              std::function<void(bool ok, QString error)> cb) {
    QUrl url(baseUrl() + QStringLiteral("/gallerypopups.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("gid"), QString::number(gid));
    q.addQueryItem(QStringLiteral("t"), token);
    q.addQueryItem(QStringLiteral("act"), QStringLiteral("addfav"));
    url.setQuery(q);

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("favcat"), QStringLiteral("favdel"));
    form.addQueryItem(QStringLiteral("favnote"), QString());
    form.addQueryItem(QStringLiteral("apply"), QStringLiteral("Apply Changes"));
    form.addQueryItem(QStringLiteral("update"), QStringLiteral("1"));

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(url, form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [this, gid, token, cb = std::move(cb)](HttpResponse resp) {
                        m_net->invalidateCacheForUrlPrefix(QStringLiteral("%1/g/%2/%3").arg(baseUrl()).arg(gid).arg(token));
                        cb(resp.ok(), resp.errorString);
                    });
}

void EHClient::fetchFavoritePopup(qint64 gid, const QString& token,
                                  std::function<void(EHFavoritePopupInfo, QString error)> cb) {
    QUrl url(baseUrl() + QStringLiteral("/gallerypopups.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("gid"), QString::number(gid));
    q.addQueryItem(QStringLiteral("t"), token);
    q.addQueryItem(QStringLiteral("act"), QStringLiteral("addfav"));
    url.setQuery(q);

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(url, opts, [this, cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) {
            cb({}, resp.errorString);
            return;
        }
        auto info = EHParser::parseFavoritePopup(QString::fromUtf8(resp.body));
        if (m_settings && info.slotNames.size() == 10 && !info.slotNames.first().isEmpty()) {
            m_settings->setFavoriteNames(info.slotNames);
        }
        cb(std::move(info), {});
    });
}

void EHClient::postComment(const QString& galleryUrl, const QString& content,
                           std::function<void(bool ok, QString error)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("commenttext_new"), content);
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(QUrl(galleryUrl), form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [this, galleryUrl, cb = std::move(cb)](HttpResponse resp) {
                        m_net->invalidateCacheForUrlPrefix(galleryUrl);
                        cb(resp.ok(), resp.errorString);
                    });
}

void EHClient::voteComment(qint64 gid, const QString& token, const QString& apiKey, qint64 commentId, int vote,
                           std::function<void(bool ok, int newScore, QString error)> cb) {
    if (!m_cookies || !m_cookies->isEhLoggedIn()) {
        cb(false, 0, QStringLiteral("Login necessário"));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("method")] = QStringLiteral("votecomment");
    body[QStringLiteral("apiuid")] = m_cookies->ehMemberId().toLongLong();
    body[QStringLiteral("apikey")] = apiKey;
    body[QStringLiteral("gid")] = gid;
    body[QStringLiteral("token")] = token;
    body[QStringLiteral("comment_id")] = commentId;
    body[QStringLiteral("comment_vote")] = vote;

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postJson(QUrl(apiUrl()), QJsonDocument(body).toJson(QJsonDocument::Compact), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb(false, 0, resp.errorString);
                            return;
                        }
                        const auto o = QJsonDocument::fromJson(resp.body).object();
                        cb(true, o.value(QStringLiteral("comment_score")).toInt(), {});
                    });
}

void EHClient::voteTag(qint64 gid, const QString& token, const QString& apiKey, const QString& tagRaw, int vote,
                       std::function<void(bool ok, QString error)> cb) {
    if (!m_cookies || !m_cookies->isEhLoggedIn()) {
        cb(false, QStringLiteral("Login necessário"));
        return;
    }
    QJsonObject body;
    body[QStringLiteral("method")] = QStringLiteral("taggallery");
    body[QStringLiteral("apiuid")] = m_cookies->ehMemberId().toLongLong();
    body[QStringLiteral("apikey")] = apiKey;
    body[QStringLiteral("gid")] = gid;
    body[QStringLiteral("token")] = token;
    body[QStringLiteral("tags")] = tagRaw;
    body[QStringLiteral("vote")] = vote;

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postJson(QUrl(apiUrl()), QJsonDocument(body).toJson(QJsonDocument::Compact), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb(false, resp.errorString);
                            return;
                        }
                        const auto o = QJsonDocument::fromJson(resp.body).object();
                        const QString err = o.value(QStringLiteral("error")).toString();
                        cb(err.isEmpty(), err);
                    });
}

void EHClient::fetchTorrents(qint64 gid, const QString& token,
                             std::function<void(QList<GalleryTorrent>, QString error)> cb) {
    QUrl url(baseUrl() + QStringLiteral("/gallerytorrents.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("gid"), QString::number(gid));
    q.addQueryItem(QStringLiteral("t"), token);
    url.setQuery(q);

    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    opts.useCache = true;
    m_net->get(url, opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) {
            cb({}, resp.errorString);
            return;
        }
        cb(EHParser::parseTorrents(QString::fromUtf8(resp.body)), {});
    });
}

void EHClient::fetchArchiveInfo(const QString& archivePageUrl,
                                std::function<void(GalleryArchiveInfo, QString error)> cb) {
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(QUrl(archivePageUrl), opts, [archivePageUrl, cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) {
            cb({}, resp.errorString);
            return;
        }
        cb(EHParser::parseArchivePage(QString::fromUtf8(resp.body), archivePageUrl), {});
    });
}

void EHClient::unlockArchive(const QString& archivePageUrl, bool isOriginal,
                             std::function<void(QString continueUrl, QString error)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("dltype"), isOriginal ? QStringLiteral("org") : QStringLiteral("res"));
    form.addQueryItem(QStringLiteral("dlcheck"),
                      isOriginal ? QStringLiteral("Download Original Archive")
                                 : QStringLiteral("Download Resample Archive"));
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(QUrl(archivePageUrl), form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb({}, resp.errorString);
                            return;
                        }
                        const QString url = EHParser::parseArchiveUnlockContinueUrl(QString::fromUtf8(resp.body));
                        if (url.isEmpty()) {
                            cb({}, QStringLiteral("Não foi possível desbloquear arquivo (verifique GP/Credits)"));
                            return;
                        }
                        cb(url, {});
                    });
}

void EHClient::resolveArchiveDownloadUrl(const QString& continueUrl,
                                         std::function<void(QString downloadUrl, QString error)> cb) {
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(QUrl(continueUrl), opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) {
            cb({}, resp.errorString);
            return;
        }
        QString dl = EHParser::parseArchiveDownloadUrl(QString::fromUtf8(resp.body));
        if (!dl.isEmpty()) {
            QUrl u(dl);
            QUrlQuery q(u);
            q.removeQueryItem(QStringLiteral("autostart"));
            if (!q.hasQueryItem(QStringLiteral("start"))) q.addQueryItem(QStringLiteral("start"), QStringLiteral("1"));
            u.setQuery(q);
            dl = u.toString();
        }
        cb(dl, dl.isEmpty() ? QStringLiteral("Link de download não encontrado") : QString());
    });
}

void EHClient::requestHathDownload(const QString& archivePageUrl, const QString& resolution,
                                   std::function<void(bool ok, QString message)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("hathdl_xres"), resolution);
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(QUrl(archivePageUrl), form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.ok()) {
                            cb(false, resp.errorString);
                            return;
                        }
                        cb(true, EHParser::stripTags(QString::fromUtf8(resp.body)).left(200));
                    });
}

void EHClient::fetchProfile(std::function<void(EHProfileInfo, QString error)> cb) {
    if (!m_cookies || !m_cookies->isEhLoggedIn()) {
        cb({}, QStringLiteral("Não autenticado"));
        return;
    }
    const QUrl url(QStringLiteral("https://forums.e-hentai.org/index.php?showuser=%1").arg(m_cookies->ehMemberId()));
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    QPointer<EHClient> self(this);
    m_net->get(url, opts, [self, cb = std::move(cb)](HttpResponse resp) {
        if (!self) return;
        if (!resp.ok()) {
            cb({}, resp.errorMessage());
            return;
        }
        auto info = EHParser::parseProfile(QString::fromUtf8(resp.body));
        if (info.loggedIn && self->m_cookies) {
            self->m_cookies->setEhProfile(info.userName, info.avatarUrl);
        }
        cb(std::move(info), {});
    });
}

void EHClient::fetchImageLimit(std::function<void(EHImageLimitInfo, QString error)> cb) {
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->get(QUrl(QStringLiteral("https://e-hentai.org/home.php")), opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) {
            cb({}, resp.errorMessage());
            return;
        }
        cb(EHParser::parseHomeImageLimit(QString::fromUtf8(resp.body)), {});
    });
}

void EHClient::resetImageLimit(std::function<void(bool ok, QString error)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("reset_imagelimit"), QStringLiteral("Reset Limit"));
    RequestOptions opts;
    opts.useEhCookies = true;
    opts.allowDomainFronting = true;
    m_net->postForm(QUrl(QStringLiteral("https://e-hentai.org/home.php")),
                    form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [cb = std::move(cb)](HttpResponse resp) {
                        cb(resp.ok(), resp.ok() ? QString() : resp.errorMessage());
                    });
}

void EHClient::refreshIgneous(std::function<void(bool ok, QString error)> cb) {
    if (!m_cookies || !m_cookies->isEhLoggedIn()) {
        cb(false, QStringLiteral("Faça login no E-Hentai primeiro"));
        return;
    }
    RequestOptions opts;
    opts.useEhCookies = false;
    opts.allowDomainFronting = true;
    opts.headers.insert(QStringLiteral("Cookie"),
                        QStringLiteral("ipb_member_id=%1; ipb_pass_hash=%2")
                            .arg(m_cookies->ehMemberId(), m_cookies->ehPassHash()));
    QPointer<EHClient> self(this);
    m_net->get(QUrl(QStringLiteral("https://exhentai.org/")), opts, [self, cb = std::move(cb)](HttpResponse resp) {
        if (!self) return;
        QString igneous;
        for (const auto& c : resp.setCookies) {
            if (c.name() == "igneous") {
                igneous = QString::fromUtf8(c.value());
                break;
            }
        }
        if (igneous.isEmpty() || igneous == QLatin1String("mystery") || igneous == QLatin1String("deleted")) {
            cb(false, QStringLiteral("Sad Panda — esta conta não possui acesso ao ExHentai ou igneous expirou"));
            return;
        }
        self->m_cookies->setEhCookie(QStringLiteral("igneous"), igneous);
        cb(true, {});
    });
}

void EHClient::loginWithPassword(const QString& username, const QString& password,
                                 std::function<void(bool ok, QString error)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("referer"), QStringLiteral("https://forums.e-hentai.org/index.php?"));
    form.addQueryItem(QStringLiteral("b"), QString());
    form.addQueryItem(QStringLiteral("bt"), QString());
    form.addQueryItem(QStringLiteral("UserName"), username);
    form.addQueryItem(QStringLiteral("PassWord"), password);
    form.addQueryItem(QStringLiteral("CookieDate"), QStringLiteral("365"));

    RequestOptions opts;
    opts.useEhCookies = true;
    // Do not auto-follow 302 so Set-Cookie headers on the login redirect are captured
    opts.followRedirects = false;
    opts.allowDomainFronting = false;
    QPointer<EHClient> self(this);
    m_net->postForm(QUrl(QStringLiteral("https://forums.e-hentai.org/index.php?act=Login&CODE=01")),
                    form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [self, cb = std::move(cb)](HttpResponse resp) {
                        if (!self) return;
                        if (!resp.errorString.isEmpty()) {
                            cb(false, resp.errorString);
                            return;
                        }
                        if (self->m_cookies && self->m_cookies->isEhLoggedIn()) {
                            self->fetchProfile([](EHProfileInfo, QString) {});
                            cb(true, {});
                            return;
                        }
                        cb(false, QStringLiteral("Login falhou (verifique usuário/senha ou captcha — tente importar cookies)"));
                    });
}

} // namespace acervo
