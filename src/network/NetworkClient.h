#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QString>
#include <QUrl>
#include <functional>

namespace acervo {

class DatabaseManager;
class SettingsManager;
class CookieJar;

struct HttpResponse {
    int statusCode = 0;
    QByteArray body;
    QMap<QString, QString> headers;
    QList<QNetworkCookie> setCookies;
    QString errorString;
    bool fromCache = false;
    QUrl finalUrl;

    bool ok() const { return errorString.isEmpty() && statusCode >= 200 && statusCode < 400; }
    QString errorMessage() const {
        if (!errorString.isEmpty()) return errorString;
        if (statusCode >= 400) return QStringLiteral("HTTP %1").arg(statusCode);
        return QStringLiteral("Erro de rede");
    }
};

struct RequestOptions {
    QMap<QString, QString> headers;
    bool useEhCookies = false;
    bool useXlecxCookies = false;
    bool allowDomainFronting = false;
    bool followRedirects = true;
    bool useCache = false;
    bool ignoreCacheQueryParams = false;
    int cacheTtlSeconds = 3600;
    int timeoutMs = 0; // 0 = use SettingsManager default
    std::function<bool(const HttpResponse&)> cacheValidator;
};

class NetworkClient : public QObject {
    Q_OBJECT
public:
    explicit NetworkClient(SettingsManager* settings, DatabaseManager* db, CookieJar* cookies, QObject* parent = nullptr);

    void applyProxySettings();

    QNetworkReply* get(const QUrl& url, const RequestOptions& opts,
                       std::function<void(HttpResponse)> callback);
    QNetworkReply* postForm(const QUrl& url, const QByteArray& formBody, const RequestOptions& opts,
                            std::function<void(HttpResponse)> callback);
    QNetworkReply* postJson(const QUrl& url, const QByteArray& jsonBody, const RequestOptions& opts,
                            std::function<void(HttpResponse)> callback);
    QNetworkReply* sendCustom(const QByteArray& verb, const QUrl& url, const QByteArray& body,
                              const QString& contentType, const RequestOptions& opts,
                              std::function<void(HttpResponse)> callback);

    QNetworkReply* downloadToFile(const QUrl& url, const QString& destPath, const RequestOptions& opts,
                                  std::function<void(qint64 received, qint64 total)> onProgress,
                                  std::function<void(bool ok, int statusCode, const QString& error)> onFinished);

    QString cacheKeyFor(const QUrl& url, bool ignoreQueryParams) const;
    void invalidateCacheForUrlPrefix(const QString& prefix);

    static QString defaultUserAgent();

private:
    QNetworkRequest buildRequest(const QUrl& originalUrl, const RequestOptions& opts,
                                 QString* outFrontedHost = nullptr, QString* outFrontedIp = nullptr);
    QString pickFrontedIp(const QString& host);
    void quarantineIp(const QString& ip);
    void wireReply(QNetworkReply* reply, const QUrl& originalUrl, const RequestOptions& opts,
                   const QString& frontedHost, const QString& frontedIp,
                   std::function<void(HttpResponse)> callback);

    SettingsManager* m_settings = nullptr;
    DatabaseManager* m_db = nullptr;
    CookieJar* m_cookies = nullptr;
    QNetworkAccessManager m_nam;

    QHash<QString, QStringList> m_hostIps;
    QHash<QString, int> m_hostRoundRobin;
    QHash<QString, qint64> m_quarantinedIps; // ip -> expiry epoch ms
};

} // namespace acervo
