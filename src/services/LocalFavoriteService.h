#pragma once

#include "../models/GalleryTypes.h"
#include <QList>
#include <QObject>
#include <QSet>

namespace acervo {

class DatabaseManager;

class LocalFavoriteService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
public:
    explicit LocalFavoriteService(DatabaseManager* db, QObject* parent = nullptr);

    void load();
    int count() const { return static_cast<int>(m_items.size()); }
    const QList<Gallery>& items() const { return m_items; }
    bool isFavorite(qint64 gid) const { return m_gids.contains(gid); }

    void add(const Gallery& g);
    void remove(qint64 gid);
    bool toggle(const Gallery& g);
    Q_INVOKABLE void clearAll();

    QJsonArray exportJson() const;
    void replaceFromSync(const QList<Gallery>& merged);

signals:
    void changed();
    void removedForSync(qint64 gid);

private:
    void save();

    DatabaseManager* m_db = nullptr;
    QList<Gallery> m_items;
    QSet<qint64> m_gids;
};

} // namespace acervo
