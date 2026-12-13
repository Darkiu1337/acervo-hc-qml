#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

namespace acervo {

class DatabaseManager;
class SettingsManager;
class CookieJar;
class GoogleSyncClient;
class AlreadyReadService;
class LocalFavoriteService;
class ReadProgressService;
class WatchedProgressService;
class HistoryService;
class QuickSearchService;
class BlockRuleService;

class GoogleSyncService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool signedIn READ isSignedIn NOTIFY stateChanged)
    Q_PROPERTY(bool syncing READ isSyncing NOTIFY stateChanged)
    Q_PROPERTY(QString accountEmail READ accountEmail NOTIFY stateChanged)
    Q_PROPERTY(QString accountName READ accountName NOTIFY stateChanged)
    Q_PROPERTY(QString accountPicture READ accountPicture NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)
    Q_PROPERTY(QString lastSyncTime READ lastSyncTime NOTIFY stateChanged)
    Q_PROPERTY(qint64 backupSizeBytes READ backupSizeBytes NOTIFY stateChanged)

public:
    explicit GoogleSyncService(DatabaseManager* db, SettingsManager* settings, CookieJar* cookies,
                               GoogleSyncClient* client, AlreadyReadService* alreadyRead,
                               LocalFavoriteService* localFavs, ReadProgressService* readProgress,
                               WatchedProgressService* watchedProgress, HistoryService* history,
                               QuickSearchService* quickSearch, BlockRuleService* blockRules,
                               QObject* parent = nullptr);

    void load();

    bool isSignedIn() const { return !m_refreshToken.isEmpty(); }
    bool isSyncing() const { return m_syncing; }
    QString accountEmail() const { return m_email; }
    QString accountName() const { return m_name; }
    QString accountPicture() const { return m_picture; }
    QString statusText() const { return m_statusText; }
    QString lastError() const { return m_lastError; }
    QString lastSyncTime() const { return m_lastSyncTime; }
    qint64 backupSizeBytes() const { return m_backupSizeBytes; }

    Q_INVOKABLE bool importCredentialsText(const QString& rawText);
    Q_INVOKABLE bool importCredentialsFile(const QString& filePath);
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void forceUpload();
    Q_INVOKABLE void forceDownload();
    Q_INVOKABLE void deleteCloudBackup();

    static QJsonObject mergePayloads(const QJsonObject& local, const QJsonObject& remote, const QVariantMap& enabledCategories);

signals:
    void stateChanged();
    void toastMessage(const QString& msg);

private:
    QString effectiveClientId() const;
    QString effectiveClientSecret() const;
    void saveAuthState();
    void ensureValidAccessToken(std::function<void(bool ok, QString token, QString err)> cb);
    QJsonObject buildLocalPayload() const;
    void applyMergedPayload(const QJsonObject& payload);
    void performSync(const QString& mode); // "merge", "upload", "download"
    void updatePeriodicTimer();

    DatabaseManager* m_db = nullptr;
    SettingsManager* m_settings = nullptr;
    CookieJar* m_cookies = nullptr;
    GoogleSyncClient* m_client = nullptr;
    AlreadyReadService* m_alreadyRead = nullptr;
    LocalFavoriteService* m_localFavs = nullptr;
    ReadProgressService* m_readProgress = nullptr;
    WatchedProgressService* m_watchedProgress = nullptr;
    HistoryService* m_history = nullptr;
    QuickSearchService* m_quickSearch = nullptr;
    BlockRuleService* m_blockRules = nullptr;

    QString m_deviceId;
    QString m_accessToken;
    QString m_refreshToken;
    qint64 m_expiresAtMs = 0;
    QString m_email;
    QString m_name;
    QString m_picture;
    QString m_remoteFileId;
    QString m_statusText = QStringLiteral("Desconectado");
    QString m_lastError;
    QString m_lastSyncTime;
    qint64 m_backupSizeBytes = 0;
    bool m_syncing = false;
    bool m_applyingRemote = false;
    quint64 m_syncEpoch = 0;

    QTimer m_debounceTimer;
    QTimer m_periodicTimer;
};

} // namespace acervo
