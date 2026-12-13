#pragma once

#include "../models/GalleryTypes.h"
#include "XlecxParser.h"
#include <QNetworkCookie>
#include <QObject>
#include <QString>
#include <functional>

namespace acervo {

class NetworkClient;
class CookieJar;
class DatabaseManager;

class XlecxClient : public QObject {
    Q_OBJECT
public:
    explicit XlecxClient(NetworkClient* net, CookieJar* cookies, DatabaseManager* db, QObject* parent = nullptr);

    void fetchListing(const XlecxFilter& filter, int page,
                      std::function<void(GalleryPageResult, QString error)> cb);
    void fetchDetail(const QString& url, qint64 externalId,
                     std::function<void(std::optional<GalleryDetail>, QString error)> cb);
    void fetchTagCatalog(bool forceRefresh,
                         std::function<void(QList<XlecxTagCatalogEntry>, QString error)> cb);
    void login(const QString& username, const QString& password,
               std::function<void(bool ok, QString error)> cb);
    void verifySession(std::function<void(bool loggedIn, QString username)> cb);

    static QMap<QString, QString> defaultHeaders();

private:
    void getFollowManualRedirects(const QUrl& url, int maxHops, bool sendCookies,
                                  std::function<void(int statusCode, QString html, QUrl finalUrl,
                                                     QList<QNetworkCookie> cookies, QString error)> cb);
    static QUrl repairRedirectUrl(const QUrl& baseUrl, const QString& rawLocation);

    NetworkClient* m_net = nullptr;
    CookieJar* m_cookies = nullptr;
    DatabaseManager* m_db = nullptr;
    QList<XlecxTagCatalogEntry> m_cachedTags;
};

} // namespace acervo
