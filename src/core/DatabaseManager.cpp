#include "DatabaseManager.h"
#include "Logger.h"
#include "../models/GalleryTypes.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>

namespace acervo {

namespace {

struct StmtGuard {
    sqlite3_stmt* stmt = nullptr;
    ~StmtGuard() {
        if (stmt) sqlite3_finalize(stmt);
    }
};

QString colText(sqlite3_stmt* s, int idx) {
    const unsigned char* p = sqlite3_column_text(s, idx);
    if (!p) return {};
    return QString::fromUtf8(reinterpret_cast<const char*>(p), sqlite3_column_bytes(s, idx));
}

QByteArray colBlob(sqlite3_stmt* s, int idx) {
    const void* p = sqlite3_column_blob(s, idx);
    int len = sqlite3_column_bytes(s, idx);
    if (!p || len <= 0) return {};
    return QByteArray(static_cast<const char*>(p), len);
}

void bindStr(sqlite3_stmt* s, int idx, const QString& val) {
    const QByteArray utf8 = val.toUtf8();
    sqlite3_bind_text(s, idx, utf8.constData(), utf8.size(), SQLITE_TRANSIENT);
}

void bindOptStr(sqlite3_stmt* s, int idx, const QString& val) {
    if (val.isEmpty()) {
        sqlite3_bind_null(s, idx);
    } else {
        bindStr(s, idx, val);
    }
}

} // namespace

DatabaseManager::DatabaseManager(QObject* parent) : QObject(parent) {}

DatabaseManager::~DatabaseManager() {
    close();
}

bool DatabaseManager::open(const QString& dbPath) {
    std::lock_guard lock(m_mutex);
    if (m_db) close();

    const QByteArray pathUtf8 = dbPath.toUtf8();
    const int rc = sqlite3_open_v2(pathUtf8.constData(), &m_db,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                   nullptr);
    if (rc != SQLITE_OK) {
        ACERVO_LOG_ERROR("db", QStringLiteral("Failed to open SQLite DB %1: %2")
                                   .arg(dbPath, QString::fromUtf8(sqlite3_errmsg(m_db))));
        close();
        return false;
    }

    execSql("PRAGMA journal_mode=WAL;");
    execSql("PRAGMA synchronous=NORMAL;");
    execSql("PRAGMA foreign_keys=ON;");
    execSql("PRAGMA busy_timeout=5000;");

    if (!ensureSchema()) {
        ACERVO_LOG_ERROR("db", QStringLiteral("Failed to ensure DB schema"));
        close();
        return false;
    }

    // Restrict SQLite DB file to owner read/write (0600)
    QFile::setPermissions(dbPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    ACERVO_LOG_INFO("db", QStringLiteral("Opened SQLite DB at %1").arg(dbPath));
    return true;
}

void DatabaseManager::close() {
    std::lock_guard lock(m_mutex);
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

bool DatabaseManager::execSql(const char* sql) {
    if (!m_db) return false;
    char* err = nullptr;
    const int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
        ACERVO_LOG_ERROR("db", QStringLiteral("SQL error: %1").arg(QString::fromUtf8(err ? err : "unknown")));
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool DatabaseManager::tableHasColumn(const char* table, const char* col) const {
    if (!m_db) return false;
    const QByteArray sql = QStringLiteral("PRAGMA table_info(\"%1\")").arg(QString::fromLatin1(table)).toUtf8();
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, sql.constData(), -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        if (colText(g.stmt, 1).compare(QString::fromLatin1(col), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void DatabaseManager::detectColumnConventions() {
    m_historyCamel = tableHasColumn("gallery_history_v2", "jsonBody");
    m_tagCamel = tableHasColumn("tag", "tagName");
    m_tagCountCamel = tableHasColumn("tag_count", "namespaceWithKey");
    m_cacheCamel = tableHasColumn("dio_cache", "cacheKey");
    m_imageCamel = tableHasColumn("image", "serialNo");
    m_galleryGroupCamel = tableHasColumn("gallery_group", "groupName");
    m_archiveGroupCamel = tableHasColumn("archive_group", "groupName");
}

bool DatabaseManager::ensureSchema() {
    const char* ddl = R"SQL(
        CREATE TABLE IF NOT EXISTS local_config (
            config_key TEXT NOT NULL,
            sub_config_key TEXT NOT NULL,
            value TEXT NOT NULL,
            utime TEXT NOT NULL,
            PRIMARY KEY (config_key, sub_config_key)
        );
        CREATE INDEX IF NOT EXISTS l_idx_u_time ON local_config (utime);

        CREATE TABLE IF NOT EXISTS gallery_group (
            group_name TEXT NOT NULL PRIMARY KEY,
            sort_order INTEGER NOT NULL DEFAULT 0
        );

        CREATE TABLE IF NOT EXISTS gallery_downloaded_v2 (
            gid INTEGER NOT NULL PRIMARY KEY,
            token TEXT NOT NULL,
            title TEXT NOT NULL,
            category TEXT NOT NULL,
            page_count INTEGER NOT NULL,
            gallery_url TEXT NOT NULL,
            old_version_gallery_url TEXT,
            uploader TEXT,
            publish_time TEXT NOT NULL,
            download_status_index INTEGER NOT NULL,
            insert_time TEXT NOT NULL,
            download_original_image INTEGER NOT NULL DEFAULT 0,
            priority INTEGER NOT NULL DEFAULT 4,
            sort_order INTEGER NOT NULL DEFAULT 0,
            group_name TEXT NOT NULL DEFAULT 'Default',
            tags TEXT NOT NULL DEFAULT '',
            tag_refresh_time TEXT,
            sanitized_title TEXT
        );
        CREATE INDEX IF NOT EXISTS g_idx_insert_time ON gallery_downloaded_v2 (insert_time);
        CREATE INDEX IF NOT EXISTS g_idx_sort_order ON gallery_downloaded_v2 (sort_order);
        CREATE INDEX IF NOT EXISTS g_idx_group_name ON gallery_downloaded_v2 (group_name);

        CREATE TABLE IF NOT EXISTS image (
            gid INTEGER NOT NULL,
            url TEXT NOT NULL,
            original_image_url TEXT,
            serial_no INTEGER NOT NULL,
            path TEXT NOT NULL,
            image_hash TEXT NOT NULL DEFAULT '',
            download_status_index INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (gid, serial_no)
        );

        CREATE TABLE IF NOT EXISTS archive_group (
            group_name TEXT NOT NULL PRIMARY KEY,
            sort_order INTEGER NOT NULL DEFAULT 0
        );

        CREATE TABLE IF NOT EXISTS archive_downloaded_v2 (
            gid INTEGER NOT NULL PRIMARY KEY,
            token TEXT NOT NULL,
            title TEXT NOT NULL,
            category TEXT NOT NULL,
            page_count INTEGER NOT NULL,
            gallery_url TEXT NOT NULL,
            cover_url TEXT NOT NULL,
            uploader TEXT,
            size INTEGER NOT NULL DEFAULT 0,
            publish_time TEXT NOT NULL,
            archive_status_index INTEGER NOT NULL DEFAULT 0,
            archive_page_url TEXT NOT NULL DEFAULT '',
            download_page_url TEXT,
            download_url TEXT,
            is_original INTEGER NOT NULL DEFAULT 1,
            insert_time TEXT NOT NULL,
            sort_order INTEGER NOT NULL DEFAULT 0,
            group_name TEXT NOT NULL DEFAULT 'Default',
            tags TEXT NOT NULL DEFAULT '',
            tag_refresh_time TEXT,
            parse_source INTEGER NOT NULL DEFAULT 0,
            sanitized_title TEXT
        );
        CREATE INDEX IF NOT EXISTS a_idx_insert_time ON archive_downloaded_v2 (insert_time);
        CREATE INDEX IF NOT EXISTS a_idx_sort_order ON archive_downloaded_v2 (sort_order);
        CREATE INDEX IF NOT EXISTS a_idx_group_name ON archive_downloaded_v2 (group_name);

        CREATE TABLE IF NOT EXISTS gallery_history_v2 (
            gid INTEGER NOT NULL PRIMARY KEY,
            json_body TEXT NOT NULL,
            last_read_time TEXT NOT NULL
        );

        CREATE TABLE IF NOT EXISTS tag (
            namespace TEXT NOT NULL,
            _key TEXT NOT NULL,
            translated_namespace TEXT,
            tag_name TEXT,
            full_tag_name TEXT,
            intro TEXT,
            links TEXT,
            PRIMARY KEY (namespace, _key)
        );
        CREATE INDEX IF NOT EXISTS idx_key ON tag (_key);

        CREATE TABLE IF NOT EXISTS tag_count (
            namespace_with_key TEXT NOT NULL PRIMARY KEY,
            count INTEGER NOT NULL
        );

        CREATE TABLE IF NOT EXISTS dio_cache (
            cache_key TEXT NOT NULL PRIMARY KEY,
            url TEXT NOT NULL,
            expire_date INTEGER NOT NULL,
            content BLOB,
            headers BLOB
        );
        CREATE INDEX IF NOT EXISTS idx_url ON dio_cache (url);

        CREATE TABLE IF NOT EXISTS block_rule (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            group_id TEXT NOT NULL,
            target INTEGER NOT NULL,
            attribute INTEGER NOT NULL,
            pattern INTEGER NOT NULL,
            expression TEXT NOT NULL
        );
        CREATE INDEX IF NOT EXISTS idx_group_id ON block_rule (group_id);
        CREATE INDEX IF NOT EXISTS idx_target ON block_rule (target);
    )SQL";

    if (!execSql(ddl)) return false;
    detectColumnConventions();

    execSql(m_historyCamel
                ? "CREATE INDEX IF NOT EXISTS idx_gh2_last_read_time ON gallery_history_v2 (\"lastReadTime\");"
                : "CREATE INDEX IF NOT EXISTS idx_gh2_last_read_time ON gallery_history_v2 (last_read_time);");
    execSql(m_tagCamel
                ? "CREATE INDEX IF NOT EXISTS idx_tagName ON tag (\"tagName\");"
                : "CREATE INDEX IF NOT EXISTS idx_tagName ON tag (tag_name);");
    execSql(m_cacheCamel
                ? "CREATE INDEX IF NOT EXISTS idx_expire_date ON dio_cache (\"expireDate\");"
                : "CREATE INDEX IF NOT EXISTS idx_expire_date ON dio_cache (expire_date);");
    return true;
}

void DatabaseManager::importLegacyGetStorageIfNeeded(const QString& gsPath) {
    if (!QFile::exists(gsPath)) return;
    const bool initialDone = getConfig(QStringLiteral("qtLegacyGsImported")).has_value();
    const bool alreadyReadMerged = getConfig(QStringLiteral("qtLegacyAlreadyReadMergedV2")).has_value();
    if (initialDone && alreadyReadMerged) return;

    QFile f(gsPath);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject root = doc.object();

    if (!initialDone) {
        auto importKey = [&](const QString& gsKey, const QString& configKey) {
            if (!root.contains(gsKey)) return;
            if (getConfig(configKey).has_value()) return;
            const QJsonValue v = root.value(gsKey);
            QString serialized;
            if (v.isString()) {
                serialized = v.toString();
            } else if (v.isArray()) {
                serialized = QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
            } else if (v.isObject()) {
                serialized = QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
            }
            if (!serialized.isEmpty()) {
                setConfig(configKey, serialized, QString(), false);
            }
        };

        importKey(QStringLiteral("alreadyReadGalleries"), QStringLiteral("alreadyReadGalleries"));
        importKey(QStringLiteral("localFavorites"), QStringLiteral("localFavorites"));
        importKey(QStringLiteral("xlecxRecentSearches"), QStringLiteral("xlecxRecentSearches"));
        if (root.contains(QStringLiteral("xlecx_phpsessid")) || root.contains(QStringLiteral("xlecx_dle_user_id"))) {
            QJsonObject xSess;
            xSess[QStringLiteral("phpsessid")] = root.value(QStringLiteral("xlecx_phpsessid")).toString();
            xSess[QStringLiteral("dleUserId")] = root.value(QStringLiteral("xlecx_dle_user_id")).toString();
            xSess[QStringLiteral("dlePassword")] = root.value(QStringLiteral("xlecx_dle_password")).toString();
            xSess[QStringLiteral("username")] = root.value(QStringLiteral("xlecx_username")).toString();
            setConfig(QStringLiteral("xlecxSession"),
                      QString::fromUtf8(QJsonDocument(xSess).toJson(QJsonDocument::Compact)),
                      QString(), false);
        }

        setConfig(QStringLiteral("qtLegacyGsImported"), QStringLiteral("1"), QString(), false);
        ACERVO_LOG_INFO("db", QStringLiteral("Imported legacy GetStorage state from %1").arg(gsPath));
    }

    // One-time non-destructive recovery of legacy Flutter alreadyReadGalleries entries
    // that were previously dropped when Gallery::fromJson didn't parse gid from galleryUrl.
    if (!alreadyReadMerged) {
        QJsonArray legacyArr;
        const QJsonValue rawLegacy = root.value(QStringLiteral("alreadyReadGalleries"));
        if (rawLegacy.isArray()) {
            legacyArr = rawLegacy.toArray();
        } else if (rawLegacy.isString()) {
            legacyArr = QJsonDocument::fromJson(rawLegacy.toString().toUtf8()).array();
        }

        if (!legacyArr.isEmpty()) {
            QJsonArray existingArr;
            if (const auto cur = getConfig(QStringLiteral("alreadyReadGalleries")); cur.has_value()) {
                existingArr = QJsonDocument::fromJson(cur->toUtf8()).array();
            }

            QJsonArray merged;
            QSet<qint64> seenGids;
            int recovered = 0;

            auto ingest = [&](const QJsonArray& arr, bool isLegacy) {
                for (const auto& v : arr) {
                    if (!v.isObject()) continue;
                    const Gallery g = Gallery::fromJson(v.toObject());
                    if (g.gid <= 0 || seenGids.contains(g.gid)) continue;
                    seenGids.insert(g.gid);
                    merged.append(g.toJson());
                    if (isLegacy) ++recovered;
                }
            };
            ingest(existingArr, false);
            ingest(legacyArr, true);

            if (recovered > 0) {
                setConfig(QStringLiteral("alreadyReadGalleries"),
                          QString::fromUtf8(QJsonDocument(merged).toJson(QJsonDocument::Compact)),
                          QString(), false);
                ACERVO_LOG_INFO("db", QStringLiteral("Recovered %1 legacy alreadyReadGalleries entries from %2")
                                          .arg(recovered)
                                          .arg(gsPath));
            }
        }
        setConfig(QStringLiteral("qtLegacyAlreadyReadMergedV2"), QStringLiteral("1"), QString(), false);
    }
}

std::optional<QString> DatabaseManager::getConfig(const QString& configKey, const QString& subConfigKey) const {
    auto row = getConfigRow(configKey, subConfigKey);
    if (!row.has_value()) return std::nullopt;
    return row->value;
}

std::optional<LocalConfigRow> DatabaseManager::getConfigRow(const QString& configKey, const QString& subConfigKey) const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return std::nullopt;

    StmtGuard g;
    const char* sql = "SELECT config_key, sub_config_key, value, utime FROM local_config WHERE config_key=? AND sub_config_key=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    bindStr(g.stmt, 1, configKey);
    bindStr(g.stmt, 2, subConfigKey);
    if (sqlite3_step(g.stmt) == SQLITE_ROW) {
        LocalConfigRow row;
        row.configKey = colText(g.stmt, 0);
        row.subConfigKey = colText(g.stmt, 1);
        row.value = colText(g.stmt, 2);
        row.utime = colText(g.stmt, 3);
        return row;
    }
    return std::nullopt;
}

QList<LocalConfigRow> DatabaseManager::getConfigsByKey(const QString& configKey) const {
    std::lock_guard lock(m_mutex);
    QList<LocalConfigRow> out;
    if (!m_db) return out;

    StmtGuard g;
    const char* sql = "SELECT config_key, sub_config_key, value, utime FROM local_config WHERE config_key=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    bindStr(g.stmt, 1, configKey);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append({colText(g.stmt, 0), colText(g.stmt, 1), colText(g.stmt, 2), colText(g.stmt, 3)});
    }
    return out;
}

QList<LocalConfigRow> DatabaseManager::getAllConfigs() const {
    std::lock_guard lock(m_mutex);
    QList<LocalConfigRow> out;
    if (!m_db) return out;

    StmtGuard g;
    const char* sql = "SELECT config_key, sub_config_key, value, utime FROM local_config";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append({colText(g.stmt, 0), colText(g.stmt, 1), colText(g.stmt, 2), colText(g.stmt, 3)});
    }
    return out;
}

bool DatabaseManager::setConfig(const QString& configKey, const QString& value, const QString& subConfigKey, bool emitSignal) {
    bool ok = false;
    {
        std::lock_guard lock(m_mutex);
        if (!m_db) return false;
        StmtGuard g;
        const char* sql = "INSERT OR REPLACE INTO local_config (config_key, sub_config_key, value, utime) VALUES (?, ?, ?, ?)";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
        bindStr(g.stmt, 1, configKey);
        bindStr(g.stmt, 2, subConfigKey);
        bindStr(g.stmt, 3, value);
        bindStr(g.stmt, 4, QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
        ok = (sqlite3_step(g.stmt) == SQLITE_DONE);
    }
    if (ok && emitSignal) {
        emit configMutated(configKey, subConfigKey);
    }
    return ok;
}

bool DatabaseManager::deleteConfig(const QString& configKey, const QString& subConfigKey, bool emitSignal) {
    bool ok = false;
    {
        std::lock_guard lock(m_mutex);
        if (!m_db) return false;
        StmtGuard g;
        const char* sql = "DELETE FROM local_config WHERE config_key=? AND sub_config_key=?";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
        bindStr(g.stmt, 1, configKey);
        bindStr(g.stmt, 2, subConfigKey);
        ok = (sqlite3_step(g.stmt) == SQLITE_DONE);
    }
    if (ok && emitSignal) {
        emit configMutated(configKey, subConfigKey);
    }
    return ok;
}

bool DatabaseManager::upsertHistory(qint64 gid, const QString& jsonBody, const QString& lastReadTime) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql = m_historyCamel
        ? "INSERT OR REPLACE INTO gallery_history_v2 (gid, \"jsonBody\", \"lastReadTime\") VALUES (?, ?, ?)"
        : "INSERT OR REPLACE INTO gallery_history_v2 (gid, json_body, last_read_time) VALUES (?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, gid);
    bindStr(g.stmt, 2, jsonBody);
    bindStr(g.stmt, 3, lastReadTime);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QList<HistoryRow> DatabaseManager::getHistoryPage(int offset, int limit) const {
    std::lock_guard lock(m_mutex);
    QList<HistoryRow> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_historyCamel
        ? "SELECT gid, \"jsonBody\", \"lastReadTime\" FROM gallery_history_v2 ORDER BY \"lastReadTime\" DESC LIMIT ? OFFSET ?"
        : "SELECT gid, json_body, last_read_time FROM gallery_history_v2 ORDER BY last_read_time DESC LIMIT ? OFFSET ?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_int(g.stmt, 1, limit);
    sqlite3_bind_int(g.stmt, 2, offset);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append({sqlite3_column_int64(g.stmt, 0), colText(g.stmt, 1), colText(g.stmt, 2)});
    }
    return out;
}

QList<HistoryRow> DatabaseManager::getLatestHistory(int limit) const {
    return getHistoryPage(0, limit);
}

int DatabaseManager::countHistory() const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return 0;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "SELECT COUNT(*) FROM gallery_history_v2", -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    return sqlite3_step(g.stmt) == SQLITE_ROW ? sqlite3_column_int(g.stmt, 0) : 0;
}

bool DatabaseManager::deleteHistory(qint64 gid) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM gallery_history_v2 WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::clearHistory() {
    std::lock_guard lock(m_mutex);
    return execSql("DELETE FROM gallery_history_v2;");
}

QList<BlockRuleRow> DatabaseManager::getAllBlockRules() const {
    std::lock_guard lock(m_mutex);
    QList<BlockRuleRow> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = "SELECT id, group_id, target, attribute, pattern, expression FROM block_rule ORDER BY id ASC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        BlockRuleRow r;
        r.id = sqlite3_column_int(g.stmt, 0);
        r.groupId = colText(g.stmt, 1);
        r.target = sqlite3_column_int(g.stmt, 2);
        r.attribute = sqlite3_column_int(g.stmt, 3);
        r.pattern = sqlite3_column_int(g.stmt, 4);
        r.expression = colText(g.stmt, 5);
        out.append(r);
    }
    return out;
}

int DatabaseManager::insertBlockRule(const BlockRuleRow& rule) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return -1;
    StmtGuard g;
    const char* sql = "INSERT INTO block_rule (group_id, target, attribute, pattern, expression) VALUES (?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return -1;
    bindStr(g.stmt, 1, rule.groupId);
    sqlite3_bind_int(g.stmt, 2, rule.target);
    sqlite3_bind_int(g.stmt, 3, rule.attribute);
    sqlite3_bind_int(g.stmt, 4, rule.pattern);
    bindStr(g.stmt, 5, rule.expression);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return -1;
    return static_cast<int>(sqlite3_last_insert_rowid(m_db));
}

bool DatabaseManager::deleteBlockRuleGroup(const QString& groupId) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM block_rule WHERE group_id=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, groupId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::deleteBlockRule(int id) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM block_rule WHERE id=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(g.stmt, 1, id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::clearBlockRules() {
    std::lock_guard lock(m_mutex);
    return execSql("DELETE FROM block_rule;");
}

bool DatabaseManager::replaceAllTags(const QList<TagTranslationRow>& rows) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    if (!execSql("DELETE FROM tag;")) {
        execSql("ROLLBACK;");
        return false;
    }

    StmtGuard g;
    const char* sql = m_tagCamel
        ? "INSERT OR REPLACE INTO tag (namespace, _key, \"translatedNamespace\", \"tagName\", \"fullTagName\", intro, links) VALUES (?, ?, ?, ?, ?, ?, ?)"
        : "INSERT OR REPLACE INTO tag (namespace, _key, translated_namespace, tag_name, full_tag_name, intro, links) VALUES (?, ?, ?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
        execSql("ROLLBACK;");
        return false;
    }

    for (const auto& r : rows) {
        sqlite3_reset(g.stmt);
        bindStr(g.stmt, 1, r.ns);
        bindStr(g.stmt, 2, r.key);
        bindOptStr(g.stmt, 3, r.translatedNamespace);
        bindOptStr(g.stmt, 4, r.tagName);
        bindOptStr(g.stmt, 5, r.fullTagName);
        bindOptStr(g.stmt, 6, r.intro);
        bindOptStr(g.stmt, 7, r.links);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            ACERVO_LOG_ERROR("db", QStringLiteral("replaceAllTags failed: %1").arg(QString::fromUtf8(sqlite3_errmsg(m_db))));
            execSql("ROLLBACK;");
            return false;
        }
    }

    return execSql("COMMIT;");
}

QHash<QString, TagTranslationRow> DatabaseManager::lookupTags(const QList<QPair<QString, QString>>& nsKeys) const {
    std::lock_guard lock(m_mutex);
    QHash<QString, TagTranslationRow> result;
    if (!m_db || nsKeys.isEmpty()) return result;

    StmtGuard g;
    const char* sql = m_tagCamel
        ? "SELECT namespace, _key, \"translatedNamespace\", \"tagName\", \"fullTagName\", intro, links FROM tag WHERE namespace=? AND _key=?"
        : "SELECT namespace, _key, translated_namespace, tag_name, full_tag_name, intro, links FROM tag WHERE namespace=? AND _key=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return result;
    for (const auto& p : nsKeys) {
        sqlite3_reset(g.stmt);
        bindStr(g.stmt, 1, p.first);
        bindStr(g.stmt, 2, p.second);
        if (sqlite3_step(g.stmt) == SQLITE_ROW) {
            TagTranslationRow r{colText(g.stmt, 0), colText(g.stmt, 1), colText(g.stmt, 2),
                                colText(g.stmt, 3), colText(g.stmt, 4), colText(g.stmt, 5), colText(g.stmt, 6)};
            result.insert(p.first + QStringLiteral("::") + p.second, r);
        }
    }
    return result;
}

QList<TagTranslationRow> DatabaseManager::searchTags(const QString& query, int limit, const QString& nsFilter) const {
    std::lock_guard lock(m_mutex);
    QList<TagTranslationRow> out;
    if (!m_db || limit <= 0) return out;

    const QString trimmed = query.trimmed();
    const QString trimmedNs = nsFilter.trimmed();
    const QString lowerNs = trimmedNs.toLower();
    if (trimmed.isEmpty() && trimmedNs.isEmpty()) return out;

    auto escapeLike = [](const QString& s) {
        QString outStr;
        outStr.reserve(s.size() + 4);
        for (const QChar ch : s) {
            if (ch == QLatin1Char('\\') || ch == QLatin1Char('%') || ch == QLatin1Char('_')) {
                outStr.append(QLatin1Char('\\'));
            }
            outStr.append(ch);
        }
        return outStr;
    };

    const QString escaped = escapeLike(trimmed);
    const QString likeAny = QLatin1Char('%') + escaped + QLatin1Char('%');
    const QString likePrefix = escaped + QLatin1Char('%');

    const QString transNsCol = m_tagCamel ? QStringLiteral("\"translatedNamespace\"") : QStringLiteral("translated_namespace");
    const QString tagNameCol = m_tagCamel ? QStringLiteral("\"tagName\"") : QStringLiteral("tag_name");
    const QString fullTagNameCol = m_tagCamel ? QStringLiteral("\"fullTagName\"") : QStringLiteral("full_tag_name");

    QString sql;
    if (trimmed.isEmpty()) {
        sql = QStringLiteral(
                  "SELECT namespace, _key, %1, %2, %3, intro, links FROM tag "
                  "WHERE (namespace = ? OR LOWER(%1) = ?) "
                  "ORDER BY LENGTH(_key), _key LIMIT ?")
                  .arg(transNsCol, tagNameCol, fullTagNameCol);
    } else if (trimmedNs.isEmpty()) {
        sql = QStringLiteral(
                  "SELECT namespace, _key, %1, %2, %3, intro, links FROM tag "
                  "WHERE (_key LIKE ? ESCAPE '\\' OR %2 LIKE ? ESCAPE '\\') "
                  "ORDER BY CASE "
                  "  WHEN LOWER(_key) = LOWER(?) THEN 0 "
                  "  WHEN _key LIKE ? ESCAPE '\\' THEN 1 "
                  "  WHEN %2 LIKE ? ESCAPE '\\' THEN 2 "
                  "  ELSE 3 END, LENGTH(_key), _key LIMIT ?")
                  .arg(transNsCol, tagNameCol, fullTagNameCol);
    } else {
        sql = QStringLiteral(
                  "SELECT namespace, _key, %1, %2, %3, intro, links FROM tag "
                  "WHERE (namespace = ? OR LOWER(%1) = ?) "
                  "AND (_key LIKE ? ESCAPE '\\' OR %2 LIKE ? ESCAPE '\\') "
                  "ORDER BY CASE "
                  "  WHEN LOWER(_key) = LOWER(?) THEN 0 "
                  "  WHEN _key LIKE ? ESCAPE '\\' THEN 1 "
                  "  WHEN %2 LIKE ? ESCAPE '\\' THEN 2 "
                  "  ELSE 3 END, LENGTH(_key), _key LIMIT ?")
                  .arg(transNsCol, tagNameCol, fullTagNameCol);
    }

    const QByteArray sqlUtf8 = sql.toUtf8();
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, sqlUtf8.constData(), -1, &g.stmt, nullptr) != SQLITE_OK) return out;

    int idx = 1;
    if (!trimmedNs.isEmpty()) {
        bindStr(g.stmt, idx++, lowerNs);
        bindStr(g.stmt, idx++, lowerNs);
    }
    if (!trimmed.isEmpty()) {
        bindStr(g.stmt, idx++, likeAny);
        bindStr(g.stmt, idx++, likeAny);
        bindStr(g.stmt, idx++, trimmed);
        bindStr(g.stmt, idx++, likePrefix);
        bindStr(g.stmt, idx++, likePrefix);
    }
    sqlite3_bind_int(g.stmt, idx, limit);

    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append({colText(g.stmt, 0), colText(g.stmt, 1), colText(g.stmt, 2),
                    colText(g.stmt, 3), colText(g.stmt, 4), colText(g.stmt, 5), colText(g.stmt, 6)});
    }
    return out;
}

int DatabaseManager::countTags() const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return 0;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "SELECT COUNT(*) FROM tag", -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    return sqlite3_step(g.stmt) == SQLITE_ROW ? sqlite3_column_int(g.stmt, 0) : 0;
}

bool DatabaseManager::replaceAllTagCounts(const QList<QPair<QString, int>>& rows) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    if (!execSql("DELETE FROM tag_count;")) {
        execSql("ROLLBACK;");
        return false;
    }
    StmtGuard g;
    const char* sql = m_tagCountCamel
        ? "INSERT OR REPLACE INTO tag_count (\"namespaceWithKey\", count) VALUES (?, ?)"
        : "INSERT OR REPLACE INTO tag_count (namespace_with_key, count) VALUES (?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
        execSql("ROLLBACK;");
        return false;
    }
    for (const auto& p : rows) {
        sqlite3_reset(g.stmt);
        bindStr(g.stmt, 1, p.first);
        sqlite3_bind_int(g.stmt, 2, p.second);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            ACERVO_LOG_ERROR("db", QStringLiteral("replaceAllTagCounts failed: %1").arg(QString::fromUtf8(sqlite3_errmsg(m_db))));
            execSql("ROLLBACK;");
            return false;
        }
    }
    return execSql("COMMIT;");
}

QHash<QString, int> DatabaseManager::lookupTagCounts(const QStringList& nsWithKeys) const {
    std::lock_guard lock(m_mutex);
    QHash<QString, int> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_tagCountCamel
        ? "SELECT count FROM tag_count WHERE \"namespaceWithKey\"=?"
        : "SELECT count FROM tag_count WHERE namespace_with_key=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    for (const QString& k : nsWithKeys) {
        sqlite3_reset(g.stmt);
        bindStr(g.stmt, 1, k);
        if (sqlite3_step(g.stmt) == SQLITE_ROW) {
            out.insert(k, sqlite3_column_int(g.stmt, 0));
        }
    }
    return out;
}

QList<QPair<QString, int>> DatabaseManager::searchTagCounts(const QString& query, int limit, const QString& nsFilter) const {
    std::lock_guard lock(m_mutex);
    QList<QPair<QString, int>> out;
    if (!m_db || limit <= 0) return out;

    const QString trimmed = query.trimmed();
    const QString trimmedNs = nsFilter.trimmed().toLower();
    if (trimmed.isEmpty() && trimmedNs.isEmpty()) return out;

    auto escapeLike = [](const QString& s) {
        QString r;
        r.reserve(s.size() + 4);
        for (const QChar ch : s) {
            if (ch == QLatin1Char('\\') || ch == QLatin1Char('%') || ch == QLatin1Char('_')) {
                r.append(QLatin1Char('\\'));
            }
            r.append(ch);
        }
        return r;
    };

    const QString col = m_tagCountCamel ? QStringLiteral("\"namespaceWithKey\"") : QStringLiteral("namespace_with_key");
    const QString escQ = escapeLike(trimmed);
    const QString nsStart = trimmedNs + QLatin1Char(':');
    const QString nsEnd = trimmedNs + QLatin1Char(';'); // ASCII ':' + 1 enables PK B-tree range scan

    QString sql;
    if (!trimmedNs.isEmpty() && !trimmed.isEmpty()) {
        sql = QStringLiteral(
                  "SELECT %1, count FROM tag_count "
                  "WHERE %1 >= ? AND %1 < ? AND SUBSTR(%1, ?) LIKE ? ESCAPE '\\' "
                  "ORDER BY CASE "
                  "  WHEN LOWER(%1) = LOWER(?) THEN 0 "
                  "  WHEN %1 LIKE ? ESCAPE '\\' THEN 1 "
                  "  ELSE 2 END, count DESC, LENGTH(%1) LIMIT ?")
                  .arg(col);
    } else if (!trimmedNs.isEmpty()) {
        sql = QStringLiteral(
                  "SELECT %1, count FROM tag_count "
                  "WHERE %1 >= ? AND %1 < ? "
                  "ORDER BY count DESC, LENGTH(%1) LIMIT ?")
                  .arg(col);
    } else {
        sql = QStringLiteral(
                  "SELECT %1, count FROM tag_count "
                  "WHERE INSTR(%1, ':') > 0 AND SUBSTR(%1, INSTR(%1, ':') + 1) LIKE ? ESCAPE '\\' "
                  "ORDER BY CASE "
                  "  WHEN LOWER(SUBSTR(%1, INSTR(%1, ':') + 1)) = LOWER(?) THEN 0 "
                  "  WHEN SUBSTR(%1, INSTR(%1, ':') + 1) LIKE ? ESCAPE '\\' THEN 1 "
                  "  ELSE 2 END, count DESC, LENGTH(%1) LIMIT ?")
                  .arg(col);
    }

    const QByteArray sqlUtf8 = sql.toUtf8();
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, sqlUtf8.constData(), -1, &g.stmt, nullptr) != SQLITE_OK) return out;

    int idx = 1;
    if (!trimmedNs.isEmpty() && !trimmed.isEmpty()) {
        bindStr(g.stmt, idx++, nsStart);
        bindStr(g.stmt, idx++, nsEnd);
        sqlite3_bind_int(g.stmt, idx++, static_cast<int>(nsStart.size()) + 1);
        bindStr(g.stmt, idx++, QLatin1Char('%') + escQ + QLatin1Char('%'));
        bindStr(g.stmt, idx++, nsStart + trimmed);
        bindStr(g.stmt, idx++, escapeLike(trimmedNs) + QLatin1Char(':') + escQ + QLatin1Char('%'));
    } else if (!trimmedNs.isEmpty()) {
        bindStr(g.stmt, idx++, nsStart);
        bindStr(g.stmt, idx++, nsEnd);
    } else {
        bindStr(g.stmt, idx++, QLatin1Char('%') + escQ + QLatin1Char('%'));
        bindStr(g.stmt, idx++, trimmed);
        bindStr(g.stmt, idx++, escQ + QLatin1Char('%'));
    }
    sqlite3_bind_int(g.stmt, idx, limit);

    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append({colText(g.stmt, 0), sqlite3_column_int(g.stmt, 1)});
    }
    return out;
}

int DatabaseManager::countTagCounts() const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return 0;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "SELECT COUNT(*) FROM tag_count", -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    return sqlite3_step(g.stmt) == SQLITE_ROW ? sqlite3_column_int(g.stmt, 0) : 0;
}

std::optional<HttpCacheRow> DatabaseManager::getHttpCache(const QString& cacheKey) const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return std::nullopt;
    StmtGuard g;
    const char* sql = m_cacheCamel
        ? "SELECT \"cacheKey\", url, \"expireDate\", content, headers FROM dio_cache WHERE \"cacheKey\"=? AND \"expireDate\" > ?"
        : "SELECT cache_key, url, expire_date, content, headers FROM dio_cache WHERE cache_key=? AND expire_date > ?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    bindStr(g.stmt, 1, cacheKey);
    sqlite3_bind_int64(g.stmt, 2, QDateTime::currentMSecsSinceEpoch());
    if (sqlite3_step(g.stmt) == SQLITE_ROW) {
        HttpCacheRow r;
        r.cacheKey = colText(g.stmt, 0);
        r.url = colText(g.stmt, 1);
        r.expireEpochMs = sqlite3_column_int64(g.stmt, 2);
        r.content = colBlob(g.stmt, 3);
        r.headers = colBlob(g.stmt, 4);
        return r;
    }
    return std::nullopt;
}

bool DatabaseManager::putHttpCache(const HttpCacheRow& row) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql = m_cacheCamel
        ? "INSERT OR REPLACE INTO dio_cache (\"cacheKey\", url, \"expireDate\", content, headers) VALUES (?, ?, ?, ?, ?)"
        : "INSERT OR REPLACE INTO dio_cache (cache_key, url, expire_date, content, headers) VALUES (?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, row.cacheKey);
    bindStr(g.stmt, 2, row.url);
    sqlite3_bind_int64(g.stmt, 3, row.expireEpochMs);
    sqlite3_bind_blob(g.stmt, 4, row.content.constData(), row.content.size(), SQLITE_TRANSIENT);
    sqlite3_bind_blob(g.stmt, 5, row.headers.constData(), row.headers.size(), SQLITE_TRANSIENT);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::deleteHttpCacheByUrlPrefix(const QString& prefix) {
    std::lock_guard lock(m_mutex);
    if (!m_db || prefix.isEmpty()) return false;
    StmtGuard g;
    const ushort last = prefix.back().unicode();
    if (last < 0x7F) {
        QString upper = prefix;
        upper.back() = QChar(last + 1);
        if (sqlite3_prepare_v2(m_db, "DELETE FROM dio_cache WHERE url >= ? AND url < ?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
        bindStr(g.stmt, 1, prefix);
        bindStr(g.stmt, 2, upper);
        return sqlite3_step(g.stmt) == SQLITE_DONE;
    }
    QString escaped = prefix;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('%'), QStringLiteral("\\%"));
    escaped.replace(QLatin1Char('_'), QStringLiteral("\\_"));
    if (sqlite3_prepare_v2(m_db, "DELETE FROM dio_cache WHERE url LIKE ? ESCAPE '\\'", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, escaped + QLatin1Char('%'));
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::pruneExpiredHttpCache() {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql = m_cacheCamel
        ? "DELETE FROM dio_cache WHERE \"expireDate\" < ?"
        : "DELETE FROM dio_cache WHERE expire_date < ?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, QDateTime::currentMSecsSinceEpoch());
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::clearHttpCache() {
    std::lock_guard lock(m_mutex);
    return execSql("DELETE FROM dio_cache;");
}

QList<DownloadedGalleryRow> DatabaseManager::getAllDownloadedGalleries() const {
    std::lock_guard lock(m_mutex);
    QList<DownloadedGalleryRow> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql =
        "SELECT gid, token, title, category, page_count, gallery_url, old_version_gallery_url, uploader, "
        "publish_time, download_status_index, insert_time, download_original_image, priority, sort_order, "
        "group_name, tags, tag_refresh_time, sanitized_title FROM gallery_downloaded_v2 ORDER BY sort_order ASC, insert_time DESC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        DownloadedGalleryRow r;
        r.gid = sqlite3_column_int64(g.stmt, 0);
        r.token = colText(g.stmt, 1);
        r.title = colText(g.stmt, 2);
        r.category = colText(g.stmt, 3);
        r.pageCount = sqlite3_column_int(g.stmt, 4);
        r.galleryUrl = colText(g.stmt, 5);
        r.oldVersionGalleryUrl = colText(g.stmt, 6);
        r.uploader = colText(g.stmt, 7);
        r.publishTime = colText(g.stmt, 8);
        r.downloadStatusIndex = sqlite3_column_int(g.stmt, 9);
        r.insertTime = colText(g.stmt, 10);
        r.downloadOriginalImage = sqlite3_column_int(g.stmt, 11) != 0;
        r.priority = sqlite3_column_int(g.stmt, 12);
        r.sortOrder = sqlite3_column_int(g.stmt, 13);
        r.groupName = colText(g.stmt, 14);
        r.tags = colText(g.stmt, 15);
        r.tagRefreshTime = colText(g.stmt, 16);
        r.sanitizedTitle = colText(g.stmt, 17);
        out.append(r);
    }
    return out;
}

std::optional<DownloadedGalleryRow> DatabaseManager::getDownloadedGallery(qint64 gid) const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return std::nullopt;
    StmtGuard g;
    const char* sql =
        "SELECT gid, token, title, category, page_count, gallery_url, old_version_gallery_url, uploader, "
        "publish_time, download_status_index, insert_time, download_original_image, priority, sort_order, "
        "group_name, tags, tag_refresh_time, sanitized_title FROM gallery_downloaded_v2 WHERE gid=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, gid);
    if (sqlite3_step(g.stmt) == SQLITE_ROW) {
        DownloadedGalleryRow r;
        r.gid = sqlite3_column_int64(g.stmt, 0);
        r.token = colText(g.stmt, 1);
        r.title = colText(g.stmt, 2);
        r.category = colText(g.stmt, 3);
        r.pageCount = sqlite3_column_int(g.stmt, 4);
        r.galleryUrl = colText(g.stmt, 5);
        r.oldVersionGalleryUrl = colText(g.stmt, 6);
        r.uploader = colText(g.stmt, 7);
        r.publishTime = colText(g.stmt, 8);
        r.downloadStatusIndex = sqlite3_column_int(g.stmt, 9);
        r.insertTime = colText(g.stmt, 10);
        r.downloadOriginalImage = sqlite3_column_int(g.stmt, 11) != 0;
        r.priority = sqlite3_column_int(g.stmt, 12);
        r.sortOrder = sqlite3_column_int(g.stmt, 13);
        r.groupName = colText(g.stmt, 14);
        r.tags = colText(g.stmt, 15);
        r.tagRefreshTime = colText(g.stmt, 16);
        r.sanitizedTitle = colText(g.stmt, 17);
        return r;
    }
    return std::nullopt;
}

bool DatabaseManager::upsertDownloadedGallery(const DownloadedGalleryRow& r) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql =
        "INSERT OR REPLACE INTO gallery_downloaded_v2 "
        "(gid, token, title, category, page_count, gallery_url, old_version_gallery_url, uploader, publish_time, "
        "download_status_index, insert_time, download_original_image, priority, sort_order, group_name, tags, tag_refresh_time, sanitized_title) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, r.gid);
    bindStr(g.stmt, 2, r.token);
    bindStr(g.stmt, 3, r.title);
    bindStr(g.stmt, 4, r.category);
    sqlite3_bind_int(g.stmt, 5, r.pageCount);
    bindStr(g.stmt, 6, r.galleryUrl);
    bindOptStr(g.stmt, 7, r.oldVersionGalleryUrl);
    bindOptStr(g.stmt, 8, r.uploader);
    bindStr(g.stmt, 9, r.publishTime);
    sqlite3_bind_int(g.stmt, 10, r.downloadStatusIndex);
    bindStr(g.stmt, 11, r.insertTime);
    sqlite3_bind_int(g.stmt, 12, r.downloadOriginalImage ? 1 : 0);
    sqlite3_bind_int(g.stmt, 13, r.priority);
    sqlite3_bind_int(g.stmt, 14, r.sortOrder);
    bindStr(g.stmt, 15, r.groupName.isEmpty() ? QStringLiteral("Default") : r.groupName);
    bindStr(g.stmt, 16, r.tags);
    bindOptStr(g.stmt, 17, r.tagRefreshTime);
    bindOptStr(g.stmt, 18, r.sanitizedTitle);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::updateDownloadedGalleryStatus(qint64 gid, int statusIndex) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE gallery_downloaded_v2 SET download_status_index=? WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(g.stmt, 1, statusIndex);
    sqlite3_bind_int64(g.stmt, 2, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::updateDownloadedGalleryGroup(qint64 gid, const QString& groupName) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE gallery_downloaded_v2 SET group_name=? WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, groupName);
    sqlite3_bind_int64(g.stmt, 2, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::updateDownloadedGalleryPriority(qint64 gid, int priority) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE gallery_downloaded_v2 SET priority=? WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(g.stmt, 1, priority);
    sqlite3_bind_int64(g.stmt, 2, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::deleteDownloadedGallery(qint64 gid) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    if (!deleteGalleryImages(gid)) {
        execSql("ROLLBACK;");
        return false;
    }
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM gallery_downloaded_v2 WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) {
        execSql("ROLLBACK;");
        return false;
    }
    sqlite3_bind_int64(g.stmt, 1, gid);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) {
        execSql("ROLLBACK;");
        return false;
    }
    return execSql("COMMIT;");
}

QList<DownloadedImageRow> DatabaseManager::getGalleryImages(qint64 gid) const {
    std::lock_guard lock(m_mutex);
    QList<DownloadedImageRow> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_imageCamel
        ? "SELECT gid, url, \"originalImageUrl\", \"serialNo\", path, \"imageHash\", \"downloadStatusIndex\" FROM image WHERE gid=? ORDER BY \"serialNo\" ASC"
        : "SELECT gid, url, original_image_url, serial_no, path, image_hash, download_status_index FROM image WHERE gid=? ORDER BY serial_no ASC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_int64(g.stmt, 1, gid);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        DownloadedImageRow r;
        r.gid = sqlite3_column_int64(g.stmt, 0);
        r.url = colText(g.stmt, 1);
        r.originalImageUrl = colText(g.stmt, 2);
        r.serialNo = sqlite3_column_int(g.stmt, 3);
        r.path = colText(g.stmt, 4);
        r.imageHash = colText(g.stmt, 5);
        r.downloadStatusIndex = sqlite3_column_int(g.stmt, 6);
        out.append(r);
    }
    return out;
}

int DatabaseManager::countDownloadedImages(qint64 gid) const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return 0;
    StmtGuard g;
    const char* sql = m_imageCamel
        ? "SELECT COUNT(*) FROM image WHERE gid=? AND \"downloadStatusIndex\"=2"
        : "SELECT COUNT(*) FROM image WHERE gid=? AND download_status_index=2";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(g.stmt, 1, gid);
    return sqlite3_step(g.stmt) == SQLITE_ROW ? sqlite3_column_int(g.stmt, 0) : 0;
}

QHash<qint64, int> DatabaseManager::countAllDownloadedImages() const {
    std::lock_guard lock(m_mutex);
    QHash<qint64, int> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_imageCamel
        ? "SELECT gid, COUNT(*) FROM image WHERE \"downloadStatusIndex\"=2 GROUP BY gid"
        : "SELECT gid, COUNT(*) FROM image WHERE download_status_index=2 GROUP BY gid";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
        return out;
    }
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.insert(sqlite3_column_int64(g.stmt, 0), sqlite3_column_int(g.stmt, 1));
    }
    return out;
}

bool DatabaseManager::upsertDownloadedImage(const DownloadedImageRow& r) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql = m_imageCamel
        ? "INSERT OR REPLACE INTO image (gid, url, \"originalImageUrl\", \"serialNo\", path, \"imageHash\", \"downloadStatusIndex\") VALUES (?, ?, ?, ?, ?, ?, ?)"
        : "INSERT OR REPLACE INTO image (gid, url, original_image_url, serial_no, path, image_hash, download_status_index) VALUES (?, ?, ?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, r.gid);
    bindStr(g.stmt, 2, r.url);
    bindOptStr(g.stmt, 3, r.originalImageUrl);
    sqlite3_bind_int(g.stmt, 4, r.serialNo);
    bindStr(g.stmt, 5, r.path);
    bindStr(g.stmt, 6, r.imageHash);
    sqlite3_bind_int(g.stmt, 7, r.downloadStatusIndex);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::deleteGalleryImages(qint64 gid) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM image WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QStringList DatabaseManager::getGalleryGroups() const {
    std::lock_guard lock(m_mutex);
    QStringList out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_galleryGroupCamel
        ? "SELECT \"groupName\" FROM gallery_group ORDER BY \"sortOrder\" ASC, \"groupName\" ASC"
        : "SELECT group_name FROM gallery_group ORDER BY sort_order ASC, group_name ASC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append(colText(g.stmt, 0));
    }
    if (!out.contains(QStringLiteral("Default"))) {
        out.prepend(QStringLiteral("Default"));
    }
    return out;
}

bool DatabaseManager::ensureGalleryGroup(const QString& groupName) {
    std::lock_guard lock(m_mutex);
    if (!m_db || groupName.isEmpty()) return false;
    StmtGuard g;
    const char* sql = m_galleryGroupCamel
        ? "INSERT OR IGNORE INTO gallery_group (\"groupName\", \"sortOrder\") VALUES (?, 0)"
        : "INSERT OR IGNORE INTO gallery_group (group_name, sort_order) VALUES (?, 0)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, groupName);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::renameGalleryGroup(const QString& oldName, const QString& newName) {
    std::lock_guard lock(m_mutex);
    if (!m_db || oldName.isEmpty() || newName.isEmpty()) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    if (!ensureGalleryGroup(newName)) {
        execSql("ROLLBACK;");
        return false;
    }
    {
        StmtGuard g;
        if (sqlite3_prepare_v2(m_db, "UPDATE gallery_downloaded_v2 SET group_name=? WHERE group_name=?", -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSql("ROLLBACK;");
            return false;
        }
        bindStr(g.stmt, 1, newName);
        bindStr(g.stmt, 2, oldName);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            execSql("ROLLBACK;");
            return false;
        }
    }
    {
        StmtGuard g;
        const char* sql = m_galleryGroupCamel
            ? "DELETE FROM gallery_group WHERE \"groupName\"=?"
            : "DELETE FROM gallery_group WHERE group_name=?";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSql("ROLLBACK;");
            return false;
        }
        bindStr(g.stmt, 1, oldName);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            execSql("ROLLBACK;");
            return false;
        }
    }
    return execSql("COMMIT;");
}

bool DatabaseManager::deleteGalleryGroup(const QString& groupName) {
    std::lock_guard lock(m_mutex);
    if (!m_db || groupName == QLatin1String("Default")) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    {
        StmtGuard g;
        if (sqlite3_prepare_v2(m_db, "UPDATE gallery_downloaded_v2 SET group_name='Default' WHERE group_name=?", -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSql("ROLLBACK;");
            return false;
        }
        bindStr(g.stmt, 1, groupName);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            execSql("ROLLBACK;");
            return false;
        }
    }
    {
        StmtGuard g;
        const char* sql = m_galleryGroupCamel
            ? "DELETE FROM gallery_group WHERE \"groupName\"=?"
            : "DELETE FROM gallery_group WHERE group_name=?";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSql("ROLLBACK;");
            return false;
        }
        bindStr(g.stmt, 1, groupName);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            execSql("ROLLBACK;");
            return false;
        }
    }
    return execSql("COMMIT;");
}

QList<DownloadedArchiveRow> DatabaseManager::getAllDownloadedArchives() const {
    std::lock_guard lock(m_mutex);
    QList<DownloadedArchiveRow> out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql =
        "SELECT gid, token, title, category, page_count, gallery_url, cover_url, uploader, size, publish_time, "
        "archive_status_index, archive_page_url, download_page_url, download_url, is_original, insert_time, "
        "sort_order, group_name, tags, tag_refresh_time, parse_source, sanitized_title "
        "FROM archive_downloaded_v2 ORDER BY sort_order ASC, insert_time DESC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        DownloadedArchiveRow r;
        r.gid = sqlite3_column_int64(g.stmt, 0);
        r.token = colText(g.stmt, 1);
        r.title = colText(g.stmt, 2);
        r.category = colText(g.stmt, 3);
        r.pageCount = sqlite3_column_int(g.stmt, 4);
        r.galleryUrl = colText(g.stmt, 5);
        r.coverUrl = colText(g.stmt, 6);
        r.uploader = colText(g.stmt, 7);
        r.size = sqlite3_column_int64(g.stmt, 8);
        r.publishTime = colText(g.stmt, 9);
        r.archiveStatusIndex = sqlite3_column_int(g.stmt, 10);
        r.archivePageUrl = colText(g.stmt, 11);
        r.downloadPageUrl = colText(g.stmt, 12);
        r.downloadUrl = colText(g.stmt, 13);
        r.isOriginal = sqlite3_column_int(g.stmt, 14) != 0;
        r.insertTime = colText(g.stmt, 15);
        r.sortOrder = sqlite3_column_int(g.stmt, 16);
        r.groupName = colText(g.stmt, 17);
        r.tags = colText(g.stmt, 18);
        r.tagRefreshTime = colText(g.stmt, 19);
        r.parseSource = sqlite3_column_int(g.stmt, 20);
        r.sanitizedTitle = colText(g.stmt, 21);
        out.append(r);
    }
    return out;
}

std::optional<DownloadedArchiveRow> DatabaseManager::getDownloadedArchive(qint64 gid) const {
    std::lock_guard lock(m_mutex);
    if (!m_db) return std::nullopt;
    StmtGuard g;
    const char* sql =
        "SELECT gid, token, title, category, page_count, gallery_url, cover_url, uploader, size, publish_time, "
        "archive_status_index, archive_page_url, download_page_url, download_url, is_original, insert_time, "
        "sort_order, group_name, tags, tag_refresh_time, parse_source, sanitized_title "
        "FROM archive_downloaded_v2 WHERE gid=?";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, gid);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    DownloadedArchiveRow r;
    r.gid = sqlite3_column_int64(g.stmt, 0);
    r.token = colText(g.stmt, 1);
    r.title = colText(g.stmt, 2);
    r.category = colText(g.stmt, 3);
    r.pageCount = sqlite3_column_int(g.stmt, 4);
    r.galleryUrl = colText(g.stmt, 5);
    r.coverUrl = colText(g.stmt, 6);
    r.uploader = colText(g.stmt, 7);
    r.size = sqlite3_column_int64(g.stmt, 8);
    r.publishTime = colText(g.stmt, 9);
    r.archiveStatusIndex = sqlite3_column_int(g.stmt, 10);
    r.archivePageUrl = colText(g.stmt, 11);
    r.downloadPageUrl = colText(g.stmt, 12);
    r.downloadUrl = colText(g.stmt, 13);
    r.isOriginal = sqlite3_column_int(g.stmt, 14) != 0;
    r.insertTime = colText(g.stmt, 15);
    r.sortOrder = sqlite3_column_int(g.stmt, 16);
    r.groupName = colText(g.stmt, 17);
    r.tags = colText(g.stmt, 18);
    r.tagRefreshTime = colText(g.stmt, 19);
    r.parseSource = sqlite3_column_int(g.stmt, 20);
    r.sanitizedTitle = colText(g.stmt, 21);
    return r;
}

bool DatabaseManager::upsertDownloadedArchive(const DownloadedArchiveRow& r) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    const char* sql =
        "INSERT OR REPLACE INTO archive_downloaded_v2 "
        "(gid, token, title, category, page_count, gallery_url, cover_url, uploader, size, publish_time, "
        "archive_status_index, archive_page_url, download_page_url, download_url, is_original, insert_time, "
        "sort_order, group_name, tags, tag_refresh_time, parse_source, sanitized_title) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, r.gid);
    bindStr(g.stmt, 2, r.token);
    bindStr(g.stmt, 3, r.title);
    bindStr(g.stmt, 4, r.category);
    sqlite3_bind_int(g.stmt, 5, r.pageCount);
    bindStr(g.stmt, 6, r.galleryUrl);
    bindStr(g.stmt, 7, r.coverUrl);
    bindOptStr(g.stmt, 8, r.uploader);
    sqlite3_bind_int64(g.stmt, 9, r.size);
    bindStr(g.stmt, 10, r.publishTime);
    sqlite3_bind_int(g.stmt, 11, r.archiveStatusIndex);
    bindStr(g.stmt, 12, r.archivePageUrl);
    bindOptStr(g.stmt, 13, r.downloadPageUrl);
    bindOptStr(g.stmt, 14, r.downloadUrl);
    sqlite3_bind_int(g.stmt, 15, r.isOriginal ? 1 : 0);
    bindStr(g.stmt, 16, r.insertTime);
    sqlite3_bind_int(g.stmt, 17, r.sortOrder);
    bindStr(g.stmt, 18, r.groupName.isEmpty() ? QStringLiteral("Default") : r.groupName);
    bindStr(g.stmt, 19, r.tags);
    bindOptStr(g.stmt, 20, r.tagRefreshTime);
    sqlite3_bind_int(g.stmt, 21, r.parseSource);
    bindOptStr(g.stmt, 22, r.sanitizedTitle);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::updateDownloadedArchiveStatus(qint64 gid, int statusIndex) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE archive_downloaded_v2 SET archive_status_index=? WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(g.stmt, 1, statusIndex);
    sqlite3_bind_int64(g.stmt, 2, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::updateDownloadedArchiveGroup(qint64 gid, const QString& groupName) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE archive_downloaded_v2 SET group_name=? WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, groupName);
    sqlite3_bind_int64(g.stmt, 2, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool DatabaseManager::deleteDownloadedArchive(qint64 gid) {
    std::lock_guard lock(m_mutex);
    if (!m_db) return false;
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM archive_downloaded_v2 WHERE gid=?", -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, gid);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QStringList DatabaseManager::getArchiveGroups() const {
    std::lock_guard lock(m_mutex);
    QStringList out;
    if (!m_db) return out;
    StmtGuard g;
    const char* sql = m_archiveGroupCamel
        ? "SELECT \"groupName\" FROM archive_group ORDER BY \"sortOrder\" ASC, \"groupName\" ASC"
        : "SELECT group_name FROM archive_group ORDER BY sort_order ASC, group_name ASC";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        out.append(colText(g.stmt, 0));
    }
    if (!out.contains(QStringLiteral("Default"))) {
        out.prepend(QStringLiteral("Default"));
    }
    return out;
}

bool DatabaseManager::ensureArchiveGroup(const QString& groupName) {
    std::lock_guard lock(m_mutex);
    if (!m_db || groupName.isEmpty()) return false;
    StmtGuard g;
    const char* sql = m_archiveGroupCamel
        ? "INSERT OR IGNORE INTO archive_group (\"groupName\", \"sortOrder\") VALUES (?, 0)"
        : "INSERT OR IGNORE INTO archive_group (group_name, sort_order) VALUES (?, 0)";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindStr(g.stmt, 1, groupName);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

} // namespace acervo
