#include "XlecxClient.h"
#include "../core/DatabaseManager.h"
#include "CookieJar.h"
#include "NetworkClient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

namespace acervo {

XlecxClient::XlecxClient(NetworkClient* net, CookieJar* cookies, DatabaseManager* db, QObject* parent)
    : QObject(parent), m_net(net), m_cookies(cookies), m_db(db) {}

QMap<QString, QString> XlecxClient::defaultHeaders() {
    return {
        {QStringLiteral("Accept"), QStringLiteral("text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8")},
        {QStringLiteral("Accept-Language"), QStringLiteral("en-US,en;q=0.9")},
        {QStringLiteral("Sec-Fetch-Dest"), QStringLiteral("document")},
        {QStringLiteral("Sec-Fetch-Mode"), QStringLiteral("navigate")},
        {QStringLiteral("Sec-Fetch-Site"), QStringLiteral("none")},
        {QStringLiteral("Upgrade-Insecure-Requests"), QStringLiteral("1")},
    };
}

QUrl XlecxClient::repairRedirectUrl(const QUrl& baseUrl, const QString& rawLocation) {
    // Xlecx sends raw UTF-8 bytes in Location headers that HTTP parsers decode as Latin-1.
    const QByteArray latinBytes = rawLocation.toLatin1();
    const QString utf8Fixed = QString::fromUtf8(latinBytes);
    return baseUrl.resolved(QUrl(utf8Fixed));
}

void XlecxClient::getFollowManualRedirects(const QUrl& url, int maxHops, bool sendCookies,
                                           std::function<void(int, QString, QUrl, QList<QNetworkCookie>, QString)> cb) {
    RequestOptions opts;
    opts.headers = defaultHeaders();
    opts.useXlecxCookies = sendCookies;
    opts.followRedirects = false;

    m_net->get(url, opts, [this, url, maxHops, sendCookies, cb = std::move(cb)](HttpResponse resp) mutable {
        if (!resp.errorString.isEmpty()) {
            cb(resp.statusCode, {}, url, resp.setCookies, resp.errorString);
            return;
        }
        if ((resp.statusCode == 301 || resp.statusCode == 302 || resp.statusCode == 303 || resp.statusCode == 307 || resp.statusCode == 308) &&
            resp.headers.contains(QStringLiteral("location"))) {
            if (maxHops <= 0) {
                cb(resp.statusCode, {}, url, resp.setCookies, QStringLiteral("xlecxNotFound: Redirecionamentos excessivos"));
                return;
            }
            const QUrl nextUrl = repairRedirectUrl(url, resp.headers.value(QStringLiteral("location")));
            getFollowManualRedirects(nextUrl, maxHops - 1, sendCookies, std::move(cb));
            return;
        }
        cb(resp.statusCode, QString::fromUtf8(resp.body), url, resp.setCookies, {});
    });
}

void XlecxClient::fetchListing(const XlecxFilter& filter, int page,
                               std::function<void(GalleryPageResult, QString error)> cb) {
    const int p = qMax(1, page);
    if (!filter.keyword.trimmed().isEmpty()) {
        // Keyword search ignores /f/ filters per xlecx.one site behavior
        if (p == 1) {
            QUrl url(QStringLiteral("https://xlecx.one/index.php"));
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("do"), QStringLiteral("search"));
            q.addQueryItem(QStringLiteral("subaction"), QStringLiteral("search"));
            q.addQueryItem(QStringLiteral("story"), filter.keyword.trimmed());
            url.setQuery(q);
            getFollowManualRedirects(url, 4, true, [p, cb = std::move(cb)](int status, QString html, QUrl, QList<QNetworkCookie>, QString err) {
                if (!err.isEmpty()) { cb({}, err); return; }
                const QString xErr = XlecxParser::detectError(status, html);
                if (!xErr.isEmpty()) { cb({}, xErr); return; }
                cb(XlecxParser::parseListing(html, p), {});
            });
        } else {
            QUrlQuery form;
            form.addQueryItem(QStringLiteral("do"), QStringLiteral("search"));
            form.addQueryItem(QStringLiteral("subaction"), QStringLiteral("search"));
            form.addQueryItem(QStringLiteral("story"), filter.keyword.trimmed());
            form.addQueryItem(QStringLiteral("search_start"), QString::number(p));
            RequestOptions opts;
            opts.headers = defaultHeaders();
            opts.useXlecxCookies = true;
            m_net->postForm(QUrl(QStringLiteral("https://xlecx.one/index.php")),
                            form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                            [p, cb = std::move(cb)](HttpResponse resp) {
                                if (!resp.errorString.isEmpty()) { cb({}, resp.errorString); return; }
                                const QString html = QString::fromUtf8(resp.body);
                                const QString xErr = XlecxParser::detectError(resp.statusCode, html);
                                if (!xErr.isEmpty()) { cb({}, xErr); return; }
                                cb(XlecxParser::parseListing(html, p), {});
                            });
        }
        return;
    }

    const QUrl url(QStringLiteral("https://xlecx.one") + XlecxParser::buildFilterPath(filter, p));
    getFollowManualRedirects(url, 4, true, [p, cb = std::move(cb)](int status, QString html, QUrl, QList<QNetworkCookie>, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        const QString xErr = XlecxParser::detectError(status, html);
        if (!xErr.isEmpty()) { cb({}, xErr); return; }
        cb(XlecxParser::parseListing(html, p), {});
    });
}

void XlecxClient::fetchDetail(const QString& url, qint64 externalId,
                              std::function<void(std::optional<GalleryDetail>, QString error)> cb) {
    const QString target = url.isEmpty() ? QStringLiteral("https://xlecx.one/%1-x.html").arg(externalId) : url;
    getFollowManualRedirects(QUrl(target), 4, true, [externalId, cb = std::move(cb)](int status, QString html, QUrl finalUrl, QList<QNetworkCookie>, QString err) {
        if (!err.isEmpty()) { cb(std::nullopt, err); return; }
        const QString xErr = XlecxParser::detectError(status, html);
        if (!xErr.isEmpty()) { cb(std::nullopt, xErr); return; }
        auto detail = XlecxParser::parseDetail(html, finalUrl.toString(), externalId);
        if (!detail.has_value()) {
            cb(std::nullopt, QStringLiteral("xlecxNotFound: Nenhuma imagem encontrada neste post"));
            return;
        }
        cb(std::move(detail), {});
    });
}

void XlecxClient::fetchTagCatalog(bool forceRefresh,
                                  std::function<void(QList<XlecxTagCatalogEntry>, QString error)> cb) {
    if (!forceRefresh && !m_cachedTags.isEmpty()) {
        cb(m_cachedTags, {});
        return;
    }

    if (!forceRefresh && m_db) {
        const auto ts = m_db->getConfig(QStringLiteral("xlecxTagsFetchedAt"));
        const auto raw = m_db->getConfig(QStringLiteral("xlecxTags"));
        if (ts.has_value() && raw.has_value()) {
            const qint64 age = QDateTime::currentMSecsSinceEpoch() - ts->toLongLong();
            if (age < 7LL * 24 * 3600 * 1000) {
                const auto arr = QJsonDocument::fromJson(raw->toUtf8()).array();
                QList<XlecxTagCatalogEntry> list;
                for (const auto& v : arr) {
                    const auto o = v.toObject();
                    list.append({o.value(QStringLiteral("s")).toString(), o.value(QStringLiteral("l")).toString(), o.value(QStringLiteral("c")).toInt()});
                }
                if (!list.isEmpty()) {
                    m_cachedTags = list;
                    cb(m_cachedTags, {});
                    return;
                }
            }
        }
    }

    getFollowManualRedirects(QUrl(QStringLiteral("https://xlecx.one/tags/")), 4, true,
                             [this, cb = std::move(cb)](int status, QString html, QUrl, QList<QNetworkCookie>, QString err) {
                                 if (!err.isEmpty()) { cb({}, err); return; }
                                 const QString xErr = XlecxParser::detectError(status, html);
                                 if (!xErr.isEmpty()) { cb({}, xErr); return; }
                                 m_cachedTags = XlecxParser::parseTagCatalog(html);
                                 if (m_db && !m_cachedTags.isEmpty()) {
                                     QJsonArray arr;
                                     for (const auto& t : m_cachedTags) {
                                         arr.append(QJsonObject{{QStringLiteral("s"), t.slug}, {QStringLiteral("l"), t.label}, {QStringLiteral("c"), t.count}});
                                     }
                                     m_db->setConfig(QStringLiteral("xlecxTags"),
                                                     QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)), QString(), false);
                                     m_db->setConfig(QStringLiteral("xlecxTagsFetchedAt"),
                                                     QString::number(QDateTime::currentMSecsSinceEpoch()), QString(), false);
                                 }
                                 cb(m_cachedTags, {});
                             });
}

void XlecxClient::login(const QString& username, const QString& password,
                        std::function<void(bool ok, QString error)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("login_name"), username);
    form.addQueryItem(QStringLiteral("login_password"), password);
    form.addQueryItem(QStringLiteral("login"), QStringLiteral("submit"));

    RequestOptions opts;
    opts.headers = defaultHeaders();
    opts.headers.insert(QStringLiteral("Origin"), QStringLiteral("https://xlecx.one"));
    opts.headers.insert(QStringLiteral("Referer"), QStringLiteral("https://xlecx.one/"));
    opts.headers.insert(QStringLiteral("Sec-Fetch-Site"), QStringLiteral("same-origin"));
    opts.followRedirects = false;

    m_net->postForm(QUrl(QStringLiteral("https://xlecx.one/")), form.toString(QUrl::FullyEncoded).toUtf8(), opts,
                    [this, username, cb = std::move(cb)](HttpResponse resp) {
                        if (!resp.errorString.isEmpty()) {
                            cb(false, resp.errorString);
                            return;
                        }
                        QHash<QString, QString> cookieMap;
                        for (const auto& c : resp.setCookies) {
                            const QString k = QString::fromUtf8(c.name());
                            const QString v = QString::fromUtf8(c.value());
                            if (!v.isEmpty() && v != QLatin1String("deleted")) cookieMap.insert(k, v);
                        }
                        const QString html = QString::fromUtf8(resp.body);
                        const QString loginErr = XlecxParser::parseLoginError(html);
                        if (!loginErr.isEmpty()) {
                            cb(false, loginErr);
                            return;
                        }
                        if (cookieMap.contains(QStringLiteral("dle_user_id")) && cookieMap.contains(QStringLiteral("dle_password"))) {
                            QString uname = XlecxParser::parseLoggedInUsername(html);
                            if (uname.isEmpty()) uname = username;
                            if (m_cookies) m_cookies->setXlecxSession(cookieMap, uname);
                            cb(true, {});
                            return;
                        }
                        cb(false, QStringLiteral("Login no Xlecx falhou (verifique usuário/senha ou importe cookies)"));
                    });
}

void XlecxClient::verifySession(std::function<void(bool loggedIn, QString username)> cb) {
    getFollowManualRedirects(QUrl(QStringLiteral("https://xlecx.one/")), 4, true,
                             [this, cb = std::move(cb)](int, QString html, QUrl, QList<QNetworkCookie>, QString err) {
                                 if (!err.isEmpty()) { cb(false, {}); return; }
                                 const bool ok = XlecxParser::isLoggedInHtml(html);
                                 const QString user = XlecxParser::parseLoggedInUsername(html);
                                 if (ok && m_cookies && !user.isEmpty()) {
                                     m_cookies->setXlecxSession(m_cookies->xlecxCookies(), user);
                                 }
                                 cb(ok, user);
                             });
}

} // namespace acervo
