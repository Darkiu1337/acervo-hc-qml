#include "NetworkClient.h"
#include "../core/DatabaseManager.h"
#include "../core/Logger.h"
#include "../core/SettingsManager.h"
#include "CookieJar.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QSslCertificate>
#include <QSslError>
#include <QTimer>
#include <memory>

namespace acervo {

namespace {

bool dnsNameMatchesHost(const QString& pattern, const QString& host) {
    const QString p = pattern.trimmed().toLower();
    const QString h = host.trimmed().toLower();
    if (p.isEmpty() || h.isEmpty()) return false;
    if (p == h) return true;
    if (p.startsWith(QStringLiteral("*."))) {
        const QString suffix = p.mid(1); // ".example.com"
        if (h.endsWith(suffix) && h.size() > suffix.size()) {
            // Wildcard matches a single leftmost label only
            const QString left = h.left(h.size() - suffix.size());
            return !left.contains(QLatin1Char('.'));
        }
    }
    return false;
}

bool certificateMatchesHost(const QSslCertificate& cert, const QString& expectedHost) {
    if (cert.isNull() || expectedHost.isEmpty()) return false;
    const auto altNames = cert.subjectAlternativeNames();
    const auto dnsEntries = altNames.values(QSsl::DnsEntry);
    if (!dnsEntries.isEmpty()) {
        for (const QString& dns : dnsEntries) {
            if (dnsNameMatchesHost(dns, expectedHost)) return true;
        }
        return false;
    }
    const auto cns = cert.subjectInfo(QSslCertificate::CommonName);
    for (const QString& cn : cns) {
        if (dnsNameMatchesHost(cn, expectedHost)) return true;
    }
    return false;
}

void attachFrontedSslHandler(QNetworkReply* reply, const QString& frontedHost) {
    if (!reply || frontedHost.isEmpty()) return;
    QObject::connect(reply, &QNetworkReply::sslErrors, reply,
                     [reply, frontedHost](const QList<QSslError>& errors) {
                         QList<QSslError> ignorable;
                         for (const QSslError& err : errors) {
                             if (err.error() == QSslError::HostNameMismatch &&
                                 certificateMatchesHost(err.certificate(), frontedHost)) {
                                 ignorable.append(err);
                             } else {
                                 ACERVO_LOG_WARN("network",
                                                 QStringLiteral("Rejected SSL error for fronted host %1: %2")
                                                     .arg(frontedHost, err.errorString()));
                                 return;
                             }
                         }
                         if (!ignorable.isEmpty()) {
                             reply->ignoreSslErrors(ignorable);
                         }
                     });
}

} // namespace

NetworkClient::NetworkClient(SettingsManager* settings, DatabaseManager* db, CookieJar* cookies, QObject* parent)
    : QObject(parent), m_settings(settings), m_db(db), m_cookies(cookies) {
    m_hostIps = {
        {QStringLiteral("e-hentai.org"), {QStringLiteral("172.66.132.196"), QStringLiteral("172.66.140.62")}},
        {QStringLiteral("exhentai.org"), {
            QStringLiteral("178.175.128.251"), QStringLiteral("178.175.128.252"),
            QStringLiteral("178.175.128.253"), QStringLiteral("178.175.128.254"),
            QStringLiteral("178.175.129.251"), QStringLiteral("178.175.129.252"),
            QStringLiteral("178.175.129.253"), QStringLiteral("178.175.129.254"),
            QStringLiteral("178.175.132.19"), QStringLiteral("178.175.132.20"),
            QStringLiteral("178.175.132.21"), QStringLiteral("178.175.132.22"),
        }},
        {QStringLiteral("upld.e-hentai.org"), {QStringLiteral("95.211.208.236"), QStringLiteral("89.149.221.236")}},
        {QStringLiteral("api.e-hentai.org"), {
            QStringLiteral("37.48.92.161"), QStringLiteral("212.7.202.51"),
            QStringLiteral("5.79.104.110"), QStringLiteral("37.48.81.204"), QStringLiteral("212.7.200.104"),
        }},
        {QStringLiteral("forums.e-hentai.org"), {QStringLiteral("172.66.132.196"), QStringLiteral("172.66.140.62")}},
    };

    applyProxySettings();
    if (m_settings) {
        connect(m_settings, &SettingsManager::networkSettingsChanged, this, &NetworkClient::applyProxySettings);
    }
}

QString NetworkClient::defaultUserAgent() {
    return QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/134.0.0.0 Safari/537.36");
}

void NetworkClient::applyProxySettings() {
    if (!m_settings) return;
    const QString type = m_settings->proxyType().toLower();
    if (type == QLatin1String("system")) {
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        m_nam.setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
        return;
    }
    QNetworkProxyFactory::setUseSystemConfiguration(false);
    if (type == QLatin1String("direct") || m_settings->proxyAddress().trimmed().isEmpty()) {
        m_nam.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        return;
    }

    const QString addr = m_settings->proxyAddress().trimmed();
    QString host;
    quint16 port = 1080;
    const QUrl parsed = QUrl::fromUserInput(addr.contains(QStringLiteral("://")) ? addr : (QStringLiteral("http://") + addr));
    if (parsed.isValid() && !parsed.host().isEmpty()) {
        host = parsed.host();
        if (parsed.port() > 0 && parsed.port() <= 65535) {
            port = static_cast<quint16>(parsed.port());
        }
    } else {
        host = addr;
        const int colon = addr.lastIndexOf(QLatin1Char(':'));
        if (colon > 0) {
            host = addr.left(colon);
            bool okPort = false;
            const int p = addr.mid(colon + 1).toInt(&okPort);
            if (okPort && p > 0 && p <= 65535) port = static_cast<quint16>(p);
        }
    }
    if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']'))) {
        host = host.mid(1, host.size() - 2);
    }

    QNetworkProxy::ProxyType pt = QNetworkProxy::HttpProxy;
    if (type == QLatin1String("socks5") || type == QLatin1String("socks4")) {
        pt = QNetworkProxy::Socks5Proxy;
    }
    QNetworkProxy proxy(pt, host, port, m_settings->proxyUsername(), m_settings->proxyPassword());
    m_nam.setProxy(proxy);
}

QString NetworkClient::pickFrontedIp(const QString& host) {
    const QString normHost = host.toLower();
    const QStringList ips = m_hostIps.value(normHost);
    if (ips.isEmpty()) return {};
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int idx = m_hostRoundRobin.value(normHost, 0);
    for (int i = 0; i < ips.size(); ++i) {
        const QString& cand = ips.at((idx + i) % ips.size());
        if (m_quarantinedIps.value(cand, 0) < now) {
            m_hostRoundRobin.insert(normHost, (idx + i + 1) % ips.size());
            return cand;
        }
    }
    return ips.at(idx % ips.size());
}

void NetworkClient::quarantineIp(const QString& ip) {
    if (ip.isEmpty()) return;
    m_quarantinedIps.insert(ip, QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000);
}

QString NetworkClient::cacheKeyFor(const QUrl& url, bool ignoreQueryParams) const {
    QUrl u = url;
    if (ignoreQueryParams) u.setQuery(QString());
    return QString::fromLatin1(QCryptographicHash::hash(u.toEncoded(), QCryptographicHash::Md5).toHex());
}

void NetworkClient::invalidateCacheForUrlPrefix(const QString& prefix) {
    if (m_db) m_db->deleteHttpCacheByUrlPrefix(prefix);
}

QNetworkRequest NetworkClient::buildRequest(const QUrl& originalUrl, const RequestOptions& opts,
                                            QString* outFrontedHost, QString* outFrontedIp) {
    QUrl effectiveUrl = originalUrl;
    QString frontedHost;
    QString frontedIp;

    const bool hasExplicitProxy = m_settings &&
                                  m_settings->proxyType().toLower() != QLatin1String("direct") &&
                                  m_settings->proxyType().toLower() != QLatin1String("system") &&
                                  !m_settings->proxyAddress().trimmed().isEmpty();

    if (opts.allowDomainFronting && !hasExplicitProxy && m_settings && m_settings->enableDomainFronting()) {
        const QString h = originalUrl.host().toLower();
        const QString ip = pickFrontedIp(h);
        if (!ip.isEmpty()) {
            effectiveUrl.setHost(ip);
            frontedHost = h;
            frontedIp = ip;
        }
    }

    if (outFrontedHost) *outFrontedHost = frontedHost;
    if (outFrontedIp) *outFrontedIp = frontedIp;

    QNetworkRequest req(effectiveUrl);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     opts.followRedirects ? QNetworkRequest::NoLessSafeRedirectPolicy
                                          : QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

    const int timeout = opts.timeoutMs > 0 ? opts.timeoutMs
                                           : (m_settings ? m_settings->receiveTimeoutMs() : 15000);
    req.setTransferTimeout(timeout);

    req.setRawHeader("User-Agent", defaultUserAgent().toUtf8());
    req.setRawHeader("Accept-Language", "en-US,en;q=0.9");

    if (!frontedHost.isEmpty()) {
        req.setRawHeader("Host", frontedHost.toUtf8());
    }

    const QString origHost = originalUrl.host().toLower();
    if (opts.useEhCookies && m_cookies && CookieJar::isEhHost(origHost)) {
        const bool isExHost = (origHost == QLatin1String("exhentai.org") || origHost.endsWith(QLatin1String(".exhentai.org")));
        req.setRawHeader("Cookie", m_cookies->ehCookieHeader(isExHost).toUtf8());
    } else if (opts.useXlecxCookies && m_cookies && CookieJar::isXlecxHost(origHost) &&
               originalUrl.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0) {
        const QString hdr = m_cookies->xlecxCookieHeader();
        if (!hdr.isEmpty()) req.setRawHeader("Cookie", hdr.toUtf8());
    }

    for (auto it = opts.headers.constBegin(); it != opts.headers.constEnd(); ++it) {
        req.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    }
    return req;
}

void NetworkClient::wireReply(QNetworkReply* reply, const QUrl& originalUrl, const RequestOptions& opts,
                              const QString& frontedHost, const QString& frontedIp,
                              std::function<void(HttpResponse)> callback) {
    if (!frontedIp.isEmpty()) {
        attachFrontedSslHandler(reply, frontedHost);
    }

    connect(reply, &QNetworkReply::finished, this, [this, reply, originalUrl, opts, frontedIp, callback = std::move(callback)]() {
        HttpResponse resp;
        resp.statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        resp.finalUrl = reply->url();
        resp.body = reply->readAll();

        for (const auto& pair : reply->rawHeaderPairs()) {
            const QString k = QString::fromLatin1(pair.first).toLower();
            const QString v = QString::fromLatin1(pair.second);
            resp.headers.insert(k, v);
        }

        const QVariant setCookieVar = reply->header(QNetworkRequest::SetCookieHeader);
        if (setCookieVar.isValid()) {
            resp.setCookies = setCookieVar.value<QList<QNetworkCookie>>();
        }

        if (opts.useEhCookies && m_cookies && !resp.setCookies.isEmpty() &&
            CookieJar::isEhHost(originalUrl.host())) {
            m_cookies->storeEhCookies(resp.setCookies);
        }

        if (reply->error() != QNetworkReply::NoError && resp.statusCode == 0) {
            resp.errorString = reply->errorString();
            if (!frontedIp.isEmpty()) quarantineIp(frontedIp);
        } else if (reply->error() != QNetworkReply::NoError && resp.statusCode >= 500) {
            resp.errorString = QStringLiteral("HTTP %1: %2").arg(resp.statusCode).arg(reply->errorString());
            if (!frontedIp.isEmpty()) quarantineIp(frontedIp);
        }

        const bool cacheAllowed = !opts.cacheValidator || opts.cacheValidator(resp);
        if (opts.useCache && m_db && cacheAllowed && resp.errorString.isEmpty() &&
            (resp.statusCode == 200 || resp.statusCode == 203 || resp.statusCode == 304) &&
            !resp.body.isEmpty()) {
            HttpCacheRow row;
            row.cacheKey = cacheKeyFor(originalUrl, opts.ignoreCacheQueryParams);
            row.url = originalUrl.toString();
            row.expireEpochMs = QDateTime::currentMSecsSinceEpoch() + qint64(opts.cacheTtlSeconds) * 1000;
            row.content = resp.body;
            m_db->putHttpCache(row);
        }

        reply->deleteLater();
        if (callback) callback(std::move(resp));
    });
}

QNetworkReply* NetworkClient::get(const QUrl& url, const RequestOptions& opts,
                                  std::function<void(HttpResponse)> callback) {
    if (opts.useCache && m_db) {
        const QString key = cacheKeyFor(url, opts.ignoreCacheQueryParams);
        if (const auto cached = m_db->getHttpCache(key); cached.has_value()) {
            HttpResponse resp;
            resp.statusCode = 200;
            resp.body = cached->content;
            resp.fromCache = true;
            resp.finalUrl = url;
            QTimer::singleShot(0, this, [cb = std::move(callback), r = std::move(resp)]() mutable {
                if (cb) cb(std::move(r));
            });
            return nullptr;
        }
    }

    QString frontedHost, frontedIp;
    QNetworkRequest req = buildRequest(url, opts, &frontedHost, &frontedIp);
    QNetworkReply* reply = m_nam.get(req);
    wireReply(reply, url, opts, frontedHost, frontedIp, std::move(callback));
    return reply;
}

QNetworkReply* NetworkClient::postForm(const QUrl& url, const QByteArray& formBody, const RequestOptions& opts,
                                       std::function<void(HttpResponse)> callback) {
    return sendCustom("POST", url, formBody, QStringLiteral("application/x-www-form-urlencoded"), opts, std::move(callback));
}

QNetworkReply* NetworkClient::postJson(const QUrl& url, const QByteArray& jsonBody, const RequestOptions& opts,
                                       std::function<void(HttpResponse)> callback) {
    return sendCustom("POST", url, jsonBody, QStringLiteral("application/json"), opts, std::move(callback));
}

QNetworkReply* NetworkClient::sendCustom(const QByteArray& verb, const QUrl& url, const QByteArray& body,
                                         const QString& contentType, const RequestOptions& opts,
                                         std::function<void(HttpResponse)> callback) {
    QString frontedHost, frontedIp;
    QNetworkRequest req = buildRequest(url, opts, &frontedHost, &frontedIp);
    if (!contentType.isEmpty()) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    }
    QNetworkReply* reply = nullptr;
    if (verb == "POST") {
        reply = m_nam.post(req, body);
    } else if (verb == "DELETE") {
        reply = m_nam.deleteResource(req);
    } else {
        reply = m_nam.sendCustomRequest(req, verb, body);
    }
    wireReply(reply, url, opts, frontedHost, frontedIp, std::move(callback));
    return reply;
}

QNetworkReply* NetworkClient::downloadToFile(const QUrl& url, const QString& destPath, const RequestOptions& opts,
                                             std::function<void(qint64 received, qint64 total)> onProgress,
                                             std::function<void(bool ok, int statusCode, const QString& error)> onFinished) {
    QDir().mkpath(QFileInfo(destPath).absolutePath());
    const quint32 nonce = QRandomGenerator::global()->generate();
    const QString partPath = QStringLiteral("%1.%2.part").arg(destPath).arg(nonce, 8, 16, QLatin1Char('0'));

    QString frontedHost, frontedIp;
    QNetworkRequest req = buildRequest(url, opts, &frontedHost, &frontedIp);
    QNetworkReply* reply = m_nam.get(req);
    auto* file = new QFile(partPath, reply);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = file->errorString();
        reply->abort();
        reply->deleteLater();
        QTimer::singleShot(0, this, [onFinished = std::move(onFinished), err]() {
            if (onFinished) onFinished(false, 0, err);
        });
        return nullptr;
    }

    if (!frontedIp.isEmpty()) {
        attachFrontedSslHandler(reply, frontedHost);
    }

    auto writeFailed = std::make_shared<bool>(false);
    auto writeErr = std::make_shared<QString>();

    connect(reply, &QNetworkReply::readyRead, reply, [reply, file, writeFailed, writeErr]() {
        if (*writeFailed) return;
        const QByteArray chunk = reply->readAll();
        if (!chunk.isEmpty() && file->write(chunk) != chunk.size()) {
            *writeFailed = true;
            *writeErr = file->errorString().isEmpty() ? QStringLiteral("Erro ao gravar arquivo em disco") : file->errorString();
            reply->abort();
        }
    });

    if (onProgress) {
        connect(reply, &QNetworkReply::downloadProgress, reply, [onProgress = std::move(onProgress)](qint64 r, qint64 t) {
            onProgress(r, t);
        });
    }

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, file, partPath, destPath, frontedIp, writeFailed, writeErr, onFinished = std::move(onFinished)]() {
                if (!*writeFailed) {
                    const QByteArray tail = reply->readAll();
                    if (!tail.isEmpty() && file->write(tail) != tail.size()) {
                        *writeFailed = true;
                        *writeErr = file->errorString();
                    }
                }
                if (!*writeFailed && !file->flush()) {
                    *writeFailed = true;
                    *writeErr = file->errorString();
                }
                file->close();

                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const QString contentType = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
                const bool ok = !*writeFailed && reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
                QString err;
                if (*writeFailed) {
                    err = *writeErr;
                } else if (!ok) {
                    err = reply->errorString().isEmpty() ? QStringLiteral("HTTP %1").arg(status) : reply->errorString();
                    if (!frontedIp.isEmpty() && (status == 0 || status >= 500)) {
                        quarantineIp(frontedIp);
                    }
                }

                if (ok && contentType.contains(QStringLiteral("text/html"))) {
                    QFile::remove(partPath);
                    reply->deleteLater();
                    if (onFinished) onFinished(false, status, QStringLiteral("Received HTML error page instead of binary data"));
                    return;
                }

                if (ok) {
                    QFile::remove(destPath);
                    if (!QFile::rename(partPath, destPath)) {
                        QFile::remove(partPath);
                        reply->deleteLater();
                        if (onFinished) onFinished(false, status, QStringLiteral("Failed to move downloaded file"));
                        return;
                    }
                } else {
                    QFile::remove(partPath);
                }

                reply->deleteLater();
                if (onFinished) onFinished(ok, status, err);
            });

    return reply;
}

} // namespace acervo
