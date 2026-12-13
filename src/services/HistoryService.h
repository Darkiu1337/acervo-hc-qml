#pragma once

#include "../models/GalleryTypes.h"
#include <QList>
#include <QObject>

namespace acervo {

class DatabaseManager;

class HistoryService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
public:
    explicit HistoryService(DatabaseManager* db, QObject* parent = nullptr);

    int count() const;
    void record(const Gallery& g);
    void upsertFromSync(qint64 gid, const QString& jsonBody, const QString& lastReadTime);
    void notifyChanged();
    QList<Gallery> getPage(int pageIndex, int pageSize = 100) const;
    Q_INVOKABLE void remove(qint64 gid);
    Q_INVOKABLE void clearAll();

signals:
    void changed();
    void removedForSync(qint64 gid);

private:
    DatabaseManager* m_db = nullptr;
};

} // namespace acervo
