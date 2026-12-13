#include "ReadProgressService.h"
#include "../core/DatabaseManager.h"

namespace acervo {

ReadProgressService::ReadProgressService(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {}

void ReadProgressService::load() {
    m_cache.clear();
    if (!m_db) return;
    const auto rows = m_db->getConfigsByKey(QStringLiteral("readIndexRecord"));
    for (const auto& r : rows) {
        const qint64 gid = r.subConfigKey.toLongLong();
        const int idx = r.value.toInt();
        if (gid > 0 && idx > 0) m_cache.insert(gid, idx);
    }
}

int ReadProgressService::getProgress(qint64 gid) const {
    return m_cache.value(gid, 0);
}

void ReadProgressService::setProgress(qint64 gid, int pageIndex) {
    if (gid <= 0) return;
    const int clamped = qMax(0, pageIndex);
    if (m_cache.value(gid, 0) == clamped && clamped > 0) return;
    if (clamped == 0) {
        m_cache.remove(gid);
        if (m_db) m_db->deleteConfig(QStringLiteral("readIndexRecord"), QString::number(gid));
    } else {
        m_cache.insert(gid, clamped);
        if (m_db) m_db->setConfig(QStringLiteral("readIndexRecord"), QString::number(clamped), QString::number(gid));
    }
    emit progressChanged(gid, clamped);
}

void ReadProgressService::resetProgress(qint64 gid) {
    setProgress(gid, 0);
}

void ReadProgressService::inheritFromParent(qint64 gid, qint64 parentGid, int pageCount) {
    if (gid <= 0 || parentGid <= 0 || gid == parentGid || pageCount <= 0) return;
    if (getProgress(gid) > 0) return;
    const int parentProg = getProgress(parentGid);
    if (parentProg > 0) {
        setProgress(gid, qMin(parentProg, pageCount - 1));
    }
}

} // namespace acervo
