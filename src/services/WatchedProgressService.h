#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

namespace acervo {

class DatabaseManager;

struct WatchedBookmark {
    qint64 gid = 0;
    QString title;
    QString coverUrl;
    qint64 createdAtMs = 0;

    QVariantMap toVariantMap() const;
    QJsonObject toJson() const;
    static WatchedBookmark fromJson(const QJsonObject& o);
};

class WatchedProgressService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int seenCount READ seenCount NOTIFY changed)
    Q_PROPERTY(QVariantList bookmarks READ bookmarksVariant NOTIFY changed)
    Q_PROPERTY(QVariantMap lastAnchor READ lastAnchorVariant NOTIFY changed)
public:
    explicit WatchedProgressService(DatabaseManager* db, QObject* parent = nullptr);

    void load();

    int seenCount() const { return static_cast<int>(m_seenOrder.size()); }
    bool isSeen(qint64 gid) const { return m_seenSet.contains(gid); }
    void markSeen(qint64 gid);
    void markSeenBatch(const QList<qint64>& gids);
    void setLastAnchor(qint64 gid, const QString& title, const QString& coverUrl);

    Q_INVOKABLE void addBookmark(qint64 gid, const QString& title, const QString& coverUrl);
    Q_INVOKABLE void removeBookmark(qint64 gid);
    Q_INVOKABLE void clearAll();

    QVariantList bookmarksVariant() const;
    QVariantMap lastAnchorVariant() const;

    QJsonObject exportJson() const;
    void importJson(const QJsonObject& o, bool persist = true);

signals:
    void changed();
    void bookmarkRemovedForSync(qint64 gid);

private:
    void save();

    DatabaseManager* m_db = nullptr;
    QList<qint64> m_seenOrder;
    QSet<qint64> m_seenSet;
    QList<WatchedBookmark> m_bookmarks;
    std::optional<WatchedBookmark> m_lastAnchor;
};

} // namespace acervo
