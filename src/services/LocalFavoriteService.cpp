#include "LocalFavoriteService.h"
#include "../core/DatabaseManager.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace acervo {

LocalFavoriteService::LocalFavoriteService(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {}

void LocalFavoriteService::load() {
    m_items.clear();
    m_gids.clear();
    if (!m_db) return;
    if (const auto raw = m_db->getConfig(QStringLiteral("localFavorites")); raw.has_value()) {
        const auto arr = QJsonDocument::fromJson(raw->toUtf8()).array();
        for (const auto& v : arr) {
            if (v.isObject()) {
                Gallery g = Gallery::fromJson(v.toObject());
                if (g.gid > 0 && !m_gids.contains(g.gid)) {
                    g.isFavorite = true;
                    m_gids.insert(g.gid);
                    m_items.append(std::move(g));
                }
            }
        }
    }
    emit changed();
}

void LocalFavoriteService::add(const Gallery& g) {
    if (g.gid <= 0) return;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == g.gid) {
            m_items.removeAt(i);
            break;
        }
    }
    Gallery copy = g;
    copy.isFavorite = true;
    m_items.prepend(copy);
    m_gids.insert(g.gid);
    save();
    emit changed();
}

void LocalFavoriteService::remove(qint64 gid) {
    if (!m_gids.contains(gid)) return;
    m_gids.remove(gid);
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid) {
            m_items.removeAt(i);
            break;
        }
    }
    save();
    emit removedForSync(gid);
    emit changed();
}

bool LocalFavoriteService::toggle(const Gallery& g) {
    if (isFavorite(g.gid)) {
        remove(g.gid);
        return false;
    }
    add(g);
    return true;
}

void LocalFavoriteService::clearAll() {
    for (const auto& g : m_items) emit removedForSync(g.gid);
    m_items.clear();
    m_gids.clear();
    save();
    emit changed();
}

QJsonArray LocalFavoriteService::exportJson() const {
    QJsonArray arr;
    for (const auto& g : m_items) arr.append(g.toJson());
    return arr;
}

void LocalFavoriteService::replaceFromSync(const QList<Gallery>& merged) {
    m_items = merged;
    m_gids.clear();
    for (auto& g : m_items) {
        g.isFavorite = true;
        m_gids.insert(g.gid);
    }
    save();
    emit changed();
}

void LocalFavoriteService::save() {
    if (!m_db) return;
    m_db->setConfig(QStringLiteral("localFavorites"),
                    QString::fromUtf8(QJsonDocument(exportJson()).toJson(QJsonDocument::Compact)));
}

} // namespace acervo
