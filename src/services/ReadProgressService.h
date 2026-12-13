#pragma once

#include <QHash>
#include <QObject>
#include <QString>

namespace acervo {

class DatabaseManager;

class ReadProgressService : public QObject {
    Q_OBJECT
public:
    explicit ReadProgressService(DatabaseManager* db, QObject* parent = nullptr);

    void load();
    int getProgress(qint64 gid) const;
    void setProgress(qint64 gid, int pageIndex);
    void resetProgress(qint64 gid);
    void inheritFromParent(qint64 gid, qint64 parentGid, int pageCount);

    QHash<qint64, int> allProgress() const { return m_cache; }

signals:
    void progressChanged(qint64 gid, int pageIndex);

private:
    DatabaseManager* m_db = nullptr;
    QHash<qint64, int> m_cache;
};

} // namespace acervo
