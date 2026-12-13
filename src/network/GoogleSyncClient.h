#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <functional>

namespace acervo {

class NetworkClient;

struct GoogleTokenBundle {
    QString accessToken;
    QString refreshToken;
    qint64 expiresAtMs = 0;
    QString email;
    QString name;
    QString picture;
};

struct GoogleDriveFileMeta {
    QString id;
    QString name;
    QString modifiedTime;
    qint64 size = 0;
};

class GoogleSyncClient : public QObject {
    Q_OBJECT
public:
    explicit GoogleSyncClient(NetworkClient* net, QObject* parent = nullptr);
    ~GoogleSyncClient() override;

    static QPair<QString, QString> parseCredentialsText(const QString& raw);
    static QByteArray gzipCompress(const QByteArray& raw);
    static QByteArray gzipDecompress(const QByteArray& data);

    void startOAuthFlow(const QString& clientId, const QString& clientSecret,
                        std::function<void(bool ok, GoogleTokenBundle bundle, QString error)> cb);
    void cancelOAuthFlow();

    void refreshToken(const QString& clientId, const QString& clientSecret, const QString& refreshTok,
                      std::function<void(bool ok, QString accessToken, qint64 expiresAtMs, QString error)> cb);
    void revokeToken(const QString& token, std::function<void(bool ok)> cb);

    // Google Drive appDataFolder REST v3
    void listSyncFiles(const QString& accessToken, const QString& fileName,
                       std::function<void(bool ok, QList<GoogleDriveFileMeta> files, QString error)> cb);
    void downloadFile(const QString& accessToken, const QString& fileId,
                      std::function<void(bool ok, QByteArray data, QString error)> cb);
    void uploadSyncFile(const QString& accessToken, const QString& existingFileId,
                        const QString& fileName, const QByteArray& gzippedBytes,
                        std::function<void(bool ok, GoogleDriveFileMeta meta, QString error)> cb);
    void deleteFile(const QString& accessToken, const QString& fileId,
                    std::function<void(bool ok, QString error)> cb);

private:
    void exchangeCode(const QString& clientId, const QString& clientSecret, const QString& code,
                      const QString& verifier, const QString& redirectUri,
                      std::function<void(bool, GoogleTokenBundle, QString)> cb);
    void fetchUserInfo(GoogleTokenBundle bundle,
                       std::function<void(bool, GoogleTokenBundle, QString)> cb);
    static QString randomBase64Url(int numBytes);

    NetworkClient* m_net = nullptr;
    QTcpServer* m_loopback = nullptr;
    QTimer* m_oauthTimeout = nullptr;
};

} // namespace acervo
