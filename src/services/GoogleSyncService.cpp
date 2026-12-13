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
#include <QJsonParseError>
#include <QPointer>
#include <QSet>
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
    const quint64 epoch = ++m_syncEpoch;
    m_lastError.clear();
    m_statusText = QStringLiteral("Aguardando login no navegador...");
    emit stateChanged();

    QPointer<GoogleSyncService> self(this);
    m_client->startOAuthFlow(effectiveClientId(), effectiveClientSecret(),
                             [self, epoch](bool ok, GoogleTokenBundle b, QString err) {
                                 if (!self || self->m_syncEpoch != epoch) return;
                                 if (!ok) {
                                     self->m_lastError = err;
                                     self->m_statusText = QStringLiteral("Falha na autenticação");
                                     emit self->stateChanged();
                                     emit self->toastMessage(err);
                                     return;
                                 }
                                 self->m_accessToken = b.accessToken;
                                 if (!b.refreshToken.isEmpty()) self->m_refreshToken = b.refreshToken;
                                 self->m_expiresAtMs = b.expiresAtMs;
                                 self->m_email = b.email;
                                 self->m_name = b.name;
                                 self->m_picture = b.picture;
                                 self->m_statusText = QStringLiteral("Conectado");
                                 self->saveAuthState();
                                 if (self->m_settings) self->m_settings->setSyncEnabled(true);
                                 self->updatePeriodicTimer();
                                 emit self->stateChanged();
                                 emit self->toastMessage(QStringLiteral("Google Drive conectado (%1)").arg(self->m_email));
                                 self->syncNow();
                             });
}

void GoogleSyncService::signOut() {
    ++m_syncEpoch;
    m_syncing = false;
    if (m_client) {
        m_client->cancelOAuthFlow();
        if (!m_refreshToken.isEmpty()) m_client->revokeToken(m_refreshToken, [](bool) {});
    }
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
        // Use actual stored SQLite utime (if available) instead of fabricating "now"
        QHash<qint64, qint64> utimeMap;
        if (m_db) {
            for (const auto& r : m_db->getConfigsByKey(QStringLiteral("readIndexRecord"))) {
                const qint64 gid = r.subConfigKey.toLongLong();
                const QDateTime dt = QDateTime::fromString(r.utime, Qt::ISODate);
                if (gid > 0 && dt.isValid()) utimeMap.insert(gid, dt.toMSecsSinceEpoch());
            }
        }
        for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
            rp.insert(QString::number(it.key()), QJsonObject{
                {QStringLiteral("value"), it.value()},
                {QStringLiteral("updatedAtMs"), utimeMap.value(it.key(), 0)},
            });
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

        // Merge bookmarks by gid, keeping newer createdAtMs
        QHash<qint64, QJsonObject> bmMap;
        QList<qint64> bmOrder;
        for (const auto& arr : {rw.value(QStringLiteral("bookmarks")).toArray(), lw.value(QStringLiteral("bookmarks")).toArray()}) {
            for (const auto& v : arr) {
                if (!v.isObject()) continue;
                const auto o = v.toObject();
                const qint64 gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
                if (gid <= 0) continue;
                if (!bmMap.contains(gid)) {
                    bmOrder.append(gid);
                    bmMap.insert(gid, o);
                } else if (o.value(QStringLiteral("createdAtMs")).toVariant().toLongLong() >=
                           bmMap.value(gid).value(QStringLiteral("createdAtMs")).toVariant().toLongLong()) {
                    bmMap.insert(gid, o);
                }
            }
        }
        QJsonArray mergedBms;
        for (qint64 gid : bmOrder) mergedBms.append(bmMap.value(gid));

        // Pick newer lastAnchor
        const auto la = lw.value(QStringLiteral("lastAnchor")).toObject();
        const auto ra = rw.value(QStringLiteral("lastAnchor")).toObject();
        QJsonObject bestAnchor;
        const qint64 laTs = la.value(QStringLiteral("createdAtMs")).toVariant().toLongLong();
        const qint64 raTs = ra.value(QStringLiteral("createdAtMs")).toVariant().toLongLong();
        if (!la.isEmpty() && laTs >= raTs) bestAnchor = la;
        else if (!ra.isEmpty()) bestAnchor = ra;

        QJsonObject mw;
        mw[QStringLiteral("seenGids")] = seenArr;
        mw[QStringLiteral("bookmarks")] = mergedBms;
        if (!bestAnchor.isEmpty()) mw[QStringLiteral("lastAnchor")] = bestAnchor;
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

        QJsonArray mergedHist;
        QSet<QString> seenHist;
        for (const auto& arr : {local.value(QStringLiteral("searchHistory")).toArray(), remote.value(QStringLiteral("searchHistory")).toArray()}) {
            for (const auto& v : arr) {
                const QString s = v.toString().trimmed();
                if (!s.isEmpty() && !seenHist.contains(s)) {
                    seenHist.insert(s);
                    mergedHist.append(s);
                    if (mergedHist.size() >= 60) break;
                }
            }
            if (mergedHist.size() >= 60) break;
        }
        merged[QStringLiteral("searchHistory")] = mergedHist;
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
        m_watchedProgress->importJson(payload.value(QStringLiteral("watchedProgress")).toObject(), true);
    }

    if (catOn(QStringLiteral("history")) && m_history && payload.contains(QStringLiteral("history"))) {
        for (const auto& v : payload.value(QStringLiteral("history")).toObject().value(QStringLiteral("items")).toArray()) {
            if (v.isObject()) {
                const Gallery g = Gallery::fromJson(v.toObject());
                if (g.gid > 0) m_history->record(g);
            }
        }
    }

    if (catOn(QStringLiteral("accountsAndCookies")) && m_cookies) {
        const QString ehC = payload.value(QStringLiteral("ehAccount")).toObject().value(QStringLiteral("cookies")).toString();
        if (!ehC.isEmpty() && !m_cookies->isEhLoggedIn()) m_cookies->importEhCookieString(ehC);
        const QString xlC = payload.value(QStringLiteral("xlecxAccount")).toObject().value(QStringLiteral("cookies")).toString();
        if (!xlC.isEmpty() && !m_cookies->isXlecxLoggedIn()) m_cookies->importXlecxCookieString(xlC);
    }

    if (catOn(QStringLiteral("searchAndBlockRules")) && m_quickSearch) {
        if (payload.contains(QStringLiteral("quickSearch"))) {
            m_quickSearch->importQuickSearchJson(payload.value(QStringLiteral("quickSearch")).toObject(), true);
        }
        if (payload.contains(QStringLiteral("searchHistory"))) {
            QStringList sh;
            for (const auto& v : payload.value(QStringLiteral("searchHistory")).toArray()) sh.append(v.toString());
            m_quickSearch->importSearchHistory(sh, true);
        }
    }

    m_applyingRemote = false;
}

void GoogleSyncService::syncNow() { performSync(QStringLiteral("merge")); }
void GoogleSyncService::forceUpload() { performSync(QStringLiteral("upload")); }
void GoogleSyncService::forceDownload() { performSync(QStringLiteral("download")); }

void GoogleSyncService::performSync(const QString& mode) {
    if (m_syncing || !m_client) return;
    const quint64 epoch = m_syncEpoch;
    m_syncing = true;
    m_lastError.clear();
    m_statusText = QStringLiteral("Sincronizando...");
    emit stateChanged();

    QPointer<GoogleSyncService> self(this);
    auto fail = [self, epoch](const QString& err) {
        if (!self || self->m_syncEpoch != epoch) return;
        self->m_syncing = false;
        self->m_lastError = err;
        self->m_statusText = QStringLiteral("Erro na sincronização");
        emit self->stateChanged();
        emit self->toastMessage(QStringLiteral("Google Sync: %1").arg(err));
    };

    ensureValidAccessToken([self, epoch, mode, fail](bool ok, QString token, QString err) {
        if (!self || self->m_syncEpoch != epoch) return;
        if (!ok) { fail(err); return; }

        self->m_client->listSyncFiles(token, kSyncFileName, [self, epoch, mode, token, fail](bool okList, QList<GoogleDriveFileMeta> files, QString errList) {
            if (!self || self->m_syncEpoch != epoch) return;
            if (!okList) { fail(errList); return; }

            const QString fileId = files.isEmpty() ? QString() : files.first().id;
            self->m_remoteFileId = fileId;

            auto uploadObj = [self, epoch, token, fileId, fail](const QJsonObject& obj) {
                const QByteArray raw = QJsonDocument(obj).toJson(QJsonDocument::Compact);
                const QByteArray gz = GoogleSyncClient::gzipCompress(raw);
                self->m_client->uploadSyncFile(token, fileId, kSyncFileName, gz,
                                               [self, epoch, fail](bool okUp, GoogleDriveFileMeta meta, QString errUp) {
                                                   if (!self || self->m_syncEpoch != epoch) return;
                                                   if (!okUp) { fail(errUp); return; }
                                                   self->m_remoteFileId = meta.id;
                                                   self->m_backupSizeBytes = meta.size;
                                                   self->m_lastSyncTime = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
                                                   self->m_statusText = QStringLiteral("Sincronizado");
                                                   self->m_syncing = false;
                                                   self->saveAuthState();
                                                   emit self->stateChanged();
                                                   emit self->toastMessage(QStringLiteral("Google Drive sincronizado"));
                                               });
            };

            if (mode == QLatin1String("upload") || fileId.isEmpty()) {
                uploadObj(self->buildLocalPayload());
                return;
            }

            self->m_client->downloadFile(token, fileId, [self, epoch, mode, uploadObj, fail](bool okDl, QByteArray data, QString errDl) {
                if (!self || self->m_syncEpoch != epoch) return;
                if (!okDl) { fail(errDl); return; }
                const QByteArray plain = GoogleSyncClient::gzipDecompress(data);
                if (plain.isEmpty()) {
                    fail(QStringLiteral("Falha ao descomprimir backup da nuvem (arquivo corrompido ou grande demais)"));
                    return;
                }
                QJsonParseError pe;
                const QJsonDocument doc = QJsonDocument::fromJson(plain, &pe);
                if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
                    fail(QStringLiteral("Backup da nuvem com JSON inválido: %1").arg(pe.errorString()));
                    return;
                }
                const QJsonObject remoteObj = doc.object();
                const int schemaVer = remoteObj.value(QStringLiteral("schemaVersion")).toInt(0);
                if (schemaVer <= 0 || schemaVer > 1) {
                    fail(QStringLiteral("Versão de schema do backup incompatível (%1)").arg(schemaVer));
                    return;
                }

                if (mode == QLatin1String("download")) {
                    self->applyMergedPayload(remoteObj);
                    self->m_lastSyncTime = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
                    self->m_statusText = QStringLiteral("Baixado da nuvem");
                    self->m_syncing = false;
                    self->saveAuthState();
                    emit self->stateChanged();
                    emit self->toastMessage(QStringLiteral("Backup da nuvem restaurado"));
                    return;
                }

                const QJsonObject merged = mergePayloads(self->buildLocalPayload(), remoteObj,
                                                         self->m_settings ? self->m_settings->syncCategories() : QVariantMap{});
                self->applyMergedPayload(merged);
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
