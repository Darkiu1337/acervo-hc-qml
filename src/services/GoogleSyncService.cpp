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
#include <algorithm>

namespace acervo {

namespace {
const QString kSyncFileName = QStringLiteral("acervo_hc_sync_v1.json.gz");

qint64 parseTimestampMs(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty()) return 0;
    QDateTime dt = QDateTime::fromString(s, Qt::ISODateWithMs);
    if (!dt.isValid()) dt = QDateTime::fromString(s, Qt::ISODate);
    return dt.isValid() ? dt.toMSecsSinceEpoch() : 0;
}

qint64 configUtimeMs(DatabaseManager* db, const QString& key, const QString& subKey = QString()) {
    if (!db) return 0;
    const auto row = db->getConfigRow(key, subKey);
    return row.has_value() ? parseTimestampMs(row->utime) : 0;
}

qint64 extractGidFromGalleryObject(const QJsonObject& o) {
    const qint64 gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
    if (gid > 0) return gid;
    const QString url = o.value(QStringLiteral("galleryUrl")).toString();
    if (!url.isEmpty()) {
        if (const auto parsed = ParsedGalleryUrl::tryParse(url); parsed.has_value()) {
            return parsed->gid;
        }
    }
    return 0;
}

QJsonObject mergeDeletedIds(const QJsonObject& a, const QJsonObject& b) {
    QJsonObject out = a;
    for (auto it = b.begin(); it != b.end(); ++it) {
        const qint64 tsB = it.value().toVariant().toLongLong();
        const qint64 tsA = out.value(it.key()).toVariant().toLongLong();
        if (!out.contains(it.key()) || tsB > tsA) {
            out.insert(it.key(), tsB);
        }
    }
    return out;
}

QJsonArray mergeGalleryArray(const QJsonArray& localArr, const QJsonArray& remoteArr,
                             bool preferCoverHash, bool flutterHistoryFormat, bool flutterGalleryFormat) {
    QHash<qint64, QJsonObject> byGid;
    QList<qint64> order;

    auto normalizeObj = [&](const QJsonObject& raw) -> QJsonObject {
        if (flutterHistoryFormat) return Gallery::fromJson(raw).toFlutterHistoryJson();
        if (flutterGalleryFormat) return Gallery::fromJson(raw).toFlutterGalleryJson();
        return raw;
    };

    auto ingest = [&](const QJsonArray& arr) {
        for (const auto& v : arr) {
            if (!v.isObject()) continue;
            const QJsonObject raw = v.toObject();
            const qint64 gid = extractGidFromGalleryObject(raw);
            if (gid <= 0) continue;
            if (!byGid.contains(gid)) {
                byGid.insert(gid, normalizeObj(raw));
                order.append(gid);
            } else if (preferCoverHash) {
                QJsonObject cur = byGid.value(gid);
                if (cur.value(QStringLiteral("coverHash")).toString().isEmpty() &&
                    !raw.value(QStringLiteral("coverHash")).toString().isEmpty()) {
                    cur[QStringLiteral("coverHash")] = raw.value(QStringLiteral("coverHash"));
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

QJsonArray mergeHistoryArray(const QJsonArray& localArr, const QJsonArray& remoteArr) {
    struct Entry {
        qint64 gid = 0;
        QString jsonBody;
        QString lastReadTime;
        qint64 tsMs = 0;
    };
    QHash<qint64, Entry> byGid;

    auto ingest = [&](const QJsonArray& arr) {
        for (const auto& v : arr) {
            if (!v.isObject()) continue;
            const QJsonObject o = v.toObject();
            Entry e;
            if (o.contains(QStringLiteral("jsonBody")) && o.value(QStringLiteral("jsonBody")).isString()) {
                // Flutter SyncHistoryEntry format: { gid, jsonBody, lastReadTime }
                e.gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
                e.jsonBody = o.value(QStringLiteral("jsonBody")).toString();
                e.lastReadTime = o.value(QStringLiteral("lastReadTime")).toString();
                if (e.gid <= 0 && !e.jsonBody.isEmpty()) {
                    const auto doc = QJsonDocument::fromJson(e.jsonBody.toUtf8());
                    if (doc.isObject()) e.gid = extractGidFromGalleryObject(doc.object());
                }
            } else {
                // Legacy QML flat Gallery format
                const Gallery g = Gallery::fromJson(o);
                e.gid = g.gid;
                e.jsonBody = QString::fromUtf8(QJsonDocument(g.toFlutterHistoryJson()).toJson(QJsonDocument::Compact));
                e.lastReadTime = o.value(QStringLiteral("lastReadTime")).toString();
            }
            if (e.gid <= 0 || e.jsonBody.isEmpty()) continue;
            e.tsMs = parseTimestampMs(e.lastReadTime);

            const auto existing = byGid.constFind(e.gid);
            if (existing == byGid.constEnd() || e.tsMs > existing->tsMs) {
                byGid.insert(e.gid, std::move(e));
            }
        }
    };
    ingest(remoteArr);
    ingest(localArr);

    QList<Entry> list = byGid.values();
    std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
        if (a.tsMs != b.tsMs) return a.tsMs > b.tsMs;
        return a.gid > b.gid;
    });

    QJsonArray out;
    const int limit = qMin(static_cast<int>(list.size()), 5000);
    for (int i = 0; i < limit; ++i) {
        const auto& e = list.at(i);
        out.append(QJsonObject{
            {QStringLiteral("gid"), e.gid},
            {QStringLiteral("jsonBody"), e.jsonBody},
            {QStringLiteral("lastReadTime"), e.lastReadTime},
        });
    }
    return out;
}

QJsonObject extractQuickSearchEntries(const QJsonValue& val) {
    if (!val.isObject()) return {};
    const QJsonObject obj = val.toObject();
    if (obj.value(QStringLiteral("entries")).isObject()) {
        return obj.value(QStringLiteral("entries")).toObject();
    }
    // Backward-compatible flat format from earlier QML builds
    QJsonObject flat;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.key() == QLatin1String("updatedAtMs") || it.key() == QLatin1String("deletedNames")) continue;
        if (it.value().isObject()) flat.insert(it.key(), it.value());
    }
    return flat;
}

QJsonArray extractStringListItems(const QJsonValue& val) {
    if (val.isArray()) return val.toArray();
    if (val.isObject()) {
        const QJsonValue items = val.toObject().value(QStringLiteral("items"));
        if (items.isArray()) return items.toArray();
    }
    return {};
}

bool hasEhAccountData(const QJsonObject& obj) {
    return !obj.value(QStringLiteral("cookies")).toString().trimmed().isEmpty() ||
           !obj.value(QStringLiteral("cookiesJson")).toString().trimmed().isEmpty() ||
           !obj.value(QStringLiteral("userSettingJson")).toString().trimmed().isEmpty();
}

bool hasXlecxAccountData(const QJsonObject& obj) {
    return !obj.value(QStringLiteral("phpsessid")).toString().trimmed().isEmpty() ||
           !obj.value(QStringLiteral("dleUserId")).toString().trimmed().isEmpty() ||
           !obj.value(QStringLiteral("dlePassword")).toString().trimmed().isEmpty() ||
           !obj.value(QStringLiteral("cookies")).toString().trimmed().isEmpty();
}

QString buildFlutterEhCookiesJson(const CookieJar* cookies) {
    if (!cookies || !cookies->isEhLoggedIn()) return {};
    const QString raw = cookies->exportEhCookieString();
    QJsonArray arr;
    for (const QString& part : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString kv = part.trimmed();
        if (!kv.isEmpty()) {
            arr.append(kv + QStringLiteral("; Path=/; Domain=.e-hentai.org"));
        }
    }
    return arr.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

QString extractEhCookieString(const QJsonObject& ehObj) {
    const QString direct = ehObj.value(QStringLiteral("cookies")).toString().trimmed();
    if (!direct.isEmpty()) return direct;

    const QString cookiesJson = ehObj.value(QStringLiteral("cookiesJson")).toString().trimmed();
    if (!cookiesJson.isEmpty()) {
        const auto doc = QJsonDocument::fromJson(cookiesJson.toUtf8());
        if (doc.isArray()) {
            QStringList parts;
            for (const auto& v : doc.array()) {
                if (v.isString()) parts.append(v.toString());
            }
            if (!parts.isEmpty()) return parts.join(QStringLiteral("; "));
        }
        return cookiesJson;
    }

    const QString userJson = ehObj.value(QStringLiteral("userSettingJson")).toString().trimmed();
    if (!userJson.isEmpty()) {
        const auto doc = QJsonDocument::fromJson(userJson.toUtf8());
        if (doc.isObject()) {
            const QJsonObject uo = doc.object();
            const QString mid = uo.value(QStringLiteral("ipbMemberId")).toVariant().toString();
            const QString ph = uo.value(QStringLiteral("ipbPassHash")).toString();
            if (!mid.isEmpty() && mid != QLatin1String("0") && !ph.isEmpty()) {
                return QStringLiteral("ipb_member_id=%1; ipb_pass_hash=%2").arg(mid, ph);
            }
        }
    }
    return {};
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
        QJsonArray items;
        for (const auto& g : m_alreadyRead->entries()) items.append(g.toFlutterHistoryJson());
        const qint64 ts = configUtimeMs(m_db, QStringLiteral("alreadyReadGalleries"));
        p[QStringLiteral("alreadyRead")] = QJsonObject{
            {QStringLiteral("items"), items},
            {QStringLiteral("updatedAtMs"), ts > 0 ? ts : (items.isEmpty() ? 0 : now)},
            {QStringLiteral("deletedIds"), QJsonObject{}},
        };
    }
    if (m_localFavs) {
        QJsonArray items;
        for (const auto& g : m_localFavs->items()) items.append(g.toFlutterGalleryJson());
        const qint64 ts = configUtimeMs(m_db, QStringLiteral("localFavorites"));
        p[QStringLiteral("localFavorites")] = QJsonObject{
            {QStringLiteral("items"), items},
            {QStringLiteral("updatedAtMs"), ts > 0 ? ts : (items.isEmpty() ? 0 : now)},
            {QStringLiteral("deletedIds"), QJsonObject{}},
        };
    }
    if (m_readProgress) {
        QJsonObject rp;
        const auto all = m_readProgress->allProgress();
        // Use actual stored SQLite utime (if available) instead of fabricating "now"
        QHash<qint64, qint64> utimeMap;
        if (m_db) {
            for (const auto& r : m_db->getConfigsByKey(QStringLiteral("readIndexRecord"))) {
                const qint64 gid = r.subConfigKey.toLongLong();
                const qint64 ms = parseTimestampMs(r.utime);
                if (gid > 0 && ms > 0) utimeMap.insert(gid, ms);
            }
        }
        for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
            rp.insert(QString::number(it.key()), QJsonObject{
                {QStringLiteral("value"), QString::number(it.value())},
                {QStringLiteral("updatedAtMs"), utimeMap.value(it.key(), 0)},
            });
        }
        p[QStringLiteral("readProgress")] = rp;
    }
    if (m_watchedProgress) {
        QJsonObject wp = m_watchedProgress->exportJson();
        const qint64 ts = configUtimeMs(m_db, QStringLiteral("watchedProgress"), QStringLiteral("state"));
        wp[QStringLiteral("updatedAtMs")] = ts > 0 ? ts : now;
        wp[QStringLiteral("deletedBookmarkIds")] = QJsonObject{};
        p[QStringLiteral("watchedProgress")] = wp;
    }
    if (m_history) {
        QJsonArray hArr;
        qint64 newestTs = 0;
        if (m_db) {
            for (const auto& r : m_db->getHistoryPage(0, 5000)) {
                if (r.gid <= 0 || r.jsonBody.isEmpty()) continue;
                newestTs = qMax(newestTs, parseTimestampMs(r.lastReadTime));
                hArr.append(QJsonObject{
                    {QStringLiteral("gid"), r.gid},
                    {QStringLiteral("jsonBody"), r.jsonBody},
                    {QStringLiteral("lastReadTime"), r.lastReadTime},
                });
            }
        } else {
            const QString fallbackTs = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
            for (const auto& g : m_history->getPage(0, 5000)) {
                hArr.append(QJsonObject{
                    {QStringLiteral("gid"), g.gid},
                    {QStringLiteral("jsonBody"), QString::fromUtf8(QJsonDocument(g.toFlutterHistoryJson()).toJson(QJsonDocument::Compact))},
                    {QStringLiteral("lastReadTime"), fallbackTs},
                });
            }
        }
        p[QStringLiteral("history")] = QJsonObject{
            {QStringLiteral("items"), hArr},
            {QStringLiteral("updatedAtMs"), newestTs > 0 ? newestTs : (hArr.isEmpty() ? 0 : now)},
            {QStringLiteral("deletedIds"), QJsonObject{}},
        };
    }
    if (m_quickSearch) {
        const qint64 qsTs = configUtimeMs(m_db, QStringLiteral("quickSearch"));
        p[QStringLiteral("quickSearch")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), qsTs > 0 ? qsTs : now},
            {QStringLiteral("entries"), m_quickSearch->exportQuickSearchJson()},
            {QStringLiteral("deletedNames"), QJsonObject{}},
        };
        QJsonArray sh;
        for (const QString& s : m_quickSearch->searchHistory()) sh.append(s);
        const qint64 shTs = configUtimeMs(m_db, QStringLiteral("searchHistory"));
        p[QStringLiteral("searchHistory")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), shTs > 0 ? shTs : (sh.isEmpty() ? 0 : now)},
            {QStringLiteral("items"), sh},
        };
        QJsonArray xsh;
        for (const QString& s : m_quickSearch->xlecxHistory()) xsh.append(s);
        const qint64 xshTs = configUtimeMs(m_db, QStringLiteral("xlecxRecentSearches"));
        p[QStringLiteral("xlecxRecentSearches")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), xshTs > 0 ? xshTs : (xsh.isEmpty() ? 0 : now)},
            {QStringLiteral("items"), xsh},
        };
    }
    if (m_cookies) {
        const qint64 ehTs = qMax(configUtimeMs(m_db, QStringLiteral("ehCookies")),
                                 configUtimeMs(m_db, QStringLiteral("userSetting")));
        QJsonObject ehObj{
            {QStringLiteral("updatedAtMs"), m_cookies->isEhLoggedIn() ? (ehTs > 0 ? ehTs : now) : 0},
        };
        if (m_cookies->isEhLoggedIn()) {
            ehObj[QStringLiteral("cookies")] = m_cookies->exportEhCookieString();
            ehObj[QStringLiteral("cookiesJson")] = buildFlutterEhCookiesJson(m_cookies);
            if (m_db) {
                if (const auto us = m_db->getConfig(QStringLiteral("userSetting")); us.has_value() && !us->isEmpty()) {
                    ehObj[QStringLiteral("userSettingJson")] = *us;
                }
            }
        }
        p[QStringLiteral("ehAccount")] = ehObj;

        const qint64 xlTs = configUtimeMs(m_db, QStringLiteral("xlecxSession"));
        const auto xMap = m_cookies->xlecxCookies();
        QJsonObject xlObj{
            {QStringLiteral("updatedAtMs"), m_cookies->isXlecxLoggedIn() ? (xlTs > 0 ? xlTs : now) : 0},
        };
        if (m_cookies->isXlecxLoggedIn()) {
            xlObj[QStringLiteral("phpsessid")] = xMap.value(QStringLiteral("PHPSESSID"));
            xlObj[QStringLiteral("dleUserId")] = xMap.value(QStringLiteral("dle_user_id"));
            xlObj[QStringLiteral("dlePassword")] = xMap.value(QStringLiteral("dle_password"));
            xlObj[QStringLiteral("username")] = m_cookies->xlecxUserName();
            xlObj[QStringLiteral("cookies")] = m_cookies->xlecxCookieHeader();
        }
        p[QStringLiteral("xlecxAccount")] = xlObj;
    }
    return p;
}

QJsonObject GoogleSyncService::mergePayloads(const QJsonObject& local, const QJsonObject& remote,
                                             const QVariantMap& enabledCategories) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QJsonObject merged = remote;
    merged[QStringLiteral("schemaVersion")] = 1;
    merged[QStringLiteral("updatedAtMs")] = now;
    merged[QStringLiteral("sourceDeviceId")] = local.value(QStringLiteral("sourceDeviceId"));

    auto catOn = [&](const QString& k) { return enabledCategories.value(k, true).toBool(); };

    if (catOn(QStringLiteral("alreadyRead"))) {
        const auto lSec = local.value(QStringLiteral("alreadyRead")).toObject();
        const auto rSec = remote.value(QStringLiteral("alreadyRead")).toObject();
        merged[QStringLiteral("alreadyRead")] = QJsonObject{
            {QStringLiteral("items"), mergeGalleryArray(lSec.value(QStringLiteral("items")).toArray(),
                                                        rSec.value(QStringLiteral("items")).toArray(),
                                                        true, true, false)},
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("deletedIds"), mergeDeletedIds(rSec.value(QStringLiteral("deletedIds")).toObject(),
                                                           lSec.value(QStringLiteral("deletedIds")).toObject())},
        };
    }

    if (catOn(QStringLiteral("favorites"))) {
        const auto lSec = local.value(QStringLiteral("localFavorites")).toObject();
        const auto rSec = remote.value(QStringLiteral("localFavorites")).toObject();
        merged[QStringLiteral("localFavorites")] = QJsonObject{
            {QStringLiteral("items"), mergeGalleryArray(lSec.value(QStringLiteral("items")).toArray(),
                                                        rSec.value(QStringLiteral("items")).toArray(),
                                                        false, false, true)},
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("deletedIds"), mergeDeletedIds(rSec.value(QStringLiteral("deletedIds")).toObject(),
                                                           lSec.value(QStringLiteral("deletedIds")).toObject())},
        };
    }

    if (catOn(QStringLiteral("readProgress"))) {
        QJsonObject rp;
        const QJsonObject rrp = remote.value(QStringLiteral("readProgress")).toObject();
        for (auto it = rrp.begin(); it != rrp.end(); ++it) {
            const auto ro = it.value().toObject();
            rp.insert(it.key(), QJsonObject{
                {QStringLiteral("value"), QString::number(ro.value(QStringLiteral("value")).toVariant().toInt())},
                {QStringLiteral("updatedAtMs"), ro.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong()},
            });
        }
        const QJsonObject lrp = local.value(QStringLiteral("readProgress")).toObject();
        for (auto it = lrp.begin(); it != lrp.end(); ++it) {
            const auto lo = it.value().toObject();
            const auto ro = rp.value(it.key()).toObject();
            const qint64 lt = lo.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
            const qint64 rt = ro.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
            const int lv = lo.value(QStringLiteral("value")).toVariant().toInt();
            const int rv = ro.value(QStringLiteral("value")).toVariant().toInt();
            if (!rp.contains(it.key()) || lt > rt || (lt == rt && lv >= rv)) {
                rp.insert(it.key(), QJsonObject{
                    {QStringLiteral("value"), QString::number(lv)},
                    {QStringLiteral("updatedAtMs"), lt},
                });
            }
        }
        merged[QStringLiteral("readProgress")] = rp;
    }

    if (catOn(QStringLiteral("history"))) {
        const auto lSec = local.value(QStringLiteral("history")).toObject();
        const auto rSec = remote.value(QStringLiteral("history")).toObject();
        merged[QStringLiteral("history")] = QJsonObject{
            {QStringLiteral("items"), mergeHistoryArray(lSec.value(QStringLiteral("items")).toArray(),
                                                        rSec.value(QStringLiteral("items")).toArray())},
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("deletedIds"), mergeDeletedIds(rSec.value(QStringLiteral("deletedIds")).toObject(),
                                                           lSec.value(QStringLiteral("deletedIds")).toObject())},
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
        mw[QStringLiteral("updatedAtMs")] = now;
        mw[QStringLiteral("seenGids")] = seenArr;
        mw[QStringLiteral("bookmarks")] = mergedBms;
        if (!bestAnchor.isEmpty()) mw[QStringLiteral("lastAnchor")] = bestAnchor;
        mw[QStringLiteral("deletedBookmarkIds")] = mergeDeletedIds(
            rw.value(QStringLiteral("deletedBookmarkIds")).toObject(),
            lw.value(QStringLiteral("deletedBookmarkIds")).toObject());
        merged[QStringLiteral("watchedProgress")] = mw;
    }

    if (catOn(QStringLiteral("accountsAndCookies"))) {
        const auto lea = local.value(QStringLiteral("ehAccount")).toObject();
        const auto rea = remote.value(QStringLiteral("ehAccount")).toObject();
        const qint64 leaTs = lea.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
        const qint64 reaTs = rea.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
        if (hasEhAccountData(lea) && (!hasEhAccountData(rea) || leaTs >= reaTs)) {
            merged[QStringLiteral("ehAccount")] = lea;
        }
        const auto lxa = local.value(QStringLiteral("xlecxAccount")).toObject();
        const auto rxa = remote.value(QStringLiteral("xlecxAccount")).toObject();
        const qint64 lxaTs = lxa.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
        const qint64 rxaTs = rxa.value(QStringLiteral("updatedAtMs")).toVariant().toLongLong();
        if (hasXlecxAccountData(lxa) && (!hasXlecxAccountData(rxa) || lxaTs >= rxaTs)) {
            merged[QStringLiteral("xlecxAccount")] = lxa;
        }
    }

    if (catOn(QStringLiteral("searchAndBlockRules"))) {
        QJsonObject qsEntries = extractQuickSearchEntries(remote.value(QStringLiteral("quickSearch")));
        const QJsonObject lqsEntries = extractQuickSearchEntries(local.value(QStringLiteral("quickSearch")));
        for (auto it = lqsEntries.begin(); it != lqsEntries.end(); ++it) {
            qsEntries.insert(it.key(), it.value());
        }
        merged[QStringLiteral("quickSearch")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("entries"), qsEntries},
            {QStringLiteral("deletedNames"), mergeDeletedIds(
                remote.value(QStringLiteral("quickSearch")).toObject().value(QStringLiteral("deletedNames")).toObject(),
                local.value(QStringLiteral("quickSearch")).toObject().value(QStringLiteral("deletedNames")).toObject())},
        };

        auto mergeStrList = [](const QJsonValue& localVal, const QJsonValue& remoteVal, int limit) {
            QJsonArray out;
            QSet<QString> seen;
            for (const auto& arr : {extractStringListItems(localVal), extractStringListItems(remoteVal)}) {
                for (const auto& v : arr) {
                    const QString s = v.toString().trimmed();
                    if (!s.isEmpty() && !seen.contains(s)) {
                        seen.insert(s);
                        out.append(s);
                        if (out.size() >= limit) return out;
                    }
                }
            }
            return out;
        };

        merged[QStringLiteral("searchHistory")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("items"), mergeStrList(local.value(QStringLiteral("searchHistory")),
                                                   remote.value(QStringLiteral("searchHistory")), 60)},
        };
        merged[QStringLiteral("xlecxRecentSearches")] = QJsonObject{
            {QStringLiteral("updatedAtMs"), now},
            {QStringLiteral("items"), mergeStrList(local.value(QStringLiteral("xlecxRecentSearches")),
                                                   remote.value(QStringLiteral("xlecxRecentSearches")), 20)},
        };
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
            if (v.isObject()) {
                Gallery g = Gallery::fromJson(v.toObject());
                if (g.gid > 0) list.append(std::move(g));
            }
        }
        m_alreadyRead->replaceFromSync(list);
    }

    if (catOn(QStringLiteral("favorites")) && m_localFavs && payload.contains(QStringLiteral("localFavorites"))) {
        QList<Gallery> list;
        for (const auto& v : payload.value(QStringLiteral("localFavorites")).toObject().value(QStringLiteral("items")).toArray()) {
            if (v.isObject()) {
                Gallery g = Gallery::fromJson(v.toObject());
                if (g.gid > 0) list.append(std::move(g));
            }
        }
        m_localFavs->replaceFromSync(list);
    }

    if (catOn(QStringLiteral("readProgress")) && m_readProgress && payload.contains(QStringLiteral("readProgress"))) {
        const auto rp = payload.value(QStringLiteral("readProgress")).toObject();
        for (auto it = rp.begin(); it != rp.end(); ++it) {
            const qint64 gid = it.key().toLongLong();
            if (gid <= 0) continue;
            const int page = it.value().toObject().value(QStringLiteral("value")).toVariant().toInt();
            m_readProgress->setProgress(gid, page);
        }
    }

    if (catOn(QStringLiteral("watchedProgress")) && m_watchedProgress && payload.contains(QStringLiteral("watchedProgress"))) {
        m_watchedProgress->importJson(payload.value(QStringLiteral("watchedProgress")).toObject(), true);
    }

    if (catOn(QStringLiteral("history")) && m_history && payload.contains(QStringLiteral("history"))) {
        bool anyHistory = false;
        for (const auto& v : payload.value(QStringLiteral("history")).toObject().value(QStringLiteral("items")).toArray()) {
            if (!v.isObject()) continue;
            const QJsonObject o = v.toObject();
            if (o.contains(QStringLiteral("jsonBody")) && o.value(QStringLiteral("jsonBody")).isString()) {
                qint64 gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
                const QString body = o.value(QStringLiteral("jsonBody")).toString();
                const QString ts = o.value(QStringLiteral("lastReadTime")).toString();
                if (gid <= 0 && !body.isEmpty()) {
                    const auto doc = QJsonDocument::fromJson(body.toUtf8());
                    if (doc.isObject()) gid = extractGidFromGalleryObject(doc.object());
                }
                if (gid > 0 && !body.isEmpty()) {
                    m_history->upsertFromSync(gid, body, ts);
                    anyHistory = true;
                }
            } else {
                const Gallery g = Gallery::fromJson(o);
                if (g.gid > 0) {
                    const QString body = QString::fromUtf8(QJsonDocument(g.toFlutterHistoryJson()).toJson(QJsonDocument::Compact));
                    m_history->upsertFromSync(g.gid, body, o.value(QStringLiteral("lastReadTime")).toString());
                    anyHistory = true;
                }
            }
        }
        if (anyHistory) m_history->notifyChanged();
    }

    if (catOn(QStringLiteral("accountsAndCookies")) && m_cookies) {
        const auto ehObj = payload.value(QStringLiteral("ehAccount")).toObject();
        if (!m_cookies->isEhLoggedIn()) {
            const QString ehC = extractEhCookieString(ehObj);
            if (!ehC.isEmpty() && m_cookies->importEhCookieString(ehC)) {
                const QString userJson = ehObj.value(QStringLiteral("userSettingJson")).toString();
                if (!userJson.isEmpty()) {
                    const auto uo = QJsonDocument::fromJson(userJson.toUtf8()).object();
                    const QString name = uo.value(QStringLiteral("nickName")).toString(
                        uo.value(QStringLiteral("userName")).toString());
                    const QString avatar = uo.value(QStringLiteral("avatarImgUrl")).toString();
                    if (!name.isEmpty() || !avatar.isEmpty()) {
                        m_cookies->setEhProfile(name, avatar);
                    }
                }
            }
        }

        const auto xlObj = payload.value(QStringLiteral("xlecxAccount")).toObject();
        if (!m_cookies->isXlecxLoggedIn()) {
            const QString sid = xlObj.value(QStringLiteral("phpsessid")).toString();
            const QString uid = xlObj.value(QStringLiteral("dleUserId")).toString();
            const QString pwd = xlObj.value(QStringLiteral("dlePassword")).toString();
            const QString uname = xlObj.value(QStringLiteral("username")).toString();
            if (!uid.isEmpty() && !pwd.isEmpty()) {
                QHash<QString, QString> xCookies;
                if (!sid.isEmpty()) xCookies.insert(QStringLiteral("PHPSESSID"), sid);
                xCookies.insert(QStringLiteral("dle_user_id"), uid);
                xCookies.insert(QStringLiteral("dle_password"), pwd);
                m_cookies->setXlecxSession(xCookies, uname);
            } else {
                const QString xlC = xlObj.value(QStringLiteral("cookies")).toString();
                if (!xlC.isEmpty()) m_cookies->importXlecxCookieString(xlC);
            }
        }
    }

    if (catOn(QStringLiteral("searchAndBlockRules")) && m_quickSearch) {
        if (payload.contains(QStringLiteral("quickSearch"))) {
            m_quickSearch->importQuickSearchJson(
                extractQuickSearchEntries(payload.value(QStringLiteral("quickSearch"))), true);
        }
        if (payload.contains(QStringLiteral("searchHistory"))) {
            QStringList sh;
            for (const auto& v : extractStringListItems(payload.value(QStringLiteral("searchHistory")))) {
                sh.append(v.toString());
            }
            m_quickSearch->importSearchHistory(sh, true);
        }
        if (payload.contains(QStringLiteral("xlecxRecentSearches"))) {
            QStringList xsh;
            for (const auto& v : extractStringListItems(payload.value(QStringLiteral("xlecxRecentSearches")))) {
                xsh.append(v.toString());
            }
            m_quickSearch->importXlecxHistory(xsh, true);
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

            if (fileId.isEmpty()) {
                if (mode == QLatin1String("download")) {
                    fail(QStringLiteral("Nenhum backup encontrado na nuvem"));
                    return;
                }
                uploadObj(self->buildLocalPayload());
                return;
            }

            self->m_client->downloadFile(token, fileId, [self, epoch, mode, uploadObj, fail](bool okDl, QByteArray data, QString errDl) {
                if (!self || self->m_syncEpoch != epoch) return;
                if (!okDl) {
                    if (mode == QLatin1String("upload")) {
                        uploadObj(self->buildLocalPayload());
                        return;
                    }
                    fail(errDl);
                    return;
                }
                const QByteArray plain = GoogleSyncClient::gzipDecompress(data);
                if (plain.isEmpty()) {
                    if (mode == QLatin1String("upload")) {
                        uploadObj(self->buildLocalPayload());
                        return;
                    }
                    fail(QStringLiteral("Falha ao descomprimir backup da nuvem (arquivo corrompido ou grande demais)"));
                    return;
                }
                QJsonParseError pe;
                const QJsonDocument doc = QJsonDocument::fromJson(plain, &pe);
                if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
                    if (mode == QLatin1String("upload")) {
                        uploadObj(self->buildLocalPayload());
                        return;
                    }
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

                const QVariantMap cats = self->m_settings ? self->m_settings->syncCategories() : QVariantMap{};
                if (mode == QLatin1String("upload")) {
                    // Overwrite enabled local categories while preserving disabled & Flutter-only sections
                    const QJsonObject localObj = self->buildLocalPayload();
                    QJsonObject out = remoteObj;
                    out[QStringLiteral("schemaVersion")] = 1;
                    out[QStringLiteral("updatedAtMs")] = localObj.value(QStringLiteral("updatedAtMs"));
                    out[QStringLiteral("sourceDeviceId")] = localObj.value(QStringLiteral("sourceDeviceId"));
                    auto catOn = [&](const QString& k) { return cats.value(k, true).toBool(); };
                    if (catOn(QStringLiteral("alreadyRead"))) out[QStringLiteral("alreadyRead")] = localObj.value(QStringLiteral("alreadyRead"));
                    if (catOn(QStringLiteral("favorites"))) out[QStringLiteral("localFavorites")] = localObj.value(QStringLiteral("localFavorites"));
                    if (catOn(QStringLiteral("readProgress"))) out[QStringLiteral("readProgress")] = localObj.value(QStringLiteral("readProgress"));
                    if (catOn(QStringLiteral("history"))) out[QStringLiteral("history")] = localObj.value(QStringLiteral("history"));
                    if (catOn(QStringLiteral("watchedProgress"))) out[QStringLiteral("watchedProgress")] = localObj.value(QStringLiteral("watchedProgress"));
                    if (catOn(QStringLiteral("accountsAndCookies"))) {
                        out[QStringLiteral("ehAccount")] = localObj.value(QStringLiteral("ehAccount"));
                        out[QStringLiteral("xlecxAccount")] = localObj.value(QStringLiteral("xlecxAccount"));
                    }
                    if (catOn(QStringLiteral("searchAndBlockRules"))) {
                        out[QStringLiteral("quickSearch")] = localObj.value(QStringLiteral("quickSearch"));
                        out[QStringLiteral("searchHistory")] = localObj.value(QStringLiteral("searchHistory"));
                        out[QStringLiteral("xlecxRecentSearches")] = localObj.value(QStringLiteral("xlecxRecentSearches"));
                    }
                    uploadObj(out);
                    return;
                }

                const QJsonObject merged = mergePayloads(self->buildLocalPayload(), remoteObj, cats);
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
