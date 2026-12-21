#include "AlreadyReadService.h"
#include "../core/DatabaseManager.h"
#include "../reader/ImageCacheManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QtConcurrent>

namespace acervo {

AlreadyReadService::AlreadyReadService(DatabaseManager* db, QObject* parent)
    : QObject(parent), m_db(db) {
    m_saveDebounce.setSingleShot(true);
    m_saveDebounce.setInterval(1200);
    connect(&m_saveDebounce, &QTimer::timeout, this, &AlreadyReadService::save);
}

void AlreadyReadService::load() {
    m_entries.clear();
    if (m_db) {
        if (const auto raw = m_db->getConfig(QStringLiteral("alreadyReadGalleries")); raw.has_value()) {
            const auto arr = QJsonDocument::fromJson(raw->toUtf8()).array();
            for (const auto& v : arr) {
                if (v.isObject()) {
                    Gallery g = Gallery::fromJson(v.toObject());
                    if (g.gid > 0) m_entries.append(std::move(g));
                }
            }
        }
    }
    rebuildIndex();
    emit changed();
    QTimer::singleShot(2500, this, &AlreadyReadService::scheduleBackfill);
}

void AlreadyReadService::indexSingleEntry(const Gallery& g, int index) {
    m_gidToIndex.insert(g.gid, index);
    GalleryIdentity id = GalleryIdentity::extract(g);
    for (const auto& tv : id.variants) {
        m_titleIndex[tv.comparable].append(g.gid);
    }
    for (const auto& c : id.creators) {
        m_creatorIndex[c].append(g.gid);
    }
    m_identities.insert(g.gid, std::move(id));
}

void AlreadyReadService::rebuildIndex() {
    m_gidToIndex.clear();
    m_identities.clear();
    m_titleIndex.clear();
    m_creatorIndex.clear();
    m_crossMatchedToSource.clear();

    for (int i = 0; i < m_entries.size(); ++i) {
        indexSingleEntry(m_entries.at(i), i);
    }
    ++m_hashEpoch;
}

bool AlreadyReadService::isDirectlyRead(qint64 gid) const {
    return m_gidToIndex.contains(gid);
}

qint64 AlreadyReadService::matchedSourceGid(qint64 gid) const {
    if (m_gidToIndex.contains(gid)) return gid;
    return m_crossMatchedToSource.value(gid, 0);
}

bool AlreadyReadService::isAlreadyRead(const Gallery& g) const {
    if (m_gidToIndex.contains(g.gid)) return true;
    if (m_crossMatchedToSource.contains(g.gid)) return true;

    const GalleryIdentity cand = GalleryIdentity::extract(g);
    QSet<qint64> checked;

    // Fast O(1) lookup by exact normalized title variant
    for (const auto& tv : cand.variants) {
        const auto it = m_titleIndex.constFind(tv.comparable);
        if (it == m_titleIndex.constEnd()) continue;
        for (qint64 storedGid : it.value()) {
            if (checked.contains(storedGid)) continue;
            checked.insert(storedGid);
            const auto res = GalleryIdentityMatcher::match(cand, m_identities.value(storedGid));
            if (res.matched) {
                m_crossMatchedToSource.insert(g.gid, storedGid);
                return true;
            }
        }
    }

    // Creator-indexed lookup (exact + substring >=5 chars) avoids scanning every identity
    if (!cand.creators.isEmpty()) {
        auto checkStoredGids = [&](const QList<qint64>& storedGids) -> bool {
            for (qint64 storedGid : storedGids) {
                if (checked.contains(storedGid)) continue;
                checked.insert(storedGid);
                const auto res = GalleryIdentityMatcher::match(cand, m_identities.value(storedGid));
                if (res.matched) {
                    m_crossMatchedToSource.insert(g.gid, storedGid);
                    return true;
                }
            }
            return false;
        };

        for (const QString& c : cand.creators) {
            const auto exactIt = m_creatorIndex.constFind(c);
            if (exactIt != m_creatorIndex.constEnd() && checkStoredGids(exactIt.value())) {
                return true;
            }
        }
        for (const QString& c : cand.creators) {
            if (c.size() < 5) continue;
            for (auto it = m_creatorIndex.constBegin(); it != m_creatorIndex.constEnd(); ++it) {
                const QString& stored = it.key();
                if (stored.size() < 5 || stored == c) continue;
                if (c.contains(stored) || stored.contains(c)) {
                    if (checkStoredGids(it.value())) return true;
                }
            }
        }
    }

    return false;
}

void AlreadyReadService::markAsRead(const Gallery& g) {
    if (g.gid <= 0) return;
    if (m_gidToIndex.contains(g.gid)) return;

    Gallery copy = g;
    copy.isAlreadyRead = true;
    m_entries.prepend(copy);
    // Shift existing index positions by +1 instead of re-normalizing all entries
    for (auto it = m_gidToIndex.begin(); it != m_gidToIndex.end(); ++it) {
        ++(*it);
    }
    indexSingleEntry(copy, 0);
    m_crossMatchedToSource.remove(copy.gid);
    ++m_hashEpoch;
    save();
    emit changed();

    // Compute perceptual cover hash asynchronously off the main thread for Tier 2 dedup
    if (m_imageCache && copy.coverHash.isEmpty() && !copy.coverUrl.isEmpty()) {
        const qint64 gid = copy.gid;
        QPointer<AlreadyReadService> self(this);
        m_imageCache->fetchImage(copy.coverUrl, copy.source, [self, gid](const QImage& img, const QString&) {
            if (!self || img.isNull()) return;
            (void)QtConcurrent::run([self, gid, img]() {
                const auto hash = CoverPerceptualHash::computeFromImage(img);
                if (!hash.has_value() || !self) return;
                QMetaObject::invokeMethod(self, [self, gid, hash]() {
                    if (!self) return;
                    const int idx = self->m_gidToIndex.value(gid, -1);
                    if (idx >= 0 && idx < self->m_entries.size()) {
                        self->m_entries[idx].coverHash = hash->toHex();
                        self->m_identities[gid].coverHash = hash;
                        ++self->m_hashEpoch;
                        self->m_saveDebounce.start();
                    }
                }, Qt::QueuedConnection);
            });
        });
    }
}

void AlreadyReadService::unmarkAsRead(qint64 gid) {
    const qint64 target = matchedSourceGid(gid);
    if (target <= 0) return;
    const int idx = m_gidToIndex.value(target, -1);
    if (idx < 0 || idx >= m_entries.size()) return;
    m_entries.removeAt(idx);
    m_gidToIndex.remove(target);
    for (auto it = m_gidToIndex.begin(); it != m_gidToIndex.end(); ++it) {
        if (*it > idx) --(*it);
    }
    const auto removedId = m_identities.take(target);
    for (const auto& tv : removedId.variants) {
        auto it = m_titleIndex.find(tv.comparable);
        if (it != m_titleIndex.end()) {
            it->removeAll(target);
            if (it->isEmpty()) m_titleIndex.erase(it);
        }
    }
    for (const auto& c : removedId.creators) {
        auto it = m_creatorIndex.find(c);
        if (it != m_creatorIndex.end()) {
            it->removeAll(target);
            if (it->isEmpty()) m_creatorIndex.erase(it);
        }
    }
    m_crossMatchedToSource.clear();
    ++m_hashEpoch;
    save();
    emit entryRemovedForSync(target);
    emit changed();
}

bool AlreadyReadService::toggleRead(const Gallery& g) {
    if (isAlreadyRead(g)) {
        unmarkAsRead(g.gid);
        return false;
    }
    markAsRead(g);
    return true;
}

void AlreadyReadService::clearAll() {
    for (const auto& g : m_entries) emit entryRemovedForSync(g.gid);
    m_entries.clear();
    rebuildIndex();
    save();
    emit changed();
}

void AlreadyReadService::scheduleVisualCheck(const QList<Gallery>& candidates) {
    if (!m_imageCache || m_entries.isEmpty()) return;

    bool anyHashed = false;
    for (const auto& id : m_identities) {
        if (id.coverHash.has_value()) { anyHashed = true; break; }
    }
    if (!anyHashed) return;

    for (const auto& cand : candidates) {
        if (m_activeVisualJobs >= 3) break;
        if (cand.coverUrl.isEmpty() || isDirectlyRead(cand.gid) || m_crossMatchedToSource.contains(cand.gid)) continue;
        if (m_visuallyCheckedEpoch.value(cand.gid, -1) == m_hashEpoch) continue;

        bool compatibleExists = false;
        for (const auto& stored : m_identities) {
            if (stored.coverHash.has_value() && GalleryIdentityMatcher::arePageCountsCompatible(cand.pageCount, stored.pageCount)) {
                compatibleExists = true;
                break;
            }
        }
        if (!compatibleExists) continue;

        m_visuallyCheckedEpoch.insert(cand.gid, m_hashEpoch);
        ++m_activeVisualJobs;
        QPointer<AlreadyReadService> self(this);
        m_imageCache->fetchImage(cand.coverUrl, cand.source, [self, cand](const QImage& img, const QString&) {
            if (!self) return;
            if (img.isNull()) {
                self->m_activeVisualJobs = qMax(0, self->m_activeVisualJobs - 1);
                return;
            }
            (void)QtConcurrent::run([self, cand, img]() {
                const auto hash = CoverPerceptualHash::computeFromImage(img);
                if (!self) return;
                QMetaObject::invokeMethod(self, [self, cand, hash]() {
                    if (!self) return;
                    self->m_activeVisualJobs = qMax(0, self->m_activeVisualJobs - 1);
                    if (!hash.has_value()) return;
                    GalleryIdentity cid = GalleryIdentity::extract(cand);
                    cid.coverHash = hash;
                    for (auto it = self->m_identities.constBegin(); it != self->m_identities.constEnd(); ++it) {
                        if (!it.value().coverHash.has_value()) continue;
                        const auto res = GalleryIdentityMatcher::match(cid, it.value());
                        if (res.matched) {
                            self->m_crossMatchedToSource.insert(cand.gid, it.key());
                            emit self->crossMatchedGidFound(cand.gid, it.key());
                            break;
                        }
                    }
                }, Qt::QueuedConnection);
            });
        });
    }
}

void AlreadyReadService::scheduleBackfill() {
    if (!m_imageCache) return;
    int queued = 0;
    for (const auto& g : m_entries) {
        if (queued >= 4) break;
        if (!g.coverHash.isEmpty() || g.coverUrl.isEmpty()) continue;
        ++queued;
        const qint64 gid = g.gid;
        const bool isLastInBatch = (queued == 4);
        QPointer<AlreadyReadService> self(this);
        m_imageCache->fetchImage(g.coverUrl, g.source, [self, gid, isLastInBatch](const QImage& img, const QString&) {
            if (!self) return;
            if (img.isNull()) {
                if (isLastInBatch) {
                    QTimer::singleShot(1500, self, &AlreadyReadService::scheduleBackfill);
                }
                return;
            }
            (void)QtConcurrent::run([self, gid, isLastInBatch, img]() {
                const auto hash = CoverPerceptualHash::computeFromImage(img);
                if (!self) return;
                QMetaObject::invokeMethod(self, [self, gid, isLastInBatch, hash]() {
                    if (!self) return;
                    if (hash.has_value()) {
                        const int idx = self->m_gidToIndex.value(gid, -1);
                        if (idx >= 0 && idx < self->m_entries.size()) {
                            self->m_entries[idx].coverHash = hash->toHex();
                            self->m_identities[gid].coverHash = hash;
                            ++self->m_hashEpoch;
                            self->m_saveDebounce.start();
                        }
                    }
                    if (isLastInBatch) {
                        QTimer::singleShot(1500, self, &AlreadyReadService::scheduleBackfill);
                    }
                }, Qt::QueuedConnection);
            });
        });
    }
}

QJsonArray AlreadyReadService::exportJson() const {
    QJsonArray arr;
    for (const auto& g : m_entries) arr.append(g.toJson());
    return arr;
}

void AlreadyReadService::replaceFromSync(const QList<Gallery>& merged) {
    m_entries.clear();
    QSet<qint64> seen;
    for (Gallery g : merged) {
        if (g.gid <= 0 || seen.contains(g.gid)) continue;
        seen.insert(g.gid);
        g.isAlreadyRead = true;
        m_entries.append(std::move(g));
    }
    rebuildIndex();
    save();
    emit changed();
}

void AlreadyReadService::save() {
    if (!m_db) return;
    m_db->setConfig(QStringLiteral("alreadyReadGalleries"),
                    QString::fromUtf8(QJsonDocument(exportJson()).toJson(QJsonDocument::Compact)));
}

} // namespace acervo
