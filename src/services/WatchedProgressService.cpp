#include "WatchedProgressService.h"
#include "../core/DatabaseManager.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

namespace acervo {

QVariantMap WatchedBookmark::toVariantMap() const {
    return {
        {QStringLiteral("gid"), gid},
        {QStringLiteral("title"), title},
        {QStringLiteral("coverUrl"), coverUrl},
        {QStringLiteral("createdAtMs"), createdAtMs},
    };
}

QJsonObject WatchedBookmark::toJson() const {
    return {
        {QStringLiteral("gid"), gid},
        {QStringLiteral("title"), title},
        {QStringLiteral("coverUrl"), coverUrl},
        {QStringLiteral("createdAtMs"), createdAtMs},
    };
}

WatchedBookmark WatchedBookmark::fromJson(const QJsonObject& o) {
    WatchedBookmark b;
    b.gid = o.value(QStringLiteral("gid")).toVariant().toLongLong();
    b.title = o.value(QStringLiteral("title")).toString();
    b.coverUrl = o.value(QStringLiteral("coverUrl")).toString();
    b.createdAtMs = o.value(QStringLiteral("createdAtMs")).toVariant().toLongLong();
    return b;
}

WatchedProgressService::WatchedProgressService(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {}

void WatchedProgressService::load() {
    m_seenOrder.clear();
    m_seenSet.clear();
    m_bookmarks.clear();
    m_lastAnchor.reset();
    if (!m_db) return;
    if (const auto raw = m_db->getConfig(QStringLiteral("watchedProgress"), QStringLiteral("state")); raw.has_value()) {
        importJson(QJsonDocument::fromJson(raw->toUtf8()).object(), false);
    }
}

void WatchedProgressService::markSeen(qint64 gid) {
    markSeenBatch({gid});
}

void WatchedProgressService::markSeenBatch(const QList<qint64>& gids) {
    bool modified = false;
    for (qint64 gid : gids) {
        if (gid <= 0 || m_seenSet.contains(gid)) continue;
        m_seenSet.insert(gid);
        m_seenOrder.append(gid);
        modified = true;
    }
    while (m_seenOrder.size() > 2000) {
        m_seenSet.remove(m_seenOrder.takeFirst());
    }
    if (modified) {
        save();
        emit changed();
    }
}

void WatchedProgressService::setLastAnchor(qint64 gid, const QString& title, const QString& coverUrl) {
    if (gid > 0 && !m_seenSet.contains(gid)) {
        m_seenSet.insert(gid);
        m_seenOrder.append(gid);
        while (m_seenOrder.size() > 2000) {
            m_seenSet.remove(m_seenOrder.takeFirst());
        }
    }
    m_lastAnchor = WatchedBookmark{gid, title, coverUrl, QDateTime::currentMSecsSinceEpoch()};
    save();
    emit changed();
}

void WatchedProgressService::addBookmark(qint64 gid, const QString& title, const QString& coverUrl) {
    if (gid <= 0) return;
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        if (m_bookmarks[i].gid == gid) {
            m_bookmarks.removeAt(i);
            break;
        }
    }
    m_bookmarks.prepend(WatchedBookmark{gid, title, coverUrl, QDateTime::currentMSecsSinceEpoch()});
    save();
    emit changed();
}

void WatchedProgressService::removeBookmark(qint64 gid) {
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        if (m_bookmarks[i].gid == gid) {
            m_bookmarks.removeAt(i);
            save();
            emit bookmarkRemovedForSync(gid);
            emit changed();
            return;
        }
    }
}

void WatchedProgressService::clearAll() {
    for (const auto& b : m_bookmarks) emit bookmarkRemovedForSync(b.gid);
    m_seenOrder.clear();
    m_seenSet.clear();
    m_bookmarks.clear();
    m_lastAnchor.reset();
    save();
    emit changed();
}

QVariantList WatchedProgressService::bookmarksVariant() const {
    QVariantList out;
    for (const auto& b : m_bookmarks) out.append(b.toVariantMap());
    return out;
}

QVariantMap WatchedProgressService::lastAnchorVariant() const {
    return m_lastAnchor.has_value() ? m_lastAnchor->toVariantMap() : QVariantMap{};
}

QJsonObject WatchedProgressService::exportJson() const {
    QJsonArray seen;
    for (qint64 id : m_seenOrder) seen.append(id);
    QJsonArray bms;
    for (const auto& b : m_bookmarks) bms.append(b.toJson());
    QJsonObject o;
    o[QStringLiteral("seenGids")] = seen;
    o[QStringLiteral("bookmarks")] = bms;
    if (m_lastAnchor.has_value()) o[QStringLiteral("lastAnchor")] = m_lastAnchor->toJson();
    return o;
}

void WatchedProgressService::importJson(const QJsonObject& o, bool persist) {
    m_seenOrder.clear();
    m_seenSet.clear();
    for (const auto& v : o.value(QStringLiteral("seenGids")).toArray()) {
        const qint64 id = v.toVariant().toLongLong();
        if (id > 0 && !m_seenSet.contains(id)) {
            m_seenSet.insert(id);
            m_seenOrder.append(id);
        }
    }
    while (m_seenOrder.size() > 2000) {
        m_seenSet.remove(m_seenOrder.takeFirst());
    }
    m_bookmarks.clear();
    for (const auto& v : o.value(QStringLiteral("bookmarks")).toArray()) {
        if (v.isObject()) m_bookmarks.append(WatchedBookmark::fromJson(v.toObject()));
    }
    if (o.value(QStringLiteral("lastAnchor")).isObject()) {
        m_lastAnchor = WatchedBookmark::fromJson(o.value(QStringLiteral("lastAnchor")).toObject());
    } else {
        m_lastAnchor.reset();
    }
    if (persist) save();
    emit changed();
}

void WatchedProgressService::save() {
    if (!m_db) return;
    m_db->setConfig(QStringLiteral("watchedProgress"),
                    QString::fromUtf8(QJsonDocument(exportJson()).toJson(QJsonDocument::Compact)),
                    QStringLiteral("state"));
}

} // namespace acervo
