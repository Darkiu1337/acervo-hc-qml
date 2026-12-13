#include "HistoryService.h"
#include "../core/DatabaseManager.h"

#include <QDateTime>
#include <QJsonDocument>

namespace acervo {

HistoryService::HistoryService(DatabaseManager* db, QObject* parent) : QObject(parent), m_db(db) {}

int HistoryService::count() const {
    return m_db ? m_db->countHistory() : 0;
}

void HistoryService::record(const Gallery& g) {
    if (!m_db || g.gid <= 0) return;
    const QString json = QString::fromUtf8(QJsonDocument(g.toFlutterHistoryJson()).toJson(QJsonDocument::Compact));
    const QString ts = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    m_db->upsertHistory(g.gid, json, ts);
    emit changed();
}

void HistoryService::upsertFromSync(qint64 gid, const QString& jsonBody, const QString& lastReadTime) {
    if (!m_db || gid <= 0 || jsonBody.isEmpty()) return;
    const QString ts = lastReadTime.isEmpty()
        ? QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
        : lastReadTime;
    m_db->upsertHistory(gid, jsonBody, ts);
}

void HistoryService::notifyChanged() {
    emit changed();
}

QList<Gallery> HistoryService::getPage(int pageIndex, int pageSize) const {
    QList<Gallery> out;
    if (!m_db) return out;
    const auto rows = m_db->getHistoryPage(qMax(0, pageIndex) * pageSize, pageSize);
    out.reserve(rows.size());
    for (const auto& r : rows) {
        const auto doc = QJsonDocument::fromJson(r.jsonBody.toUtf8());
        if (doc.isObject()) {
            Gallery g = Gallery::fromJson(doc.object());
            if (g.gid <= 0) g.gid = r.gid;
            out.append(std::move(g));
        }
    }
    return out;
}

void HistoryService::remove(qint64 gid) {
    if (!m_db) return;
    m_db->deleteHistory(gid);
    emit removedForSync(gid);
    emit changed();
}

void HistoryService::clearAll() {
    if (!m_db) return;
    m_db->clearHistory();
    emit changed();
}

} // namespace acervo
