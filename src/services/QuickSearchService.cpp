#include "QuickSearchService.h"
#include "../core/DatabaseManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace acervo {

QuickSearchService::QuickSearchService(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {}

void QuickSearchService::load() {
    m_quickSearches.clear();
    m_searchHistory.clear();
    m_xlecxHistory.clear();
    if (!m_db) return;

    if (const auto raw = m_db->getConfig(QStringLiteral("quickSearch")); raw.has_value()) {
        importQuickSearchJson(QJsonDocument::fromJson(raw->toUtf8()).object(), false);
    }
    if (const auto raw = m_db->getConfig(QStringLiteral("searchHistory")); raw.has_value()) {
        const auto arr = QJsonDocument::fromJson(raw->toUtf8()).array();
        for (const auto& v : arr) {
            if (v.isString()) m_searchHistory.append(v.toString());
            else if (v.isObject()) m_searchHistory.append(v.toObject().value(QStringLiteral("rawKeyword")).toString());
        }
        m_searchHistory.removeAll(QString());
    }
    if (const auto raw = m_db->getConfig(QStringLiteral("xlecxRecentSearches")); raw.has_value()) {
        const auto arr = QJsonDocument::fromJson(raw->toUtf8()).array();
        for (const auto& v : arr) {
            if (v.isString()) m_xlecxHistory.append(v.toString());
        }
    }
    emit changed();
}

QVariantList QuickSearchService::quickSearchesVariant() const {
    QVariantList out;
    for (const auto& p : m_quickSearches) {
        out.append(QVariantMap{
            {QStringLiteral("name"), p.first},
            {QStringLiteral("config"), p.second.toVariantMap()},
        });
    }
    return out;
}

bool QuickSearchService::addQuickSearch(const QString& name, const QVariantMap& configMap) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return false;
    SearchConfig cfg = SearchConfig::fromVariantMap(configMap);
    for (auto& p : m_quickSearches) {
        if (p.first == trimmed) {
            p.second = cfg;
            saveQuickSearches();
            emit changed();
            return true;
        }
    }
    m_quickSearches.append({trimmed, cfg});
    saveQuickSearches();
    emit changed();
    return true;
}

void QuickSearchService::removeQuickSearch(const QString& name) {
    for (int i = 0; i < m_quickSearches.size(); ++i) {
        if (m_quickSearches[i].first == name) {
            m_quickSearches.removeAt(i);
            saveQuickSearches();
            emit changed();
            return;
        }
    }
}

QVariantMap QuickSearchService::getQuickSearch(const QString& name) const {
    for (const auto& p : m_quickSearches) {
        if (p.first == name) return p.second.toVariantMap();
    }
    return {};
}

void QuickSearchService::recordSearch(const QString& keyword) {
    const QString k = keyword.trimmed();
    if (k.isEmpty()) return;
    m_searchHistory.removeAll(k);
    m_searchHistory.prepend(k);
    while (m_searchHistory.size() > 50) m_searchHistory.removeLast();
    saveHistory();
    emit changed();
}

void QuickSearchService::removeSearchHistory(const QString& keyword) {
    if (m_searchHistory.removeAll(keyword) > 0) {
        saveHistory();
        emit changed();
    }
}

void QuickSearchService::clearSearchHistory() {
    m_searchHistory.clear();
    saveHistory();
    emit changed();
}

void QuickSearchService::recordXlecxSearch(const QString& keyword) {
    const QString k = keyword.trimmed();
    if (k.isEmpty()) return;
    m_xlecxHistory.removeAll(k);
    m_xlecxHistory.prepend(k);
    while (m_xlecxHistory.size() > 20) m_xlecxHistory.removeLast();
    saveXlecxHistory();
    emit changed();
}

void QuickSearchService::clearXlecxHistory() {
    m_xlecxHistory.clear();
    saveXlecxHistory();
    emit changed();
}

QJsonObject QuickSearchService::exportQuickSearchJson() const {
    QJsonObject o;
    for (const auto& p : m_quickSearches) o.insert(p.first, p.second.toJson());
    return o;
}

void QuickSearchService::importQuickSearchJson(const QJsonObject& obj, bool persist) {
    m_quickSearches.clear();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().isObject()) {
            m_quickSearches.append({it.key(), SearchConfig::fromJson(it.value().toObject())});
        }
    }
    if (persist) {
        saveQuickSearches();
        emit changed();
    }
}

void QuickSearchService::importSearchHistory(const QStringList& list, bool persist) {
    QStringList dedup;
    for (const QString& raw : list) {
        const QString k = raw.trimmed();
        if (!k.isEmpty() && !dedup.contains(k)) dedup.append(k);
        if (dedup.size() >= 60) break;
    }
    m_searchHistory = dedup;
    if (persist) {
        saveHistory();
        emit changed();
    }
}

void QuickSearchService::importXlecxHistory(const QStringList& list, bool persist) {
    QStringList dedup;
    for (const QString& raw : list) {
        const QString k = raw.trimmed();
        if (!k.isEmpty() && !dedup.contains(k)) dedup.append(k);
        if (dedup.size() >= 20) break;
    }
    m_xlecxHistory = dedup;
    if (persist) {
        saveXlecxHistory();
        emit changed();
    }
}

void QuickSearchService::saveQuickSearches() {
    if (!m_db) return;
    m_db->setConfig(QStringLiteral("quickSearch"),
                    QString::fromUtf8(QJsonDocument(exportQuickSearchJson()).toJson(QJsonDocument::Compact)));
}

void QuickSearchService::saveHistory() {
    if (!m_db) return;
    QJsonArray arr;
    for (const QString& s : m_searchHistory) arr.append(s);
    m_db->setConfig(QStringLiteral("searchHistory"),
                    QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
}

void QuickSearchService::saveXlecxHistory() {
    if (!m_db) return;
    QJsonArray arr;
    for (const QString& s : m_xlecxHistory) arr.append(s);
    m_db->setConfig(QStringLiteral("xlecxRecentSearches"),
                    QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
}

} // namespace acervo
