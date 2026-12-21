#include "GoogleSyncClient.h"
#include "NetworkClient.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <zlib.h>

namespace acervo {

GoogleSyncClient::GoogleSyncClient(NetworkClient* net, QObject* parent) : QObject(parent), m_net(net) {}

GoogleSyncClient::~GoogleSyncClient() {
    cancelOAuthFlow();
}

QPair<QString, QString> GoogleSyncClient::parseCredentialsText(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty()) return {};

    // Try JSON (Google Cloud Console client_secret_*.json)
    const auto doc = QJsonDocument::fromJson(s.toUtf8());
    if (doc.isObject()) {
        QJsonObject obj = doc.object();
        for (const QString& wrapper : {QStringLiteral("installed"), QStringLiteral("web"),
                                       QStringLiteral("desktop"), QStringLiteral("android"), QStringLiteral("ios")}) {
            if (obj.contains(wrapper) && obj.value(wrapper).isObject()) {
                obj = obj.value(wrapper).toObject();
                break;
            }
        }
        const QString cid = obj.value(QStringLiteral("client_id")).toString().trimmed();
        const QString sec = obj.value(QStringLiteral("client_secret")).toString().trimmed();
        if (!cid.isEmpty() || !sec.isEmpty()) return {cid, sec};
    }

    static const QRegularExpression cidRe(QStringLiteral(R"(([A-Za-z0-9_-]+\.apps\.googleusercontent\.com))"));
    static const QRegularExpression secRe(QStringLiteral(R"((GOCSPX-[A-Za-z0-9_-]+))"));
    QString cid, sec;
    if (const auto m = cidRe.match(s); m.hasMatch()) cid = m.captured(1);
    if (const auto m = secRe.match(s); m.hasMatch()) sec = m.captured(1);
    if (!cid.isEmpty() || !sec.isEmpty()) return {cid, sec};

    const int colon = s.indexOf(QLatin1Char(':'));
    if (colon > 0) return {s.left(colon).trimmed(), s.mid(colon + 1).trimmed()};
    return {s, {}};
}

QByteArray GoogleSyncClient::gzipCompress(const QByteArray& raw) {
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return raw;
    }
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.data()));
    zs.avail_in = static_cast<uInt>(raw.size());

    QByteArray out;
    char buf[16384];
    int ret = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        ret = deflate(&zs, Z_FINISH);
        const int produced = static_cast<int>(sizeof(buf) - zs.avail_out);
        if (produced > 0) out.append(buf, produced);
    } while (ret == Z_OK);

    deflateEnd(&zs);
    return (ret == Z_STREAM_END) ? out : raw;
}

QByteArray GoogleSyncClient::gzipDecompress(const QByteArray& data) {
    constexpr qint64 kMaxDecompressedBytes = 64LL * 1024 * 1024; // 64 MiB safety cap
    if (data.size() < 2 || static_cast<unsigned char>(data[0]) != 0x1f || static_cast<unsigned char>(data[1]) != 0x8b) {
        return data.size() <= kMaxDecompressedBytes ? data : QByteArray{};
    }
    z_stream zs{};
    if (inflateInit2(&zs, 15 + 32) != Z_OK) return {};
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    zs.avail_in = static_cast<uInt>(data.size());

    QByteArray out;
    char buf[32768];
    int ret = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, Z_NO_FLUSH);
        const int produced = static_cast<int>(sizeof(buf) - zs.avail_out);
        if (produced > 0) {
            if (out.size() + produced > kMaxDecompressedBytes) {
                inflateEnd(&zs);
                return {};
            }
            out.append(buf, produced);
        }
    } while (ret == Z_OK);

    inflateEnd(&zs);
    return (ret == Z_STREAM_END) ? out : QByteArray{};
}

QString GoogleSyncClient::randomBase64Url(int numBytes) {
    QByteArray bytes(numBytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(bytes.begin(), bytes.end());
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void GoogleSyncClient::cancelOAuthFlow() {
    if (m_oauthTimeout) {
        m_oauthTimeout->stop();
        m_oauthTimeout->deleteLater();
        m_oauthTimeout = nullptr;
    }
    if (m_loopback) {
        m_loopback->close();
        m_loopback->deleteLater();
        m_loopback = nullptr;
    }
}

void GoogleSyncClient::startOAuthFlow(const QString& clientId, const QString& clientSecret,
                                      std::function<void(bool, GoogleTokenBundle, QString)> cb) {
    cancelOAuthFlow();
    if (clientId.trimmed().isEmpty() || clientSecret.trimmed().isEmpty()) {
        cb(false, {}, QStringLiteral("Configure Client ID e Client Secret OAuth do Google (tipo Desktop app)"));
        return;
    }

    m_loopback = new QTcpServer(this);
    if (!m_loopback->listen(QHostAddress::LocalHost, 0)) {
        cancelOAuthFlow();
        cb(false, {}, QStringLiteral("Falha ao abrir porta local de callback OAuth"));
        return;
    }

    const quint16 port = m_loopback->serverPort();
    const QString redirectUri = QStringLiteral("http://127.0.0.1:%1/oauth2callback").arg(port);
    const QString verifier = randomBase64Url(64);
    const QString challenge = QString::fromLatin1(
        QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    const QString state = randomBase64Url(24);

    auto sharedCb = std::make_shared<std::function<void(bool, GoogleTokenBundle, QString)>>(std::move(cb));

    m_oauthTimeout = new QTimer(this);
    m_oauthTimeout->setSingleShot(true);
    m_oauthTimeout->setInterval(180000);
    connect(m_oauthTimeout, &QTimer::timeout, this, [this, sharedCb]() {
        cancelOAuthFlow();
        if (*sharedCb) {
            auto fn = std::move(*sharedCb);
            fn(false, {}, QStringLiteral("Tempo esgotado aguardando autorização no navegador"));
        }
    });
    m_oauthTimeout->start();

    connect(m_loopback, &QTcpServer::newConnection, this,
            [this, clientId, clientSecret, verifier, redirectUri, state, sharedCb]() {
                if (!m_loopback) return;
                while (m_loopback && m_loopback->hasPendingConnections()) {
                    QTcpSocket* sock = m_loopback->nextPendingConnection();
                    if (!sock) break;
                    auto buf = std::make_shared<QByteArray>();
                    auto handled = std::make_shared<bool>(false);
                    connect(sock, &QTcpSocket::readyRead, this,
                            [this, sock, buf, handled, clientId, clientSecret, verifier, redirectUri, state, sharedCb]() {
                                if (*handled) return;
                                buf->append(sock->readAll());
                                if (buf->size() > 16384) {
                                    *handled = true;
                                    sock->disconnectFromHost();
                                    return;
                                }
                                const int headerEnd = buf->indexOf("\r\n\r\n");
                                const int firstLineEnd = buf->indexOf("\r\n");
                                if (headerEnd < 0 && firstLineEnd < 0) return;

                                *handled = true;
                                const QString line = QString::fromLatin1(buf->left(firstLineEnd));
                                const QStringList parts = line.split(QLatin1Char(' '));
                                const QString method = parts.value(0);
                                const QString target = parts.value(1);
                                const QUrl u(QStringLiteral("http://127.0.0.1") + target);

                                // Ignore browser /favicon.ico or unrelated requests without killing the OAuth listener
                                if (method != QLatin1String("GET") || u.path() != QLatin1String("/oauth2callback")) {
                                    const QByteArray notFound =
                                        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                                    sock->write(notFound);
                                    sock->flush();
                                    sock->disconnectFromHost();
                                    return;
                                }

                                const QUrlQuery q(u);
                                const QString code = q.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
                                const QString gotState = q.queryItemValue(QStringLiteral("state"), QUrl::FullyDecoded);
                                const QString err = q.queryItemValue(QStringLiteral("error"), QUrl::FullyDecoded);

                                const bool okReq = err.isEmpty() && !code.isEmpty() && gotState == state;
                                const QByteArray html =
                                    okReq
                                        ? QByteArray("<html><body style='background:#070707;color:#FAFAFA;font-family:sans-serif;padding:40px;text-align:center'>"
                                                     "<h2 style='color:#C8323C'>Acervo H&amp;C conectado</h2>"
                                                     "<p>Autorização concluída. Você já pode fechar esta aba e voltar ao aplicativo.</p></body></html>")
                                        : QByteArray("<html><body style='background:#070707;color:#FAFAFA;font-family:sans-serif;padding:40px;text-align:center'>"
                                                     "<h2 style='color:#C8323C'>Autorização cancelada ou inválida</h2></body></html>");
                                const QByteArray httpResp =
                                    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                                    QByteArray::number(html.size()) + "\r\n\r\n" + html;

                                // Detach socket from m_loopback so cancelOAuthFlow() won't abort flushing the response
                                sock->setParent(nullptr);
                                sock->write(httpResp);
                                sock->flush();
                                sock->disconnectFromHost();

                                cancelOAuthFlow();
                                if (!*sharedCb) return;
                                auto fn = std::move(*sharedCb);
                                if (!okReq) {
                                    fn(false, {}, err.isEmpty() ? QStringLiteral("Estado OAuth inválido") : err);
                                    return;
                                }
                                exchangeCode(clientId, clientSecret, code, verifier, redirectUri, std::move(fn));
                            });
                    connect(sock, &QTcpSocket::disconnected, sock, &QTcpSocket::deleteLater);
                }
            });

    QUrl authUrl(QStringLiteral("https://accounts.google.com/o/oauth2/v2/auth"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("client_id"), clientId);
    q.addQueryItem(QStringLiteral("redirect_uri"), redirectUri);
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("scope"), QStringLiteral("https://www.googleapis.com/auth/drive.appdata openid email profile"));
    q.addQueryItem(QStringLiteral("code_challenge"), challenge);
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    q.addQueryItem(QStringLiteral("state"), state);
    q.addQueryItem(QStringLiteral("access_type"), QStringLiteral("offline"));
    q.addQueryItem(QStringLiteral("prompt"), QStringLiteral("consent"));
    authUrl.setQuery(q);

    if (!QDesktopServices::openUrl(authUrl)) {
        cancelOAuthFlow();
        if (*sharedCb) {
            auto fn = std::move(*sharedCb);
            fn(false, {}, QStringLiteral("Não foi possível abrir o navegador para autorização OAuth"));
        }
    }
}

void GoogleSyncClient::exchangeCode(const QString& clientId, const QString& clientSecret, const QString& code,
                                    const QString& verifier, const QString& redirectUri,
                                    std::function<void(bool, GoogleTokenBundle, QString)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("client_secret"), clientSecret);
    form.addQueryItem(QStringLiteral("code"), code);
    form.addQueryItem(QStringLiteral("code_verifier"), verifier);
    form.addQueryItem(QStringLiteral("redirect_uri"), redirectUri);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));

    QPointer<GoogleSyncClient> self(this);
    m_net->postForm(QUrl(QStringLiteral("https://oauth2.googleapis.com/token")),
                    form.toString(QUrl::FullyEncoded).toUtf8(), {},
                    [self, cb = std::move(cb)](HttpResponse resp) mutable {
                        if (!self) return;
                        const auto o = QJsonDocument::fromJson(resp.body).object();
                        if (!resp.ok() || !o.contains(QStringLiteral("access_token"))) {
                            cb(false, {}, o.value(QStringLiteral("error_description")).toString(resp.errorMessage()));
                            return;
                        }
                        GoogleTokenBundle b;
                        b.accessToken = o.value(QStringLiteral("access_token")).toString();
                        b.refreshToken = o.value(QStringLiteral("refresh_token")).toString();
                        b.expiresAtMs = QDateTime::currentMSecsSinceEpoch() + o.value(QStringLiteral("expires_in")).toInt(3600) * 1000LL;
                        self->fetchUserInfo(std::move(b), std::move(cb));
                    });
}

void GoogleSyncClient::fetchUserInfo(GoogleTokenBundle bundle,
                                     std::function<void(bool, GoogleTokenBundle, QString)> cb) {
    RequestOptions opts;
    opts.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ") + bundle.accessToken);
    m_net->get(QUrl(QStringLiteral("https://www.googleapis.com/oauth2/v3/userinfo")), opts,
               [bundle = std::move(bundle), cb = std::move(cb)](HttpResponse resp) mutable {
                   if (resp.ok()) {
                       const auto o = QJsonDocument::fromJson(resp.body).object();
                       bundle.email = o.value(QStringLiteral("email")).toString();
                       bundle.name = o.value(QStringLiteral("name")).toString();
                       bundle.picture = o.value(QStringLiteral("picture")).toString();
                   }
                   cb(true, std::move(bundle), {});
               });
}

void GoogleSyncClient::refreshToken(const QString& clientId, const QString& clientSecret, const QString& refreshTok,
                                    std::function<void(bool, QString, qint64, QString)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("client_secret"), clientSecret);
    form.addQueryItem(QStringLiteral("refresh_token"), refreshTok);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));

    m_net->postForm(QUrl(QStringLiteral("https://oauth2.googleapis.com/token")),
                    form.toString(QUrl::FullyEncoded).toUtf8(), {},
                    [cb = std::move(cb)](HttpResponse resp) {
                        const auto o = QJsonDocument::fromJson(resp.body).object();
                        if (!resp.ok() || !o.contains(QStringLiteral("access_token"))) {
                            cb(false, {}, 0, o.value(QStringLiteral("error")).toString(resp.errorString));
                            return;
                        }
                        const qint64 exp = QDateTime::currentMSecsSinceEpoch() + o.value(QStringLiteral("expires_in")).toInt(3600) * 1000LL;
                        cb(true, o.value(QStringLiteral("access_token")).toString(), exp, {});
                    });
}

void GoogleSyncClient::revokeToken(const QString& token, std::function<void(bool)> cb) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("token"), token);
    m_net->postForm(QUrl(QStringLiteral("https://oauth2.googleapis.com/revoke")),
                    form.toString(QUrl::FullyEncoded).toUtf8(), {},
                    [cb = std::move(cb)](HttpResponse resp) { cb(resp.ok()); });
}

void GoogleSyncClient::listSyncFiles(const QString& accessToken, const QString& fileName,
                                     std::function<void(bool, QList<GoogleDriveFileMeta>, QString)> cb) {
    QUrl url(QStringLiteral("https://www.googleapis.com/drive/v3/files"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("spaces"), QStringLiteral("appDataFolder"));
    q.addQueryItem(QStringLiteral("q"), QStringLiteral("name = '%1' and trashed = false").arg(fileName));
    q.addQueryItem(QStringLiteral("fields"), QStringLiteral("files(id,name,modifiedTime,size)"));
    q.addQueryItem(QStringLiteral("orderBy"), QStringLiteral("modifiedTime desc"));
    q.addQueryItem(QStringLiteral("pageSize"), QStringLiteral("10"));
    url.setQuery(q);

    RequestOptions opts;
    opts.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ") + accessToken);
    m_net->get(url, opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
        QList<GoogleDriveFileMeta> out;
        const auto files = QJsonDocument::fromJson(resp.body).object().value(QStringLiteral("files")).toArray();
        for (const auto& v : files) {
            const auto o = v.toObject();
            out.append({o.value(QStringLiteral("id")).toString(), o.value(QStringLiteral("name")).toString(),
                        o.value(QStringLiteral("modifiedTime")).toString(), o.value(QStringLiteral("size")).toString().toLongLong()});
        }
        cb(true, std::move(out), {});
    });
}

void GoogleSyncClient::downloadFile(const QString& accessToken, const QString& fileId,
                                    std::function<void(bool, QByteArray, QString)> cb) {
    const QUrl url(QStringLiteral("https://www.googleapis.com/drive/v3/files/%1?alt=media").arg(fileId));
    RequestOptions opts;
    opts.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ") + accessToken);
    m_net->get(url, opts, [cb = std::move(cb)](HttpResponse resp) {
        if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
        cb(true, resp.body, {});
    });
}

void GoogleSyncClient::uploadSyncFile(const QString& accessToken, const QString& existingFileId,
                                      const QString& fileName, const QByteArray& gzippedBytes,
                                      std::function<void(bool, GoogleDriveFileMeta, QString)> cb) {
    RequestOptions opts;
    opts.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ") + accessToken);

    auto parseMeta = [](const QByteArray& body) {
        const auto o = QJsonDocument::fromJson(body).object();
        return GoogleDriveFileMeta{o.value(QStringLiteral("id")).toString(), o.value(QStringLiteral("name")).toString(),
                                   o.value(QStringLiteral("modifiedTime")).toString(), o.value(QStringLiteral("size")).toString().toLongLong()};
    };

    if (!existingFileId.isEmpty()) {
        const QUrl url(QStringLiteral("https://www.googleapis.com/upload/drive/v3/files/%1?uploadType=media&fields=id,name,modifiedTime,size").arg(existingFileId));
        m_net->sendCustom("PATCH", url, gzippedBytes, QStringLiteral("application/gzip"), opts,
                          [this, accessToken, fileName, gzippedBytes, parseMeta, cb = std::move(cb)](HttpResponse resp) mutable {
                              if (resp.statusCode == 404) {
                                  uploadSyncFile(accessToken, QString(), fileName, gzippedBytes, std::move(cb));
                                  return;
                              }
                              if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
                              cb(true, parseMeta(resp.body), {});
                          });
        return;
    }

    const QByteArray boundary = "acervo_hc_drive_sync_boundary_v1";
    const QJsonObject metaObj{{QStringLiteral("name"), fileName}, {QStringLiteral("parents"), QJsonArray{QStringLiteral("appDataFolder")}}};
    QByteArray body;
    body += "--" + boundary + "\r\n";
    body += "Content-Type: application/json; charset=UTF-8\r\n\r\n";
    body += QJsonDocument(metaObj).toJson(QJsonDocument::Compact) + "\r\n";
    body += "--" + boundary + "\r\n";
    body += "Content-Type: application/gzip\r\n\r\n";
    body += gzippedBytes + "\r\n";
    body += "--" + boundary + "--\r\n";

    const QUrl url(QStringLiteral("https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id,name,modifiedTime,size"));
    m_net->sendCustom("POST", url, body,
                      QStringLiteral("multipart/related; boundary=%1").arg(QString::fromLatin1(boundary)),
                      opts, [parseMeta, cb = std::move(cb)](HttpResponse resp) {
                          if (!resp.ok()) { cb(false, {}, resp.errorString); return; }
                          cb(true, parseMeta(resp.body), {});
                      });
}

void GoogleSyncClient::deleteFile(const QString& accessToken, const QString& fileId,
                                  std::function<void(bool, QString)> cb) {
    const QUrl url(QStringLiteral("https://www.googleapis.com/drive/v3/files/%1").arg(fileId));
    RequestOptions opts;
    opts.headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer ") + accessToken);
    m_net->sendCustom("DELETE", url, {}, {}, opts, [cb = std::move(cb)](HttpResponse resp) {
        cb(resp.ok() || resp.statusCode == 404, resp.errorString);
    });
}

} // namespace acervo
