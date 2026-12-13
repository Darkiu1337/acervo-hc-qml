#include "GoogleSyncService.h"
#include "../core/DatabaseManager.h"
#include "../core/SettingsManager.h"
#include "../network/CookieJar.h"
#include "../network/GoogleSyncClient.h"
#include "AlreadyReadService.h"
#include "BlockRuleService.h"
#include "HistoryService.h"
#include "LocalFavoriteService.h"
#include "QuickSearchService.h"
#include "ReadProgressService.h"
#include "WatchedProgressService.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

namespace acervo {

namespace {
const QString kSyncFileName = QStringLiteral("acervo_hc_sync_v1.json.gz");

QJsonArray mergeGalleryArray(const QJsonArray& localArr, const QJsonArray& remoteArr, bool preferCoverHash) {
    QHash<qint64, QJsonObject> byGid;
    QList<qint64> order;

    auto ingest = [&](const QJsonArray& arr) {
        for (const auto& v : arr) {
            if (!v.isObject()) continue;
            QJsonObject o = v.toObject();
            const qint64 gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
            if (gid <= 0) continue;
            if (!byGid.contains(gid)) {
                byGid.insert(gid, o);
                order.append(gid);
            } else if (preferCoverHash) {
                QJsonObject cur = byGid.value(gid);
                if (cur.value(QStringLiteral("coverHash")).toString().isEmpty() &&
                    !o.value(QStringLiteral("coverHash")).toString().isEmpty()) {
                    cur[QStringLiteral("coverHash")] = o.value(QStringLiteral("coverHash"));
                    byGid.insert(gid, cur);
                }
            }
        }
    };
    ingest(localArr);
    ingest(remoteArr);

    QJsonArray out;
    for (qint64 gid : order) out.append(byGid.value(gid));
    return out;
}

} // namespace

GoogleSyncService::GoogleSyncService(DatabaseManager* db, SettingsManager* settings, CookieJar* cookies,
                                     GoogleSyncClient* client, AlreadyReadService* alreadyRead,
                                     LocalFavoriteService* localFavs, ReadProgressService* readProgress,
                                     WatchedProgressService* watchedProgress, HistoryService* history,
                                     QuickSearchService* quickSearch, BlockRuleService* blockRules,
                                     QObject* parent)
    : QObject(parent), m_db(db), m_settings(settings), m_cookies(cookies), m_client(client),
      m_alreadyRead(alreadyRead), m_localFavs(localFavs), m_readProgress(readProgress),
      m_watchedProgress(watchedProgress), m_history(history), m_quickSearch(quickSearch),
      m_blockRules(blockRules) {
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(15000);
    connect(&m_debounceTimer, &QTimer::timeout, this, [this]() {
        if (isSignedIn() && m_settings && m_settings->syncEnabled() && !m_syncing) {
            syncNow();
        }
    });

    connect(&m_periodicTimer, &QTimer::timeout, this, [this]() {
        if (isSignedIn() && m_settings && m_settings->syncEnabled() && !m_syncing) {
            syncNow();
        }
    });

    if (m_db) {
        connect(m_db, &DatabaseManager::configMutated, this, [this](const QString& key, const QString&) {
            if (m_applyingRemote || key == QLatin1String("googleSyncAuth") || key == QLatin1String("googleSyncSetting")) return;
            if (isSignedIn() && m_settings && m_settings->syncEnabled()) m_debounceTimer.start();
        });
    }
    if (m_settings) {
        connect(m_settings, &SettingsManager::syncSettingsChanged, this, &GoogleSyncService::updatePeriodicTimer);
    }
}

void GoogleSyncService::load() {
    if (m_db) {
        if (const auto raw = m_db->getConfig(QStringLiteral("googleSyncAuth")); raw.has_value()) {
            const auto o = QJsonDocument::fromJson(raw->toUtf8()).object();
            m_deviceId = o.value(QStringLiteral("deviceId")).toString();
            m_accessToken = o.value(QStringLiteral("accessToken")).toString();
            m_refreshToken = o.value(QStringLiteral("refreshToken")).toString();
            m_expiresAtMs = o.value(QStringLiteral("expiresAtMs")).toVariant().toLongLong();
            m_email = o.value(QStringLiteral("email")).toString();
            m_name = o.value(QStringLiteral("name")).toString();
            m_picture = o.value(QStringLiteral("picture")).toString();
            m_remoteFileId = o.value(QStringLiteral("remoteFileId")).toString();
            m_lastSyncTime = o.value(QStringLiteral("lastSyncTime")).toString();
            m_backupSizeBytes = o.value(QStringLiteral("backupSizeBytes")).toVariant().toLongLong();
        }
    }
    if (m_deviceId.isEmpty()) {
        m_deviceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        saveAuthState();
    }
    m_statusText = isSignedIn() ? QStringLiteral("Conectado") : QStringLiteral("Desconectado");
    updatePeriodicTimer();
    emit stateChanged();

    if (isSignedIn() && m_settings && m_settings->syncEnabled() && m_settings->syncOnStartup()) {
        QTimer::singleShot(3000, this, &GoogleSyncService::syncNow);
    }
}

void GoogleSyncService::updatePeriodicTimer() {
    if (!m_settings || !m_settings->syncEnabled() || !isSignedIn()) {
        m_periodicTimer.stop();
        return;
    }
    const int mins = qBound(5, m_settings->syncIntervalMinutes(), 1440);
    m_periodicTimer.start(mins * 60 * 1000);
}

QString GoogleSyncService::effectiveClientId() const {
    if (m_settings && !m_settings->syncCustomClientId().trimmed().isEmpty()) {
        return m_settings->syncCustomClientId().trimmed();
    }
    return QStringLiteral(ACERVO_OAUTH_CLIENT_ID);
}

QString GoogleSyncService::effectiveClientSecret() const {
    if (m_settings && !m_settings->syncCustomClientId().trimmed().isEmpty()) {
        return m_settings->syncCustomClientSecret().trimmed();
    }
    return QStringLiteral(ACERVO_OAUTH_CLIENT_SECRET);
}

void GoogleSyncService::saveAuthState() {
    if (!m_db) return;
    QJsonObject o{
        {QStringLiteral("deviceId"), m_deviceId},
        {QStringLiteral("accessToken"), m_accessToken},
        {QStringLiteral("refreshToken"), m_refreshToken},
        {QStringLiteral("expiresAtMs"), m_expiresAtMs},
        {QStringLiteral("email"), m_email},
        {QStringLiteral("name"), m_name},
        {QStringLiteral("picture"), m_picture},
        {QStringLiteral("remoteFileId"), m_remoteFileId},
        {QStringLiteral("lastSyncTime"), m_lastSyncTime},
        {QStringLiteral("backupSizeBytes"), m_backupSizeBytes},
    };
    m_db->setConfig(QStringLiteral("googleSyncAuth"),
                    QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)), QString(), false);
}

bool GoogleSyncService::importCredentialsText(const QString& rawText) {
    const auto pair = GoogleSyncClient::parseCredentialsText(rawText);
    if (pair.first.isEmpty() || pair.second.isEmpty() || !m_settings) {
        emit toastMessage(QStringLiteral("Credenciais OAuth inválidas (necessário client_id e client_secret)"));
        return false;
    }
    m_settings->setSyncCustomClientId(pair.first);
    m_settings->setSyncCustomClientSecret(pair.second);
    emit toastMessage(QStringLiteral("Credenciais OAuth configuradas com sucesso"));
    return true;
}

bool GoogleSyncService::importCredentialsFile(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    return importCredentialsText(QString::fromUtf8(f.readAll()));
}

void GoogleSyncService::signIn() {
    if (!m_client) return;
    m_lastError.clear();
    m_statusText = QStringLiteral("Aguardando login no navegador...");
    emit stateChanged();

    m_client->startOAuthFlow(effectiveClientId(), effectiveClientSecret(),
                             [this](bool ok, GoogleTokenBundle b, QString err) {
                                 if (!ok) {
                                     m_lastError = err;
                                     m_statusText = QStringLiteral("Falha na autenticação");
                                     emit stateChanged();
                                     emit toastMessage(err);
                                     return;
                                 }
                                 m_accessToken = b.accessToken;
                                 if (!b.refreshToken.isEmpty()) m_refreshToken = b.refreshToken;
                                 m_expiresAtMs = b.expiresAtMs;
                                 m_email = b.email;
                                 m_name = b.name;
                                 m_picture = b.picture;
                                 m_statusText = QStringLiteral("Conectado");
                                 saveAuthState();
                                 if (m_settings) m_settings->setSyncEnabled(true);
                                 updatePeriodicTimer();
                                 emit stateChanged();
                                 emit toastMessage(QStringLiteral("Google Drive conectado (%1)").arg(m_email));
                                 syncNow();
                             });
}

void GoogleSyncService::signOut() {
    if (m_client && !m_refreshToken.isEmpty()) m_client->revokeToken(m_refreshToken, [](bool) {});
    m_accessToken.clear();
    m_refreshToken.clear();
    m_expiresAtMs = 0;
    m_email.clear();
    m_name.clear();
    m_picture.clear();
    m_remoteFileId.clear();
    m_lastError.clear();
    m_statusText = QStringLiteral("Desconectado");
    saveAuthState();
    updatePeriodicTimer();
    emit stateChanged();
}

void GoogleSyncService::ensureValidAccessToken(std::function<void(bool, QString, QString)> cb) {
    if (!isSignedIn()) {
        cb(false, {}, QStringLiteral("Conta Google não conectada"));
        return;
    }
    if (!m_accessToken.isEmpty() && QDateTime::currentMSecsSinceEpoch() + 120000 < m_expiresAtMs) {
        cb(true, m_accessToken, {});
        return;
    }
    m_client->refreshToken(effectiveClientId(), effectiveClientSecret(), m_refreshToken,
                           [this, cb = std::move(cb)](bool ok, QString tok, qint64 exp, QString err) {
                               if (!ok) {
                                   cb(false, {}, err);
                                   return;
                               }
                               m_accessToken = tok;
                               m_expiresAtMs = exp;
                               saveAuthState();
                               cb(true, tok, {});
                           });
}

QJsonObject GoogleSyncService::buildLocalPayload() const {
    QJsonObject p;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    p[QStringLiteral("schemaVersion")] = 1;
    p[QStringLiteral("updatedAtMs")] = now;
    p[QStringLiteral("sourceDeviceId")] = m_deviceId;

    if (m_alreadyRead) {
        p[QStringLiteral("alreadyRead")] = QJsonObject{{QStringLiteral("items"), m_alreadyRead->exportJson()}, {QStringLiteral("updatedAtMs"), now}};
    }
    if (m_localFavs) {
        p[QStringLiteral("localFavorites")] = QJsonObject{{QStringLiteral("items"), m_localFavs->exportJson()}, {QStringLiteral("updatedAtMs"), now}};
    }
    if (m_readProgress) {
        QJsonObject rp;
        const auto all = m_readProgress->allProgress();
        for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
            rp.insert(QString::number(it.key()), QJsonObject{{QStringLiteral("value"), it.value()}, {QStringLiteral("updatedAtMs"), now}});
        }
        p[QStringLiteral("readProgress")] = rp;
    }
    if (m_watchedProgress) {
        p[QStringLiteral("watchedProgress")] = m_watchedProgress->exportJson();
    }
    if (m_history) {
        QJsonArray hArr;
        for (const auto& g : m_history->getPage(0, 5000)) hArr.append(g.toJson());
        p[QStringLiteral("history")] = QJsonObject{{QStringLiteral("items"), hArr}, {QStringLiteral("updatedAtMs"), now}};
    }
    if (m_quickSearch) {
        p[QStringLiteral("quickSearch")] = m_quickSearch->exportQuickSearchJson();
        QJsonArray sh;
        for (const QString& s : m_quickSearch->searchHistory()) sh.append(s);
        p[QStringLiteral("searchHistory")] = sh;
    }
    if (m_cookies) {
        p[QStringLiteral("ehAccount")] = QJsonObject{
            {QStringLiteral("cookies"), m_cookies->exportEhCookieString()},
            {QStringLiteral("updatedAtMs"), m_cookies->isEhLoggedIn() ? now : 0},
        };
        p[QStringLiteral("xlecxAccount")] = QJsonObject{
            {QStringLiteral("cookies"), m_cookies->xlecxCookieHeader()},
            {QStringLiteral("username"), m_cookies->xlecxUserName()},
            {QStringLiteral("updatedAtMs"), m_cookies->isXlecxLoggedIn() ? now : 0},
        };
    }
    return p;
}

QJsonObject GoogleSyncService::mergePayloads(const QJsonObject& local, const QJsonObject& remote,
                                             const QVariantMap& enabledCategories) {
    QJsonObject merged = remote;
    merged[QStringLiteral("schemaVersion")] = 1;
    merged[QStringLiteral("updatedAtMs")] = QDateTime::currentMSecsSinceEpoch();
    merged[QStringLiteral("sourceDeviceId")] = local.value(QStringLiteral("sourceDeviceId"));

    auto catOn = [&](const QString& k) { return enabledCategories.value(k, true).toBool(); };

    if (catOn(QStringLiteral("alreadyRead"))) {
        const auto lArr = local.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("items")).toArray();
        const auto rArr = remote.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("items")).toArray();
        merged[QStringLiteral("alreadyRead")] = QJsonObject{
            {QStringLiteral("items"), mergeGalleryArray(lArr, rArr, true)},
            {QStringLiteral("updatedAtMs"), QDateTime::currentMSecsSinceEpoch()},
        };
    }

    if (catOn(QStringLiteral("favorites"))) {
        const auto lArr = local.value(QStringLiteral("localFavorites")).toObject().value(QStringLiteral("items")).toArray();
        const auto rArr = remote.value(QStringLiteral("localFavorites")).toObject().value(QStringLiteral("items")).toArray();
        merged[QStringLiteral("localFavorites")] = QJsonObject{
            {QStringLiteral("items"), mergeGalleryArray(lArr, rArr, false)},
            {QStringLiteral("updatedAtMs"), QDateTime::currentMSecsSinceEpoch()},
        };
    }

    if (catOn(QStringLiteral("readProgress"))) {
        QJsonObject rp = remote.value(QStringLiteral("readProgress")).toObject();
        const QJsonObject lrp = local.value(QStringLiteral("readProgress")).toObject();
        for (auto it = lrp.begin(); it != lrp.end(); ++it) {
            const auto lo = it.value().toObject();
            const auto ro = rp.value(it.key()).toObject();
            const qint64 lt = lo.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
            const qint64 rt = ro.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
            const int lv = lo.value(QStringLiteral("value")).toInt();
            const int rv = ro.value(QStringLiteral("value")).toInt();
            if (!rp.contains(it.key()) || lt > rt || (lt == rt && lv >= rv)) {
                rp.insert(it.key(), lo);
            }
        }
        merged[QStringLiteral("readProgress")] = rp;
    }

    if (catOn(QStringLiteral("history"))) {
        const auto lArr = local.value(QStringLiteral("history")).toObject().value(QStringLiteral("items")).toArray();
        const auto rArr = remote.value(QStringLiteral("history")).toObject().value(QStringLiteral("items")).toArray();
        merged[QStringLiteral("history")] = QJsonObject{
            {QStringLiteral("items"), mergeGalleryArray(lArr, rArr, false)},
            {QStringLiteral("updatedAtMs"), QDateTime::currentMSecsSinceEpoch()},
        };
    }

    if (catOn(QStringLiteral("watchedProgress"))) {
        const auto lw = local.value(QStringLiteral("watchedProgress")).toObject();
        const auto rw = remote.value(QStringLiteral("watchedProgress")).toObject();
        QSet<qint64> seen;
        QJsonArray seenArr;
        for (const auto& arr : {rw.value(QStringLiteral("seenGids")).toArray(), lw.value(QStringLiteral("seenGids")).toArray()}) {
            for (const auto& v : arr) {
                const qint64 id = v.toVariant().toLongLong();
                if (id > 0 && !seen.contains(id)) { seen.insert(id); seenArr.append(id); }
            }
        }
        while (seenArr.size() > 2000) seenArr.removeFirst();
        QJsonObject mw = lw;
        mw[QStringLiteral("seenGids")] = seenArr;
        merged[QStringLiteral("watchedProgress")] = mw;
    }

    if (catOn(QStringLiteral("accountsAndCookies"))) {
        const auto lea = local.value(QStringLiteral("ehAccount")).toObject();
        const auto rea = remote.value(QStringLiteral("ehAccount")).toObject();
        if (lea.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong() >= rea.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong()) {
            merged[QStringLiteral("ehAccount")] = lea;
        }
        const auto lxa = local.value(QStringLiteral("xlecxAccount")).toObject();
        const auto rxa = remote.value(QStringLiteral("xlecxAccount")).toObject();
        if (lxa.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong() >= rxa.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong()) {
            merged[QStringLiteral("xlecxAccount")] = lxa;
        }
    }

    if (catOn(QStringLiteral("searchAndBlockRules"))) {
        QJsonObject qs = remote.value(QStringLiteral("quickSearch")).toObject();
        const auto lqs = local.value(QStringLiteral("quickSearch")).toObject();
        for (auto it = lqs.begin(); it != lqs.end(); ++it) qs.insert(it.key(), it.value());
        merged[QStringLiteral("quickSearch")] = qs;
        merged[QStringLiteral("searchHistory")] = local.value(QStringLiteral("searchHistory"));
    }

    return merged;
}

void GoogleSyncService::applyMergedPayload(const QJsonObject& payload) {
    m_applyingRemote = true;
    const QVariantMap cats = m_settings ? m_settings->syncCategories() : QVariantMap{};
    auto catOn = [&](const QString& k) { return cats.value(k, true).toBool(); };

    if (catOn(QStringLiteral("alreadyRead")) && m_alreadyRead && payload.contains(QStringLiteral("alreadyRead"))) {
        QList<Gallery> list;
        for (const auto& v : payload.value(QStringLiteral("alreadyRead")).toObject().value(QStringLiteral("items")).toArray()) {
            if (v.isObject()) list.append(Gallery::fromJson(v.toObject()));
        }
        m_alreadyRead->replaceFromSync(list);
    }

    if (catOn(QStringLiteral("favorites")) && m_localFavs && payload.contains(QStringLiteral("localFavorites"))) {
        QList<Gallery> list;
        for (const auto& v : payload.value(QStringLiteral("localFavorites")).toObject().value(QStringLiteral("items")).toArray()) {
            if (v.isObject()) list.append(Gallery::fromJson(v.toObject()));
        }
        m_localFavs->replaceFromSync(list);
    }

    if (catOn(QStringLiteral("readProgress")) && m_readProgress && payload.contains(QStringLiteral("readProgress"))) {
        const auto rp = payload.value(QStringLiteral("readProgress")).toObject();
        for (auto it = rp.begin(); it != rp.end(); ++it) {
            m_readProgress->setProgress(it.key().toLongLong(), it.value().toObject().value(QStringLiteral("value")).toInt());
        }
    }

    if (catOn(QStringLiteral("watchedProgress")) && m_watchedProgress && payload.contains(QStringLiteral("watchedProgress"))) {
        m_watchedProgress->importJson(payload.value(QStringLiteral("watchedProgress")).toObject());
    }

    if (catOn(QStringLiteral("accountsAndCookies")) && m_cookies) {
        const QString ehC = payload.value(QStringLiteral("ehAccount")).toObject().value(QStringLiteral("cookies")).toString();
        if (!ehC.isEmpty() && !m_cookies->isEhLoggedIn()) m_cookies->importEhCookieString(ehC);
        const QString xlC = payload.value(QStringLiteral("xlecxAccount")).toObject().value(QStringLiteral("cookies")).toString();
        if (!xlC.isEmpty() && !m_cookies->isXlecxLoggedIn()) m_cookies->importXlecxCookieString(xlC);
    }

    if (catOn(QStringLiteral("searchAndBlockRules")) && m_quickSearch && payload.contains(QStringLiteral("quickSearch"))) {
        m_quickSearch->importQuickSearchJson(payload.value(QStringLiteral("quickSearch")).toObject());
    }

    m_applyingRemote = false;
}

void GoogleSyncService::syncNow() { performSync(QStringLiteral("merge")); }
void GoogleSyncService::forceUpload() { performSync(QStringLiteral("upload")); }
void GoogleSyncService::forceDownload() { performSync(QStringLiteral("download")); }

void GoogleSyncService::performSync(const QString& mode) {
    if (m_syncing || !m_client) return;
    m_syncing = true;
    m_lastError.clear();
    m_statusText = QStringLiteral("Sincronizando...");
    emit stateChanged();

    auto fail = [this](const QString& err) {
        m_syncing = false;
        m_lastError = err;
        m_statusText = QStringLiteral("Erro na sincronização");
        emit stateChanged();
        emit toastMessage(QStringLiteral("Google Sync: %1").arg(err));
    };

    ensureValidAccessToken([this, mode, fail](bool ok, QString token, QString err) {
        if (!ok) { fail(err); return; }

        m_client->listSyncFiles(token, kSyncFileName, [this, mode, token, fail](bool okList, QList<GoogleDriveFileMeta> files, QString errList) {
            if (!okList) { fail(errList); return; }

            const QString fileId = files.isEmpty() ? QString() : files.first().id;
            m_remoteFileId = fileId;

            auto uploadObj = [this, token, fileId, fail](const QJsonObject& obj) {
                const QByteArray raw = QJsonDocument(obj).toJson(QJsonDocument::Compact);
                const QByteArray gz = GoogleSyncClient::gzipCompress(raw);
                m_client->uploadSyncFile(token, fileId, kSyncFileName, gz,
                                         [this, fail](bool okUp, GoogleDriveFileMeta meta, QString errUp) {
                                             if (!okUp) { fail(errUp); return; }
                                             m_remoteFileId = meta.id;
                                             m_backupSizeBytes = meta.size;
                                             m_lastSyncTime = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
                                             m_statusText = QStringLiteral("Sincronizado");
                                             m_syncing = false;
                                             saveAuthState();
                                             emit stateChanged();
                                             emit toastMessage(QStringLiteral("Google Drive sincronizado"));
                                         });
            };

            if (mode == QLatin1String("upload") || fileId.isEmpty()) {
                uploadObj(buildLocalPayload());
                return;
            }

            m_client->downloadFile(token, fileId, [this, mode, uploadObj, fail](bool okDl, QByteArray data, QString errDl) {
                if (!okDl) { fail(errDl); return; }
                const QByteArray plain = GoogleSyncClient::gzipDecompress(data);
                const QJsonObject remoteObj = QJsonDocument::fromJson(plain).object();
                if (mode == QLatin1String("download")) {
                    applyMergedPayload(remoteObj);
                    m_lastSyncTime = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
                    m_statusText = QStringLiteral("Baixado da nuvem");
                    m_syncing = false;
                    saveAuthState();
                    emit stateChanged();
                    emit toastMessage(QStringLiteral("Backup da nuvem restaurado"));
                    return;
                }

                const QJsonObject merged = mergePayloads(buildLocalPayload(), remoteObj,
                                                         m_settings ? m_settings->syncCategories() : QVariantMap{});
                applyMergedPayload(merged);
                uploadObj(merged);
            });
        });
    });
}

void GoogleSyncService::deleteCloudBackup() {
    if (!isSignedIn() || m_remoteFileId.isEmpty() || !m_client) return;
    ensureValidAccessToken([this](bool ok, QString token, QString) {
        if (!ok) return;
        m_client->deleteFile(token, m_remoteFileId, [this](bool delOk, QString err) {
            if (delOk) {
                m_remoteFileId.clear();
                m_backupSizeBytes = 0;
                saveAuthState();
                emit stateChanged();
                emit toastMessage(QStringLiteral("Backup na nuvem removido"));
            } else {
                emit toastMessage(QStringLiteral("Falha ao remover backup: %1").arg(err));
            }
        });
    });
}

} // namespace acervo
