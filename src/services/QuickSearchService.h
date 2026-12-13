#pragma once

#include "../models/GalleryTypes.h"
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace acervo {

class DatabaseManager;

class QuickSearchService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList quickSearches READ quickSearchesVariant NOTIFY changed)
    Q_PROPERTY(QStringList searchHistory READ searchHistory NOTIFY changed)
    Q_PROPERTY(QStringList xlecxHistory READ xlecxHistory NOTIFY changed)
public:
    explicit QuickSearchService(DatabaseManager* db, QObject* parent = nullptr);

    void load();

    QVariantList quickSearchesVariant() const;
    QStringList searchHistory() const { return m_searchHistory; }
    QStringList xlecxHistory() const { return m_xlecxHistory; }

    Q_INVOKABLE bool addQuickSearch(const QString& name, const QVariantMap& configMap);
    Q_INVOKABLE void removeQuickSearch(const QString& name);
    Q_INVOKABLE QVariantMap getQuickSearch(const QString& name) const;

    Q_INVOKABLE void recordSearch(const QString& keyword);
    Q_INVOKABLE void removeSearchHistory(const QString& keyword);
    Q_INVOKABLE void clearSearchHistory();

    Q_INVOKABLE void recordXlecxSearch(const QString& keyword);
    Q_INVOKABLE void clearXlecxHistory();

    QJsonObject exportQuickSearchJson() const;
    void importQuickSearchJson(const QJsonObject& obj, bool persist = true);
    void importSearchHistory(const QStringList& list, bool persist = true);
    void importXlecxHistory(const QStringList& list, bool persist = true);

signals:
    void changed();

private:
    void saveQuickSearches();
    void saveHistory();
    void saveXlecxHistory();

    DatabaseManager* m_db = nullptr;
    QList<QPair<QString, SearchConfig>> m_quickSearches;
    QStringList m_searchHistory;
    QStringList m_xlecxHistory;
};

} // namespace acervo
